/** @file
 * Copyright (c) 2016-2026, Arm Limited or its affiliates. All rights reserved.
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

#ifndef __PAL_UEFI_H__
#define __PAL_UEFI_H__

#include "pal_status.h"
#include "pal_print.h"

/* include ACPI specification headers */
#include "Include/Guid/Acpi.h"
#include <Protocol/AcpiTable.h>
#include "Include/IndustryStandard/Acpi.h"
#include "Include/IndustryStandard/Tpm20.h"
#include "Include/IndustryStandard/Tpm2Acpi.h"

typedef struct _EFI_PCI_IO_PROTOCOL EFI_PCI_IO_PROTOCOL;

#define PLATFORM_TIMEOUT_MEDIUM 0x1000

UINT64 pal_get_acpi_table_ptr(UINT32 table_signature);

extern VOID* g_acs_log_file_handle;
extern UINT32 g_curr_module;
extern UINT32 g_enable_module;
VOID pal_warn_not_implemented(const CHAR8 *api_name);

#define PCIE_SUCCESS            0x00000000  /* Operation completed successfully */
#define PCIE_NO_MAPPING         0x10000001  /* A mapping to a Function does not exist */
#define PCIE_CAP_NOT_FOUND      0x10000010  /* The specified capability was not found */
#define PCIE_UNKNOWN_RESPONSE   0xFFFFFFFF  /* Function not found or UR response from completer */

#define MEM_OFFSET_SMALL        0x10    /* Memory Offset from BAR base value that can be accesed*/

#define TYPE0_MAX_BARS  6
#define TYPE1_MAX_BARS  2

/* BAR registrer masks */
#define BAR_MIT_MASK    0x1
#define BAR_MDT_MASK    0x3
#define BAR_MT_MASK     0x1
#define BAR_BASE_MASK   0xfffffff
#ifndef BAR_MASK
#define BAR_MASK        0xFFFFFFF0
#endif
#define BAR_IO_MASK     0xFFFFFFFC

/* BAR register shifts */
#define BAR_MIT_SHIFT   0
#define BAR_MDT_SHIFT   1
#define BAR_MT_SHIFT    3
#define BAR_BASE_SHIFT  4

/* smbios defines */
#define SMBIOS_OBTAIN_PROCESSOR_FAMILY2 0xFE
#define SMBIOS_OBTAIN_CORE_COUNT2       0xFF

typedef enum {
  MMIO = 0,
  IO = 1
} BAR_MEM_INDICATOR_TYPE;

typedef enum {
  BITS_32 = 0,
  BITS_64 = 2
} BAR_MEM_DECODE_TYPE;

typedef struct {
  UINT64   Arg0;
  UINT64   Arg1;
  UINT64   Arg2;
  UINT64   Arg3;
  UINT64   Arg4;
  UINT64   Arg5;
  UINT64   Arg6;
  UINT64   Arg7;
} ARM_SMC_ARGS;

/**
  Conduits for service calls (SMC vs HVC).
**/
#define CONDUIT_SMC       0
#define CONDUIT_HVC       1
#define CONDUIT_UNKNOWN  -1
#define CONDUIT_NONE     -2
#define CONDUIT_NO_TABLE -3

typedef struct {
  UINT32 num_of_pe;
}PE_INFO_HDR;

#define DEFAULT_CACHE_IDX 0xFFFFFFFF
#define MAX_L1_CACHE_RES 2 /* Generally PE Level 1 have a data and a instruction cache */

/**
  @brief  structure instance for PE entry
**/

typedef struct {
  UINT32   pe_num;      ///< PE Index
  UINT32   attr;        ///< PE attributes
  UINT64   mpidr;       ///< PE MPIDR
  UINT32   pmu_gsiv;    ///< PMU Interrupt ID
  UINT32   gmain_gsiv;  ///< GIC Maintenance Interrupt ID
  UINT32   acpi_proc_uid;                 /* ACPI Processor UID */
  UINT32   level_1_res[MAX_L1_CACHE_RES]; /* index of level 1 cache(s) in cache_info_table */
  UINT32   trbe_interrupt;                /* TRBE Interrupt */
}PE_INFO_ENTRY;

typedef struct {
  PE_INFO_HDR    header;
  PE_INFO_ENTRY  pe_info[];
}PE_INFO_TABLE;

/**
  @brief  MMU configuration structure for secondary PE initialization
          This structure holds the primary PE's MMU configuration which
          is used to enable MMU/caches on secondary PEs.
**/
typedef struct {
  UINT64 ttbr0;      ///< Translation Table Base Register 0
  UINT64 ttbr1;      ///< Translation Table Base Register 1
  UINT64 tcr;        ///< Translation Control Register
  UINT64 mair;       ///< Memory Attribute Indirection Register
  UINT64 sctlr;      ///< System Control Register
  UINT32 current_el; ///< Current Exception Level (1 or 2)
  UINT32 reserved;   ///< Reserved for alignment
} PE_MMU_CONFIG;

/**
  @brief  Instance of smbios type 4 processor info
**/
typedef struct {
  UINT16 processor_family;
  UINT16 core_count;
} PE_SMBIOS_TYPE4_INFO;

