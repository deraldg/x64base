# EX-B MAINT/CMDHELP-Aligned Registration Staging

Status: `MESSAGE_CATALOG_PHASE22AE_6_5_10EX_B_MAINT_CMDHELP_ALIGNED_REGISTRATION_STAGING_PACKAGE_GREEN_REGISTRATION_STAGING_CAPTURED_APPLY_HELD`
Created UTC: `2026-06-10T17:51:10Z`

## Purpose

Stage candidate registration evidence for the adopted Python 3.12 generated-HELP maintenance engine, aligned with MAINT, CMDHELP, helpdata_cmdhelp_bridge, and behavior-held C++ contract files.

This package writes only report/staged-candidate artifacts. It does not patch source, mutate active HELP, run HELP DATA apply, run CMDHELPCHK apply, change latest pointers, rebuild CDX/LMDB, or change C++ behavior.

## Staging rows

- **MAINT_LANE_VISIBILITY** — `stage_adopt` — MAINT should expose generated HELP maintenance as a messaging/help maintenance lane, read-only first wave.
- **MAINT_STATUS_SUMMARY** — `stage_adopt` — Candidate future MAINT STATUS wording should report Python engine adoption and held runtime wiring.
- **MAINT_COOKBOOK_POINTER** — `stage_adopt` — Candidate future MAINT COOKBOOK should point to docs/messaging/GENERATED_HELP_MAINTENANCE.md.
- **PYTHON_ENGINE_CANONICAL_LOGIC** — `stage_adopt` — Register tools/messaging/help_generator as canonical Python 3.12 generated HELP maintenance logic.
- **POWERSHELL_WRAPPER_POLICY** — `stage_adopt` — Register PowerShell launchers as convenience wrappers only, not canonical logic.
- **CMDHELP_OWNER_BOUNDARY** — `stage_adopt` — Register CMDHELP as current HELP DATA build/report owner; Python supports validation and proof.
- **HELPDATA_BRIDGE_SOURCE_EVIDENCE** — `stage_adopt` — Register helpdata_cmdhelp_bridge and @dottalk.usage v1 as source-evidence path into HELP DATA.
- **CXX_CONTRACT_BEHAVIOR_HELD** — `stage_adopt` — Register generated_help_runtime_contract.* as behavior-held contract evidence.
- **DOTSCRIPT_SMOKE_RULE** — `stage_adopt` — Register self-contained SETPATH DBF/INDEXES smoke scripts; ban DO cmdhelp and GOTO <n>.
- **TRANSCRIPT_REVIEW_RULE** — `stage_adopt` — Register transcript review as required runtime visibility proof.
- **CMDHELPCHK_APPLY** — `stage_hold` — CMDHELPCHK integration/apply remains a separate explicit gate.
- **ACTIVE_HELP_WRITE** — `stage_hold` — Active HELP DBF writes and HELP DATA apply remain separate explicit authorization gates.
- **LATEST_CDX_LMDB** — `stage_hold` — Latest pointer updates and CDX/LMDB rebuild automation remain held.
- **CMAKE_RUNTIME_WIRING** — `stage_hold` — C++ build/runtime wiring remains held until a separate source patch gate.
- **MAINT_SOURCE_PATCH** — `stage_provisional` — Future source patch may update MAINT output and @dottalk.usage only after review.
- **REGISTRY_ARTIFACT_SELECTION** — `stage_provisional` — Final persistent registration artifact/table choice remains provisional until staging review.

## Staged artifacts

- `docs\messaging\apply\phase22ae_6_5_10ex_b_maint_cmdhelp_aligned_registration_staging_package_v1\staged\MESSAGE_LOCALE_PHASE22AE_6_5_10EX_B_REGISTRATION_STAGING_MANIFEST.json`
- `docs\messaging\apply\phase22ae_6_5_10ex_b_maint_cmdhelp_aligned_registration_staging_package_v1\staged\MESSAGE_LOCALE_PHASE22AE_6_5_10EX_B_REGISTRATION_STAGING_ROWS.csv`
- `docs\messaging\apply\phase22ae_6_5_10ex_b_maint_cmdhelp_aligned_registration_staging_package_v1\staged\MESSAGE_LOCALE_PHASE22AE_6_5_10EX_B_MAINT_CANDIDATE_STATUS_TEXT.md`
- `docs\messaging\apply\phase22ae_6_5_10ex_b_maint_cmdhelp_aligned_registration_staging_package_v1\staged\MESSAGE_LOCALE_PHASE22AE_6_5_10EX_B_CMDHELP_BOUNDARY_STATEMENT.md`
- `docs\messaging\apply\phase22ae_6_5_10ex_b_maint_cmdhelp_aligned_registration_staging_package_v1\staged\MESSAGE_LOCALE_PHASE22AE_6_5_10EX_B_CXX_CONTRACT_BEHAVIOR_HELD_STATEMENT.md`
- `docs\messaging\apply\phase22ae_6_5_10ex_b_maint_cmdhelp_aligned_registration_staging_package_v1\staged\MESSAGE_LOCALE_PHASE22AE_6_5_10EX_B_FUTURE_PATCH_BOUNDARY.md`

## Source alignment checks

- **MAINT_INSPECTION_SURFACE** — preferred `src/cli/cmd_maint.cpp`, found `src\cli\cmd_maint.cpp`, markers passed `7`
- **CMDHELP_CURRENT_HELP_DATA_SURFACE** — preferred `src/cli/cmdhelp.cpp`, found `src\cli\cmdhelp.cpp`, markers passed `5`
- **HELPDATA_CMDHELP_BRIDGE** — preferred `src/cli/helpdata_cmdhelp_bridge.cpp`, found `src\cli\helpdata_cmdhelp_bridge.cpp`, markers passed `6`
- **GENERATED_HELP_CXX_RUNTIME_CONTRACT_CPP** — preferred `src/maintenance/generated_help_runtime_contract.cpp`, found `src\maintenance\generated_help_runtime_contract.cpp`, markers passed `7`
- **GENERATED_HELP_CXX_RUNTIME_CONTRACT_HPP** — preferred `src/maintenance/generated_help_runtime_contract.hpp`, found `src\maintenance\generated_help_runtime_contract.hpp`, markers passed `3`

## Boundary

All protected mutation gates are held.

