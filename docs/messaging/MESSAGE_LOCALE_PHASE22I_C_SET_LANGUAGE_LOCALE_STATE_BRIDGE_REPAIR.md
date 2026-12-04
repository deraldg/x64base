# Message Locale Phase 22I-C -- SET LANGUAGE Locale-State Bridge Repair

Phase 22I-C repairs the specific bug found in Phase 22I-B.1.

Problem:

```text
SET LANGUAGE es
SET MESSAGE EMIT HELP_HINT_COMMAND
```

used `en-US`, because the diagnostic emitter read a separate local/static
message locale instead of the real `Settings::instance().message_locale`.

Repair:

- `handle_set_message_emit` accepts a caller-provided default locale.
- the `SET MESSAGE EMIT` branch passes `S.message_locale`.
- explicit `LOCALE <locale>` override is preserved.

Allowed source mutation:

- `src/cli/cmd_set.cpp`

Forbidden:

- active DBF/CDX/LMDB mutation
- HELP DATA mutation
- CMDHELPCHK mutation
- manualgen mutation
- Data Dictionary/SelfDoc mutation
