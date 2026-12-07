/** @file
 * Copyright (c) 2019-2026, Arm Limited or its affiliates. All rights reserved.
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
#include "acs_pe.h"
#include "val_interface.h"
#include "acs_pcie.h"

static const
test_config_t test_entries[] = {
    { ACS_PCIE_TEST_NUM_BASE + 58, "Check MSE, CapPtr & BIST: RCiEP, RCEC ", "RE_REG_1"},
    { ACS_PCIE_TEST_NUM_BASE + 59, "Check MSE, CapPtr & BIST: iEP EP      ", "IE_REG_1"},
    { ACS_PCIE_TEST_NUM_BASE + 60, "Check MSE, CapPtr & BIST: iEP RP      ", "IE_REG_3"}
};

/* Declare and define struct - passed as argument to payload */
typedef struct {
    uint32_t dev_type1;
    uint32_t dev_type2;
} test_data_t;

static void *branch_to_test;
static uint64_t branch_stack_pointer;
static uint32_t test_num;

static
void
esr(uint64_t interrupt_type, void *context)
{
  uint32_t pe_index;

  pe_index = val_pe_get_index_mpid(val_pe_get_mpid());

  if (interrupt_type == EXCEPT_AARCH64_SYNCHRONOUS_EXCEPTIONS) {
      /* Update the ELR to return to test specified address */
      val_pe_update_elr_and_sp(context, (uint64_t)branch_to_test, branch_stack_pointer);
  }

  val_print(DEBUG, "\n       Received exception of type: %d", interrupt_type);
  val_set_status(pe_index, RESULT_PASS);
}


/*
 * Locate the first downstream function under the given root port that is
 * safe to exercise. Iterate the discovered BDF table within the rp bus
 * window, skipping DP/NIC/MAS classes when the global skip flag is set.
 */
static
uint32_t
get_dsf_bdf(uint32_t rp_bdf, uint32_t *target_bdf)
{

  uint32_t index;
  uint32_t reg_value;
  uint32_t rp_seg, rp_sec_bus, rp_sub_bus;
  uint32_t dev_bdf, dev_seg, dev_bus;
  uint32_t base_cc;

  *target_bdf = 0;
  pcie_device_bdf_table *bdf_tbl_ptr;
  bdf_tbl_ptr = val_pcie_bdf_table_ptr();

  val_pcie_read_cfg(rp_bdf, TYPE1_PBN, &reg_value);
  rp_sec_bus = (reg_value >> SECBN_SHIFT) & SECBN_MASK;
  rp_sub_bus = (reg_value >> SUBBN_SHIFT) & SUBBN_MASK;
  rp_seg = PCIE_EXTRACT_BDF_SEG(rp_bdf);

  for (index = 0; index < bdf_tbl_ptr->num_entries; index++) {
      dev_bdf = bdf_tbl_ptr->device[index].bdf;

      if (val_pcie_function_header_type(dev_bdf) != TYPE0_HEADER)
          continue;

      dev_seg = PCIE_EXTRACT_BDF_SEG(dev_bdf);
      dev_bus = PCIE_EXTRACT_BDF_BUS(dev_bdf);

      if ((dev_seg == rp_seg) && (dev_bus >= rp_sec_bus) && (dev_bus <= rp_sub_bus)) {
          val_pcie_read_cfg(dev_bdf, TYPE01_RIDR, &reg_value);
          val_print(DEBUG, "\n       Downstream class code is 0x%x", reg_value);
          base_cc = reg_value >> TYPE01_BCC_SHIFT;
          if (acs_policy_get_pcie_skip_dp_nic_ms() &&
              ((base_cc == UNCLAS_CC) || (base_cc == CNTRL_CC)
              || (base_cc == DP_CNTRL_CC) || (base_cc == MAS_CC))) {
              val_print(DEBUG, "\n       Skipping downstream BDF 0x%x", dev_bdf);
              continue;
          }
          *target_bdf = dev_bdf;
          return 0;
      }
  }

  return 1;
}

