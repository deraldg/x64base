# Microsoft Access on the TPC-H-derived bundle

Status: review-needed. Written 2026-12-14 (Pacific) by member.ai.claude, on Grimwood, at Derald's request.

This folder holds a teaching comparison. It runs the same 8 tables and 22 queries as the bundle
(`..`) through Microsoft Access (the ACE engine) and grades every answer against DuckDB, just as the
bundle grades SQLSEL. Access is the **subject** of the test, not part of the toolchain: nothing from
Access ships, and every step prints `SKIPPED` on a machine without the Access ODBC driver.

**Credit and terms.** Microsoft Access and the Access Database Engine (ACE) are Microsoft products. The
data comes from the TPC-H `dbgen` algorithm as packaged in DuckDB's `tpch` extension (DuckDB is
MIT-licensed). TPC-H is a trademark of the Transaction Processing Performance Council. These numbers
are **TPC-H-derived**, not TPC-H results, because those need an audited run under the TPC EULA.

## Files

| File | What it does |
|---|---|
| `tpch_access.py` | The harness: `probe`, `build`, and `run`. It imports `../scripts/tpch_bundle.py` for the tables, the DuckDB calls and the row matcher. |
| `access_queries.py` | `PORTS`: the 22 hand ports to Access SQL (tier B). `TUNED`: the speed-only rewrites of Q18 and Q19 (tier T). |
| `access_load.ps1` | The Access-native loader (`build --loader access`). It drives a hidden Access.Application over COM and runs each step inside Access. |

## Requirements

- Windows with Microsoft Access, or the Access Database Engine, giving the ODBC driver
  `Microsoft Access Driver (*.mdb, *.accdb)`. It was measured with ACEODBC.DLL 12.00 from Office
  click-to-run.
- 64-bit Python 3.12 with `pyodbc`, which means the repository's `.venv312`. The bitness must match
  the Access driver.
- PowerShell 7 x64 at `C:\Program Files\PowerShell\7\pwsh.exe` (override with `PWSH7`), for
  `--loader access` only. That loader also needs full Access (`Access.Application`), not just the
  engine.
- The DuckDB CLI pinned by the bundle (2.0.1). Pass `--duckdb <exe>`, or set `DUCKDB`.
- The bundle's generated data for the scale factor: `tpch_bundle.py gen --sf <SF>`.

## Run

Every block starts from the clone root.

    cd (git rev-parse --show-toplevel)
    $py12 = '.venv312\Scripts\python.exe'
    $duck = '<path to duckdb.exe 2.0.1>'
    & $py12 -I dottalkpp\data\systems\tpch_derived\access\tpch_access.py probe
    & $py12 -I dottalkpp\data\systems\tpch_derived\access\tpch_access.py build --sf 0.01 --loader access
    & $py12 -I dottalkpp\data\systems\tpch_derived\access\tpch_access.py run --sf 0.01 --duckdb $duck --timeout 3600

For SF 1, generate the data first (it is gitignored and about 1.4 GB with the DuckDB file), then build
and run with `--sf 1`:

    & $py12 -I dottalkpp\data\systems\tpch_derived\scripts\tpch_bundle.py gen --sf 1 --duckdb $duck