/**
  @brief  Instance of smbios info
**/
typedef struct {
  UINT32 slot_count;
  PE_SMBIOS_TYPE4_INFO type4_info[];
} PE_SMBIOS_PROCESSOR_INFO_TABLE;

VOID     pal_pe_data_cache_ops_by_va(UINT64 addr, UINT32 type);

#define CLEAN_AND_INVALIDATE  0x1
#define CLEAN                 0x2
#define INVALIDATE            0x3
#define CLEAN_POC             0x4

typedef struct {
  UINT32   gic_version;
  UINT32   num_gicd;
  UINT32   num_gicc_rd;
  UINT32   num_gicr_rd;
  UINT32   num_its;
  UINT32   num_msi_frame;
  UINT32   num_gich;
}GIC_INFO_HDR;

typedef enum {
  ENTRY_TYPE_CPUIF = 0x1000,
  ENTRY_TYPE_GICD,
  ENTRY_TYPE_GICC_GICRD,
  ENTRY_TYPE_GICR_GICRD,
  ENTRY_TYPE_GICITS,
  ENTRY_TYPE_GIC_MSI_FRAME,
  ENTRY_TYPE_GICH
}GIC_INFO_TYPE_e;

/* Interrupt Trigger Type */
typedef enum {
  INTR_TRIGGER_INFO_LEVEL_LOW,
  INTR_TRIGGER_INFO_LEVEL_HIGH,
  INTR_TRIGGER_INFO_EDGE_FALLING,
  INTR_TRIGGER_INFO_EDGE_RISING
}INTR_TRIGGER_INFO_TYPE_e;

/**
  @brief  structure instance for GIC entry
**/
typedef struct {
  UINT32 type;
  UINT64 base;
  UINT32 entry_id;  /* This entry_id is used to tell component ID */
  UINT64 length;  /* This length is only used in case of Re-Distributor Range Address length */
  UINT32 flags;
  UINT32 spi_count;
  UINT32 spi_base;
}GIC_INFO_ENTRY;

/**
  @brief  GIC Information Table
**/
typedef struct {
  GIC_INFO_HDR   header;
  GIC_INFO_ENTRY gic_info[];  ///< Array of Information blocks - instantiated for each GIC type
}GIC_INFO_TABLE;

typedef struct {
  UINT32 s_el1_timer_flag;
  UINT32 ns_el1_timer_flag;
  UINT32 el2_timer_flag;
  UINT32 el2_virt_timer_flag;
  UINT32 s_el1_timer_gsiv;
  UINT32 ns_el1_timer_gsiv;
  UINT32 el2_timer_gsiv;
  UINT32 virtual_timer_flag;
  UINT32 virtual_timer_gsiv;
  UINT32 el2_virt_timer_gsiv;
  UINT32 num_platform_timer;
  UINT32 num_watchdog;
  UINT32 sys_timer_status;
}TIMER_INFO_HDR;

#define TIMER_TYPE_SYS_TIMER 0x2001

/**
  @brief  structure instance for TIMER entry
**/
typedef struct {
  UINT32 type;
  UINT32 timer_count;
  UINT64 block_cntl_base;
  UINT8  frame_num[8];
  UINT64 GtCntBase[8];
  UINT64 GtCntEl0Base[8];
  UINT32 gsiv[8];
  UINT32 virt_gsiv[8];
  UINT32 flags[8];
}TIMER_INFO_GTBLOCK;

typedef struct {
  TIMER_INFO_HDR     header;
  TIMER_INFO_GTBLOCK gt_info[];
}TIMER_INFO_TABLE;

/**
  @brief  Watchdog Info header - Summary of Watchdog subsytem
**/
typedef struct {
  UINT32 num_wd;  ///< number of Watchdogs present in the system
}WD_INFO_HDR;

/**
  @brief  structure instance for Watchdog entry
**/
typedef struct {
  UINT64 wd_ctrl_base;     ///< Watchdog Control Register Frame
  UINT64 wd_refresh_base;  ///< Watchdog Refresh Register Frame
  UINT32 wd_gsiv;          ///< Watchdog Interrupt ID
  UINT32 wd_flags;
}WD_INFO_BLOCK;

/**
  @brief Watchdog Info Table
**/
typedef struct {
  WD_INFO_HDR    header;
  WD_INFO_BLOCK  wd_info[];  ///< Array of Information blocks - instantiated for each WD Controller
}WD_INFO_TABLE;

/**
  @brief PCI Express Info Table
**/
typedef struct {
  UINT64   ecam_base;     ///< ECAM Base address
  UINT32   segment_num;   ///< Segment number of this ECAM
  UINT32   start_bus_num; ///< Start Bus number for this ecam space
  UINT32   end_bus_num;   ///< Last Bus number
}PCIE_INFO_BLOCK;

typedef struct {
  UINT32          num_entries;
  PCIE_INFO_BLOCK block[];
}PCIE_INFO_TABLE;

typedef enum {
  NON_PREFETCH_MEMORY = 0x0,
  PREFETCH_MEMORY = 0x1
}PCIE_MEM_TYPE_INFO_e;

#define CXL_MAX_CFMWS_WINDOWS  2
/*
 * CXL info table describing per-host bridge component register windows and
 * discovered capability flags from firmware (CEDT) or overrides.
 */
