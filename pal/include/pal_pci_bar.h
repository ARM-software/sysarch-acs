/** @file
 * Copyright (c) 2026, Arm Limited or its affiliates. All rights reserved.
 * SPDX-License-Identifier : Apache-2.0
 *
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

#ifndef __PAL_PCI_BAR_H__
#define __PAL_PCI_BAR_H__

#include "acs_stdint.h"

#if !defined(NULL) && !defined(TARGET_UEFI) && !(defined(TARGET_LINUX) && defined(__KERNEL__))
#include <stddef.h>
#endif

#ifndef NULL
#define NULL ((void *)0)
#endif

#define PAL_PCI_BAR_MIT_SHIFT       0U
#define PAL_PCI_BAR_MIT_MASK        0x1U
#define PAL_PCI_BAR_MIT_MMIO        0x0U
#define PAL_PCI_BAR_MIT_IO          0x1U

#define PAL_PCI_BAR_MDT_SHIFT       1U
#define PAL_PCI_BAR_MDT_MASK        0x3U
#define PAL_PCI_BAR_MDT_32BIT       0x0U
#define PAL_PCI_BAR_MDT_64BIT       0x2U

#define PAL_PCI_BAR_IO_BASE_MASK    0xFFFFFFFCU
#define PAL_PCI_BAR_MMIO_BASE_MASK  0xFFFFFFF0U

typedef enum {
  PAL_PCI_BAR_RES_NONE = 0,
  PAL_PCI_BAR_RES_IO,
  PAL_PCI_BAR_RES_MMIO32,
  PAL_PCI_BAR_RES_MMIO64,
  PAL_PCI_BAR_RES_RESERVED
} PAL_PCI_BAR_RES_TYPE;

typedef struct {
  PAL_PCI_BAR_RES_TYPE type;
  uint64_t             raw;
  uint64_t             decoded_base;
  uint8_t              is_64bit;
} PAL_PCI_BAR_INFO;

/**
  @brief  Decode a PCI configuration-space BAR entry into resource type and
          normalized base address, checking I/O space before memory decode bits.

  @param  bars       Array of 32-bit BAR register values.
  @param  bar_index  Zero-based index into bars.
  @param  max_bars   Number of valid DWORDs in bars.
  @param  out        Decoded BAR information output structure.
**/
static inline void
pal_pci_decode_bar(const uint32_t   *bars,
                   uint32_t          bar_index,
                   uint32_t          max_bars,
                   PAL_PCI_BAR_INFO *out)
{
  uint32_t raw_lo;
  uint32_t mdt;
  uint64_t low_addr;

  if (out == NULL)
    return;

  out->type         = PAL_PCI_BAR_RES_NONE;
  out->raw          = 0ULL;
  out->decoded_base = 0ULL;
  out->is_64bit     = 0U;

  if ((bars == NULL) || (bar_index >= max_bars))
    return;

  raw_lo = bars[bar_index];

  /*
   * Check Memory Space Indicator (bit 0) before interpreting memory decode
   * type bits[2:1]; I/O BARs with bit 2 set are still 32-bit I/O resources.
   */
  if (((raw_lo >> PAL_PCI_BAR_MIT_SHIFT) & PAL_PCI_BAR_MIT_MASK) == PAL_PCI_BAR_MIT_IO) {
    out->type         = PAL_PCI_BAR_RES_IO;
    out->raw          = (uint64_t)raw_lo;
    out->decoded_base = (uint64_t)(raw_lo & PAL_PCI_BAR_IO_BASE_MASK);
    return;
  }

  mdt      = (raw_lo >> PAL_PCI_BAR_MDT_SHIFT) & PAL_PCI_BAR_MDT_MASK;
  low_addr = (uint64_t)(raw_lo & PAL_PCI_BAR_MMIO_BASE_MASK);

  if (mdt == PAL_PCI_BAR_MDT_32BIT) {
    out->raw          = (uint64_t)raw_lo;
    out->decoded_base = low_addr;
    out->type         = (out->decoded_base != 0ULL) ? PAL_PCI_BAR_RES_MMIO32 : PAL_PCI_BAR_RES_NONE;
    return;
  }

  if (mdt == PAL_PCI_BAR_MDT_64BIT) {
    out->is_64bit = 1U;
    if ((bar_index + 1U) >= max_bars) {
      out->raw          = (uint64_t)raw_lo;
      out->decoded_base = 0ULL;
      out->type         = PAL_PCI_BAR_RES_RESERVED;
      return;
    }

    out->raw          = (((uint64_t)bars[bar_index + 1U]) << 32) | (uint64_t)raw_lo;
    out->decoded_base = (((uint64_t)bars[bar_index + 1U]) << 32) | low_addr;
    out->type         = (out->decoded_base != 0ULL) ? PAL_PCI_BAR_RES_MMIO64 : PAL_PCI_BAR_RES_NONE;
    return;
  }

  out->raw  = (uint64_t)raw_lo;
  out->type = PAL_PCI_BAR_RES_RESERVED;
}

/**
  @brief  Return non-zero when decoded BAR info represents a valid assigned MMIO range.
**/
static inline uint8_t
pal_pci_bar_is_mmio(const PAL_PCI_BAR_INFO *info)
{
  if (info == NULL)
    return 0U;

  return (uint8_t)(((info->type == PAL_PCI_BAR_RES_MMIO32) ||
                    (info->type == PAL_PCI_BAR_RES_MMIO64)) &&
                   (info->decoded_base != 0ULL));
}

/**
  @brief  Return a human-readable ASCII label for a decoded PCI BAR resource type.
**/
static inline const char *
pal_pci_bar_res_type_str(PAL_PCI_BAR_RES_TYPE type)
{
  switch (type) {
  case PAL_PCI_BAR_RES_IO:
    return "IO";
  case PAL_PCI_BAR_RES_MMIO32:
    return "MMIO32";
  case PAL_PCI_BAR_RES_MMIO64:
    return "MMIO64";
  case PAL_PCI_BAR_RES_RESERVED:
    return "RESERVED";
  case PAL_PCI_BAR_RES_NONE:
  default:
    return "NONE";
  }
}

#endif /* __PAL_PCI_BAR_H__ */
