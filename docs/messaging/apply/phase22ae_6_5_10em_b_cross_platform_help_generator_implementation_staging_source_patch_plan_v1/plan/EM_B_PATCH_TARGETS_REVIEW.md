# EM-B Cross-Platform HELP Generator Implementation Staging Source Patch Plan

Status: `MESSAGE_CATALOG_PHASE22AE_6_5_10EM_B_CROSS_PLATFORM_HELP_GENERATOR_IMPLEMENTATION_STAGING_SOURCE_PATCH_PLAN_GREEN_REPORT_ONLY_PATCH_SCOPE_CAPTURED_IMPLEMENTATION_HELD`

## Scope

EM-B is report-only. It converts EL-B's Python/C++ implementation preview into a source/tooling patch staging plan. It identifies patch areas, likely targets, contracts, and tests, but it does not change source or active HELP data.

## Preconditions

- EL-B green status found: 1
- EL-B savepoint present: 1

## Boundary

- implementation_executed_by_em_b: 0
- source_files_written_by_em_b: 0
- active_help_dbf_write_by_em_b: 0
- help_data_apply_by_em_b: 0
- cmdhelpchk_apply_by_em_b: 0
- latest_pointer_changed_by_em_b: 0
- active_cdx_lmdb_rebuild_by_em_b: 0

## Planned Patch Rows

| Row | Patch area | Intent | Implementation now | Future gate |
|---|---|---|---:|---|
| EMB-001 | python_package_layout | Create or standardize a Python 3.12 maintenance module for generated HELP lanes. | 0 | EN-B guarded source/tooling patch staging after file review |
| EMB-002 | candidate_row_generation | Generate complete HELP_TOPIC/HELP_ARTIFACTS/HELP_SECTION/HELP_LINE rows before any active append. | 0 | EN-B patch staging |
| EMB-003 | schema_manifest | Move active HELP field requirements into a machine-readable manifest used by generator and validator. | 0 | EN-B patch staging |
| EMB-004 | collision_classifier | Preserve DY-B classification behavior: exact active key/text collisions block; backup mirrors and generic markers do not. | 0 | EN-B patch staging |
| EMB-005 | runtime_smoke_generator | Generate self-contained DotScript runtime smokes with explicit SETPATH DBF/INDEXES and real recnos or proven lookup commands. | 0 | EN-B patch staging |
| EMB-006 | runtime_execution_contract | Replace default stdin piping with prepare-run-review contract. | 0 | EN-B patch staging |
| EMB-007 | transcript_review | Formalize EI-B v1.2 transcript review rules. | 0 | EN-B patch staging |
| EMB-008 | cxx_dotscript_contracts | Review/possibly patch C++ DotScript transcript and resolution docs/contracts without changing behavior unless authorized. | 0 | EN-B C++ source patch plan only |
| EMB-009 | cxx_help_readback_surface | Plan native read-only HELP proof surfaces so Python does not guess runtime behavior. | 0 | EN-B C++ source patch plan only |
| EMB-010 | test_smoke_contracts | Create repeatable tests for generated row completeness and runtime smoke generation. | 0 | EN-B test staging plan |
| EMB-011 | savepoint_and_status_contract | Standardize green/blocked status, savepoint detection, and duplicate savepoint handling across Python tools. | 0 | EN-B patch staging |
| EMB-012 | shell_wrapper_transition | Keep PowerShell as convenience launcher only and add cross-platform Python invocation instructions. | 0 | EN-B wrapper staging |
| EMB-013 | documentation_and_support_rules | Promote EJ/EK/EL support rules into permanent maintenance docs. | 0 | EN-B documentation staging |
| EMB-014 | held_mutation_gates | Keep active HELP, CMDHELPCHK, source, latest pointer, CDX, and LMDB as separate explicit gates. | 0 | Every future generated HELP maintenance phase |

## Required Implementation Doctrine

- Canonical repeatable maintenance logic belongs in Python 3.12 and/or C++/DotTalk++ runtime code.
- Shell wrappers are transitional convenience only and must not contain maintenance decisions.
- Runtime smoke DotScripts for temporary proof must be self-contained with explicit `SETPATH DBF` and `SETPATH INDEXES`.
- No package may copy, shadow, or modify system `.dts` scripts for temporary validation.
- No generated runtime script may contain unresolved placeholders such as `GOTO <n>`.
- Source/comment usage contracts must be updated with any future C++ command/runtime behavior changes.
- Active HELP/CMDHELPCHK/source/latest/CDX/LMDB gates remain separate.

## Next Gate

`HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10EN_B_CROSS_PLATFORM_HELP_GENERATOR_SOURCE_PATCH_STAGING_PACKAGE`
