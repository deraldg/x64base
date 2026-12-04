# Message Locale Phase 22S1.1 -- HELP_HINT_COMMAND Route Relocation

Phase 22S1.1 repairs the runtime finding from the first S1 smoke.

Observed runtime:

```text
No help found for: __MSG22S1_UNKNOWN__
Try FOXHELP (no args) to list commands.
```

Finding:

The S1 route was inserted after `show_fox_topic_local(opts.term)`. That local
FOX fallback emitted the message and returned before the active provider hint
could run.

Repair:

Move the narrow `HELP_HINT_COMMAND` active-provider route before
`show_fox_topic_local(opts.term)`, while keeping broad FOX fallback preserved if
the active message catalog is unavailable.

Boundaries remain unchanged: no HELP DATA, CMDHELPCHK, command registry, active
DBF/CDX/LMDB, manualgen, or Data Dictionary/SelfDoc mutation.
