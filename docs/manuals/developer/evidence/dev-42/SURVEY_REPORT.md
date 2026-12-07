# dev-42 SQLsel internals -- survey report (slice C, AIF-181)

Status: review-needed, uncommitted. Read-only survey of HEAD `13cde100c`
(development = origin/development, 2026-12-06). Every engine run was made in a
throwaway runtime root under `%TEMP%` (see `capture_dev42.ps1`), so no SANDBOX
fixture, regression log, workspace-catalog backup, SQLite carrier or `.dtx`
sidecar (OI-062) was written into `dottalkpp/data`. Platform: Windows 11, MSVC
Release, PowerShell 7 x64. No build was made for this survey.

## 0. Commit and anchor map

- HEAD `13cde100c24fefa58f362c3d6ad7ff4eb98d4946` on `development`, equal to
  `origin/development` (`exe_currency.console.txt`).
- `derive_anchor_map.py --check` run on the CSV, MD and script extracted from
  HEAD blobs (not the working tree): **DRIFT, exit 1, one row** --
  `ANCHOR-PYTHON-BINDINGS`. The dev-41 commit changed the CSV row and did not
  regenerate `DOTTALKPP_MANUAL_ANCHOR_MAP_V1.md`
  (`anchor_map_sync_at_HEAD.console.txt`). The working tree also reports drift,
  from other sessions' uncommitted edits to both files; not touched here.

## 1. dev-41 carry-over

