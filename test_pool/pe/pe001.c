/** @file
 * Copyright (c) 2016-2018, 2021, 2024-2026, Arm Limited or its affiliates. All rights reserved.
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
#include "acs_memory.h"

#define TEST_NUM   (ACS_PE_TEST_NUM_BASE  +  1)
#define TEST_RULE  "B_PE_01"
#define TEST_DESC  "Check Arch symmetry across PE         "

#define NUM_OF_REGISTERS  43

#define RAS               1
#define SPE               2
#define LOR               3
#define AA32              4
#define PMUV3             5
#define SVE               6
#define SVE2              7
#define MPAM              8
#define SME               9
#define AA64              10

#define MASK_AA64MMFR0    0xF
#define MASK_MIDR         0x00F0FFFF
#define MASK_PMCR_N       (0x1FULL << 11)
#define MASK_MPIDR        0xFF3FFFFFFF
#define MASK_CTR          0xC000
#define MASK_CCSIDR_LS    0xFFFFFFFFFFFFFFF8

#define MAX_CACHE_LEVEL   7
#define ID_AA64PFR0_EL_FIELD_WIDTH  4
#define ID_AA64PFR0_EL_FIELD_MASK   0xFULL
#define ID_AA64PFR0_EL_MAX          3
#define ID_AA64PFR0_EL_AA64_ONLY    1
#define ID_AA64PFR0_EL_AA64_AA32    2

uint64_t rd_data_array[NUM_OF_REGISTERS];
uint64_t cache_list[MAX_CACHE_LEVEL];

typedef struct{
    uint32_t reg_name;
    uint64_t reg_mask;
    char     reg_desc[30];
    uint8_t  dependency;
}reg_details;

typedef struct{
    uint64_t pe_cache[MAX_CACHE_LEVEL];
    uint64_t cache_status[MAX_CACHE_LEVEL];
    uint64_t reg_data[NUM_OF_REGISTERS];
    uint64_t reg_status[NUM_OF_REGISTERS];
} pe_reg_info;

pe_reg_info *g_pe_reg_info;

reg_details reg_list[] = {
    {CCSIDR_EL1,       MASK_CCSIDR_LS, "CCSIDR_EL1      ", 0x0 },
    {MIDR_EL1,         MASK_MIDR,      "MIDR_EL1        ", 0x0 },
    {MPIDR_EL1,        MASK_MPIDR,     "MPIDR_EL1       ", 0x0 },
    {CTR_EL0,          MASK_CTR,       "CTR_EL0         ", 0x0 },
    {ID_AA64PFR0_EL1,  0x0,            "ID_AA64PFR0_EL1 ", 0x0 },
    {ID_AA64PFR1_EL1,  0x0,            "ID_AA64PFR1_EL1 ", 0x0 },
    {ID_AA64DFR0_EL1,  0x0,            "ID_AA64DFR0_EL1 ", 0x0 },
    {ID_AA64DFR1_EL1,  0x0,            "ID_AA64DFR1_EL1 ", 0x0 },
    {ID_AA64MMFR0_EL1, MASK_AA64MMFR0, "ID_AA64MMFR0_EL1", 0x0 },
    {ID_AA64MMFR1_EL1, 0x0,            "ID_AA64MMFR1_EL1", 0x0 },
    {ID_AA64MMFR2_EL1, 0x0,            "ID_AA64MMFR2_EL1", 0x0 },
    {ID_AA64ISAR0_EL1, 0x0,            "ID_AA64ISAR0_EL1", 0x0 },
    {ID_AA64ISAR1_EL1, 0x0,            "ID_AA64ISAR1_EL1", 0x0 },
    {ID_AA64ZFR0_EL1,  0x0,            "ID_AA64ZFR0_EL1 ", SVE },
    {ID_AA64ZFR1_EL1,  0x0,            "ID_AA64ZFR1_EL1 ", SVE2},
    {ID_AA64SMFR0_EL1, 0x0,            "ID_AA64SMFR0_EL1", SME },
    {ID_AA64PFR2_EL1,  0x0,            "ID_AA64PFR2_EL1 ", AA64 },
    {PE_MPAMIDR_EL1,   0x0,            "MPAMIDR_EL1      ", MPAM},
    {CNTFRQ_EL0,       0x0,            "CNTFRQ_EL0       ", 0x0 },
    {PMCEID0_EL0,      0x0,            "PMCEID0_EL0     ", PMUV3},
    {PMCEID1_EL0,      0x0,            "PMCEID1_EL0     ", PMUV3},
    {PMCR_EL0,         0x0,            "PMCR_EL0        ", PMUV3},
    {PMBIDR_EL1,       0x0,            "PMBIDR_EL1      ", SPE },
    {PMSIDR_EL1,       0x0,            "PMSIDR_EL1      ", SPE },
    {ERRIDR_EL1,       0x0,            "ERRIDR_EL1      ", RAS },
    {LORID_EL1,        0x0,            "LORID_EL1       ", LOR },
    {ID_DFR0_EL1,      0x0,            "ID_DFR0_EL1     ", AA32},
    {ID_ISAR0_EL1,     0x0,            "ID_ISAR0_EL1    ", AA32},
    {ID_ISAR1_EL1,     0x0,            "ID_ISAR1_EL1    ", AA32},
    {ID_ISAR2_EL1,     0x0,            "ID_ISAR2_EL1    ", AA32},
    {ID_ISAR3_EL1,     0x0,            "ID_ISAR3_EL1    ", AA32},
    {ID_ISAR4_EL1,     0x0,            "ID_ISAR4_EL1    ", AA32},
    {ID_ISAR5_EL1,     0x0,            "ID_ISAR5_EL1    ", AA32},
    {ID_MMFR0_EL1,     0x0,            "ID_MMFR0_EL1    ", AA32},
    {ID_MMFR1_EL1,     0x0,            "ID_MMFR1_EL1    ", AA32},
    {ID_MMFR2_EL1,     0x0,            "ID_MMFR2_EL1    ", AA32},
    {ID_MMFR3_EL1,     0x0,            "ID_MMFR3_EL1    ", AA32},
    {ID_MMFR4_EL1,     0x0,            "ID_MMFR4_EL1    ", AA32},
    {ID_PFR0_EL1,      0x0,            "ID_PFR0_EL1     ", AA32},
    {ID_PFR1_EL1,      0x0,            "ID_PFR1_EL1     ", AA32},
    {MVFR0_EL1,        0x0,            "MVFR0_EL1       ", AA32},
    {MVFR1_EL1,        0x0,            "MVFR1_EL1       ", AA32},
    {MVFR2_EL1,        0x0,            "MVFR2_EL1       ", AA32}
};

/* Helper: check whether FEAT_MPAM is implemented */
static uint32_t
is_feat_mpam_implemented(void)
{
    /* ID_AA64PFR0_EL1.MPAM bits[43:40] > 0 or
       ID_AA64PFR1_EL1.MPAM_frac bits[19:16] > 0 indicates implementation */
    if ((VAL_EXTRACT_BITS(val_pe_reg_read(ID_AA64PFR0_EL1), 40, 43) > 0) ||
        (VAL_EXTRACT_BITS(val_pe_reg_read(ID_AA64PFR1_EL1), 16, 19) > 0))
        return 1;
    return 0;
}

