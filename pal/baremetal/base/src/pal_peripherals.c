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

#include "pal_pcie_enum.h"
#include "pal_common_support.h"
#include "platform_override_struct.h"

extern const PLATFORM_OVERRIDE_UART_INFO_TABLE platform_uart_cfg;
extern const PLATFORM_OVERRIDE_SATA_INFO_TABLE platform_sata_cfg;
extern const PLATFORM_OVERRIDE_MEMORY_INFO_TABLE  platform_mem_cfg;
extern const PCIE_INFO_TABLE platform_pcie_cfg;

#define USB_CLASSCODE   0x0C0300
#define SATA_CLASSCODE  0x010600
#define BAR0            0
#define BAR1            1
#define BAR2            2
#define BAR3            3
#define BAR4            4
#define BAR5            5

uint32_t spcr_baudrate_id[] = {0, 0, 0, 9600, 19200, 0, 57600, 115200};

static uint32_t
pal_peripheral_is_duplicate(PERIPHERAL_INFO_BLOCK *start,
                            PERIPHERAL_INFO_BLOCK *current,
                            uint32_t bdf)
{
  PERIPHERAL_INFO_BLOCK *iter = start;

  while (iter < current) {
    if ((iter->bdf == bdf) && (bdf != 0))
      return 1;
    iter++;
  }

  return 0;
}

/* Record MSI/MSI-X support before a test programs any vectors */
static uint32_t
pal_peripheral_msi_supported(uint32_t bdf)
{
  uint32_t cap, header, remaining = PCIE_CAP_MAX_COUNT;
  uint32_t seg = PCIE_EXTRACT_BDF_SEG(bdf);
  uint32_t bus = PCIE_EXTRACT_BDF_BUS(bdf);
  uint32_t dev = PCIE_EXTRACT_BDF_DEV(bdf);
  uint32_t fn = PCIE_EXTRACT_BDF_FUNC(bdf);

  if (pal_pcie_read_cfg(seg, bus, dev, fn, TYPE01_CPR, &cap))
    return 0;
  cap &= TYPE01_CPR_MASK;

  while (cap != 0) {
    if ((cap < PCIE_CAP_START) || (remaining-- == 0) ||
        pal_pcie_read_cfg(seg, bus, dev, fn, cap, &header))
      return 0;
    if (((header & PCIE_CIDR_MASK) == CID_MSI) ||
        ((header & PCIE_CIDR_MASK) == CID_MSIX))
      return 1;
    cap = (header >> PCIE_NCPR_SHIFT) & TYPE01_CPR_MASK;
  }

  return 0;
}