typedef struct {
  UINT32 cxl_struct_type;      ///< Type of CXL Structure [CHBS/CFMWS and so on]
  UINT32 uid;                  ///< CXL HB Unique ID
  UINT32 component_reg_type;   ///< Type of CEDT Structure
  UINT64 component_reg_base;   ///< Base address of the CHBCR/RCH DP RCRB
  UINT64 component_reg_length; ///< Length of the range
  UINT32 cxl_version;          ///< CXL Version
  UINT32 hdm_decoder_count;    ///< No. of HDM decoders
  UINT32 cfmws_count;
  UINT64 cfmws_base[CXL_MAX_CFMWS_WINDOWS];
  UINT64 cfmws_length[CXL_MAX_CFMWS_WINDOWS];
  UINT32 cfmws_window[CXL_MAX_CFMWS_WINDOWS];
} CXL_INFO_BLOCK;

typedef struct {
  UINT32         num_entries;
  CXL_INFO_BLOCK device[];
} CXL_INFO_TABLE;

/*
 * DSDT/SSDT AML parser with generic AML helpers.
 */
#define ACPI_MAX_ROOT_BRIDGES     32
#define PAL_AML_MAX_DEVICE_DEPTH  8

#define AML_OP_DEVICE_PREFIX 0x5B
#define AML_OP_DEVICE        0x82
#define AML_OP_NAME          0x08
#define AML_OP_STRING        0x0D
#define AML_OP_BYTE          0x0A
#define AML_OP_WORD          0x0B
#define AML_OP_DWORD         0x0C
#define AML_OP_QWORD         0x0E
#define AML_OP_PACKAGE       0x12u
#define AML_OP_SCOPE         0x10u
#define AML_OP_ZERO          0x00
#define AML_OP_ONE           0x01

#define AML_NAME_ROOT        0x5C
#define AML_NAME_PARENT      0x5E
#define AML_NAME_DUAL        0x2E
#define AML_NAME_MULTI       0x2F
#define AML_NAME_NULL        0x00

typedef enum {
  AML_DATA_NONE,
  AML_DATA_INTEGER,
  AML_DATA_STRING
} PAL_AML_DATA_TYPE;

typedef struct {
  UINT32 uid;
  UINT16 segment;
  UINT8  bbn;
  UINT8  hid_is_pci;
  UINT8  uid_valid;
} ACPI_ROOT_BRIDGE_INFO;

typedef struct {
  UINT32 end_offset;
  ACPI_ROOT_BRIDGE_INFO info;
} AML_DEVICE_SCOPE;

VOID *pal_pci_bdf_to_dev(UINT32 bdf);
VOID pal_pci_read_config_byte(UINT32 bdf, UINT8 offset, UINT8 *data);

/**
  @brief  Instance of SMMU INFO block
**/
typedef struct {
  UINT32 arch_major_rev;  ///< Version 1 or 2 or 3
  UINT64 base;              ///< SMMU Controller base address
}SMMU_INFO_BLOCK;

typedef struct {
  UINT32 segment;
  UINT32 ats_attr;
  UINT32 cca;             //Cache Coherency Attribute
  UINT64 smmu_base;
}IOVIRT_RC_INFO_BLOCK;

typedef struct {
  UINT64 base;
  UINT32 overflow_gsiv;
  UINT32 node_ref;
  UINT64 smmu_base;
} IOVIRT_PMCG_INFO_BLOCK;

typedef enum {
  IOVIRT_NODE_ITS_GROUP = 0x00,
  IOVIRT_NODE_NAMED_COMPONENT = 0x01,
  IOVIRT_NODE_PCI_ROOT_COMPLEX = 0x02,
  IOVIRT_NODE_SMMU = 0x03,
  IOVIRT_NODE_SMMU_V3 = 0x04,
  IOVIRT_NODE_PMCG = 0x05
}IOVIRT_NODE_TYPE;

typedef enum {
  IOVIRT_FLAG_DEVID_OVERLAP_SHIFT,
  IOVIRT_FLAG_STRID_OVERLAP_SHIFT,
  IOVIRT_FLAG_SMMU_CTX_INT_SHIFT,
}IOVIRT_FLAG_SHIFT;

typedef struct {
  UINT32 input_base;
  UINT32 id_count;
  UINT32 output_base;
  UINT32 output_ref;
}ID_MAP;

typedef union {
  UINT32 id[4];
  ID_MAP map;
}NODE_DATA_MAP;

#define MAX_NAMED_COMP_LENGTH 150

typedef struct {
  UINT64 smmu_base;                     /* SMMU base to which component is attached, else NULL */
  UINT32 cca;                           /* Cache Coherency Attribute */
  CHAR8 name[MAX_NAMED_COMP_LENGTH];    /* Device object name */
} IOVIRT_NAMED_COMP_INFO_BLOCK;


typedef union {
  IOVIRT_NAMED_COMP_INFO_BLOCK named_comp;
  IOVIRT_RC_INFO_BLOCK rc;
  IOVIRT_PMCG_INFO_BLOCK pmcg;
  UINT32 its_count;
  SMMU_INFO_BLOCK smmu;
}NODE_DATA;

typedef struct {
  UINT32 type;
  UINT32 num_data_map;
  NODE_DATA data;
  UINT32 flags;
  NODE_DATA_MAP data_map[];
}IOVIRT_BLOCK;

