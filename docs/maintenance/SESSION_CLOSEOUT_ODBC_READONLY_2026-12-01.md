---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261201-003
  recorded_at_utc: 2026-12-01T19:34:57Z
  run_id: CODEX-20261201-ODBC-003
  authored_by: member.ai.codex
  planned_by: member.derald
  agent:
    provider: OpenAI
    product: Codex
    model: not_exposed
    access_mode: local_write
  session:
    id: CODEX-20261201-ODBC-003
    chat_reference: not_exposed
  project:
    id: project.x64base.odbc
    root: D:/code/ccode
  git:
    branch: development
    baseline_commit: 43bda4973b76a98dfa76c1540691d1bd840622a1
  authorization:
    requested_by: maintainer
    scope: Next ODBC program slice; continue native read-only access implementation
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_ODBC_READONLY_2026-12-01.md
    kind: session_closeout
---

# Native read-only DBF access (AIF-177)

PDLC within DotTalk++ SDLC; implementation/proof. C3 shared engine access
contract; laboratory proof. Build: standalone binding/native engine, Windows
x64 MSVC Release, index NONE. Owner member.derald; steward member.ai.codex.
Status: review-needed; bounded runtime proof, no release claim.

## Changed

Added DbArea::OpenMode and an explicit disk-only read-only overload. The legacy
open signature still selects read/write. Added input-only stream access and
early refusal for append/delete/write/field replacement/primary metadata.
Read-only areas cannot acquire native table/record locks. Their close skips
process-wide lock release, preserving locks held by a sibling writer.
Close/reopen resets access mode. Read-only RAM opens explicitly fail.
The ODBC native adapter now chooses ReadOnly. No SQLsel or CLI sources changed.

Affected source: include/xbase.hpp; src/xbase/{dbarea.cpp,dbf_file.cpp,
record_view.cpp,x64_field_meta.cpp,xbase_locks.cpp}; bindings/odbc adapter/tests.
The changed engine files were clean when inspected before this slice.
Preflight/contract: docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md, with
contract shelf/lifecycle, database safety and value-contract constraints inherited.
No HELP/command syntax change; generated manuals and catalogs deferred.

## Verified

Native engine/adapter MSVC x64 Release rebuild succeeded. CTest 1/1 passed in
0.58 seconds. Evidence and source/binary hashes:
labtalk/proofs/runs/20261201_aif177_readonly/{ctest.txt,sha256.txt}.
Proof registry: proof.x64base.odbc.readonly.

The Windows read-only file attribute rejected the writable-open control, while
the adapter read exact rows. Mutation methods returned refusal without changing
count/deletion state/field buffers. Raw stream write attempts left main file bytes
unchanged both before and after close. Reader close preserved a writer's table
lock. Legacy writable reopen and native writes still worked. Existing session,
cursor, conversion, EOF and byte-stability assertions also passed.

Initial test incorrectly expected a failed raw write to set stream failbit.
MSVC did not set it, but the header remained unchanged. Replaced that assertion
with actual byte readback before/after close. The discrepancy is preserved here:
successful stream state is not durability evidence.

Whitespace check passed on changed source. Full CLI/profile, RAM, memo/index
sidecar and other-platform regression was not run; only this rebuilt target is
certified. Consumers must rebuild because DbArea's object layout changed.

## Next gate

SQLsel explicit session/result integration, then ODBC handles/diagnostics and
Driver Manager connection proof. This is a native read-only substep, not the
end-to-end ODBC read-only release. No prepared SQL, transactions or public driver.
Reproduction and handoff: bindings/odbc/README.md and registered spike document.

## Good Neighbor and residue

WHAT_CHANGED: Named shared engine files plus AIF-177 adapter/test, contract,
  project/task state, proof fragment/projection, run/closeout and dashboard.
WHOSE_AREA: Engine/storage/locking owners under member.derald; AIF-177 steward
  member.ai.codex. This note records the additive change to their shared surface.
AUTHORIZATION: Owner's "next" and "continue" for the ODBC program.
VERIFY_OR_UNDO: README build/CTest recipe. Inspect/revert only this slice's
  additive changes if undo is requested; no broad reset of shared files.
OTHER_WORK: Pre-existing unrelated work was not cleaned, staged or reverted.
RESIDUE: Ignored build-odbc-spike remains. Failed-test fixture
  C:/Users/deral/AppData/Local/Temp/x64odbc-spike-1711387342000 remains; no cleanup
  retry after the preceding run's automatic cleanup rejection. Successful
  fixture cleaned itself. All work remains local/uncommitted.

Portal project/task/proof state updated. No staging, website, commit or push.
