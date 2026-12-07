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

#include  <Uefi.h>
#include  <Library/UefiLib.h>
#include  <Library/ShellCEntryLib.h>
#include  <Library/ShellLib.h>
#include  <Library/UefiBootServicesTableLib.h>

#include "val/include/val_interface.h"
#include "val/include/acs_pe.h"
#include "val/include/acs_val.h"
#include "val/include/acs_memory.h"

extern EFI_SYSTEM_TABLE *mySystemTable;
extern EFI_HANDLE myImageHandle;
extern char _textbsa;
typedef unsigned long efi_status_t;
efi_status_t  mem_model_execute_tests(EFI_HANDLE myImageHandle, EFI_SYSTEM_TABLE *mySystemTable);

#include "acs.h"
UINT32  g_bsa_level;
UINT32  g_bsa_only_level = 0;
UINT32  g_sbsa_level;
UINT32  g_sbsa_only_level = 0;
UINT32  g_sw_view[3] = {1, 1, 1}; //Operating System, Hypervisor, Platform Security
UINT32  *g_skip_test_num;
UINT32  g_num_skip;
UINT32  g_acs_tests_total;
UINT32  g_acs_tests_pass;
UINT32  g_acs_tests_fail;
UINT64  g_stack_pointer;
UINT64  g_exception_ret_addr;
UINT64  g_ret_addr;
UINT32  g_build_sbsa = 0;
UINT32  g_build_pcbsa = 0;
UINT32  g_curr_module;
UINT32  g_enable_module;
UINT32  *g_execute_tests;
UINT32  g_num_tests = 0;
UINT32  *g_execute_modules;
UINT32  g_num_modules = 0;

SHELL_FILE_HANDLE g_acs_log_file_handle;
SHELL_FILE_HANDLE g_dtb_log_file_handle;

static BOOLEAN
w_ascii_streq_caseins(const CHAR16 *a, const CHAR16 *b)
{
  CHAR16 ca;
  CHAR16 cb;

  if (a == NULL || b == NULL)
    return FALSE;

  while (*a && *b) {
    ca = *a;
    cb = *b;
    if (ca >= L'A' && ca <= L'Z')
      ca = (CHAR16)(ca - L'A' + L'a');
    if (cb >= L'A' && cb <= L'Z')
      cb = (CHAR16)(cb - L'A' + L'a');
    if (ca != cb)
      return FALSE;
    a++;
    b++;
  }

  return (*a == L'\0' && *b == L'\0');
}

VOID
HelpMsg (
  VOID
  )
{
  Print (L"\nUsage: Bsa.efi [-v <n>] | [-l <n>] | [-only] | [-fr] | [-f <filename>] | "
         "[-skip <n>] | [-t <n>] | [-m <n>]\n"
         "Options:\n"
         "-v      Verbosity of the prints\n"
         "        1 prints all, 5 prints only the errors\n"
         "        Note: pal_mmio prints can be enabled for specific modules by passing\n"
         "              module numbers along with global verbosity level 1\n"
         "              Module numbers are PE 0, MEM 1, GIC 2, SMMU 3, TIMER 4, WAKEUP 5   ...\n"
         "              PERIPHERAL 6, Watchdog 7, PCIe 8, Exerciser 9   ...\n"
         "              E.g., To enable mmio prints for PE and TIMER pass -v 104\n"
         "-mmio   Pass this flag to enable pal_mmio_read/write prints, use with -v 1\n"
         "-l      Level of compliance to be tested for\n"
         "        As per BSA specification, Valid level is 1\n"
         "-only   To only run tests belonging to a specific level of compliance\n"
         "        -l (level) or -fr option needs to be specified for using this flag\n"
         "-fr     Should be passed without level option to run future requirement tests\n"
         "-f      Name of the log file to record the test results in\n"
         "-skip   Test(s) to be skipped\n"
         "        Refer to section 4 of BSA ACS User Guide\n"
         "        To skip a module, use Module ID as mentioned in user guide\n"
         "        To skip a particular test within a module, use the exact testcase number\n"
         "-t      If Test ID(s) set, will only run the specified test(s), all others will be skipped.\n"
         "-m      If Module ID(s) set, will only run the specified module(s), all others will be skipped.\n"
         "-no_crypto_ext  Pass this flag if cryptography extension not supported due to export restrictions\n"
         "-p2p    Pass this flag to indicate that PCIe Hierarchy Supports Peer-to-Peer\n"
         "-cache  Pass this flag to indicate that if the test system supports PCIe address translation cache\n"
         "-timeout [microseconds] \n"
         "        Set polling, wakeup, WD and timer timeout (500us - 2sec)\n"
         "        Example: -timeout 2000\n"
         "-os     Enable the execution of operating system tests\n"
         "-hyp    Enable the execution of hypervisor tests\n"
         "-ps     Enable the execution of platform security tests\n"
         "-dtb    Enable the execution of dtb dump\n"
         "-sbsa   Enable sbsa requirements for bsa binary\n"
         "-el1skiptrap <list>\n"
         "        Skip specific EL1 register reads known to trap by the hypervisor.\n"
         "        Tokens: cntpct, devmem, pmsidr\n"
         "-skip-dp-nic-ms Skip PCIe tests for DisplayPort, Network, Mass Storage devices and Unclassified devices\n"
);
}

