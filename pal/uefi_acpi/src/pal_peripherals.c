/** @file
 * Copyright (c) 2016-2018, 2020-2026, Arm Limited or its affiliates. All rights reserved.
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

#include <Uefi.h>
#include <PiDxe.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DxeServicesTableLib.h>

#include <Protocol/AcpiTable.h>
#include <Protocol/PciIo.h>
#include "Include/IndustryStandard/Acpi61.h"
#include "Include/IndustryStandard/Pci22.h"
#include "Include/IndustryStandard/SerialPortConsoleRedirectionTable.h"

#include "pal_uefi.h"
#include "pcie_enum.h"
#include "platform_override.h"

#define USB_CLASSCODE   0x0C0300
#define SATA_CLASSCODE  0x010600
#define BAR0            0
#define BAR1            1
#define BAR2            2

UINT32 spcr_baudrate_id[] = {0, 0, 0, 9600, 19200, 0, 57600, 115200};
UINT64
pal_get_spcr_ptr();

STATIC
BOOLEAN
pal_peripheral_is_duplicate(PERIPHERAL_INFO_BLOCK *start,
                            PERIPHERAL_INFO_BLOCK *current,
                            UINT32 bdf)
{
  PERIPHERAL_INFO_BLOCK *iter = start;

  while (iter < current) {
    if ((iter->bdf == bdf) && (bdf != 0))
      return TRUE;
    iter++;
  }

  return FALSE;
}

STATIC
BOOLEAN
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

STATIC
VOID
pal_peripheral_populate_mmio_bars(EFI_PCI_IO_PROTOCOL   *Pci,
                                  const UINT32          *bars,
                                  UINT32                 bar_count,
                                  PERIPHERAL_INFO_BLOCK *info)
{
  UINT32 bar_index;

  for (bar_index = 0U; bar_index < bar_count; bar_index++) {
    UINT32       bar_lo = bars[bar_index];
    UINT32       mdt;
    UINT64       raw_bar;
    UINT64       decoded_base = 0ULL;
    const CHAR8 *type_str;

    /* Differentiate I/O vs MMIO first so I/O BARs never populate MMIO base0/base1. */
    if (((bar_lo >> BAR_MIT_SHIFT) & BAR_MIT_MASK) == IO) {
      UINT64 host_aperture = 0ULL;

      raw_bar      = (UINT64)bar_lo;
      decoded_base = (UINT64)(bar_lo & BAR_IO_MASK);
      if (pal_uefi_get_io_host_aperture(Pci, bar_index, &host_aperture)) {
        pal_print_msg(ACS_PRINT_INFO,
                      "\n       BDF 0x%x BAR%u raw 0x%llx type IO decoded 0x%llx aperture 0x%llx",
                      info->bdf,
                      bar_index,
                      raw_bar,
                      decoded_base,
                      host_aperture);
      } else {
        pal_print_msg(ACS_PRINT_INFO,
                      "\n       BDF 0x%x BAR%u raw 0x%llx type IO decoded 0x%llx",
                      info->bdf,
                      bar_index,
                      raw_bar,
                      decoded_base);
      }
      continue;
    }

    mdt = (bar_lo >> BAR_MDT_SHIFT) & BAR_MDT_MASK;
    if (mdt == BITS_32) {
      raw_bar      = (UINT64)bar_lo;
      decoded_base = (UINT64)(bar_lo & BAR_MASK);
      type_str     = (decoded_base != 0ULL) ? "MMIO32" : "NONE";
    } else if (mdt == BITS_64) {
      if ((bar_index + 1U) < bar_count) {
        raw_bar      = (((UINT64)bars[bar_index + 1U]) << 32) | (UINT64)bar_lo;
        decoded_base = (((UINT64)bars[bar_index + 1U]) << 32) | (UINT64)(bar_lo & BAR_MASK);
        type_str     = (decoded_base != 0ULL) ? "MMIO64" : "NONE";
      } else {
        raw_bar      = (UINT64)bar_lo;
        decoded_base = 0ULL;
        type_str     = "RESERVED";
      }
    } else {
      raw_bar      = (UINT64)bar_lo;
      decoded_base = 0ULL;
      type_str     = "RESERVED";
    }

    if (raw_bar != 0ULL) {
      pal_print_msg(ACS_PRINT_INFO,
                    "\n       BDF 0x%x BAR%u raw 0x%llx type %a decoded 0x%llx",
                    info->bdf,
                    bar_index,
                    raw_bar,
                    type_str,
                    decoded_base);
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

STATIC
UINT64
pal_peripheral_get_pci_mmio_base0(UINT32 bdf)
{
  EFI_STATUS           Status;
  EFI_PCI_IO_PROTOCOL *Pci;
  UINTN                HandleCount;
  EFI_HANDLE          *HandleBuffer;
  UINTN                Seg, Bus, Dev, Func;
  UINTN                Index;
  PCI_TYPE_GENERIC     PciHeader;
  UINT32               bars[TYPE0_MAX_BARS];
  UINT32               bar_count = 0U;
  UINT32               bar_index;
  UINT32               InputSeg  = PCIE_EXTRACT_BDF_SEG(bdf);
  UINT32               InputBus  = PCIE_EXTRACT_BDF_BUS(bdf);
  UINT32               InputDev  = PCIE_EXTRACT_BDF_DEV(bdf);
  UINT32               InputFunc = PCIE_EXTRACT_BDF_FUNC(bdf);
  BOOLEAN              found = FALSE;

  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiPciIoProtocolGuid, NULL,
                                    &HandleCount, &HandleBuffer);
  if (EFI_ERROR (Status))
    return 0;

  for (Index = 0; Index < HandleCount; Index++) {
    Status = gBS->HandleProtocol (HandleBuffer[Index], &gEfiPciIoProtocolGuid, (VOID **)&Pci);
    if (EFI_ERROR (Status))
      continue;

    Status = Pci->GetLocation (Pci, &Seg, &Bus, &Dev, &Func);
    if (EFI_ERROR (Status))
      continue;

    if ((Seg == InputSeg) && (Bus == InputBus) && (Dev == InputDev) && (Func == InputFunc)) {
      Status = Pci->Pci.Read (Pci, EfiPciIoWidthUint32, 0,
                              sizeof (PciHeader) / sizeof (UINT32), &PciHeader);
      if (!EFI_ERROR (Status)) {
        bar_count = ((PciHeader.Device.Hdr.HeaderType & HEADER_LAYOUT_CODE) == HEADER_TYPE_DEVICE) ?
                    TYPE0_MAX_BARS : TYPE1_MAX_BARS;
        for (bar_index = 0U; bar_index < bar_count; bar_index++)
          bars[bar_index] = PciHeader.Device.Device.Bar[bar_index];
        found = TRUE;
      }
      break;
    }
  }

  pal_mem_free(HandleBuffer);
  if (!found)
    return 0;

  for (bar_index = 0U; bar_index < bar_count; bar_index++) {
    UINT32 bar_lo = bars[bar_index];
    UINT32 mdt;
    UINT64 bar_base;

    if (((bar_lo >> BAR_MIT_SHIFT) & BAR_MIT_MASK) != MMIO)
      continue;

    mdt = (bar_lo >> BAR_MDT_SHIFT) & BAR_MDT_MASK;
    if ((mdt == BITS_64) && ((bar_index + 1U) >= bar_count))
      break;

    bar_base = palPcieGetBase(bdf, bar_index);
    if (bar_base != 0ULL)
      return bar_base;

    if (mdt == BITS_64)
      bar_index++;
  }

  return 0;
}