typedef struct {
  UINT32 num_blocks;
  UINT32 num_smmus;
  UINT32 num_pci_rcs;
  UINT32 num_named_components;
  UINT32 num_its_groups;
  UINT32 num_pmcgs;
  IOVIRT_BLOCK blocks[];
}IOVIRT_INFO_TABLE;

#define IOVIRT_NEXT_BLOCK(b) (IOVIRT_BLOCK *)((UINT8*)(&b->data_map[0]) + b->num_data_map * sizeof(NODE_DATA_MAP))
#define IOVIRT_CCA_MASK ~((UINT32)0)

/**
  @brief SMMU Info Table
**/
typedef struct {
  UINT32          smmu_num_ctrl;       ///< Number of SMMU Controllers in the system
  SMMU_INFO_BLOCK smmu_block[]; ///< Array of Information blocks - instantiated for each SMMU Controller
}SMMU_INFO_TABLE;

typedef struct {
  UINT32    num_usb;   ///< Number of USB  Controllers
  UINT32    num_sata;  ///< Number of SATA Controllers
  UINT32    num_uart;  ///< Number of UART Controllers
  UINT32    num_all;   ///< Number of all PCI Controllers
}PERIPHERAL_INFO_HDR;

typedef enum {
  PERIPHERAL_TYPE_USB = 0x2000,
  PERIPHERAL_TYPE_SATA,
  PERIPHERAL_TYPE_UART,
  PERIPHERAL_TYPE_OTHER,
  PERIPHERAL_TYPE_NONE
}PER_INFO_TYPE_e;

/**
  @brief  Instance of peripheral info
**/
typedef struct {
  PER_INFO_TYPE_e  type;  ///< PER_INFO_TYPE
  UINT32         bdf;   ///< Bus Device Function
  UINT64         base0; ///< Base Address of the controller
  UINT64         base1; ///< Base Address of the controller
  UINT32         width; ///< Access width
  UINT32         irq;   ///< IRQ to install an ISR
  UINT32         flags;
  UINT32         msi;   ///< MSI Enabled
  UINT32         msix;  ///< MSIX Enabled
  UINT32         max_pasids;
  UINT32         baud_rate;
  UINT32         interface_type;
  UINT32         platform_type;
}PERIPHERAL_INFO_BLOCK;

#define PLATFORM_TYPE_ACPI   0x0
#define PLATFORM_TYPE_DT     0x1

/**
  @brief Peripheral Info Structure
**/
typedef struct {
  PERIPHERAL_INFO_HDR     header;
  PERIPHERAL_INFO_BLOCK   info[]; ///< Array of Information blocks - instantiated for each peripheral
}PERIPHERAL_INFO_TABLE;

/**
  @brief MSI(X) controllers info structure
**/

typedef struct {
  UINT32         vector_upper_addr; ///< Bus Device Function
  UINT32         vector_lower_addr; ///< Base Address of the controller
  UINT32         vector_data;       ///< Base Address of the controller
  UINT32         vector_control;    ///< IRQ to install an ISR
  UINT64         vector_irq_base;   ///< Base IRQ for the vectors in the block
  UINT32         vector_n_irqs;     ///< Number of irq vectors in the block
  UINT32         vector_mapped_irq_base; ///< Mapped IRQ number base for this MSI
}PERIPHERAL_VECTOR_BLOCK;

typedef struct PERIPHERAL_VECTOR_LIST_STRUCT
{
  PERIPHERAL_VECTOR_BLOCK vector;
  struct PERIPHERAL_VECTOR_LIST_STRUCT *next;
}PERIPHERAL_VECTOR_LIST;

UINT32 pal_get_msi_vectors (UINT32 seg, UINT32 bus, UINT32 dev, UINT32 fn, PERIPHERAL_VECTOR_LIST **mvector);

#define LEGACY_PCI_IRQ_CNT 4  // Legacy PCI IRQ A, B, C. and D
#define MAX_IRQ_CNT 0xFFFF    // This value is arbitrary and may have to be adjusted

typedef struct {
  UINT32  irq_list[MAX_IRQ_CNT];
  UINT32  irq_count;
} PERIFERAL_IRQ_LIST;

typedef struct {
  PERIFERAL_IRQ_LIST  legacy_irq_map[LEGACY_PCI_IRQ_CNT];
} PERIPHERAL_IRQ_MAP;

UINT32 pal_pcie_get_root_port_bdf(UINT32 *seg, UINT32 *bus, UINT32 *dev, UINT32 *func);
UINT32 pal_pcie_max_pasid_bits(UINT32 bdf);

/* CXL component register type identifiers (CEDT CHBS) */
#define CXL_COMPONENT_RCRB     0x1
#define CXL_COMPONENT_CHBCR    0x2

UINT32 pal_acpi_get_root_bridge_uid(UINT16 segment, UINT8 bbn, UINT32 *uid);

/* Memory INFO table */
#define MEM_MAP_SUCCESS  0x0
#define MEM_MAP_NO_MEM   0x10000001
#define MEM_MAP_FAILURE  0x2

#define MEM_INFO_TBL_MAX_ENTRY  500 /* Maximum entries to be added in Mem info table*/

