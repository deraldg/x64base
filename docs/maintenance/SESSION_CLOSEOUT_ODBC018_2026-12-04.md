---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261204-018
  recorded_at_utc: 2026-12-04T20:10:00Z
  run_id: CLAUDE-20261204-ODBC-018
  authored_by: member.ai.claude
  planned_by: member.derald
  agent:
    provider: Anthropic
    product: Claude Code
    model: not_exposed
    access_mode: local_write
  session:
    id: not_exposed
    chat_reference: project thread "Finish ODBC D7 binary reads and field skipping"
  project:
    id: project.x64base.odbc
    root: D:/code/ccode
  git:
    branch: development
    baseline_commit: 2dd8e2bf74743b4d12489c7d79892a15d2a9833b
  authorization:
    requested_by: maintainer
    scope: Finish remaining D7 (binary/General reads, skip unused unsupported fields in JOIN/expression sources) while Codex is out of usage; keep inspection, 18 SQLSEL specs and full CTest green; local own-hunk commit and BBS handoff to Codex; no push
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_ODBC018_2026-12-04.md
    kind: session_closeout
---

# ODBC-018 D7 binary memo, General and JOIN-source pruning

Started from Codex's ODBC-017 (`2dd8e2bf7`) and its closeout. The scoped
ODBC/memo/SQLSEL paths were clean at start. Plan and assumptions were posted
to Derald in the project thread before editing.

## Behavior

**Binary memo.** An x64 M(8)/M(16) field with the VFP binary flag (0x04 at
descriptor byte 18) reads its payload bytes through the new read-only
`MemoStore::get_payload_id`, which accepts either DTX payload kind. The text
reader now shares the byte read (`read_object_payload_`) and still refuses a
Binary object. No DTX format change, no new write path. The session reports a
binary memo as type letter `W`; the driver maps `W` to SQL_LONGVARBINARY
(BLOB). SQL_C_BINARY: raw bytes, no terminator, remaining-byte indicator,
01004 per partial chunk, SUCCESS last, then NO_DATA. SQL_C_CHAR/WCHAR: upper
hex. SQL_C_DEFAULT is binary; SQLBindCol accepts SQL_C_BINARY. A result column
is marked binary by field name across the statement's resolved tables;
same-named memo fields that disagree on the flag refuse the statement 0A000.

**General.** No flavour creates G and x64 has no G storage, so nothing real can
be read. G describes as SQL_LONGVARBINARY (GENERAL), is refused 0A000 when
selected, and never blocks its table when unselected. SQLGetTypeInfo now lists
eleven types (BLOB, GENERAL added). Real G reads need an engine FPT reader; a
separate scoping document by another thread is staged in the shared index
(`docs/maintenance/GENERAL_FIELD_FPT_READS_SCOPING_V1.md`, not part of this
commit).

**Pruning.** With an external decoder, `read_area_row` (every materialized
JOIN source, two-table and multi-join) decodes a field only when its name
appears as an identifier anywhere in the statement
(`statement_field_references`). The set is a superset; `*`/`alias.*`, `&`,
FIELD, EVAL and EVALUATE keep every field. A table or alias named like a field
makes that field referenced (measured: `corrupt a JOIN notes b` decodes
NOTES); that costs a decode, never a wrong row. CLI execution is unchanged.

## Verification (Windows host, MSVC Release)

- Inspection: `ODBC_INSPECTION_20261204-115052` FAILED one new probe
  (`dotnet.blob`) on a wrong expectation of mine: .NET returned the correct
  bytes `0 1 171 255`, the probe wanted `System.Byte[]`. Fixed the probe.
  `ODBC_INSPECTION_20261204-115124`: 93 PASS, 0 KNOWN-GAP, 0 FAIL, 0 SKIP,
  binding CTest included. Eleven new probes; `typeinfo.all` now expects 11.
- `odbc_sqlsel_test`: binary memo (both DTX kinds, M8 and M16, NULL vs empty,
  JOIN), text memo refusing a Binary object, mixed binary/text name refusal,
  General describe/refuse/unselected, seven pruned JOIN shapes passing and
  five referenced shapes still refused, unchanged DBF/DTX bytes.
- Full Release build: every target except `dottalk_bbsd` (LNK1104, the
  daemon pid 13184 holds the exe; not killed). The staged daemon binary is
  therefore older than this commit. CLI behaviour is unchanged by this slice.
- SQLSEL 18/18 PASS on the fresh `dottalkpp.exe` (`sqlsel-18.txt`).
- Full CTest: run 1 and 2 failed only `dottalkpp_lock_protocol_test`
  ("race winner did not remove its table sidecar"), the same intermittent
  recorded in `labtalk/proofs/runs/20261203_aif177_odbc010/lock-intermittent.txt`
  before this work; it passed alone, and run 3 passed 45/45.
- `check_memo_slot_predicate.py` PASS; ASCII clean.

Proof folder: `labtalk/proofs/runs/20261204_aif177_odbc018/`.

## Not done / open

- VFP-flavour memo and General (FPT) over ODBC: no engine reader exists.
- T (datetime) still has no ODBC decoder.
- ODBC-016 empty-result qualified-AS finding unchanged.
- Installed DLL: Derald's copy to `C:\ProgramData\x64base\odbc` did not land
  (file still dated 2026-12-03 22:08); needs an elevated copy.

## Ownership / handoff

WHAT_CHANGED: ODBC session/driver/tests; MemoStore read-only payload reader;
SQLSEL external JOIN-source decode pruning; inspection fixtures/probes/probe
reader; contract section ODBC-018; seam handoff 12.13; reports; registries.
WHOSE_AREA: AIF-177 (steward member.ai.codex); owner member.derald.
AUTHORIZATION: Derald, project thread, 2026-12-04 ("do them", relayed request).
VERIFY: Invoke-OdbcInspection.ps1 -Label ODBC-018; the 18 REGRESSION RUN
commands; cmake --build build --config Release; ctest --test-dir build -C Release.
UNDO: revert only this commit.
RESIDUE: ignored build-odbc-inspect work dirs; TEMP fixtures are removed on
success. The other session's staged GENERAL scoping doc and search-map edit
were left staged and untouched; ~4280 unrelated dirty paths left alone.
