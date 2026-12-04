# EW-B v1.1 MAINT/CMDHELP-Aligned Registration Implementation Preview

Status: `MESSAGE_CATALOG_PHASE22AE_6_5_10EW_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_IMPLEMENTATION_PREVIEW_REPORT_ONLY_GREEN_MAINT_CMDHELP_ALIGNMENT_CAPTURED_MUTATION_HELD`
Created UTC: `2026-06-10T17:12:42Z`

## Purpose

Preview registration implementation for the adopted Python 3.12 generated-HELP maintenance engine, aligned to the existing MAINT inspection surface, CMDHELP current HELP DATA surface, helpdata_cmdhelp_bridge source-evidence path, and behavior-held generated_help_runtime_contract C++ files.

This package is report-only. It does not write source files, mutate HELP DATA, run CMDHELPCHK apply, change latest pointers, rebuild CDX/LMDB, or change C++ behavior.

## Alignment decisions

- **MAINT_LANE_REGISTRATION** — `adopt_preview` — Register generated HELP maintenance as a MAINT-visible messaging/help maintenance lane; MAINT remains read-only.
- **CMDHELP_BOUNDARY** — `adopt_preview` — Declare CMDHELP as current HELP DATA build/report owner; Python engine supports validation/proof and does not replace CMDHELP BUILD.
- **HELPDATA_BRIDGE_BOUNDARY** — `adopt_preview` — Preserve helpdata_cmdhelp_bridge as C++ artifact source path from docs/messages/source mining/@dottalk.usage.
- **PYTHON_ENGINE_REGISTRATION** — `adopt_preview` — Register Python 3.12 help_generator package as canonical repeatable maintenance logic.
- **POWERSHELL_POLICY** — `adopt_preview` — Register PowerShell wrappers as convenience launchers only.
- **CXX_CONTRACT_BEHAVIOR_HELD** — `adopt_preview` — Register generated_help_runtime_contract.* as behavior-held contract surface, not runtime behavior.
- **DOTSCRIPT_SMOKE_CONTRACT** — `adopt_preview` — Use self-contained SETPATH DBF/INDEXES runtime smoke DotScripts; no DO cmdhelp or GOTO <n>.
- **TRANSCRIPT_REVIEW_CONTRACT** — `adopt_preview` — Require transcript review proof for runtime visibility.
- **CMDHELPCHK_INTEGRATION** — `hold` — CMDHELPCHK apply/integration remains a separate gate.
- **CMAKE_RUNTIME_WIRING** — `hold` — Do not wire generated_help_runtime_contract.* into build/runtime without separate authorization.
- **ACTIVE_HELP_MUTATION** — `hold` — Direct active HELP writes/apply remain explicit authorization gates.
- **LATEST_CDX_LMDB_AUTOMATION** — `hold` — Latest pointer and active CDX/LMDB automation remain held.
- **MAINT_STATUS_FUTURE_PATCH** — `provisional` — Future patch may add MAINT status text for generated HELP engine after review.
- **REGISTRATION_ARTIFACT_SELECTION** — `provisional` — Final registry artifact/table choice remains preview-only until EX-B or later.

## Source alignment checks

- **MAINT_INSPECTION_SURFACE** (registration/inspection surface) — preferred `src/cli/cmd_maint.cpp`, found `src\cli\cmd_maint.cpp`, markers passed `7`
- **CMDHELP_CURRENT_HELP_DATA_SURFACE** (current HELP DATA build/report surface) — preferred `src/cli/cmdhelp.cpp`, found `src\cli\cmdhelp.cpp`, markers passed `5`
- **HELPDATA_CMDHELP_BRIDGE** (C++ bridge from command docs/contracts/source mining to HELP DATA artifacts) — preferred `src/cli/helpdata_cmdhelp_bridge.cpp`, found `src\cli\helpdata_cmdhelp_bridge.cpp`, markers passed `6`
- **GENERATED_HELP_CXX_RUNTIME_CONTRACT_CPP** (behavior-held C++ generated HELP runtime smoke contract implementation) — preferred `src/maintenance/generated_help_runtime_contract.cpp`, found `src\maintenance\generated_help_runtime_contract.cpp`, markers passed `7`
- **GENERATED_HELP_CXX_RUNTIME_CONTRACT_HPP** (behavior-held C++ generated HELP runtime smoke contract declaration) — preferred `src/maintenance/generated_help_runtime_contract.hpp`, found `src\maintenance\generated_help_runtime_contract.hpp`, markers passed `3`

## Boundary

All mutation gates are held: source files, active HELP, HELP DATA apply, CMDHELPCHK, latest pointer, CDX/LMDB, and C++ behavior.

