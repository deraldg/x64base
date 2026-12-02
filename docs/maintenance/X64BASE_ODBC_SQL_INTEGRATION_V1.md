# AIF-177 read-only SQL integration handoff

Status: design-intended, review-needed; no new SQL runtime claim.
Owner member.derald; ODBC steward member.ai.codex; SQLsel steward
member.ai.claude.cowork. Run CODEX-20261201-ODBC-005, 2026-12-01.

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

## Ordered implementation and acceptance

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
