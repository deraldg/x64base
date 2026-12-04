# Message Locale Phase 22AE.5.2 -- Partial Promotion Repair or Rollback Plan

22AE.5.2 is plan/readback only.

Current state:

```text
active counts: 14 messages / 70 text rows
required promoted keys: absent
```

Recommended decision:

```text
rollback to the selected 22AE.5 backup
```

Next gate:

```text
HOLD_OR_AUTHORIZE_PHASE22AE_5_3_ACTIVE_CATALOG_ROLLBACK_EXECUTION
```
