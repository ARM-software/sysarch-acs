# Common CLI Arguments

All ACS binaries and Linux user-space applications (`Bsa.efi`, `Sbsa.efi`,
`PC_bsa.efi`, `Vbsa.efi`, `bsa_app`, `sbsa_app`, `pcbsa_app`, etc.) share the
same runtime interface. Rule identifiers use the prefixes `B_*`, `SB_*`, `P_*`,
or `V_*` depending on the specification. This guide consolidates the option
semantics so individual READMEs can simply reference it.

## CLI reference

| Option | Applies to | Description |
| --- | --- | --- |
| `-a {bsa\|sbsa\|pcbsa}` | xBSA | Choose which checklist the composite binary validates; also gates the level validation for `-l`, `-only`, and `-fr`. |
| `-cache` | BSA & SBSA | Declare that the PCIe hierarchy exposes an address translation cache so PAL enables the related exerciser tests. |
| `-dtb` | BSA | Dump the platform Device Tree Blob to the active filesystem for debug review. |
| `-el1skiptrap <tokens>` | VBSA | Skip specific EL1 register reads that trap in the current environment.<br>Supported tokens include `cntpct` for EL1 physical counter accesses, `pmsidr` for `PMSIDR_EL1`, and `devmem` to skip the device-memory phase of `B_MEM_01` and continue with the normal-memory checks;<br>use only when the trap is expected and document the coverage gap. |
| `-f <path>` | All | Copy UART output to the specified file on the active filesystem (for example, `-f fs0:\logs\run.txt`). |
| `-fr` | All | Include future-requirement (FR) rules for the selected specification. |
| `-help`, `-h` | All | Display the full usage banner inside the UEFI shell. |
| `-l <level>` | All | Execute all rules up to the chosen level (for example, SBSA levels 1-8). |
| `-m <modules>` | All | Run only the listed modules (comma-separated). Valid names include `PE`, `GIC`, `PERIPHERAL`, `MEM_MAP`, `MEMORY`, `PMU`, `RAS`, `SMMU`, `TIMER`, `WATCHDOG`, `NIST`, `PCIE`, `MPAM`, `ETE`, `TPM`, `CXL`, and `POWER_WAKEUP`; unsupported modules in the active binary are ignored. |
| `-mmio` | All | Log every `pal_mmio_read` / `pal_mmio_write` invocation; combine with `-v 1` to focus on MMIO tracing. |
| `-no_crypto_ext` | All | Report that architectural crypto extensions are absent or disabled (for export control or platform reasons). |
| `-only <level>` | All | Run only the rules that match the provided level. |
| `-os`, `-hyp`, `-ps` | BSA | Software-view filters; combine the flags to restrict execution to OS, hypervisor, or platform-security content. |
| `-p2p` | All | Indicate that the PCIe hierarchy supports peer-to-peer transactions so related checks run. |
| `-pe-timeout-mult <N>` | All except PFDI | Multiply the shared multi-PE completion polling budget by the positive integer `N` (default `10`). |
| `-r <rules\|file>` | All | Run only the supplied rule IDs or the IDs provided in a file (same format as `-skip`). |
| `-rule-cache` | Rule-based UEFI apps | Opt in to reuse of completed base-rule results within the current run. Reused results remain reported with a `(cached)` marker. |
| `-skip <rules\|file>` | All | Skip the listed rule IDs (comma-separated) or load IDs from a text file (comments start with `#`; commas/newlines are accepted). |
| `-skip-dp-nic-ms` | All | Skip PCIe exerciser coverage for DisplayPort, network, and mass-storage devices when those endpoints are unavailable. |
| `-skipmodule <modules>` | All | Exclude the listed modules from the run (for example, `-skipmodule PE,GIC`). |
| `-slc <type>` | SBSA | Provide the system last-level cache implementation (`1` for PPTT PE-side cache, `2` for HMAT memory-side cache). |
| `-timeout [microseconds]` | BSA/SBSA-family and memory-test UEFI apps | Set polling, wakeup, watchdog and timer budgets in microseconds (500..2000000). Without a value, polling defaults to 1 ms (`POLL_TIMEOUT_DEFAULT`); hardware timer defaults are retained. |
| `-v <level>` | All | Set verbosity: 5=ERROR, 4=WARN, 3=TEST, 2=DEBUG, 1=INFO. |

## Opt-in rule result reuse

`-rule-cache` reuses a completed result only for the same base-rule ID within
one suite invocation. Each run resets the result map, including when a later
run changes the PE count or rule selections. This cache does not merge different
rule IDs that share a test entry, and unknown results are not reused.
Rules whose tests depend on the parent rule are marked
`.cache_policy = RULE_CACHE_RERUN` in `val/src/rule_metadata.c` and always run again.
Aliases still traverse and report their children, so
skip filtering, aggregation and cycle/depth checks remain active.

The option is off by default. It skips repeat execution, including test side
effects; use it only when once-per-run execution is appropriate for the selected
rules. Omit it when investigating order-dependent or repeat-execution behavior.
This option does not change the existing SYS-MPAM test-entry cache.

Baremetal builds can opt in with `cmake --preset sbsa -DACS_RULE_CACHE=ON`.
Non-CMake integrations can set the execution policy's `rule_cache_enabled`
field before calling `run_tests()`.

Refer to each specification README for other variant-level constraints, rule
prefix conventions, and concrete invocation examples tailored to that ACS
target.

---
*Copyright (c) 2026, Arm Limited and Contributors. All rights reserved.*
