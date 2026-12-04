# DotTalk++ Message Locale Phase 4 - Localized SET LANGUAGE Status Messages

Status: bounded runtime message migration.

Boundary:
- DotScript and xBase-style command verbs remain English and canonical.
- This phase localizes message/status text only.
- No localized command aliases are introduced.
- No DBF writes, HELP DATA rebuild, CMDHELPCHK mutation, source-mining mutation, or catalog promotion occurs.

## New message IDs

This phase adds two messaging-lane status/error IDs:

- `MESSAGE_LOCALE_SET`
- `UNSUPPORTED_MESSAGE_LOCALE`

These are phase-four compiled analogues of future `SYSTEM_MESSAGES` / `SYSTEM_MESSAGE_TEXT` rows.

## Expected validation shape

```text
SET LANGUAGE CHECK
Message catalog validation: green
  messages: 12
  text rows: 60
  locales: de, en-US, es, fr, it
  issues: 0
```

## Runtime proof

```text
SET LANGUAGE TO it
Lingua dei messaggi: it
SET LANGUAGE TO xx
Locale dei messaggi non supportato: xx
```

English DotScript command forms remain unchanged.
