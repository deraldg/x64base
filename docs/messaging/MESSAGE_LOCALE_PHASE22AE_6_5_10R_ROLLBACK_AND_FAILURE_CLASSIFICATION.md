# Message Locale Phase 22AE.6.5.10R -- Rollback and Failure Classification

22AE.6.5.10R is report-only.

It records that 6.5.10 was not savepointable:

```text
runtime import reported 14 and 70
active SYSTEM_MESSAGES reopened/counts as 14
active SYSTEM_MESSAGE_TEXT reopened/counts as 0
rollback restored SYSTEM_MESSAGES=12 and SYSTEM_MESSAGE_TEXT=60
```

No active retry is authorized by this package.
