# TPC-E-derived read-only benchmark: scoping (V1, ACCEPTED)

Status: ACCEPTED 2026-12-12 (Pacific): owner card "Accept all as proposed" on E1-E12. Built as the
dottalkpp/data/systems/tpce_derived bundle (V1); see its README for what was built and measured.
Lane: TPC-derived benchmarks (thread "Scope a TPC-E-derived read-only benchmark").
Prior plan: TPC_DERIVED_BENCHMARK_PLAN_V1.md (TPC-E = last, EGen under the TPC EULA, never in repo or site).

TPC-E is a trademark of the Transaction Processing Performance Council (TPC). Everything here is
"TPC-E-derived". Nothing here is a TPC Benchmark Result, and nothing is comparable to one.

## 1. What TPC-E is (from the public spec, v1.14.0, current as of 2026-12-12)

- A brokerage OLTP workload: 33 tables in four groups (9 customer, 9 broker, 11 market, 4 dimension).
- 12 transaction types. The official metric, tpsE, counts completed Trade-Result transactions per
  second (a WRITE transaction), so tpsE cannot exist in a read-only run.
- Scaling: 1 load unit = 1,000 customers. Nominal throughput 2.00 tpsE per 1,000 customers.
  The initial database holds 300 business days of trades: about 300 x 8 h x 3,600 s x 2 =
  17.28 million TRADE rows per 1,000 customers (SETTLEMENT the same; TRADE_HISTORY, HOLDING_HISTORY
  and CASH_TRANSACTION of the same order).
- TPC ships EGen (C++): EGenLoader builds the initial data, EGenDriver (CE, MEE, DM) makes
  transaction inputs. The download is a request form on tpc.org, under the TPC EULA v2.2.

To verify on Grimwood against the spec PDF once downloaded (numbers above that are marked
"about" and the mix in section 2 come from the spec as I know it, not from a fresh read of
v1.14.0, because this cloud session cannot reach tpc.org): mix percentages, EGenLoader flags,
minimum initial trade days EGen accepts.

## 2. The read-only half

| Transaction | Spec mix | Share of read-only mix | What it reads |
|---|---|---|---|
| Broker-Volume | 4.9% | 6.4% | TRADE_REQUEST x SECTOR/INDUSTRY/COMPANY/BROKER/SECURITY, SUM by broker |
| Customer-Position | 13% | 16.9% | customer accounts with holdings valued at LAST_TRADE; last 10 trades of one account with history (frame 3 is only a commit) |
| Market-Watch | 18% | 23.4% | WATCH_ITEM or HOLDING_SUMMARY or industry list; % change vs DAILY_MARKET on a date |
| Security-Detail | 14% | 18.2% | one security: company, competitors, last 20 FINANCIAL quarters, DAILY_MARKET range, NEWS_ITEM text |
| Trade-Lookup | 8% | 10.4% | 4 frames: by trade ids, by account + time range, by symbol + time range, holding history |
| Trade-Status | 19% | 24.7% | last 50 trades of an account with status and security names |

Left out (they write): Trade-Order, Trade-Result, Market-Feed, Trade-Update, Data-Maintenance,
Trade-Cleanup. They need the TPC-C kind of multi-table transactions and are a later, separate round.

Known consequence: TRADE_REQUEST is empty after EGenLoader (Trade-Order fills it), so in a
read-only run Broker-Volume always answers no rows on both sides. It still runs and is graded
("PASS (empty)", as in TPC-DS). Proposed: keep it, and say so in the report.

## 3. Rulings (accepted as proposed)

E1. Scope. The six read-only transactions, every frame, sequential, one terminal. Writes deferred.

E2. Data source. EGen's EGenLoader on Grimwood only, run by the owner after he requests the kit
from tpc.org and accepts the EULA. Kit and output live OUTSIDE every repository, proposed
D:\tpc\egen (kit) and D:\tpc\tpce_data\<run> (flat files and loaded x64 tables).
Alternative considered: our own generator from the spec (as for TPC-C). Shareable and CI-able,
but TPC-E data is far richer (names, companies, news text, price walks), so it is large work and
the data would not be authentic. Recommended: EGen.

