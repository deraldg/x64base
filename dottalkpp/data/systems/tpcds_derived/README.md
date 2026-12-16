# TPC-DS-derived benchmark bundle

The second of the four TPC-derived targets (H, then DS, then C, then E). DuckDB generates the data
with its `tpcds` extension (the TPC-DS dsdgen algorithm; DuckDB is MIT-licensed, DuckDB Foundation),
IMPORTSQL loads it into 24 x64 tables, and DuckDB answers the same 99 queries as the oracle and the
timing baseline.

Results from this bundle are "TPC-DS-derived". They are NOT TPC-DS benchmark results and are not
comparable to published TPC results, which require a TPC-audited run under the TPC EULA. TPC-DS is a
trademark of the Transaction Processing Performance Council. Column types and lengths follow the
TPC-DS DDL as shipped in DuckDB's tpcds extension. Neither the data nor the query texts are copied
into this tree: both come from DuckDB at run time.

Tool pin: DuckDB CLI 2.0.1 (LTS). The first run downloads the `tpcds` extension from extensions.duckdb.org.

## Run (Grimwood)

    pwsh -NoProfile -File D:\code\ccode\dottalkpp\data\systems\tpcds_derived\scripts\run_tpcds.ps1 -SF 0.01

Since R2 of the recipe book the script is a thin wrapper around `tools/recipes/run_recipe.py run
RCP.TPCDS.SF<X_Y>.*`: generate if needed, build the 24 tables with a STAGED engine copy (never
datarun), stop if any imported row count differs from what DuckDB wrote, run the oracle, record the
run in the ledger. `-Rebuild` rebuilds first. Report: `sf0_01/proofs/oracle_report.txt`.

DuckDB's dsdgen scales customer_demographics with the scale factor (19,208 rows at SF 0.01, not
the 1.9 million of the spec's fixed size), so SF 0.01 is 278,020 rows in all. The two largest
tables are time_dim (86,400) and date_dim (73,049), which do not shrink. Measured on Grimwood
2026-12-10: generate 6 s, build 172 s, oracle 296 s.

## How the oracle grades

The oracle is the TPC-H-derived bundle's (`../tpch_derived/scripts/tpch_bundle.py`), so grading,
options and the cores lines are the same: PASS (same rows as DuckDB), FAIL (wrong rows, or a refusal
from a query expected to run today; the only thing that fails the run) and GAP (refused, with the SQL
features the query needs). Rows are compared as multisets, dates as YYYYMMDD, numbers within a cent.
`--per-query`, `--engine`, `--engine-parallel` and `--duckdb-threads` work as described there.

What SQLSEL runs:

- A hand rewrite (`REWRITES` in `scripts/tpcds_bundle.py`) for each query that needs no SQL SQLSEL
  lacks. It keeps the meaning and changes only the spelling; the rules are listed above `REWRITES`.
- DuckDB's own text, one line, for every other query. SQLSEL refuses it, and the GAP line names what
  the query needs. A wrong answer is still a FAIL.

Timings are never pass/fail. Each one gets the four-question write-up: why is it slower, can it be
fixed, can it be improved, and why do other databases do better.

## Measured so far

Grimwood, 2026-12-10, real dsdgen data at SF 0.01, after the multi-key ORDER BY round: 21 of 99
pass plus the load check, 0 fail, 78 gaps (Q72 held). Nine of those passes return no rows on
either side (Q3, 19, 25, 29, 37, 82, 84, 85, 91): at SF 0.01 the spec's parameters select
nothing. They prove the query parses and runs and that the engine invents no rows, but not that
it computes the right ones, so the report labels them "PASS (empty)" and counts them apart.
Engine run 233 s against DuckDB 28 s (both include 100 starts; DuckDB's starts are separate
processes).

Cloud, 2026-12-10, small synthetic TPC-DS-shaped data (not dsdgen data; the cloud cannot download
DuckDB extensions), engine at Grimwood 234609633 plus the IMPORTSQL text-field fix: 10 of 99 pass
(Q7, 13, 15, 26, 37, 48, 82, 84, 91, 96), 0 fail, 89 gaps, plus the load check.

