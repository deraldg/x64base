# Message Locale Phase 22AE.6.5.10U -- Text-Only Active Baseline Roundtrip Execution

10U is a guarded diagnostic execution package.

It temporarily mutates active `SYSTEM_MESSAGE_TEXT` only, imports the 60-row baseline
roundtrip CSV, captures runtime COUNT/LIST evidence, and then restores the exact
backup before any savepoint.

Do not append 10U until the restore step is green.