typedef enum {
  MEMORY_TYPE_DEVICE = 0x1000,
  MEMORY_TYPE_NORMAL,
  MEMORY_TYPE_RESERVED,
  MEMORY_TYPE_NOT_POPULATED,
  MEMORY_TYPE_PERSISTENT,
  MEMORY_TYPE_LAST_ENTRY
}MEM_INFO_TYPE_e;


typedef struct {
  MEM_INFO_TYPE_e type;
  UINT64        phy_addr;
  UINT64        virt_addr;
  UINT64        size;
  UINT64        flags;  //To Indicate Cacheablility etc..
}MEM_INFO_BLOCK;


typedef struct {
  UINT64  dram_base;
  UINT64  dram_size;
  MEM_INFO_BLOCK  info[];
} MEMORY_INFO_TABLE;


VOID  pal_memory_create_info_table(MEMORY_INFO_TABLE *memoryInfoTable);

VOID    *pal_mem_alloc(UINT32 size);
VOID    *pal_mem_calloc(UINT32 num, UINT32 size);
VOID    *pal_mem_alloc_cacheable(UINT32 bdf, UINT32 size, VOID **pa);
VOID    pal_mem_free_cacheable(UINT32 bdf, UINT32 size, VOID *va, VOID *pa);
VOID    *pal_mem_virt_to_phys(VOID *va);
VOID    *pal_mem_phys_to_virt(UINT64 pa);
UINT64  pal_memory_get_unpopulated_addr(UINT64 *addr, UINT32 instance);
UINT64 pal_get_xsdt_ptr();
VOID    pal_mem_free(VOID *buffer);
UINT32  pal_pe_get_num();

/**
  @brief  Instance of system pmu info
**/
typedef struct {
    UINT8  type;                /* The component that this PMU block is associated with*/
    UINT64 primary_instance;    /* Primary node instance, specific to the PMU type*/
    UINT32 secondary_instance;  /* Secondary node instance, specific to the PMU type*/
    UINT8  dual_page_extension; /* Support of the dual-page mode*/
    UINT64 base0;               /* Base address of Page 0 of the PMU*/
    UINT64 base1;               /* Base address of Page 1 of the PMU,
                                   valid only if dual_page_extension is 1*/
    UINT32 coresight_compliant; /* node is CS arch complaint or not */
    UINT32 cspmu_ext64;         /* node follows CSPMU EXT64 register model */
} PMU_INFO_BLOCK;

typedef struct {
    UINT32  pmu_count;          /* Total number of PMU info blocks*/
    PMU_INFO_BLOCK  info[];     /* PMU info blocks for each PMU nodes*/
} PMU_INFO_TABLE;

/*
 * @brief Mpam Resource Node
 */
typedef struct {
    UINT8    ris_index;
    UINT8    locator_type;  /* Identifies location of this resource */
    UINT64   descriptor1;   /* Primary acpi description of location */
    UINT32   descriptor2;   /* Secondary acpi description of location */
    UINT32   group_id;      /* VAL assigned resource location group */
} MPAM_RESOURCE_NODE;

/*
 * @brief MPAM MSC Node
 */
typedef struct {
    UINT8            intrf_type;    /* type of interface to this MPAM MSC */
    UINT32           identifier;    /* unique id to reference the node */
    UINT64           msc_base_addr; /* base addr of mem-mapped reg space or PCC
                                       subspace ID based on interface type. */
    UINT32           msc_addr_len;  /* MSC mem map size */
    UINT32           of_intr;       /* Overflow interrupt GSIV in case of wired interrupts. */
    UINT32           of_intr_flags; /* Overflow interrupt flags */
    UINT32           err_intr;      /* Error interrupt GSIV in case of wired interrupts. */
    UINT32           err_intr_flags;/* Error interrupt flags */
    UINT32           max_nrdy;      /* max time in microseconds that MSC not ready
                                         after config change */
    CHAR8            device_obj_name[MAX_NAMED_COMP_LENGTH]; /* Device object name */
    UINT32           rsrc_count;    /* number of resource nodes */
    MPAM_RESOURCE_NODE rsrc_node[]; /* Details of resource node */
} MPAM_MSC_NODE;

#define MPAM_INTERFACE_TYPE_MMIO 0x00
#define MPAM_INTERFACE_TYPE_PCC  0x0A
/*
 * @brief Mpam info table
 */

#define MPAM_NEXT_MSC(msc_entry) \
        (MPAM_MSC_NODE *)((UINT8 *)(&msc_entry->rsrc_node[0]) \
        + msc_entry->rsrc_count * sizeof(MPAM_RESOURCE_NODE))

typedef struct {
    UINT32          msc_count;  /* Number of MSC node */
    MPAM_MSC_NODE   msc_node[]; /* Details of MSC node */
} MPAM_INFO_TABLE;
UINT32 pal_mpam_parse_dsdt_info(MPAM_INFO_TABLE *MpamTable);


