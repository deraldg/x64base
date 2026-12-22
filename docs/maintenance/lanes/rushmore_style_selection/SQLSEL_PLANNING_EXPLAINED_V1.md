# SQLSEL planning, explained (V1)

A teaching document: what happens between typing an `SQLSEL SELECT ...` and seeing the rows. It
is written for a reader who knows SQL but has not read `src/cli/sqlsel_statement.cpp`. It
follows two real statements step by step. The companion document,
[INDEX_ASSISTED_SELECTION_EXPLAINED_V1.md](INDEX_ASSISTED_SELECTION_EXPLAINED_V1.md), explains
the index part (the Rushmore-style technique, credited there to the Fox Software development team led by Dr. David Fulton, and to Microsoft) in
more depth.

Date: 2026-12-21 (Pacific). Lane: index-assisted selection, DEV_QUEUE DQ-0212. Builds on
the developer manual chapter `docs/manuals/developer/dev/dev-42-sqlsel-internals.md` (the
reference, with function names) and the research note "How SQLsel chooses its access paths"
(2026-12-16). This document is the plain-words tour; dev-42 is the map.

## 1. The short version

SQLSEL is a relational engine of its own that sits on xBase tables. It does not translate SQL
into LIST, LOCATE or SKIP. It reads records by number, uses tags only to find record numbers, and
runs its own joins, grouping and sorting in memory.

It plans by rules, not by cost: the shape of the statement picks the code path, and a few fixed
limits (for example "an index range may return at most max(1,000, a quarter of the table)")
decide between two paths. There is no statistics table and no plan tree yet. What it does have is
a line of output for each choice it made, which is how the walk-throughs below can show the plan.

## 2. The stages

```mermaid
flowchart TD
    A["Statement text"] --> B["Dispatch: INSERT, UPDATE, DELETE, transaction verbs, or a SELECT"]
    B --> C["Split set operations: UNION, INTERSECT, EXCEPT"]
    C --> D["Rewrite steps: WITH and derived tables materialized, uncorrelated subqueries run once and written in as literals"]
    D --> E{"Shape of the SELECT"}
    E -- "one table" --> F["Single-table path"]
    E -- "GROUP BY or an aggregate" --> G["Aggregate path"]
    E -- "JOIN" --> H["Join path"]
    F --> I["Read rows: WHERE seek or full read"]
    G --> I
    H --> J["Read each source: pushdown filter, seek or full read; then join"]
    I --> K["Test the whole WHERE on every row"]
    J --> K
    K --> L["Group, then HAVING"]
    L --> M["ORDER BY: sort, or ride a tag when LIMIT allows"]
    M --> N["LIMIT, then project the select list"]
```

Each box is ordinary C++ in `sqlsel_statement.cpp`. "Rewrite steps" is a real feature: some SQL
features are handled by rewriting the statement into a simpler one before it runs. That is simple
to build, but it is also why a few features cost more than they should (step 2 of the clarity
order removes the per-row text rewrite for function calls in FOR conditions, DQ-0211).

## 3. Walk-through 1: one table, two indexed conditions, a sort and a limit

Table TEACHORD, 10,000 rows, tags on CUST, AMT and ODATE (setup in section 6).

```
SQLSEL SELECT ID, CUST, AMT FROM TEACHORD WHERE CUST = 'C7' AND AMT > 90 ORDER BY AMT DESC LIMIT 3
```

What the engine printed:

```
SQLSEL: WHERE access path -- CDX seek (tag=AMT, range=>90; tag=CUST, key='C7', candidates=100).
ID | CUST | AMT
57 | C7 | 99.00
157 | C7 | 99.00
257 | C7 | 99.00
3 row(s) selected.
SQLSEL: LIMIT reached; 97 more row(s) available.
SQLSEL: ORDER BY AMT DESC -- materialized sort over 100 matching row(s).
```

Step by step:

1. **Dispatch.** The text starts with SELECT and has a top-level FROM, so it is a SELECT. No
   JOIN, no GROUP BY: the single-table path.
2. **Find the table.** SQLSEL reads open work areas. TEACHORD is open, so its area is used and
   the cursor is put back when the statement ends.