static void
pal_peripheral_populate_mmio_bars(const uint32_t        *bars,
                                  uint32_t               bar_count,
                                  PERIPHERAL_INFO_BLOCK *info)
{
  uint32_t bar_index;

  for (bar_index = 0U; bar_index < bar_count; bar_index++) {
    uint32_t    bar_lo = bars[bar_index];
    uint32_t    mdt;
    uint64_t    raw_bar;
    uint64_t    decoded_base = 0ULL;
    const char *type_str;

    /* Differentiate I/O vs MMIO first so I/O BARs never populate MMIO base0/base1. */
    if (((bar_lo >> BAR_MIT_SHIFT) & BAR_MIT_MASK) == IO) {
      raw_bar      = (uint64_t)bar_lo;
      decoded_base = (uint64_t)(bar_lo & BAR_IO_MASK);
      pal_print_msg(ACS_PRINT_INFO,
                    "\n       BDF 0x%x BAR%u raw 0x%llx type IO decoded 0x%llx",
                    info->bdf,
                    bar_index,
                    (unsigned long long)raw_bar,
                    (unsigned long long)decoded_base);
      continue;
    }

    mdt = (bar_lo >> BAR_MDT_SHIFT) & BAR_MDT_MASK;
    if (mdt == BITS_32) {
      raw_bar      = (uint64_t)bar_lo;
      decoded_base = (uint64_t)(bar_lo & BAR_MASK);
      type_str     = (decoded_base != 0ULL) ? "MMIO32" : "NONE";
    } else if (mdt == BITS_64) {
      if ((bar_index + 1U) < bar_count) {
        raw_bar      = (((uint64_t)bars[bar_index + 1U]) << 32) | (uint64_t)bar_lo;
        decoded_base = (((uint64_t)bars[bar_index + 1U]) << 32) | (uint64_t)(bar_lo & BAR_MASK);
        type_str     = (decoded_base != 0ULL) ? "MMIO64" : "NONE";
      } else {
        raw_bar      = (uint64_t)bar_lo;
        decoded_base = 0ULL;
        type_str     = "RESERVED";
      }
    } else {
      raw_bar      = (uint64_t)bar_lo;
      decoded_base = 0ULL;
      type_str     = "RESERVED";
    }

    if (raw_bar != 0ULL) {
      pal_print_msg(ACS_PRINT_INFO,
                    "\n       BDF 0x%x BAR%u raw 0x%llx type %s decoded 0x%llx",
                    info->bdf,
                    bar_index,
                    (unsigned long long)raw_bar,
                    type_str,
                    (unsigned long long)decoded_base);
    }

    if (decoded_base != 0ULL) {
      if (info->base0 == 0ULL)
        info->base0 = decoded_base;
      else if (info->base1 == 0ULL)
        info->base1 = decoded_base;
    }

    if (mdt == BITS_64)
      bar_index++;
  }
}

static uint64_t
pal_peripheral_get_pci_mmio_base0(uint32_t bdf)
{
  uint32_t seg = PCIE_EXTRACT_BDF_SEG(bdf);
  uint32_t bus = PCIE_EXTRACT_BDF_BUS(bdf);
  uint32_t dev = PCIE_EXTRACT_BDF_DEV(bdf);
  uint32_t fn  = PCIE_EXTRACT_BDF_FUNC(bdf);
  uint32_t bar_index;

  for (bar_index = 0U; bar_index < TYPE0_MAX_BARS; bar_index++) {
    uint32_t bar_lo = 0U;
    uint32_t mdt;
    uint64_t bar_base;

    pal_pci_cfg_read(seg, bus, dev, fn, BAR0_OFFSET + (4U * bar_index), &bar_lo);
    if (((bar_lo >> BAR_MIT_SHIFT) & BAR_MIT_MASK) != MMIO)
      continue;

    mdt = (bar_lo >> BAR_MDT_SHIFT) & BAR_MDT_MASK;
    if ((mdt == BITS_64) && ((bar_index + 1U) >= TYPE0_MAX_BARS))
      break;

    bar_base = pal_pcie_get_base(bdf, bar_index);
    if (bar_base != 0ULL)
      return bar_base;

    if (mdt == BITS_64)
      bar_index++;
  }

  return 0ULL;
}