What the 89 gaps need, most common first (one query can need several):

- comma joins (`FROM a, b WHERE ...`), the spelling of 88 of the 99 texts (done in round 1,
  2026-12-11; see below)
- subqueries and derived tables
- WITH (CTE)
- UNION / INTERSECT / EXCEPT
- several ORDER BY keys in a query with GROUP BY (12 hand rewrites wait on this alone:
  Q3, 19, 25, 29, 40, 42, 43, 50, 52, 55, 72, 85). These read "maybe" in `REWRITES`, so they
  grade as rows once the multi-key ORDER BY round lands; Q72 was held (below)
- window functions, ROLLUP / GROUPING
- BETWEEN, IN lists, LIKE, CAST, date arithmetic

## Join speed round (2026-12-10, owner go)

Cloud, Grimwood's own dsdgen feeds at SF 0.01 (cloud numbers track Grimwood's closely: 13.4 s
before the round against Grimwood's 15.5 s). Answered queries, in-session query time only:

| | engine before | engine after | DuckDB (all cores / 1 thread) |
|---|---|---|---|
| TPC-DS answered | 13.4 s (22 queries) | 3.3 s (23 queries, Q72 now runs) | 0.17 / 0.14 s |
| Slowest | Q25 1.76, Q29 1.59, Q40 1.32 | Q72 0.38, Q25 0.30, Q29 0.28 | |

Correctness: 22 pass before, 23 after (Q72 added), 0 fail both times; 9 passes empty on both sides.

## TPC-DS gaps round 1 (2026-12-11, owner card "Structural check, 2-round tag")

Proposal and comments (Microsoft Copilot, Grok, Gemini, Claude):
`TPCDS_GAPS_ROUND1_PROPOSAL_V1.md` and `TPCDS_GAPS_ROUND1_COMMENTS_V1.md` in the project files.

- **Comma joins.** `FROM a, b, c WHERE ...` becomes INNER JOINs. A WHERE term `column = column`
  between two FROM items becomes their join condition (written qualified, so the join buckets on
  it); every other term, single-table filters included, stays a filter, and the full WHERE still
  decides every row. An item with no equality joins `ON 1 = 1`, a true cross product as SQL
  defines it, and the engine prints one line with the row combinations. A comma item may be a
  WITH name, a derived table or a JOIN chain. `LEFT / RIGHT / FULL OUTER JOIN` now reads as
  `LEFT / RIGHT / FULL JOIN` (OUTER is a noise word in SQL).
- **Early structural check.** WITH bodies and derived tables now run only when the statement
  reaches them, and a WHERE the expression compiler cannot parse, or `GROUP BY ROLLUP / CUBE /
  GROUPING SETS`, is refused before anything runs. Nothing is evaluated; the WHERE message is the
  one the statement printed before.
- **Report.** Measured first refusal first, the old list tagged `expected (2026-12-10)` (printed
  for rounds 1 and 2, gone from round 2 on), and the `REFUSED (in-session)` line (see the
  TPC-H-derived README).
- Spec `SQLSEL_COMMA_JOIN` (12 row sets against SQLite, an intentional cross product, three
  refusals).

Cloud, Grimwood's own dsdgen feeds at SF 0.01, in-session query time only:

| | before (round C engine) | after |
|---|---|---|
| TPC-DS pass / fail / gap | 23 / 0 / 77 | 46 / 0 / 54 (16 passes empty on both sides) |
| refused queries | 77; Grimwood every-query 24.8 s, Q75 14.9 s, Q78 2.5 s | 54 took 15.5 s; mean 287 ms; Q78 2.4, Q64 1.9, Q71 1.6 |
| TPC-H | 23 / 0 / 0 | 23 / 0 / 0 (answered 4.1 to 4.5 s, unchanged) |

