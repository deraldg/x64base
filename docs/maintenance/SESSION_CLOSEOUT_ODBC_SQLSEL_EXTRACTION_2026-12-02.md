---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261202-001
  recorded_at_utc: 2026-12-02T10:32:48Z
  run_id: CODEX-20261202-ODBC-006
  authored_by: member.ai.codex
  planned_by: member.derald
  agent:
    provider: OpenAI
    product: Codex
    model: not_exposed
    access_mode: local_write
  session:
    id: CODEX-20261202-ODBC-006
    chat_reference: not_exposed
  project:
    id: project.x64base.odbc
    root: D:/code/ccode
  git:
    branch: development
    baseline_commit: cd932536ce925cfcdc4aecdfe2d338abc651f98b
  authorization:
    requested_by: maintainer
    scope: Owner authorizes local scoped commit, then reconciled handoff, CLI validation, failing autocommit test and SQLsel extraction
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_ODBC_SQLSEL_EXTRACTION_2026-12-02.md
    kind: session_closeout
---

# ODBC SQLsel carrier extraction and autocommit reproduction

Owner member.derald; steward member.ai.codex. Review-needed, partial extraction.

## Local commit completed

Owner explicitly authorized the previously reviewed package on development,
without push. Verified baseline, patch SHA-256 and all working-file hashes,
staged exactly 52 manifest paths, and committed as
7c892562033cef7b7c98442516669d9ebba0b4d2. Hooks passed, including 172 fullstack
tests. Post-commit path-set comparison found no missing paths and exactly one
hook addition: labtalk/ai_portal/TIER0_STATE.md. No push was issued.
Claude's subsequent handoff/ruling commits 5790188a2 and cd932536c were read.
His three-file uncommitted coworker update was preserved; our consolidated
plan edits are additional changes in the shared integration document.

## One plan, chosen approach, and owner rulings

X64BASE_ODBC_SQL_INTEGRATION_V1.md is the reconciled implementation plan;
Claude's SQLSEL_SEAM_HANDOFF remains its detailed reference. Retained explicit
caller-owned resolver/context: per-connection workspaces alone do not isolate
global transactions, table buffers, mode, settings, lock ownership or output.
Keep the CLI workspace policy in its adapter and the ODBC owned read-only areas
behind its resolver. One SQL parser/executor; no stream scraping or global swap.
All five D1-D5 owner rulings are recorded. None needs repeat permission.
Read-your-own-writes is a later SQLsel write-phase change. No fetch or DML added.

## Verification in requested order

1. Before source extraction: rebuilt dottalkpp on MSVC Windows x64,
   DEVELOPMENT / LMDB / Release, against the current shared working tree.
   Curated Suite: 39 passed, 0 failed, 0 unmeasured, 0 ungraded, both isolation
   arms green. All 18 named SQLSEL specs passed separately.
2. Extended the existing trigger-veto work script with the SAME second implicit
   UPDATE in its CONTROL and VETO passes. Control commits it and reads SECOND.
   Veto first proves a real commit refusal, then the second UPDATE reports
   'staged 1 row(s) in the active transaction' and disk still reads the old value.
   tools/odbc/check_autocommit_failure.py returns 1 (FAIL), as requested. It
   returns 2 for an incomplete experiment, so missing evidence cannot pass.
   The existing REGRESSION TRIGGERVETO arm passes and its retry/cleanup still
   runs. The new red does not mean the existing trigger contract failed.
3. Began extraction: moved unchanged tuple definitions to
   include/sqlsel/tuple_types.hpp and QueryResult to
   include/sqlsel/query_result.hpp. The old CLI tuple header is a forwarding
   include. SQLsel consumes the shared QueryResult. No parser, evaluation,
   transaction or renderer behavior changed. Tuple definitions after pragma
   once were compared exactly against HEAD, including NULL kinds/provenance.
4. Rebuilt CLI; the exact same 18 SQLSEL specs passed after extraction.
   A separate MSVC consumer compiled using only the public include directory,
   proving the result header no longer requires CLI include paths.

Evidence: labtalk/proofs/runs/20261202_aif177_sqlsel contains build and suite
captures, the failed autocommit transcript/verdict, header-consumer build log,
exact membership checks and source/executable SHA-256 hashes. The post-change
Curated Suite was rerun at owner request: 39/39 PASS, zero failed, unmeasured
or ungraded, with both isolation arms green (curated-after.txt). This package
is authorized for local commit on development; no push.

## Autocommit finding routed to SQLsel

AIF-074 / AIF-159 / AIF-177: retention after refused commit is intentional and
already covered by the trigger test. The defect demonstrated here is the NEXT
implicit DML silently joining that retained scope. Do not discard retained work
to make the probe pass. A later fix needs an explicit failed-implicit-scope
policy (refuse new DML pending SQL COMMIT/ROLLBACK, or a designed retry path),
with this red test plus existing retention/retry tests as its safety net.
No fix was mixed into the carrier extraction. See the SQLsel lane note.

Reproduce from D:/code/ccode after building the CLI:

```powershell
Set-Location D:/code/ccode
./datarun.ps1 -CommandLines 'REGRESSION TRIGGERVETO LOG TMP/AIF177_AUTOCOMMIT.log' *> build-odbc-spike/autocommit-replay.txt
.venv312/Scripts/python.exe tools/odbc/check_autocommit_failure.py build-odbc-spike/autocommit-replay.txt
# Expected current exit: 1, reproduced defect; 2 means invalid evidence.
```

## Contract and Good Neighbor closeout

Contracts: shelf README/registry/lifecycle; ODBC spike; database safety;
value/locale/collation; SQLsel source; Claude handoff and owner D1-D5.
Preserved typed value and NULL semantics. Updated ODBC contract/preflight and
single plan. No CLI syntax or generated HELP/manual changes. The handoff's
existing usage-text drift remains recorded, not silently repaired here.

WHAT_CHANGED: Public tuple/result headers and CLI forwarding/consumer changes;
  trigger script continuation probe, standalone grader, plan/contracts/Portal
  records and captured proof. Prior scoped package committed locally.
WHOSE_AREA: AIF-177 with SQLsel AIF-074/AIF-169 and trigger AIF-087 test surfaces.
AUTHORIZATION: Owner local commit/no push, then pasted handoff sequence and
  explicit permission granted on 2026-12-02.
VERIFY_OR_UNDO: Build and regression commands above and bindings/odbc/README.
  Revert only this run's source/header/test edits; keep unrelated shared edits.
OTHER_WORK: Claude's coworker docs and cmd_regression.cpp edits, BBS, HELP,
  DDICT and unrelated Portal changes retained; no broad staging or cleanup.
RESIDUE: Shared CLI rebuilt/staged by datarun; captured logs and hashes;
  ignored header-consumer CMake project/build and review-package artifacts;
  suite-created runtime logs and normal regression artifacts. Trigger fixture
  teardown completed. No DSN, network service, staging promotion or push.

Tier 0 remains stale after the later commits; no regeneration during extraction.
Next: explicit resolver/context and structured diagnostics, then standalone
execution/isolation proof. A shared carrier is not a session-safe query API.
