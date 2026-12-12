# TPC-C-derived bundle (x64base system bundle)

Status: review-needed. Started 2026-12-10 (PT) by member.ai.claude, after the TPC-H- and
TPC-DS-derived bundles (`../tpch_derived`, `../tpcds_derived`). It is the third of the four
TPC-derived targets Derald set on 2026-12-09 (TPC-H, TPC-DS, TPC-C, TPC-E). TPC-C is the
order-entry OLTP workload: 9 tables and 5 short read-write transactions.

**Credit and terms.** The schema, population rules, transaction profiles and consistency
conditions come from the public TPC-C specification (Transaction Processing Performance Council;
TPC-C is a TPC trademark). The generator and driver here are our own code; no TPC kit, HammerDB,
BenchBase or other tool's code is used (those projects are the usual open TPC-C-like drivers and
are credited as prior art). SQLite (public domain), through Python's built-in `sqlite3`, is the
replay oracle. Numbers from this bundle are **TPC-C-derived** and must not be called TPC-C
results or tpmC: those need an audited run under the TPC EULA, with keying and think times,
many terminals and the full reporting rules. The metric printed here is
**new orders per minute (TPC-C-derived)**: committed New-Order transactions per minute of one
terminal with no think times.

## Files

- `scripts/tpcc_gen.py` -- the population (clause 4.3.3.1): 100,000 items; per warehouse 100,000
  stock rows and 10 districts; per district 3,000 customers, 3,000 history rows, 3,000 orders
  (2,101..3,000 undelivered and in NEW_ORDER) and about 30,000 order lines. NURand last names,
  10% "ORIGINAL" item and stock data, 10% bad credit. One seeded generator and a fixed load time,
  so the same seed gives byte-identical feeds (the contract records each feed's sha256).
- `scripts/tpcc_txns.py` -- the five transactions (clause 2), the backends, the consistency
  conditions (clause 3.3.2) and table checksums.
- `scripts/tpcc_bundle.py` -- subcommands `gen`, `sqlite`, `snapshot`, `run`, `check`, `replay`.
- `scripts/run_tpcc.ps1` -- the Grimwood run (mini size first, then W warehouses).

W=1 is 599,170 rows: warehouse 1, district 10, customer 30,000, history 30,000, new_order 9,000,
orders 30,000, order_line about 300,000, item 100,000, stock 100,000. `--mini` (1,000 items,
300 customers per district) is a smoke-test size only.

## Run (Grimwood)

    pwsh -NoProfile -File D:\code\ccode\dottalkpp\data\systems\tpcc_derived\scripts\run_tpcc.ps1

It uses a direct copy of the built engine (never datarun, which adds a fixed cost per call) and
writes proofs to `w1_mini\proofs\` and `w1\proofs\`.

## How it grades

Correctness is pass/fail; timings get the four-question write-up.

1. **Replay.** The input stream (transaction type, keys, quantities, amounts) comes from its own
   seeded generator and never reads the database, and every timestamp is a logical clock. So one
   terminal on the engine and one on SQLite run exactly the same inputs. `replay` compares every
   transaction's outputs (order id, totals, line details, balances, delivered orders, low-stock
   count) and then every table's final checksum. Money is computed with Decimal and stored at the
   column's scale, so the only allowance is a cent for SQLite's binary floats.
2. **Consistency conditions** 1-10 and 12 of clause 3.3.2, on either backend, after load and
   after every run. Condition 11 holds only on a fresh load and is printed as INFO.

The 1% New-Order rollback (an unused item number on the last line) is a business rollback: the
transaction rolls back and the replay compares that too.

## Backends

Derald's pick (2026-12-10): both, ODBC first.

- `sqlite`: Python's `sqlite3`, with indexes on the same leading keys as the engine's tags.
- `odbc`: Python + pyodbc (MIT) through the x64base ODBC driver, lmdb flavor by default
  (`--odbc-driver`, or a full `--odbc` connection string), `DATABASE=<w>\dbf;ACCESS=READWRITE`,
  autocommit off. The driver opens a transaction at the first INSERT/UPDATE/DELETE and ends it with
  SQLEndTran (pyodbc commit/rollback); BEGIN as SQL text is refused by design. Windows only, since
  the driver is. The backend code was checked in the cloud through unixODBC and the SQLite ODBC
  driver: 300 transactions, replay PASS against Python's sqlite3.
- `engine`: one long-lived engine process, each statement written to its stdin and followed by an
  `ECHO` marker, so the driver reads exactly that statement's output (`SET MODE SQL`, SQLSEL
  BEGIN/COMMIT/ROLLBACK). Measured on Linux; on Windows the Grimwood run's engine step is also the
  probe that the engine reads a piped stdin line by line (120 s limit per statement).

**The bundle's own SYS.** `build.dts` and `open.dts` set `SET PATH SYS w<N>/sys`, and the build
ends with one no-op two-table commit that creates `sys/GROUPS.dbf`. Two reasons: benchmark commits
stay out of the data root's `sys/` group log, and the ODBC driver takes as its data root the
nearest folder above DATABASE whose `sys` holds GROUPS.dbf. With `w<N>/sys` present that is
`w<N>`, so the driver finds `w<N>/indexes/*.cdx` and `w<N>/lmdb/*.cdx.d` and maintains the tags on
every commit. Without it the driver would settle on `dottalkpp/data`, find no index for these
tables, and write them with their tags left stale, with no message. That is a driver finding read
from `bindings/odbc/src/session.cpp` (`bound_index` looks beside the .dbf, in `<dir>/indexes` and
in `<data root>/indexes`, and a table with none found is written as unindexed); not yet measured.

Every statement is plain SQL that both sides accept (equality and range WHERE, MIN/MAX/SUM/COUNT,
GROUP BY, ORDER BY, INSERT ... VALUES, UPDATE ... SET c = c + n, DELETE), with literal values.
Stock-Level's COUNT(DISTINCT) is done by the driver over the join's rows, since SQLSEL has no
COUNT DISTINCT yet.

## Findings (2026-12-10 PT, cloud Linux, PR 40 engine)

Build: W=1 generated in 12 s, engine build (IMPORTSQL + 11 tags + 9 LMDB envs) 13 s, SQLite load
1.4 s.

Correctness: W=1, 100 transactions, one terminal: **replay PASS** (0 output differences, 0 tables
differ), consistency 11/11 PASS on both sides after load and after the run. Mini size, 200
transactions: replay PASS.

| W=1, 100 transactions, 1 terminal | engine | SQLite |
| --- | --- | --- |
| new orders per minute (TPC-C-derived) | 4.3 | 13,438 |
| New-Order avg | 10.6 s | 2.9 ms |
| Payment avg | 314 ms | 1.1 ms |
| Delivery avg (10 districts) | 35.2 s | 4.1 ms |
| Stock-Level avg | 280 ms | 0.9 ms |

Per statement (12 transactions profiled): UPDATE stock 631 ms, SELECT stock 416 ms, UPDATE
order_line 1.68 s, SELECT SUM(ol_amount) 1.45 s, UPDATE customer 253 ms, SELECT item 38 ms,
INSERT order_line 2.4 ms.

The four questions:

- **Why slower?** No SQLSEL SELECT, UPDATE or DELETE uses an index for its WHERE today: each one
  scans the table (100,000 stock rows for every order line, 300,000 order lines four times per
  district in Delivery). Inside a transaction a read also checks the staged writes. INSERT is
  already cheap (2.4 ms). SQLite seeks a B-tree index for every one of these statements.
- **Can it be fixed?** Yes: an index-driven WHERE for SELECT/UPDATE/DELETE (pick an active or
  matching tag when the WHERE has equality on its key), the engine round already proposed. The
  tags are built here so the round can be measured against this bundle.
- **Can it be improved?** Composite keys (w_id, d_id, o_id) as tag expressions, and a point
  UPDATE that rewrites one record in place.
- **Why are others better?** Every OLTP engine plans point access through an index first; a full
  scan is its last resort. Ours is the reverse today.

**Index-driven WHERE round (2026-12-11, cloud Linux, same 100 W=1 transactions).** SQLSEL
SELECT, UPDATE and DELETE now seek a single-field CDX/LMDB tag for a `numeric field = constant`
term, re-check the whole WHERE on every candidate, and add the transaction's staged rows. In the
CLI the seek runs only with `SET INDEXTXN ON` (the default since 2026-12-11), because with it off
COMMIT leaves the tags stale; `open.dts` sets it ON anyway (the ODBC driver always maintains tags). Engine 4.3 -> 301 new orders per
minute (SQLite 15,198 that run), New-Order 10.6 s -> 83 ms, Delivery 35.2 s -> 357 ms, Stock-Level
280 -> 310 ms (its range WHERE still scans); replay PASS with 0 differences, consistency 11/11.
Still slower because a C field, a range and a multi-field key still scan, every candidate is
re-read whole, and every statement crosses the text pipe; composite tags and range seeks are next.

Also found: the LMDB map-size formula from the TPC-H bundle (key + 24 bytes per entry, x2) ran out
on order_line's I tag at 222,265 of 300,159 entries (MDB_MAP_FULL). Measured about 97 bytes per
entry for an I key, so this bundle allows key + 64 bytes, x2, with a 20-byte I key. The TPC-H and
TPC-DS formulas only escaped it because their SF 0.01 tables sit under the 8 MiB floor.
