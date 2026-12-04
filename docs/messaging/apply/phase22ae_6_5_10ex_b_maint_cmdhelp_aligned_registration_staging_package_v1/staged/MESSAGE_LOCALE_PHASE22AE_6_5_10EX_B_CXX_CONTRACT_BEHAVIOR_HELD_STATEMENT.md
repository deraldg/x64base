# EX-B C++ Contract Behavior-Held Statement

`src/maintenance/generated_help_runtime_contract.hpp` and `.cpp` are contract evidence only at this gate. They define generated HELP runtime smoke expectations, including `SETPATH DBF`, `SETPATH INDEXES`, `WORKSPACE OPEN DBF`, and rejection of `DO cmdhelp` and `GOTO <n>` placeholders.

They remain behavior-held until a separate CMake/runtime wiring source patch is authorized and validated.
