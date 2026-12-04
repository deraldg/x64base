# DotTalk++ Message Locale Phase 3 - Runtime Validation Surface

Status: report-only runtime validation hook.

Boundary:
- DotScript and xBase-style command verbs remain English and canonical.
- Runtime messages may be localized through the message catalog resolver.
- This phase adds validation/reporting only. It does not write DBFs, rebuild HELP DATA, mutate CMDHELPCHK, or promote catalog rows.

## New runtime checks

From the DotTalk++ prompt:

```text
SET LANGUAGE CHECK
SET LANGUAGE VALIDATE
SET LANGUAGE CATALOG
SET LOCALE CHECK
```

Expected green output shape:

```text
Message catalog validation: green
  messages: 10
  text rows: 50
  locales: de, en-US, es, fr, it
  issues: 0
  boundary: report-only; no DBF, HELP DATA, CMDHELPCHK, source-mining, or catalog mutation.
```

## Validation rules currently enforced by helpdata_messages

- Message keys are non-empty.
- Message IDs are unique.
- Message keys are unique.
- Every message has default en-US text.
- Message text rows do not reference unknown MessageId values.
- Locale values are non-empty.
- Text templates are non-empty.
- MessageId + locale rows are unique.
- Localized templates preserve the en-US placeholder set.

## Smoke test

```text
SET LANGUAGE CHECK
SET LANGUAGE TO it
NOSUCHCOMMAND
DISPLAY
SET LANGUAGE TO es
NOSUCHCOMMAND
DISPLAY
SET LANGUAGE TO DEFAULT
SET LANGUAGE CHECK
```

Expected status: `Message catalog validation: green`.

