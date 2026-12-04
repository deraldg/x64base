# EP-B Cross-Platform HELP Generator C++ Runtime Integration Plan

Status: `MESSAGE_CATALOG_PHASE22AE_6_5_10EP_B_CROSS_PLATFORM_HELP_GENERATOR_CXX_RUNTIME_INTEGRATION_PLAN_REPORT_ONLY_GREEN_CXX_PLAN_CAPTURED_IMPLEMENTATION_HELD`

Created: 2026-06-10T16:12:10Z

## Preconditions

- EO-B v1.1 green status found: 1
- EO-B v1.1 savepoint present: 1

## Summary

EP-B is report-only. It plans C++/DotTalk++ runtime integration for the repeatable Python 3.12 generated-HELP maintenance lane.

- C++ runtime integration points planned: 4
- Runtime/DotScript contracts planned: 2
- Source patch plan rows: 14

## Lightweight source discovery

- cmd_help: src/cli/cmd_help.cpp, src/cli/cmd_help.hpp
- cmd_dotscript: src/cli/cmd_dotscript.cpp
- workspace: src/cli/cmd_workspace.cpp
- setpath: src/cli/cmd_setpath.cpp
- cmdhelpchk: no direct candidate found by lightweight scan
- help_discovery: src/cli/cmdhelp.cpp, src/cli/cmd_dothelp.cpp, src/cli/cmd_foxhelp.cpp, src/cli/cmd_help.cpp, src/cli/cmd_help_grouped.cpp, src/cli/cmd_pshell_help.cpp, src/cli/cmd_sql_help.cpp, src/cli/command_helpchk.cpp, src/cli/helpdata_cmdhelp_bridge.cpp, src/cli/help_beta.cpp
- dotscript_discovery: src/cli/cmd_dotscript.cpp, src/cli/dotscript_var_name.cpp, src/cli/init_script_runner.cpp, src/cli/script_reader.cpp, src/cli/shell_transcript.cpp, src/cli/dotscript_var_name.hpp, src/cli/init_script_runner.hpp, src/cli/script_reader.hpp, src/cli/shell_transcript.hpp
- workspace_discovery: src/cli/cmd_workspace.cpp, src/tv/foxtalk_workspace_view.cpp, src/tv/foxtalk_workspace_window.cpp, src/workspace/schema_workspace.cpp
- setpath_discovery: src/cli/cmd_setpath.cpp, src/cli/cmd_setpath_command.cpp, src/common/path_resolver.cpp, src/common/path_state.cpp, src/datadict/ddict_catalog_paths.cpp

## Boundaries

- active HELP DBF write by EP-B: 0
- HELP DATA apply by EP-B: 0
- CMDHELPCHK apply by EP-B: 0
- source mutation by EP-B: 0
- latest pointer changed by EP-B: 0
- active CDX/LMDB rebuild by EP-B: 0
- C++ behavior changed by EP-B: 0

## Next Gate

`HOLD_OR_AUTHORIZE_PHASE22AE_6_5_10EQ_B_CROSS_PLATFORM_HELP_GENERATOR_CXX_RUNTIME_INTEGRATION_SOURCE_PATCH_PREVIEW`

No C++ patch is authorized by this report.