`docs/manuals/developer/evidence/dev-41/SURVEY_REPORT.md` item 7 cited the
binding's `table.py` by a short path the cited-paths gate flagged MISSING in
the dev-41 commit; it now reads `bindings/pydottalk/src/table.py` (one in-place
edit, no foreign hunks in the file). The gate's own `cited()` extraction, run
read-only on both dev-41 documents: SURVEY_REPORT 14 cited / 13 tracked, the
14th being the sandbox copy of STUDENTS.dbf, gitignored by `.gitignore:624`
(advisory by the gate's rule, not a widow); `dev-41-pydottalk.md` 21 / 21.

## 2. Inventory

Line counts are HEAD blobs. "owns/lane" = banner fields; EMPTY means the field
is present but blank.

### 2.1 SQLsel proper

| Path | Lines | Banner | lane | Role / key entry points (HEAD lines) | Invoked by |
|---|---|---|---|---|---|
| `cmake/X64baseSqlselCore.cmake` | 102 | yes | AIF-177 | The ONE list of SQL-core sources (`X64BASE_SQLSEL_CORE_SOURCES`, 23 files); `x64base_add_sqlsel_core` (driver build, `SQLSEL_CORE_ONLY=1`); `x64base_check_sqlsel_core_in_cli` (configure-time FATAL_ERROR if the CLI misses one) | `src/CMakeLists.txt`, `bindings/odbc/CMakeLists.txt` |
| `src/sqlsel/CMakeLists.txt` | 40 | **NO** | -- | `add_library(sqlsel STATIC mode.cpp ../cli/sqlsel_statement.cpp)`; sets `DOTTALK_HAS_XINDEX` for the CDX join probe | `src/CMakeLists.txt` |
| `src/sqlsel/mode.cpp` | 41 | yes, owns EMPTY | AIF-074 | `session_mode`/`set_session_mode`/`sql_mode` (process-wide atomic: NATIVE, SQL, OTHER) | `cmd_set.cpp:734-736` (SET MODE), `shell_api.cpp:315,348,398-400`, `set_relations.cpp:922` |
| `src/cli/sqlsel_statement.cpp` | 6480 | yes, owns EMPTY | AIF-074 | The whole engine; see 2.3 | `cmd_sql_select.cpp:197`, ODBC `session.cpp:538,569,572,738,838`, `sqlsel_context_regression.cpp` |
| `src/cli/sqlsel_statement.hpp` | 54 | yes, owns EMPTY | AIF-074 | `try_execute_statement` (:35), `execute_dml_statement` (:42) | CLI |
| `src/cli/sqlsel_statement_cli.cpp` | 72 | yes | AIF-177 | WM-3c CLI-only hooks table (focus/restore cursors, slot_of_area, `sql_mode_on`, `index_txn_on`); never linked by the driver | `sqlsel_statement.cpp` via `sqlsel_cli_hooks.hpp` |
| `src/cli/sqlsel_cli_hooks.hpp` | 55 | yes | AIF-177 | The hook interface | as above |
| `src/cli/cmd_sql_select.cpp` | 226 | yes, owns+lane EMPTY | -- | `cmd_SQL_SELECT` (:160): `SQLSEL USAGE` (:154-172), then `sqlsel::try_execute_statement` (:197); else the retired-predicate-form error (:220) | `shell_commands.cpp:460` registers `SQLSEL` |
| `src/cli/sqlsel_context_regression.cpp` | 142 | yes | AIF-177 | `run_sqlsel_context_regression`: two roots in `%TEMP%`, context isolation, diagnostics | `cmd_regression.cpp:8412` (`REGRESSION SQLCONTEXT`) |
| `include/sqlsel/select_context.hpp` | 77 | yes | AIF-177 | `SelectContext`, `execute_select` | ODBC, SQLCONTEXT |
| `include/sqlsel/dml_context.hpp` | 115 | yes | AIF-177 | `DmlContext`, `create_dml_context`, `execute_dml_statement(DmlContext&, ...)` | ODBC |
| `include/sqlsel/statement_result.hpp` | 40 | yes | AIF-177 | `StatementResult` {NotAStatement, RowCount, TransactionControl, Refused} | CLI, ODBC |
| `include/sqlsel/query_result.hpp` | 23 | yes | AIF-177 | `QueryResult` | engine |
| `include/sqlsel/journal_diagnostic.hpp` | 26 | yes | AIF-177 | journal refusal -> diagnostic code | engine |
| `include/sqlsel/mode.hpp` | 28 | yes | AIF-074 | mode API | as mode.cpp |
| `include/sqlsel/tuple_types.hpp` | 136 | yes, lane EMPTY | -- | `TupleCellKind {Present, ProducedAbsent, Null}`, `TupleRow`, `kProducedAbsentMarker` | everything |
| `src/tests/sqlsel_statement_result_seam_test.cmake` | 126 | yes | AIF-177 | WM-2 seam ctest: real CLI on a throwaway root, grades kind/affected/SQLSTATE | `src/CMakeLists.txt:621` |
| `bindings/odbc/tests/sqlsel_test.cpp` | 159 | yes | AIF-177 | standalone core (no shell): roots, NULLs, JOIN, aggregate, errors, immutable files | `bindings/odbc/CMakeLists.txt:129` |

### 2.2 The rest of the SQL core list (`X64BASE_SQLSEL_CORE_SOURCES`)

All bannered. `tuple_builder.cpp` 918 (owns/lane EMPTY); `expr/` api 51, lexer
157, parser 198, eval 593, text_compare 75, fn_string 464, fn_numeric 385,
fn_date 467, date/date_arith 104, date/date_utils 161 (all owns/lane EMPTY);
`field_store_validation.cpp` 342 (AIF-177); `table_commit_core.cpp` 1317,
`table_rollback_core.cpp` 73, `table_core_output.cpp` 43, `row_key_plan.cpp`
274 (AIF-177); `table_state.cpp` 1916; `group_log.cpp` 413 (AIF-160);
`help/helpdata_messages.cpp` 13051; `field_constraints.cpp` 467;
`rule_catalog.cpp` 307; `unique_registry.cpp` 247.

### 2.3 Inside `sqlsel_statement.cpp` (HEAD lines)

There is no separate lexer/parser/planner: statements are recognised by
keyword search (`find_kw` :160) over the text, clauses are cut at keyword
positions, and only predicates and projected expressions go through the
shared expression AST (`dottalk::expr::compile_where`, `expr/parser.cpp`).

| Concern | Where |
|---|---|
| Dispatch | `try_execute_statement` :6471 -> `execute_dml_statement` :6440 (INSERT/UPDATE/DELETE/BEGIN/COMMIT/ROLLBACK via `run_dml_statement` :6359), else `try_execute_select` :6260 |
| Set operations | `split_set_expression` :4289, `apply_set_operation` :4383, INTERSECT-first precedence :6288 |
| SELECT term | `execute_select_term` :3323: optional leading SELECT :3333, DISTINCT :3351, routes to aggregates :3383, expression projection :3412, JOIN :3510, single-table scan :3546 |
| Single-table read lease (WM-6) | :3561 |
| Staged-row visibility in a transaction (WM-5) | :3710, `overlay_staged_rows` :5784 |
| Predicate | `compile_where` once :3667; three-valued `evaluate_tuple_predicate` :695/:712; PERF-1c column thinning :3836 |
| SET PARALLEL partitioned scan (PERF-2) | :3856-; declines: subquery, memo column, < 2000 rows, private open failure |
| ORDER BY / NULLS FIRST, LAST | `parse_order_modifiers` :351, `sql_order_before` :327; always "materialized sort" :4268 |
| Joins | `parse_multi_join_clause` :833, `execute_multi_join` :1044 (chains), `execute_join` :1231 (two-table); CDX probe gate :1483-1494, access-path report :1706-1724 |
| Aggregates / GROUP BY / HAVING | `find_aggregate_calls` :1842, `parse_aggregate_item` :1877, `execute_aggregate_term` :2652 |
| Expression projection | `project_query_expressions` :2422, `execute_expression_projection` :2528 |
| Subqueries | `materialize_subquery` :2082, `evaluate_sql_predicate` :2200, IN hash probe :2309 |
| DML | `execute_insert_statement` :5917, `execute_update_statement` :6056, `execute_delete_statement` :6187, `stage_dml_rows` :5731 |
| Transactions | `begin_dml_scope` :5174, `enlist_sql_transaction` :4924, `commit_sql_transaction` :5014 (group-log decision), `rollback_sql_transaction` :4888 |
| NULL / type coercion on write | `store_null_into` :5206, `iso_date_to_dtos` :5226, `iso_datetime_to_stamp` :5286 (UTC), `evaluate_store_expression` :5425 |
| Memo writes | `memo_field_writable` :5413, `append_memo_objects` :5567 |
| ODBC seam | `execute_select(const SelectContext&, ...)` :6318, `create_dml_context` :4625/:4632 |
| Error reporting | `diagnostic(execution, DiagnosticCode::...)` / `dml_error(...)`; SQLSTATE via `StatementResult` diagnostics; stderr trace only with `X64BASE_SQLSEL_RESULT_TRACE` (:6422) |
| Usage text (the only copy) | `print_statement_usage` :3265 |

## 3. Supported and refused surface (from source; measured where marked M)

**Statements:** `SQLSEL [SELECT] ...` (leading SELECT optional, OQ-14);
`INSERT INTO t (fields) VALUES (...)[,(...)...]`; `UPDATE t [[AS] a] SET
f=expr[,...] WHERE p`; `DELETE FROM t [[AS] a] WHERE p`; `BEGIN [TRANSACTION]`,
`COMMIT`, `ROLLBACK` (SQL mode only). In `SET MODE SQL` a bare `SELECT` routes
to SQLSEL and native expression fallback is refused (`shell_api.cpp:315`).

**SELECT clauses:** `*`, bare/qualified columns, `COUNT(*)`, typed expression
projection with `AS`; `DISTINCT`; `FROM` one open table with alias; `INNER
[JOIN]`, `LEFT`, `RIGHT`, `FULL`, `CROSS` two-table; chains of INNER/LEFT/CROSS
across three or more; composite boolean `ON`; `WHERE` (three-valued, keeps only
TRUE); `GROUP BY`, `HAVING`; `ORDER BY` single or multi-column, `ASC|DESC`,
`NULLS FIRST|LAST` (M); `LIMIT n`; `UNION [ALL]`, `INTERSECT`, `EXCEPT`;
scalar / `IN` / `NOT IN` / `[NOT] EXISTS` subqueries, correlated or not, over a
single-table outer scope.

**Functions:** aggregates `COUNT`, `SUM`, `AVG`, `MIN`, `MAX` over one column
or expression (M: `SUM(GPA+1)` = 788.74 over 200 rows). Expression engine:
`CASE`, `IS [NOT] NULL`, `COALESCE`/`NVL`/`IFNULL`, `ISNULL`, `LIKE`,
`BETWEEN`, `INLIST`, AND/OR/NOT, plus the xBase builtins in `expr/fn_string.cpp`
(ALLTRIM ... UPPER, VAL), `fn_numeric.cpp` (ABS ... TAN, ROUND, MOD) and
`fn_date.cpp` (CTOD, DATEADD, DATEDIFF, DTOS, GOMONTH, NOW, TODAY, YEAR ...).

**Index use:** only the JOIN inner side, only when the inner `ON` field is the
ACTIVE tag of an attached CDX index (`isCdx()` :1487; the source comment at
:1229 says "CDX/LMDB" but the gate tests CDX), every probed row re-verified;
reported as `CDX seek`, `hybrid`, or `nested-loop scan`. Chains are
nested-loop. Single-table WHERE and ORDER BY never use an index (M:
"materialized sort over N matching row(s)").

**NULL:** blank is a value, never NULL (M: `MAJOR IS NULL` -> 0 of 200).
Outer-join absence is `ProducedAbsent`, printed `<UNMATCHED>`, and satisfies
`IS NULL` (M: 200) while `= NULL` is UNKNOWN (M: 0). Stored NULL only in fields
declared `NULL`; writing NULL elsewhere refuses.

**Refused (by design, each with a corrective message):** `ORDER BY`/`LIMIT` on
a set expression (:6273, M); `SUM(*)` etc. (:1928, M); `DELETE` without
`WHERE` (:6196, M) and `UPDATE` without `WHERE` (:6079); `INTERSECT ALL`;
RIGHT/FULL inside a chain (:833-); subquery over a joined outer scope (:3512);
RIGHT/FULL over staged rows (:1317); unsupported aggregate / HAVING aggregate
(:2947, :2905); BEGIN outside SQL mode (:6367); memo writes to `M(16)`,
containers and non-x64 memos (0A000); a table not OPEN (UnknownTable);
`execute_select` with a non-SELECT (:6326). Not implemented at all (no code
path): `OFFSET`, `TOP`, `INSERT ... SELECT`, DDL, parameter markers, quoted
identifiers, `workspace.table` qualifiers, EXPLAIN / cost-based planning.

## 4. Existing documents (one line each)

- `docs/manuals/user/sqlsel.md` (595 lines, user chapter, last_verified
  2026-12-06): full user surface; contradictions below.
- `docs/manuals/assimilation/sqlsel-state-of-the-surface.md` (202, DRAFT,
  2026-09-12): measured surface at that date; line refs stale.
- `.../command_reference_v1/commands/sqlsel.md` (81, CANDIDATE, HELP run
  MANRUN-20261013): stale on four points below.
- `docs/maintenance/SQLSEL_PDLC_LANE_V1.md` (608, AIF-074 lane, rulings
  R16-R29, phases P0-P6).
- `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` (1234, AIF-177,
  rulings D1-D7, proposed SQLSTATE map; its sections 1-4 are not re-anchored).
- `docs/maintenance/SQLSEL_VERB_REDUNDANCY_DESIGN_NOTE_V1.md` (85, OQ-14 ruling).
- `docs/maintenance/AIF169_CASCADE_DIFFERENTIAL_LANE_V1.md` (120) and
  `AIF169_M0_BASICS_AND_BATTERY_V1.md` (209): the Cascade oracle lane.
- `docs/maintenance/X64BASE_ODBC_SQL_INTEGRATION_V1.md` (136),
  `docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md` (544): ODBC side.
- `docs/maintenance/SQLSEL_DEFAULT_SUITE_PROMOTION_PROOF_2026-09-03.md` and
  seven `SESSION_CLOSEOUT_*SQLSEL*` closeouts.
- dev chapters: none on SQLsel. dev-37 (ODBC driver) cites the seam
  (`create_dml_context` :4632 -- matches HEAD); dev-21:112 and dev-36:251 mention it.
- `labtalk/registries/projects.yaml` `project.x64base.sqlsel`; R16 in
  `R_RULING_REGISTER_V1.md`; intake rows AIF-074, AIF-169, AIF-177.

Anchor row at HEAD (verbatim):

    ANCHOR-SQLSEL-SURFACE,spine,source_usage_contracts,Source usage contracts,docs/manuals/user/sqlsel.md; docs/manuals/assimilation/sqlsel-state-of-the-surface.md; src/cli/sqlsel_statement.hpp; src/cli/sqlsel_statement.cpp; src/cli/cmd_sql_help.cpp; src/sqlsel/,SQLsel: typed SQL over x64base work areas; SQL conformance boundary; SQLsel Engine,user; developer; developer,chapter; section; chapter,observed,Bind the user chapter to the SQLite oracle transcripts; state which SELECT clauses are refused rather than unimplemented; write dev-42 for the engine internals (2026-12-06).

No separate SQLsel-internals anchor exists.

## 5. Contradictions against source

1. User manual :299 says `SUM(SALARY+1)` is refused; source accepts an
   expression (:1928 area) and it ran (M, `select_transcript`).
2. User manual :402, :585 ("SELECT sees committed truth") and :593 ("use
   native REPLACE for memo writes"), and :32 ("TBJ1"): superseded by WM-5
   (:3699-3710), WM-10 memo DML (usage :3319) and TBJ2 (:3313).
3. User manual never documents `NULLS FIRST|LAST` (source :351, M).
4. Command-reference page :56, :65, :66: "committed view", "TBJ1 WAL",
   "atomic for one target table only", "NULL and memo-field DML refuse" --
   all superseded (source usage :3313-3320).
5. `sqlsel_statement.cpp` own comments: :14 and :262 "bare column names only
   in v1"; :3610-3611 says expression projection "is not yet supported", but
   that branch is unreachable since any non-bare column routes to
   `execute_expression_projection` at :3412; :3338 and
   `sqlsel_statement.hpp:29` name a "legacy predicate-scan path" retired
   2026-09-09 (`cmd_sql_select.cpp:220`).
6. `sqlsel_statement.cpp:1229` says CDX/LMDB; the gate at :1487 requires
   `isCdx()`.
7. Seam handoff and assimilation doc cite `sqlsel_statement.cpp` line numbers
   from a 5188- and 4037-line file; the file is 6480 lines. The handoff cites
   `src/cli/tuple_types.hpp:42-134`; the types now live in
   `include/sqlsel/tuple_types.hpp`.
8. Anchor row cites `src/cli/cmd_sql_help.cpp` but not `cmd_sql_select.cpp`
   (the SQLSEL command itself), `include/sqlsel/` or
   `cmake/X64baseSqlselCore.cmake`; projects.yaml `source_surfaces` also omit
   `include/sqlsel/*`, `src/sqlsel/`, the core cmake and
   `sqlsel_statement_cli.cpp`.
9. Retirement date of the legacy predicate form: 2026-09-09 (source, page) vs
   2026-09-10 (projects.yaml).
10. Registry prose for SQLSEL_SET_OPS, SQLSEL_AGGREGATES, SQLSEL_SUBQUERIES,
    SQLSEL_ADVANCED_JOIN still says "Explicit-run pending mutation proof";
    whether they are in the curated suite was not checked here.

## 6. Unbannered or thinly bannered files the chapter will cite

- No banner: `src/sqlsel/CMakeLists.txt`.
- Banner with `owns:` EMPTY: `src/sqlsel/mode.cpp`,
  `src/cli/sqlsel_statement.cpp`, `src/cli/sqlsel_statement.hpp`,
  `src/cli/cmd_sql_select.cpp` (lane EMPTY too), `src/cli/tuple_builder.cpp`,
  every `src/cli/expr/*.cpp`, `src/cli/shell_api.cpp`, `src/cli/cmd_set.cpp`,
  `src/cli/cmd_regression.cpp`.
- `include/sqlsel/tuple_types.hpp`: lane EMPTY.

## 7. Evidence (this folder; each file starts with its exact command)

| File | Result |
|---|---|
| `capture_dev42.ps1` | the recipe; rebuilds the temp root and every file below |
| `exe_currency.console.txt` | HEAD = origin; exe built 2026-12-06T15:59:35, stamped `ffc7c63c`; last SQL-core commit `c53e59e04` (09:10, an ancestor); core diff ffc7c63c..HEAD empty; no working-tree edits on the core |
| `exe_banner_and_paths.console.txt` | `dottalk++ beta 1.d, ffc7c63c (Dec 06 2026 15:59:35)`, SQLite 3.50.4; INIT: Paths all under the temp root |
| `regression_SQLMODE_SMOKE` + 18 `regression_SQLSEL_*` | 19/19 PASS (CASCADE: 18/18 Cascade row multisets equal SQLite; PARALLEL 26 s) |
| `regression_SQLCONTEXT.console.txt` | PASS (fixtures in `%TEMP%`) |
| `ctest_sqlsel_statement_result_seam.console.txt` | WM2_SEAM PASS, 26/26 expectations (WORK in `%TEMP%`, not the build tree) |
| `ctest_odbc_standalone_sqlsel.console.txt` | PASS (`build/odbc-check` exe, 2026-12-06T14:15:15, after the last core commit) |
| `select_transcript.console.txt` | x64 STUDENTS/ENROLL/MAJORS: filter + ORDER BY DESC + LIMIT, COUNT(*), INNER JOIN, GROUP BY + COUNT/AVG, LEFT JOIN produced absence (IS NULL 200, = NULL 0), blank IS NULL 0, SUM(expr), NULLS LAST, three refusals; RECNO() 1 before and after |
| `anchor_map_sync_at_HEAD.console.txt` | DRIFT, one row (ANCHOR-PYTHON-BINDINGS), exit 1 |

Skipped: running the specs through `REGRESSION CURATED SUITE` or `ctest` (both
would write into `dottalkpp/data` or `build/`); the `odbc-check-lmdb` flavor
of the ODBC test (exe 2026-12-05 17:57, older than the last core commit).

Redaction: `<USERPROFILE>` everywhere. `regression_SQLSEL_CASCADE.console.txt`
has 31 words from person-name result columns of the fictional Cascade ERP data
replaced by `<NAME>` (noted in its header); the transcript projects no name or
e-mail columns.

## 8. Gaps

- The transcript's JOINs ran nested-loop (no active tag on ENROLL); the CDX
  seek path is evidenced only through SQLSEL_INNER_JOIN / LEFT_JOIN /
  JOIN_FAMILY.
- The exe may include another session's uncommitted `cmd_regression.cpp`
  hunks (registry and a validator, outside the SQLsel entries); it was built
  from a dirty tree, so its stamp `ffc7c63c` is the HEAD of the time, not a
  proof of clean source.
- No WSL or core-preset (`DOTTALK_INDEX_MODE NONE`) run.
- Linux/sandbox: not exercised.
