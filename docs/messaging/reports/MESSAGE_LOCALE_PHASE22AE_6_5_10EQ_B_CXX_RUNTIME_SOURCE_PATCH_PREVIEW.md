# EQ-B C++ Runtime Integration Source Patch Preview

Status: `MESSAGE_CATALOG_PHASE22AE_6_5_10EQ_B_CROSS_PLATFORM_HELP_GENERATOR_CXX_RUNTIME_INTEGRATION_SOURCE_PATCH_PREVIEW_GREEN_REPORT_ONLY_PATCH_PREVIEW_CAPTURED_IMPLEMENTATION_HELD`

## Summary

EQ-B is report-only. It previews C++ runtime integration source patch scope for the repeatable generated HELP maintenance lane.

## Preconditions

- EP-B green status found: 1
- EP-B savepoint present: 1

## Preview Rows

- **EQ001 / CXX_RUNTIME / DotScript transcript contract**: Document or expose DOTSCRIPT OUT transcript semantics so startup banner markers are optional when script-output proof is complete.
- **EQ002 / CXX_RUNTIME / SETPATH/WORKSPACE smoke contract**: Preserve explicit SETPATH DBF/INDEXES plus WORKSPACE OPEN DBF as supported temp-smoke pattern.
- **EQ003 / CXX_RUNTIME / Runtime row readback surface**: Preview a future maintenance command/API to read HELP rows by table and recno/key without Python guessing display format.
- **EQ004 / CXX_RUNTIME / DotScript nesting/resolution note**: Avoid nested DO cmdhelp in temp runs; clarify package-local resolution behavior in contracts.
- **EQ005 / SOURCE_CONTRACT / @dottalk.usage comments**: Any future command-surface source patch must update source-comment usage contracts in the same package.
- **EQ006 / PYTHON_CPP_BOUNDARY / Python prepares/reviews, C++ proves runtime**: Keep Python 3.12 as maintenance orchestrator while C++ exposes stable runtime evidence surfaces.
- **EQ007 / TEST / Runtime smoke transcript fixture**: Use EI-B real transcript as fixture for Python reviewer and future C++ readback comparisons.
- **EQ008 / GATE / Separate C++ patch authorization**: Hold C++ source writes until ER/ES staging with explicit authorization and build/smoke proof.

## C++ Candidate Files Observed

- `src/cli/cmd_dotscript.cpp` signals=DOTSCRIPT;WORKSPACE;CMDHELPCHK;HELP
- `src/cli/cmd_maint.cpp` signals=CMDHELPCHK;HELP;MAINT
- `src/cli/cmd_workspace.cpp` signals=WORKSPACE;SETPATH;HELP
- `src/cli/cmdhelp.cpp` signals=SETPATH;CMDHELPCHK;HELP
- `src/cli/cmdhelp.hpp` signals=HELP
- `src/cli/dotscript_var_name.cpp` signals=DOTSCRIPT
- `src/cli/dotscript_var_name.hpp` signals=DOTSCRIPT
- `src/cli/helpdata_cmdhelp_bridge.cpp` signals=SETPATH;HELP
- `src/cli/helpdata_cmdhelp_bridge.hpp` signals=CMDHELPCHK;HELP
- `src/tv/foxtalk_workspace_view.cpp` signals=WORKSPACE
- `src/tv/foxtalk_workspace_window.cpp` signals=WORKSPACE
- `src/workspace/schema_area_state.cpp` signals=WORKSPACE
- `src/workspace/schema_workspace.cpp` signals=WORKSPACE
- `src/workspace/workarea_manager.cpp` signals=WORKSPACE
- `src/workspace/workarea_slot.cpp` signals=WORKSPACE

## Boundary

- Implementation executed by EQ-B: 0
- Source files written by EQ-B: 0
- Active HELP DBF write by EQ-B: 0
- HELP DATA apply by EQ-B: 0
- CMDHELPCHK apply by EQ-B: 0
- Latest pointer changed by EQ-B: 0
- Active CDX/LMDB rebuild by EQ-B: 0
- C++ behavior changed by EQ-B: 0

Next gate: `HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10ER_B_CROSS_PLATFORM_HELP_GENERATOR_CXX_RUNTIME_SOURCE_PATCH_STAGING`