CONST SHELL_PARAM_ITEM ParamList[] = {
  {L"-v", TypeValue},    // -v    # Verbosity of the Prints. 1 shows all prints, 5 shows Errors
  {L"-l", TypeValue},    // -l    # Level of compliance to be tested for.
  {L"-only", TypeValue},    // -only # To only run tests for a Specific level of compliance.
  {L"-fr", TypeValue},    // -fr   # To run BSA ACS till BSA Future Requirement tests
  {L"-f", TypeValue},    // -f    # Name of the log file to record the test results in.
  {L"-skip", TypeValue}, // -skip # test(s) to skip execution
  {L"-skip-dp-nic-ms", TypeFlag}, // Skip tests for DisplayPort, Network, and Mass Storage devices
  {L"-t", TypeValue},    // -t    # Test to be run
  {L"-m", TypeValue},    // -m    # Module to be run
  {L"-p2p", TypeFlag},   // -p2p  # Peer-to-Peer is supported
  {L"-cache", TypeFlag}, // -cache# PCIe address translation cache is supported
  {L"-timeout", TypeValue}, // -timeout # Timeout in microseconds
  {L"-help", TypeFlag},  // -help # help : info about commands
  {L"-h", TypeFlag},     // -h    # help : info about commands
  {L"-os", TypeFlag},    // -os   # Binary Flag to enable the execution of operating system tests.
  {L"-hyp", TypeFlag},   // -hyp  # Binary Flag to enable the execution of hypervisor tests.
  {L"-ps", TypeFlag},    // -ps   # Binary Flag to enable the execution of platform security tests.
  {L"-dtb", TypeValue},  // -dtb  # Binary Flag to enable dtb dump
  {L"-sbsa", TypeFlag},  // -sbsa # Enable sbsa requirements for bsa binary\n"
  {L"-no_crypto_ext", TypeFlag},  // -no_crypto_ext  # Skip tests which have export restrictions
  {L"-mmio", TypeFlag}, // -mmio # Enable pal_mmio prints
  {L"-el1skiptrap", TypeValue}, // -el1skiptrap <list> # Skip specific EL1 register reads
  {NULL, TypeMax}
  };

