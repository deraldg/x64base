# DEV-42 SQLsel Internals

```yaml
page_id: DEV-42
title: SQLsel Internals
status: ACCEPTED
review: ACCEPT
accepted_by: member.derald (2026-12-07)
review_note: "Owner accepted without line review, 2026-12-07; Known-gaps decisions remain open."
anchor: ANCHOR-SQLSEL-SURFACE
last_verified: 2026-12-06
evidence_classes: [SOURCE, MEASURED]
lane: AIF-169
related_lanes: [AIF-074, AIF-159, AIF-160, AIF-168, AIF-177, AIF-181]
```

How the SQLsel engine is built: where the SQL core lives, how a statement is
recognised and executed, how writes and transactions reach the house storage,
what NULL and index use mean here, how the CLI and the ODBC driver reach it,
what it refuses, and how it is tested. The user-facing surface is
`docs/manuals/user/sqlsel.md`; this chapter is the engine underneath it.

**This chapter was written from the source and from fresh measurements, not
from memory.** Every `:line` cite was read at HEAD `13cde100c` (development,
2026-12-06) out of `src/cli/sqlsel_statement.cpp` unless another file is named.
The commit that carries this chapter adds a banner to
`src/sqlsel/CMakeLists.txt` and changes no C++ file, so no cited line moves.

**Revised 2026-12-11** (sections 3 "Subqueries", 6, 9, 10 and 11) for four
changes that landed after the chapter was written: the multi-key ORDER BY round
and its index ride (PR 36), the index-driven WHERE seek (PR 50) with SET
INDEXTXN on by default (PR 51), subquery predicates inside AND / OR / NOT
(OI-078, PR 53), the hash semi-join for correlated subqueries (PR 55), and
multi-field and range seeks (PR 56). The revised text cites functions by NAME,
read at `28e512e1` (development, 2026-12-11) plus PR 56, because the line
numbers above have moved; the `:line` cites elsewhere in the chapter still
refer to `13cde100c`. The revision was measured in the cloud (Linux, LMDB
build) and on Grimwood through the specs named in section 10; the evidence
folder was not re-captured. Owner review of the revised sections is pending.

**Revised again 2026-12-11** (section 3 "Subqueries" and "Two-table joins",
section 10) for the re-profile round (owner card "Go, as planned"):
uncorrelated subqueries written into the WHERE as literals, the hashed numeric
IN list, the Q17 seek rule, and cached WHERE splits. Measured in the cloud
(Linux, LMDB build).

**Revised 2026-12-14** (section 3 "Joins", sections 6, 9, 10 and 11) to the
code at development `112ef0920`, after the website's summary of this chapter
was found to say that single-table WHERE never uses an index and that join
chains are always nested-loop. Changes since the 12-11 revisions: C `=`, IN
lists and D `=` / ranges seek (PR 99, `59dd2bf53`); join sources read by key
(PR 102, `a7657cef5`); hash-bucket joins and planned join order (PR 15
`be8b1b297`, PR 40 `ed8905514`); the composite-key correlated subquery hash
(PR 101, `e34efff41`). Read from source and commit records, not re-measured
for this revision; the specs named in section 10 pin each path. Owner review
of the revised sections is pending.

