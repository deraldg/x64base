# Exact decimal arithmetic for money (DQ-0235) -- plan V1

Status: APPROVED, steps 1 to 4 done, step 5 in review. Owner: member.derald.
Authored by member.ai.claude, 2026-12-22 PT. The owner approved the plan and
its eight rules, and the start of step 1, on 2026-12-22 PT ("approved").

## The problem

Expressions were worked out in floating point, and most decimals have no exact
floating-point value. Measured on development 84e7df7b1:

| Statement | Answered | Right |
| --- | --- | --- |
| `CAST(1.005 AS DECIMAL(9,2))`, `ROUND(1.005, 2)` | 1 | 1.01 |
| `COUNT(*) ... WHERE l_discount * 3 = 0.3` (TPC-H-derived SF0.1) | 0 | 54,593 |
| `123456789012345.67 + 0.01` | 123456789012346 | 123456789012345.68 |
| `SUM(ROUND(l_extendedprice * (1 - l_discount), 2))`, SF0.1 | 20535072317.479992 | 20535072329.05 |
| Q01 `sum_charge`, first group, SF0.1 | ...331.449267 | ...331.449234 |

DuckDB, which has exact decimals, gives the right answer to each.

## Prior art

- In the tree: `include/cli/expr/exact_number.hpp` (DQ-0250, PR 684) compares
  long numbers by their digits; `parse_scaled_1e4` in `src/xbase/field_codec.cpp`
  reads currency exactly; `field_store_validation.cpp` rounds stored text on its
  digits. Neither the Android port nor the ODBC driver did decimal arithmetic.
- Outside: SQL's DECIMAL, 38 digits in DuckDB and SQL Server; both keep division
  or its scale as a separate rule.

## Decisions already made (owner, 2026-12-22 PT)

1. Exact: N, Y and I fields, numbers as written, results of CAST AS DECIMAL. F
   and B stay floating point.
2. `+ - *`, ROUND and SUM are exact, up to 38 digits.
3. Division stays floating point, as in DuckDB. AVG divides the exact total once,
   at the end.
4. Exact with floating gives floating. CAST AS DECIMAL reads a floating value at
   15 digits, then rounds.
5. Half rounds away from zero.
6. Past 38 digits the statement refuses with a message. It never switches to
   floating point quietly.
7. Computed numbers keep at least six decimals, and show more only when the exact
   answer has more.
8. SQLSEL and FOR change together (one evaluator). `?`, CALC and REPLACE follow
   in step 4.

## Steps, one PR each, each with a Windows check script

| Step | What | State |
| --- | --- | --- |
| 1 | `+ - *`, ROUND, CAST and comparisons in SQLSEL and FOR | done (PR 746); Grimwood SF1 by rows: Q01 -2.8%, Q06 +0.7% |
| 2 | SUM and AVG by rows, with HAVING and windows | done, one PR with step 3 (PR 770); Grimwood SF1 by rows, against the engine before step 1: Q01 -19.1%, Q06 -2.5% |
| 3 | The column copy | done (PR 770; not timed on Grimwood, which has no fresh SF1 copy); joined to step 2, since either alone would make the copy and the rows give different totals |
| 4 | `?`, CALC, REPLACE, and the totals of the SUM and AVG commands | done (PR 780), with MULTIREP, CALCWRITE and the MIN, MAX and AGGS commands, which share the code; Grimwood SF1 by rows, against the engine before step 1: Q01 -17.0%, Q06 -2.3% |
| 5 | Manuals, Northwind notes, new ODBC drivers (with SQL_C_NUMERIC) | in review; the drivers are built and tested, and publishing them as a release is the owner's call |

**Stop rule.** Q01 and Q06 are timed on Grimwood. If either is more than 10%
slower, work stops and goes back to the owner.

## What steps 1 to 4 leave as it was

- Functions other than ROUND, CASE, COALESCE, NVL and IFNULL give floating point.
- A memory variable holds a double, so `VAR X = ...` keeps 15 digits.
- The SUM and AVG commands' totals over an F or B field are floating point, shown
  to 15 digits (they showed 6).
- The published ODBC drivers (0.3.9 and earlier) carry their own copy of the old
  code. Exact numbers reach a client with the next driver release.
- An ODBC double parameter is taken at its shortest decimal form and is exact from
  there on. SQL has no written form for "this number is floating point".
