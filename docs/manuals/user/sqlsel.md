# SQLsel: Typed SQL Over x64base Work Areas

```yaml
page_id: USER-SQLSEL-01
title: SQLsel
audience: knows xBase, new to SQLsel
status: DEVELOPMENT-RUNTIME-VERIFIED
last_verified: 2026-12-06
runtime_scope: development
```

> Revised 2026-09-23. Three weeks of engine movement postdated the 09-03
> text: explicit transactions became MULTI-TABLE with group commit
> (AIF-160, 09-11), the WAL moved TBJ1 -> TBJ2, primary-key enforcement
> arrived on the DML paths (AIF-156, 09-07), and read-only scans gained
> SET PARALLEL (AIF-168, 09-22). Corrections below are dated in place.
>
> Revised 2026-12-06. SQLsel DML writes NULL into a field declared NULL
> (AIF-169 P3b, 11-29), writes x64 text memos copy-on-write (WM-10, 12-05),
> and a SELECT inside a SQL transaction sees that transaction's staged rows
> (WM-5, AIF-177). Sections 9, 10, 11 and 12 are corrected in place.
>
> Revised again 2026-12-06 (dev-42 survey). Aggregates accept an expression
> argument, ORDER BY accepts NULLS FIRST|LAST, and the closing checklist is
> brought in line with WM-5 and WM-10. Measured on the development runtime:
> `docs/manuals/developer/evidence/dev-42/select_transcript.console.txt`.

## Purpose and authority

SQLsel is the house SQL surface for x64base. It provides SQL-shaped selection,
joins, set operations, grouping, subqueries, and guarded data changes without
replacing the x64base storage engine.

The important architectural fact is simple: SQLsel is not a second database.
It resolves existing open work areas, carries their declared field types in
typed TupleRows, evaluates through the house expression engine, and sends data
changes through the existing table buffer, write-ahead journal (TBJ1 when
this chapter was first written; TBJ2 as of 2026-09-23), locks, index
maintenance, and COMMIT path.

`SQLSEL HELP` and `SQLSEL USAGE` are the grammar authority for the executable
you are actually running. This chapter explains the model and the boundaries.
It documents the current `development` runtime; an older staged or public build
may expose less.

## 1. Two ways to type SQLsel

In native mode, prefix a statement with `SQLSEL`:

```text
SQLSEL SID,LNAME FROM STUDENTS WHERE MAJOR = 'CSCI'
SQLSEL INSERT INTO STUDENTS (SID,LNAME) VALUES (9,'SMITH')
```

`SQLSEL` is itself the select verb. A second `SELECT` is accepted for
compatibility, but is optional:

```text
SQLSEL SELECT SID,LNAME FROM STUDENTS
```

SQL mode supplies familiar aliases:

```text
SET MODE SQL
SELECT SID,LNAME FROM STUDENTS
UPDATE STUDENTS SET LNAME = UPPER(LNAME) WHERE SID = 9
SET MODE NATIVE
```

In SQL mode, `SELECT`, `INSERT`, `UPDATE`, `DELETE`, `BEGIN`, `COMMIT`, and
`ROLLBACK` route to SQLsel. Native `SELECT <area>` and REL commands are not
available until you return to native mode. `SQLSEL` itself remains accepted in
either mode.

## 2. Tables, workspaces, and session state

### Open the tables first

SQLsel does not open files named in `FROM`, `INSERT INTO`, `UPDATE`, or
`DELETE FROM`. Open the tables with the ordinary xBase commands first:

```text
SET PATH DBF DBF/x64
SELECT 1
USE STUDENTS
SELECT 2
USE ENROLL
```

### Names are scoped to the current workspace

SQLsel resolves table names only among areas belonging to the current
workspace. If workspace A and workspace B both have a table named `STUDENTS`,
a SQLsel statement issued while A is current reaches A's table. It does not
pick the lowest matching slot from another workspace.

SQLsel does not currently accept a `workspace.table` qualifier. Switch to the
workspace you intend to query, then issue the statement. One statement cannot
join across two workspaces.

### SELECT is cursor-neutral

A SQLsel SELECT does not consume:

- the current record pointer;
- `SET FILTER`;
- `REL` or `SET RELATION` state.

It restores the current area and every source cursor after success or guarded
failure. Statement SELECT excludes records marked deleted.

SQLsel JOIN and RelTalk answer different questions. JOIN matches sets described
inside one statement. REL follows a declared, cursor-oriented relationship
graph. A JOIN does not declare a relation, and a declared relation does not
change SQLsel's result.

## 3. SELECT grammar and typed expressions

The general query shape is:

```text
SQLSEL [SELECT] [DISTINCT] <select-list>
       FROM <source>
       [WHERE <predicate>]
       [GROUP BY <group-list>]
       [HAVING <predicate>]
       [ORDER BY <item> [ASC|DESC] [NULLS FIRST|NULLS LAST] [, ...]]
       [LIMIT <non-negative-integer>]
```

The select list may contain stored columns, `*`, aggregates, and supported
house expressions with optional aliases:

```text
SQLSEL SID,LNAME FROM STUDENTS
SQLSEL * FROM STUDENTS LIMIT 5
SQLSEL UPPER(LNAME) AS SURNAME,GPA + 0.25 AS PROJECTED_GPA FROM STUDENTS
```

The expression engine sees the TupleRow's field types. Numeric, logical, date,
and character values do not become an untyped bag of strings merely because
the result is printed as text. Unknown columns, malformed trailing input, and
incompatible operations refuse instead of silently returning an empty set.

`WHERE` retains rows for which the predicate is TRUE:

```text
SQLSEL SID,LNAME,GPA FROM STUDENTS
       WHERE ALLTRIM(MAJOR) = 'CSCI' AND GPA >= 3.0
```

`ORDER BY` may name multiple result columns. Sorting happens before `LIMIT`:

```text
SQLSEL MAJOR,LNAME,SID FROM STUDENTS
       ORDER BY MAJOR ASC,LNAME DESC LIMIT 20
```

SQLsel reports materialized sorting and reports when LIMIT hides additional
rows. Without `ORDER BY`, observed output order is not a durable contract.

### Letter case: comparing and sorting are different

Under the default `SET CASE OFF`, comparing text ignores letter case and
sorting does not:

| Where | `apple` and `APPLE` | Rule |
|---|---|---|
| `=`, `<>`, `<`, `>`, `IN`, `BETWEEN`, `LIKE` | equal | letter case is ignored |
| `GROUP BY`, `DISTINCT` | one group | letter case is ignored; one spelling is shown |
| `ORDER BY`, `MIN`, `MAX` | `APPLE` first | by bytes: `A` to `Z` come before `a` to `z` |

So `WHERE NAME > 'A' ORDER BY NAME` picks rows by one rule and lists them by
the other: `Banana` is listed before `apple`. To sort without regard to case,
write `ORDER BY UPPER(NAME)` (add `, NAME` for a fixed order between equal
names). `SET CASE ON` makes comparisons and groups follow letter case; the
sort stays the same. Other engines differ: `=` follows letter case in
PostgreSQL, DuckDB and SQLite, and the column's collation in SQL Server.

### Long numbers compare by all their digits