STATIC
VOID
pal_peripheral_add_all_pci(PERIPHERAL_INFO_TABLE *peripheralInfoTable,
                           PERIPHERAL_INFO_BLOCK **per_info)
{
  EFI_STATUS            Status;
  EFI_PCI_IO_PROTOCOL   *Pci;
  EFI_HANDLE            *HandleBuffer;
  UINTN                 HandleCount;
  UINTN                 Index;
  UINTN                 Seg, Bus, Dev, Func;
  UINT32                bar_count;
  UINT32                DeviceBdf;
  UINT32                *bars;
  UINT32                class_code;
  PCI_TYPE_GENERIC      PciHeader;
  PERIPHERAL_INFO_BLOCK *info = *per_info;
  PERIPHERAL_INFO_BLOCK *start = peripheralInfoTable->info;

  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiPciIoProtocolGuid, NULL,
                                    &HandleCount, &HandleBuffer);
  if (EFI_ERROR (Status)) {
    pal_print_msg(ACS_PRINT_ERR, "\n       No PCI devices found while populating peripheral table");
    return;
  }

  for (Index = 0; Index < HandleCount; Index++) {
    Status = gBS->HandleProtocol (HandleBuffer[Index], &gEfiPciIoProtocolGuid, (VOID **)&Pci);
    if (EFI_ERROR (Status))
      continue;

    Status = Pci->GetLocation (Pci, &Seg, &Bus, &Dev, &Func);
    if (EFI_ERROR (Status))
      continue;

    DeviceBdf = (UINT32)PCIE_CREATE_BDF(Seg, Bus, Dev, Func);

    if (pal_peripheral_is_duplicate(start, info, DeviceBdf))
      continue;

    Status = Pci->Pci.Read (Pci, EfiPciIoWidthUint32, 0,
                            sizeof (PciHeader)/sizeof (UINT32), &PciHeader);
    if (EFI_ERROR (Status))
      continue;

    /* We only want endpoint functions (header type = device) */
    if ((PciHeader.Device.Hdr.HeaderType & HEADER_LAYOUT_CODE) != HEADER_TYPE_DEVICE)
      continue;

    bars = PciHeader.Device.Device.Bar;
    bar_count = TYPE0_MAX_BARS;
    class_code = ((PciHeader.Device.Hdr.ClassCode[2] << 16) |
                  (PciHeader.Device.Hdr.ClassCode[1] << 8)  |
                  PciHeader.Device.Hdr.ClassCode[0]);

    info->type = PERIPHERAL_TYPE_OTHER;
    info->bdf = DeviceBdf;
    info->platform_type = PLATFORM_TYPE_ACPI;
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

    pal_peripheral_populate_mmio_bars(Pci, bars, bar_count, info);

    pal_print_msg(ACS_PRINT_INFO, "\n       BDF is 0x%x", info->bdf);
    pal_print_msg(ACS_PRINT_INFO, "\n       Class code is 0x%x", class_code);
    pal_print_msg(ACS_PRINT_INFO, "\n       PCI peripheral BAR0 0x%llx BAR1 0x%llx",
                                            info->base0, info->base1);

    peripheralInfoTable->header.num_all++;
    info++;
  }

  pal_mem_free(HandleBuffer);
  *per_info = info;
}