E3. What the repo holds. Only our own code, in dottalkpp/data/systems/tpce_derived: README,
DDL written from the spec, a loader (EGen flat files -> x64 tables via IMPORTSQL), the frame
query texts written from the spec, an input generator, the driver and the oracle. Never EGen
source, its input files (flat_in name and company lists are TPC files too), its output, or rows
copied from it, including in test fixtures, logs, PR bodies, BBS posts and the site.

E4. Guard. Two checks, gold standard rather than trust:
 a) prepush gate refuses a change that adds a file carrying the TPC EULA legend or EGen copyright
    header, or any path under systems/tpce_derived/data;
 b) the bundle's scripts refuse a data or kit path that sits inside a git work tree.

E5. Size. One load unit (1,000 customers). Initial trade days reduced for the first run: 10 days
(about 576,000 trades), then 50, then the full 300 if load time allows. The report names the
deviation on every line. For scale: TPC-C W=1 (600,000 rows) took 494 s to load on Grimwood.

E6. Oracle. DuckDB (already on Grimwood) loads the same flat files; every frame graded row for
row with the TPC-H/DS oracle code: PASS / FAIL / GAP, "PASS (empty)" when both sides are empty.
Exit 1 only on FAIL.

E7. Inputs. Our own seeded Python input generator following the spec's input rules, drawing
customer, account, security and trade ids from the loaded data (non-uniform choices approximated
and documented). EGenDriverCE not used in V1 (it would need a C++ harness around TPC code;
possible later, Grimwood only).

E8. Metric and wording. "Read-only transactions per minute (TPC-E-derived)" plus per-transaction
avg/max ms, engine vs DuckDB, the four-question write-up per timing. Never tpsE, never
price/performance. Every report carries: "Derived from TPC-E; not comparable to TPC results."
(EULA clause 4c: research use allowed when clearly labeled not comparable.)

E9. Engine gaps measured first, fixed only with a separate OK. Expected: seeks on character keys
(S_SYMB is the security key; today seeks are numeric only), T (datetime) field compares and
ranges in SQLSEL, 15-digit ids (IDENT_T) in N/B fields, memo text (NEWS_ITEM up to 100 KB) in
results, top-N per frame (LIMIT 20/50).

E10. Driver path. Engine pipe first (as TPC-C), ODBC second.

E11. Cloud. A small synthetic shape-only stand-in (no EGen, made-up values) to build and test the
bundle in the cloud. Never reported as a result.

E12. Credits. TPC (TPC-E trademark, spec, EGen under the TPC EULA) and DuckDB (oracle), in the
README and the manual credits page.

## 4. Order of work after the rulings

1. Bundle PR built in the cloud against the stand-in: DDL, loader, frames, input generator,
   oracle, report, guard E4a. No engine change.
2. Owner requests EGen from tpc.org and unpacks it to D:\tpc\egen (his outward action).
3. Grimwood first run script: builds EGenLoader if needed, generates 1,000 customers x 10 days
   outside the tree, loads x64 + DuckDB, runs the six transactions, writes the report.
4. Gap and speed rounds from the measured result, each with its own plan and OK.

## 5. What stays true from the other TPC lanes

Correctness is pass/fail; timings get "why slower, can it be fixed, can it be improved, why
others are better". Run one check at a time on Grimwood. Lands by PR into development.

## 6. Owner notes added while building (2026-12-12)

- "remember dottalkpp has a DDL" and "we always dogfood our system": the 33 tables are DotTalk++
  DDL schema files (schema_json_v1: fields, CDX index declarations, the specification's foreign
  keys as relations, primary key in x-tpce-derived). build.dts runs DDL VALIDATE and DDL CREATE
  from them; the Python side only reads them; a load check turns every declared foreign key and
  primary key into a SQLSEL statement graded against DuckDB.
- "pydottalk is often underused": after the build, pydottalk opens every x64 table and checks
  fields against the DDL files, record counts, and the first and last records against the feeds
  (SKIPPED when the module is not built).

## 7. Findings from the cloud build (stand-in data, engine 936195bc)

- OI-085: a T field compared with an ISO date-time literal silently matches nothing; with a DATE
  literal it compares wrong; TIMESTAMP literals are refused; T holds whole seconds
  (as built then; since 2026-12-22 PT T keeps milliseconds, DQ-0250).
- OI-086: correlated EXISTS (SELECT 1 ...) is refused (projecting a column works).
- OI-087: DDL USAGE offers SEED CSV / REJECTS, but SEED CSV is not implemented, and the refused
  CREATE leaves an empty table behind.
