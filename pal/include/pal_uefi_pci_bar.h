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

#ifndef __PAL_UEFI_PCI_BAR_H__
#define __PAL_UEFI_PCI_BAR_H__

#include "pal_pci_bar.h"
#include "pal_print.h"

/**
  @brief  Query EFI_PCI_IO_PROTOCOL->GetBarAttributes() for a translated host
          aperture associated with a PCI I/O BAR.

  @param  Pci                 Pointer to EFI_PCI_IO_PROTOCOL instance.
  @param  bar_index           Zero-based BAR index.
  @param  translated_aperture Receives non-zero translated CPU aperture if active.

  @return TRUE when an active I/O BAR has a non-zero translated host aperture.
**/
static inline BOOLEAN
pal_uefi_get_io_host_aperture(EFI_PCI_IO_PROTOCOL *Pci,
                              UINT32               bar_index,
                              UINT64              *translated_aperture)
{
  EFI_STATUS                         Status;
  VOID                              *Resources = NULL;
  EFI_ACPI_ADDRESS_SPACE_DESCRIPTOR *Desc;

  if (translated_aperture == NULL)
    return FALSE;

  *translated_aperture = 0ULL;
  if ((Pci == NULL) || (Pci->GetBarAttributes == NULL))
    return FALSE;

  Status = Pci->GetBarAttributes(Pci, (UINT8)bar_index, NULL, &Resources);
  if (EFI_ERROR(Status) || (Resources == NULL))
    return FALSE;

  Desc = (EFI_ACPI_ADDRESS_SPACE_DESCRIPTOR *)Resources;
  if ((Desc->Desc == ACPI_ADDRESS_SPACE_DESCRIPTOR) &&
      (Desc->ResType == ACPI_ADDRESS_SPACE_TYPE_IO) &&
      (Desc->AddrLen != 0ULL) &&
      (Desc->AddrTranslationOffset != 0ULL)) {
    *translated_aperture = Desc->AddrRangeMin + Desc->AddrTranslationOffset;
  }

  if ((gBS != NULL) && (gBS->FreePool != NULL))
    gBS->FreePool(Resources);
  return (*translated_aperture != 0ULL) ? TRUE : FALSE;
}

/**
  @brief  Normalize PCI BAR registers for a UEFI Type 0 endpoint and record
          valid non-zero MMIO bases into info->base0 and info->base1 while
          handling I/O and unassigned/attribute-only BARs separately.

  @param  Pci        Optional EFI_PCI_IO_PROTOCOL handle for BAR attribute queries.
  @param  bars       Pointer to Type 0 BAR array.
  @param  bar_count  Number of 32-bit BAR entries in bars.
  @param  info       Peripheral info entry whose base0/base1 fields are updated.
**/
static inline VOID
pal_uefi_populate_pci_mmio_bars(EFI_PCI_IO_PROTOCOL   *Pci,
                                const UINT32          *bars,
                                UINT32                 bar_count,
                                PERIPHERAL_INFO_BLOCK *info)
{
  UINT32 bar_index;

  if ((bars == NULL) || (info == NULL))
    return;

  for (bar_index = 0U; bar_index < bar_count; bar_index++) {
    PAL_PCI_BAR_INFO bar_info;
    UINT64           host_aperture = 0ULL;

    pal_pci_decode_bar(bars, bar_index, bar_count, &bar_info);

    if (bar_info.type == PAL_PCI_BAR_RES_IO) {
      /*
       * Keep PCI I/O BARs separate from the MMIO base0/base1 list so raw I/O
       * port encodings (e.g. 0x1, 0x5) never participate in MMIO spacing checks.
       */
      if (pal_uefi_get_io_host_aperture(Pci, bar_index, &host_aperture)) {
        pal_print_msg(ACS_PRINT_INFO,
                      "\n       BDF 0x%x BAR%u raw 0x%llx type %a decoded 0x%llx aperture 0x%llx",
                      info->bdf,
                      bar_index,
                      (UINT64)bar_info.raw,
                      pal_pci_bar_res_type_str(bar_info.type),
                      (UINT64)bar_info.decoded_base,
                      host_aperture);
      } else {
        pal_print_msg(ACS_PRINT_INFO,
                      "\n       BDF 0x%x BAR%u raw 0x%llx type %a decoded 0x%llx",
                      info->bdf,
                      bar_index,
                      (UINT64)bar_info.raw,
                      pal_pci_bar_res_type_str(bar_info.type),
                      (UINT64)bar_info.decoded_base);
      }
      continue;
    }

    if (bar_info.raw != 0ULL) {
      pal_print_msg(ACS_PRINT_INFO,
                    "\n       BDF 0x%x BAR%u raw 0x%llx type %a decoded 0x%llx",
                    info->bdf,
                    bar_index,
                    (UINT64)bar_info.raw,
                    pal_pci_bar_res_type_str(bar_info.type),
                    (UINT64)bar_info.decoded_base);
    }

    if (pal_pci_bar_is_mmio(&bar_info)) {
      if (info->base0 == 0ULL)
        info->base0 = bar_info.decoded_base;
      else if (info->base1 == 0ULL)
        info->base1 = bar_info.decoded_base;
    }

    if (bar_info.is_64bit)
      bar_index++;
  }
}

#endif /* __PAL_UEFI_PCI_BAR_H__ */
