# Message Locale Phase 22AE.6.5.6.2 -- Text-Key and Memo-Sidecar Readback Repair

6.5.6.1 proved the corrected native path:

```text
SELECT 1 + USE absolute DBF + IMPORT absolute CSV + COUNT -> 14
SELECT 2 + USE absolute DBF + IMPORT absolute CSV + COUNT -> 70
```

Its validator was too strict/incorrect for the memo-backed text table and reported
`found text keys: 0/10`.

6.5.6.2 is read-only. It does not rerun IMPORT. It validates the already-imported
6.5.6.1 sandbox by checking:

- DBF header and physical counts are 14/70.
- raw message keys are present in the last 2 message rows.
- raw text `SYMBOL + LOCALE` keys are present in the last 10 text rows.
- `MSG6561_TEXT_NATIVE_IMPORT.dtx` exists and grew compared with active `SYSTEM_MESSAGE_TEXT.dtx`.
- runtime proof shows explicit work-area/SELECT discipline and 14/70 counts.
- active messaging catalog/index/LMDB fingerprints remain clean.