static void
pal_peripheral_add_all_pci(PERIPHERAL_INFO_TABLE *peripheralInfoTable,
                           PERIPHERAL_INFO_BLOCK **per_info)
{
  uint32_t ecam_index;
  uint32_t bus;
  uint32_t dev;
  uint32_t func;
  uint32_t seg;
  uint32_t start_bus;
  uint32_t end_bus;
  uint32_t bdf;
  uint32_t vendor_id;
  uint32_t header_value;
  uint32_t class_code;
  uint32_t bar_count;
  uint32_t bar_index;
  uint32_t bars[TYPE0_MAX_BARS];
  PERIPHERAL_INFO_BLOCK *info = *per_info;
  PERIPHERAL_INFO_BLOCK *start = peripheralInfoTable->info;

  for (ecam_index = 0; ecam_index < platform_pcie_cfg.num_entries; ecam_index++) {
    seg = platform_pcie_cfg.block[ecam_index].segment_num;
    start_bus = platform_pcie_cfg.block[ecam_index].start_bus_num;
    end_bus = platform_pcie_cfg.block[ecam_index].end_bus_num;

    for (bus = start_bus; bus <= end_bus; bus++) {
      for (dev = 0; dev < PCIE_MAX_DEV; dev++) {
        for (func = 0; func < PCIE_MAX_FUNC; func++) {
          pal_pci_cfg_read(seg, bus, dev, func, 0, &vendor_id);
          if ((vendor_id == 0x0) || (vendor_id == 0xFFFFFFFF))
            continue;

          bdf = PCIE_CREATE_BDF(seg, bus, dev, func);
          if (pal_peripheral_is_duplicate(start, info, bdf))
            continue;

          pal_pci_cfg_read(seg, bus, dev, func, HEADER_OFFSET, &header_value);
          pal_pci_cfg_read(seg, bus, dev, func, TYPE01_RIDR, &class_code);

          if (PCIE_HEADER_TYPE(header_value) != TYPE0_HEADER)
            continue;

          bar_count = TYPE0_MAX_BARS;

          info->type = PERIPHERAL_TYPE_OTHER;
          info->bdf = bdf;
          info->base0 = 0;
          info->base1 = 0;
          info->width = 0;
          info->irq = 0;
          info->flags = 0;
          info->msi = 0;
          info->msix = 0;
          info->max_pasids = 0;
          info->baud_rate = 0;
          info->interface_type = 0;
          info->platform_type = 0;

          for (bar_index = 0; bar_index < bar_count; bar_index++)
            pal_pci_cfg_read(seg, bus, dev, func, BAR0_OFFSET + (4U * bar_index),
                             &bars[bar_index]);

          pal_peripheral_populate_mmio_bars(bars, bar_count, info);

          pal_print_msg(ACS_PRINT_DEBUG, "\n       BDF is 0x%x", info->bdf);
          pal_print_msg(ACS_PRINT_DEBUG, "\n       Class code is 0x%x", class_code);
          pal_print_msg(ACS_PRINT_DEBUG, "\n       PCI peripheral BAR0 0x%llx BAR1 0x%llx",
                                        info->base0, info->base1);

          peripheralInfoTable->header.num_all++;
          info++;
        }
      }
    }
  }

  *per_info = info;
}