/**
  @brief  This API fills in the PERIPHERAL_INFO_TABLE with information about peripherals
          in the system. This is achieved by parsing the ACPI - SPCR table and PCIe config space.

  @param  peripheralInfoTable  - Address where the Peripheral information needs to be filled.

  @return  None
**/
VOID
pal_peripheral_create_info_table(PERIPHERAL_INFO_TABLE *peripheralInfoTable)
{
  UINT32   DeviceBdf = 0;
  UINT32   StartBdf  = 0;
  PERIPHERAL_INFO_BLOCK *per_info = NULL;
  EFI_ACPI_SERIAL_PORT_CONSOLE_REDIRECTION_TABLE *spcr = NULL;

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

  /* check for any USB Controllers */
  do {

       DeviceBdf = palPcieGetBdf(USB_CLASSCODE, StartBdf);
       if (DeviceBdf != 0) {
          per_info->type  = PERIPHERAL_TYPE_USB;
          per_info->base0 = pal_peripheral_get_pci_mmio_base0(DeviceBdf);
          per_info->bdf   = DeviceBdf;
          per_info->irq   = 0;
          per_info->platform_type = PLATFORM_TYPE_ACPI;
          pal_print_msg(ACS_PRINT_INFO,
                        "\n       Found a USB controller %4x",
                        per_info->base0);
          peripheralInfoTable->header.num_usb++;
          peripheralInfoTable->header.num_all++;
          per_info++;
       }
       StartBdf = incrementBusDev(DeviceBdf);

  } while (DeviceBdf != 0);

  StartBdf = 0;
  /* check for any SATA Controllers */
  do {

       DeviceBdf = palPcieGetBdf(SATA_CLASSCODE, StartBdf);
       if (DeviceBdf != 0) {
          per_info->type  = PERIPHERAL_TYPE_SATA;
          per_info->base0 = pal_peripheral_get_pci_mmio_base0(DeviceBdf);
          per_info->bdf   = DeviceBdf;
          per_info->irq   = 0;
          per_info->platform_type = PLATFORM_TYPE_ACPI;
          pal_print_msg(ACS_PRINT_INFO,
                        "\n       Found a SATA controller %4x",
                        per_info->base0);
          peripheralInfoTable->header.num_sata++;
          peripheralInfoTable->header.num_all++;
          per_info++;
       }
       //Increment and check if we have more controllers
       StartBdf = incrementBusDev(DeviceBdf);

  } while (DeviceBdf != 0);

  /* Search for a SPCR table in the system to get the UART details */
  spcr = (EFI_ACPI_SERIAL_PORT_CONSOLE_REDIRECTION_TABLE *)pal_get_spcr_ptr();

  if (spcr) {
    peripheralInfoTable->header.num_uart++;
    peripheralInfoTable->header.num_all++;
    per_info->base0 = spcr->BaseAddress.Address;
    per_info->width = 1 << (spcr->BaseAddress.AccessSize + 2);  // Convert GAS to 8/16/32
    per_info->irq   = spcr->GlobalSystemInterrupt;
    per_info->type  = PERIPHERAL_TYPE_UART;
    per_info->bdf   = 0;

    if (spcr->BaudRate < 8)
        per_info->baud_rate = spcr_baudrate_id[spcr->BaudRate];
    else
         per_info->baud_rate = 0;

    per_info->interface_type = spcr->InterfaceType;
    per_info++;
  }
  else {
    pal_print_msg(ACS_PRINT_DEBUG,
                  "\n       WARNING:SPCR acpi table not found",
                  0);
    pal_print_msg(ACS_PRINT_DEBUG,
                  "\n       UEFI console setting must be set to serial",
                  0);
  }

  if (PLATFORM_GENERIC_UART_BASE) {
    peripheralInfoTable->header.num_uart++;
    peripheralInfoTable->header.num_all++;
    per_info->base0 = PLATFORM_GENERIC_UART_BASE;
    per_info->irq   = PLATFORM_GENERIC_UART_INTID;
    per_info->type  = PERIPHERAL_TYPE_UART;
    per_info++;
  }

  pal_peripheral_add_all_pci(peripheralInfoTable, &per_info);
  per_info->type = 0xFF; //indicate end of table

}