/***
  BSA Compliance Suite Entry Point.

  Call the Entry points of individual modules.

  @retval  0         The application exited normally.
  @retval  Other     An error occurred.
***/
UINT32
command_init ()
{

  LIST_ENTRY         *ParamPackage;
  CONST CHAR16       *CmdLineArg;
  CHAR16             *ProbParam;
  UINT32             Status;
  UINT32             i;
  UINT32             ReadVerbosity;
  acs_execution_policy_t *policy;

  acs_reset_execution_policy();
  policy = acs_get_execution_policy_mut();

  //
  // Process Command Line arguments
  //
  Status = ShellInitialize();
  Status = ShellCommandLineParse (ParamList, &ParamPackage, &ProbParam, TRUE);
  if (Status) {
    Print(L"Shell command line parse error %x\n", Status);
    Print(L"Unrecognized option %s passed\n", ProbParam);
    HelpMsg();
    return SHELL_INVALID_PARAMETER;
  }

  // Options with Flags
  if (ShellCommandLineGetFlag (ParamPackage, L"-sbsa"))
      g_build_sbsa  = 1;

  // Options with Values
  if (ShellCommandLineGetFlag (ParamPackage, L"-skip")) {
    CmdLineArg  = ShellCommandLineGetValue (ParamPackage, L"-skip");
    if (CmdLineArg == NULL)
    {
      Print(L"Invalid parameter passed for -skip\n", 0);
      HelpMsg();
      return SHELL_INVALID_PARAMETER;
    }
    else
    {
      Status = gBS->AllocatePool(EfiBootServicesData,
                                 StrLen(CmdLineArg),
                                 (VOID **) &g_skip_test_num);
      if (EFI_ERROR(Status))
      {
        Print(L"Allocate memory for -skip failed\n", 0);
        return ACS_PARSE_SKIP_RUN;
      }

      g_skip_test_num[0] = StrDecimalToUintn((CONST CHAR16 *)(CmdLineArg+0));
      for (i = 0; i < StrLen(CmdLineArg); i++) {
      if(*(CmdLineArg+i) == L',') {
          g_skip_test_num[++g_num_skip] = StrDecimalToUintn((CONST CHAR16 *)(CmdLineArg+i+1));
        }
      }

      g_num_skip++;
    }
  }

  /* Parse -timeout */
  CmdLineArg  = ShellCommandLineGetValue (ParamPackage, L"-timeout");
  if (CmdLineArg == NULL) {
      policy->poll_timeout_us = POLL_TIMEOUT_DEFAULT;
      policy->timeout_pass = WAKEUP_WD_PASS_TIMEOUT_DEFAULT;
      policy->timeout_fail =
          policy->timeout_pass * WAKEUP_WD_FAILSAFE_TIMEOUT_MULTIPLIER;
      policy->timer_timeout_us = TIMER_TIMEOUT_DEFAULT;
  } else {
      /* Accept a single value; ignore any trailing delimiters */
      CHAR16 buf[64];
      UINTN len = StrLen(CmdLineArg);
      UINTN i;
      UINTN timeout_us;

      if (len >= (sizeof(buf) / sizeof(buf[0])))
          len = (sizeof(buf) / sizeof(buf[0])) - 1;

      for (i = 0; i < len; i++) {
          buf[i] = CmdLineArg[i];
      }
      buf[i] = L'\0';

      if (i == 0) {
          Print(L"Invalid -timeout: provide a timeout value\n");
          return SHELL_INVALID_PARAMETER;
      }

      /* trim leading/trailing spaces */
      while (buf[0] == L' ' || buf[0] == L'\t') {
          for (i = 0; buf[i] != L'\0'; i++) buf[i] = buf[i + 1];
      }
      i = StrLen(buf);
      while (i > 0 && (buf[i - 1] == L' ' || buf[i - 1] == L'\t')) {
          buf[i - 1] = L'\0';
          i--;
      }

      timeout_us = StrDecimalToUintn(buf);
      if (!(timeout_us >= TIMEOUT_THRESHOLD &&
            timeout_us <= TIMEOUT_MAX_THRESHOLD)) {
          Print(L"Invalid -timeout: pass timeout range should be within 500us and 2sec\n");
          return SHELL_INVALID_PARAMETER;
      }

      policy->timeout_pass = (UINT32)timeout_us;
      policy->timeout_fail =
          policy->timeout_pass * WAKEUP_WD_FAILSAFE_TIMEOUT_MULTIPLIER;
      policy->timer_timeout_us = policy->timeout_pass;
      policy->poll_timeout_us = policy->timeout_pass;
  }
  Print(L"Timeouts (us): POLL=%u, PASS=%u, FAIL=%u, TIMER=%u\n",
        policy->poll_timeout_us, policy->timeout_pass,
        policy->timeout_fail, policy->timer_timeout_us);

    // Options with Values
  CmdLineArg  = ShellCommandLineGetValue (ParamPackage, L"-v");
  if (CmdLineArg == NULL) {
    policy->print_level = G_PRINT_LEVEL;
  } else {
    ReadVerbosity = StrDecimalToUintn(CmdLineArg);
    while (ReadVerbosity/10) {
      g_enable_module |= (1 << ReadVerbosity%10);
      ReadVerbosity /= 10;
    }
    policy->print_level = ReadVerbosity;
    if (policy->print_level > 5) {
      policy->print_level = G_PRINT_LEVEL;
    }
  }

  if (ShellCommandLineGetFlag (ParamPackage, L"-mmio")) {
    policy->print_mmio = TRUE;
  } else {
    policy->print_mmio = FALSE;
  }

  g_bsa_level = G_BSA_LEVEL;
  g_sbsa_level = G_SBSA_LEVEL;


  // Options with Values
  CmdLineArg  = ShellCommandLineGetValue (ParamPackage, L"-l");
  if (CmdLineArg == NULL) {

    if ((ShellCommandLineGetFlag (ParamPackage, L"-only")) &&
         !(ShellCommandLineGetFlag (ParamPackage, L"-fr"))) {
         Print(L" Only option(-only) have to be passed along with Level option (-l)\n", 0);
         HelpMsg();
         return SHELL_INVALID_PARAMETER;
    }

    if (ShellCommandLineGetFlag (ParamPackage, L"-fr")) {
      if (ShellCommandLineGetFlag (ParamPackage, L"-sbsa")) {
        {
          g_bsa_level = BSA_MAX_LEVEL_SUPPORTED + 1;
          g_sbsa_level = SBSA_MAX_LEVEL_SUPPORTED + 1;
        }
        if (ShellCommandLineGetFlag (ParamPackage, L"-only"))
        {
          g_bsa_only_level = g_bsa_level;
          g_sbsa_only_level = g_sbsa_level;
        }
      }
      else {
      g_bsa_level = BSA_MAX_LEVEL_SUPPORTED + 1;
      g_sbsa_level = SBSA_MAX_LEVEL_SUPPORTED + 1;
      if (ShellCommandLineGetFlag (ParamPackage, L"-only"))
        g_bsa_only_level = g_bsa_level;
      }
    }
  } else {
    if (ShellCommandLineGetFlag (ParamPackage, L"-sbsa")) {
        g_sbsa_level = StrDecimalToUintn(CmdLineArg);
        if (g_sbsa_level > SBSA_MAX_LEVEL_SUPPORTED) {
          Print(L"SBSA Level %d is not supported.\n", g_sbsa_level);
          HelpMsg();
          return SHELL_INVALID_PARAMETER;
        }
        if (g_sbsa_level < SBSA_MIN_LEVEL_SUPPORTED) {
          Print(L"SBSA Level %d is not supported.\n", g_sbsa_level);
          HelpMsg();
          return SHELL_INVALID_PARAMETER;
        }
        if (ShellCommandLineGetFlag (ParamPackage, L"-only")) {
            g_sbsa_only_level = g_sbsa_level;
        }
    }
    else {
        g_bsa_level = StrDecimalToUintn(CmdLineArg);
        if (g_bsa_level > BSA_MAX_LEVEL_SUPPORTED) {
          Print(L"BSA Level %d is not supported.\n", g_bsa_level);
          HelpMsg();
          return SHELL_INVALID_PARAMETER;
        }
        if (g_bsa_level < BSA_MIN_LEVEL_SUPPORTED) {
          Print(L"BSA Level %d is not supported.\n", g_bsa_level);
          HelpMsg();
          return SHELL_INVALID_PARAMETER;
        }
        if (ShellCommandLineGetFlag (ParamPackage, L"-only")) {
            g_bsa_only_level = g_bsa_level;
        }
    }
  }

  // Options with Flags
   if (ShellCommandLineGetFlag (ParamPackage, L"-os")
       || ShellCommandLineGetFlag (ParamPackage, L"-hyp")
       || ShellCommandLineGetFlag (ParamPackage, L"-ps")) {
       g_sw_view[G_SW_OS]  = 0;
       g_sw_view[G_SW_HYP] = 0;
       g_sw_view[G_SW_PS]  = 0;

       if (ShellCommandLineGetFlag (ParamPackage, L"-os"))
           g_sw_view[G_SW_OS] = 1;

       if (ShellCommandLineGetFlag (ParamPackage, L"-hyp"))
           g_sw_view[G_SW_HYP] = 1;

       if (ShellCommandLineGetFlag (ParamPackage, L"-ps"))
           g_sw_view[G_SW_PS] = 1;
  }


    // Options with Values
  CmdLineArg  = ShellCommandLineGetValue (ParamPackage, L"-f");
  if (CmdLineArg == NULL) {
    g_acs_log_file_handle = NULL;
  } else {
    Status = ShellOpenFileByName(CmdLineArg, &g_acs_log_file_handle,
             EFI_FILE_MODE_WRITE | EFI_FILE_MODE_READ | EFI_FILE_MODE_CREATE, 0x0);
    if(EFI_ERROR(Status)) {
         Print(L"Failed to open log file %s\n", CmdLineArg);
         g_acs_log_file_handle = NULL;
    }
  }

    // If user has pass dtb flag, then dump the dtb in file
  CmdLineArg  = ShellCommandLineGetValue(ParamPackage, L"-dtb");
  if (CmdLineArg == NULL) {
    g_dtb_log_file_handle = NULL;
  } else {
    Status = ShellOpenFileByName(CmdLineArg, &g_dtb_log_file_handle,
             EFI_FILE_MODE_WRITE | EFI_FILE_MODE_READ | EFI_FILE_MODE_CREATE, 0x0);
    if (EFI_ERROR(Status)) {
         Print(L"Failed to open file for dtb dump %s\n", CmdLineArg);
         g_dtb_log_file_handle = NULL;
    } else {
        val_dump_dtb();
    }
  }

  // Options with Flags
  if ((ShellCommandLineGetFlag (ParamPackage, L"-help")) || (ShellCommandLineGetFlag (ParamPackage, L"-h"))){
     HelpMsg();
     return ACS_PARSE_SKIP_RUN;
  }

  // Options with Flags
  if ((ShellCommandLineGetFlag (ParamPackage, L"-no_crypto_ext")))
     policy->crypto_support = FALSE;

  // Options with Values
  if (ShellCommandLineGetFlag (ParamPackage, L"-t")) {
      CmdLineArg  = ShellCommandLineGetValue (ParamPackage, L"-t");
      if (CmdLineArg == NULL)
      {
          Print(L"Invalid parameter passed for -t\n", 0);
          HelpMsg();
          return SHELL_INVALID_PARAMETER;
      }
      else
      {
          Status = gBS->AllocatePool(EfiBootServicesData,
                                     StrLen(CmdLineArg),
                                     (VOID **) &g_execute_tests);
          if (EFI_ERROR(Status))
          {
              Print(L"Allocate memory for -t failed\n", 0);
              return ACS_PARSE_SKIP_RUN;
          }

          /* Check if the first value to -t is a decimal character. */
          if (!ShellIsDecimalDigitCharacter(*CmdLineArg)) {
              Print(L"Invalid parameter passed for -t\n", 0);
              HelpMsg();
              return SHELL_INVALID_PARAMETER;
          }

          g_execute_tests[0] = StrDecimalToUintn((CONST CHAR16 *)(CmdLineArg + 0));
          for (i = 0; i < StrLen(CmdLineArg); i++) {
              if (*(CmdLineArg + i) == L',') {
                  g_execute_tests[++g_num_tests] = StrDecimalToUintn(
                                                          (CONST CHAR16 *)(CmdLineArg + i + 1));
              }
          }

          g_num_tests++;
        }
  }

  // Options with Values
  if (ShellCommandLineGetFlag (ParamPackage, L"-m")) {
      CmdLineArg  = ShellCommandLineGetValue (ParamPackage, L"-m");
      if (CmdLineArg == NULL)
      {
          Print(L"Invalid parameter passed for -m\n", 0);
          HelpMsg();
          return SHELL_INVALID_PARAMETER;
      }
      else
      {
          Status = gBS->AllocatePool(EfiBootServicesData,
                                     StrLen(CmdLineArg),
                                     (VOID **) &g_execute_modules);
          if (EFI_ERROR(Status))
          {
              Print(L"Allocate memory for -m failed\n", 0);
              return ACS_PARSE_SKIP_RUN;
          }

          /* Check if the first value to -m is a decimal character. */
          if (!ShellIsDecimalDigitCharacter(*CmdLineArg)) {
              Print(L"Invalid parameter passed for -m\n", 0);
              HelpMsg();
              return SHELL_INVALID_PARAMETER;
          }

          g_execute_modules[0] = StrDecimalToUintn((CONST CHAR16 *)(CmdLineArg + 0));
          for (i = 0; i < StrLen(CmdLineArg); i++) {
              if (*(CmdLineArg + i) == L',') {
                  g_execute_modules[++g_num_modules] = StrDecimalToUintn(
                                                          (CONST CHAR16 *)(CmdLineArg + i + 1));
              }
          }

          g_num_modules++;
      }
  }

  if (ShellCommandLineGetFlag (ParamPackage, L"-skip-dp-nic-ms")) {
    policy->pcie_skip_dp_nic_ms = TRUE;
  } else {
    policy->pcie_skip_dp_nic_ms = FALSE;
  }

  if (ShellCommandLineGetFlag (ParamPackage, L"-p2p")) {
    policy->pcie_p2p = TRUE;
  } else {
    policy->pcie_p2p = FALSE;
  }

  if (ShellCommandLineGetFlag (ParamPackage, L"-cache")) {
    policy->pcie_cache_present = TRUE;
  } else {
    policy->pcie_cache_present = FALSE;
  }

  CmdLineArg  = ShellCommandLineGetValue (ParamPackage, L"-el1skiptrap");
  if (CmdLineArg != NULL) {
    UINTN arg_len = StrLen(CmdLineArg);
    UINTN token_start = 0;
    UINTN token_end = 0;

    while (token_start < arg_len) {
      token_end = token_start;
      while (token_end < arg_len && CmdLineArg[token_end] != L','
                                 && CmdLineArg[token_end] != L'\n'
                                 && CmdLineArg[token_end] != L'\r')
        token_end++;

      while (token_start < token_end &&
             (CmdLineArg[token_start] == L' ' || CmdLineArg[token_start] == L'\t'))
        token_start++;
      while (token_end > token_start &&
             (CmdLineArg[token_end - 1] == L' ' || CmdLineArg[token_end - 1] == L'\t'))
        token_end--;

      if (token_end > token_start) {
        CHAR16 token[32];
        UINTN tlen = token_end - token_start;
        UINTN ii;

        if (tlen >= (sizeof(token) / sizeof(token[0])))
          tlen = (sizeof(token) / sizeof(token[0])) - 1;
        for (ii = 0; ii < tlen; ii++)
          token[ii] = CmdLineArg[token_start + ii];
        token[tlen] = L'\0';

        if (w_ascii_streq_caseins(token, L"pmsidr")) {
          policy->el1skiptrap_mask |= EL1SKIPTRAP_PMSIDR;
        } else if (w_ascii_streq_caseins(token, L"cntpct")) {
          policy->el1skiptrap_mask |= EL1SKIPTRAP_CNTPCT;
        } else if (w_ascii_streq_caseins(token, L"devmem")) {
          policy->el1skiptrap_mask |= EL1SKIPTRAP_DEVMEM;
        } else {
          Print(L"Invalid -el1skiptrap token: %s\n", token);
          HelpMsg();
          return SHELL_INVALID_PARAMETER;
        }
      }

      token_start = (token_end < arg_len) ? token_end + 1 : token_end;
    }
  }
  //
  // Initialize global counters
  //
  g_acs_tests_total = 0;
  g_acs_tests_pass  = 0;
  g_acs_tests_fail  = 0;

  return(0);
}

