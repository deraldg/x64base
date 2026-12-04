# Message Locale Phase 22AE.2 -- Execution Script Target Constant Repair

The repaired 22AE script advanced one step further, then failed while writing
the status summary:

```text
NameError: name 'TARGET_MESSAGES' is not defined
```

22AE.2 repairs the execution script constants comprehensively:

```text
CURRENT_MESSAGES = 12
CURRENT_TEXT_ROWS = 60
TARGET_MESSAGES = 14
TARGET_TEXT_ROWS = 70
```

No active DBF/CDX/LMDB, source, HELP DATA, or CMDHELPCHK mutation occurs in
22AE.2. After this repair, rerun 22AE with `-AllowAlreadyPromotedNoop`.