Numbers in fields and in the values you type compare digit by digit, however
long they are. So two order numbers that differ only in the 17th digit are two
numbers in `=`, `<`, `IN`, `GROUP BY`, `DISTINCT`, `ORDER BY`, `MIN`, `MAX`,
`COUNT(DISTINCT ...)` and joins, in `C` fields as well as `N` and `F` fields:

```
SQLSEL COUNT(*) FROM ORDERS WHERE REF = '12345678901234567'
```

Leading zeros and zeros at the end of a fraction still do not matter: `007`
equals `7`, and `1.50` equals `1.5`. `B` fields hold a rounded number of about
15 digits, so a comparison with a `B` field, a `SUM` or an `AVG` uses that
rounded number. Before 2026-12-22 every comparison did, and numbers longer than
15 digits could be taken for equal.

### Money is worked out in decimal digits

Since 2026-12-22, `+`, `-`, `*`, `ROUND` and `CAST(x AS DECIMAL(p,s))` work on
the decimal digits, as you would on paper, in SQLSEL and in `FOR` conditions:

```
SQLSEL ROUND(PRICE * QTY, 2) AS LINE FROM ITEMS WHERE DISCOUNT * 3 = 0.3
```

Half a cent rounds away from zero, so 1.005 to two decimals is 1.01 and -1.005
is -1.01. Before, both steps ran in floating point, where 1.005 is stored a
little low: it rounded to 1.00, and `DISCOUNT * 3 = 0.3` missed every 0.10.

- **Exact:** `N`, `Y` and `I` fields, numbers you type, and the results of `+`,
  `-`, `*`, `ROUND` and `CAST` over them. `SUM` of these is exact too, in
  `HAVING`, in a window and from the column copy. `AVG` divides the exact total
  once, at the end.
- **Floating point, as before:** `F` and `B` fields, any division, and functions
  such as `SQRT`. An exact number combined with one of these
  gives a floating-point result. `ROUND` and `CAST AS DECIMAL` read such a value
  at 15 digits first, so a `B` field holding 1.005 also rounds to 1.01.
- **Dividing by zero stops the statement** (since 2026-12-24), and so does
  `MOD(x, 0)`. Nothing is shown and nothing is written; it used to answer 0, and
  an `UPDATE` saved that 0. Dividing by a blank or a NULL gives NULL. To get NULL
  for a zero too, divide by `NULLIF(QTY, 0)`; to leave the rows out, use
  `WHERE QTY <> 0`. `?`, `CALC`, `REPLACE`, `MULTIREP`, `SUM`, `AVG` and `FOR`
  conditions follow the same rule. Setting `DOTTALK_DIV0_ZERO=1` in the
  environment before the program starts brings the old 0 back, here and for
  `CAST` of text.
- **`NULLIF(a, b)`** (since 2026-12-24) is NULL when the two are equal, else `a`.
- **The limit is 38 digits.** An exact result that needs more stops the
  statement with a message. Round one of the values to fewer decimals first.
- `?`, `CALC`, `REPLACE` and the `SUM` and `AVG` commands work the same way: see
  "Exact numbers" in [Core commands](core-commands.md).

Since 2026-12-11 (TPC-DS-derived round 2):

