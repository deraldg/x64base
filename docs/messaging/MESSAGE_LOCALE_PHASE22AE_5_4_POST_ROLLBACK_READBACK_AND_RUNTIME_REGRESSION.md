# Message Locale Phase 22AE.5.4 -- Post-Rollback Readback and Runtime Regression

22AE.5.4 is validation-only.

It checks that rollback restored the active messaging catalog to:

```text
SYSTEM_MESSAGES: 12
SYSTEM_MESSAGE_TEXT: 60
```

It also validates a runtime smoke log showing active provider load and prior
routing seams:

```text
MESSAGE_LOCALE_SET
UNSUPPORTED_MESSAGE_LOCALE
HELP_HINT_COMMAND
```

No active DBF/CDX/LMDB, source, HELP DATA, or CMDHELPCHK mutation occurs.
