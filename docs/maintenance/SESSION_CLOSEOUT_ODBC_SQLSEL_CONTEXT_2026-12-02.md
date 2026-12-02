---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261202-002
  recorded_at_utc: 2026-12-02T23:36:06Z
  run_id: CODEX-20261202-ODBC-007
  authored_by: member.ai.codex
  planned_by: member.derald
  agent:
    provider: OpenAI
    product: Codex
    model: not_exposed
    access_mode: local_write
  session:
    id: CODEX-20261202-ODBC-007
    chat_reference: not_exposed
  project:
    id: project.x64base.odbc
    root: D:/code/ccode
  git:
    branch: development
    baseline_commit: 255a04c2333d11d36e1aaaacdda60fae23816e34
  authorization:
    requested_by: maintainer
    scope: Owner authorizes Curated Suite, local ODBC-006 commit, then resolver, diagnostics and shared reader locks with additional tests; no push
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_ODBC_SQLSEL_CONTEXT_2026-12-02.md
    kind: session_closeout
---

# ODBC-007 explicit SELECT context and shared readers

Owner member.derald; steward member.ai.codex; AIF-177 / SQLsel AIF-074.
Local implementation and runtime evidence; uncommitted candidate, review-needed.

## Ordered delivery

Reran the post-carrier Curated Suite: 39/39, zero failed/unmeasured/ungraded,
both catalog isolation arms PASS. Committed ONLY ODBC-006 locally on development
as 255a04c23. Verified all 26 manifest paths plus the hook-generated Tier 0
snapshot. Hooks passed. Preserved co-worker/shared-file changes. No push.
Then implemented ODBC-007 under the existing owner authorization and D6.

## Implementation

include/sqlsel/select_context.hpp exposes a caller-owned resolver, a distinct
native lock owner, materialized typed results and diagnostic code/text/severity.
SELECT, nested subqueries, aggregates, joins and set operations pass the context
explicitly. The CLI adapter retains workspace lookup, rendering and its settings.
External execution does not swap shell state, use thread-local session state,
or scrape stdout. Direct-area tuple plans avoid global slot resolution. Each
call restores resolved-area cursors, including exception paths. Resolver
exceptions are Internal; unsupported memo decoding is separately classified.
DML is rejected before lookup. Failed results do not expose partial rows.

The native shared reader protocol publishes an exclusive-created lease sidecar
before checking foreign table/record writers. Table writers publish before
checking readers; record writers check before and after publication. Thus two
overlapping foreign reader/writer acquisitions cannot both succeed. Both may
refuse; this is nonblocking, not a wait/fairness guarantee. Separate leases
protect nested reads and sibling areas on close. Context owners are distinct
within the same process; PID metadata retains stale-owner reclamation.
Read-only areas may create/remove their own reader sidecars, never DBF bytes.
JOIN uses these leases in both CLI and the explicit API. Single-table SELECT
remains unlocked. LOCK WHO / LOCK WHO READERS reports reader owner attribution.

Foreign-owner contention maps to 40001. Access/inspection failures map to
non-retryable HY000; unsupported features map to 0A000. Syntax, unknown table,
unknown column and evaluation categories are emitted at source sites, with
severity independent of category. CLI messages keep their existing text.

## Runtime evidence

Evidence directory: labtalk/proofs/runs/20261202_aif177_context.
verification.txt validates the exact 18-spec SQLSEL set; all passed after the
engine/context changes. SQLCONTEXT passes two same-name native roots with exact
interleaved numeric values (including >32-bit), stored NULL versus blank,
nested/set/aggregate queries, read-only JOIN, empty results, reentrant other
contexts, errors, cursor restoration, no CLI output, selected-shell-area
preservation, unchanged table bytes, and actual LOCK WHO reader output.
The later changes add tests and remove two trailing-whitespace lines only;
engine behavior matches the 18-spec run.

Native dottalkpp_lock_protocol_test passes the original table/record checks,
reader coexistence, both conflict directions, same-process distinct owners,
nested release, sibling close, actual exited-reader reclamation, malformed
sidecar access failure, and a disposable Windows folder DACL that denies file
creation and is restored. Sixteen rounds each cover table/table, reader/table
and reader/record process races. The mixed-case path test passes through
existing DbArea weak canonicalization; no case-handling engine change was needed.
200 record-lock acquire/release pairs took 479 ms in one captured run. This
measures current directory-scan cost, not a comparative performance result.
ODBC native-session and Windows Driver Manager connection tests pass 2/2 after
rebuilding the standalone binding against the changed lock engine.

Replay in D:/code/ccode:

```powershell
cmake --build build --target dottalkpp dottalkpp_lock_protocol_test --config Release --parallel 4
ctest --test-dir build -C Release -R '^dottalkpp_lock_protocol_test$' -V
./datarun.ps1 -CommandLines 'REGRESSION SQLCONTEXT LOG TMP/SQLCONTEXT_REPLAY.log'
# Run each exact SQLSEL name in verification.txt with REGRESSION RUN <name>.
cmake --build build-odbc-spike --config Release --parallel 4
ctest --test-dir build-odbc-spike -C Release --output-on-failure
```

## Remaining gates

The public query API is exercised inside the CLI build. SQLsel still links shell
code for its legacy adapter; a standalone session consumer/link boundary and
ODBC SQL execution/fetch are the next gate. No SQL capability is advertised by
the driver yet. External memo decoding and parallel workers are unsupported;
no new VFP format, x86 driver, transaction overlay or WAL snapshot claim.
The deliberately red autocommit continuation probe from ODBC-006 remains open
before writes. No writes/deletes were added. This is cooperative native locking,
not a guarantee against programs that bypass the sidecar protocol, nor a new
cross-host/network-filesystem certification. The full Curated Suite ran before
ODBC-006 commit; ODBC-007's changed SQL paths were checked by the 18 SQLSEL specs.

## Good Neighbor closeout

WHAT_CHANGED: SQLsel explicit context and structured diagnostics, direct-area
  tuple planning, native shared reader leases, LOCK WHO reader inspection,
  SQLCONTEXT command arm, lock/context tests and source usage contracts.
WHOSE_AREA: SQLsel AIF-074 / typed tuple, native lock AIF-144, ODBC AIF-177.
AUTHORIZATION: Derald's explicit ordered request, D6 and additional race and
  same-process ownership tests; continued by owner during this run. No push.
VERIFY_OR_UNDO: Commands and captured evidence above. Revert only ODBC-007
  hunks/new files after review; cmd_regression.cpp and src/tests/CMakeLists.txt
  also contain unrelated changes. ODBC-006 is a separate local commit.
OTHER_WORK: Co-worker docs, BBS, HELP/manual, DDICT and other Portal changes
  preserved; no broad staging, reset or cleanup. ODBC-007 is not staged.
RESIDUE: Rebuilt local CLI and binding; ignored build/test captures and scripts;
  normal regression logs/catalog history; source and proof candidate files.
  Disposable lock/context fixtures self-erased; folder DACL restored. No DSN,
  driver registration, website update, staging promotion or push.
