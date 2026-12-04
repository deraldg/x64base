# Message Locale Phase 22AE.6.5.2 -- Isolated Import Execution Proof

22AE.6.5.2 executes IMPORT against isolated sandbox DBF copies only.

It generates import CSVs from the accepted candidate rows with headers matching
the target DBF fields.

Acceptable green outcomes:

```text
GREEN_TWO_TABLE_IMPORT_PROVEN
GREEN_IMPORT_NOT_PROVEN_REBUILD_REQUIRED
```

Only the first outcome supports a future active-promotion plan. The second keeps
promotion closed and moves to full candidate rebuild proof.