/**
  @brief  Check if the memory type is reserved for UEFI

  @param  EFI_MEMORY_TYPE  - Type of UEFI memory.

  @return  true   if memory reserved for UEFI usage
           false  otherwise
**/
BOOLEAN
IsUefiMemory(EFI_MEMORY_TYPE type)
{

  switch(type) {
    case  EfiReservedMemoryType:
    case  EfiLoaderCode:
    case  EfiLoaderData:
    case  EfiBootServicesCode:
    case  EfiBootServicesData:
    case  EfiRuntimeServicesCode:
    case  EfiRuntimeServicesData:
    case  EfiACPIReclaimMemory:
    case  EfiACPIMemoryNVS:
      return TRUE;
    default:
      return FALSE;
  }

}

/**
  @brief  Check if the memory type is normal

  @param  EFI_MEMORY_TYPE  - Type of UEFI memory.

  @return  true   if memory is normal
           false  otherwise
**/
BOOLEAN
IsNormalMemory(EFI_MEMORY_TYPE type)
{

  switch(type) {
    case EfiConventionalMemory:
      return TRUE;
    default:
      return FALSE;
  }

}

/**
  @brief  Check if the memory type is device

  @param  EFI_MEMORY_TYPE  - Type of UEFI memory.

  @return  true   if memory is device
           false  otherwise
**/
BOOLEAN
IsDeviceMemory(EFI_MEMORY_TYPE type)
{

  switch(type) {
    case  EfiMemoryMappedIO:
    case  EfiMemoryMappedIOPortSpace:
      return TRUE;
    default:
      return FALSE;
  }
}

