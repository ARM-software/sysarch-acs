/** @file
 * Copyright (c) 2023-2026, Arm Limited or its affiliates. All rights reserved.
 * SPDX-License-Identifier : Apache-2.0

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *  http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 **/

#include "acs_val.h"
#include "acs_common.h"
#include "acs_pe.h"
#include "val_interface.h"
#include "acs_memory.h"
#include "acs_pe.h"
#include "acs_ras.h"

#define TEST_NUM   (ACS_RAS_TEST_NUM_BASE + 11)
#define TEST_RULE  "SYS_RAS_2"
#define TEST_DESC  "Check Poison Storage & Forwarding     "
#define TEST_NUM1  (ACS_RAS_TEST_NUM_BASE + 15)
#define TEST_RULE1 "SYS_RAS_3"
#define TEST_DESC1 "Check Error when Poison unsupported   "

/* ESR_ELx fields that identify a synchronous External abort on a data access */
#define ESR_EC(esr)              (((esr) >> 26) & 0x3F)
#define ESR_DFSC(esr)            ((esr) & 0x3F)
#define ESR_EC_DABT_LOWER_EL     0x24
#define ESR_EC_DABT_SAME_EL      0x25
#define ESR_DFSC_SYNC_EXT_ABORT  0x10

static uint32_t esr_pending = 1;
static volatile uint32_t sea_allowed;
static volatile uint32_t sea_received;
static uint64_t int_id;
static volatile uint32_t intr_clear_status;
static volatile uint32_t intr_source_cleared;
static RAS_ERR_IN_t intr_err_in_params;
static RAS_ERR_OUT_t intr_err_out_params;

static
void
intr_handler(void)
{
  /* Deassert the error source before EOI, preserving the record for validation. */
  if (!intr_source_cleared) {
    intr_clear_status = val_ras_clear_error_source(intr_err_in_params,
                                                    &intr_err_out_params);
    intr_source_cleared = 1;
  }

  val_print(TRACE, "\n       Received interrupt %x       ");
  val_gic_end_of_interrupt(int_id);
  return;
}

static
uint32_t
clear_test_error(uint32_t node_index, uint32_t pe_node_index)
{
  if (!intr_source_cleared) {
    intr_clear_status = val_ras_clear_error_source(intr_err_in_params,
                                                    &intr_err_out_params);
    intr_source_cleared = 1;
  }

  val_ras_clear_error_status(node_index);
  if (pe_node_index != node_index)
    val_ras_clear_error_status(pe_node_index);

  return intr_clear_status;
}

static void *branch_to_test;
static uint64_t branch_stack_pointer;

static
uint32_t
is_sync_external_abort(uint64_t interrupt_type, void *context)
{
  uint64_t esr_value;

  if (interrupt_type != EXCEPT_AARCH64_SYNCHRONOUS_EXCEPTIONS)
    return 0;

  esr_value = val_pe_get_esr(context);
  return ((ESR_EC(esr_value) == ESR_EC_DABT_LOWER_EL) ||
          (ESR_EC(esr_value) == ESR_EC_DABT_SAME_EL)) &&
         (ESR_DFSC(esr_value) == ESR_DFSC_SYNC_EXT_ABORT);
}

static
void
esr(uint64_t interrupt_type, void *context)
{
  uint32_t expected_sea = sea_allowed && is_sync_external_abort(interrupt_type, context);

  /* An abort on poison consumption is allowed once; anything else is unexpected */
  if (expected_sea) {
    sea_allowed = 0;
    sea_received = 1;
  } else
    esr_pending = 0;

  if (interrupt_type == EXCEPT_AARCH64_SYNCHRONOUS_EXCEPTIONS) {
      /* Update the ELR to return to test specified address */
      val_pe_update_elr_and_sp(context, (uint64_t)branch_to_test, branch_stack_pointer);
  }

  if (expected_sea)
    val_print(DEBUG, "\n       Received synchronous External abort");
  else
    val_print(ERROR, "\n       Received exception of type: %d", interrupt_type);
}

