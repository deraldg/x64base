# Message Locale Phase 22R -- HELP Hint Routing Plan

Phase 22R is report-only.

Selected next seam:

```text
HELP hint routing only
symbol: HELP_HINT_COMMAND
source candidate: src/cli/cmd_help.cpp
```

Reason:

- `HELP_HINT_COMMAND` already proved active provider lookup, locale selection, and `{command}` placeholder substitution through the diagnostic path.
- Phase 22M proved real success-path routing.
- Phase 22Q proved real rejection/error-path routing.
- The next useful user-facing seam is the narrow HELP hint, not broad HELP DATA rendering.

Boundaries:

- no HELP DATA rebuild
- no CMDHELPCHK mutation
- no command registry mutation
- no active DBF/CDX/LMDB mutation
- no manualgen mutation
- no Data Dictionary/SelfDoc mutation