3. **Compile the WHERE once** into an expression tree.
4. **Plan the WHERE seek.** The WHERE is split at its top-level ANDs into `CUST = 'C7'` and
   `AMT > 90`. Each term has a tag named after its field, kept current on every write.
   - `AMT > 90` walks the AMT tag from 90 up: 1,000 record numbers (the walk includes 90 itself;
     step 6 drops those), under the limit of 2,500.
   - `CUST = 'C7'` reads one key: 200 record numbers.
   - The two lists are intersected: 100 record numbers. That is the `candidates=100` in the line.
5. **Read only the candidates**, in record-number order, skipping deleted rows (SQL never sees
   deleted rows, whatever SET DELETED says).
6. **Test the whole WHERE on each of the 100.** All 100 pass here. The seek is allowed to bring
   extra rows (for example `AMT > 90` walks from 90 inclusive) because this test removes them.
7. **ORDER BY.** Here the 100 rows are sorted in memory, keeping only the top 3 (Top-N). In other
   shapes SQLSEL can instead "ride" a tag on the ORDER BY field in key order and stop after 3
   rows; dev-42 section 6 lists when.
8. **LIMIT and project.** Three rows are printed, and the line after them says 97 more matched.

```mermaid
sequenceDiagram
    participant Q as SQLSEL
    participant P as Probe (index_assist)
    participant T as Table
    Q->>P: AMT > 90 on tag AMT
    P-->>Q: 1,000 record numbers
    Q->>P: CUST = 'C7' on tag CUST
    P-->>Q: 200 record numbers
    Q->>Q: intersect: 100
    Q->>T: read 100 rows by number
    T-->>Q: rows
    Q->>Q: test full WHERE, sort top 3, project
```

## 4. Walk-through 2: a join with a filter, grouped and ordered

```
SQLSEL SELECT C.REGION, SUM(O.AMT) AS TOTAL
  FROM TEACHORD O JOIN TEACHCUS C ON O.CUST = C.CUST
  WHERE O.ODATE >= DATE '2020-02-01' AND O.ODATE <= DATE '2020-02-10'
  GROUP BY C.REGION ORDER BY TOTAL DESC
```

What the engine printed (one line per choice):

```
SQLSEL: INNER JOIN read transaction -- table fence (TEACHCUS -> TEACHORD).
SQLSEL: INNER JOIN access path -- nested-loop scan (outer=10000 row(s), inner=50 row(s)).
SQLSEL: WHERE pushdown -- O: 280 of 10000 row(s) kept before the inner side was read (2 condition(s)); the full WHERE still decides every joined row.
SQLSEL: INNER JOIN inner rows read once (50 row(s)); scan offered only the ON-key bucket (280 candidate(s) over 280 outer row(s)).
SQLSEL: aggregate ORDER BY TOTAL DESC -- materialized sort over 2 group(s).
SQLSEL: aggregation produced 2 group row(s) from 280 source row(s).
C.REGION | TOTAL
EAST | 6940.00
WEST | 6840.00
```

Step by step:

1. **Read fence.** Both tables are read under one read transaction, so a writer cannot change one
   table between the two reads.
2. **Pushdown.** The two WHERE terms name only O, so they are applied to TEACHORD while it is
   read, before the join: 280 of 10,000 rows are kept. In this two-table path the filter runs on
   rows that were read; there is no index seek line. (Join chains of three or more tables can read
   a source through the WHERE seek; see dev-42 section 6.)
3. **Inner side read once.** TEACHCUS (50 rows) is read once and bucketed by the ON key, so each
   of the 280 outer rows looks only at the rows with its CUST. The second plan line names the
   general method; the fourth line says the bucket form was used.
4. **The full WHERE again** on each joined row, as in walk-through 1.
5. **Group** by REGION with a hash table: 2 groups from 280 joined rows.
6. **ORDER BY** the 2 group rows in memory.

```mermaid
flowchart LR
    O["TEACHORD: 10,000 rows"] -- "pushdown: ODATE in range" --> O2["280 rows"]
    C["TEACHCUS: 50 rows"] -- "read once, bucket by CUST" --> CB["buckets"]
    O2 --> J["join on CUST"]
    CB --> J
    J --> W["full WHERE re-test"]
    W --> G["hash GROUP BY REGION: 2 groups"]
    G --> S["sort by TOTAL DESC"]
```

## 5. Rules worth remembering

- **The index narrows, the WHERE decides.** Every candidate is tested against the whole WHERE.
  This is why a skipped or partial seek can make a query slower but never makes it wrong.