static uint64_t
normalize_pfr0_aarch32_el_support(uint64_t reg_value)
{
    uint32_t el;
    uint64_t field;

    for (el = 0; el <= ID_AA64PFR0_EL_MAX; el++) {
        field = (reg_value >> (el * ID_AA64PFR0_EL_FIELD_WIDTH)) &
                ID_AA64PFR0_EL_FIELD_MASK;

        if (field == ID_AA64PFR0_EL_AA64_AA32) {
            reg_value &= ~(ID_AA64PFR0_EL_FIELD_MASK <<
                           (el * ID_AA64PFR0_EL_FIELD_WIDTH));
            reg_value |= ((uint64_t)ID_AA64PFR0_EL_AA64_ONLY <<
                          (el * ID_AA64PFR0_EL_FIELD_WIDTH));
        }
    }

    return reg_value;
}

uint64_t
return_reg_value(uint32_t reg, uint8_t dependency)
{
  uint64_t temp=0;

  /* Skip specific EL1 register reads if requested via -el1skiptrap */
  if (reg == PMSIDR_EL1) {
      if (acs_policy_get_el1skiptrap_mask() & EL1SKIPTRAP_PMSIDR) {
          return 0;
      }
  }

  if (reg == ID_AA64PFR0_EL1)
      return normalize_pfr0_aarch32_el_support(val_pe_reg_read(reg));

  if(dependency == 0)
      return val_pe_reg_read(reg);

  switch(dependency)
  {
    case RAS: // If RAS is not supported, then skip register check
        temp = val_pe_reg_read(ID_AA64PFR0_EL1);
        temp = (temp >> 28) & 0xf;
        if(temp == 1)
            return val_pe_reg_read(reg);
        else
            return 0;
        break;

    case SPE: // If Statistical Profiling Extension is not supported, then skip register check
        temp = val_pe_reg_read(ID_AA64DFR0_EL1);
        temp = (temp >> 32) & 0xf;
        if(temp == 1)
            return val_pe_reg_read(reg);
        else
            return 0;
        break;

    case LOR: // If Limited Ordering Region is not supported, then skip register check
        temp = val_pe_reg_read(ID_AA64MMFR1_EL1);
        temp = (temp >> 16) & 0xf;
        if(temp == 1)
            return val_pe_reg_read(reg);
        else
            return 0;
        break;

    case AA32: // AArch32-only ID registers are outside BSA scope
        return 0;
        break;

    case PMUV3: // If PMUv3 is not supported, then skip register check
        temp = val_pe_reg_read(ID_AA64DFR0_EL1);
        temp = (temp >> 8) & 0xf;
        if (temp != 0 && temp != 0xf)
            return val_pe_reg_read(reg);
        else
            return 0;
        break;

    case SVE: // If SVE is not supported, then skip register check
        temp = val_pe_reg_read(ID_AA64PFR0_EL1);
        temp = (temp >> 32) & 0xf;
        if (temp != 0)
            return val_pe_reg_read(reg);
        else
            return 0;
        break;

    case SVE2: // If SVE2 is not supported, then skip register check
        temp = val_pe_reg_read(ID_AA64PFR0_EL1);
        temp = (temp >> 32) & 0xf;
        if (temp == 0)
            return 0;
        temp = val_pe_reg_read(ID_AA64ZFR0_EL1);
        temp = (temp & 0xf);
        if (temp > 0)
            return val_pe_reg_read(reg);
        else
            return 0;
        break;

    case MPAM: // If MPAM is not supported, then skip register check
        if (is_feat_mpam_implemented())
            return val_pe_reg_read(reg);
        else
            return 0;
        break;

    case SME: // If SME is not supported, then skip register check
        temp = val_pe_reg_read(ID_AA64PFR1_EL1);
        temp = (temp >> 24) & 0xf;
        if (temp != 0)
            return val_pe_reg_read(reg);
        else
            return 0;
        break;

    case AA64: // If AArch64 EL1 is not implemented, then skip register check
        temp = val_pe_reg_read(ID_AA64PFR0_EL1);
        temp = (temp >> 4) & 0xf;
        if (temp != EL_IMPL_NONE)
            return val_pe_reg_read(reg);
        else
            return 0;
        break;

    default:
        val_print(ERROR, "\n Unknown dependency = %d ", dependency);
        return 0x0;
  }

}