Output goes to `<root>\tmp\access_tpch\sf<SF>\` (change it with `--work`):
`tpch_<sf>.accdb`, `build_report.txt`, `access_report.txt` and `access_detail.json`.

Options:

- `--loader odbc` (the default) parses each feed in Python and sends parameterised INSERTs. It needs
  only the ODBC driver, and it is slow: about 400 rows a second.
- `--loader access` uses Access's own text import. Use it for anything past SF 0.01.
- `--split-lineitem` (access loader only) puts lineitem and its indexes in their own `.accdb` and
  links it into the main file, which is the standard workaround for the 2 GB limit. It is written
  but has not been needed yet.

## Tiers

| Tier | Meaning |
|---|---|
| A, as written | DuckDB's own standard text (`tpch_queries()`), sent unchanged, gives DuckDB's rows. |
| B, ported | A failed or gave different rows, and the hand port in `PORTS` gives DuckDB's rows. A port changes spelling, never meaning. |
| C, not done | Both failed, gave different rows, or ran past `--timeout`. The reason is recorded. |
| T, tuned | A speed-only rewrite in `TUNED`, graded the same way. It is reported on its own lines and never counted as A or B. |

## Results, 2026-12-14, Grimwood (22 logical CPUs)

All times are medians of 3 warm runs. A first run longer than 60 s is not repeated. DuckDB's times
come from one CLI session with `.timer on`.

### Load

| | SF 0.01, ODBC loader | SF 0.01, access loader | SF 1, access loader |
|---|---|---|---|
| region | 0.0 s | 0.2 s | 0.1 s |
| nation | 0.0 s | 0.1 s | 0.1 s |
| part | 1.0 s | 0.2 s | 3.1 s |
| supplier | 0.0 s | 0.1 s | 0.3 s |
| partsupp | 3.4 s | 0.3 s | 9.9 s |
| customer | 1.0 s | 0.2 s | 2.1 s |
| orders | 19.6 s | 0.4 s | 22.4 s |
| lineitem | 148.7 s | 1.1 s | 114.8 s (6,001,215 rows) |
| whole build | 174.8 s | 10.5 s | 173.3 s |
| .accdb size | 18.5 MiB | 18.5 MiB | 1,803.5 MiB (88.1% of 2 GB) |

Every table matched the contract's row count in all three builds. Building the indexes after the load
took 0.1 s at SF 0.01 and 11.9 s at SF 1.

### Queries

| | SF 0.01 | SF 1 |
|---|---|---|
| As written (A) | 2: Q17, Q19 | 1: Q17 |
| Ported (B) | 20 | 19 |
| Not done (C) | 0 | 2: Q05 and Q18, each past the 1-hour limit |
| Access total, answered queries | 461.96 s | 923.60 s (20 queries) |
| DuckDB total, same queries | 0.22 s | 0.77 s |
| SQLSEL, same day, in-session | 4.66 s (23 of 23 pass) | not built at SF 1 |

Per query, Access against DuckDB, in ms:

| Query | SF 0.01 tier | Access | DuckDB | SF 1 tier | Access | DuckDB |
|---|---|---|---|---|---|---|
| Q01 | B | 168 | 103 | B | 18,361 | 137 |
| Q02 | B | 9 | 7 | B | 2,323 | 17 |
| Q03 | B | 39 | 5 | B | 4,581 | 34 |
| Q04 | B | 10 | 3 | B | 1,189 | 24 |
| Q05 | B | 607 | 6 | C (timeout) | - | 28 |
| Q06 | B | 30 | 1 | B | 2,843 | 8 |
| Q07 | B | 154 | 5 | B | 63,592 | 29 |
| Q08 | B | 8 | 7 | B | 5,804 | 28 |
| Q09 | B | 66 | 7 | B | 63,501 | 62 |
| Q10 | B | 47 | 7 | B | 2,462 | 53 |
| Q11 | B | 5 | 4 | B | 443 | 12 |
| Q12 | B | 42 | 4 | B | 6,861 | 24 |
| Q13 | B | 43 | 5 | B | 5,211 | 57 |
| Q14 | B | 29 | 3 | B | 3,224 | 16 |
| Q15 | B | 54 | 3 | B | 5,363 | 15 |
| Q16 | B | 96 | 10 | B | 721,127 | 68 |
| Q17 | A | 1 | 3 | A | 206 | 23 |
| Q18 | B | 250,712 | 6 | C (timeout) | - | 61 |
| Q19 | A | 209,821 | 7 | B (A timed out) | 10,661 | 22 |
| Q20 | B | 7 | 7 | B | 1,286 | 35 |
| Q21 | B | 3 | 6 | B | 4,085 | 62 |
| Q22 | B | 9 | 8 | B | 479 | 47 |
| Q18, tuned (T) | match | 172 | 6 | match | 16,979 | 61 |
| Q19, tuned (T) | match | 56 | 7 | match | 5,542 | 22 |

The SF 0.01 figures are from the run on the database built by the access loader. The run on the
ODBC-loaded build gave the same tiers and answers.

## Lessons

1. **Access answers TPC-H correctly once it is spoken to in its own dialect.** Every answer it gave
   matched DuckDB's. Only Q17 is portable as written at both sizes. The other failures are spelling:
   - `CAST(.. AS date)` and `INTERVAL` become `#date#` and `DateAdd`.
   - `LIMIT` becomes `TOP`.
   - `CASE` becomes `IIF`.
   - `EXTRACT` becomes `Year()`.
   - `SUBSTRING` becomes `Mid()`.
   - `WITH` becomes derived tables.
   - `COUNT(DISTINCT)` becomes a `DISTINCT` derived table.
   - Comma joins become nested parenthesised `INNER JOIN`s.
   - `value` must be bracketed as `[value]`.

   One limit is real: an outer join's `ON` clause cannot carry a filter (Q13). The filter moves into
   a derived table, with the same meaning.