/**
  @brief  This API fills in the PERIPHERAL_INFO_TABLE with information about peripherals
          in the system.

  @param  peripheralInfoTable  - Address where the Peripheral information needs to be filled.

  @return  None
**/
void
pal_peripheral_create_info_table(PERIPHERAL_INFO_TABLE *peripheralInfoTable)
{

  uint32_t   DeviceBdf = 0;
  uint32_t   StartBdf  = 0;
  uint32_t   class_code = 0;
  uint32_t   i = 0;
  uint64_t   uart;
  PERIPHERAL_INFO_BLOCK *per_info = NULL;
  PERIPHERAL_INFO_BLOCK *entry;

  if (peripheralInfoTable == NULL) {
    pal_print_msg(ACS_PRINT_ERR,
                  "\n       Input Peripheral Table Pointer is NULL. Cannot create Peripheral INFO");
    return;
  }

  per_info = peripheralInfoTable->info;

  peripheralInfoTable->header.num_usb = 0;
  peripheralInfoTable->header.num_sata = 0;
  peripheralInfoTable->header.num_uart = 0;
  peripheralInfoTable->header.num_all = 0;
  per_info->base0 = 0;

  // If there is no ECAM region found in the system, skip USB and SATA controllers.
  if (platform_pcie_cfg.num_entries == 0)
    goto UART_CONFIG;

  /* check for any USB Controllers */
  do {

       pal_print_msg(ACS_PRINT_INFO,
                     "\n       Entered USB loop");
       DeviceBdf = pal_pcie_get_bdf(USB_CLASSCODE, StartBdf);
       if (DeviceBdf != 0) {
          per_info->type  = PERIPHERAL_TYPE_USB;
          per_info->base0 = pal_peripheral_get_pci_mmio_base0(DeviceBdf);
          per_info->bdf   = DeviceBdf;
          per_info->platform_type = 0;
          pal_pci_cfg_read(PCIE_EXTRACT_BDF_SEG(DeviceBdf),
                           PCIE_EXTRACT_BDF_BUS(DeviceBdf),
                           PCIE_EXTRACT_BDF_DEV(DeviceBdf),
                           PCIE_EXTRACT_BDF_FUNC(DeviceBdf),
                           TYPE01_RIDR, &class_code);
          pal_print_msg(ACS_PRINT_INFO, "\n       BDF is 0x%x", per_info->bdf);
          pal_print_msg(ACS_PRINT_INFO, "\n       Class code is 0x%x", class_code);
          pal_print_msg(ACS_PRINT_INFO, "\n       Found a USB controller %4x",
                        per_info->base0);
          peripheralInfoTable->header.num_usb++;
          peripheralInfoTable->header.num_all++;
          per_info++;
          i++;
       }
       StartBdf = pal_increment_bus_dev(DeviceBdf);

  } while (DeviceBdf != 0);

  StartBdf = 0;
  /* check for any SATA Controllers */
  do {

       pal_print_msg(ACS_PRINT_INFO,
                     "\n       Entered SATA loop");
       DeviceBdf = pal_pcie_get_bdf(SATA_CLASSCODE, StartBdf);
       if (DeviceBdf != 0) {
          per_info->type  = PERIPHERAL_TYPE_SATA;
          per_info->irq   = platform_sata_cfg.GlobalSystemInterrupt;
          per_info->base0 = pal_peripheral_get_pci_mmio_base0(DeviceBdf);
          per_info->platform_type = 0;
          per_info->bdf   = DeviceBdf;
          pal_pci_cfg_read(PCIE_EXTRACT_BDF_SEG(DeviceBdf),
                           PCIE_EXTRACT_BDF_BUS(DeviceBdf),
                           PCIE_EXTRACT_BDF_DEV(DeviceBdf),
                           PCIE_EXTRACT_BDF_FUNC(DeviceBdf),
                           TYPE01_RIDR, &class_code);
          pal_print_msg(ACS_PRINT_INFO, "\n       BDF is 0x%x", per_info->bdf);
          pal_print_msg(ACS_PRINT_INFO, "\n       Class code is 0x%x", class_code);
          pal_print_msg(ACS_PRINT_INFO,
                        "\n       Found a SATA controller %4x",
                        per_info->base0);
          peripheralInfoTable->header.num_sata++;
          peripheralInfoTable->header.num_all++;
          per_info++;
          i++;
       }
       //Increment and check if we have more controllers
       StartBdf = pal_increment_bus_dev(DeviceBdf);

  } while (DeviceBdf != 0);

UART_CONFIG:
  /* UART details
   * Assumption that UART bdf details is
   * known to platform owner */
  uart = platform_uart_cfg.Address;

  if (uart) {
    per_info->base0 = platform_uart_cfg.BaseAddress.Address;
    per_info->width = 1;
    per_info->irq   = platform_uart_cfg.GlobalSystemInterrupt;
    per_info->type  = PERIPHERAL_TYPE_UART;
    per_info->bdf   = 0;

    if(platform_uart_cfg.PciVendorId != 0xFFFF)
    {
       DeviceBdf = PCIE_CREATE_BDF(platform_uart_cfg.PciSegment, platform_uart_cfg.PciBusNumber,
                                         platform_uart_cfg.PciDeviceNumber, platform_uart_cfg.PciFunctionNumber);
       per_info->bdf = DeviceBdf;
    }

    if (platform_uart_cfg.BaudRate < 8)
        per_info->baud_rate = spcr_baudrate_id[platform_uart_cfg.BaudRate];
    else
         per_info->baud_rate = 0;

    per_info->interface_type = platform_uart_cfg.InterfaceType;
    peripheralInfoTable->header.num_uart++;
    peripheralInfoTable->header.num_all++;
    per_info++;
  }

  if (platform_pcie_cfg.num_entries != 0)
    pal_peripheral_add_all_pci(peripheralInfoTable, &per_info);

  /* Expose MSI/MSI-X support through peripheral info for every PCIe entry */
  for (entry = peripheralInfoTable->info; entry < per_info; entry++) {
    entry->flags &= ~PER_FLAG_MSI_SUPPORTED;
    if (entry->bdf && pal_peripheral_msi_supported(entry->bdf))
      entry->flags |= PER_FLAG_MSI_SUPPORTED;
  }

  per_info->type = 0xFF; //indicate end of table
}