static
void
payload(void *arg)
{

  uint32_t bdf;
  uint32_t dsf_bdf;
  uint32_t pe_index;
  uint32_t tbl_index;
  uint32_t bar_data;
  uint32_t reg_value;
  uint32_t base_cc;
  uint32_t test_fails;
  uint32_t test_skip = 1;
  bool skip_due_to_flag = false;
  bool skip_flag = acs_policy_get_pcie_skip_dp_nic_ms();
  uint64_t bar_base;
  uint32_t dp_type;
  uint32_t status;
  test_data_t *test_data = (test_data_t *)arg;

  pcie_device_bdf_table *bdf_tbl_ptr;

  pe_index = val_pe_get_index_mpid(val_pe_get_mpid());
  bdf_tbl_ptr = val_pcie_bdf_table_ptr();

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

  bar_data = 0;
  tbl_index = 0;
  test_fails = 0;

  while (tbl_index < bdf_tbl_ptr->num_entries)
  {

      branch_stack_pointer = val_pe_save_exception_return_context();
      bdf = bdf_tbl_ptr->device[tbl_index++].bdf;
      val_print(DEBUG, "\n       tbl_index %x", tbl_index - 1);

      dp_type = val_pcie_device_port_type(bdf);

      /* Check entry is RCiEP/ RCEC/ iEP. Else move to next BDF. */
      if ((dp_type != test_data->dev_type1) && (dp_type != test_data->dev_type2))
          continue;

      val_print(DEBUG, "\n       BDF - 0x%x", bdf);

      /* Get BIST register value */
      reg_value = val_pcie_get_bist(bdf);

      /* If BIST Capable bit[7] is clear Completion Code[0:3] and Start Bist[6]
      * must be hardwired to 0b */
      if (((reg_value & BIST_BC_MASK) == 0x00) &&
         (((reg_value & BIST_CC_MASK) != 0x00) || ((reg_value & BIST_SB_MASK) != 0x00)))
      {
          val_print(ERROR, "\n       BDF - 0x%x", bdf);
          val_print(ERROR, " BIST Reg Value : %d", reg_value);
          test_fails++;
      }

      /* Get Capabilities Pointer register value */
      reg_value = val_pcie_get_cap_ptr(bdf);

      /* Check Capabilities Pointer is not NULL and is between 40h and FCh */
      if (!((reg_value != 0x00) && ((reg_value >= 0x40) && (reg_value <= 0xFC))))
      {
          val_print(ERROR, "\n       BDF 0x%x", bdf);
          val_print(ERROR, " Cap Ptr Value: 0x%x", reg_value);
          test_fails++;
      }

      /*
       * For a Function with type 0 config space header, obtain
       * base address of its Memory mapped BAR. For Function with
       * Type 1 config space header, obtain base address of the
       * downstream function memory mapped BAR. If there is no
       * downstream Function exist, obtain its own BAR address.
       */
      if (val_pcie_function_header_type(bdf) == TYPE1_HEADER) {
          if (get_dsf_bdf(bdf, &dsf_bdf))
              val_pcie_get_mmio_bar(bdf, &bar_base);
          else
              val_pcie_get_mmio_bar(dsf_bdf, &bar_base);
      } else {
          val_pcie_read_cfg(bdf, TYPE01_RIDR, &reg_value);
          val_print(DEBUG, "\n       Class code is 0x%x", reg_value);
          base_cc = reg_value >> TYPE01_BCC_SHIFT;
          if (skip_flag &&
              ((base_cc == UNCLAS_CC) || (base_cc == CNTRL_CC)
              || (base_cc == DP_CNTRL_CC) || (base_cc == MAS_CC))) {
              skip_due_to_flag = true;
              val_print(DEBUG, "\n       Skipping for BDF 0x%x", bdf);
              continue;
          }

          val_pcie_get_mmio_bar(bdf, &bar_base);
      }

      /* Skip this function if it doesn't have mmio BAR */
      val_print(DEBUG, " Bar Base %x", bar_base);
      if (!bar_base)
         continue;

      /* Disable error reporting of this function to the Upstream */
      val_pcie_disable_eru(bdf);

      /*
       * Clear unsupported request detected bit in Device
       * Status Register to clear any pending urd status.
       */
      val_pcie_clear_urd(bdf);

      /*
       * Disable BAR memory space access to cause address
       * decode failures. With memory space aceess disable,
       * all received memory space accesses are handled as
       * Unsupported Requests by the pcie function.
       */
      val_pcie_disable_msa(bdf);

      /* Set test status as FAIL, update to PASS in exception handler */
      val_set_status(pe_index, RESULT_FAIL(02));

      /* If test runs for atleast an endpoint */
      test_skip = 0;

      /*
       * Read memory mapped BAR to cause unsupported request
       * response. Based on platform configuration, this may
       * even cause an sync/async exception.
       */
      bar_data = (*(volatile addr_t *)bar_base);
      /* Allow asynchronous error reporting to complete. */
      if (val_time_delay_ms(val_time_get_timeout_ms())) {
          val_print(ERROR, "\n       Delay failed");
          val_pcie_enable_msa(bdf);
          val_set_status(pe_index, RESULT_FAIL(3));
          return;
      }

exception_return:
      /*
       * If none of below condition are met, device MSE check is considered fail
       *   - UR bit detected set
       *   - All 1's response received
       *   - Abort is not received.
       */
      val_print(DEBUG, " bar_data %x ", bar_data);
      if (!(IS_TEST_PASS(val_get_status(pe_index)) || (bar_data == PCIE_UNKNOWN_RESPONSE)
            || (val_pcie_is_urd(bdf))))
      {
          val_print(ERROR, "\n       BDF %x MSE functionality failure", bdf);
          test_fails++;
      }

      /* Enable memory space access to decode BAR addresses */
      val_pcie_enable_msa(bdf);

      /* Reset the loop variables */
      bar_data = 0;
  }

  if (test_skip == 1) {
      if (skip_flag && skip_due_to_flag) {
          val_print(WARN,
            "\n       DP/NIC/MAS/RES devices are skipped.");
          val_print(WARN,
            "\n       Please individually run the test without");
          val_print(WARN,
            "\n       --skip-dp-nic-ms to check the compliance.");
          val_set_status(pe_index, RESULT_WARNING(01));
      } else {
          val_print(DEBUG,
            "\n       Found no target device type with MMIO BAR. Skipping test.");
          val_set_status(pe_index, RESULT_SKIP(01));
      }
  }
  else if (test_fails)
      val_set_status(pe_index, RESULT_FAIL(test_fails));
  else
      val_set_status(pe_index, RESULT_PASS);
}