/* Platform Communication Channel (PCC) info table */
typedef struct {
  UINT64                            base_addr;               /* base addr of shared mem-region */
  UINT32                            memory_length;           /* length of shared mem-region */
  EFI_ACPI_6_5_GENERIC_ADDRESS_STRUCTURE
                                    doorbell_reg;            /* doorbell register */
  UINT64                            doorbell_preserve;       /* doorbell register preserve mask */
  UINT64                            doorbell_write;          /* doorbell register set mask */
  UINT32                            nominal_latency_usec;   /* expected command latency */
  UINT32                            min_req_turnaround_usec; /* minimum request turnaround time */
  EFI_ACPI_6_5_GENERIC_ADDRESS_STRUCTURE
                                    cmd_complete_chk_reg;    /* command complete check register */
  UINT64                            cmd_complete_chk_mask;   /* command complete check mask */
  EFI_ACPI_6_5_GENERIC_ADDRESS_STRUCTURE
                                    cmd_complete_update_reg; /* command complete update register */
  UINT64                            cmd_complete_update_preserve;
                                                             /* command complete update preserve */
  UINT64                            cmd_complete_update_set; /* command complete update set mask */
} PCC_SUBSPACE_TYPE_3;

typedef union {
  PCC_SUBSPACE_TYPE_3 pcc_ss_type_3;
} PCC_TYPE_SPECIFIC_INFO;

typedef struct {
  UINT32                  subspace_idx;    /* PCC subspace index in PCCT ACPI table */
  UINT32                  subspace_type;   /* type of PCC subspace */
  PCC_TYPE_SPECIFIC_INFO  type_spec_info;  /* PCC subspace type specific info */
} PCC_INFO;

typedef struct {
  UINT32  subspace_cnt; /* number of PCC subspace info stored */
  PCC_INFO  pcc_info[];   /* array of PCC info blocks */
} PCC_INFO_TABLE;

typedef struct {
  UINT32 message_id : 8;      /* Bits [07:00] Message ID */
  UINT32 message_type : 2;    /* Bits [09:08] Message Type */
  UINT32 protocol_id : 8;     /* Bits [17:10] Protocol ID */
  UINT32 token : 10;          /* Bits [27:18] Token Caller-defined value */
  UINT32 reserved : 4;        /* Bits [31:28] Reserved must be zero */
} SCMI_PROTOCOL_MESSAGE_HEADER;

typedef struct {
  UINT32 msc_id;            /* Identifier of the MSC */
  UINT32 flags;             /* Reserved, must be zero */
  UINT32 offset;            /* MPAM register offset to read from */
} PCC_MPAM_MSC_READ_CMD_PARA;

typedef struct {
  INT32  status;             /* command response status code */
  UINT32 val;                /* value read from the register */
} PCC_MPAM_MSC_READ_RESP_PARA;

typedef struct {
  UINT32 msc_id;            /* Identifier of the MSC */
  UINT32 flags;             /* Reserved, must be zero */
  UINT32 offset;            /* MPAM register offset to write */
  UINT32 val;               /* value to be written to the register */
} PCC_MPAM_MSC_WRITE_CMD_PARA;

typedef struct {
  INT32  status;             /* command response status code */
} PCC_MPAM_MSC_WRITE_RESP_PARA;

#define MPAM_FB_PROTOCOL_ID    0x1A
#define MPAM_MSG_TYPE_CMD      0x0
#define MPAM_MSC_READ_CMD_ID   0x4
#define MPAM_MSC_WRITE_CMD_ID  0x5
#define MPAM_PCC_CMD_SUCCESS   0x0
#define RETURN_FAILURE         0xFFFFFFFF
#define PCC_TY3_FLAGS_OFFSET   4
#define PCC_TY3_LENGTH_OFFSET  8
#define PCC_TY3_CMD_OFFSET     12
#define PCC_TY3_COMM_SPACE     16

VOID pal_pcc_store_info(UINT32 subspace_idx);

/**
  @brief  SRAT node type
**/

typedef enum {
  SRAT_NODE_MEM_AFF  = 0x01,
  SRAT_NODE_GICC_AFF = 0x03
} SRAT_NODE_TYPE_e;

/**
  @brief  SRAT GICC Affinity Structure
**/

typedef struct {
  UINT32   prox_domain;      /* Proximity domain*/
  UINT32   proc_uid;         /* ACPI Processor UID */
  UINT32   flags;            /* Flags*/
  UINT32   clk_domain;       /* Clock Domain*/
} SRAT_GICC_AFF_ENTRY;

/**
  @brief  SRAT Memory Affinity Structure
**/

typedef struct {
  UINT32   prox_domain;     /* Proximity domain */
  UINT32   flags;           /* flags */
  UINT64   addr_base;       /* mem range address base */
  UINT64   addr_len;        /* mem range address len */
} SRAT_MEM_AFF_ENTRY;

typedef union {
  SRAT_MEM_AFF_ENTRY mem_aff;
  SRAT_GICC_AFF_ENTRY gicc_aff;
} SRAT_NODE_INFO;

typedef struct {
  UINT32 node_type;         /* Node type*/
  SRAT_NODE_INFO node_data;
} SRAT_INFO_ENTRY;

typedef struct {
  UINT32 num_of_srat_entries;
  UINT32 num_of_mem_ranges;
  SRAT_INFO_ENTRY  srat_info[];
} SRAT_INFO_TABLE;

/* SRAT node structure header. Can be removed after it is defined in EDKII*/
typedef struct {
  UINT8    Type;
  UINT8    Length;
} EFI_ACPI_6_4_SRAT_STRUCTURE_HEADER;