void
id_regs_check(void)
{
  uint64_t reg_read_data;
  uint32_t index = val_pe_get_index_mpid(val_pe_get_mpid());
  uint32_t i = 0, check = 0;
  pe_reg_info *secondary_buffer;
  uint64_t buffer_ptr, addr;
  uint64_t current_midr = val_pe_reg_read(MIDR_EL1);
  uint64_t ignore_mask;
  /* Loop CLIDR to check if a cache level is implemented before comparing */
  val_get_test_data(index, &addr, &buffer_ptr);
  secondary_buffer = (pe_reg_info *)buffer_ptr;
  secondary_buffer = secondary_buffer + index;

  while (i < MAX_CACHE_LEVEL) {
      reg_read_data = val_pe_reg_read(CLIDR_EL1);
      if (reg_read_data & ((0x7) << (i * 3))) {

          /* Select the correct cache in csselr register */
          val_pe_reg_write(CSSELR_EL1, i << 1);
          reg_read_data = 0;
          reg_read_data = return_reg_value(reg_list[0].reg_name, reg_list[0].dependency);

          secondary_buffer->pe_cache[i] = reg_read_data;
          val_data_cache_ops_by_va((addr_t)&secondary_buffer->pe_cache[i], CLEAN_AND_INVALIDATE);

          if ((reg_read_data & (~reg_list[0].reg_mask)) != (cache_list[i] & (~reg_list[0].reg_mask))) {
              secondary_buffer->cache_status[i] = 1;
              val_data_cache_ops_by_va((addr_t)&secondary_buffer->cache_status[i],
                                                                      CLEAN_AND_INVALIDATE);
              check = 1;
          }
      }
      reg_read_data = 0;
      i++;
  }

  for (i = 1; i < NUM_OF_REGISTERS; i++) {
      reg_read_data = return_reg_value(reg_list[i].reg_name, reg_list[i].dependency);

      secondary_buffer->reg_data[i] = reg_read_data;
      val_data_cache_ops_by_va((addr_t)&secondary_buffer->reg_data[i], CLEAN_AND_INVALIDATE);

      /* Allow the specified PMU fields to differ between PEs with
       * different MIDR Part/Variant/Revision values.
       */
      ignore_mask = reg_list[i].reg_mask;
      if (((current_midr ^ rd_data_array[1]) & MASK_MIDR) != 0) {
          if (reg_list[i].reg_name == PMCEID0_EL0 ||
              reg_list[i].reg_name == PMCEID1_EL0) {
              ignore_mask = ~0ULL;
          } else if (reg_list[i].reg_name == PMCR_EL0) {
              ignore_mask |= MASK_PMCR_N;
          }
      }

      if (((reg_read_data ^ rd_data_array[i]) & ~ignore_mask) != 0)
      {
          secondary_buffer->reg_status[i] = 1;
          val_data_cache_ops_by_va((addr_t)&secondary_buffer->reg_status[i], CLEAN_AND_INVALIDATE);
          check = 1;
      }
      reg_read_data = 0;
  }

  if (check == 1)
      val_set_status(index, RESULT_FAIL(2));
  else
      val_set_status(index, RESULT_PASS);

  return;
}

