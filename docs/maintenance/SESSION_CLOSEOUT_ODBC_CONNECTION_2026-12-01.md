---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261201-004
  recorded_at_utc: 2026-12-01T19:47:14Z
  run_id: CODEX-20261201-ODBC-004
  authored_by: member.ai.codex
  planned_by: member.derald
  agent:
    provider: OpenAI
    product: Codex
    model: not_exposed
    access_mode: local_write
  session:
    id: CODEX-20261201-ODBC-004
    chat_reference: not_exposed
  project:
    id: project.x64base.odbc
    root: D:/code/ccode
  git:
    branch: development
    baseline_commit: 43bda4973b76a98dfa76c1540691d1bd840622a1
  authorization:
    requested_by: maintainer
    scope: Continue connection ABI; work peer-review next steps in order before advancing AIF-177
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_ODBC_CONNECTION_2026-12-01.md
    kind: session_closeout
---

# ODBC connection ABI and peer-review corrections (AIF-177)

PDLC within DotTalk++ SDLC; C3 native/binding contract, development-only.
Owner member.derald; steward member.ai.codex. Review-needed; no release.

## Evidence-led correction, in requested review order

Read ODBC_PEER_REVIEW_AIF177_2026-12-01.md during this run on owner direction.
The 11:48 live-statement disconnect run was RED, not covered by the preceding
ODBC-003 native 1/1 PASS. Reproduced natively: EXIT_HEX=0xC0000005.
Opt-in file trace of EVERY exported driver entry shows the process dies after
statement allocation, before driver SQLDisconnect is entered. Windows WER dump
odbc_connection_test.exe.61588.dmp identifies odbc32.dll+0x285bb, read at 0x40.
Local dumpbin disassembly: mov rbx,qword ptr [rdi+40h], following descriptor-pointer
loads; four descriptor slots are traversed. This is exception/disassembly
evidence, not a symbolized full-stack claim. The dump remains local.

B1: statements lacked implicit descriptors/accessors. Added four distinct
ARD/APD/IRD/IPD handles, header accessors, ownership checks and automatic cleanup.
The same Driver Manager disconnect with a live statement now passes. No
detach-instead-of-erase guess was applied. Added explicit descriptor assertions.
E1: removed the dead read-only close guard; release_held is already keyed by
DbArea address. The old writer-lock assertion remains a behavior check, not
evidence that the removed guard was necessary.
E2: read-only areas now refuse WriteRows/DeleteRows capability queries; writable
reopen retains them. Tests cover both states.
R2/R3: README builds native test, DLL and Driver Manager test. Contract now
describes the ABI, descriptors and partial-conformance boundary. This closeout
preserves the failed run instead of substituting an earlier PASS.

## What this slice delivers

Development x64base_odbc.dll with environment/connection/statement handles,
Unicode connection strings/diagnostics, selected capabilities/attributes and a
native Session per connection. No SQL execution, bindings/fetch or transaction
API; functions not implemented are advertised unsupported. No Core claim.
The first absolute-DLL-path connection failed IM002; Windows requires driver
name registration. Test uses RegOverridePredefKey over its own volatile scratch
registry view, verifies scratch-key cleanup and installs no user/system DSN.

Earlier connection failure diagnostics were lost because the Driver Manager
queried diagnostic origins while copying errors. Implemented those fields;
tests verify invalid roots and diagnostic truncation without overwriting records.
Completed strings include DRIVER and DATABASE and replay successfully.

## Proof, ownership and handoff

MSVC x64 Release, index NONE. Before final compatibility changes, both CTest
tests passed, including the original crashing live-statement case. Final proof
and D1-D3 policy disposition are recorded in the continuation below.
Source preflight/contracts: X64BASE_ODBC_SPIKE_CONTRACT_V1 and inherited shelf,
database safety/value contracts. No CLI command or HELP syntax changed.
Native engine corrections affect existing consumers; full CLI/profile builds
and outside clients such as Excel are not certified by this standalone test.

WHAT_CHANGED: bindings/odbc driver.def/driver.cpp/connection_test.cpp/CMake/README;
  peer-review engine corrections, native tests, contract and Portal records.
WHOSE_AREA: AIF-177; shared engine/storage capability surface under member.derald.
AUTHORIZATION: Current continue request plus explicit peer-review sequencing.
VERIFY_OR_UNDO: README build/CTest commands; inspect only this run's additive
  changes. No broad reset. Reviewer's note is read-only and preserved.
OTHER_WORK: Shared-tree unrelated work was not staged, reset or removed.
RESIDUE: Ignored build-odbc-spike includes builds, traces, debug disassembly.
  Failed x64odbc-dm-* temporary directories and WER dumps remain as evidence.
  Successful test directories remove themselves. Crash runs may leave volatile
  sandbox registry keys until logoff; no ODBC configuration was installed.
  Work remains local/uncommitted; R1 durability remains a pending scoped commit.

No promotion, publication, installer or live database mutation. The next
engineering gate is SQLsel context/result integration and read-only ODBC SELECT.

## Final verification and compatibility disposition

Final scoped MSVC Release build succeeded for all three README targets. CTest
passed 2/2, zero failures, 0.74 seconds. Saved LastTest.log, build log, API trace
and SHA-256 manifest under labtalk/proofs/runs/20261201_aif177_connection/.
The same folder preserves the pre-fix B1 exit, output and API trace separately.

D1 accepts COMPLETE/COMPLETE_REQUIRED with complete supplied strings, without UI.
D2 substitutes read-only access and zero login timeout with 01S02 warnings.
D3 accepts DBQ as DATABASE alias and ignores APP; rejects credentials/unknown
keys. Contract records these policies explicitly; Driver Manager tests exercise
them. D4 corrects diagnostic origins; D5 uses HYC00 for unsupported SQLConnectW;
D6 reports explicit descriptor allocation diagnostics; D7 removes erase from
the callback holding a Handle reference. E3 remains a documented native buffer
staging behavior; SQL integration must enforce mutation rejection before staging.

The five ordered review steps are complete. R1 remains pending a scoped commit;
all changes are visible with git status -uall. No claim of full driver conformance,
outside-client certification, SQL execution or production readiness is made.