/* Cache info table structures and APIs */

#define CACHE_TYPE_SHARED  0x0
#define CACHE_TYPE_PRIVATE 0x1
#define CACHE_INVALID_NEXT_LVL_IDX 0xFFFFFFFF
#define CACHE_INVALID_IDX 0xFFFFFFFF

/*only the fields and flags required by ACS are parsed from ACPI PPTT table*/
/*Cache flags indicate validity of cache info provided by PPTT Table*/
typedef struct {
  UINT32 size_property_valid;
  UINT32 cache_type_valid;
  UINT32 cache_id_valid;
  UINT8  associativity_valid;
} CACHE_FLAGS;

/* Since most of platform doesn't support cache id field (ACPI 6.4+), ACS uses PPTT offset as key
   to uniquely identify a cache, In future once platforms align with ACPI 6.4+ my_offset member
   might be removed from cache entry*/
typedef struct {
  CACHE_FLAGS flags;        /* Cache flags */
  UINT32 my_offset;         /* Cache PPTT structure offset */
  UINT32 next_level_index;  /* Index of next level cache entry in CACHE_INFO_TABLE */
  UINT32 size;              /* Size of the cache in bytes */
  UINT32 cache_id;          /* Unique, non-zero identifier for this cache */
  UINT32 is_private;        /* Field indicate whether cache is private */
  UINT8  cache_type;        /* Cache type */
  UINT8  associativity;     /* N-way cache associativity */
} CACHE_INFO_ENTRY;

typedef struct {
  UINT32 num_of_cache;            /* Total of number of cache info entries */
  CACHE_INFO_ENTRY cache_info[];  /* Array of cache info entries */
} CACHE_INFO_TABLE;

/* RAS Information */

typedef enum {
  NODE_TYPE_PE = 0x0,
  NODE_TYPE_MC = 0x1,
  NODE_TYPE_SMMU = 0x2,
  NODE_TYPE_VDR = 0x3,
  NODE_TYPE_GIC = 0x4,
  NODE_TYPE_LAST_ENTRY
} RAS_NODE_TYPE_e;

typedef enum {
  RAS_INTF_TYPE_SYS_REG,     /* System register RAS node interface type */
  RAS_INTF_TYPE_MMIO         /* MMIO RAS node interface type */
} RAS_NODE_INTF_TYPE;
typedef struct {
  UINT32  processor_id;
  UINT32  resource_type;
  UINT32  flags;
  UINT64  affinity;
  UINT64  res_specific_data;  /* Resource Specific Data */
} RAS_NODE_PE_DATA;

typedef struct {
  UINT32  proximity_domain;
} RAS_NODE_MC_DATA;

typedef struct {
  RAS_NODE_INTF_TYPE  intf_type;   /* Interface Type */
  UINT32  flags;
  UINT64  base_addr;               /* Base address to MMIO region, valid for MMIO intf type */
  UINT32  start_rec_index;         /* Start Record Index */
  UINT32  num_err_rec;             /* Number of error records (implemented & unimplemented)*/
  UINT64  err_rec_implement;       /* bitmap of error records implemented */
  UINT64  err_status_reporting;    /* bitmap indicates which error records within this error
                                      node support error status reporting using ERRGSR */
  UINT64  addressing_mode;         /* bitmap based policy for ERR<n>ADDR field of error records */
} RAS_INTERFACE_INFO;

typedef struct {
  UINT32  type;
  UINT32  flag;
  UINT32  gsiv;
  UINT32  its_grp_id;
} RAS_INTERRUPT_INFO;

typedef union {
  RAS_NODE_PE_DATA    pe;
  RAS_NODE_MC_DATA    mc;
} RAS_NODE_DATA;

typedef struct {
  RAS_NODE_TYPE_e     type;             /* Node Type PE/GIC/SMMU */
  UINT16              length;           /* Length of the Node */
  UINT64              num_intr_entries; /* Number of Interrupt Entry */
  RAS_NODE_DATA       node_data;        /* Node Specific Data */
  RAS_INTERFACE_INFO  intf_info;        /* Node Interface Info */
  RAS_INTERRUPT_INFO  intr_info[2];     /* Node Interrupt Info */
} RAS_NODE_INFO;

typedef struct {
  UINT32  num_nodes;      /* Number of total RAS Nodes */
  UINT32  num_pe_node;    /* Number of PE RAS Nodes */
  UINT32  num_mc_node;    /* Number of Memory Controller Nodes */
  RAS_NODE_INFO  node[];  /* Array of RAS nodes */
} RAS_INFO_TABLE;

typedef enum {
    ERR_UC = 0x1,         /* Uncorrectable Error */
    ERR_DE,               /* Deferred Error */
    ERR_CE,               /* Correctable Error */
    ERR_CRITICAL,         /* Critical Error */
    ERR_CONTAINABLE       /* Containable Error */
} RAS_ERROR_TYPE;

#define RAS_INTR_TYPE_FHI   0x0  /* Fault Handling Interrupt */
#define RAS_INTR_TYPE_ERI   0x1  /* Error Recovery Interrupt */
#define RAS_INTR_TYPE_NONE  0xFF /* No ERI/FHI selected */

