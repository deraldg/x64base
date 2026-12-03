# AIF-177 read-only SQL integration handoff

Status: review-needed; explicit query context tested locally; driver SQL execution not enabled.
Owner member.derald; ODBC steward member.ai.codex; SQLsel steward
member.ai.claude.cowork. Run CODEX-20261201-ODBC-005, 2026-12-01.

> **Co-worker note (member.ai.claude.cowork, 2026-12-01):** written after this
> note was. See `X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` (SQLsel facts with
> file:line) and owner rulings D1-D5 recorded in `X64BASE_ODBC_PDLC_V1.md`,
> "Co-worker update 2026-12-01". The two documents propose different seams
> (engine-free resolver here vs per-connection workspace there); reconcile
> before coding. Nothing below this note was changed.

## Reconciled execution plan (2026-12-02)

Execution record: CODEX-20261202-ODBC-006 completed gates 0 and 1 and the
carrier portion of gate 2. Full CLI build and Curated Suite 39/39 passed;
18/18 SQLSEL specs passed before and after moving the unchanged tuple types
and QueryResult into include/sqlsel. The next-implicit-DML test reproduced the
autocommit issue (expected red). ODBC-006 committed locally as 255a04c23 after
another Curated Suite 39/39 pass. ODBC-007 now implements the explicit context,
structured diagnostics and D6 shared reader leases. Exact SQLSEL 18/18,
SQLCONTEXT, native lock tests and ODBC CTest 2/2 pass locally. The standalone
consumer/link boundary and actual ODBC execution/fetch remain next. See
SESSION_CLOSEOUT_ODBC_SQLSEL_CONTEXT_2026-12-02.md for proof and limits.

This is the single implementation plan, reconciled with Claude's
X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md (5790188a2, owner rulings cd932536c).
The handoff remains the detailed source-reference companion. Its earlier
per-connection engine/workspace recommendation is not the selected API.

Decision: retain the explicit caller-owned resolver/context. A workspace alone
does not remove the process-global transaction, mode, settings, slot buffers,
lock owner or output identified by the handoff. Explicit dependencies make
cross-connection isolation testable without temporarily swapping shell state.
The CLI adapter can supply its existing workspace resolver, while ODBC supplies
its own read-only areas. This adopts the handoff's typed result and diagnostic
design while preserving one SQL parser/executor and existing NULL semantics.

Execution gates, in owner-requested order:

0. Rebuild the complete Windows CLI with the DbArea change; run the Curated
   Suite and all 18 named SQLSEL specs below before source extraction. Report
   existing failures separately; a successful build is not suite evidence.
1. Write and run a failing-commit regression for handoff section 5.2. Require
   actual commit refusal and verify whether the following implicit DML stages
   instead of committing. Record evidence under AIF-074/AIF-177; do not infer
   a failure from source alone or fix it silently as part of extraction.
2. Begin extraction in small reviewable changes: expose the existing typed
   QueryResult without rendering, then explicit context/resolver/diagnostics,
   tuple plans, and CLI adaptation. Keep the same 18 specs as the safety net.
3. Prove two independent contexts, including nested SELECT, errors, NULL
   kinds, empty results and cursor restoration, before ODBC execution/fetch.

Safety net: SQLSEL_ADVANCED_JOIN, SQLSEL_AGGREGATES, SQLSEL_BUFFER_VIS,
SQLSEL_CASCADE, SQLSEL_DATE_ARITH, SQLSEL_DML, SQLSEL_DML_NULL,
SQLSEL_INNER_JOIN, SQLSEL_JOIN_EDGES, SQLSEL_JOIN_FAMILY, SQLSEL_LEFT_JOIN,
SQLSEL_NULL_CASE, SQLSEL_PARALLEL, SQLSEL_SELECT_V1, SQLSEL_SET_OPS,
SQLSEL_STORED_NULL, SQLSEL_SUBQUERIES, SQLSEL_WORKSPACE.

All five owner rulings are recorded, not awaiting another decision: D1 blank
date/logical errors by default with explicit NULL-with-info opt-in; D2 refused
foreign-owner lock contention is 40001 (D6 access failure is non-retryable); D3 transaction SELECT sees its own staged writes, committed-only
outside transactions; D4 UPDATE/DELETE without WHERE refused as 0A000; D5 x64
C reports SQL_CHAR. D3 remains a separately tested SQLsel write-phase change.
Fetch and DML are deferred from this extraction slice. No parameter literal
concatenation, global stream capture, or thread-local session substitution.

## Reuse Claude's implementation