- **Top-level AND terms seek, and so does an OR whose every side can.** Since step 4b
  (DQ-0213, 2026-12-22) `WHERE N = 5 OR N = 7` seeks each side and unions the two record lists:
  `CDX seek ((tag=N, key=5) OR (tag=N, key=7), candidates=200)`. Each side is planned as its own
  AND list, so a side may be `A = 1 AND B > 2`. If one side cannot seek (`N = 5 OR C = 'A'` with
  no tag on C), a row could pass through that side, so the whole OR is read from the table. The
  union counts against the same cost limit. `NOT IN` and anything inside a function call are
  still answered by reading rows. `DOTTALK_SQLSEL_OR_SEEK=0` restores the old rule (an OR never
  seeks). 1 million rows, cloud build: `COUNT(*) WHERE N = 5 OR N = 7 OR N = 9` 1.5 s to 0.004 s.
- **SQLSEL picks the tag by field name**, not the user's active order, and puts the user's tag
  back afterwards. Two places can still depend on the active order: the two-table join's inner
  probe, and the ORDER BY ride (which can also pick a tag named after the ORDER BY field, PR 541).
- **Deleted rows are never part of an SQL result.**
- **The plan is printed after the run, not before.** There is no EXPLAIN yet. The seek line
  prints whenever a tag was used. With `SET OPTIMIZE REPORT ON` (DQ-0212), a WHERE that did not
  seek, or left a term out, also says why, in plain words:

  | WHERE | Report line |
  |---|---|
  | `N = 5 OR C = 'A'` (C has no tag) | `no index seek: an OR is seeked only when every side can be, and one side cannot.` |
  | `B = 3` (B has no tag) | `no index seek: B has no tag named after it.` |
  | `N > 1` (3,000 rows) | `no index seek: the range on N matches more than 1000 rows (the limit is 1,000 or a quarter of the table, whichever is larger), so reading the table is cheaper.` |
  | `N = 0` | `no index seek: N = 0 is never seeked (a blank cell reads 0 but is not filed under the 0 key).` |
  | `N = 5 AND N <> 7` | the seek line, then `not used: <> on N is never seeked.` |

  Each line starts `OPTIMIZE: SQLSEL WHERE --`. Other reasons: SET INDEXTXN OFF, no
  self-maintaining index, NOT and NOT IN, BETWEEN (two comparisons seek; BETWEEN does not), LIKE,
  a negative number, a text value that reads as a number, a date written as text instead of
  `DATE '...'`, and a C tag holding a value that starts with a space.

## 6. Setup used for both walk-throughs

Run on the cloud build of `development` with PR 621, in the sandbox paths, then erased.

```
CREATE X64 TEACHORD (ID N(6,0), CUST C(8), AMT N(8,2), ODATE D)
USE TEACHORD
APPEND MANY 10000
SQLSEL UPDATE TEACHORD SET ID = RECNO(), CUST = 'C' + LTRIM(STR(MOD(RECNO(), 50))), AMT = MOD(RECNO() * 7, 100), ODATE = CTOD('2020-01-01') + MOD(RECNO(), 365) WHERE RECNO() > 0
INDEX ON ODATE TAG ODATE
INDEX ON CUST TAG CUST
INDEX ON AMT TAG AMT
SET ORDER TO 0
SELECT 7
CREATE X64 TEACHCUS (CUST C(8), REGION C(4))
USE TEACHCUS
APPEND MANY 50
SQLSEL UPDATE TEACHCUS SET CUST = 'C' + LTRIM(STR(RECNO() - 1)), REGION = CASE WHEN MOD(RECNO(), 2) = 0 THEN 'EAST' ELSE 'WEST' END WHERE RECNO() > 0
INDEX ON CUST TAG CUST
SET ORDER TO 0
```

SQLSEL has no `IIF`; use `CASE WHEN ... THEN ... ELSE ... END` (an UPDATE with IIF is refused
and rolled back, with the reason printed).

## 7. Where to look next

- dev-42 section 3 (statement flow) and section 6 (index use), with function names.
- `plan_where_seek_terms`, `materialize_where_source`, `report_where_seek`, `execute_multi_join`,
  `plan_where_pushdown` in `src/cli/sqlsel_statement.cpp`.
- The gap list for becoming a cost-based planner: the 2026-12-16 research note, section 4.
