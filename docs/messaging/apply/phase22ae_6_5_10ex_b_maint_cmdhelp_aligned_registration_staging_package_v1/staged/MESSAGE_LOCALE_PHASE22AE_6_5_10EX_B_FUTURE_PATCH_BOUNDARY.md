# EX-B Future Patch Boundary

EX-B does not patch source. A future source patch, if authorized, must remain surgical and update source-comment usage contracts where command-facing behavior or text changes.

Potential later patch targets:

- `src/cli/cmd_maint.cpp` for read-only MAINT visibility/status text.
- maintenance registry/documentation artifacts if a persistent registry is selected.
- no `cmdhelp.cpp` behavior changes unless specifically authorized.
- no C++ runtime wiring for `generated_help_runtime_contract.*` unless separately authorized.
