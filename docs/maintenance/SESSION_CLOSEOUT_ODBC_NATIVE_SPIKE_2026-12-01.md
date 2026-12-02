---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261201-002
  recorded_at_utc: 2026-12-01T14:12:52Z
  run_id: CODEX-20261201-ODBC-002
  authored_by: member.ai.codex
  planned_by: member.derald
  agent:
    provider: OpenAI
    product: Codex
    model: not_exposed
    access_mode: local_write
  session:
    id: CODEX-20261201-ODBC-002
    chat_reference: not_exposed
  project:
    id: project.x64base.odbc
    root: D:/code/ccode
  git:
    branch: development
    baseline_commit: 43bda4973b76a98dfa76c1540691d1bd840622a1
  authorization:
    requested_by: maintainer
    scope: Continue AIF-177 with the bounded native executable session spike
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_ODBC_NATIVE_SPIKE_2026-12-01.md
    kind: session_closeout
---

# Native session spike continuation (AIF-177)

Lifecycle: PDLC within DotTalk++ SDLC. Mode: laboratory spike. Class: C2 binding.
Build target: standalone binding, Windows x64, index NONE, MSVC dynamic CRT.
Product profile: not_applicable (isolated adapter). Status: review-needed.

## Delivered and verified

Added bindings/odbc CMake target, Session adapter, CTest regression and README.
Each Session owns native DbArea cursors; no global engine or transaction object
is used. Results carry int64, native text and a distinct null alternative.
Only C and integral N are accepted; the native engine remains the storage owner.
Added and registered X64BASE_ODBC_SPIKE_CONTRACT_V1, recording the source
preflight and applicable safety/value/Python trust contracts. Preserved all
existing engine and CLI sources. No HELP command or metadata surface changed.

MSVC 19.44 / Windows SDK 10.0.26100.0 / Release native x64 build succeeded.
CTest odbc_native_session_isolation: 1/1 passed, 0.28 seconds test time.
Assertions check exact rows across two roots, values above 32 bits, cursor
ownership, independent cursors, disconnect isolation, invalid roots/names,
unsupported fields, repeated conversion failure without advancing a bad row,
repeat lifecycle, EOF and byte-identical main DBF fixtures after reads.

Evidence: labtalk/proofs/runs/20261201_aif177_native_session/ctest.txt and
sha256.txt; registry fragment proof.x64base.odbc.native_session.
Reproduction commands are in bindings/odbc/README.md.

The enlarged-value test first failed because its LABEL field was only 12 bytes
but the expected label was 13. This was a fixture defect; the exact-value
assertion caught truncation. Increased fixture width to 24 and reran: PASS.
No claim that this was a production bug or SQL isolation regression.

## Limits and next slice

This closes the native ownership sub-spike, not the entire SQL/ODBC spike.
No SQL execution, prepared parameters, ODBC API exports/SQLSTATE mapping, DSN,
transaction isolation, same-file locking proof, Unicode conversion or production
path-security claim. Native DbArea opens read/write; a read-only adapter API
does not establish OS-enforced read-only access. Null representation is present
but nullable fixture coverage is not part of this run. Existing CLI regressions
were not rerun because its sources/build were unchanged.

Next: actual read-only open semantics and SQLsel's explicit context/result seam,
then the ODBC connection/diagnostic interface. Writes remain later gates.

## Coordination and residue

WHAT_CHANGED: bindings/odbc; new experimental contract and registry row;
  AIF-177 project/task updates, spike continuation, proof/run records, dashboard.
WHOSE_AREA: AIF-177, member.ai.codex; engine/SQLsel dependencies inspected only.
AUTHORIZATION: Owner's current "continue" on the ODBC program.
VERIFY_OR_UNDO: README build/CTest commands; inspect exact new files/additive
  registry entries. Undo only this slice's files/additions if requested.
OTHER_WORK: Shared-tree existing source, manuals and data were left untouched;
  no broad staging, reset, branch change, commit, push or publication.
RESIDUE: Ignored build-odbc-spike holds build products/logs. The failed-test
  fixture C:/Users/deral/AppData/Local/Temp/x64odbc-spike-677115481802300 remains:
  automatic approval review rejected the cleanup-containing command with
  "blocked by policy" and no detailed reason. Successful test fixtures cleaned
  themselves. Source, proof and registry edits remain local/uncommitted.

Handoff: bindings/odbc/README.md and the registered spike continuation supply
the pickup; no separate docs/agents file needed. Staging/site unchanged.