/*
 * This test checks if Poison is stored and forwarded in case
 * of error if platform supports Poison Storage and forwarding
 * supported by the implementation. The memory controller must
 * record the deferred error. A PE that consumes the poison can
 * take a precise synchronous External abort. SYS_RAS_2 does not
 * require the PE to record the error, or to set PN if it does.
 * If neither an abort nor a PE record shows that the poison
 * reached the PE, the result is PARTIAL.
 */
static
void
payload_poison_supported()
{

  uint32_t status;
  uint32_t fail_cnt = 0, test_skip = 1, warn_cnt = 0, partial_cnt = 0;
  uint64_t num_node;
  uint64_t value;
  uint64_t num_mc_node;
  uint32_t node_index;
  uint32_t poison_check;
  uint32_t index = val_pe_get_index_mpid(val_pe_get_mpid());
  uint32_t mpidr = val_pe_get_mpid();
  uint64_t rec_index;
  RAS_ERR_IN_t err_in_params;
  uint64_t pe_node_index;

  /* Get Number of nodes with RAS Functionality */
  status = val_ras_get_info(RAS_INFO_NUM_NODES, 0, &num_node);
  if (status || (num_node == 0)) {
    val_print(DEBUG, "\n       RAS Nodes not found. Skipping...");
    val_set_status(index, RESULT_FAIL(01));
    return;
  }


  /* Get number of MC nodes with RAS functionality */
  status = val_ras_get_info(RAS_INFO_NUM_MC, 0, &num_mc_node);
  if (status || (num_mc_node == 0)) {
    val_print(ERROR, "\n       RAS MC nodes not found. Skipping...");
    val_set_status(index, RESULT_SKIP(01));
    return;
  }

  /* Run this test only if this pe node has ras Functionality */
  /* Check current PE RAS Support with mpidr */
  status = val_ras_get_info(RAS_INFO_NODE_INDEX_FOR_AFF, mpidr, &pe_node_index);
  if (status) {
    val_print(DEBUG, "\n       RAS Node not found for PE");
    val_set_status(index, RESULT_FAIL(02));
    return;
  }

  /* Check if Platform Supports Poison Storage & Forwarding else skip */
  poison_check = val_ras_check_plat_poison_support();
  if (!poison_check) {
    val_print(ERROR, "\n       Poison storage & forward not supported. Skipping...");
    val_set_status(index, RESULT_SKIP(02));
    return;
  }

  for (node_index = 0; node_index < num_node; node_index++) {

    /* Get Current Node Type */
    status = val_ras_get_info(RAS_INFO_NODE_TYPE, node_index, &value);
    if (status) {
      val_print(DEBUG, "\n       Node Type not found index %d", node_index);
      fail_cnt++;
      break;
    }

    /* Check if Node is Memory Controller */
    if (value != NODE_TYPE_MC)
        continue;


    /* Get Error Record number for this Node */
    status = val_ras_get_info(RAS_INFO_START_INDEX, node_index, &rec_index);
    if (status) {
      val_print(DEBUG, "\n       Could not get Start Index for index %d", node_index);
      fail_cnt++;
      continue;
    }

    err_in_params.rec_index = rec_index;
    err_in_params.node_index = node_index;
    err_in_params.ras_error_type = ERR_DE;
    err_in_params.intr_type = RAS_INTR_TYPE_ERI;

    /* Get Interrupt details for this node */
    status = val_ras_get_info(RAS_INFO_ERI_ID, node_index, &int_id);
    if (status) {
      /* Interrupt details not found, Failing for this node */
      val_print(DEBUG, "\n       No Intr found, Failed for node %d", node_index);
      fail_cnt++;
      continue;
    }

    test_skip = 0;

    /* Install handlers so an unexpected abort does not terminate the test. */
    status = val_pe_install_esr(EXCEPT_AARCH64_SYNCHRONOUS_EXCEPTIONS, esr);
    status |= val_pe_install_esr(EXCEPT_AARCH64_SERROR, esr);
    if (status) {
      val_print(ERROR, "\n       Failed to install exception handlers");
      val_set_status(index, RESULT_FAIL(03));
      return;
    }
    branch_to_test = &&exception_return;
    branch_stack_pointer = val_pe_save_exception_return_context();
    esr_pending = 1;
    sea_allowed = 0;
    sea_received = 0;
    intr_err_in_params = err_in_params;
    intr_clear_status = ACS_STATUS_PASS;
    intr_source_cleared = 0;

    /* Install handler for interrupt */
    val_gic_install_isr(int_id, intr_handler);

    /* Clear any earlier PE error so that it is not taken as evidence of forwarding */
    val_ras_clear_error_status(pe_node_index);

    /* Setup an error in an implementation defined way */
    status = val_ras_setup_error(intr_err_in_params, &intr_err_out_params);
    if (status == ACS_STATUS_PAL_NOT_IMPLEMENTED) {
      val_print(DEBUG, "\n       ras_setup_error unimplemented, node %d", node_index);
      warn_cnt++;
      break;
    } else if (status) {
      val_print(ERROR, "\n       val_ras_setup_error failed, node %d", node_index);
      fail_cnt++;
      break;
    }

    /* Inject error in an implementation defined way. The PE can abort when it
       consumes the poison. */
    sea_allowed = 1;
    status = val_ras_inject_error(intr_err_in_params, &intr_err_out_params);
    sea_allowed = 0;
    if (status == ACS_STATUS_PAL_NOT_IMPLEMENTED) {
      warn_cnt++;
      break;
    } else if (status) {
      val_print(ERROR, "\n       val_ras_inject_error failed, node %d", node_index);
      fail_cnt++;
      break;
    }

exception_return:
    sea_allowed = 0;
    if (!esr_pending) {
      val_print(ERROR, "\n       Unexpected exception for node %d", node_index);
      fail_cnt++;
      (void)clear_test_error(node_index, pe_node_index);
      continue;
    }

    /* Read Status Register for Memory Controller RAS Node */
    status = val_ras_check_err_record(node_index, err_in_params.ras_error_type);
    if (status) {
      val_print(ERROR, "\n       MC Err Status Check Failed, for node %d", node_index);
      fail_cnt++;
      (void)clear_test_error(node_index, pe_node_index);
      continue;
    }

    /* The PE error record is optional evidence that the poison reached the PE */
    if (!sea_received && val_ras_check_err_record(pe_node_index, err_in_params.ras_error_type)) {
      val_print(WARN, "\n       Poison forwarding not observed, for node %d", node_index);
      partial_cnt++;
    }

    status = clear_test_error(node_index, pe_node_index);
    if (status == ACS_STATUS_PAL_NOT_IMPLEMENTED) {
      val_print(WARN, "\n       Error source cleanup not implemented for node %d", node_index);
      warn_cnt++;
      break;
    } else if (status) {
      val_print(ERROR, "\n       Error source cleanup failed for node %d", node_index);
      fail_cnt++;
      break;
    }
  }

  if (fail_cnt)
    val_set_status(index, RESULT_FAIL(04));
  else if (warn_cnt)
    val_set_status(index, RESULT_WARNING(01));
  else if (test_skip)
    val_set_status(index, RESULT_SKIP(03));
  else if (partial_cnt)
    val_set_status(index, RESULT_PARTIAL_COVERED);
  else
    val_set_status(index, RESULT_PASS);

  return;
}

