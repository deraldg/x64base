# TPC-E-derived read-only bundle (V1)

**Derived from TPC-E; not comparable to TPC results.** TPC-E is a trademark of the Transaction
Processing Performance Council (TPC). Nothing here is a TPC Benchmark Result. Scoping and rulings
E1-E12 (accepted 2026-12-12): [SCOPING_V1.md](SCOPING_V1.md).

## What it runs

The six read-only TPC-E transactions (Broker-Volume, Customer-Position, Market-Watch,
Security-Detail, Trade-Lookup, Trade-Status), sequentially, one terminal, from seeded inputs.
Every frame step is one SQLSEL statement, graded row for row against DuckDB with the shared
TPC-H oracle (PASS / FAIL / GAP; exit 1 only on FAIL). The report adds per-transaction times and
"read-only transactions per minute (TPC-E-derived)", engine vs DuckDB, query time only.
Never tpsE: that metric counts Trade-Result, a write transaction.

## Dogfood first (owner, 2026-12-12)

| Step | DotTalk++ facility |
|---|---|
| Table definitions | `schemas/<table>.schema.json`: DotTalk++ DDL (schema_json_v1) for all 33 tables: fields, CDX index declarations, the specification's foreign keys as `relations`, primary key in `x-tpce-derived` |
| Create | `DDL VALIDATE ... USING src/cli/schema_json_v1.schema.json`, then `DDL CREATE DBF X64 ... OVERWRITE EMIT SIDECARS` |
| Load and index | `IMPORTSQL` (pipe feeds, `\N` = NULL), `CDX CREATE` / `CDX ADDTAG`, `BUILDLMDB` |
| Load check | every declared foreign key (orphan rows) and primary key (duplicate keys) as a SQLSEL statement, graded against DuckDB |
| Python check | pydottalk opens every x64 table: fields vs the DDL files, record counts, first and last records vs the feeds (SKIPPED when the module is not built) |
| Transactions | SQLSEL |

Outside pieces, on purpose: EGen makes the data (TPC's kit, license), DuckDB is the independent
oracle.

## Where things live (rulings E2, E3, E4)

- In the repository: `schemas/` (the DDL files), `scripts/` (tpce_schema.py reads the DDL files,
  tpce_frames.py the transaction SQL, tpce_bundle.py the driver and oracle, tpce_standin.py the
  test-only stand-in, run_tpce.ps1 the Grimwood runner), this README and the scoping doc.
- Outside every repository: the EGen kit (`D:\tpc\egen`), EGenLoader's flat files and every run
  folder (`D:\tpc\tpce_data\c<customers>_d<days>`: DuckDB database, feeds, x64 tables, proofs).
  tpce_bundle.py refuses a run or flat folder inside a git work tree; the pre-push gate refuses
  TPC kit files, kit text and anything under this bundle outside `schemas/` and `scripts/`.

## Running it on Grimwood

Run one check at a time.

Dry run with made-up stand-in data (no EGen needed; never a result):

```powershell
pwsh -NoProfile -File D:\code\ccode\dottalkpp\data\systems\tpce_derived\scripts\run_tpce.ps1 -Standin -Customers 300 -Days 2
```

First EGen run, after the owner requests the TPC-E tools from tpc.org under the TPC EULA, unpacks
them to `D:\tpc\egen` and builds EGenLoader per the kit's own instructions:

```powershell
pwsh -NoProfile -File D:\code\ccode\dottalkpp\data\systems\tpce_derived\scripts\run_tpce.ps1 -Customers 1000 -Days 10
```

The runner prints EGenLoader's own usage into the run transcript before calling it, so a flag
that differs in the kit version shows up there.

## Deviations from the specification (each named in every report)

- Read-only transactions only; no Trade-Order, Trade-Result, Market-Feed, Trade-Update,
  Data-Maintenance or Trade-Cleanup (E1). TRADE_REQUEST stays empty, so Broker-Volume answers no
  rows on both sides ("PASS (empty)").
- 10 initial trade days in the first run instead of 300 (E5).
- Date-time values cut to whole seconds on both sides. The bundle was built when x64 read and
  wrote T in whole seconds (OI-085); since 2026-12-22 PT T keeps milliseconds (DQ-0250), and the
  cut stays so results compare with earlier runs.
- NEWS_ITEM.NI_ITEM (a LOB) is not loaded; Security-Detail runs with access_lob_flag = 0.
- Every ORDER BY that ends in LIMIT carries a unique tie-break, so both sides cut at the same row.
- Inputs are drawn uniformly from the loaded data with a fixed seed, not with EGen's driver (E7).

## Engine workarounds in the SQL (each logged)

None since 2026-12-15 (comparison readiness round 1, spec SQLSEL_STANDARD_SQL). Until then:

- T fields compared correctly only with 14-digit literals, so the engine side wrote
  `'20050103090000'` where DuckDB had `TIMESTAMP '2005-01-03 09:00:00'` (OI-085). Both sides now
  send the TIMESTAMP literal.
- Correlated EXISTS projected a column, not `1` (OI-086). The load check now sends `SELECT 1`.

## Credits

- TPC-E specification and the EGen kit: Transaction Processing Performance Council (TPC), used
  under the TPC EULA; TPC-E is a TPC trademark.
- Oracle: DuckDB (MIT), DuckDB Labs and contributors.