Before the early check, the same comma-join engine spent 181.7 s in refusals (mean 3.2 s; Q64
160.7 s in a two-table join it then threw away, Q14 8.7 s before refusing ROLLUP, Q75 7.3 s
running its WITH bodies before refusing its WHERE).

What still costs time:

- Q78, Q64, Q71 still refuse after running work: their refusal (an ORDER BY or select column the
  aggregate source does not have) is only known once a WITH result's columns exist. The check
  that would catch it needs column lists without running the body; next round.
- Q58 (11.3 s) and Q83 (9.3 s) now pass but are slow: each joins three WITH results that hold
  correlated subqueries. Why DuckDB is faster (about 10 ms): it decorrelates the subqueries into
  joins and runs vectorized. Can it be fixed: yes, the same grouped plan the TPC-H rounds gave
  joined queries, for subqueries inside a WITH body. That belongs to the re-profile step.

What the 54 gaps need now, by measured first refusal (one query may need more after that):
GROUP BY ROLLUP (9: Q05 14 18 22 67 70 77 80 86); an ORDER BY or select column the aggregate
source lacks (9); CAST in WHERE or a projection (8); a quoted aggregate alias `AS "name"` (5);
window functions `SUM(...) OVER` and `rank() OVER` (5); SUBSTRING (3); a subquery whose FROM
the subquery parser refuses (3: Q10 35 69); `*` in a projection list (3); FULL JOIN (2: Q51 97);
STDDEV (2); and one each of SUM over COALESCE (typed as text, Q49), an ORDER BY ordinal
(Q74), a subquery predicate shape (Q06), a WHERE the compiler cannot parse (Q57), and a
parenthesized set operation as a derived table (Q87).

## Re-profile round (2026-12-11, owner card "Go, as planned")

Plan: `REPROFILE_ROUND_PLAN_V1.md` in the project files. Grimwood's round 1 check had Q58 at 25.3 s
and Q83 at 19.8 s, more than half of the answered time.