The measurements are in `docs/manuals/developer/evidence/dev-42/`, taken on the
Windows host (Windows 11, PowerShell 7, MSVC Release) on 2026-12-06 with
`build\src\Release\dottalkpp.exe` (banner `ffc7c63c`, built after the last
commit that touched the SQL core; `exe_currency.console.txt`).
`capture_dev42.ps1` reproduces every file there. It runs the engine in a
throwaway runtime root under `%TEMP%`, so nothing it does writes into
`dottalkpp\data`, `dottalkpp\bin` or `build\`.

## 1. Why this exists

SQLsel answers SQL over the tables a DotTalk++ session already has open. It is
not a second database: it reads open work areas, carries their declared field
types in typed rows, evaluates through the house expression engine, and sends
writes through the same table buffer, write-ahead journal, locks and COMMIT
path the xBase commands use.

- **One core, two front ends.** The CLI's `SQLSEL` verb and the ODBC driver
  compile the same SQL core from one source list.
- **Correct before fast.** Every statement reports its access path, its fence,
  its sort and its LIMIT cut. Nothing is planned silently, and nothing is
  planned cleverly either (section 6).
- **Refusal is a feature.** Where the engine cannot be right it says so with a
  corrective message and a SQLSTATE, rather than returning something plausible.

## 2. Architecture

### One core list, shared

`cmake/X64baseSqlselCore.cmake` holds `X64BASE_SQLSEL_CORE_SOURCES`: the
statement engine, the tuple builder, the `src/cli/expr/` expression engine and
its date helpers, field validation, the commit and rollback cores, the group
log, the field constraints, the row-key plan and the unique registry.

- The ODBC driver builds it as a static library with `SQLSEL_CORE_ONLY=1`
  (`x64base_add_sqlsel_core`), which drops the shell adapters.
- The CLI compiles the same files through its own glob and the `sqlsel`
  library (`src/sqlsel/CMakeLists.txt`: `mode.cpp` plus
  `../cli/sqlsel_statement.cpp`), and checks at configure time that every
  file in the core list is in `dottalkpp`
  (`x64base_check_sqlsel_core_in_cli`). A file added to the core and missed
  by the CLI stops the configure with its name.

### No lexer, no planner

There is no separate SQL lexer, parser or planner. `sqlsel_statement.cpp`
recognises a statement by its leading word and finds clauses by keyword
position at the top level (`find_kw` `:160`), cuts the text between them, and
hands only predicates and projected expressions to the shared expression AST
(`dottalk::expr::compile_where`, `src/cli/expr/parser.cpp`). The plan is the
code path the clause shape selects; there is no cost model.

### Headers and carriers

| Header | Carries |
| --- | --- |
| `include/sqlsel/tuple_types.hpp` | `TupleColumn` (`:42`), `TupleCellKind {Present, ProducedAbsent, Null}` (`:70`), `kProducedAbsentMarker` (`:92`), `TupleRow` (`:110`) |
| `include/sqlsel/query_result.hpp` | `QueryResult {ok, columns, rows}` (`:18-22`) |
| `include/sqlsel/select_context.hpp` | `DiagnosticCode` and its SQLSTATE map (`:19-54`), `SelectContext`, `execute_select` (`:76`) |
| `include/sqlsel/dml_context.hpp` | `create_dml_context` (`:48`, `:56`), `execute_dml_statement(DmlContext&, ...)` (`:60`), `DmlContextScope` (`:78`) |
| `include/sqlsel/statement_result.hpp` | `StatementResult` and its kinds: NotAStatement, RowCount, TransactionControl, Refused |
| `include/sqlsel/mode.hpp` | `SessionMode {Native, Sql, Other}` and its accessors |
| `src/cli/sqlsel_statement.hpp` | the CLI entry points |
| `src/cli/sqlsel_cli_hooks.hpp`, `src/cli/sqlsel_statement_cli.cpp` | the CLI-only operations (cursor focus and restore, slot lookup, SQL mode, SET INDEXTXN), linked by the CLI and never by the driver |

### Entry points

| Entry | Line | Called by |
| --- | --- | --- |
| `try_execute_statement` | `:6471` | `cmd_SQL_SELECT` (`src/cli/cmd_sql_select.cpp:197`) |
| `execute_dml_statement(const std::string&)` | `:6440` | the line above; anything that is not DML or transaction control returns NotAStatement |
| `execute_dml_statement(DmlContext&, ...)` | `:6465` | ODBC (`src/session/session.cpp:538`, `:569`, `:572`) |
| `try_execute_select` | `:6260` (CLI wrapper `:6348`) | the statement path |
| `execute_select(const SelectContext&, ...)` | `:6318` | ODBC (`session.cpp:738`), `REGRESSION SQLCONTEXT` |
| `create_dml_context` | `:4625`, `:4632` | ODBC |
| `print_statement_usage` | `:3265` | `SQLSEL USAGE`; the ONE copy of the grammar text |

## 3. Statement flow

### Dispatch

`try_execute_statement` strips one trailing `;` (`statement_without_semicolon`
`:4433`) and asks `execute_dml_statement` first; `run_dml_statement`
(`:6359`) routes INSERT, UPDATE, DELETE, BEGIN, COMMIT and ROLLBACK. Anything
else goes to `try_execute_select`, which splits a set expression
(`split_set_expression` `:4289`). One term goes straight to
`execute_select_term`.

### A SELECT term (`execute_select_term`, `:3323`)

1. A leading `SELECT` is optional (`:3333`); a statement is a SELECT because it
   has a top-level `FROM`. No FROM and no SELECT returns false to the caller,
   which now prints the retired-predicate-form error
   (`cmd_sql_select.cpp:220`).
2. `DISTINCT` is consumed (`:3351`).
3. GROUP BY, HAVING or any aggregate call routes to `execute_aggregate_term`
   (`:3383`, body `:2652`).
4. Any non-bare select item, an `AS`, or a multi-key ORDER BY routes to
   `execute_expression_projection` (`:3412`, body `:2528`).
5. A `JOIN` in the FROM clause routes to `execute_join` (`:3510`).
6. Otherwise the single-table path: resolve the table among OPEN work areas
   (`:3547`; an unopened table is `UnknownTable`), take a reader lease
   (`:3561`), build the projection, compile WHERE once (`:3667`), scan,
   sort, cut, project.

The single-table scan is two passes: pass 1 collects matching record numbers
(and the sort key); pass 2 projects. That is what makes `LIMIT` cut the SORTED
set. Only the fields the predicate references are decoded (`:3836`).
`SET PARALLEL` partitions pass 1 across private `DbArea`s (`:3856` onward) and
declines, with the reason printed, for subquery predicates, memo columns in the
row, tables too small to partition, or a failed private open.

### Joins

- **Two tables** (`execute_join`, `:1231`): INNER, LEFT, RIGHT, FULL and
  CROSS. A non-blocking two-table read fence is taken before either table is
  read; contention refuses the statement. WHERE runs AFTER outer extension.
- **Chains of three or more** (`parse_multi_join_clause` `:833`,
  `execute_multi_join` `:1044`): INNER, LEFT and CROSS stages only; a RIGHT or
  FULL stage is refused at parse time.
- The access path is always reported: `CDX seek`, `hybrid CDX seek +
  nested-loop scan`, or `nested-loop scan` (`:1706-1724`), and a hashed scan
  adds its own line (`inner rows read once ... ON-key bucket`). Chains print
  one line per stage (`... JOIN stage n access path -- nested-loop scan over
  hash buckets on a = b`) and `join source read by key` when a source was read
  through its tag. See section 6.

### Aggregates

`find_aggregate_calls` (`:1842`) and `parse_aggregate_item` (`:1877`) accept
COUNT, SUM, AVG, MIN and MAX over one column OR one expression; only `COUNT(*)`
accepts `*`. Numeric aggregates skip blank and NULL cells and report the
contributing, blank and NULL split. Measured: `SUM(GPA+1) AS S1,SUM(GPA) AS
S0,COUNT(*) AS N` over the x64 student sample returns `788.740000 | 588.74 |
200`; `SUM(*)` refuses (`select_transcript.console.txt`). A computed number
prints with more decimals than a stored column's declared width.

Since TPC-DS round 2 (2026-12-11) the aggregate list also takes
`STDDEV_SAMP` / `STDDEV` and `VAR_SAMP` / `VARIANCE` (NULL for fewer than
two values; six decimals). `GROUP BY ROLLUP (a, b)`, optionally after fixed
columns, is expanded by `expand_group_by_rollup` before routing: each level
runs as its own GROUP BY, rolled-up columns become `NULL AS col`,
`GROUPING(col)` becomes 0 or 1 (in ORDER BY too, through hidden `__GRPk`
columns), and the levels are concatenated into one relation that the outer
statement then orders and cuts. `CUBE` and `GROUPING SETS` are still refused
by `statement_shape_ok`. An aggregate over a computed column of a relation
with no rows no longer refuses on type (no row to type it from; the answer is
NULL either way).

### TPC-DS round 2 additions (2026-12-11)

- **Expressions** (`src/cli/expr/parser.cpp`): `CAST(x AS DATE)` over an ISO
  literal is a date; `DECIMAL(p,s)` / `NUMERIC` is `ROUND(x, s)`, an exact
  decimal since DQ-0235 step 1 (section "Exact decimals"); the integer
  names are `ROUND(x, 0)`; `DOUBLE` / `REAL` / `FLOAT` and the text types pass
  the value through; any other type is a ParseError. `SUBSTRING` is `SUBSTR`.
- **Select list**: `AS "two words"` (`accept_select_alias`); `*` and
  `alias.*` beside other items expand to the source columns; `NULL AS col` is
  the literal, not a column; a direct column plan copies the source column's
  width and decimals (a SUM after a subquery WHERE kept no decimals before).
- **ORDER BY**: a key that matches a select item's expression (`ORDER BY
  qty` under `qty AS q2`) becomes that item's position
  (`map_order_keys_to_select_items`); in an expression projection a key the
  select list does not carry is projected hidden (`__ORDn`), sorted on, and
  cut off.
- **Subqueries**: uncorrelated scalar subqueries in the select list run once
  (`literalize_select_list_subqueries`); an unqualified name that only the
  outer FROM has makes a subquery correlated (`names_outer_column_unqualified`,
  TPC-DS Q32/Q92); a correlated subquery whose FROM is a comma list
  materializes its items joined by the inner-only WHERE terms
  (`term_reads_only_inner`).
- **Joins**: a two-table ON written unqualified, or wrapped in parentheses
  (`unwrap_parens`), now buckets (TPC-DS Q05's LEFT JOIN: 30 s -> 0.26 s).

### TPC-DS round 3 additions (2026-12-12)

- **Window functions** (`expand_window_functions`, run before
  `expand_group_by_rollup`): each `<func>(...) OVER (...)` in the select list
  is cut out; its argument, PARTITION BY expressions and ORDER BY keys become
  hidden columns of an inner statement (`__W<i>_A`, `_P<k>`, `_O<k>`;
  aggregates left in the item become `__A<k>`, GROUPING() calls in the outer
  ORDER BY `__G<k>`, ORDER BY columns the select list lacks `__K<k>`). The
  inner statement (FROM through HAVING) runs once into a relation; one pass
  per window sorts row positions by partition then order keys (the shared
  ORDER BY comparator) and writes the column: RANK, DENSE_RANK, ROW_NUMBER,
  SUM / AVG / MIN / MAX / COUNT over the whole partition (no ORDER BY), through
  the current row's peers (default frame) or through the current row (`ROWS
  BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW`). The outer statement selects
  the visible items from the relation with the original ORDER BY and LIMIT.
  LAG / LEAD / NTILE, other frames and named windows are refused by name.
- **RIGHT / FULL JOIN over a relation**: a single RIGHT or FULL stage runs in
  the lean multi-join executor (`run_lean_stages` keeps unmatched right rows
  with an absent left side); both sides are optional, so neither is pushed
  down. Longer chains and comma items still refuse RIGHT / FULL.
- **A relation holds values**: `register_relation` turns produced-absent
  cells (an outer-join miss, printed `<UNMATCHED>` by the join itself) into SQL
  NULL.
- **Small items**: `squeeze_qualifier_spaces` (`v1. cc_name`, Q57);
  ORDER BY a position routes to the expression projection (Q74);
  `unwrap_setop_operands` drops parentheses around plain SELECT operands of a
  set operation used as a derived table (Q87); `fold_factor_into_subquery`
  writes `n * (SELECT agg ...)` as `(SELECT n * agg ...)` (Q06, Q44); CASE is
  an ORDER BY expression key; an aggregate over an empty computed column does
  not refuse on type in the expression paths either (Q49).

### Set operations

`apply_set_operation` (`:4383`). INTERSECT binds tighter than UNION and EXCEPT
(`:6288`). Operands need equal column counts and compatible column families.
ORDER BY or LIMIT on a set expression is refused (`:6273`; measured).

Since the speed round (2026-12-12) UNION, INTERSECT, EXCEPT and
`distinct_rows` (SELECT DISTINCT) keep a hash set of `tuple_row_key` strings
instead of comparing each row with every earlier row. The key is equal
exactly when `tuple_value_equal` is: cell kinds must match, a NULL kind keys
by kind, a trimmed numeric literal keys by its parsed double (1, 1.0 and 1.00
agree), anything else by its trimmed text. First-seen order is kept, so the
rows and their order are what the old pairwise walk returned. Q14's INTERSECT
(16,848 x 10,445 rows) went from about 176 million row comparisons to one
hash lookup per row.

GROUP BY ROLLUP (`expand_group_by_rollup`) also runs its source once since
the speed round: `scan_rollup_refs` collects the column references in the
select items, GROUP BY and ROLLUP columns, HAVING and GROUPING() arguments;
the statement `SELECT <refs> AS __RS_<field> ... FROM ... WHERE ...` runs
once into a relation `__RSRC<n>`, and every level groups that relation. A
field name used under two qualifiers becomes `__RS_<q>__<field>`. It falls
back to one full run per level (and says so) for a subquery or OVER in those
texts, a `*` item, an unqualified name that two qualifiers also use, or an
unlabeled expression whose printed name the rename would change.

### Subqueries

`materialize_subquery` (`:2082`), `evaluate_sql_predicate` (`:2200`). Scalar,
IN, NOT IN, EXISTS and NOT EXISTS, correlated or not. An uncorrelated subquery
is evaluated once and IN probes a hash set (`:2309`); a correlated one reports
its evaluation count.

**Subqueries over a joined outer query** (TPC-H gaps round B, 2026-12-11).
`execute_join_subquery_where` splits the WHERE at top-level AND: the plain
conditions run in the join as before, and the subquery conditions are decided
per joined row by `evaluate_sql_predicate` (a top-level OR keeps the whole
WHERE for that pass). An uncorrelated `col [NOT] IN (SELECT ...)` whose answer
is numeric, NULL-free and at most 256 values runs once and becomes a literal
list among the plain conditions, so it filters a table before the join. A
correlated scalar aggregate (`build_aggregate_plan`) correlated only by
`<inner column> = <outer column>` terms runs once, grouped by the inner
columns, and each outer row looks its value up; a missing group is NULL, or 0
for COUNT. IN is three-valued: no match against an answer holding NULL is
UNKNOWN, so NOT IN is too. Spec SQLSEL_JOIN_SUBQUERY.

**Uncorrelated subqueries become literals** (re-profile round, 2026-12-11).
`literalize_uncorrelated_subqueries` runs in `execute_select_term` right
after `rewrite_comma_joins`, so it applies to single-table, joined and
WITH-body statements alike. It looks only at top-level AND terms of the
WHERE, and leaves the WHERE alone when it has a top-level OR. A term is
rewritten only when its subquery is uncorrelated (names no outer alias) and
is not EXISTS, ANY, ALL or SOME:

- `col [NOT] IN (SELECT ...)`, the whole term, with an answer of the
  column's own kind (number, character or date) and at most 1024 values,
  becomes `col [NOT] IN (v1, v2, ...)`. NULL values are dropped for IN. An
  empty answer becomes `1 = 0` (IN) or `1 = 1` (NOT IN). NOT IN against an
  answer holding NULL becomes `1 = 0`, because SQL makes it UNKNOWN for
  every row. In a join the literal list is a plain condition, so it filters
  its table before the join (TPC-DS Q58, Q83).
- A scalar `(SELECT ...)` with one row and one column, compared with a
  column of the same kind or used inside arithmetic (numeric answers only),
  is replaced by its value. No row means NULL: a plain comparison against
  NULL keeps no row, so the term becomes `1 = 0`; a term with IS, COALESCE,
  NVL, IFNULL or CASE is left to the general path. More than one row is
  refused with the usual message.

Each rewrite prints one line (`IN subquery run once -- N value(s), filtered
before the join.`, `... written into the WHERE as a list.`, `scalar subquery
run once -- <value>, written into the WHERE.`). Known cost: a subquery the
pass inspects but does not rewrite (wrong kind, too many values) is run
again by the general path. Spec SQLSEL_SUBQUERY_FILTER.

**Hashed numeric IN lists.** The expression parser (`src/cli/expr`) marks an
`InList` whose operand is a field and whose items are all numbers or dates
(`numeric_set`) and keeps the values in a hash set, so each row costs one
lookup instead of a walk of the list; anything else keeps the walk. The
three-valued rules are unchanged (the hash answers only a definite match).

**Cached splits.** `SubqueryRuntime` keeps each WHERE's top-level split
(`bool_splits`) and each compiled plain leaf (`plain_programs`), so a
predicate holding a subquery is split and compiled once per statement, not
once per row (about 20% of TPC-H Q04 under callgrind).

**Derived tables and WITH names** (TPC-H gaps round C, 2026-12-11).
`materialize_with_clause` (from `try_execute_select` and
`execute_select_term`) registers each non-recursive `WITH name [(columns)] AS
(...)` in order, and `materialize_derived_tables` registers each depth-0
`(SELECT ...) [AS] alias [(columns)]` after FROM, JOIN or a comma, then
rewrites the text to `__DT<n> AS alias`; since TPC-DS round 1 each runs when
first read (below). Both go through `register_relation`
into `QueryExecution::relations` (a `QueryResult` kept in memory, columns
unqualified; a computed numeric column takes the decimals its values show).
A WITH scope (`RelationScope`) restores the earlier names when it ends.
`execute_relation_select` serves a single relation in FROM; in a join,
`TableRef::relation` makes `join_source_columns` and `materialize_lean_source`
read the relation's rows, the read fence covers only stored tables, and a
two-table join holding a relation goes through `execute_multi_join` (RIGHT and
FULL refused there). LATERAL and WITH RECURSIVE are refused. The same round
made `project_query_expressions` read `alias.field` over one table, and the
two-table join buckets on the equality conjunct of an `ON a = b AND ...`.
Spec SQLSEL_DERIVED.

**Comma joins and the early structural check** (TPC-DS gaps round 1,
2026-12-11, owner card "Structural check, 2-round tag"). WITH names and
derived tables are now registered as `QueryExecution::pending_relations`
and run by `materialize_pending_relation` the first time `relation(name)`
is asked for (self-reference refused). In `execute_select_term`,
`drop_outer_noise_word` turns `LEFT/RIGHT/FULL OUTER JOIN` into the short
form, then `statement_shape_ok` refuses, before any relation runs, a WHERE
that `compile_where` cannot parse (no subquery in it; same message as
later) and `GROUP BY ROLLUP / CUBE / GROUPING SETS`. Then
`rewrite_comma_joins` turns `FROM a, b, ...` into INNER JOINs: it splits
the FROM items (`split_csv`; an item holding JOIN goes through
`parse_multi_join_clause(..., 1)`), reads each table's field names
(a relation is materialized for this), takes WHERE top-level AND terms
`bare = bare` between two items as edges, orders items plain-first and
greedily by edge, and writes `INNER JOIN item ON <qualified edges>` or
`ON 1 = 1` (a cross product, reported with its row combinations). The WHERE
is left untouched, so the existing pushdown and pooled multi-table terms
still apply and the full WHERE decides every row. Spec SQLSEL_COMMA_JOIN.
Known cost: a refusal that needs a WITH result's columns (TPC-DS Q78,
Q64, Q71) still runs the body first.

**One text-equality rule** (2026-12-16 PT, owner card "Follow SET CASE
everywhere", found while hardening comma joins after Codex's review). Every
SQLSEL equality compares text trimmed and, unless SET CASE ON, case-folded,
as `Cmp::eval` in WHERE always did (the ODBC core folds always). Before,
`value_equal` (two-table JOIN ON, GROUP BY, DISTINCT, set operations, the
correlated IN walk) and the hash keys built for it (`join_scan_keys`,
`tuple_row_key`, `in_probe_key`) compared exactly, so the same `ON a.K =
b.K` kept 'abc' = 'ABC' with three tables and dropped it with two. They now
go through `sql_text_folds` / `sql_text_key`. Ordering (`value_less`) is
unchanged. An unqualified name two joined columns share is refused as
ambiguous (`CiIndex::ambiguous`) instead of "unknown field". Spec
SQLSEL_COMMA_EDGES; SQLSEL_JOIN_EDGES runs its exact-case arms (JE4) under
SET CASE ON.

**Seek or hash** (re-profile round, 2026-12-11). In the two-table
`execute_join`, the CDX seek per outer row (`index_candidate`) is dropped
when the inner side has pushed-down filters (`right_filters`) and the outer
side has more rows than the inner side: filtering the inner side once and
hashing it beats one seek per outer row (TPC-H Q17, 0.41 -> 0.04 s, cloud).

**Subquery predicates combined with other conditions** (OI-078, revised
2026-12-11). A single-table WHERE holding a subquery is split by
`split_top_level_bool` at top-level OR, then at top-level AND, outside quotes
and parentheses; the AND of a BETWEEN is not a split point. Each leaf is one
subquery predicate (`evaluate_single_subquery_predicate`) or a plain
condition, and the leaves are combined with SQL three-valued logic, plain
leaves first so a false plain leaf skips the subquery. A parenthesized group
and `NOT ( ... )` recurse. A subquery inside HAVING is still a gap.

**Hash semi-join** (revised 2026-12-11). A correlated subquery is planned once
per statement (`CorrelatedPlan` in `SubqueryRuntime`, keyed by the subquery's
text): the inner table is read once and its WHERE compiled once. When that
WHERE has an `inner.col = outer.col` AND term, the inner rows are bucketed by
that column (each value filed under its text key and its number key; L fields
are not bucketed), so each outer row tests only its bucket. The full inner
WHERE still re-checks every candidate, and the correlated evaluation count is
still reported per outer row. Measured on Grimwood: TPC-H-derived Q04 from
898.7 s to 1.0 s; the pseudo-SAP Q06 shape from 47 s to under 1.4 s for its
whole oracle.

## 4. Writes and transactions

### The DML context

Every write runs inside a `DmlContext`: the CLI uses a default one; the ODBC
driver creates its own per connection (`create_dml_context`), with its own
table resolver, buffers, journals and transaction. `DmlContextScope` makes one
current for the length of a call.

### INSERT, UPDATE, DELETE

`execute_insert_statement` (`:5917`), `execute_update_statement` (`:6056`),
`execute_delete_statement` (`:6187`). Rows are staged through the typed
TableBuffer and the TBJ2 write-ahead journal (`stage_dml_rows` `:5731`).

- INSERT needs an explicit field list; several VALUES groups are allowed.
- UPDATE and DELETE without WHERE refuse (`:6079`, `:6196`; DELETE measured).
- DELETE is logical; it does not PACK.
- A declared PRIMARY key cannot be written; keys are minted at append.
- A value is validated against the field's type and constraints before
  anything is staged, so a statement refused on a later column leaves nothing.

### Transactions

`BEGIN` requires SQL mode (`:6366`) so a native COMMIT cannot bypass SQLsel's
state. Each table the transaction writes enlists (`enlist_sql_transaction`
`:4924`) with its own buffer and journal; `commit_sql_transaction` (`:5014`)
hands them all to `cli::commit::commit_group` (`:5094`), where ONE group-log
row decides every member (AIF-160). A crash before that row leaves none
applied. `rollback_sql_transaction` (`:4888`) discards the staged work.

Outside an explicit transaction each DML statement autocommits for its one
table. A refused autocommit commit HOLDS its work and refuses new DML until
the user ends it (`:4523` onward).

### What a SELECT sees inside a transaction (WM-5)

A table this transaction has written is read whole with its staged rows folded
in (`table_has_staged_changes` `:3710`, `overlay_staged_rows` `:5784`), and
WHERE, ORDER BY, LIMIT, DISTINCT and COUNT(*) run over those rows. A table with
nothing staged takes the file scan. Two-table joins over staged rows route
through the multi-join executor, so RIGHT and FULL over staged rows refuse
(`:1313-1317`; per source, not measured here). Measured: `SQLSEL_DML` stages an
UPDATE, an INSERT and a DELETE, then SELECTs, and grades that row set against
the same transaction run inside SQLite (its `S2` and `O2` blocks,
`regression_SQLSEL_DML.console.txt`). Introduced by `bd7316d4b` (owner option
D3-1).

### Diagnostics and SQLSTATEs

Every refusal is a `Diagnostic` with a `DiagnosticCode`, mapped to a SQLSTATE in
`include/sqlsel/select_context.hpp:36-54`:

| Code | SQLSTATE | Code | SQLSTATE |
| --- | --- | --- | --- |
| Information | 01000 | ConstraintViolation | 23000 |
| Syntax | 42000 | StringTruncation | 22001 |
| UnknownTable | 42S02 | TransactionState | 25000 |
| UnknownColumn | 42S22 | NumericOutOfRange | 22003 |
| Unsupported | 0A000 | InvalidCharacterValue | 22018 |
| LockConflict | 40001 | InvalidDatetimeFormat | 22007 |
| AccessDenied | HY000 | Evaluation | 22000 |
| Internal and anything else | HY000 | | |

The CLI prints the text as a `SQLSEL:` line. The structured result reaches
stderr only when `X64BASE_SQLSEL_RESULT_TRACE` is set (`:6422`), which is what
the WM-2 seam ctest grades.

## 5. NULL and type rules

- **A blank is a value, never NULL.** Measured: `WHERE MAJOR IS NULL` keeps no
  rows of the student sample.
- **Outer-join absence is `ProducedAbsent`**, printed `<UNMATCHED>`. It
  satisfies `IS NULL`, and `= NULL` is UNKNOWN. Measured on a LEFT JOIN whose
  key never matches: `IS NULL` keeps every left-extended row, `= NULL` keeps
  none.
- **WHERE keeps only TRUE**; FALSE and UNKNOWN both drop the row
  (`evaluate_tuple_predicate` `:695`, `:712`).
- **Stored NULL** exists only in a field declared NULL at CREATE (AIF-169
  P1/P3a/P3b). Writing NULL into any other field refuses, naming it
  (`store_null_into` `:5206`).
- **ORDER BY ... NULLS FIRST | NULLS LAST** (`parse_order_modifiers` `:351`,
  `sql_order_before` `:327`); measured, the sort report names the choice.
- **Dates and datetimes on write**: an ISO date is converted to `YYYYMMDD`
  (`iso_date_to_dtos` `:5226`) and then validated like any other; an ISO
  datetime with a zone is converted to UTC (`iso_datetime_to_stamp` `:5286`),
  and a non-zero fractional second is refused rather than dropped.
- **Memo writes** (WM-10, per source): text into an x64 `M(8)` memo is written
  copy-on-write; token memos (`M(16)`), engine containers and non-x64 memos
  refuse `0A000` (`memo_field_writable` `:5413`).

## 6. Index use

Narrow, and stated rather than implied. Revised 2026-12-14 to the code at
`112ef0920`; functions are cited by name.

- **Single-table WHERE seek** (`plan_where_seek`, `materialize_where_source`,
  `report_where_seek`). SELECT (file scan and staged paths, aggregates
  included), UPDATE and DELETE read candidates from a tag when a top-level AND
  term of the WHERE qualifies. The field must have its own single-field tag of
  the same name in an attached, self-maintaining CDX/LMDB index (`isCdx` and
  `maintainsIncrementally`). What seeks:
  - **numeric** (N, F, I, B, Y): `field = number` (PR 50, `f75f1da7a`; the
    literal 0 is not seeked: a blank cell reads 0 but is not filed under the 0
    key), and `field > / >= / < / <= number`, one or two bounds per field, the
    number on either side, as one inclusive tag scan (PR 56, `50ca108fc`). A
    range holding 0 is not seeked, nor one whose candidates pass max(1000, a
    quarter of the table);
  - **character** (C): `field = 'text'` when the text does not look like a
    number; the key is trimmed, upper-cased and padded to the field length
    (PR 99, `59dd2bf53`). A tag holding keys that start with a space or a
    control character is probed first and, when such a key exists, the term
    is scanned instead, because the trim-both comparison cannot be honoured by
    a seek;
  - **IN lists**: `field IN (literal, ...)` on a numeric field (values above 0)
    or a C field, up to 1000 items; NOT IN is not seeked (PR 99);
  - **dates** (D): `field = date` and `>`, `>=`, `<`, `<=` ranges; the blank
    key is the low bound, so `<` keeps blank dates as the scan does (PR 99);
  - the candidate lists of several terms are **intersected** and read in
    record order (PR 56);
  - the FULL WHERE still decides every row, and inside a transaction the
    staged rows are added to the candidates;
  - not seeked: OR, NOT IN, a negative literal (it parses as unary minus), a
    number-looking C literal, T fields, composite (multi-field) tags;
  - in the CLI the seek runs only under `SET INDEXTXN ON`, because with it OFF
    a COMMIT leaves the tags unmaintained. ON is the default since PR 51
    (`default_index_txn_enabled` in `include/cli/settings.hpp`;
    `DOTTALK_INDEX_TXN=0` opts out). The ODBC driver maintains every tag in its
    commit and has no such switch.

  Each seek prints its access path, for example
  `SQLSEL: WHERE access path -- CDX seek (tag=GRP, key=2; tag=AMT, range=>9, candidates=3).`
  Anything else keeps the full scan. Measured: TPC-C-derived W=1 on Grimwood
  went from 2.8 to 58.8 new orders per minute with the single-field seek.
- **ORDER BY index ride** (PR 36, `018476afd`). With `SET ORDER TO TAG
  <field>` active on an N/F/I/B/Y/D field, a single-table `ORDER BY <field>
  [DESC] LIMIT n` with the default NULL placement walks the tag (backward for
  DESC) instead of sorting, stops at n matches, and reports the ride
  (`index ride on tag ...`). A C tag is never ridden (its keys are
  upper-cased), nor a NULLS override, DISTINCT, a subquery, staged rows or a
  parallel scan. Every other ORDER BY materializes and sorts; with LIMIT only
  the first n positions are sorted (Top-N).
- **The two-table JOIN inner side** is probed with `seek()` when its ON field
  is the ACTIVE tag of an attached CDX index (`:1483-1494`); every landed row
  is re-verified against the ON comparison, and a probe that cannot serve an
  outer row falls back to scanning for that row (the "hybrid" report). The
  comment at `:1228-1229` says CDX/LMDB; the gate is `isCdx()` only, still so
  at `112ef0920`. OI-064. Without a probe the inner side is read once (its own
  WHERE terms applied first) and the scan is offered only the ON-key hash
  bucket (PR 15, `be8b1b297`).
- **Join chains of three or more** run without index probes, but not as a
  plain nested loop any more (PR 40, `ed8905514`): every top-level `a = b`
  term between the joined side and the new table is a composite hash-bucket
  key; the leading INNER stages are ordered by filtered size and the output is
  sorted back to FROM order; WHERE terms are pushed down to each source not on
  an optional side; sources keep only the fields the statement names.
- **Join source read by key** (PR 102, `a7657cef5`; `read_source_by_keys`).
  In a chain, a stored table of 2,000 rows or more tied by an INNER equality
  (a top-level WHERE AND term, or the ON of an INNER stage when no stage is
  RIGHT or FULL) to a source read before it is read through its own
  single-field CDX/LMDB tag when the fewest distinct non-NULL keys over such
  ties is at most 1,000 and at most a quarter of its rows. Each key is sought,
  record numbers are read in ascending order, and the full ON and WHERE still
  decide every joined row. Not used for the optional side of an outer join, a
  number-looking C key, a C tag holding a leading-space key, staged changes,
  `SET INDEXTXN OFF` or a relation source. Reported as `join source read by
  key`.
- **Correlated subqueries** are read once and hashed on every top-level
  `inner = outer` AND term (up to four parts); EXISTS and NOT EXISTS stop at
  the first match (PR 55, then PR 101 `e34efff41`).
- **Parallel scan** (AIF-168, `61a1f85d4`): under `SET PARALLEL`, a
  single-table read of 2,000 rows or more is split over private work areas and
  merged; it declines (and says so) for subquery predicates and memo rows.
- **An index-NONE build** (`DOTTALK_INDEX_MODE NONE`) compiles the probe out
  (`DOTTALK_HAS_XINDEX`), so every join scans.

The paths are pinned by specs (section 10): `SQLSEL_WHERE_SEEK`,
`SQLSEL_RANGE_SEEK`, `SQLSEL_TEXT_SEEK`, `SQLSEL_ORDERBY`,
`SQLSEL_JOIN_KEYREAD`, `SQLSEL_SEMI_ANTI`, `SQLSEL_PARALLEL`, and for the
CDX probe `SQLSEL_INNER_JOIN`, `SQLSEL_LEFT_JOIN` and `SQLSEL_JOIN_FAMILY`.
The dev-42 transcript's joins ran nested-loop (no active tag on the inner
table).

## 7. The CLI and SQL mode

- `SQLSEL` is registered in `src/cli/shell_commands.cpp:460` and handled by
  `cmd_SQL_SELECT` (`src/cli/cmd_sql_select.cpp:160`): `SQLSEL USAGE` prints the
  grammar before any open-table check; anything else goes to
  `try_execute_statement`.
- `SET MODE NATIVE | SQL | OTHER` (`src/cli/cmd_set.cpp:734-736`) sets a
  process-wide mode (`src/sqlsel/mode.cpp`). In SQL mode a bare `SELECT`
  routes to SQLSEL, REL and SET RELATION are blocked, relation auto-refresh is
  off (`src/cli/set_relations.cpp:922`), and native expression fallback is
  refused (`src/cli/shell_api.cpp:315`, `:348`, `:398-400`). `SQLSEL` itself
  works in every mode.
- A SELECT restores the current area and every source record pointer
  (`keep_current_area` `:3681`). Measured: `RECNO()` is the same before and
  after the transcript's statements.
- SQLsel never reads `SET FILTER` or `SET RELATION`.

## 8. The ODBC seam

The driver calls `execute_select` with a `SelectContext` (its own table
resolver and field decoder, its own lock owner) and `execute_dml_statement`
with its own `DmlContext`. Nothing is printed; results and diagnostics come
back as structures. The driver side is DEV-37
(`docs/manuals/developer/dev/dev-37-odbc-driver.md`); the seam's history and
rulings are in `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md`,
re-anchored to `13cde100c` by this chapter's commit.

## 9. Supported and refused surface

| Area | Supported | Refused, with a message | Not implemented |
| --- | --- | --- | --- |
| Statements | SELECT (keyword optional), INSERT, UPDATE, DELETE, BEGIN [TRANSACTION], COMMIT, ROLLBACK | BEGIN outside SQL mode | DDL, `INSERT ... SELECT`, parameter markers |
| Select list | `*` and `alias.*` (alone or beside other items), columns, `t.col`, typed expressions with `AS` (also `AS "quoted"`), DISTINCT, uncorrelated scalar subqueries (run once) | | |
| FROM | one open table, alias; joins below | a table not OPEN | `workspace.table` |
| Quoted names | `"X"` as a table, alias, qualifier or column; a word that is no column is text beside a column (`sqlsel_quoted_names.hpp`, 2026-12-24) | a word that is no column with only constants beside it, or alone as an item | names with spaces, names that differ only in case |
| Joins | two-table INNER/LEFT/RIGHT/FULL/CROSS (also over a derived table or WITH name); INNER/LEFT/CROSS chains; comma joins; composite ON | RIGHT/FULL in a longer chain or a comma item; RIGHT/FULL over staged rows | |
| WHERE | three-valued; IS [NOT] NULL, CASE, COALESCE/NVL/IFNULL, LIKE, BETWEEN, INLIST, CAST (DATE, DECIMAL, integer, floating and text types), SUBSTRING and the xBase function library | CAST to any other type | |
| Grouping | GROUP BY, HAVING, COUNT/SUM/AVG/MIN/MAX/STDDEV_SAMP/VAR_SAMP over a column or expression; GROUP BY ROLLUP with GROUPING() | `SUM(*)` and the like; unsupported aggregates; CUBE; GROUPING SETS | |
| Windows | RANK, DENSE_RANK, ROW_NUMBER, SUM/AVG/MIN/MAX/COUNT OVER ([PARTITION BY] [ORDER BY]), default frame or ROWS UNBOUNDED PRECEDING to CURRENT ROW; over GROUP BY and ROLLUP | LAG/LEAD/NTILE and other functions; other frames; a window in WHERE | named WINDOW clauses |
| Ordering | ORDER BY multi-key, ASC/DESC, NULLS FIRST/LAST; LIMIT | ORDER BY or LIMIT on a set expression | OFFSET, TOP |
| Sets | UNION [ALL], INTERSECT, EXCEPT | INTERSECT ALL; mismatched operands | |
| Subqueries | scalar, IN, NOT IN, EXISTS, NOT EXISTS, correlated or not, over one table or a join; correlated aggregates by grouped lookup | an aggregate correlated by anything but `<inner> = <outer>` | |
| Writes | as section 4 | UPDATE/DELETE without WHERE; NULL into a non-NULL field; PRIMARY key writes; memos other than x64 `M(8)` | |
| Planning | reported access paths; single-table WHERE seek on single-field tags: numeric `=` and ranges, C `=`, IN lists, D `=` and ranges, several terms intersected; ORDER BY tag ride with LIMIT; hash-bucket joins, planned INNER join order and join sources read by key; parallel single-table scan (`SET PARALLEL`) | | EXPLAIN, cost-based planning, composite (multi-field) tags, OR and NOT IN seeks, T field seeks |

## 10. Testing and evidence

**Registered specs.** Every SQLsel script in `dottalkpp/data/scripts/sqlsel_*`
is registered in `kRegressionSpecs` (`src/cli/cmd_regression.cpp`), plus
`SQLMODE_SMOKE` for mode routing. Most compare marked SQLsel row sets against
an in-run SQLite oracle over identical data and pin the access-path, fence,
cursor and refusal lines. `SQLSEL_CASCADE` (AIF-169) compares SQLsel against
SQLite over the shipped Cascade ERP bundle, both sides selecting from the same
sealed data. `REGRESSION SQLCONTEXT` runs the context API in-process on two
throwaway roots.

**Index use and subqueries** (revised 2026-12-11). `SQLSEL_WHERE_SEEK` (14
row sets, 17 seek lines pinned), `SQLSEL_RANGE_SEEK` (15 row sets, 16 seek
lines), `SQLSEL_ORDERBY` (15 row sets, the ride lines) and
`SQLSEL_SUBQUERY_BOOL` (11 row sets, OI-078 and the semi-join) are all
explicit-run, compared in order against an in-run SQLite oracle, and need an
LMDB build. `INDEX_TXN` checks that COMMIT keeps the tags current. Since
2026-12-12/13: `SQLSEL_TEXT_SEEK` (17 pairs, 15 seeks: C `=`, IN lists, D),
`SQLSEL_SEMI_ANTI` (11 statements over NULL-able keys: the hashed correlated
EXISTS / NOT EXISTS) and `SQLSEL_JOIN_KEYREAD` (11 row sets; every
read-by-key and read-by-WHERE-seek line pinned), all explicit-run against
SQLite.

**Long numbers** (2026-12-22, DQ-0250 step 1). A double tells numbers apart
only up to 15 significant digits, so number text is compared in two steps: the
doubles first, and only when they tie the digits themselves
(`include/cli/expr/exact_number.hpp`, unit test `dottalkpp_exact_number_test`).
Different doubles never order two decimals wrongly, so the second step runs
only on a tie of longer numbers. Text printed from a double (`B` fields, SUM,
AVG, computed columns) is marked approximate and keeps the double comparison.
Hash-join buckets still use the double, because the exact test follows.
`SQLSEL_LONG_DIGITS` (31 row sets against SQLite, plus three COUNT FOR
counts and two column copy counts) is explicit-run.

**Exact decimals** (2026-12-22, DQ-0235 steps 1 to 4; plan and rules in
`docs/maintenance/X64BASE_EXACT_DECIMAL_PLAN_V1.md`). `exact_number()` in
`src/cli/expr/eval.cpp` gives an expression's exact value, or false when it only
has a double: numbers as written, N, Y and I fields, `ROUND`, and `+ - *`, CASE
and COALESCE over those. `Arith::evalNumber` and `evalString` ask it first and
fall back to the old double arithmetic, so a comparison still orders doubles and
looks at the digits only on a tie. The number itself is
`include/cli/expr/exact_decimal.hpp`: up to 38 digits as two 64-bit halves (MSVC
has no 128-bit integer) and a scale; past 38 it throws `ExactOverflow`, which
refuses the statement. The parser's folded constants keep their digits.
`TupleColumn::exact_digits` marks a computed column whose text is the value.
Aggregates: `column_sums_exactly()` says whether a column's cells are digits
(N, Y, I, or `exact_digits`). SUM and AVG then add with `exact_add`, by group and
in windows, and `exact_average` divides the total once; `PreparedNumeric` works
an exact argument out in digits. The column copy holds doubles, so
`whole_at_scale` turns each back into the whole number at the field's scale and
checks it; past 15 digits the statement goes to the rows.
`BatchNumeric::compute_exact` runs a block in 64-bit whole numbers while the
block's largest values say they fit, else row by row in `ExactDecimal`.
**The commands** (step 4) have their own evaluator, `eval_rhs` in
`src/cli/expr/rhs_eval.cpp`, behind `?`, CALC, CALCWRITE, REPLACE and MULTIREP.
Its `ScalarValue` carries the `ExactDecimal` beside the double, `EvalValue::digits`
and `xexpr::Value::exact_digits()` hand the text on, and each command prints or
stores that text when there is one. `is_exact_overflow` marks the 38-digit
refusal, which no command may swallow. A memory variable holds a double, so a
value read back from one is floating. `src/cli/cmd_aggs.cpp` adds whole numbers
at the field's scale (`ExactTotal`), and an `ExactDecimal` for a row that does
not fit. Unit test
`dottalkpp_exact_decimal_test` (cases answered by Python's decimal module), spec
`SQLSEL_EXACT_DECIMAL` (23 row sets against SQLite working in whole cents, three
COUNT FOR counts, twelve refusals, one answer from the column copy, and 25 command
lines worked out by hand), explicit-run.

**Joins over relations** (2026-12-11). `SQLSEL_DERIVED` (14 row sets) and
`SQLSEL_COMMA_JOIN` (12 row sets, an intentional cross product, a WHERE
refused before its WITH body runs) are explicit-run in the same style.
`SQLSEL_COMMA_EDGES` (16 row sets, 2026-12-16) pins one text equality
written four ways (comma, two-table INNER JOIN, a WHERE no join can use, a
three-table chain) giving the same rows under SET CASE OFF and ON, GROUP BY
and DISTINCT folding case, NULL and duplicate keys, an empty table, a
self-join, a composite key, an OR kept as a filter, `*` and `alias.*`, and
two refusals (ambiguous column, duplicate alias).
`SQLSEL_SUBQUERY_FILTER` (16 row sets, 2026-12-11) pins the literal
rewrite: IN and NOT IN with numbers, text, dates, empty answers and NULLs,
scalar values in comparisons and arithmetic, the NULL scalar, a correlated
subquery left alone, and two refusals. `SQLSEL_DS_ROUND2` (16 row sets,
2026-12-11) pins CAST, SUBSTRING, quoted aliases, `*` beside items, ROLLUP
(all levels, a fixed column, GROUPING), ORDER BY by alias and by an unselected
column, NULL AS col, select-list scalar subqueries, EXISTS over a comma join,
STDDEV_SAMP and an unqualified parenthesized LEFT JOIN ON; three refusals
(CUBE, GROUPING SETS, CAST AS BLOB). `SQLSEL_WINDOW` (16 row sets,
2026-12-12) pins the window functions, FULL JOIN of two WITH results and the
round 3 small items; three refusals (LAG, a sliding frame, a window in WHERE).
`SQLSEL_SET_HASH` (14 row sets, 2026-12-12) pins the hashed set operations
and DISTINCT (1.50 vs 1.5, different field widths, NULLs) and the run-once
ROLLUP source (join, self-join with shared column names, HAVING, GROUPING in
ORDER BY) plus its per-level fallback. `SQLSEL_QUALIFIER` (6 row sets,
2026-12-12) pins name resolution over one table: a qualifier is the table's
alias or its own name and nothing else. `resolve_result_column` reads
`alias.field` as `field` in an unqualified single-table source only when
the caller passes that table (`const TableRef*`) and `qualifier_matches`
accepts the qualifier; the aggregate path passes its FROM item, expression
projection passes its single table, and qualified names inside a projection
expression are bound before any row is evaluated. Ten refusals, one per path
(the ODBC probe `select.alias-qualified-wrong-table` is arm R02).
`EXPR_UNKNOWN_NAME` (2 row sets, 2026-12-12) pins unknown-name refusals.
The shared evaluator's `value_as_number` got "no number" both for a blank
field and for a missing name, and arithmetic read both as 0; it now asks
`row_knows_name` (the row view's own `get_field_type`, then `get_field_str`)
on that path only and throws `unknown field`. SQLSEL also binds every name
of a projection, an aggregate argument, a single-table WHERE and a derived-table
WHERE once against a blank row of the source layout (`unknown_name_in_layout`
over `first_unknown_name`), so an empty table refuses; joins, subquery WHERE,
HAVING and DML refuse per row. Native COUNT/DELETE/RECALL (scan selector),
LOCATE/CONTINUE, LIST and the SUM family check once before the scan. Fifteen
refusals and five exact native counterweights.

**ctests.** `dottalkpp_sqlsel_statement_result_seam_test` (WM-2: kinds,
affected counts and SQLSTATEs from the real CLI) and `odbc_standalone_sqlsel`
(the core with no shell).

**Measured for this chapter** (all PASS):

| Evidence | What |
| --- | --- |
| `regression_SQLMODE_SMOKE`, `regression_SQLSEL_*` | every registered spec, one console file each |
| `regression_SQLCONTEXT` | the context API |
| `ctest_sqlsel_statement_result_seam` | run by hand with WORK in `%TEMP%` |
| `ctest_odbc_standalone_sqlsel` | `build/odbc-check` exe |
| `select_transcript` | filter + ORDER BY + LIMIT, COUNT(*), INNER JOIN, GROUP BY with AVG, produced absence vs NULL, blank vs NULL, SUM over an expression, NULLS LAST, three refusals, cursor restored |
| `exe_currency`, `exe_banner_and_paths` | which exe, and that it is current for the core |

The Cascade capture has the fictional ERP data's person-name columns replaced
by `<NAME>`; its header says so.

## 11. Known gaps

1. **Index use is still narrow** (section 6; OI-063, narrowed 2026-12-14):
   single-field tags only. Composite (multi-field) tags, OR, NOT IN, T fields,
   negative literals and number-looking C literals keep the scan; ORDER BY
   rides a tag only with LIMIT and only on a non-C field; there is no cost
   model, so a seek is taken by fixed rules (the candidate caps above), not by
   estimate.
2. **The join probe is CDX-only** despite its comment (OI-064).
3. **Stale comments in the engine**, one of which reaches readers: the
   `@dottalk.usage` notes in `src/cli/cmd_sql_select.cpp:56-57` still say a
   SELECT in a transaction is a committed view, and that text feeds HELP and the
   generated command-reference page (OI-065). Others: `:14` and `:262-263`
   ("bare column names only"), the unreachable message at `:3610-3611`, the
   retired predicate path at `:3338` and `src/cli/sqlsel_statement.hpp:29`,
   TBJ1 at `sqlsel_statement.hpp:14`.
4. **Empty banner fields.** `owns:` is blank in `src/sqlsel/mode.cpp`,
   `sqlsel_statement.cpp`, `sqlsel_statement.hpp`, `cmd_sql_select.cpp` (and
   its `lane:`), `tuple_builder.cpp` and the `src/cli/expr/` files; `lane:` is
   blank in `include/sqlsel/tuple_types.hpp`.
5. **One transaction per process in the CLI.** The default DML context is a
   process singleton; only the ODBC driver creates per-connection contexts.
6. **Not measured here:** the CDX seek in a hand transcript, RIGHT/FULL over
   staged rows, the WM-10 memo writes, WSL, and an index-NONE build.
7. **The registry's prose lags.** Several `kRegressionSpecs` summaries still say
   "explicit-run pending mutation proof"; whether each is in the curated suite
   was not checked here.

## 12. Where to look

- `src/cli/sqlsel_statement.cpp` -- the engine; `print_statement_usage` is the
  grammar.
- `cmake/X64baseSqlselCore.cmake` -- what the core is.
- `include/sqlsel/` -- the carriers, contexts and SQLSTATE map.
- `src/cli/cmd_sql_select.cpp`, `src/sqlsel/mode.cpp`, `src/cli/shell_api.cpp`
  -- the CLI side.
- `docs/manuals/user/sqlsel.md` -- the user surface.
- `docs/maintenance/SQLSEL_PDLC_LANE_V1.md` -- the lane, its rulings and phases.
- `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md`, DEV-37 -- the ODBC
  seam.
- `docs/maintenance/AIF169_CASCADE_DIFFERENTIAL_LANE_V1.md` -- the Cascade oracle.
- `labtalk/registries/projects.yaml`, `project.x64base.sqlsel`.
- `coordination/OPEN_ITEMS.md` -- OI-062 (an x64 open creates a missing `.dtx`;
  why the evidence runs on a copy), OI-063, OI-064, OI-065.

## 13. Measuring

No count is stated above that cannot be re-measured. Run from the clone root in
64-bit PowerShell 7.

| Quantity | Command |
| --- | --- |
| Everything in the evidence folder | `pwsh -NoProfile -File docs/manuals/developer/evidence/dev-42/capture_dev42.ps1` |
| The core list | `Select-String cmake/X64baseSqlselCore.cmake -Pattern '^\s+src/'` |
| The registered SQLsel specs | `REGRESSION LIST` in the CLI, or `git grep -n 'sqlsel_.*\.dts' -- src/cli/cmd_regression.cpp` |
| One spec | `REGRESSION RUN SQLSEL_INNER_JOIN` (inside a throwaway root; see below) |
| The grammar | `SQLSEL USAGE` |
| The SQLSTATE map | `include/sqlsel/select_context.hpp`, `sqlstate()` |
| Is the exe current for the core | `git log -1 -- (cmake/X64baseSqlselCore.cmake list) src/cli/sqlsel_statement.cpp include/sqlsel` against the exe's banner commit; see `exe_currency.console.txt` |

**Rerunning safely.** The specs create SANDBOX fixtures, back up and restore the
workspace catalog, and `SQLSEL_CASCADE` opens its SQLite carrier read-write.
Run on the live data root, they write there. `capture_dev42.ps1` copies the
exe, its DLLs and the needed data into `%TEMP%\dev42_sqlsel_rt` and runs there;
the seam ctest is run with its WORK in `%TEMP%` for the same reason. The script
writes its console files beside itself and nowhere else in the tree.
