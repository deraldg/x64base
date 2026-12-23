# Northwind: one database, the same questions, five SQL engines

Status: review-needed. Built 2026-12-21 (PT) by member.ai.claude on the owner's go.

A teaching project. Microsoft's Northwind sample is loaded into x64base, SQLite, DuckDB,
PostgreSQL and SQL Server. Each engine gets the same 27 questions, and the answers are
compared. Where an answer differs, the report says why. The reasons are the lesson.

It checks answers, not speed: no time is taken anywhere. Northwind is far too small for that.

## Try it

Run these from `dottalkpp/data`. The program named here is the recipe book's copy of the
engine, `dottalkpp/bench_engine/dottalkpp`; add `--engine PATH` to use another. The engine
finds its data folder from where it sits, so it must sit one level under `dottalkpp/`.

```text
DOTSCRIPT systems/northwind/scripts/northwind_lmdb.dts        (in the engine, once per clone)
python systems/northwind/scripts/northwind_verify.py
python systems/northwind/conformance/northwind_conformance.py
```

An engine that is not installed is skipped, and the report says so. SQLite comes with Python.
DuckDB needs the `duckdb` package. SQL Server needs the `pyodbc` package and signs in with
your Windows account. PostgreSQL needs `psql`, which asks for the password itself. On
SQL Server and PostgreSQL the runner makes a scratch database, `x64base_northwind`, and drops
it at the end. The first step can take about 1.7 GB of disk (128 MB for each table).

## How the answers are judged

The answer key is what SQL Server 2022 said on 2026-12-21, after running Microsoft's own
script with no change to it. It is saved in `conformance/answers/`, so nobody needs SQL Server
to check the others. SQL Server is the key because Northwind was written for it, not because
it is always right: question N27 shows one way to be more exact than Microsoft's own formula.

| Verdict | Meaning |
|---|---|
| MATCH | the same answer as the key |
| EXPLAINED | a different answer, exactly as `questions.py` predicts, with the reason |
| REVIEW | a difference, but not the one written down |
| FAIL | a difference nobody has explained, or an error |

## Results, 2026-12-21 (x64base: 2026-12-22)

| Engine | Match | Explained | Where it ran |
|---|---|---|---|
| SQL Server 2022 (the key) | 27 | 0 | Windows |
| x64base beta 1.e, development | 24 | 3 | Linux |
| PostgreSQL 18.7 and 16.15 | 23 | 4 | Windows (18.7) and Linux (16.15) |
| DuckDB 2.0.1 | 22 | 5 | Windows and Linux |
| SQLite 3.49.1 and 3.53.1 | 21 | 6 | Windows and Linux |

What differs:

| Question | Who differs | Why |
|---|---|---|
| N08 Microsoft's price formula | SQLite, PostgreSQL, x64base | the discount is floating point, so a price of exactly half a cent can round either way |
| N21 is 'london' equal to 'London'? | SQLite, DuckDB, PostgreSQL | they treat upper and lower case as different |
| N22 is 'ALFKI ' equal to 'ALFKI'? | SQLite, DuckDB | they count the space at the end |
| N23 dividing two whole numbers | DuckDB, x64base | they keep the decimals |
| N24 BETWEEN and the last day | SQLite | it has no date type and compares the text |
| N25 where a missing value sorts | DuckDB, PostgreSQL | they put it last |
| N26 A to Z | all four | bytes or language rules, and whether an apostrophe counts |
| N27 rounding with exact decimals | SQLite | it computes in floating point |

x64base works money out in exact decimals, so since 2026-12-23 it is asked the price questions
(N07, N09 to N14) in the same words as SQL Server. Before that its sums were floating point, and
like SQLite it had to count each line in whole cents first. N08 still differs, because Northwind
stores the discount itself as a floating-point number.

## The data

`source/instnwnd.sql` is Microsoft's file, byte for byte (its SHA-256 is checked on every
run): 13 tables and 3,308 rows. Everything else is made from it by
`scripts/northwind_source.py`; `--check` says whether anything is out of date.

`scripts/northwind_verify.py` compares every value in the x64 tables with SQLite, which reads
Microsoft's INSERT lines with its own parser. All 24,965 values are equal.

| Path | What |
|---|---|
| `source/` | Microsoft's script |
| `schemas/`, `feed/`, `northwind_contract.json` | made from the script |
| `dbf/`, `indexes/` | the x64 tables, built by `scripts/northwind_build.dts` |
| `lmdb/` | search files, made on each machine and not in git |
| `conformance/questions.py` | the questions, each engine's wording, and the expected differences |
| `conformance/answers/` | the answer key |

Left out or changed for x64base:

- The 17 pictures (Categories.Picture, Employees.Photo) are not loaded.
- The table "Order Details" is named OrderDetails.
- Three tables have a key made of two fields. x64base has no such key yet (DQ-0149), so
  those keys are not declared.
- Text keys such as CustomerID are indexed but not declared as keys, because APPEND would
  put a number into an empty one.

To write a new key, on a machine with SQL Server:
`python systems/northwind/conformance/northwind_conformance.py --write-key`.

## What it found in x64base

Each has a row in `coordination/DEV_QUEUE.csv`: DQ-0233 (SUM of a double field lost its
decimals; fixed 2026-12-21), DQ-0234 (a table alias inside SUM on a one-table query; fixed 2026-12-21), DQ-0235 (no exact
decimal arithmetic; fixed 2026-12-22 for SQL and 2026-12-23 for the commands), DQ-0236 (three small SQL gaps; fixed 2026-12-21), DQ-0237 (text comparison rules missing from the
manual) and DQ-0239 (USE writes a file beside a FoxPro table).

## Credit

Northwind is Copyright (c) Microsoft Corporation, MIT licence, from
https://github.com/microsoft/sql-server-samples (`LICENSE.md`). This project is not
affiliated with or endorsed by Microsoft. The idea of asking several engines the same
questions and comparing the answers follows SQLite's sqllogictest. DuckDB, PostgreSQL and
SQLite are the free engines used here.