/**
  @brief  Check if the memory type is persistent

  @param  EFI_MEMORY_TYPE  - Type of UEFI memory.

  @return  true   if memory is persistent
           false  otherwise
**/
BOOLEAN
IsPersistentMemory(EFI_MEMORY_TYPE type)
{

  switch(type) {
    case  EfiPersistentMemory:
      return TRUE;
    default:
      return FALSE;
  }
}


/**
  @brief  This API fills in the MEMORY_INFO_TABLE with information about memory in the
          system. This is achieved by parsing the UEFI memory map.

  @param  memory_info_table Address where the memory info table is created

  @return  None
**/
VOID
pal_memory_create_info_table(MEMORY_INFO_TABLE *memoryInfoTable)
{

  UINTN                 MemoryMapSize;
  EFI_MEMORY_DESCRIPTOR *MemoryMap = NULL;
  EFI_MEMORY_DESCRIPTOR *MemoryMapPtr = NULL;
  EFI_PHYSICAL_ADDRESS  Address;
  UINTN                 MapKey;
  UINTN                 DescriptorSize;
  UINT32                DescriptorVersion;
  UINTN                 Pages;
  EFI_STATUS            Status;
  UINT32                Index, i = 0;

  if (memoryInfoTable == NULL) {
    pal_print_msg(ACS_PRINT_ERR,
                  "\n       Input Memory Table Pointer is NULL. Cannot create Memory INFO");
    return;
  }

// Retrieve the UEFI Memory Map

  MemoryMap = NULL;
  MemoryMapSize = 0;
  Status = gBS->GetMemoryMap (&MemoryMapSize, MemoryMap, &MapKey, &DescriptorSize, &DescriptorVersion);
  if (Status == EFI_BUFFER_TOO_SMALL) {
    // The UEFI specification advises to allocate more memory for the MemoryMap buffer between successive
    // calls to GetMemoryMap(), since allocation of the new buffer may potentially increase memory map size.
    Pages = EFI_SIZE_TO_PAGES (MemoryMapSize) + 1;
    gBS->AllocatePages (AllocateAnyPages, EfiBootServicesData, Pages, &Address);
    MemoryMap = (EFI_MEMORY_DESCRIPTOR *)Address;
    if (MemoryMap == NULL) {
      Status = EFI_OUT_OF_RESOURCES;
      return;
    }
    MemoryMapSize = EFI_PAGES_TO_SIZE (Pages);
    Status = gBS->GetMemoryMap (&MemoryMapSize, MemoryMap, &MapKey, &DescriptorSize, &DescriptorVersion);
  }

  // Go through the list and add the reserved region to the Device Tree
  if (!EFI_ERROR (Status)) {
    MemoryMapPtr = MemoryMap;
    for (Index = 0; Index < (MemoryMapSize / DescriptorSize); Index++) {
          pal_print_msg(ACS_PRINT_INFO,
                        "\n       Reserved region of type %d [0x%lX, 0x%lX]",
                        MemoryMapPtr->Type,
                        (UINTN)MemoryMapPtr->PhysicalStart,
                        (UINTN)(MemoryMapPtr->PhysicalStart +
                                MemoryMapPtr->NumberOfPages * EFI_PAGE_SIZE));
      if (IsUefiMemory ((EFI_MEMORY_TYPE)MemoryMapPtr->Type)) {
        memoryInfoTable->info[i].type      = MEMORY_TYPE_RESERVED;
      } else {
        if (IsNormalMemory ((EFI_MEMORY_TYPE)MemoryMapPtr->Type)) {
          memoryInfoTable->info[i].type      = MEMORY_TYPE_NORMAL;
        } else {
          if (IsDeviceMemory ((EFI_MEMORY_TYPE)MemoryMapPtr->Type)) {
            memoryInfoTable->info[i].type      = MEMORY_TYPE_DEVICE;
          } else {
            if (IsPersistentMemory ((EFI_MEMORY_TYPE)MemoryMapPtr->Type)) {
              memoryInfoTable->info[i].type      = MEMORY_TYPE_PERSISTENT;
            } else {
                memoryInfoTable->info[i].type      = MEMORY_TYPE_NOT_POPULATED;
            }
          }
        }
      }
      memoryInfoTable->info[i].phy_addr  = MemoryMapPtr->PhysicalStart;
      memoryInfoTable->info[i].virt_addr = MemoryMapPtr->VirtualStart;
      memoryInfoTable->info[i].size      = (MemoryMapPtr->NumberOfPages * EFI_PAGE_SIZE);
      i++;
      if (i >= MEM_INFO_TBL_MAX_ENTRY) {
        pal_print_msg(ACS_PRINT_DEBUG,
                      "\n       Memory Info tbl limit exceeded, Skipping remaining",
                      0);
        break;
      }

      MemoryMapPtr = (EFI_MEMORY_DESCRIPTOR*)((UINTN)MemoryMapPtr + DescriptorSize);
    }
    memoryInfoTable->info[i].type      = MEMORY_TYPE_LAST_ENTRY;
  }

}

