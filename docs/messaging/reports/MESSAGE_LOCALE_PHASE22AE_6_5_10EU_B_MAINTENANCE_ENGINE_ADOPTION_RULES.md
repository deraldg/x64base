# Generated HELP Maintenance Adoption Rules

1. Python 3.12 is the canonical repeatable maintenance logic.
2. PowerShell wrappers are convenience launchers only.
3. Temporary DotScript smoke scripts must be self-contained and use explicit SETPATH DBF/INDEXES.
4. Temporary smoke scripts must not call `DO cmdhelp` or copy system `.dts` scripts.
5. Generated runtime scripts must not contain `GOTO <n>` placeholders.
6. Active HELP writes require explicit gated authorization.
7. CMDHELPCHK, latest pointer, active CDX/LMDB, and C++ runtime behavior remain separate gates.
