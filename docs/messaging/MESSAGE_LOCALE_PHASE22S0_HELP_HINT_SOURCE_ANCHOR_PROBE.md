# Message Locale Phase 22S.0 -- HELP Hint Source Anchor Probe

Phase 22S.0 is report-only.

The live `src/cli/cmd_help.cpp` evidence shows a broad HELP router. It has a
stable generic no-argument HELP line and a final `No help found for:` branch, but
the final branch is behind legacy fallback behavior. Patching without a probe
would risk choosing a misleading anchor.

Selected candidate for the next guarded patch:

```text
A3 post-reflected command/topic fallback hint
symbol: HELP_HINT_COMMAND
source: src/cli/cmd_help.cpp
```

Boundaries: no source, HELP DATA, CMDHELPCHK, command registry, active catalog,
manualgen, or Data Dictionary/SelfDoc mutation.