/*
 * This test is run if platform does not support Poison Storage
 * and forwarding. This test expects an exception to be raised
 * when an error occurs.
 */
static
void
payload_poison_unsupported()
{

  uint32_t status;
  uint32_t fail_cnt = 0, test_skip = 1, warn_cnt = 0;
  uint64_t num_node;
  uint64_t value;
  uint64_t num_mc_node;
  uint32_t poison_check;
  uint32_t node_index;
  uint32_t index = val_pe_get_index_mpid(val_pe_get_mpid());
  uint32_t mpidr = val_pe_get_mpid();
  uint64_t rec_index;
  RAS_ERR_IN_t err_in_params;
  uint64_t pe_node_index;

  /* Get Number of nodes with RAS Functionality */
  status = val_ras_get_info(RAS_INFO_NUM_NODES, 0, &num_node);
  if (status || (num_node == 0)) {
    val_print(DEBUG, "\n       RAS Nodes not found. Skipping...");
    val_set_status(index, RESULT_FAIL(01));
    return;
  }


  /* Get number of MC nodes with RAS functionality */
  status = val_ras_get_info(RAS_INFO_NUM_MC, 0, &num_mc_node);
  if (status || (num_mc_node == 0)) {
    val_print(ERROR, "\n       RAS MC nodes not found. Skipping...");
    val_set_status(index, RESULT_SKIP(01));
    return;
  }

  /* Run this test only if this pe node has ras Functionality */
  /* Check current PE RAS Support with mpidr */
  status = val_ras_get_info(RAS_INFO_NODE_INDEX_FOR_AFF, mpidr, &pe_node_index);
  if (status) {
    val_print(DEBUG, "\n       RAS Node not found for PE");
    val_set_status(index, RESULT_FAIL(02));
    return;
  }

  /* Check if Platform Supports Poison Storage & Forwarding */
  poison_check = val_ras_check_plat_poison_support();
  if (poison_check) {
    val_print(ERROR, "\n       Poison storage & forward supported. Skipping...");
    val_set_status(index, RESULT_SKIP(02));
    return;
  }

  for (node_index = 0; node_index < num_node; node_index++) {

    /* Get Current Node Type */
    status = val_ras_get_info(RAS_INFO_NODE_TYPE, node_index, &value);
    if (status) {
      val_print(DEBUG, "\n       Node Type not found index %d", node_index);
      fail_cnt++;
      break;
    }

    /* Check if Node is Memory Controller */
    if (value != NODE_TYPE_MC)
        continue;


    /* Get Error Record number for this Node */
    status = val_ras_get_info(RAS_INFO_START_INDEX, node_index, &rec_index);
    if (status) {
      val_print(DEBUG, "\n       Could not get Start Index for index %d", node_index);
      fail_cnt++;
      continue;
    }

    err_in_params.rec_index = rec_index;
    err_in_params.node_index = node_index;
    err_in_params.ras_error_type = ERR_DE;
    err_in_params.intr_type = RAS_INTR_TYPE_ERI;

    /* Get Interrupt details for this node */
    status = val_ras_get_info(RAS_INFO_ERI_ID, node_index, &int_id);
    if (status) {
      /* Interrupt details not found, Failing for this node */
      val_print(DEBUG, "\n       No Intr found, Failed for node %d", node_index);
      fail_cnt++;
      continue;
    }

    test_skip = 0;

    /* Install sync and async handlers to handle exceptions.*/
    status = val_pe_install_esr(EXCEPT_AARCH64_SYNCHRONOUS_EXCEPTIONS, esr);
    status |= val_pe_install_esr(EXCEPT_AARCH64_SERROR, esr);
    if (status)
    {
      val_print(ERROR, "\n      Failed in installing the exception handler");
      val_set_status(index, RESULT_FAIL(03));
      return;
    }
    branch_to_test = &&exception_return;
    branch_stack_pointer = val_pe_save_exception_return_context();
    intr_err_in_params = err_in_params;
    intr_clear_status = ACS_STATUS_PASS;
    intr_source_cleared = 0;

    /* Install handler for interrupt */
    val_gic_install_isr(int_id, intr_handler);

    esr_pending = 1;
    sea_allowed = 0;
    sea_received = 0;

    /* Setup an error in an implementation defined way */
    status = val_ras_setup_error(intr_err_in_params, &intr_err_out_params);
    if (status == ACS_STATUS_PAL_NOT_IMPLEMENTED) {
      val_print(DEBUG, "\n       ras_setup_error unimplemented, node %d", node_index);
      warn_cnt++;
      break;
    } else if (status) {
      val_print(ERROR, "\n       val_ras_setup_error failed, node %d", node_index);
      fail_cnt++;
      break;
    }

    /* Inject error in an implementation defined way */
    status = val_ras_inject_error(intr_err_in_params, &intr_err_out_params);
    if (status == ACS_STATUS_PAL_NOT_IMPLEMENTED) {
      warn_cnt++;
      break;
    } else if (status) {
      val_print(ERROR, "\n       val_ras_inject_error failed, node %d", node_index);
      fail_cnt++;
      break;
    }

exception_return:
    /* Read Status Register for Memory Controller RAS Node */
    status = val_ras_check_err_record(node_index, err_in_params.ras_error_type);
    if (status) {
      val_print(ERROR, "\n       MC Err Status Check Failed, for node %d", node_index);
      fail_cnt++;
      (void)clear_test_error(node_index, pe_node_index);
      continue;
    }

    /* Read Status Register for PE RAS Node */
    status = val_ras_check_err_record(pe_node_index, err_in_params.ras_error_type);
    if (status) {
      val_print(ERROR, "\n       PE Err Status Check Failed, for node %d", node_index);
      fail_cnt++;
      (void)clear_test_error(node_index, pe_node_index);
      continue;
    }

    /* Check for abort if poison forwarding is not supported */
    if (esr_pending) {
      val_print(DEBUG, "\n       EA Check Fail, for node %d", pe_node_index);
      fail_cnt++;
      (void)clear_test_error(node_index, pe_node_index);
      continue;
    }

    status = clear_test_error(node_index, pe_node_index);
    if (status == ACS_STATUS_PAL_NOT_IMPLEMENTED) {
      val_print(WARN, "\n       Error source cleanup not implemented for node %d", node_index);
      warn_cnt++;
      break;
    } else if (status) {
      val_print(ERROR, "\n       Error source cleanup failed for node %d", node_index);
      fail_cnt++;
      break;
    }
  }

  if (fail_cnt) {
    val_set_status(index, RESULT_FAIL(04));
    return;
  } else if (warn_cnt) {
    val_set_status(index, RESULT_WARNING(01));
    return;
  } else if (test_skip) {
    val_set_status(index, RESULT_SKIP(03));
    return;
  }

  val_set_status(index, RESULT_PASS);
}