#define BSA_LEVEL_PRINT_FORMAT(level, only) ((level > BSA_MAX_LEVEL_SUPPORTED) ? \
    ((only) != 0 ? "\nStarting tests for only level FR " : "\nStarting tests for level FR ") : \
    ((only) != 0 ? "\nStarting tests for only level %2d " : "\nStarting tests for level %2d "))

VOID FlushImage (VOID)
{
  EFI_LOADED_IMAGE_PROTOCOL   *ImageInfo;
  EFI_STATUS Status;
  Status = gBS->HandleProtocol (gImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&ImageInfo);
  if(EFI_ERROR (Status))
  {
    return;
  }

  val_pe_cache_clean_range((UINT64)ImageInfo->ImageBase, (UINT64)ImageInfo->ImageSize);

}

UINT32
createPeInfoTable (
)
{
  UINT32 Status;
  UINT64 *PeInfoTable;

  PeInfoTable = val_aligned_alloc(SIZE_4K, PE_INFO_TBL_SZ);

  Status = val_pe_create_info_table(PeInfoTable);

  return Status;
}

UINT32
createGicInfoTable (
)
{
  UINT32 Status;
  UINT64 *GicInfoTable;

  GicInfoTable = val_aligned_alloc(SIZE_4K, GIC_INFO_TBL_SZ);

  Status = val_gic_create_info_table(GicInfoTable);

  return Status;
}

