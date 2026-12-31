# Draft message translations (PASS.MSG.SERVICE)

Status: empty since 2026-12-31, when batch 1 was accepted. Started 2026-12-21
by the first weekly service run of `PASS.MSG.SERVICE` (AIF-193).

## What this folder is

`message_text_drafts.csv` holds machine-drafted es / fr / it texts for
runtime messages that the compiled registry
(`src/help/helpdata_messages.cpp`, `all_message_texts()`) does not translate
yet.

Owner ruling P-h (2026-12-10, AIF-193 concept doc section 12): a draft
translation ships marked draft and the engine shows English until the owner
accepts it. The engine never reads this file, so every drafted message still
prints its en-US text at runtime. Nothing here changes engine behaviour.

## Columns

| Column | Meaning |
| --- | --- |
| `ENUMNAME` | the `MessageId` name in `src/help/helpdata_messages.hpp` |
| `LOCALE` | `es`, `fr` or `it` (registry locale keys) |
| `STATUS` | `draft` (the only value for now) |
| `EN_SHA256` | sha256 of the en-US text the draft was written from |
| `TEXT` | the draft; a newline is written `\n`, a backslash `\\` |

Command syntax, keywords and `<placeholders>` stay in English, as in the
translations already in the registry. `{placeholders}` must match en-US.

## Checking it

```bash
python3 tools/fullstack_docs/message_inventory.py drafts
```

It needs only the registry and this file (no message store). Exit 2 if any
row is invalid: unknown id, wrong locale, duplicate, already translated in
the registry, `{placeholders}` that differ from en-US, or an en-US text that
changed after the draft was written (`EN_SHA256` no longer matches). The
same counts show as `drafted` per locale in `message_inventory.py drift`.
Tests: `tools/fullstack_docs/tests/test_message_drafts.py`.

## Accepting drafts

The owner accepts per locale (ruling P-g). An accepted batch moves into
`all_message_texts()` in `helpdata_messages.cpp` and its rows leave this
file; the check refuses a row that is also in the registry, so a batch cannot
be left in both places. Regenerating the message store from the registry
(`MSGMGR SYNC`, needs the owner's OK before APPLY) is a separate step.

## Batches

| Date | Family | Ids | Rows | Accepted |
| --- | --- | --- | --- | --- |
| 2026-12-21 | navigation: GO, GOTO, SKIP, TOP, BOTTOM, RECNO, SEEK, FIND, LOCATE, CONTINUE, COUNT, shared Nav* | 35 | 105 | 2026-12-31 |