uint32_t
ras011_entry(uint32_t num_pe)
{

  uint32_t status = ACS_STATUS_FAIL;

  num_pe = 1;  //This test is run on single processor

  val_log_context((char8_t *)__FILE__, (char8_t *)__func__, __LINE__);
  status = val_initialize_test(TEST_NUM, TEST_DESC, num_pe);

  if (status != ACS_STATUS_SKIP)
      val_run_test_payload(TEST_NUM, num_pe, payload_poison_supported, 0);

  /* get the result from all PE and check for failure */
  status = val_check_for_error(TEST_NUM, num_pe, TEST_RULE);

  val_report_status(0, ACS_END(TEST_NUM), TEST_RULE);

  return status;
}

uint32_t
ras015_entry(uint32_t num_pe)
{

  uint32_t status = ACS_STATUS_FAIL;

  num_pe = 1;  //This test is run on single processor

  val_log_context((char8_t *)__FILE__, (char8_t *)__func__, __LINE__);
  status = val_initialize_test(TEST_NUM1, TEST_DESC1, num_pe);

  if (status != ACS_STATUS_SKIP)
      val_run_test_payload(TEST_NUM1, num_pe, payload_poison_unsupported, 0);

  /* get the result from all PE and check for failure */
  status = val_check_for_error(TEST_NUM1, num_pe, TEST_RULE1);

  val_report_status(0, ACS_END(TEST_NUM1), TEST_RULE1);

  return status;
}