VOID
createTimerInfoTable(
)
{
  UINT64 *TimerInfoTable;

  TimerInfoTable = val_aligned_alloc(SIZE_4K, TIMER_INFO_TBL_SZ);

  val_timer_create_info_table(TimerInfoTable);
}

VOID
createWatchdogInfoTable(
)
{
  UINT64 *WdInfoTable;

  WdInfoTable = val_aligned_alloc(SIZE_4K, WD_INFO_TBL_SZ);

  val_wd_create_info_table(WdInfoTable);
}


VOID
createPcieVirtInfoTable(
)
{
  UINT64 *PcieInfoTable;
  UINT64 *IoVirtInfoTable;

  PcieInfoTable   = val_aligned_alloc(SIZE_4K, PCIE_INFO_TBL_SZ);

  val_pcie_create_info_table(PcieInfoTable);

  IoVirtInfoTable = val_aligned_alloc(SIZE_4K, IOVIRT_INFO_TBL_SZ);

  val_iovirt_create_info_table(IoVirtInfoTable);
}

VOID
createPeripheralInfoTable(
)
{
  UINT64 *PeripheralInfoTable;
  UINT64 *MemoryInfoTable;

  PeripheralInfoTable = val_aligned_alloc(SIZE_4K, PERIPHERAL_INFO_TBL_SZ);

  val_peripheral_create_info_table(PeripheralInfoTable);

  MemoryInfoTable = val_aligned_alloc(SIZE_4K, MEM_INFO_TBL_SZ);

  val_memory_create_info_table(MemoryInfoTable);
}

