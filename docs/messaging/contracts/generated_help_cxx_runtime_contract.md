
# Generated HELP C++ Runtime Contract

Phase: 22AE.6.5.10ER-B

This contract stages a behavior-neutral C++ helper surface for generated HELP
runtime smoke support. It does not register a command, does not change runtime
behavior, and does not mutate HELP/CMDHELPCHK/source/latest/CDX/LMDB.

## Intent

Python 3.12 remains the cross-platform maintenance engine. C++ should provide
small deterministic runtime contract helpers only when native behavior needs to
be described, checked, or later exposed through a guarded command.

## Rules

1. Generated HELP runtime smokes must use explicit `SETPATH DBF` and
   `SETPATH INDEXES`.
2. Temporary validation scripts must not call `DO cmdhelp`.
3. Temporary validation scripts must not copy, shadow, or modify system `.dts`
   scripts.
4. Generated smokes must never contain `GOTO <n>` placeholders.
5. `DOTSCRIPT OUT` startup/banner markers are optional; workspace and target-row
   markers are required.
6. Any future command integration requires a separate source-comment usage
   contract and build/runtime validation gate.

## Staged Files

- `src/maintenance/generated_help_runtime_contract.hpp`
- `src/maintenance/generated_help_runtime_contract.cpp`

These files are not wired into CMake or command registration by ER-B.