/**
  @brief  Return the address of unpopulated memory of requested
          instance from the GCD memory map.

  @param  addr      - Address of the unpopulated memory
          instance  - Instance of memory

  @return  EFI_STATUS
**/
UINT64
pal_memory_get_unpopulated_addr(UINT64 *addr, UINT32 instance)
{
  EFI_STATUS                        Status;
  EFI_GCD_MEMORY_SPACE_DESCRIPTOR  *MemorySpaceMap = NULL;
  UINT32                            Index;
  UINTN                             NumberOfDescriptors;
  UINT32                            Memory_instance = 0;

  /* Get the Global Coherency Domain Memory Space map table */
  Status = gDS->GetMemorySpaceMap(&NumberOfDescriptors, &MemorySpaceMap);
  if (Status != EFI_SUCCESS)
  {
    pal_print_msg(ACS_PRINT_ERR,
                  "\n       Failed to get GCD memory with error: %x",
                  Status);
    if (Status == EFI_NO_MAPPING)
    {
        return MEM_MAP_NO_MEM;
    }

    return MEM_MAP_FAILURE;
  }

  for (Index = 0; Index < NumberOfDescriptors; Index++, MemorySpaceMap++)
  {
    if (MemorySpaceMap->GcdMemoryType == EfiGcdMemoryTypeNonExistent)
    {
      if (Memory_instance == instance)
      {
        *addr = MemorySpaceMap->BaseAddress;
        if (*addr == 0)
          continue;

        pal_print_msg(ACS_PRINT_INFO,
                      "\n       Unpopulated region with base address 0x%lX found",
                      *addr);
        return MEM_MAP_SUCCESS;
      }

      Memory_instance++;
    }
  }

  return PCIE_NO_MAPPING;
}

/**
  @brief  Platform specific code for UART initialisation

  @param   None
  @return  None
**/
VOID
pal_peripheral_uart_setup(VOID)
{
  return;
}
