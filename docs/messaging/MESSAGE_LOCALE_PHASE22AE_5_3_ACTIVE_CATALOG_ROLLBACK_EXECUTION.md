# Message Locale Phase 22AE.5.3 -- Active Catalog Rollback Execution

22AE.5.3 is an active rollback phase.

It requires:

```text
-AllowActiveCatalogRollback
no running dottalkpp process
MSG-022AE.5.2 savepoint present
```

It archives the current partial 14/70 active messaging state, restores the
selected 22AE.5 backup, and validates active counts return to:

```text
SYSTEM_MESSAGES: 12
SYSTEM_MESSAGE_TEXT: 60
```

Next gate:

```text
HOLD_OR_AUTHORIZE_PHASE22AE_5_4_POST_ROLLBACK_READBACK_AND_RUNTIME_REGRESSION
```