- `CAST(x AS type)`: `DATE` over a `'YYYY-MM-DD'` literal is a date;
  `DECIMAL(p,s)` / `NUMERIC(p,s)` rounds to s decimals, exactly (see "Money is
  worked out in decimal digits" above), and `INT` / `INTEGER` /
  `BIGINT` / `SMALLINT` to a whole number (half away from zero); `DOUBLE`,
  `REAL`, `FLOAT` and the text types (`VARCHAR`, `CHAR`, `TEXT`) leave the value
  as it is. Any other type is refused. Since 2026-12-24, casting a text that is
  no number, such as `'abc'`, to a number type stops the statement (it gave 0),
  and casting a blank gives NULL. `VAL('abc')` is still 0, as in FoxPro. `SUBSTRING(s, start, len)` is `SUBSTR`.
- An alias may be quoted: `SUM(QTY) AS "total qty"`.
- Since 2026-12-21, a table name, a table alias and a qualifier may be quoted
  too: `SELECT O."OrderID" FROM "Orders" AS "O"`. The quoted name must be
  letters, digits and `_`, and not a reserved word.
- Since 2026-12-24, a double-quoted word on its own is the column of that name
  when one of the statement's tables has it: `SELECT "NAME" FROM STAFF WHERE
  "SALARY" > 100`, `ORDER BY "NAME"`, `INSERT INTO STAFF ("ID", "NAME") ...`.
  Upper and lower case do not matter. When no table has such a column, the word
  is text where a column or function stands beside it (`WHERE MAJOR = "CSCI"`),
  and the statement is refused where nothing does (`SELECT "NAMEE"`,
  `WHERE "SALARYY" > 100`). Words inside `VALUES (...)` are text. Write text in
  single quotes and none of this matters: `'NAME'` is always text. Before this,
  the word was always text, so `DELETE FROM STAFF WHERE "SALARY" > 100` deleted
  every row. Native commands (`FOR`, `?`, `REPLACE`) still read `"NAME"` as
  text. Spec SQLSEL_QUOTED_COLUMN.
- Since 2026-12-21, `a || b` joins text, as `CONCAT(a, b)` does. A number joins
  as `SELECT` prints it, and NULL on either side gives NULL.
- Since 2026-12-21, a literal may stand beside `COUNT(*)` without an alias and
  without `GROUP BY`: `SELECT 'orders', COUNT(*) FROM ORDERS`.
- `*` and `alias.*` may stand beside other items: `SQLSEL UPPER(NAME) AS U, *
  FROM CUSTOMER`.
- ORDER BY may name a column the select list does not carry, or a column under
  its alias's original name (`SELECT QTY AS Q2 ... ORDER BY QTY`).
- A scalar subquery that does not refer to the outer query may stand in the
  select list; it runs once.
- Computed numbers print six decimals (`7.000000`), as computed aggregates
  always have; a stored column prints at its declared width. Since 2026-12-22 an
  exact result with more decimals shows them all: `1.15*1.15*1.15*1.15` is
  `1.74900625`.

`NULLS FIRST` or `NULLS LAST` after the direction places stored NULL cells
explicitly; the sort report names the choice (2026-12-06, measured:
`ORDER BY GPA ASC NULLS LAST -- materialized sort over 200 matching row(s)`).

Since 2026-12-10 (multi-key ORDER BY round):

- A query with `GROUP BY` takes several ORDER BY keys too. A key may be a
  column, `table.column`, an alias, a 1-based position in the select list
  (`ORDER BY 2 DESC, 1`), or the text of a select item (`ORDER BY SUM(AMT)`).
- Keys compare by the column's type. Character fields sort as text, byte by
  byte, so `'10' < '10a' < '9'` and `'A' < 'Z' < 'a'`; numeric fields sort as
  numbers, negatives included; dates sort by their stored stamp; NULL is the
  lowest value. (Before, two values that both looked like numbers were compared
  as numbers even in a character field.)
- With `LIMIT n`, only the first n rows are put in order (a Top-N sort); the
  answer is the same as a full sort, ties kept in record order.
- Index ride. When the table's active order is a CDX tag on the ORDER BY field
  (`SET ORDER TO TAG AMT`), a numeric or date field, `ORDER BY AMT [DESC] LIMIT
  n` reads rows in tag order and stops once n rows matched:

  ```text
  SQLSEL: ORDER BY AMT DESC -- index ride on tag AMT (backward), 3 row(s) read for LIMIT 3; no sort.
  ```

  The tag's own ASCEND/DESCEND setting does not matter. A character tag is not
  ridden (its keys are stored upper-cased), nor is a NULLS FIRST/LAST that
  differs from the default; those sort as before. Because the ride stops
  early, its LIMIT line says the remaining rows were not read instead of
  counting them.

## 4. Joins

### Two-table joins

SQLsel supports INNER, LEFT, RIGHT, FULL, and CROSS joins over open tables:

```text
SQLSEL S.SID,S.LNAME,E.CLS_ID
       FROM STUDENTS S
       JOIN ENROLL E ON S.SID = E.SID

SQLSEL S.SID,S.LNAME,E.CLS_ID
       FROM STUDENTS S
       LEFT JOIN ENROLL E ON S.SID = E.SID
```

`JOIN` means `INNER JOIN`. CROSS JOIN has no ON clause. Aliases should be
distinct, and qualification is required when a bare name would be ambiguous.

ON is a typed predicate, not just a single textual key comparison. Composite
conditions work:

```text
SQLSEL E.NAME,B.AMT
       FROM EMPLOYEE E
       JOIN BONUS B ON E.ID = B.ID AND E.DEPT = B.DEPT
```

Self-joins work when aliases distinguish the two roles:

```text
SQLSEL E.NAME,M.NAME
       FROM EMPLOYEE E
       JOIN EMPLOYEE M ON E.MGR = M.ID
```

### Join chains

Three or more sources can be chained with INNER, LEFT, and CROSS stages:

```text
SQLSEL E.NAME,B.KIND,C.LABEL
       FROM EMPLOYEE E
       JOIN BONUS B ON E.ID = B.ID
       JOIN CATEGORY C ON B.KIND = C.KIND
       ORDER BY E.NAME
```

RIGHT and FULL remain two-table forms. A chain containing a RIGHT or FULL stage
refuses rather than rewriting the query. `LEFT OUTER JOIN`, `RIGHT OUTER JOIN`
and `FULL OUTER JOIN` mean the same as the short forms (2026-12-11).

### Comma joins

Tables may also be listed with commas, the older SQL spelling, with the join
conditions in WHERE (2026-12-11):

```text
SQLSEL S.NAME, E.CID
       FROM STUDENTS S, ENROLL E
       WHERE S.SID = E.SID AND E.STATUS = 'A'
       ORDER BY S.NAME
```

A WHERE term `column = column` between two listed items becomes their join
condition; every other term stays a filter, and the whole WHERE still decides
every row, so the answer is the one SQL defines. An item with no such equality
is joined to every row of the others (a cross product); SQLsel prints a line
naming it and the number of row combinations. A listed item may be a WITH name,
a derived table, or a JOIN chain of its own (`FROM A, B LEFT JOIN C ON ...`).

### Outer absence and three-valued logic

Stored SQL NULL exists only in fields declared `NULL` at `CREATE` (section 10).
An outer join also needs to carry
the fact that no row was produced on one side. SQLsel represents that fact as
a typed `ProducedAbsent` cell and renders it as:

```text
<UNMATCHED>
```

Produced absence is not a DBF blank, and stored text that happens to equal
`<UNMATCHED>` is still ordinary text. Comparisons involving produced absence
evaluate to SQL UNKNOWN. WHERE keeps TRUE and rejects FALSE or UNKNOWN, so
outer-join filters behave without pretending that a blank is NULL.

### Read fences and access paths

A multi-table SELECT takes cooperative table locks in canonical path order. It
refuses immediately on contention, before reading a partial set. Locks already
owned by the caller are borrowed and preserved; locks acquired by SQLsel are
released when the statement finishes.

This is a statement read fence, not MVCC and not a historical snapshot. A
process that ignores x64base locking is outside the guarantee.

For a two-table equi-join, SQLsel can use the active attached CDX/LMDB tag on
the right key. It reports `CDX seek`, `nested-loop scan`, or an honest hybrid.
Join chains currently report correctness-first nested-loop stages. Equal row
sets do not prove the requested access path; read the report.

### Join order in a chain (added 2026-12-22 PT)

In a chain of three or more INNER joins, SQLsel may run the tables in a
different order from FROM. It picks the order with the fewest estimated rows
in the middle: for each pair of tables it counts the distinct values of the
key that links them, during the statement, and estimates each stage from
those counts (the dynamic-programming join order of Selinger et al., System R,
1979). When two equalities share a column, as in `c.NK = s.NK` and
`s.NK = n.NK`, SQLsel also uses `c.NK = n.NK` if all three fields have one
type, so a table can join through the table it is really tied to.

The order never changes the answer. Rows come back in FROM order, and the
full ON and WHERE still decide every row. The report says what was done:

```text
SQLSEL: join order planned by estimated stage size -- n, r, c, o, l, s (FROM order c, o, l, s, n, r); rows are returned in FROM order.
SQLSEL: 1 equal-key term(s) implied by the join's equalities also bound the inner stages; the full ON and WHERE still decide every joined row.
```

On TPC-H-derived Q05 at SF1 (Linux, 4 cores) this took the query from 140 s
to 16 s. The environment variable `DOTTALK_JOIN_ORDER=SIZE` brings back the
rule used before: the smallest linked table next. Evidence: spec
`SQLSEL_JOIN_ORDER`.

## 5. DISTINCT and set operations

DISTINCT removes duplicate typed rows:

```text
SQLSEL DISTINCT MAJOR FROM STUDENTS
```

SQLsel supports:

```text
<select> UNION <select>
<select> UNION ALL <select>
<select> INTERSECT <select>
<select> EXCEPT <select>
```

Example:

```text
SQLSEL SID,LNAME FROM STUDENTS
UNION
SELECT SID,LNAME FROM ALUMNI
```

Each operand must return the same number of columns with compatible TupleRow
types. SQLsel refuses incompatible operands instead of coercing them. UNION,
INTERSECT, and EXCEPT remove duplicates; UNION ALL preserves them. INTERSECT
binds more tightly than UNION and EXCEPT.

The current set-expression surface does not accept an outer ORDER BY or LIMIT.
Filter or materialize the operands before combining them.

## 6. Grouping and aggregates

Supported aggregates are `COUNT`, `SUM`, `AVG`, `MIN`, and `MAX`:

```text
SQLSEL COUNT(*),COUNT(SALARY),SUM(SALARY),AVG(SALARY),MIN(SALARY),MAX(SALARY)
       FROM STAFF

SQLSEL DEPT AS DEPARTMENT,
       COUNT(*) AS ROWS,
       AVG(SALARY) AS MEAN_PAY
       FROM STAFF
       WHERE ACTIVE = .T.
       GROUP BY DEPT
       HAVING COUNT(*) >= 2
       ORDER BY DEPARTMENT
```

`COUNT(*)` counts input rows. `COUNT(field)` counts contributing nonblank field
values. Numeric aggregates skip blank numeric cells and report both the
contributing count and the blank count. Therefore AVG divides by the number of
contributing nonblank values, matching the SQL result without declaring the DBF
blank to be a stored NULL.

SUM and AVG require numeric input. MIN and MAX preserve the relevant field
type, including dates. A projected nonaggregate column must appear in GROUP BY.
Aggregate arguments are columns or `*` where the aggregate permits it; arbitrary
expressions such as `SUM(SALARY+1)` are currently refused.

**Corrected 2026-12-06 (dev-42).** The sentence above is left standing; it no
longer describes the engine. An aggregate takes one column OR one expression,
and only `COUNT(*)` accepts `*`. Measured on the student sample:
`SQLSEL SUM(GPA+1) AS S1,SUM(GPA) AS S0,COUNT(*) AS N FROM STUDENTS` returns
`788.740000 | 588.74 | 200`, and `SQLSEL SUM(*) FROM STUDENTS` refuses with
`SUM(*) is not supported; only COUNT(*) accepts '*'`. A computed aggregate
prints with more decimals than a stored column's declared width.

Since 2026-12-21 (DQ-0233): a B (double) field declares no decimals, so `SUM`
over it shows as many as its values do (up to 10), and `AVG` shows at least six.
On the Northwind sample `SQLSEL SUM(Discount) AS D FROM OrderDetails` returns
`121.04`. Before, the sum was rounded to a whole number (`121`) and the average
to two decimals, with no message; `HAVING` and expressions over the sum used
the rounded value too. N, F, I and Y fields were not affected.

Since 2026-12-11 (TPC-DS-derived round 2):

- `STDDEV_SAMP` (also `STDDEV`) and `VAR_SAMP` (also `VARIANCE`) are
  aggregates. Fewer than two values give NULL; the result prints six decimals.
- `GROUP BY ROLLUP (a, b)` adds the subtotal rows: one level per prefix of the
  list down to the grand total, with the rolled-up columns NULL. Fixed columns
  may come first (`GROUP BY region, ROLLUP (city)`). `GROUPING(col)` is 1 on
  rows where `col` is rolled up, 0 otherwise, and may be used in ORDER BY.
  `GROUP BY CUBE` and `GROUPING SETS` are refused by name.

```text
SQLSEL ST, CITY, SUM(QTY) AS Q, GROUPING(CITY) AS G
       FROM SALES GROUP BY ROLLUP (ST, CITY) ORDER BY ST, G, CITY
```

Window functions (since 2026-12-12, TPC-DS-derived round 3) compute a value
per row from the rows of its partition, after WHERE, GROUP BY and HAVING and
before ORDER BY and LIMIT:

```text
SQLSEL ST, SID, QTY,
       RANK() OVER (PARTITION BY ST ORDER BY QTY DESC) AS RK,
       SUM(QTY) OVER (PARTITION BY ST) AS ST_TOTAL
       FROM SALES ORDER BY ST, RK

SQLSEL ST, SUM(QTY) AS Q,
       SUM(QTY) * 100.0 / SUM(SUM(QTY)) OVER () AS PCT
       FROM SALES GROUP BY ST
```

`RANK` leaves gaps after ties, `DENSE_RANK` does not, `ROW_NUMBER` numbers
every row. `SUM`, `AVG`, `MIN`, `MAX` and `COUNT` cover the whole partition
when the window has no ORDER BY; with ORDER BY they run from the start of the
partition through the current row and the rows tied with it, or through the
current row alone with `ROWS BETWEEN UNBOUNDED PRECEDING AND CURRENT ROW`.
A window may read a grouped aggregate (`SUM(SUM(QTY)) OVER (...)`) and
`GROUPING()` under ROLLUP. `LAG`, `LEAD`, other frames and a window in WHERE
are refused; filter a window's result in a derived table instead.

Grouping can consume a joined result as well as one table:

```text
SQLSEL D.LABEL,COUNT(*),AVG(A.SALARY)
       FROM STAFF A JOIN DEPARTMENT D ON A.DEPT = D.DEPT
       GROUP BY D.LABEL ORDER BY D.LABEL
```

## 7. Subqueries

SQLsel supports scalar subqueries, IN, NOT IN, EXISTS, and NOT EXISTS:

```text
SQLSEL SID,NAME FROM STUDENTS S
       WHERE S.SID IN (SELECT E.SID FROM ENROLL E)

SQLSEL SID,NAME FROM STUDENTS S
       WHERE EXISTS (SELECT E.SID FROM ENROLL E WHERE E.SID = S.SID)

SQLSEL SID,NAME FROM STUDENTS S
       WHERE S.SID = (SELECT MAX(SID) FROM STUDENTS WHERE SID < 100)
```

Uncorrelated subqueries are cached. Correlated subqueries are evaluated against
the current outer TupleRow and report the actual evaluation count. Scalar
subqueries must produce at most one row and one column. IN operands must have
compatible types.

A subquery may correlate to a single-table or a joined outer query. A
correlated aggregate subquery, such as
`l.qty < (SELECT AVG(l2.qty) FROM lineitem AS l2 WHERE l2.partkey = p.partkey)`,
is run once grouped by its correlation columns; it may correlate only through
`<inner column> = <outer column>` conditions. `x NOT IN (SELECT ...)` is
UNKNOWN (no row) when the subquery returns a NULL and no match, as in SQL.

An uncorrelated subquery that is a whole AND term of the WHERE is run once
before the WHERE is read, and its answer is written in as values:
`col IN (SELECT ...)` becomes a list of up to 1024 values of the column's own
type, and a one-row scalar subquery becomes its value. In a join the list
filters its table before the join. The engine prints one line for each, for
example `SQLSEL: IN subquery run once -- 21 value(s), filtered before the
join.` The answers follow SQL: a scalar subquery with no row is NULL, so a
comparison with it keeps no row, and `NOT IN` against an answer holding NULL
keeps no row either.

### Derived tables and WITH

A query in FROM, or a name defined by WITH, runs once per statement, the first
time the statement reads it, and is kept in memory; the statement then reads it
like a table. A statement refused before it reads a name never runs that name's
query:

```text
SQLSEL CNT, COUNT(*) AS N
       FROM (SELECT S.SID, COUNT(E.SID) AS CNT
             FROM STUDENTS S LEFT JOIN ENROLL E ON S.SID = E.SID
             GROUP BY S.SID) AS X
       GROUP BY CNT ORDER BY CNT

SQLSEL WITH LOADS (SID, N) AS (SELECT SID, COUNT(*) FROM ENROLL GROUP BY SID)
       SELECT S.NAME, L.N FROM STUDENTS S JOIN LOADS L ON S.SID = L.SID
       WHERE L.N = (SELECT MAX(N) FROM LOADS)
```

A derived table needs an alias and may name its columns, `AS X (K, CNT)`. A
WITH name is visible to the whole statement, subqueries included, and a later
WITH name may read an earlier one. Both may be join inputs (INNER, LEFT, CROSS);
hash joins and WHERE pushdown apply, index seeks do not. `WITH RECURSIVE` and
`LATERAL` are refused.

### Views: a SELECT saved under a name (added 2026-12-22 PT)

`VIEW ADD` keeps a SELECT under a name in the current workspace. SQLsel then
reads that name like a table:

```text
VIEW ADD HONORS AS SELECT SID, LNAME, GPA FROM STUDENTS WHERE GPA >= 3.5
SQLSEL SELECT LNAME FROM HONORS ORDER BY LNAME
VIEW LIST
VIEW SHOW HONORS
VIEW DROP HONORS
```

- A view holds no rows. It runs again for each statement that reads it, once per
  statement, so it always shows the tables as they are now. SQLsel says so:
  `SQLSEL: view HONORS run once -- 12 row(s), kept in memory for the statement.`
- It can be filtered, joined, grouped, used in a subquery, and read by another
  view. A view that would read itself is refused by name.
- It is read-only. INSERT, UPDATE and DELETE on a view are refused; change the
  table it reads.
- `VIEW ADD` refuses the name of a view or open table that is already there. If
  a table of that name is opened later, SQLsel reads the table and says so. A
  WITH name in the statement wins over a view.
- `VIEW ADD` does not run the SELECT. It warns when a table is not open, and a
  misspelled column shows when the view is read.
- It belongs to one workspace. `WORKSPACE CLOSE` removes it, `WORKSPACE SAVE`
  writes it with the workspace, and `WORKSPACE LOAD` brings it back.
- `DESCRIBE VIEW <name>` says which columns it returns, with their types, widths
  and the table field each one comes from. It runs the view once.
- ODBC, JDBC and the server do not see views.

### Dates with a time, to the millisecond (added 2026-12-22 PT)

A datetime (`T`) field holds UTC, to the millisecond. It shows as
`20240115120000`, or `20240115120000.250` when the milliseconds are not zero.
In SQLsel you can also write it the usual SQL way:

```text
SQLSEL COUNT(*) FROM EVENTS WHERE STAMP >= '2024-01-15 12:00:00.250'
SQLSEL INSERT INTO EVENTS (ID,STAMP) VALUES (7,CURRENT_TIMESTAMP(3))
```

- A date (`D`) field compared with text that holds a date and a time counts as
  midnight of its day, so `DUE <= '2024-12-31 23:59:59'` keeps December 31.
  Before 2026-12-31 such a comparison could keep the wrong rows. A date and time
  that is not on the calendar is refused.
- `CURRENT_TIMESTAMP` and `UNOW()` give the UTC time in whole seconds.
  `CURRENT_TIMESTAMP(3)` and `UNOW(3)` add the milliseconds.
- A value with finer digits is rounded to the nearest millisecond when it is
  stored. An import counts those: `IMPORT: 3 value(s) rounded to the nearest
  millisecond in STAMP`.
- A comparison does not round, so `= '2024-01-15 12:00:00.2505'` matches nothing.
- An offset is converted to UTC, with or without a blank before it:
  `'2024-01-15 12:00:00 +02:00'` is stored as 10:00.

## 8. INSERT, UPDATE, and DELETE

In native mode, use the SQLSEL prefix:

```text
SQLSEL INSERT INTO STAFF (ID,NAME,SALARY,ACTIVE)
       VALUES (10,'ALPHA',100.00,.T.),(11,'BETA',125.00,.T.)

SQLSEL UPDATE STAFF
       SET NAME = UPPER(NAME), SALARY = SALARY + 5
       WHERE ID = 10

SQLSEL DELETE FROM STAFF WHERE ID = 11
```

INSERT requires an explicit field list. UPDATE and DELETE require an explicit,
nonempty WHERE predicate. This is a safety rule: a whole-table change must be
expressed through a deliberately different house operation, not by omitting a
clause accidentally.

When an UPDATE or DELETE names a column in double quotes, it says so before it
writes: `SQLSEL: "SALARY" read as the column SALARY.` (2026-12-24, section 3).

SQLsel validates field type, width, decimals, logical syntax, and date shape
through the same storage gate used by REPLACE. INSERT ends at the existing
`appendBlank()` storage primitive during COMMIT. UPDATE and DELETE likewise use
the existing change flags and commit machinery. SQLsel does not maintain a
second physical write implementation.

DELETE marks matching xBase records deleted. It does not PACK the table.
RECALL can unmark a record according to the normal xBase rules.

Outside an explicit SQL transaction, each DML statement is atomic for its one
target table and commits automatically through TableBuffer and the write-ahead
journal (TBJ1 when this chapter was first verified; TBJ2 as of 2026-09-23).

One more refusal joined this path on 2026-09-07 (AIF-156) and it is doctrine,
not a parser limit: **a declared PRIMARY key cannot be written by INSERT or
UPDATE.** A primary key is minted when the row is created and never edited
afterwards, which is what makes it unique without a duplicate search. INSERT
a row without its key and the engine mints it at append; supply a value for
the key column, or UPDATE one, and the whole statement refuses with the field
named -- before the append, so a refusal leaves no blank row behind. The same
policy covers `IMPORTSQL FILE` (2026-09-23): a source file's key column is
never imported into the house key; import it as an ordinary data column.

## 9. Explicit transactions

Explicit SQL transactions require SQL mode:

```text
SET MODE SQL
BEGIN TRANSACTION
UPDATE STAFF SET SALARY = SALARY + 5 WHERE DEPT = 'ENG'
INSERT INTO STAFF (ID,NAME,SALARY,ACTIVE) VALUES (12,'GAMMA',90.00,.T.)
COMMIT
SET MODE NATIVE
```

Use `ROLLBACK` instead of `COMMIT` to discard the staged changes.

The first DML statement takes the target table fence and opens a private
TableBuffer/WAL scope (TBJ2 as of 2026-09-23). Later DML in the transaction
reads its own inserts, updates, and deletes. A SQLsel SELECT issued before
COMMIT deliberately remains a committed-truth view; it does not overlay the
pending DML buffer.

**Corrected 2026-12-06 (WM-5, AIF-177, owner option D3-1).** A SELECT inside
an explicit SQL transaction now sees that transaction's own staged inserts,
updates and deletes, folded in by the same reader that DML uses; single-table
SELECT, two-table joins and DML all read through it. A two-table join over
staged rows routes through the multi-join executor, so RIGHT and FULL over
staged rows refuse. Outside a transaction, and under native `TABLE BUFFER ON`,
SELECT still reads committed truth.

The transaction is atomic for one target table. A statement targeting a second
table refuses because x64base does not claim cross-table atomic commit across
DBF, memo, and index stores. Changing out of SQL mode also refuses while a SQL
transaction is active, so native COMMIT cannot bypass SQLsel's state.

**The paragraph above was true when written and is left standing; it stopped
being true on 2026-09-11 (AIF-160).** An explicit transaction may now span
SEVERAL tables. Each target prepares its own buffered work, and a single
group-log row -- the engine's own ledger, written as one durable append --
decides them all: a crash before that row lands leaves NONE of the tables
applied, and recovery after it applies every one. So cross-table atomicity is
now claimed, precisely and only at that group-decision boundary; the mode-exit
refusal still holds while a transaction is active. The GRPMINT arm in the
default suite proves the decision row and both members on every REGRESSION ALL.

If COMMIT cannot clear the buffered work, the transaction remains available
for retry or rollback. A caller-owned table lock remains owned by the caller.

**A failed line in a script (added 2026-12-25 PT, owner "Refuse the save").** A
statement that fails undoes only itself, and the transaction stays open. At the
prompt you see the message and choose `COMMIT` or `ROLLBACK`. A script cannot
choose, so in a script (`--script` or `DOTSCRIPT`) `COMMIT` refuses after a
failed line, rolls the whole transaction back and names the first failure:

```text
SQLSEL: COMMIT refused -- a line in this transaction failed, so it was rolled back and nothing was saved.
SQLSEL: first failure -- SQLSEL: ...
```

- `SET TXNABORT OFF` (or `DOTTALK_TXN_ABORT=0` at startup) saves the lines that
  worked, as before. The default is `ON`.
- A refused `SELECT` does not count, because it changes nothing. Neither does an
  UPDATE that matches no row, because that is not an error.
- With `STOP_ON_ERROR ERROR` the script stops at the failed line instead, and
  the transaction it opened is rolled back. Use it as well: if `BEGIN` itself is
  misspelled there is no transaction to refuse, and only `STOP_ON_ERROR` stops
  the lines after it from being saved one by one.
- ODBC and JDBC programs see each error themselves and are unchanged.

Evidence: spec `TXN_ABORT`; `src/tests/test_half_saved_transaction_cli.py`.

### 9a. Write locks: rows first, then the whole table (added 2026-12-21 PT)

Two writers can change the same table at the same time. Since 2026-12-19 a
SQLsel UPDATE or DELETE locks only the rows it stages, each with its own lock
file beside the table (`<table>.dbf.lock.<recno>`). Another writer may change
other rows meanwhile, and an edit of a row someone else holds is refused with
HYT00 (that statement only; the transaction stays open). INSERT takes no row
lock: the new row is numbered when it commits. `DOTTALK_ROW_WRITE_LOCKS=0`
goes back to one write lock for the whole table.

A lock file is not free. Measured on Grimwood (Windows, 2026-12-21 PT): each
row lock costs about 5.4 ms, so a 10,000-row UPDATE spent 55.3 s on its locks.
On Linux the same lock costs about 35 microseconds.

**Lock escalation.** When one transaction's row locks on a table would reach
N rows, it locks the whole table instead (the table write intent) and removes
its row lock files. The same 10,000-row UPDATE then took 0.85 s on Grimwood.
While it holds the table, other writers on that table are refused (40001, as
for `LOCK TABLE`; in a manual transaction that rolls their transaction back)
until it commits or rolls back. Readers still read. If another writer already
holds rows or is committing on that table, the transaction cannot take the
whole table: it keeps its row locks and tries again once its count has
doubled. Other databases do the same; SQL Server, whose locks live in memory,
escalates at about 5,000.

| Setting | Effect |
|---|---|
| `SET LOCKESCALATE` / `SET LOCKESCALATE STATUS` | Shows N and whether it was set or is the default |
| `SET LOCKESCALATE TO <rows>` | Escalate at that many row locks per table per transaction (0..100000000) |
| `SET LOCKESCALATE TO OFF` (or `TO 0`) | Never escalate: row locks only |
| `SET LOCKESCALATE TO DEFAULT` | Back to `DOTTALK_ROW_LOCK_ESCALATE`, else 100 |
| env `DOTTALK_ROW_LOCK_ESCALATE=<rows>` (`0`/`OFF`) | The value before any SET; read when a transaction starts on a table |

The default is **100** (owner 2026-12-21 PT). At 5.4 ms a row that caps the
lock cost of a statement near half a second on Windows, while edits of a few
rows (a grid, a form, ODBC clients) keep row-level sharing. The setting is for
the whole process, like `SET REPROCESS`. For one-user bulk work, `LOCK TABLE`
before the statements is still the plainest choice: SQLsel uses the caller's
lock and takes no row locks at all.

Evidence: spec `LOCK_ESCALATE`; `uidef_two_client_test --row-locks` S10a/S10b
(two writers); `tools/checks/pr/Check-LOCKESC-Windows.ps1` (the Windows sweep);
lane doc `docs/maintenance/lanes/record_locks/RECORD_LOCKS_SCOPE_V1.md`, R5.

### 9b. The same locks for REPLACE under TABLE ON (added 2026-12-28 PT)

`TABLE ON` lets changes wait in memory until `COMMIT`. Each changed record is
locked when it is changed and stays locked until `COMMIT` or `ROLLBACK`, so
two programs cannot work out a value from the same old one:

| Program 1 | Program 2 |
|---|---|
| `TABLE ON` | |
| `REPLACE A WITH A + 1` (10 becomes 11) | |
| | `REPLACE A WITH A + 1`: "record is locked (lock exists (held by process 4647))" |
| `COMMIT` (11 is saved) | |
| | `REPLACE A WITH A + 1` (12) |

- `REPLACE`, `MULTIREP`, `CALCWRITE` and `DELETE` do this by themselves. The
  second program waits as long as `SET REPROCESS` says (one second unless
  changed), then is refused and told who holds the lock.
- `REPLACE ALL` and other many-record forms lock all their records first. If
  one is held, nothing is changed. Past `SET LOCKESCALATE` records they take
  the table lock instead, as in 9a.
- A repeated calculation counts on: `REPLACE A WITH A + 1` twice before
  `COMMIT` adds 2. `? A` and `LIST` show the saved value until `COMMIT`.
- `UNLOCK` keeps a lock that protects a waiting change, and says so. A `LOCK`
  you took yourself stays after `COMMIT` until you `UNLOCK`.
- If something that ignores locks changed the record anyway, `COMMIT` is
  refused, writes nothing and keeps your changes. `ROLLBACK`, then redo them.
- When a program crashes, its locks are cleared by the next program on the
  same computer that needs them. A lock from another computer is never
  cleared by itself.

Evidence: `src/tests/test_two_program_writes_cli.py`; lane doc
`docs/maintenance/lanes/record_locks/TABLE_ON_LOCKS_V1.md`.

### 9c. SAVEPOINT and ROLLBACK TO under TABLE ON (added 2026-12-29)

A savepoint is a named point in the changes that wait for `COMMIT`.
`ROLLBACK TO` goes back to it and leaves the older changes waiting:

| Command | A that waits |
|---|---|
| `TABLE ON` | |
| `REPLACE A WITH 11` | 11 |
| `SAVEPOINT first` | 11 |
| `REPLACE A WITH 12` | 12 |
| `SAVEPOINT second` | 12 |
| `REPLACE A WITH 13` | 13 |
| `ROLLBACK TO second` | 12 |
| `ROLLBACK TO first` | 11 |
| `COMMIT` | 11 is saved |

- Each table (work area) has its own savepoints. `SAVEPOINT` alone lists
  them, and `TABLE BUFFER DUMP` shows every version that waits.
- `ROLLBACK TO` keeps the savepoint, so you can go back to it again. Later
  savepoints are forgotten. A name used again moves to the new point.
- `REPLACE`, `MULTIREP`, `CALCWRITE`, `DELETE` and `APPEND` are undone. A
  record with no change left is unlocked for other programs.
- `COMMIT`, `ROLLBACK` and closing the table end the savepoints. A refused
  `COMMIT` keeps them.
- A savepoint needs every version of a value, so the first one turns
  `TABLE BUFFER HISTORY` on until `COMMIT` or `ROLLBACK`.
- These are native commands. In SQL mode `SAVEPOINT` is refused, and ODBC and
  JDBC refuse it too: a SQL transaction has no savepoints yet.

Evidence: `src/tests/test_savepoint_cli.py`.

## 10. Blanks, NULL, and memo fields

A field declared `NULL` at `CREATE` (x64 tables since AIF-169 P1, VFP-flavor
tables via `_NullFlags`) stores SQL NULL. Every other field stores typed blanks
only, and a blank is a value, never NULL. This rule is why aggregate blank
handling and outer-join absence are explicit rather than implicit conversions.

In DML (AIF-169 P3b, 2026-11-29), `NULL` -- written literally, or computed, as by
a CASE with no match -- stores NULL in a field declared `NULL`, and refuses in any
other field, naming it. An INSERT that does not name a nullable column stores
NULL there; a column not declared `NULL` that an INSERT does not name stays
blank.

Memo-field DML ships since 2026-12-05 (WM-10, AIF-177) and refused before that.
A SQL write into an x64 object-id memo (`M(8)`) is copy-on-write: the text
becomes a NEW memo object, the row is staged to point at it, and the memo store
is synced before the commit decision, so a rollback or a crash before the
decision leaves the row on its old object (the new one is an orphan). Refused
with `0A000`: a token memo (`M(16)`, the workspace catalog's kind), a value that
is an engine container header, and a memo on a non-x64 table. A binary memo
takes only a byte value, which the ODBC driver supplies from a binary
parameter; the CLI has no byte literal, so it refuses there. Which old versions
are kept is ruled per payload (MW5, 2026-12-05): containers and `M(16)` catalog
memos keep every version, plain text and binary memos keep the current one by
default.

These are deliberate boundaries, not parser omissions:

| Request | Current result |
|---|---|
| ordinary DBF blank | stored typed blank value |
| outer-join missing side | transient ProducedAbsent / UNKNOWN |
| INSERT or UPDATE with NULL, field declared NULL | stores NULL |
| INSERT or UPDATE with NULL, any other field | refused, naming the field |
| INSERT or UPDATE of text into an x64 `M(8)` memo | written copy-on-write (2026-12-05) |
| INSERT or UPDATE of a token memo, container or non-x64 memo | refused `0A000` |
| native REPLACE of memo text | continues through native memo machinery |

## 11. Refusals that protect correctness

Common corrective results include:

- table not open in the current workspace: switch/open the intended workspace;
- ambiguous column: qualify it with the table alias;
- a qualifier that names no FROM table (`SELECT zzz.CUST_ID ... FROM customers c`):
  over one table, a qualifier must be that table's alias (given with or without
  AS) or its own name. Spec SQLSEL_QUALIFIER pins the refusal on every path
  (select, expression, aggregate, GROUP BY, ORDER BY, correlated subquery,
  join); from 2026-12-11 to 2026-12-12 an aggregate or expression path
  accepted any qualifier;
- a name that is not a column (`SELECT NOSUCH + 1 FROM t`,
  `WHERE NOSUCH + 1 > 0`, `SUM(NOSUCH * 2)`): refused before any row is read,
  so an empty table refuses too (`column 'NOSUCH' was not found in t.`).
  Until 2026-12-12 arithmetic read an unknown name as 0 and returned rows.
  A blank N field still reads as 0. Spec EXPR_UNKNOWN_NAME;
- a double-quoted word that is no column and has no column beside it
  (`WHERE "SLA" > 250`): correct the name, or write text in single quotes;
- incompatible set columns: align arity and TupleRow types;
- scalar subquery returned more than one row: make it scalar deliberately;
- RIGHT/FULL in a multi-join chain: use a two-table form or materialize a stage;
- second DML target inside one transaction: this REFUSED until 2026-09-11 and
  is now supported -- the group commit decides all targets as one (section 9);
- INSERT or UPDATE writing a declared PRIMARY key: keys are minted at append
  and never written -- omit the key column and let the engine mint it;
- DML NULL into a field not declared NULL, or a memo write into a token
  memo, a container or a non-x64 memo: use a typed value,
  declare the field `NULL`, or use the native memo workflow;
- UPDATE or DELETE without WHERE: supply an explicit predicate;
- table-buffer capacity exceeded: reduce the transaction batch;
- lock contention: let the competing owner finish, then retry.

Do not recover from a refusal by weakening the query until it merely runs. Read
the message, preserve the intended semantics, and change the data preparation
or statement shape deliberately.

## 11a. Parallel read-only scans (added 2026-09-23; AIF-168, 2026-09-22)

Single-table read-only scans can be partitioned across worker threads:

```text
SET PARALLEL 8        exact worker count
SET PARALLEL ON       compiled default (8; movable with SET PARALLEL DEFAULT <n>)
SET PARALLEL OFF      serial (the startup default)
SET PARALLEL STATUS   current setting
```

The partitioning is by recno range and the statement reports its access path
(`parallel (workers=N, rows=R, recno-range partitions)`), so the evidence is
in the transcript like every other path report. Answers are proven identical
to serial by a differential spec in the default suite (SQLSEL_PARALLEL:
OFF==ON pairs, deleted-row exclusion across partition seams, worker clamping).
The engine DECLINES parallelism and says so -- small tables (under 2000 rows)
and subquery predicates scan serial with the reason printed. DML, joins and
transactions are untouched; this is a read-side feature only. Measured on the
1M-row fixture: the reference function-WHERE fell from 46.6s serial to 2.08s
at 12 workers. Full treatment -- worker-count curve, decline rules, and why
it was slow -- in the [Performance chapter](performance.md).

## 11b. Answers from the column copy (added 2026-12-22 PT)

`BUILDCOL` writes a column copy of the open table (`<table>.xcol`): every
field stored column by column in blocks of 8,192 rows, numbers as doubles,
with each block's smallest and largest value. Under `SET COLUMNAR AUTO` (the
default) SQLSEL answers some one-table statements from the copy instead of
reading every row, with the same answer:

- `COUNT(*)`, and `COUNT` / `SUM` / `AVG` / `MIN` / `MAX` of bare N and F
  fields (D: `COUNT`, `MIN`, `MAX`);
- `SUM` and `AVG` of `+ - * /` over N and F fields and numbers, such as
  `SUM(PRICE * (1 - DISC))`. Over N fields and without a division the total is
  exact, as by rows; a value of more than 15 digits sends the statement to the
  rows;
- `GROUP BY` of bare N, F, D and C fields, with `HAVING`, `ORDER BY`, `LIMIT`
  and `DISTINCT` working on the group rows as before.

```text
USE LINEITEM
BUILDCOL
BUILDCOL TRACE ON
SQLSEL L_RETURNFLAG, COUNT(*), SUM(L_EXTENDEDPRICE * (1 - L_DISCOUNT))
       FROM LINEITEM WHERE L_SHIPDATE <= DATE '1998-09-02'
       GROUP BY L_RETURNFLAG ORDER BY L_RETURNFLAG
```

`BUILDCOL TRACE ON` prints one line per statement, `XCOL: SQLSEL aggregate
read from the column copy (S of B blocks skipped, U decided row by row, N
group(s))`, or `not read from the column copy (<reason>)`. Whenever the copy
cannot be sure of the row path's answer, the whole statement reads the rows.
That happens for a function call inside an aggregate, a NULL operand, a blank
or text-that-looks-like-a-number GROUP BY key (on the rows `'0012'` and `'12'`
are one group), an expression key, more than 10,000 groups, a join, staged
rows in a transaction, or a stale copy. A date constant in WHERE may be
written `DATE '1998-09-02'` or `CTOD('1998-09-02')`.

Measured on Linux over TPC-H-derived lineitem at SF1 (6.0 million rows): Q01
took 3.2 s from the copy and 32.1 s from the rows, with peak memory of 19 MB
and 5.1 GB. Q06 took 0.75 s and 13.8 s. `SET COLUMNAR OFF` always reads rows.
`DROPCOL` removes the copy. After writes, `MERGECOL` refreshes it. How it
works, with a worked block:
`docs/maintenance/lanes/columnar_storage/COLUMN_COPY_BATCHES_EXPLAINED_V1.md`.

## 12. Current development capability boundary

| Capability | State |
|---|---|
| typed column and expression projection | implemented |
| WHERE with fail-closed parsing | implemented |
| multi-column ORDER BY and LIMIT | implemented |
| multi-key ORDER BY over GROUP BY results, ordinals, typed keys, Top-N | implemented (2026-12-10) |
| single-table ORDER BY ... LIMIT riding an active CDX tag (N, F, I, B, Y, D) | implemented (2026-12-10) |
| ORDER BY ... NULLS FIRST / NULLS LAST | implemented (measured 2026-12-06) |
| two-table INNER/LEFT/RIGHT/FULL/CROSS | implemented |
| self-join and composite ON | implemented |
| INNER/LEFT/CROSS join chains | implemented |
| comma joins (`FROM A, B WHERE A.X = B.X`) | implemented; WHERE equalities become join conditions (2026-12-11) |
| GROUP BY ROLLUP with GROUPING() | implemented (2026-12-11) |
| window functions: RANK, DENSE_RANK, ROW_NUMBER, SUM/AVG/MIN/MAX/COUNT OVER (...) | implemented (2026-12-12) |
| GROUP BY CUBE / GROUPING SETS, LAG/LEAD, sliding window frames | refused |
| quoted table names and qualifiers, `\|\|` text join, a literal beside COUNT(*) | implemented (2026-12-21) |
| a double-quoted column name without a qualifier (`"NAME"`) | implemented (2026-12-24); names with spaces are not |
| CAST, SUBSTRING, STDDEV_SAMP / VAR_SAMP, quoted aliases, `*` beside other items | implemented (2026-12-11) |
| RIGHT/FULL JOIN with a derived table or WITH name | implemented (2026-12-12) |
| RIGHT/FULL inside a join chain | refused |
| outer-join UNKNOWN semantics | implemented |
| CDX-assisted two-table equi-join | implemented and path-reported |
| DISTINCT and UNION/UNION ALL/INTERSECT/EXCEPT | implemented |
| GROUP BY, HAVING, COUNT/SUM/AVG/MIN/MAX | implemented |
| aggregate over an expression, e.g. `SUM(GPA+1)` | implemented (measured 2026-12-06) |
| scalar/IN/NOT IN/EXISTS/NOT EXISTS subqueries | implemented |
| correlation to a single-table outer scope | implemented and counted |
| correlation to a joined outer scope | implemented (2026-12-11) |
| derived tables in FROM and non-recursive WITH | implemented, kept in memory per statement (2026-12-11) |
| views: `VIEW ADD <name> AS SELECT ...`, read-only, per workspace | implemented, and saved with the workspace (2026-12-22) |
| WITH RECURSIVE, LATERAL | refused |
| INSERT/UPDATE/DELETE | implemented through house write machinery |
| write to a declared PRIMARY key | refused; keys are minted at append (2026-09-07) |
| autocommit DML | implemented, one target table |
| BEGIN/COMMIT/ROLLBACK | implemented in SQL mode; MULTI-TABLE via group commit (2026-09-11; read "one target table" here before that date) |
| parallel read-only scans (SET PARALLEL) | implemented, OFF by default, differential-proven (2026-09-22) |
| duplicate table names in simultaneous workspaces | current-workspace scoped |
| workspace-qualified table syntax | not implemented |
| stored SQL NULL | in fields declared NULL; read and written by SQLsel (AIF-169 P3a/P3b, 2026-11-29) |
| memo-field SQLsel DML | x64 `M(8)` text memos written copy-on-write (2026-12-05); token memos, containers and non-x64 memos refused |
| SELECT inside an explicit transaction | sees the transaction's staged rows (2026-12-05, WM-5) |
| cross-table write atomicity | claimed at the group-commit decision row, explicit transactions only (2026-09-11; "not claimed" before that date) |
| cost-based optimizer or EXPLAIN | not implemented |

## 13. Maintainer verification

The SQLsel regression fixtures are executable specifications. Where SQLite can
act as a referee, validators compare marked x64base and SQLite result blocks and
fail closed on missing output. Separate assertions pin access-path reports,
cursor restoration, lock behavior, transaction evidence, and refusal text.

Run the focused gates from a clean enough runtime session:

```text
REGRESSION RUN SQLMODE_SMOKE
REGRESSION RUN SQLSEL_SELECT_V1
REGRESSION RUN SQLSEL_INNER_JOIN
REGRESSION RUN SQLSEL_JOIN_EDGES
REGRESSION RUN SQLSEL_LEFT_JOIN
REGRESSION RUN SQLSEL_JOIN_FAMILY
REGRESSION RUN SQLSEL_SET_OPS
REGRESSION RUN SQLSEL_AGGREGATES
REGRESSION RUN SQLSEL_SUBQUERIES
REGRESSION RUN SQLSEL_ADVANCED_JOIN
REGRESSION RUN SQLSEL_BUFFER_VIS
REGRESSION RUN SQLSEL_QUOTED_COLUMN
REGRESSION RUN EVALDIFF
REGRESSION RUN SQLSEL_DML
REGRESSION RUN SQLSEL_WORKSPACE
REGRESSION RUN SQLSEL_PARALLEL
```

(SQLSEL_PARALLEL and SQLMODE_SMOKE joined the DEFAULT suite in September
2026, so a plain REGRESSION ALL now runs them; the explicit forms above still
work for a focused check.)

The DML and workspace fixtures are self-erasing. The workspace fixture mints
catalog rows and therefore must run inside the regression catalog bracket, not
as an unguarded copied script.

Parity is not correctness. EVALDIFF pins exact truth-table counts so two
evaluators cannot agree on the same wrong answer and call that green. The JOIN
gates compare row answers and access paths separately. Mutation runs have also
shown that changing an oracle row makes the DML and workspace validators fail.

## Quick working checklist

1. Open every source or target table before entering SQL mode.
2. Switch to the workspace that owns those areas.
3. Use aliases and qualify names in joins.
4. Read fence, access-path, aggregate-blank, subquery-evaluation, and LIMIT
   reports; they are part of the statement evidence.
5. Outside a transaction SELECT sees committed truth; inside an explicit SQL
   transaction SELECT and DML both see that transaction's staged writes
   (2026-12-05, WM-5; graded against SQLite by SQLSEL_DML). Per source,
   RIGHT/FULL joins over staged rows refuse; not runtime-proven here.
6. Treat `<UNMATCHED>` as produced outer-join absence, not stored NULL.
6a. Never supply a declared PRIMARY key's value in INSERT or UPDATE -- omit
    the column and the engine mints it at append (2026-09-07).
7. An explicit transaction may span several tables (2026-09-11); one COMMIT
   decides them all, so batch related changes into one transaction on purpose.
8. COMMIT or ROLLBACK before leaving SQL mode.
9. Per source (`SQLSEL USAGE`, WM-10, 2026-12-05), SQLsel writes text into
   x64 `M(8)` memos copy-on-write, and token memos (`M(16)`), engine
   containers and non-x64 memos refuse `0A000`; use native REPLACE for those.
   Not runtime-proven in the dev-42 evidence.
10. Check `SQLSEL HELP` on the exact executable you are running.
