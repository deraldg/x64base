# Message Locale Phase 22S1 -- HELP_HINT_COMMAND Runtime Routing Patch

Phase 22S1 applies the Phase 22S.0 selected HELP hint anchor.

This patch is intentionally narrow in HELP behavior, but it also introduces a
tiny shared proof-state bridge in `src/help/message_catalog.hpp/.cpp` so
`SET MESSAGE PROOF ON|OFF|CHECK` can gate proof lines outside `cmd_set.cpp`.

Patched source scope:

```text
src/help/message_catalog.hpp
src/help/message_catalog.cpp
src/cli/cmd_set.cpp
src/cli/cmd_help.cpp
```

Selected route:

```text
symbol: HELP_HINT_COMMAND
anchor: after dot/ed/local topic attempts, before broad legacy show_fox fallback
```

Forbidden:

- active DBF/CDX/LMDB mutation
- HELP DATA rebuild or mutation
- CMDHELPCHK mutation
- command registry mutation
- manualgen mutation
- Data Dictionary/SelfDoc mutation