2. **The planner, not the storage, is the wall.** At SF 1 the slow queries are slow because of
   shape. An `IN (SELECT .. GROUP BY .. HAVING)` (Q18) and an OR of three join-plus-filter blocks
   (Q19) are evaluated almost row by row. Rewriting the same meaning (tier T) took Q18 from over an
   hour to 17 s. At SF 1, simply spelling out Q19's join as `INNER JOIN` took it from over an hour
   to 10.7 s.
3. **The 2 GB limit is close at SF 1.** The file is 1.8 GB, and lineitem alone is about 1.06 GB of
   it. SF 2 would not fit in one file; that is what `--split-lineitem` is for.
4. **The loader matters more than the engine for build time.** The ODBC loader inserts about 400 rows
   a second. Access's own import loaded 6 million lineitem rows in 115 s.

## Findings about the loaders (measured 2026-12-14)

- **The Access ODBC driver refuses Text ISAM in SQL.** Every spelling gives
  `HY000 -1001 "Operation is not supported for this type of object"`:
  - `[Text;...;DATABASE=<dir>].[t#txt]`
  - `[Text;DATABASE=<dir>\].[t.txt]`
  - `FROM t IN '<dir>' 'Text;'`

  It does so with or without `schema.ini`. `[MS Access;DATABASE=...]` gives "no read permission".
  The standalone `Microsoft Access Text Driver` reads the same files, so the ISAM is installed;
  what is blocked is the cross-ISAM reference from an Access ODBC connection. That is why
  `--loader odbc` parses the feeds itself.
- **The import works only inside Access's own `CurrentDb`.**
  `INSERT INTO t (..) SELECT .. FROM [Text;DATABASE=<dir>\].[t.txt]` works there, and so does a DAO
  linked TableDef. `DAO.DBEngine.120` on its own, and `Access.Application.DBEngine.CreateDatabase`,
  still give -1001. `DoCmd.TransferText` did not honour `schema.ini` in our test.
- **`access_load.ps1` sets `dbMaxLocksPerFile` to 20,000,000 for its own session only.** Nothing is
  persisted, and the default 9,500 can stop a multi-million-row INSERT. It always quits Access and
  releases COM, then reports any MSACCESS.EXE still running. There were none in every build.
- **The `feed_txt/*.txt` files the import reads are hard links to the bundle's `.psv` feeds.** Text
  ISAM only opens txt, csv, tab and asc. A copy is made when a hard link is not possible. The links
  are read-only to Access, and deleting them removes only the link.
- **The `schema.ini` written next to them fixes every column's type and the UTF-8 character set.**
  It sets Long, Currency, DateTime and `Text Width n`, with `CharacterSet=65001`. Currency is
  Access's exact fixed point; the feeds carry 2 decimals.