The existing library is src/sqlsel/CMakeLists.txt, not a missing SQL engine.
It builds mode.cpp and src/cli/sqlsel_statement.cpp. Its CLI dependencies
must be separated before the ODBC standalone target can consume it safely.

Read SQLSEL_PDLC_LANE_V1.md, the SQLsel project registration, and
AIF169_M0_BASICS_AND_BATTERY_V1.md. Claude's newer work includes NULL, CASE,
aggregate expressions and date arithmetic; the current source also carries
ORDER BY null ordering and parallel SELECT scans. These must survive extraction.
The AIF-169 charter's initial 'nothing run' header is historical, not current
feature status. Do not infer current SQL support from that header.

## Source-defined integration boundaries

| Boundary | Current evidence | Required change |
| --- | --- | --- |
| Table resolver | sqlsel_statement.cpp:265 resolves through shell_engine and current workspace | Pass a caller-owned resolver through the SELECT call graph, including nested subqueries and joins |
| Result | sqlsel_statement.cpp:477 QueryResult owns TupleColumn and TupleRow vectors | Export the existing result shape and structured diagnostics; retain NULL cell kinds |
| Output | sqlsel_statement.cpp:483 renderer and SELECT error branches use std::cout | Keep rendering in the CLI adapter; return status and diagnostics to ODBC |
| Projection | sqlsel_statement.cpp:3381 slot_of_area and #slot labels; projection/predicate plans resolve through CLI | Bind tuple plans to explicitly supplied areas; changing only the top-level resolver is insufficient |
| Settings | sqlsel_statement.cpp:3576 reads Settings::parallelWorkers | Supply query execution settings; initial ODBC path uses one worker |
| Transactions | sqlsel_statement.cpp:4126 owns static SqlTransactionState | Keep DML unavailable to ODBC until transaction ownership is extracted separately |
| Library | src/sqlsel/CMakeLists.txt | Split reusable SELECT code and CLI adapter; standalone link must expose hidden CLI dependencies |

No thread-local engine, global stream redirection, or alternative SELECT parser.
The current ODBC Session opens independent DbArea cursors read-only. The SQLsel
resolver must use that ownership model without exporting a mutable area to clients.
Native storage remains read-only even if SQL dispatch is bypassed.

## Subsequent integration acceptance (after the gates above)

1. Extract QueryResult and diagnostics without changing CLI syntax or result
   semantics. Route every nested SELECT through an explicit context. Make
   typed tuple projection consume supplied areas, including serial and parallel
   scan paths. CLI supplies its existing workspace policy and renderer.
2. Build the reusable SELECT target in the standalone ODBC build. Two contexts,
   identical table names, different roots, interleaved exact results; no stdout
   or stderr from the library. A resolver exception produces a diagnostic and
   leaves the other context usable. Exercise NULL provenance and empty results.
3. Add SQLExecDirectW, result metadata, SQLFetch and SQLGetData through the
   Driver Manager. Preserve 64-bit integers, buffer lengths, null indicators,
   EOF and lifecycle. Update SQLGetFunctions only as each function is proven.
4. Add prepare/execute using the same parsed/execution path. Refuse mutation
   intent before staging in both direct and prepared paths. Keep file hashes
   unchanged after rejected INSERT/UPDATE/DELETE/DDL/transaction statements.
5. Rebuild the CLI and run existing SQLsel oracle regressions for projections,
   joins, aggregates, set operations, NULL/CASE and the current Cascade battery.
   Native and Driver Manager fixtures alone cannot certify CLI equivalence.

## Consultation for Claude

Owner explicitly invited consultation during this run. No directly addressable
Claude chat or live coordinator run was found; saved source/handoffs were read.
The following are prepared review questions, not a delivered message:

- Is a context/result extraction already underway outside this checkout?
- Which tuple-plan API should accept explicit DbArea ownership without slot lookup?
- Which NULL/CASE/date/ORDER BY and parallel-scan tests are the minimum regression
  set for moving the SELECT implementation out of the CLI translation unit?
- Are there active edits to sqlsel_statement.cpp, tuple_builder or value_eval
  that should land before this extraction?

WHAT_CHANGED: This handoff only; SQLsel sources were inspected, not modified.
WHOSE_AREA: AIF-177 consuming SQLsel AIF-074/AIF-169 work owned by Derald.
AUTHORIZATION: Owner 'continue', followed by permission to consult Claude.
VERIFY_OR_UNDO: Inspect the source locations above; remove this document only
  if superseded. No executable behavior, database, service or public site changed.
