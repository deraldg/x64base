# Message Locale Phase 22P -- Next Low-Risk Runtime Routing Seam Plan

Phase 22P is report-only.

Selected next seam:

```text
SET LANGUAGE unsupported-locale rejection/status path
symbol: UNSUPPORTED_MESSAGE_LOCALE
source: src/cli/cmd_set.cpp
```

Reason:

- still inside the Messaging-owned `SET LANGUAGE` command surface
- proves a rejection/error-status path after the success path was routed
- keeps HELP, central output routing, manualgen, and Data Dictionary out of scope
- preserves the gated proof lane model from Phase 22O

No source, active DBF/CDX/LMDB, HELP DATA, CMDHELPCHK, manualgen, or Data
Dictionary/SelfDoc mutation is performed.