typedef struct {
   RAS_ERROR_TYPE ras_error_type;   /* Error Type */
   UINT64 error_pa;                 /* Error Phy Address */
   UINT32 rec_index;                /* Error Record Index */
   UINT32 node_index;               /* Error Node Index in Info table */
   UINT32 intr_type;                /* Interrupt type used for common PFG setup */
} RAS_ERR_IN_t;

typedef struct {
   UINT32 intr_id;        /* Interrupt ID */
   UINT32 error_record;   /* Error Record Number */
   UINT8 is_pfg_check;    /* Pseudo Fault Check or not */
} RAS_ERR_OUT_t;

void pal_ras_create_info_table(RAS_INFO_TABLE *ras_info_table);
UINT32 pal_ras_setup_error(RAS_ERR_IN_t in_param, RAS_ERR_OUT_t *out_param);
UINT32 pal_ras_inject_error(RAS_ERR_IN_t in_param, RAS_ERR_OUT_t *out_param);
UINT32 pal_ras_clear_error_source(RAS_ERR_IN_t in_param, RAS_ERR_OUT_t *out_param);
void pal_ras_wait_timeout(UINT32 count);
UINT32 pal_ras_check_plat_poison_support(void);


typedef enum {
  RAS2_TYPE_MEMORY = 0   /* RAS2 memory feature type*/
} RAS2_FEAT_TYPE;

typedef struct {
  UINT32  proximity_domain;      /* Proximity domain of the memory */
  UINT32  patrol_scrub_support;  /* Patrol srub support flag */
} RAS2_MEM_INFO;

typedef union {
  RAS2_MEM_INFO mem_feat_info;   /* Memory feature specific info */
} RAS2_BLOCK_INFO;

typedef struct {
  RAS2_FEAT_TYPE type;                     /* RAS2 feature type*/
  RAS2_BLOCK_INFO block_info;     /* RAS2 block info */
} RAS2_BLOCK;

typedef struct {
  UINT32 num_all_block;        /* Number of RAS2 feature blocks */
  UINT32 num_of_mem_block;     /* Number of memory feature blocks */
  RAS2_BLOCK blocks[];
} RAS2_INFO_TABLE;

void pal_ras2_create_info_table(RAS2_INFO_TABLE *ras2_info_table);

/* HMAT info table structures and APIs*/

#define HMAT_MEM_HIERARCHY_MEMORY   0x00
#define HMAT_DATA_TYPE_ACCESS_BW    0x03
#define HMAT_DATA_TYPE_READ_BW      0x04
#define HMAT_DATA_TYPE_WRITE_BW     0x05
#define HMAT_BW_ENTRY_UNREACHABLE   0xFFFF
#define HMAT_BASE_UNIT_48BIT        0xFFFFFFFFFFFFULL
typedef struct {
  UINT32 mem_prox_domain;             /* Proximity domain of the memory region*/
  UINT64 write_bw;                    /* Maximum write bandwidth */
  UINT64 read_bw;                     /* Maximum read bandwidth */
} HMAT_BW_ENTRY;

typedef struct {
  UINT32 num_of_mem_prox_domain;      /* Number of Memory Proximity Domains */
  HMAT_BW_ENTRY bw_info[];            /* Array of bandwidth info based on proximity domain */
} HMAT_INFO_TABLE;

VOID pal_hmat_create_info_table(HMAT_INFO_TABLE *HmatTable);



/* TPM2 Structure */

#pragma pack(push, 1)

typedef struct {
  TPM2_RESPONSE_HEADER    Header;
  TPMI_YES_NO             MoreData;
  TPMS_CAPABILITY_DATA    CapabilityData;
} TPM2_GET_CAPABILITY_RESPONSE;


typedef struct {
  TPM2_COMMAND_HEADER    Header;
  TPM_CAP                Capability;
  UINT32                 Property;
  UINT32                 PropertyCount;
} TPM2_GET_CAPABILITY_COMMAND;

#pragma pack(pop)

typedef enum {
  DMA_TYPE_USB  =  0x2000,
  DMA_TYPE_SATA,
  DMA_TYPE_OTHER,
} DMA_INFO_TYPE_e;

typedef struct {
  VOID                 *CpuAddr;
  VOID                 *Mapping;
  EFI_PCI_IO_PROTOCOL  *PciIo;
  UINTN                Pages;
  BOOLEAN              UsingPci;
} PAL_DMA_MAP;

typedef struct {
  DMA_INFO_TYPE_e type;
  void            *target;   ///< Implementation-specific target pointer.
  void            *port;
  void            *host;     // It will be used only by PAL. hence void.
  UINT32           flags;
} DMA_INFO_BLOCK;

typedef struct {
  UINT32         num_dma_ctrls;
  DMA_INFO_BLOCK   info[];    ///< Array of information blocks - per DMA controller
} DMA_INFO_TABLE;

/** @brief   TPM2 Info Table  **/

typedef struct {
  UINT64 tpm_presence;    /*  TPM Presence  */
  UINT64 tpm_interface;   /*  TPM2 Interface */
  UINT64 base;            /*  TPM2 Register base address */
} TPM2_INFO_TABLE;

VOID pal_tpm2_create_info_table(TPM2_INFO_TABLE * Tpm2Table);

#endif
