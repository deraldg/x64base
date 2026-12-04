# Message Locale Phase 22I-B -- Controlled Runtime Emission Diagnostic Command

Phase 22I-B applies the Phase 22I-A selected seam:

```text
SET MESSAGE EMIT <SYMBOL> [LOCALE <locale>]
```

Initial smoke:

```text
SET LANGUAGE es
SET MESSAGE EMIT HELP_HINT_COMMAND
SET MESSAGE EMIT HELP_HINT_COMMAND LOCALE es
```

This is still not broad runtime routing. It is an explicit diagnostic command for controlled active-provider emission.

Allowed source mutation: `src/cli/cmd_set.cpp` only.
Forbidden: active DBF/CDX/LMDB, HELP DATA, CMDHELPCHK, manualgen, and Data Dictionary/SelfDoc mutation.