static
void
payload(uint32_t num_pe)
{
  uint32_t my_index = val_pe_get_index_mpid(val_pe_get_mpid());
  uint32_t i, j, t = 0;
  uint32_t timeout;
  uint64_t reg_read_data;
  uint64_t total_fail = 0;
  uint64_t reg_fail = 0;
  uint64_t cache_fail = 0;
  volatile pe_reg_info *pe_buffer;
  uint64_t display_mask;
  uint64_t required_mask;

  if (num_pe == 1) {
      val_print(DEBUG, "\n       Skipping as num of PE is 1    ");
      val_set_status(my_index, RESULT_SKIP(1));
      return;
  }

  val_print(INFO, "\n       BSA ignores AArch32-only PE feature differences");

  /* Loop CLIDR to check if a cache level is implemented */
  i = 0;

  while (i < MAX_CACHE_LEVEL) {
      reg_read_data = val_pe_reg_read(CLIDR_EL1);
      if (reg_read_data & ((0x7) << (i * 3))) {

         /* Select the correct cache level in csselr register */
         val_pe_reg_write(CSSELR_EL1, i << 1);
         cache_list[i] = return_reg_value(reg_list[0].reg_name, reg_list[0].dependency);
         val_data_cache_ops_by_va((addr_t)(cache_list + i), CLEAN_AND_INVALIDATE);
         val_print(TRACE, "\n       Primary PE Index %d", my_index);
         val_print(TRACE, ", cache index %d", i);
         val_print(TRACE, ", size read 0x%016llx", cache_list[i]);
      }
      i++;
  }

  for (i = 1; i < NUM_OF_REGISTERS; i++) {
      rd_data_array[i] = return_reg_value(reg_list[i].reg_name, reg_list[i].dependency);
      val_print(TRACE, "\n       Primary PE Index %d, ", my_index);
      val_print(TRACE, reg_list[i].reg_desc);

      if (reg_list[i].dependency == AA32)
          val_print(TRACE, "  0x%08llx ", rd_data_array[i]);
      else
          val_print(TRACE, "  0x%016llx ", rd_data_array[i]);

      val_data_cache_ops_by_va((addr_t)(rd_data_array + i), CLEAN_AND_INVALIDATE);
  }

  /* Allocate memory to save all PE register read values and status of reg value
     comparision pass and fail */
  g_pe_reg_info = (pe_reg_info *) val_memory_calloc(num_pe, sizeof(pe_reg_info));

  if (g_pe_reg_info == NULL) {
      val_print(ERROR, "\n       Allocation for secondary PE Registers Failed");
      val_set_status(my_index, RESULT_FAIL(1));
      return;
  }

  for (i = 0; i < num_pe; i++) {
      if (i != my_index) {
          timeout = val_time_get_timeout_ms();
          val_execute_on_pe(i, id_regs_check, (uint64_t)g_pe_reg_info);
          while ((--timeout) && (IS_RESULT_PENDING(val_get_status(i)))) {
              if (val_time_delay_ms(ONE_MICROSECOND)) {
                  val_print(ERROR, "\n       Polling delay failed");
                  val_set_status(my_index, RESULT_FAIL(4));
                  return;
              }
          }

          if(timeout == 0) {
              val_print(ERROR, "\n       **Timed out** for PE index = %d", i);
              val_set_status(i, RESULT_FAIL(3));
              return;
          }
      }
  }

  val_print(INFO, "\n          Primary PE Index     %d", my_index);
  val_print(INFO, "\n          Primary PE MIDR_EL1  0x%08llx", rd_data_array[1]);

  for (i = 0; i < num_pe; i++) {
      uint32_t unique = 1;
      if (i != my_index) {
          pe_buffer = g_pe_reg_info + i;
          for (j = 0; j < i; j++) {
              pe_reg_info *pe_buffer_midr = g_pe_reg_info + j;
              if (pe_buffer->reg_data[1] == pe_buffer_midr->reg_data[1]) {
                  unique = 0;
                  break;
              }
          }
          if (unique == 1 && rd_data_array[1] != pe_buffer->reg_data[1]) {
              if (t == 0) {
                  val_print(INFO, "\n          Other Cores          0x%08llx      ",
                                                                        pe_buffer->reg_data[1]);
                  t = 1;
              } else {
                  val_print(INFO, "\n          0x%08llx      ",
                                                                        pe_buffer->reg_data[1]);
                }
           }
      }
  }

  if (t == 0) {
      val_print(INFO, "\n          Other Cores          Identical       ");
  }

  pe_buffer = NULL;

  for (i = 0; i < num_pe; i++) {
      if (i != my_index) {
          pe_buffer = g_pe_reg_info + i;

          for (int cache_index = 0; cache_index < MAX_CACHE_LEVEL; cache_index++) {
             if (!(pe_buffer->cache_status[cache_index]) &&
                                                    (pe_buffer->pe_cache[cache_index] != 0))
             {
                 val_print(TRACE, "\n       PE Index %d", i);
                 val_print(TRACE, ", cache index %d", cache_index);
                 val_print(TRACE, ", size read 0x%016llx",
                                                             pe_buffer->pe_cache[cache_index]);
             }
             else if (pe_buffer->pe_cache[cache_index] != 0)
             {
                   val_print(ERROR, "\n       PE Index %d", i);
                   val_print(ERROR, ", cache index %d", cache_index);
                   val_print(ERROR, ", size read 0x%016llx     FAIL",
                                                             pe_buffer->pe_cache[cache_index]);
                   val_print(ERROR, "\n       Masked Primary PE Value  0x%016llx",
                                              cache_list[cache_index] & (~reg_list[0].reg_mask));
                   val_print(ERROR, "\n       Masked Current PE Value  0x%016llx",
                                      pe_buffer->pe_cache[cache_index] & (~reg_list[0].reg_mask));
                   cache_fail = cache_fail + 1;
             }
          }

          for (int reg_index = 1; reg_index < NUM_OF_REGISTERS; reg_index++) {
             if (!(pe_buffer->reg_status[reg_index])) {
                 val_print(TRACE, "\n       PE Index %d, ", i);
                 val_print(TRACE, reg_list[reg_index].reg_desc);
                 if (reg_list[reg_index].dependency == AA32)
                     val_print(TRACE, "   0x%08llx", pe_buffer->reg_data[reg_index]);
                 else
                     val_print(TRACE, "   0x%016llx", pe_buffer->reg_data[reg_index]);
             } else  {
                 display_mask = reg_list[reg_index].reg_mask;
                 if (reg_list[reg_index].reg_name == PMCR_EL0 &&
                     ((rd_data_array[1] ^ pe_buffer->reg_data[1]) & MASK_MIDR) != 0) {
                     display_mask |= MASK_PMCR_N;
                 }
                 val_print(ERROR, "\n       PE Index %d, ", i);
                 val_print(ERROR, reg_list[reg_index].reg_desc);
                 if (reg_list[reg_index].dependency == AA32) {
                     val_print(ERROR, "    0x%08llx    FAIL",
                                                        pe_buffer->reg_data[reg_index]);
                     val_print(ERROR, "\n       Masked Primary PE Value  0x%08llx",
                                       rd_data_array[reg_index] & (~display_mask));
                     val_print(ERROR, "\n       Masked Current PE Value  0x%08llx",
                                 pe_buffer->reg_data[reg_index] & (~display_mask));
                 } else {
                     val_print(ERROR, "    0x%016llx    FAIL",
                                                        pe_buffer->reg_data[reg_index]);
                     val_print(ERROR, "\n       Masked Primary PE Value  0x%016llx",
                                       rd_data_array[reg_index] & (~display_mask));
                     val_print(ERROR, "\n       Masked Current PE Value  0x%016llx",
                                 pe_buffer->reg_data[reg_index] & (~display_mask));
                   }
                 reg_fail = reg_fail + 1;
             }
          }
          total_fail = total_fail + reg_fail + cache_fail;
          reg_fail = 0;
          cache_fail = 0;
      }
  }

  /* Compare equivalent secondary PEs to detect PMU register
   * mismatches not covered by comparisons against the primary PE.
   */
  for (i = 0; i < num_pe; i++) {
      if (i == my_index)
          continue;
      for (j = i + 1; j < num_pe; j++) {
          if (j == my_index)
              continue;
          if (((g_pe_reg_info[i].reg_data[1] ^ g_pe_reg_info[j].reg_data[1]) &
               MASK_MIDR) != 0)
              continue;

          for (uint32_t reg_index = 1; reg_index < NUM_OF_REGISTERS; reg_index++) {
              if (reg_list[reg_index].reg_name == PMCEID0_EL0 ||
                  reg_list[reg_index].reg_name == PMCEID1_EL0) {
                  required_mask = ~0ULL;
              } else if (reg_list[reg_index].reg_name == PMCR_EL0) {
                  required_mask = MASK_PMCR_N;
              } else {
                  continue;
              }

              if (((g_pe_reg_info[i].reg_data[reg_index] ^
                    g_pe_reg_info[j].reg_data[reg_index]) & required_mask) != 0) {
                  val_print(ERROR, "\n       Same-MIDR PMU mismatch: PE index %d", i);
                  val_print(ERROR, " vs PE index %d", j);
                  val_print(ERROR, " in ");
                  val_print(ERROR, reg_list[reg_index].reg_desc);
                  val_print(ERROR, "\n       First PE Value  0x%016llx",
                            g_pe_reg_info[i].reg_data[reg_index]);
                  val_print(ERROR, "\n       Second PE Value 0x%016llx",
                            g_pe_reg_info[j].reg_data[reg_index]);
                  total_fail++;
              }
          }
      }
  }

  if (total_fail) {
      val_print(ERROR, "\n       Total Register and cache fail for all PE %d",
                                                                             total_fail);
      val_set_status(my_index, RESULT_FAIL(4));
  }
  else
      val_set_status(my_index, RESULT_PASS);

  val_memory_free((void *) g_pe_reg_info);
  return;
}

uint32_t
pe001_entry(uint32_t num_pe)
{

  uint32_t status = ACS_STATUS_FAIL;

  val_log_context((char8_t *)__FILE__, (char8_t *)__func__, __LINE__);
  status = val_initialize_test(TEST_NUM, TEST_DESC, val_pe_get_num());

  if (status != ACS_STATUS_SKIP)
  /* execute payload, which will execute relevant functions on current and other PEs */
      payload(num_pe);

  /* The test status depends solely on overall status as seen by primary PE,
     hence passing num_pe as zero to get that. */
  status = val_check_for_error(TEST_NUM, 1, TEST_RULE);

  val_report_status(0, ACS_END(TEST_NUM), NULL);

  return status;
}
