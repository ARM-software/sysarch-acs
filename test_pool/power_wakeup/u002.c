/** @file
 * Copyright (c) 2016-2019, 2021-2026, Arm Limited or its affiliates. All rights reserved.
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
#include "acs_wakeup.h"

#define TEST_NUM  (ACS_WAKEUP_TEST_NUM_BASE + 2)
#define TEST_RULE "B_WAK_03, B_WAK_07"
#define TEST_DESC "Wake from EL1 VIR Timer Int           "

static volatile uint32_t g_el1vir_int_received;
static volatile uint32_t g_failsafe_int_rcvd;
static
void
isr_failsafe()
{
  uint32_t intid;
  uint32_t index = val_pe_get_index_mpid(val_pe_get_mpid());

  val_timer_set_phy_el1(0);
  val_print(ERROR, "\n       Received Failsafe interrupt");
  g_failsafe_int_rcvd = 1;

  /* On some system the failsafe is rcvd just after test interrupt and resulting
     in incorrect fail, to avoid this ensure set test as fail only when failsafe
     is hit and test interrupt is not rcvd
  */
  if (g_el1vir_int_received == 0) {
      val_set_status(index, RESULT_FAIL(2));
  }

  intid = val_timer_get_info(TIMER_INFO_PHY_EL1_INTID, 0);
  val_gic_end_of_interrupt(intid);
}

static
void
wakeup_set_failsafe()
{
  uint32_t intid;
  uint32_t timer_expire_val =
      CEIL_TO_MAX_SYS_TIMEOUT(val_get_timeout_to_ticks(acs_policy_get_timeout_fail()));
  intid = val_timer_get_info(TIMER_INFO_PHY_EL1_INTID, 0);
  val_gic_install_isr(intid, isr_failsafe);
  val_timer_set_phy_el1(timer_expire_val);
}

static
void
wakeup_clear_failsafe()
{
  val_timer_set_phy_el1(0);
}

static
void
isr2()
{
  uint32_t intid;
  uint32_t index = val_pe_get_index_mpid(val_pe_get_mpid());

  /* We received our interrupt, so disable timer from generating further interrupts */
  val_timer_set_vir_el1(0);
  val_print(TRACE, "\n       Received EL1 VIRT interrupt");
  g_el1vir_int_received = 1;
  val_set_status(index, RESULT_PASS);
  intid = val_timer_get_info(TIMER_INFO_VIR_EL1_INTID, 0);
  val_gic_end_of_interrupt(intid);
  val_timer_set_phy_el1(0);
  val_print(DEBUG, "\n       Clear Failsafe interrupt");
}

static
void
payload2()
{
  uint32_t intid;
  uint32_t index = val_pe_get_index_mpid(val_pe_get_mpid());
  uint32_t delay_loop = MAX_SPIN_LOOPS;
  uint64_t saved_daif;
  uint32_t timer_expire_val =
      CEIL_TO_MAX_SYS_TIMEOUT(val_get_timeout_to_ticks(acs_policy_get_timeout_pass()));

  intid = val_timer_get_info(TIMER_INFO_VIR_EL1_INTID, 0);
  if (val_gic_install_isr(intid, isr2)) {
    val_print(WARN, "\n       GIC Install Handler Failed...");
    val_set_status(index, RESULT_FAIL(1));
    return;
  }

  g_failsafe_int_rcvd = 0;
  g_el1vir_int_received = 0;
  wakeup_set_failsafe();

  /* Defer the virtual timer ISR until WFI completes so it cannot disable
   * both timers before WFI. PSTATE.I masks IRQ delivery, not WFI wakeup.
   */
  saved_daif = read_daif();
  disable_irq();
  val_timer_set_vir_el1(timer_expire_val);
  val_power_enter_semantic(BSA_POWER_SEM_B);
  write_daif(saved_daif);

  /* Add a delay loop after WFI called in case PE needs some time to enter WFI state
   * exit in case test or failsafe int is received
   *
   * This delay loop is a bounded spin wait used only to wait for the
   * interrupt to arrive. It is not time-based and does not represent
   * system counter ticks.
  */
  while (delay_loop && (g_el1vir_int_received == 0) && (g_failsafe_int_rcvd == 0)) {
      delay_loop--;
  }

  /* We are here means
   * 1. test interrupt has come (PASS) isr2
   * 2. failsafe int recvd before test int (FAIL) isr_failsafe
   * 3. some other system interrupt or event has wakeup the PE (SKIP)
   * 4. PE didn't enter WFI mode, treating as (SKIP), as finding 3rd or 4th case not feasible
   * 5. Hang, if PE didn't exit WFI (FAIL)
  */
  wakeup_clear_failsafe();

  if (!(g_el1vir_int_received || g_failsafe_int_rcvd)) {
      val_timer_set_vir_el1(0);
      intid = val_timer_get_info(TIMER_INFO_VIR_EL1_INTID, 0);
      val_gic_end_of_interrupt(intid);
      val_print(DEBUG,
                "\n       PE wakeup by some other events/int or didn't enter WFI");
      val_set_status(index, RESULT_SKIP(1));
  }
  val_print(TRACE, "\n       delay loop remainig value %d", delay_loop);
  return;
}

uint32_t
u002_entry(uint32_t num_pe)
{
  uint32_t status = ACS_STATUS_SKIP;

  num_pe = 1;  //This Timer test is run on single processor

  if (!(acs_policy_get_el1skiptrap_mask() & EL1SKIPTRAP_CNTPCT)) {
      val_log_context((char8_t *)__FILE__, (char8_t *)__func__, __LINE__);
      status = val_initialize_test(TEST_NUM, TEST_DESC, num_pe);

      if (status != ACS_STATUS_SKIP)
          val_run_test_payload(TEST_NUM, num_pe, payload2, 0);

      status = val_check_for_error(TEST_NUM, num_pe, TEST_RULE);

      val_report_status(0, ACS_END(TEST_NUM), NULL);
  }
  return status;
}
