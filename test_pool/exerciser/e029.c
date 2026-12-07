/** @file
 * Copyright (c) 2024-2026, Arm Limited or its affiliates. All rights reserved.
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
#include "val_interface.h"
#include "acs_pe.h"
#include "acs_pcie_enumeration.h"
#include "acs_pcie.h"
#include "acs_ras.h"
#include "acs_exerciser.h"

#define TEST_NUM   (ACS_EXERCISER_TEST_NUM_BASE + 29)
#define TEST_DESC  "RAS ERR record for external abort     "
#define TEST_RULE  "PCI_ER_07"

static void *branch_to_test;
static uint64_t branch_stack_pointer;
static uint32_t exception;

static
void
esr(uint64_t interrupt_type, void *context)
{

  if (interrupt_type == EXCEPT_AARCH64_SYNCHRONOUS_EXCEPTIONS) {
      /* Update the ELR to return to test specified address */
      val_pe_update_elr_and_sp(context, (uint64_t)branch_to_test, branch_stack_pointer);
  }

  val_print(DEBUG, "\n       Received exception of type: %d", interrupt_type);
  exception = 1;
}

static
void
payload()
{

  uint32_t instance;
  uint32_t pe_index;
  uint32_t e_bdf;
  uint32_t erp_bdf;
  exerciser_data_t e_data;
  uint32_t status;
  uint32_t ras_node;
  uint64_t bar_data;
  uint32_t data;
  uint32_t fail_cnt = 0;
  uint32_t test_skip = 1;
  exception = 0;

  pe_index = val_pe_get_index_mpid(val_pe_get_mpid());
  instance = val_exerciser_get_info(EXERCISER_NUM_CARDS);

  /* Install sync and async handlers to handle exceptions.*/
  status = val_pe_install_esr(EXCEPT_AARCH64_SYNCHRONOUS_EXCEPTIONS, esr);
  status |= val_pe_install_esr(EXCEPT_AARCH64_SERROR, esr);
  if (status)
  {
      val_print(ERROR, "\n       Failed in installing the exception handler");
      val_set_status(pe_index, RESULT_FAIL(01));
      return;
  }

  branch_to_test = &&exception_return;

  while (instance-- != 0) {

      branch_stack_pointer = val_pe_save_exception_return_context();

      /* if init fail moves to next exerciser */
      if (val_exerciser_init(instance))
          continue;

      e_bdf = val_exerciser_get_bdf(instance);
      val_print(DEBUG, "\n       Exerciser BDF - 0x%x", e_bdf);

      val_pcie_enable_eru(e_bdf);

      if (val_pcie_get_rootport(e_bdf, &erp_bdf))
          continue;

      val_pcie_enable_eru(erp_bdf);

      status = val_exerciser_set_bar_response(instance);
      if (status == NOT_IMPLEMENTED) {
          val_print(DEBUG, "\n       System doesn't trigger an external abort");
          val_print(DEBUG, "\n       Skipping for bdf %x", e_bdf);
          val_set_status(pe_index, RESULT_SKIP(01));
          return;
      } else if (status) {
          val_print(ERROR, "\n       Failed to configure BAR response for BDF %x", e_bdf);
          test_skip = 0;
          fail_cnt++;
          continue;
      }

      ras_node = val_exerciser_get_pcie_ras_compliant_err_node(e_bdf, erp_bdf);
      if (ras_node == NOT_IMPLEMENTED) {
          val_print(DEBUG, "\n       No RAS compliant node to record PCIe Error");
          val_print(DEBUG, "\n       Skippping RAS check for BDF  - 0x%x", e_bdf);
          val_set_status(pe_index, RESULT_SKIP(02));
          return;
      }

      /* Set the ED bit RAS control register of the RAS node
       * to enable Error reporting and logging */
      status = val_exerciser_set_param(ENABLE_RAS_CTRL, ras_node, erp_bdf, instance);

      /* Get BAR 0 details for this instance */
      status = val_exerciser_get_data(EXERCISER_DATA_BAR0_SPACE, &e_data, instance);
      if (status == NOT_IMPLEMENTED) {
          val_print(ERROR, "\n       pal_exerciser_get_data() for MMIO not implemented");
          continue;
      } else if (status) {
          val_print(ERROR, "\n       Exerciser %d data read error", instance);
          continue;
      }

      /* Disable BAR memory space access to cause address
       * decode failures*/
      val_pcie_disable_msa(e_bdf);

      /* Set test status as FAIL, update to PASS in exception handler */
      val_set_status(pe_index, RESULT_FAIL(02));

      /* Test runs for atleast one endpoint */
      test_skip = 0;

      bar_data = (*(volatile addr_t *)e_data.bar_space.base_addr);
      /* Allow asynchronous error reporting to complete. */
      if (val_time_delay_ms(val_time_get_timeout_ms())) {
          val_print(ERROR, "\n       Delay failed");
          val_pcie_enable_msa(e_bdf);
          val_set_status(pe_index, RESULT_FAIL(5));
          return;
      }

exception_return:
      /*
       * Check if abort isn't received.
       */
      val_print(DEBUG, "       bar_data %x ", bar_data);
      if (!(exception)) {
          val_print(ERROR, "\n       External Abort is not received, BDF %x", e_bdf);
          val_set_status(pe_index, RESULT_FAIL(03));
      }

      /* Get the RAS Error Status register value of the RAS node implemented*/
      data = val_exerciser_get_ras_status(ras_node, e_bdf, erp_bdf);
      if (data == NOT_IMPLEMENTED) {
          val_print(ERROR, "\n       Couldn't read ERR STATUS reg for node %x", ras_node);
          fail_cnt++;

          /* Enable memory space access to decode BAR addresses */
          val_pcie_enable_msa(e_bdf);
          continue;
      }

      /* SERR code to be 0x19 for PCIe error */
      if ((data & SERR_MASK) != 0x19) {
          val_print(ERROR, "\n       SERR bits did not record PCIe error, bdf %x", e_bdf);
          fail_cnt++;
      }

      /* PN bit to be 0 as Poisoned value is not detected */
      if ((data >> PN_SHIFT) & PN_MASK) {
          val_print(ERROR, "\n       Poisoned(PN) bit set, bdf %x", e_bdf);
          fail_cnt++;
      }

      /* UE and ER bit to be set indicating Error is undeferred and reported */
      if (((data >> UE_ER_SHIFT) & UE_ER_MASK) != 0x3) {
          val_print(ERROR, "\n       ER and UE bit not set, bdf %x", e_bdf);
          fail_cnt++;
      }

      /* UET to be 3 for PCIe error Uncorrected error, Signaled or Recoverable error*/
      if (((data >> UET_SHIFT) & UET_MASK) != 0x3) {
          val_print(ERROR, "\n       UET not received, bdf %x", e_bdf);
          fail_cnt++;
      }

      /* DE bit to be 0 indicating that no errors was deferred*/
      if ((data >> DE_SHIFT) & DE_MASK) {
          val_print(ERROR, "\n       DE bit must not be set, bdf %x", e_bdf);
          fail_cnt++;
      }

      /* Enable memory space access to decode BAR addresses */
      val_pcie_enable_msa(e_bdf);
  }

  if (test_skip)
      val_set_status(pe_index, RESULT_SKIP(03));
  else if (fail_cnt)
      val_set_status(pe_index, RESULT_FAIL(04));
  else
      val_set_status(pe_index, RESULT_PASS);

  return;
}

uint32_t
e029_entry(uint32_t num_pe)
{
  /* Run test on single PE */
  num_pe = 1;
  uint32_t status = ACS_STATUS_FAIL;

  val_log_context((char8_t *)__FILE__, (char8_t *)__func__, __LINE__);
  status = val_initialize_test(TEST_NUM, TEST_DESC, num_pe);
  if (status != ACS_STATUS_SKIP) {
      if (val_exerciser_test_init() != ACS_STATUS_PASS)
          return val_exerciser_get_init_result(TEST_RULE);
      val_run_test_payload(TEST_NUM, num_pe, payload, 0);
  }

  /* Get the result from all PE and check for failure */
  status = val_check_for_error(TEST_NUM, num_pe, TEST_RULE);

  val_report_status(0, ACS_END(TEST_NUM), TEST_RULE);


  return status;
}
