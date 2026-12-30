/** @file
 * Copyright (c) 2021, 2023-2026, Arm Limited or its affiliates. All rights reserved.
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
#include "acs_peripherals.h"
#include "acs_memory.h"
#include "acs_pe.h"

#define TEST_NUM   (ACS_MEMORY_MAP_TEST_NUM_BASE + 2)
#define TEST_RULE  "B_MEM_01"
#define TEST_DESC  "Mem Access Response in finite time    "

#define LOOP_VAR   3          /* Number of Addresses to check */

static uint64_t branch_to_test;
static uint64_t branch_stack_pointer;
uint32_t loop_var = LOOP_VAR;
uint32_t instance = 0;

static
void
payload();

static
void
esr(uint64_t interrupt_type, void *context)
{
  if (interrupt_type == EXCEPT_AARCH64_SYNCHRONOUS_EXCEPTIONS) {
      /* Update the ELR to point to next instrcution */
      val_pe_update_elr_and_sp(context, branch_to_test, branch_stack_pointer);
  }

  val_print(DEBUG, "\n       Received Exception of type %d", interrupt_type);
}

static
void
payload()
{
  addr_t   addr;
  uint64_t attr;
  uint32_t index = val_pe_get_index_mpid(val_pe_get_mpid());
  uint32_t original_value;

  val_pe_install_esr(EXCEPT_AARCH64_SYNCHRONOUS_EXCEPTIONS, esr);
  val_pe_install_esr(EXCEPT_AARCH64_SERROR, esr);
  val_set_status(index, RESULT_SKIP(1));

  if (acs_policy_get_el1skiptrap_mask() & EL1SKIPTRAP_DEVMEM) {
      val_print(DEBUG,
                "\n       Skipping device memory access due to -el1skiptrap devmem");
      goto normal_mem_test;
  }

  branch_to_test = (uint64_t)&&exception_taken_d;
  while (loop_var) {
      /* Get the address of device memory region */
      addr = val_memory_get_addr(MEM_TYPE_DEVICE, instance, &attr);
      if (!addr) {
          val_print(DEBUG, "\n       Error in getting dev mem for"
                                   " index %d  ", instance);
          goto normal_mem_test;
      }

      val_print(DEBUG, "\n       Device Mem Address : 0x%llx", addr);
      /* Access must not cause a deadlock */
      branch_stack_pointer = val_pe_save_exception_return_context();
      original_value = *((volatile addr_t*)addr);
      *((volatile addr_t*)addr) = original_value;
      /* Allow asynchronous error reporting to complete. */
      if (val_time_delay_ms(val_time_get_timeout_ms())) {
          val_print(ERROR, "\n       Delay failed");
          val_set_status(index, RESULT_FAIL(1));
          return;
      }

exception_taken_d:
      val_set_status(index, RESULT_PASS);
      loop_var--;
      instance++;
  }

normal_mem_test:
  loop_var = LOOP_VAR;
  instance = 0;
  branch_to_test = (uint64_t)&&exception_taken_n;
  while (loop_var) {
      /* Get the address of normal memory region */
      addr = val_memory_get_addr((MEMORY_INFO_e)MEMORY_TYPE_NORMAL, instance, &attr);
      if (!addr) {
          val_print(DEBUG, "\n       Error in obtaining normal memory for"
                                   " instance %d", instance);
          return;
      }
      val_print(DEBUG, "\n       Normal Mem Address : 0x%llx", addr);
      /* Access must not cause a deadlock */
      branch_stack_pointer = val_pe_save_exception_return_context();
      original_value = *((volatile addr_t*)addr);
      *((volatile addr_t*)addr) = original_value;
      /* Allow asynchronous error reporting to complete. */
      if (val_time_delay_ms(val_time_get_timeout_ms())) {
          val_print(ERROR, "\n       Delay failed");
          val_set_status(index, RESULT_FAIL(1));
          return;
      }

exception_taken_n:
      val_set_status(index, RESULT_PASS);
      loop_var--;
      instance++;
  }
}

uint32_t
m002_entry(uint32_t num_pe)
{

  uint32_t status = ACS_STATUS_FAIL;

  num_pe = 1;  //This test is run on single processor

  val_log_context((char8_t *)__FILE__, (char8_t *)__func__, __LINE__);
  status = val_initialize_test(TEST_NUM, TEST_DESC, val_pe_get_num());
  if (status != ACS_STATUS_SKIP)
      val_run_test_payload(TEST_NUM, num_pe, payload, 0);

  /* Get the result from the PE and check for failure */
  status = val_check_for_error(TEST_NUM, num_pe, TEST_RULE);

  val_report_status(0, ACS_END(TEST_NUM), NULL);

  return status;
}