uint32_t
p058_entry(uint32_t num_pe)
{
  uint32_t status = ACS_STATUS_FAIL;
  test_data_t data = {.dev_type1 = (uint32_t)RCEC, .dev_type2 = (uint32_t)RCiEP};

  num_pe = 1;  //This test is run on single processor
  test_num = test_entries[0].test_num;

  val_log_context((char8_t *)__FILE__, (char8_t *)__func__, __LINE__);
  status = val_initialize_test(test_num, test_entries[0].desc, num_pe);
  if (status != ACS_STATUS_SKIP)
      val_run_test_configurable_payload(&data, payload);

  /* get the result from all PE and check for failure */
  status = val_check_for_error(test_num, num_pe, test_entries[0].rule);

  val_report_status(0, ACS_END(test_num), test_entries[0].rule);

  return status;
}

uint32_t
p059_entry(uint32_t num_pe)
{
  uint32_t status = ACS_STATUS_FAIL;
  test_data_t data = {.dev_type1 = (uint32_t)iEP_EP};

  num_pe = 1;  //This test is run on single processor
  test_num = test_entries[1].test_num;

  val_log_context((char8_t *)__FILE__, (char8_t *)__func__, __LINE__);
  status = val_initialize_test(test_num, test_entries[1].desc, num_pe);
  if (status != ACS_STATUS_SKIP)
      val_run_test_configurable_payload(&data, payload);

  /* get the result from all PE and check for failure */
  status = val_check_for_error(test_num, num_pe, test_entries[1].rule);

  val_report_status(0, ACS_END(test_num), test_entries[1].rule);

  return status;
}

uint32_t
p060_entry(uint32_t num_pe)
{
  uint32_t status = ACS_STATUS_FAIL;
  test_data_t data = {.dev_type1 = (uint32_t)iEP_RP};

  num_pe = 1;  //This test is run on single processor
  test_num = test_entries[2].test_num;

  val_log_context((char8_t *)__FILE__, (char8_t *)__func__, __LINE__);
  status = val_initialize_test(test_num, test_entries[2].desc, num_pe);
  if (status != ACS_STATUS_SKIP)
      val_run_test_configurable_payload(&data, payload);

  /* get the result from all PE and check for failure */
  status = val_check_for_error(test_num, num_pe, test_entries[2].rule);

  val_report_status(0, ACS_END(test_num), test_entries[2].rule);

  return status;
}
