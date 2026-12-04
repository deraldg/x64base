# Message Locale Phase 22S1.2 -- Marker-Based HELP_HINT_COMMAND Route Relocation

Phase 22S1.1 blocked because the live `cmd_help.cpp` route shape did not match the
exact replacement block. Phase 22S1.2 uses marker-based relocation instead.

It finds the existing `MSG-022S1` route marker block and moves it before:

```text
if (show_fox_topic_local(opts.term)) return;
```

This addresses the first S1 smoke result where the local FOX fallback emitted:

```text
No help found for: __MSG22S1_UNKNOWN__
Try FOXHELP (no args) to list commands.
```

Boundaries remain unchanged: no HELP DATA, CMDHELPCHK, command registry, active
DBF/CDX/LMDB, manualgen, or Data Dictionary/SelfDoc mutation.