VOID
createSmbiosInfoTable(
)
{
  UINT64 *SmbiosInfoTable;

  SmbiosInfoTable = val_aligned_alloc(SIZE_4K, SMBIOS_INFO_TBL_SZ);

  val_smbios_create_info_table(SmbiosInfoTable);
}

VOID
freeBsaAcsMem()
{
  val_pe_free_info_table();
  val_gic_free_info_table();
  val_timer_free_info_table();
  val_wd_free_info_table();
  val_pcie_free_info_table();
  val_iovirt_free_info_table();
  val_peripheral_free_info_table();
  val_smbios_free_info_table();

}

UINT32
execute_tests()
{
  VOID               *branch_label;
  UINT32             Status;

  val_print(INFO, "\n\n BSA Architecture Compliance Suite");
  val_print(INFO, "\n        Version %d.", BSA_ACS_MAJOR_VER);
  val_print(INFO, "%d.", BSA_ACS_MINOR_VER);
  val_print(INFO, "%d\n", BSA_ACS_SUBMINOR_VER);


  val_print(INFO, BSA_LEVEL_PRINT_FORMAT(g_bsa_level, g_bsa_only_level),
                                   (g_bsa_level > BSA_MAX_LEVEL_SUPPORTED) ? 0 : g_bsa_level);

  if (g_bsa_only_level)
    g_bsa_level = 0;

  val_print(INFO, "(Print level is %2d)\n\n", acs_policy_get_print_level());
  val_print(INFO, "\n Creating Platform Information Tables\n");


  Status = createPeInfoTable();
  if (Status) {
      if (g_acs_log_file_handle)
        ShellCloseFile(&g_acs_log_file_handle);
     return Status;
  }

  Status = createGicInfoTable();
  if (Status) {
      if (g_acs_log_file_handle)
        ShellCloseFile(&g_acs_log_file_handle);
      return Status;
  }

  createTimerInfoTable();
  createWatchdogInfoTable();
  createPcieVirtInfoTable();
  createPeripheralInfoTable();
  createSmbiosInfoTable();

  val_allocate_shared_mem();

  FlushImage();
  val_bsa_execute_tests(g_sw_view);

  /* Initialise exception vector, so any unexpected exception gets handled by default
     BSA exception handler */
  branch_label = &&print_test_status;
  val_pe_context_save(AA64ReadSp(), (uint64_t)branch_label);
  val_pe_initialize_default_exception_handler(val_pe_default_esr);

print_test_status:
  val_print(ERROR, "\n     -------------------------------------------------------\n");
  val_print(ERROR, "     Total Tests run  = %4d", g_acs_tests_total);
  val_print(ERROR, "  Tests Passed  = %4d", g_acs_tests_pass);
  val_print(ERROR, "  Tests Failed = %4d\n", g_acs_tests_fail);
  val_print(ERROR, "     -------------------------------------------------------\n");

  freeBsaAcsMem();

  if (g_dtb_log_file_handle) {
    ShellCloseFile(&g_dtb_log_file_handle);
  }

  val_print(ERROR, "\n      *** BSA tests complete. Reset the system. ***\n\n");

  /***  Starting memory model consistency tests ***/
  val_print(ERROR, "\n\n      *** Starting memory model consistency tests ***  \n");
  val_print(ERROR, "\nInitializing kvm-unit-tests framework ...");
  val_print(ERROR, "\nLoad address of the image is: 0x%lx\n", (unsigned long)&_textbsa);
  mem_model_execute_tests(myImageHandle, mySystemTable);

  if (g_acs_log_file_handle) {
    ShellCloseFile(&g_acs_log_file_handle);
  }

  val_pe_context_restore(AA64WriteSp(g_stack_pointer));

  return 0;
}
