# Message Locale Phase 22L -- Low-Risk Runtime Message Routing Plan

Phase 22L is report-only. It selects the first real runtime message routing seam
after the diagnostic `SET MESSAGE EMIT` path proved:

- active DBF provider load
- locale state bridge
- explicit locale override
- controlled placeholder substitution

Selected next seam:

```text
SET LANGUAGE / SET LOCALE status output
symbol: MESSAGE_LOCALE_SET
source: src/cli/cmd_set.cpp
```

This phase performs no source, active DBF/CDX/LMDB, HELP DATA, CMDHELPCHK,
manualgen, or Data Dictionary/SelfDoc mutation.