/**
    @brief   Check if PCI device is PCI Express capable

    @param   seg        PCI segment number
    @param   bus        PCI bus address
    @param   dev        PCI device address
    @param   fn         PCI function number

    @return  staus code:
             1: PCIe capable,  0: No PCIe capable
**/
uint32_t pal_peripheral_is_pcie(uint32_t seg, uint32_t bus, uint32_t dev, uint32_t fn)
{

  uint32_t reg_value;
  uint32_t next_cap_offset;
  pal_pcie_read_cfg(seg, bus, dev, fn, TYPE01_CPR, &reg_value);
  next_cap_offset = (reg_value & TYPE01_CPR_MASK);
  while (next_cap_offset)
  {
     pal_pcie_read_cfg(seg, bus, dev, fn, next_cap_offset, &reg_value);
     if ((reg_value & PCIE_CIDR_MASK) == CID_PCIECS)
     {
         pal_print_msg(ACS_PRINT_INFO,
                       "\n       PCIe Capable",
                       0);
         return 1;
     }
     next_cap_offset = ((reg_value >> PCIE_NCPR_SHIFT) & PCIE_NCPR_MASK);
  }

  return 0;
}

/**
  @brief  This API fills in the MEMORY_INFO_TABLE with information about memory in the
          system.

  @param  peripheralInfoTable  - Address where the Peripheral information needs to be filled.

  @return  None
**/
void
pal_memory_create_info_table(MEMORY_INFO_TABLE *memoryInfoTable)
{
    uint32_t index = 0;

    if (memoryInfoTable == NULL) {
        pal_print_msg(ACS_PRINT_ERR,
                      "\nInput Memory Table Pointer is NULL",
                      0);
        return;
    }

    for (index = 0; index < platform_mem_cfg.count; index++)
    {
        memoryInfoTable->info[index].phy_addr = platform_mem_cfg.info[index].phy_addr;
        memoryInfoTable->info[index].virt_addr = platform_mem_cfg.info[index].virt_addr;
        memoryInfoTable->info[index].size = platform_mem_cfg.info[index].size;
        memoryInfoTable->info[index].type = platform_mem_cfg.info[index].type;
    }

    memoryInfoTable->info[index].type      = MEMORY_TYPE_LAST_ENTRY;

}

/**
  @brief  Return the address of unpopulated memory of requested
          instance from the GCD memory map.

  @param  addr      - Address of the unpopulated memory
          instance  - Instance of memory

  @return 0 - SUCCESS
          1 - No unpopulated memory present
          2 - FAILURE
**/
uint64_t
pal_memory_get_unpopulated_addr(uint64_t *addr, uint32_t instance)
{
  uint32_t index = 0;
  uint32_t memory_instance = 0;

  for (index = 0; index < platform_mem_cfg.count; index++)
  {
      if (platform_mem_cfg.info[index].type == MEMORY_TYPE_NOT_POPULATED)
      {
          if (memory_instance == instance)
          {
              *addr =  platform_mem_cfg.info[index].virt_addr;
              pal_print_msg(ACS_PRINT_INFO,
                            "\n       Unpopulated region with base address 0x%lX found",
                            *addr);
              return MEM_MAP_SUCCESS;
          }

          memory_instance++;
      }
  }

  return MEM_MAP_NO_MEM;
}