- **Uncorrelated subqueries become literals.** Before the WHERE is read, an uncorrelated
  `col IN (SELECT ...)` that is a whole AND term runs once and becomes a list of values (up to
  1024, of the column's own type); a one-row scalar subquery becomes its value. In a join the list
  filters its table before the join. Q58 and Q83 each look up a week with a scalar subquery inside
  an IN subquery, inside each of three WITH bodies; before, that lookup ran inside every row of a
  join over 73,000 sales rows. Cloud, one Q58 WITH body: 3.79 s -> 0.32 s.
- **Hashed IN lists.** An IN list of numbers or dates now probes a hash set instead of walking the
  list (21 dates over 73,000 rows: 0.44 -> 0.036 s).
- Spec `SQLSEL_SUBQUERY_FILTER` (16 row sets against SQLite, NULL rules, two refusals).

Cloud, Grimwood's own dsdgen feeds at SF 0.01, in-session query time only:

| | round 1 | re-profile |
|---|---|---|
| TPC-DS pass / fail / gap | 46 / 0 / 54 | 46 / 0 / 54 |
| answered queries | 37.8 s (Q58 11.3, Q83 9.3) | 17.5 s (Q58 0.69, Q83 0.74) |
| every query sent | 53.3 s | 30.7 s |
| TPC-H answered | 4.1 to 4.5 s | 3.14 s |

Slowest now: Q04 1.9 s (answered, empty on both sides), Q78 1.9 s and Q64 1.5 s (refused after
running their WITH bodies, next round), Q59 1.5 s. DuckDB answers each in 5 to 20 ms. Why slower:
Q04 and Q59 join WITH results that are themselves large grouped joins, and every grouped row is
built as text-keyed tuples; DuckDB runs the same plan as vectorized column batches on every core.
Can it be fixed: partly, by keeping numeric keys as numbers through grouping and sharing reads; the
gap that remains is the row-at-a-time design, which is a teaching point, not a bug.

## TPC-DS gaps round 2 (2026-12-11, owner card "Go, as planned")

Plan: `TPCDS_ROUND2_PLAN_V1.md` in the project files. Engine changes (details in dev-42):

- **The "aggregate source" refusals.** ORDER BY a column under its select alias's original name or
  a column the select list does not carry (sorted through a hidden column, then cut off); `NULL AS
  col` as a literal; `*` and `alias.*` beside other select items.
- **CAST** to DATE, DECIMAL(p,s), the integer types, the floating and text types (anything else is
  refused); **SUBSTRING**; **STDDEV_SAMP / VAR_SAMP**; quoted aliases `AS "name"`.
- **GROUP BY ROLLUP** with fixed columns before it and `GROUPING(col)`, in ORDER BY too. Each
  level runs as its own GROUP BY. CUBE and GROUPING SETS are still refused.
- **Subqueries**: uncorrelated scalar subqueries in the select list run once (Q09); a subquery
  whose FROM is a comma list can be correlated (Q10, Q35, Q69); an unqualified name only the outer
  query has makes a subquery correlated (Q32, Q92); an aggregate over an empty computed column no
  longer refuses on type (Q23).
- **Two bugs found on the way.** A LEFT JOIN whose ON had two unqualified conditions in parentheses
  was not hashed (Q05: 30 s in that join, now 0.26 s). A SUM over a joined query with a subquery
  WHERE printed without decimals (Q45: 51 instead of 50.54); the projection now copies the source
  column's width and decimals.
- **Report.** The standard texts that ran on 2026-12-11 are "run" (`STANDARD_RUN`): a later refusal
  of one of them is a FAIL. The hand-written "needs" label is no longer printed.
- Spec `SQLSEL_DS_ROUND2` (16 row sets against SQLite, three refusals). `SQLSEL_COMMA_JOIN`'s
  ROLLUP refusal arm now refuses CUBE.

Cloud, Grimwood's own dsdgen feeds at SF 0.01, in-session query time only:

| | re-profile | round 2 |
|---|---|---|
| TPC-DS pass / fail / gap | 46 / 0 / 54 | 80 / 1 / 19 (24 passes empty on both sides) |
| answered queries | 17.5 s (46 queries) | 51.2 s (81 queries) |
| refused queries | 54 took 13.2 s | 19 took 6.5 s; mean 341 ms; Q67 3.6 s |
| TPC-H | 23 / 0 / 0 | 23 / 0 / 0 (3.1 s) |

The one FAIL is Q78 and belongs to the cloud stand-in, not the engine: the stand-in's DuckDB
schema types `ss_item_sk` / `ws_item_sk` / `cs_item_sk` as VARCHAR, so its `ORDER BY ... LIMIT
100` sorts item keys as text and keeps other rows. With those columns altered to INTEGER (as real
DuckDB's dsdgen schema has them), DuckDB's 100 rows equal the engine's. Grimwood runs real DuckDB.

Answered time rose because 35 more queries now run, several of them heavy: Q14 6.1 s, Q75 5.5 s,
Q95 2.2 s, Q78 2.1 s, Q23 2.1 s, Q04 2.0 s, Q59 1.7 s, Q64 1.6 s. DuckDB answers each in 5 to 20
ms. Why slower: these are multi-way joins and UNION ALLs of grouped joins over every sales channel;
the engine builds every joined and grouped row as a text-keyed tuple, one core, one row at a time,
while DuckDB runs the same plan as vectorized column batches on every core. Can it be fixed or
improved: Q14 and Q75 spend most of their time in WITH bodies that group the same sales tables
several times; sharing one read per table and keeping numeric keys as numbers through grouping
would help. The remaining gap is the row-at-a-time design, a teaching point rather than a bug.

The 19 gaps, by measured first refusal: window functions `OVER` (12: Q12 20 36 44 47 53 63 67 70
86 89 98; Q57 also uses them inside a WITH and refuses at its WHERE; Q49 needs them after a SUM
over COALESCE typed as text), FULL JOIN with a WITH name or derived table (Q51, Q97), a subquery
predicate shape (Q06), an ORDER BY ordinal on the plain path (Q74: `ORDER BY 1, 1, 1`), and a
parenthesized set operation as a derived table (Q87). Window functions are the next round, if the
owner agrees.

## TPC-DS gaps round 3 (2026-12-12, owner card "Go, as planned")

Plan: `TPCDS_ROUND3_PLAN_V1.md` in the project files. Engine changes (details in dev-42):

- **Window functions.** `RANK`, `DENSE_RANK`, `ROW_NUMBER`, `SUM`, `AVG`, `MIN`, `MAX` and
  `COUNT` with `OVER (PARTITION BY ... ORDER BY ...)`, the default frame or `ROWS/RANGE BETWEEN
  UNBOUNDED PRECEDING AND CURRENT ROW`. The statement runs without its window items into an
  intermediate result, each window sorts that result by partition and order keys and adds one
  column, and the outer select, ORDER BY and LIMIT run over it. A window over a grouped query (and
  over ROLLUP, with `GROUPING()` in ORDER BY) works. LAG/LEAD, sliding frames, CUBE and GROUPING
  SETS are refused by name.
- **RIGHT and FULL JOIN of WITH names or derived tables** (Q51, Q97): a two-table RIGHT/FULL join
  now goes through the multi-join path, which keeps unmatched rows of either side. A relation now
  stores an unmatched column as NULL.
- **Small items.** Spaces after a qualifier dot (`a. col`, Q57); `ORDER BY 1, 1, 1` (Q74); a
  parenthesized set operation as a derived table or statement operand (Q87); `n * (SELECT agg ...)`
  as a subquery predicate (Q06); a CASE key in ORDER BY (Q36, Q70, Q86); SUM over an empty source
  typed as a number (Q49).
- **Report.** Every standard text is now "run" (`STANDARD_RUN` = 1..99): a refusal of any of them
  is a FAIL.
- Spec `SQLSEL_WINDOW` (16 row sets against SQLite, three refusals).

Cloud, Grimwood's own dsdgen feeds at SF 0.01, in-session query time only:

| | round 2 | round 3 |
|---|---|---|
| TPC-DS pass / fail / gap | 80 / 1 / 19 | 99 / 1 / 0 (27 passes empty on both sides) |
| answered queries | 51.2 s (81 queries) | 84.7 s (100 queries); DuckDB 1.2 s |
| TPC-H | 23 / 0 / 0 (3.1 s) | 23 / 0 / 0 (3.8 s) |

The one FAIL is again Q78 and belongs to the cloud stand-in (its DuckDB schema types the item keys
as VARCHAR); Grimwood's real DuckDB passed Q78 in round 2.

Timing, the four questions. Slowest engine statements: Q75 8.1 s, Q14 7.8 s, Q67 4.9 s, Q70 3.5 s,
Q78 3.1 s, Q95 2.7 s, Q23 2.7 s. Why slower than DuckDB (5 to 20 ms each): the newly answered
queries are window queries over grouped multi-way joins; the engine materializes the whole grouped
result as text-keyed rows, then sorts it once per window, one core, while DuckDB streams column
batches through a single sort shared by windows with the same partition. Can it be fixed: Q67
(ROLLUP of eight levels, then RANK) and Q70 (a window inside a subquery) spend most of their time
before the window step, in the grouping. Can it be improved: windows with the same PARTITION BY and
ORDER BY could share one sort, and Q14 / Q75 still read the same sales tables several times (the
"shared read" idea from round 2). Why others are better: vectorized, multi-core, plan-shared sorts;
the engine is row-at-a-time by design, a teaching point rather than a bug. Speed is a separate
round, if the owner agrees.

## Speed round (2026-12-12, owner card "Go, as planned")

Plan: `TPCDS_SPEED_ROUND_PLAN_V1.md` in the project files. Two causes were measured with stack
samples (the cloud kernel has no `perf`):

- **Set operations compared every row with every row.** UNION, INTERSECT, EXCEPT and SELECT
  DISTINCT asked "seen before?" by walking all earlier rows, trimming and `strtod`-parsing each
  cell every time. Q14's INTERSECT is 16,848 x 10,445 rows, about 176 million row comparisons;
  Q75's UNION of three sales arms was the same shape. They now keep one hashed key per row (equal
  exactly when the old comparison was), so each row costs one lookup.
- **ROLLUP repeated its source.** Round 2 ran each grouping level as a whole statement, so Q67's
  nine levels ran its four-table join nine times. The source now runs once into an in-memory
  relation and each level groups that; statements too irregular to rewrite safely keep the old
  path and say so.

Spec `SQLSEL_SET_HASH` (14 row sets against SQLite) pins both.

Cloud, Grimwood's own dsdgen feeds at SF 0.01, in-session query time only:

| | round 3 | speed round |
|---|---|---|
| TPC-DS pass / fail / gap | 99 / 1 / 0 | 99 / 1 / 0 (Q78 = cloud stand-in, as before) |
| answered queries | 84.7 s | 65.5 s (DuckDB 1.3 s) |
| Q75 / Q14 / Q67 / Q70 | 8.1 / 7.8 / 4.9 / 3.5 s | 1.3 / 3.7 / 1.4 / 1.4 s |
| TPC-H | 23 / 0 / 0 (3.8 s) | 23 / 0 / 0 (4.1 s) |

Timing, the four questions. Why slower: what is left is spread over ordinary work -- reading
every row of each sales table, building joined rows as text tuples, one core. The new top is Q14
3.7 s (twelve table reads across its WITH bodies and arms), Q04 3.0 s, Q78 2.8 s, Q23 2.7 s. Can it
be fixed: nothing found here is a quadratic step any more. Can it be improved: sharing one read
of a table across a statement's arms, and keeping numbers as numbers through joins and grouping,
are the next candidates. Why others are better: DuckDB runs typed column batches on every core;
the engine is row-at-a-time by design, which is the teaching point.

## Findings

- Q72 was held until the join speed round (branch claude/sqlsel-join-speed-round): the oracle never
  sent it, because the multi-join kept every column of every joined row and its first stage
  (catalog_sales x inventory on item alone) reached 4 GB at SF 0.01 and ended the engine run. The
  round carries a joined row as one row id per table, keeps only the columns the statement names,
  pushes WHERE terms below the joins ahead of LEFT stages, and plans the order of the leading INNER
  stages by filtered size, using `d1.d_week_seq = d2.d_week_seq` as a join key. Measured in the
  cloud on Grimwood's own SF 0.01 data: 6 rows, PASS against DuckDB, 0.40 s in-session (DuckDB
  0.02 s). It now reads "run". Why others still do better: columnar storage and vectorized
  operators, and a cost-based planner with statistics instead of row counts.
- When the engine run ends early the report now says so (NOTE: the engine run stopped before its
  last query) instead of only listing every later query as missing.

- IMPORTSQL converted values by a type guessed from the feed column, not by the target field: a
  column holding only Y and N was stored as T and F in a C(1) field, so `WHERE p_channel_email = 'N'`
  matched nothing (Q7, Q26 wrong rows). Fixed separately: text fields now store the feed's text.

## Comma-join hardening (2026-12-16 PT)

Codex reviewed the round 1 proposal after it had landed. Checking its points against the code
found one real wrong-answer class, outside TPC-DS's data: under the default SET CASE OFF a
two-table JOIN ON compared text exactly while WHERE and joins of three or more tables folded case,
so adding a table could change the rows. Owner card "Follow SET CASE everywhere": every SQLSEL
text equality (joins, GROUP BY, DISTINCT, set operations, IN) now follows SET CASE. Spec
`SQLSEL_COMMA_EDGES` (16 row sets against SQLite) pins it with Codex's other cases (NULL and
duplicate keys, empty table, self-join, composite key, an OR kept as a filter, `*`, ambiguous
column and duplicate alias refusals). The oracle now reports an engine that stopped mid-run as
harness ERROR, not GAP or FAIL.

