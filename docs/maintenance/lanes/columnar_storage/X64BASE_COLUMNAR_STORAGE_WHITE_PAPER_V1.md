# A columnar storage option for x64base

Lane AIF-209 (`columnar_storage`), dev queue DQ-0107. Written 2026-12-18 PT by
member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm for member.derald. Measured at
development 34e40f451. Working copy (editable): the project's Claude Doc
"A columnar storage option for x64base".

**Status (2026-12-18 PT).** Owner chose "Accept all, start C0": rulings CS-a..CS-j
APPROVED as recommended. CS-d (header write generation) and CS-h (delta write
hook) are engine-core and still get their own scope check before any code.
C0a (block reads in the FOR selector) is the first PR; see "C0a result" at the end.

## Executive summary

x64base should add columnar storage as an optional, rebuildable column sidecar beside each row table, the way SAP HANA, SQL Server and Oracle pair a write-friendly store with a read-friendly one. The x64 row table stays the single source of truth. Before any new file format, we first fix the per-row evaluator, because our own July 2026 measurement showed that the evaluator, not the storage layout, is what makes scans slow.

The gap is real and measured. On the 2026-12-15 reference baseline, TPC-H SF1 took 692 s on x64base and 1.73 s on DuckDB, a column store. Microsoft Access, another row store, took 924 s on the same 20 queries. Most of that difference comes from how a column engine scans: it reads only the columns a query names, decodes them in batches of thousands of values, and skips blocks it can prove hold no matches.

The proposal has five phases, and each one is measured against the recipe book before the next starts:

1. **C0, batch evaluator.** Evaluate WHERE and aggregates over blocks of rows the bulk layer already reads. Row format unchanged.
2. **C1, column sidecar.** A `.xcol` file built by a BUILDCOL command, like BUILDLMDB builds an index. Read-only, marked stale on any write.
3. **C2, SQLSEL reads columns.** The planner uses a fresh sidecar for scans, GROUP BY and joins' build sides, and falls back to rows otherwise.
4. **C3, delta and merge.** New writes go to a small delta that queries read alongside the sidecar, and a merge folds it in. This is HANA's main and delta design.
5. **C4, Parquet interchange.** EXPORT and IMPORTSQL learn Parquet so x64 tables trade data with DuckDB, Spark and pandas.

A full columnar table type, a second storage engine, is not recommended now. It would cost what you call "platinum": a second record model in the engine core, no DBF compatibility, and every command written twice. Section 9 lists the rulings this needs from you.

## Background: row stores and column stores

A row store keeps each record's fields side by side, and a column store keeps each column's values side by side. An x64 table, like a DBF, is a row store: record 1's fields, then record 2's, in one file.

| Question | Row store (x64, DBF, Access) | Column store (HANA, DuckDB, ClickHouse) |
| --- | --- | --- |
| Read one whole record | One read | One read per column |
| SUM one column over 1M rows | Reads every byte of every row | Reads only that column, often compressed 3 to 10 times |
| Insert or update one row | One write in place | A write per column, or a write to a delta that is merged later |
| Compression | Poor: neighbours are different types | Good: neighbours are the same type and often repeat |
| Skip data that can't match | Needs an index | Min and max per block lets whole blocks be skipped |
| Execution style | Usually one row at a time | Batches ("vectors") of about 2,000 values |

SAP went columnar because ERP reporting is mostly read-heavy scans and sums over a few columns of very wide tables. HANA's answer to slow writes is a small write-friendly delta beside a large read-friendly main store, merged in the background. Almost every modern hybrid engine copies that split. The lesson for x64base is that you don't have to choose one layout: a row store for truth and writes plus a column copy for reading is the industry's standard design.

## Prior art in our tree

The tree has no column store today, but it already has most of the pieces one needs, plus one earlier columnar idea that was tested and stopped. These were measured in D:\\code\\ccode at development 34e40f451 (2026-12-18).

| What exists | Where | What it gives a column option |
| --- | --- | --- |
| Ticket B, "typed vector as the store" (Hekaton/HANA style), filed 2026-07-21 | src/AIPortal/sessions/2026-07-21\_claude\_recno64\_indextxn\_onboarding/TICKET\_B\_TUPLE\_NATIVE\_INMEMORY\_STORE\_V1\_20260721.md | **Killed at its Phase-0 gate on 2026-07-22.** COUNT FOR over 1M rows took 39 s (about 39 us a row), and each added predicate term cost about 27 us a row. The evaluator, not the store, dominated. The ticket says not to reopen it unless a columnar or vectorized execution project is chartered on its own. This paper is that charter. |
| In-memory table lane (Option A, RAM DBF) | PROJECT\_LANE\_IN\_MEMORY\_TABLES\_V1 in the same folder; include/xbase/ramfs.hpp; VDISK | Already names HANA, Oracle In-Memory and Hekaton as prior art. A RAM copy of the row bytes exists, so "in-memory" is not the missing part: "columnar" is. |
| Bulk layer read half | include/cli/bulk\_source.hpp (RowSource, readRecordBlock, 4 MiB blocks) | Reads blocks of records in one stream read. This is the natural feed for a batch evaluator (C0) and for BUILDCOL (C1). It cut the SF1 lineitem read pass from 89 s. |
| Bulk layer write half | include/cli/bulk\_rows.hpp, include/xbase/bulk\_append\_scope.hpp | The one row writer. A delta (C3) hooks here. |
| Index hooks seam | include/xbase/index\_hooks.hpp (capture, apply\_replace, detach) | xbase calls out on a physical update without knowing who listens. A sidecar can listen the same way. It covers replace only, so append, delete and PACK coverage must be measured. Any new hook is an engine-core change. |
| LMDB and CDX indexes, BUILDLMDB, KEY\_FORMAT stamp | xindex, BUILDLMDB command | The model for a derived, rebuildable file with a format stamp, a build command and a stale refusal. BUILDCOL copies this pattern. |
| DTX object store, PayloadKind::Binary | x64 memo store, include/xbase/x64\_memo\_slot.hpp | Memo and BLOB values stay out of the column file; the sidecar stores their object ids only. |
| Table file set BOM (26 sidecar kinds, registry proposed) | docs/maintenance/TABLE\_FILE\_SET\_BOM\_SCOPING\_V1.md | A `.xcol` file becomes the 27th kind, so COPY, ERASE, RENAME and backup handle it. |
| SQLSEL planner | docs: SQLSEL\_ACCESS\_PATH\_MAP\_V1 (2026-12-16) | Rule-based, no statistics, no cost model, picks a tag by field. A column sidecar gives it per-block min and max, which are its first real statistics. Hash joins and greedy join order already exist. |
| Memory budget (SET MEMORY, rulings M-a..M-l) | docs/maintenance/X64BASE\_MEMORY\_BUDGET\_SCOPING\_V1.md | Column scans must stay inside the budget's work share and spill or refuse, never silently. SQLSEL today copies about 1.5 KB a row. |
| DuckDB as an oracle; TPC-H, TPC-DS, TPC-E bundles; benchmark recipe book (AIF-207) | systems/tpch\_derived and siblings; tools/recipes | A ready column-store yardstick and a ready measurement harness. The 2026-12-15 report is the reference baseline. |
| Pseudo-SAP (psap) S/4-style bundle | dottalkpp/data/systems/s4style\_erp | Wide ERP tables (VBAP, BSEG style) with reporting queries: the workload HANA was built for. |
| SQLite, JSON, CSV, GeoJSON, vCard and GEDCOM I/O (AIF-206) | IMPORTSQL FORMAT, DDL SEED, EXPORT, tools/xfmt | The pattern a Parquet reader and writer (C4) plugs into: second row reader, publish after verify, an xfmt equivalence rule. |

The current gap, from the 2026-12-15 reference baseline on Grimwood:

| Workload | x64base | Other engine | Notes |
| --- | --- | --- | --- |
| TPC-H SF1, 23 queries | 692 s | DuckDB 1.73 s (1 thread 2.30 s) | Cores are not the gap: DuckDB on one thread is still about 300 times faster |
| TPC-H SF1, same 20 queries | 555 s | Access 924 s | A row store we already beat on total |
| TPC-DS SF0.01 | 60.4 s | DuckDB 1.43 s |  |
| COUNT FOR, 1M rows, Windows | 17 to 20 s | SQLSEL COUNT about 1 s | DQ-0098: the dBASE-language path is still per-row |

## Prior art outside

Every major engine that serves both writes and reports uses the same split: a row-friendly place for new data and a column-friendly place for reading, joined by a merge. They differ in which one is the truth.

| System | How it stores columns | How writes reach the columns | What we borrow |
| --- | --- | --- | --- |
| [SAP HANA](https://arxiv.org/pdf/2404.15670) | Main column store with a global dictionary per column | Row-wise L1 delta, then a columnar L2 delta, then a delta merge into main | The main and delta design (C3), dictionary encoding of C fields |
| [Oracle Database In-Memory](https://arxiv.org/pdf/2404.15670) | Dual format: row buffer cache is the truth, plus an in-memory column store (IMCUs) | IMCUs are immutable; changes are logged beside them and a threshold triggers a rebuild | Row table stays the truth and the column copy is rebuildable (C1) |
| [SQL Server columnstore](https://learn.microsoft.com/sql/relational-databases/indexes/columnstore-indexes-data-loading-guidance) | Rowgroups of 102,400 to 1,048,576 rows, compressed per column | Small loads go to a row delta store; a background tuple mover compresses closed rowgroups about every 5 minutes. A nonclustered columnstore on a row table never takes inserts directly. | A column copy as a kind of index on a row table (C1), a measured threshold for when to compress |
| [DuckDB](https://duckdb.org/2022/10/28/lightweight-compression.html) | Row groups of about 120K rows, split into column segments; compression picked per segment | Single-file database with its own transactions | Batches of [2,048 values](https://duckdb.org/docs/2.0/internals/vector.html) (C0), per-segment compression choice, our oracle |
| [ClickHouse MergeTree](https://clickhouse.com/docs/optimize/sparse-primary-indexes) | One `.bin` file and one `.mrk` mark file per column; granules of 8,192 rows | Inserts write new immutable parts that are merged in the background | A sparse index with one mark per granule (block min and max), parts and merges |
| [MonetDB](https://en.wikipedia.org/wiki/MonetDB) (CWI, 2002, MPL 2.0) | Each column is a BAT (object id plus value) | Column-at-a-time from the start | The teaching history: MonetDB, then X100/VectorWise, the research line behind vectorized execution |
| [Apache Parquet](https://parquet.apache.org/docs/file-format/) (Apache 2.0) | File of row groups, each holding one column chunk per column; metadata in a footer read first | Write-once files | The interchange format (C4), and the idea of a footer that lets a reader fetch only the columns it needs |
| Apache Arrow (Apache 2.0) | In-memory columnar layout shared between processes | Not a store | A possible in-memory batch layout for C0; credit only, no dependency planned |

All the open-source pieces we would read or credit are under permissive licences (Apache 2.0, MIT for DuckDB, MPL 2.0 for MonetDB). We copy ideas and names of public formats, not code.

## Options with pros and cons

Five options were weighed. They are not exclusive: the recommendation combines B, C and E in that order.

| Option | What it is | Pros | Cons | Engine core | Cost |
| --- | --- | --- | --- | --- | --- |
| A. Hand analytics to DuckDB | Export x64 tables (SQLite, CSV, later Parquet) and run reports in DuckDB | Nearly free; DuckDB is excellent | Not dogfooding; x64base learns nothing; students see a hand-off, not a design | None | Bronze |
| B. Batch evaluator over rows | Evaluate WHERE, expressions and aggregates on blocks of 2,048 rows from RowSource, with field offsets resolved once | Attacks the cost Ticket B measured; helps every query, not just analytics; no new file; helps COUNT FOR (DQ-0098) too | Row bytes still read in full, so it is capped by I/O on wide tables; no compression | Probably none (cli and sqlsel) | Silver |
| C. Column sidecar (read copy) | A rebuildable `.xcol` per table, column by column in blocks, with min and max per block; row table stays the truth | The HANA, Oracle and SQL Server pattern; reads only the named columns; block skipping; compression; safe because it can always be deleted and rebuilt | A second copy on disk; must be stale-checked on every write; needs a merge story for busy tables | Possibly one new write hook | Gold |
| D. Columnar table type | A new table kind whose only storage is columns, like a HANA column table or ClickHouse MergeTree | The fastest reads; the purest teaching example | Every command (APPEND, REPLACE, LOCATE, BROWSE, PACK, CDX) written twice; no DBF or VFP compatibility; a second record model inside src/xbase | Large | Platinum |
| E. Parquet interchange | EXPORT and IMPORTSQL FORMAT PARQUET, later read Parquet files in place | Trades data with DuckDB, Spark, pandas and Power BI; well-specified open format | Needs a Parquet library or our own writer (Thrift footer, encodings); no speed-up inside x64base by itself | None | Silver |

Why not D now: it is the option HANA itself took, but HANA was built columnar from the start. For x64base it would mean a second storage engine with its own locking, recovery and index story. Option C gets most of D's read speed while every existing command keeps working on the row table. D stays open as a later step if C's measurements show the sidecar's write cost cannot be made small.

Why B comes first: Ticket B already proved that changing the layout without changing the evaluator buys nothing. A column sidecar read by today's one-row-at-a-time evaluator would repeat that result.

## Recommended design

The x64 row table stays the only truth, and a `.xcol` column sidecar is a derived read copy that SQLSEL uses only when it is provably fresh. This is the Oracle and SQL Server nonclustered-columnstore model, with HANA's delta and merge added in phase C3.

```mermaid
flowchart LR
  W[Writes: APPEND, REPLACE, IMPORT, SQLSEL DML] --> T[x64 row table, the truth: .dbf + .dtx + CDX/LMDB]
  T -->|BUILDCOL, merge| X[Column sidecar .xcol: blocks, min/max, encodings]
  T --> D[Delta, phase C3: writes since the last build]
  Q[SQLSEL query] --> P{Planner: is the sidecar fresh?}
  P -->|stale or missing| R[Row scan, C0: RowSource blocks, batch evaluator]
  P -->|fresh| C[Column scan, C1-C2: named columns only, skips blocks]
  X --> C
  D --> C
```

Writes only ever touch the row table. The sidecar is built from it and merged into it, and the planner falls back to the row path whenever the sidecar is stale.

**The `.xcol` file.** One file per table, beside the `.dbf`, registered as a sidecar kind in the file set BOM.

- A header with a format stamp (like LMDB's KEY\_FORMAT), the source table's identity, its record count and a write generation.
- Rows grouped into blocks of a fixed size. 8,192 rows is the starting proposal (ClickHouse's granule); the real number comes from a measured sweep, per your crossover rule.
- Per block and per column: min, max, NULL count and a byte offset. This is the zone map that lets a scan skip blocks.
- Column encodings chosen per block: plain, dictionary for C fields, run-length for repeats, and frame-of-reference bit packing for N, I, D and T. No general-purpose compressor in the first version.
- The deleted flag is its own column. M and W fields store DTX object ids only; the bytes stay in the `.dtx`.
- Native NULL uses a per-block NULL bitmap, following rulings R1 to R5.

**Freshness.** A sidecar is fresh only when its stamped generation equals the table's. Any write that the sidecar does not see makes it stale, and a stale sidecar is ignored, never trusted. The cleanest source for that generation is a counter in the x64 header that every write bumps. That is an engine-core change, so it is ruling CS-d.

**Commands, in the house style.**

- `BUILDCOL <table> [FIELDS <list>]` builds or rebuilds the sidecar through RowSource block reads, the way BUILDLMDB builds an index.
- `DROPCOL <table>` removes it.
- `SET COLUMNAR ON | OFF | AUTO` (AUTO by default once proven) lets a class compare both paths on the same query.
- STATUS and DESCRIBE show whether a sidecar exists, which fields it holds, and whether it is fresh.
- SQLSEL prints its access path, for example `access: column scan LINEITEM (4 of 16 cols, 61 of 733 blocks)`, so the choice is visible and testable.

## Phases, measurement and teaching value

Each phase is its own PR with its own spec, and the next phase starts only when the gate's numbers are in the recipe book ledger. Day-to-day work runs at SF0.01 and SF0.1; SF1 is rerun only at the end of a phase, against the 2026-12-15 reference baseline.

| Phase | Delivers | Gate to pass | Touches src/xbase |
| --- | --- | --- | --- |
| C0 batch evaluator | WHERE, expressions and aggregates run on blocks of rows from RowSource; field offsets resolved once per query | COUNT FOR on 1M rows well under today's 17 to 20 s; TPC-H SF0.1 total down; Cascade and TPC oracles still match row for row | No |
| C1 column sidecar | `.xcol` format, BUILDCOL, DROPCOL, STATUS and DESCRIBE lines, BOM registry entry, stale detection | Build time and size per table measured; sidecar rebuilt from scratch is byte-identical; any write marks it stale | Only if ruling CS-d picks a header generation counter |
| C2 SQLSEL reads columns | Planner uses fresh sidecars for scans, GROUP BY and join build sides; block skipping by min and max; EXPLAIN-style access line | Same results as the row path on every TPC-H, TPC-DS and psap query; per-query speed-up reported with the four-question write-up | No |
| C3 delta and merge | Writes after a build land in a small delta that scans read with the sidecar; MERGECOL folds it in; a measured row threshold triggers it | Sidecar stays usable under a TPC-C style write load; merge cost measured; crash during merge leaves the old sidecar valid | Likely, for the write hook (scope check first) |
| C4 Parquet | EXPORT ... PARQUET and IMPORTSQL FORMAT PARQUET, xfmt equivalence rule, DuckDB as the independent reader | Round trip through DuckDB matches value for value | No |

**What gets measured.** Every phase reports wall time, CPU time, peak memory and bytes read, for x64base row path, x64base column path, DuckDB and Access on the same machine. Correctness stays pass or fail; speed gets the four questions: why slower, can it be fixed, can it be improved, why are others better.

**Teaching value.** The same query can run both ways with `SET COLUMNAR OFF` and `ON`, so a class can see bytes read drop and blocks skipped. The pseudo-SAP bundle turns this into the HANA story: wide ERP tables, reporting sums, and why SAP moved S/4HANA to a column store. It also makes a natural Pinocchio milestone: "has a column store, like a real RDBMS".

## Risks and what we will not do

The biggest risk is a stale sidecar giving a wrong answer, so the design refuses to trust one rather than trying to keep it right.

| Risk | What could go wrong | How the design handles it |
| --- | --- | --- |
| Stale read | A write the sidecar never saw, from another process, an old exe, or a VFP or DBF tool | Generation check on every open; mismatch means row path, never a guess. Old exes that don't bump the counter are the hard case, so ruling CS-d matters. |
| Second copy on disk | Up to roughly the size of the selected columns again | FIELDS list lets a class build only the columns it scans; compression usually keeps it below the row file |
| Write slowdown | Delta upkeep adds cost to every write | Nothing on the write path until C3; C3's cost is measured against the bulk-write numbers before it ships |
| Evaluator rewrite breaks results | Two evaluators that disagree | Row path stays the reference; every spec runs both ways and compares |
| Memory | Column batches inside SQLSEL's already large per-row copies | Batches are charged to SET MEMORY's work share; spill or refuse, never silent |
| Scope creep into the core | "Just one more hook" in src/xbase | Each core touch is listed as a ruling with its own scope check |

Not in this proposal:

- A columnar table type with no row copy (option D).
- Vendoring Apache Arrow or the Parquet C++ library before C4 picks its writer on licence and size.
- Multi-threaded scans; the 12-15 sweep showed today's parallel path loses, so threads wait until single-thread batches are proven.
- Any change to VFP or dBASE file compatibility: a `.dbf` without a sidecar behaves exactly as today.

## Rulings for Derald

Ten rulings decide the lane. CS-d and CS-h touch the engine core and need your scope check whatever else you pick.

| Ruling | Question | Recommendation |
| --- | --- | --- |
| CS-a | Which design? | Column sidecar beside the row table (option C), not a columnar table type (D) |
| CS-b | Order of work | C0 batch evaluator first, then C1 to C3, then C4 Parquet |
| CS-c | Which copy is the truth? | The x64 row table, always; a sidecar can be deleted and rebuilt with no loss |
| CS-d | How is freshness known? | A write-generation counter in the x64 header, bumped by every write (engine core) |
| CS-e | Block size | Start at 8,192 rows, then fix the default from a measured sweep |
| CS-f | Encodings in the first version | Plain, dictionary, run-length and frame-of-reference only; no general compressor |
| CS-g | Command names | BUILDCOL, DROPCOL, MERGECOL, SET COLUMNAR ON, OFF or AUTO |
| CS-h | Delta and merge (C3) | Build it, but only after C2's numbers are in, and with its own scope check for the write hook |
| CS-i | Parquet (C4) | Yes, as interchange through EXPORT and IMPORTSQL, writer chosen on licence and size at that time |
| CS-j | Lane home | A new dev-queue row and AIF number at landing, lane `columnar_storage`, background priority behind ODBC |

## Credits and sources

Ideas borrowed here get a credit line in the manual and on the site when the lane lands: SAP HANA (main and delta), Oracle Database In-Memory (dual format), Microsoft SQL Server (columnstore, delta store, tuple mover), DuckDB (vectors, per-segment compression; MIT), ClickHouse (granules and marks; Apache 2.0), MonetDB and CWI (BATs, column-at-a-time; MPL 2.0), Apache Parquet and Apache Arrow (Apache 2.0).

- Zhang, Li, Zhang, Zhang and Feng, [HTAP Databases: A Survey](https://arxiv.org/pdf/2404.15670), for HANA, Oracle and SQL Server merge designs
- Microsoft Learn, [Columnstore indexes: data loading guidance](https://learn.microsoft.com/sql/relational-databases/indexes/columnstore-indexes-data-loading-guidance)
- DuckDB, [Lightweight compression in DuckDB](https://duckdb.org/2022/10/28/lightweight-compression.html) and [Vectors](https://duckdb.org/docs/2.0/internals/vector.html)
- ClickHouse, [A practical introduction to primary indexes](https://clickhouse.com/docs/optimize/sparse-primary-indexes)
- Apache Parquet, [File format](https://parquet.apache.org/docs/file-format/)
- Wikipedia, [MonetDB](https://en.wikipedia.org/wiki/MonetDB)
- In tree: Ticket B and the in-memory tables lane (src/AIPortal/sessions/2026-07-21\_claude\_recno64\_indextxn\_onboarding/), include/cli/bulk\_source.hpp, include/xbase/index\_hooks.hpp, and the 2026-12-15 TPC comparison report

## C0a result (2026-12-18 PT)

Prior art found while starting C0: the scan-evaluator lane (M1 compile once, M2
selective decode) already lived in `src/cli/scan_selector.cpp`, but its loop
called `gotoRec()` -- a seek, a read and a FULL decode -- and then read the row a
second time for the selective-decode predicate. C0a reads a whole-table
physical-order FOR scan in 4 MiB blocks through `cli::bulk::RowSource` (the
reader a plain COUNT already used) and makes the per-row walk read each row
once. Index order, scopes other than ALL and SET FILTER keep the per-row walk.
`DOTTALK_BULK=0` forces the per-row walk.

| Build (Linux cloud, 1M rows, `COUNT FOR C > 50`) | Wall time |
| --- | --- |
| development 803454d (before) | 1.49 s |
| C0a, per-row walk (`DOTTALK_BULK=0`) | 0.98 s |
| C0a, block walk | 0.45 s |

Windows numbers come from the Grimwood check (DQ-0098 measured 17 to 20 s there).
Same transcript from the old build, the new build and the new build under
`DOTTALK_BULK=0` (spec SCAN_BLOCK_READ plus a wider differential script).

## C0b result (2026-12-18 PT): bound predicate leaves

Profile after C0a (Linux, 1M rows): reading the table was a few hundredths of
a second; the rest was the compiled evaluator's per-row overhead -- a
field-name lookup per reference (upper-case copy + hash), dynamic_casts to
find each node's kind, and std::function calls into the record view. The
decode itself was small.

C0b (`src/cli/expr/bound_predicate.cpp`, called from the scan selector) walks
the compiled program once and binds simple leaves: an N/F field against a
number, a C field against a text literal that is not a number, either side,
under AND, OR and NOT. Each row gets True, False or Defer. Defer runs the
evaluator for that row, unchanged, so a row the bound form cannot decide for
certain (a blank or NULL number, a function call, a field against a field)
gets exactly today's answer. AND/OR settle a row only where `BoolBin::eval`
would not have evaluated the right side.

| Linux cloud, 1M rows, warm cache, incl. start-up | before | C0b |
| --- | --- | --- |
| `COUNT FOR C > 50` | 0.52 s | 0.19 s |
| `COUNT FOR C > 50 .AND. G = 'G0001'` | 0.72 s | 0.20 s |
| `COUNT FOR A > 10 .AND. C > 50 .AND. B > 'K0005'` | 1.09 s | 0.27 s |
| `COUNT FOR B = 'k000007919'` | 0.70 s | 0.16 s |

Proof: about 2,900 generated predicates (three seeds) over an x64 and a VFP
table with NULLs, blanks, padding, mixed case and deleted rows, under SET CASE
and SET DELETED both ways, gave identical transcripts with and without
`DOTTALK_BOUND_EVAL=0`; about 70% of row verdicts were decided by the bound
form. Spec SCAN_BOUND_EVAL guards twelve count blocks.

What is left (C0c candidates, measure first): `strtod` per numeric leaf per
row (about a quarter of the remaining time), a string copy per text leaf, and
D (date) leaves, which TPC-H uses heavily and C0b leaves to the evaluator.
True column-at-a-time batches need field bytes straight from the block
buffer; that is the C1 sidecar's job, not a reason to touch the core now.

## C0c result (2026-12-18 PT): the visibility gate and date leaves

Measured first, on the 1M-row table with a date column (Linux, best of 3,
incl. start-up): `C > 50` 0.19 s, `G = 'G0001'` 0.15 s, `D > '1995-01-01'`
0.73 s, `D >= CTOD("1995-01-01")` 2.01 s. Three findings:

1. `filter::visible` -- the SET FILTER / SET DELETED gate that LIST, COUNT,
   LOCATE, SCAN and logical navigation all ask -- built a full record view
   (four `std::function`s and a shared cache) for every row even when no
   filter and no FOR would read it: about a third of a COUNT FOR after C0b.
   It now builds the view only when one of them will.
2. Date leaves were not bound, so a TPC-H-style date predicate paid the whole
   general path. A D field against `'YYYY-MM-DD'` (or a date literal) now
   binds: decided when the stored value is exactly eight digits (what
   `normalize_for_compare('D')` returns unchanged), Defer otherwise.
3. `CTOD("...")` is re-expanded as text on every row (the predicate is not
   hoistable): 2 s. Not changed here -- it is the shared expression
   preprocessing every command uses, so it gets its own step.

| Linux cloud, 1M rows, best of 3, incl. start-up | before | C0c |
| --- | --- | --- |
| `COUNT FOR C > 50` | 0.18 s | 0.11 s |
| `COUNT FOR A > 10 .AND. C > 50 .AND. B > 'K0005'` | 0.26 s | 0.19 s |
| `COUNT FOR G = 'G0001'` | 0.15 s | 0.07 s |
| `COUNT FOR D > '1995-01-01'` | 0.75 s | 0.09 s |
| `COUNT FOR '1995-01-01' <= D .AND. C > 50` | 0.91 s | 0.11 s |

Proof: about 3,000 generated predicates (three seeds) with number, text and
date leaves (NULL and blank dates, bad ISO text, 8-digit text, opaque date
functions), COUNT / COUNT LIST / LIST, SET CASE, SET DELETED and SET FILTER,
over an x64 and a VFP table: identical transcripts from the new build, the
new build under `DOTTALK_BOUND_EVAL=0`, and the base build. All 194
registered specs: identical PASS/FAIL verdicts, base vs new (Linux).
SCAN_BOUND_EVAL gains B13-B16.

Not in the FOR grammar today, noticed while measuring: `DATE '1995-01-01'`
and `{^1995-01-01}` (SQLSEL accepts the first).

## C0d result (2026-12-18 PT): constant calls expanded once

Owner go 2026-12-18 PT on the C0c finding 3. Before a scan, `compile_bool_predicate`
compiles a FOR once and reuses it on every row, but only when the text
preprocessing (`expand_value_builtins_in_text`, `fold_constant_date_algebra_in_text`)
changed nothing: an expanded call such as `UPPER(NAME)` differs per row. A
call such as `CTOD("1995-01-01")` expands to the same text on every row, yet
paid the per-row path anyway (expand, fold, compile, evaluate: ~2 us a row).

`hoistable_predicate_source` (src/cli/expr/value_eval.cpp) now also accepts
changed text when every expanded call is constant:

1. the function is on an ALLOW-list of functions that always give the same
   answer for the same input (CTOD, DTOC, DTOS, DAY, MONTH, YEAR, GOMONTH,
   DATEADD, DATEDIFF, the string functions, the numeric ones). Clock and
   random functions (DATE, TODAY, TIME, NOW, SECONDS, the U* forms, RAND),
   file functions (FILE, FILETOBLOB, BLOBTOFILE) and user-defined functions
   are absent, so they keep their per-row value; a function added later stays
   per row until it is listed;
2. its arguments hold only literals and nested listed calls -- no field,
   `$` variable, `&` macro or `{...}` block;
3. per row, `eval_bool` tries the legacy predicate chain (FIELD OP VALUE, no
   quotes or parens) before `compile_where`, and the two disagree on C fields:
   `C > STR(50, 5, 2)` expands to the bare number `50.00`, which the chain
   compares as text and the compiled program as a number. Chain-shaped text
   is hoisted only when every field it names is N, F or D.

`DOTTALK_CONST_FOLD=0` turns it off. The bound form (C0b/C0c) also gains a
D field against a number, which is what an expanded `CTOD()` becomes; it
compares the same two numbers `compare_exprs` does.

| Linux cloud, 1M rows, incl. start-up | before | C0d |
| --- | --- | --- |
| `COUNT FOR D >= CTOD("1995-01-01")` | 1.88 s | 0.08 s |
| `COUNT FOR D >= CTOD("1995-01-01") .AND. C > 50` | 3.92 s | 0.11 s |
| `COUNT FOR CTOD("1995-01-01") - 30 < D` | 2.92 s | 0.08 s |
| `COUNT FOR C > VAL("50")` | 2.50 s | 0.10 s |
| `COUNT FOR G = UPPER("g00001")` | 2.13 s | 0.06 s |
| `COUNT FOR D < DATE()` (stays per row) | 2.18 s | 2.16 s |
| `COUNT FOR UPPER(G) = "G00001"` (field argument, per row) | 1.94 s | 1.98 s |

Proof: about 7,900 generated predicates (seven seeds) mixing number, text,
date and constant-call leaves (CTOD with good, bad and empty text, CTOD +/- N,
GOMONTH, VAL, ROUND, STR, LEFT, PADR, UPPER/LOWER of literals, DATE(), RAND(),
and calls over fields such as `CTOD(DTOC(D))`), COUNT / COUNT LIST / LIST,
SET CASE, SET DELETED and SET FILTER over an x64 and a VFP table: identical
transcripts from the base build, the new build, and the new build under
`DOTTALK_CONST_FOLD=0` and `DOTTALK_BOUND_EVAL=0`. The first run of that
test found the STR() case of rule 3, which is why the rule exists.
SCAN_BOUND_EVAL gains B17 (constant calls) and B18 (cases that keep their
per-row answer).

Left for later: the expansion turns a numeric-looking TEXT result (STR,
LOWER('12.5')) into a bare number, so it compares as a number on the compiled
path. That is today's behaviour on both paths and is not changed here.

## C0e result (2026-12-18 PT): one clock read per scan and per statement

Owner ruling 2026-12-18 PT: "fix the date read", and check SQLSEL too. The
Windows C0d check showed a FOR with DATE() still on the per-row path (~20 s
per 1M rows). Measured on Linux before the change:

- `COUNT FOR D < DATE()` expanded DATE() as text and recompiled on every row
  (3.0 s on 1M rows).
- SQLSEL compiles its WHERE once, but its `FunctionCall` node read the clock
  on every row: `WHERE D < DATE()` 1.14 s against 0.45 s for
  `D < DATE '1995-01-01'`, and `COUNT(DISTINCT SECONDS())` over 1M rows was
  550 -- one statement saw 550 different instants.

The change, in two parts:

1. `dottalk::date::ClockPin` (src/cli/expr/date/date_utils.*): while a pin is
   alive on a thread, `now_local()`, `now_utc()` and `clock_now()` (used by
   SECONDS()) return the instant the OUTERMOST pin was taken, rendered once.
   `collect_selected_recnos` pins for a whole FOR scan; SQLSEL pins in
   `try_execute_select` and both `execute_dml_statement` entries, so a
   subquery keeps its statement's instant. This is ISO SQL's rule for
   CURRENT_DATE / CURRENT_TIMESTAMP (one value per statement).
2. The C0d allow-list gains the clock functions (DATE, TODAY, TIME, SECONDS,
   NOW, DATETIME, UDATE, UTIME, UNOW, UDATETIME), so a FOR such as
   `D < DATE()` is expanded and compiled once per scan. RAND() is not a clock
   and stays per row.

`DOTTALK_CLOCK_SNAPSHOT=0` restores the per-row clock read for both.

| Linux cloud, 1M rows, incl. start-up | before | C0e |
| --- | --- | --- |
| `COUNT FOR D < DATE()` | 3.00 s | 0.09 s |
| `COUNT FOR D <= TODAY() .AND. C > 50` | 4.71 s | 0.13 s |
| `SQLSEL ... WHERE D < DATE()` | 1.14 s | 0.62 s |
| `SQLSEL SELECT COUNT(DISTINCT SECONDS())` | 550 | 1 |
| `COUNT FOR YEAR(D) = YEAR(DATE())` (field argument, per row) | 3.81 s | 3.70 s |

Proof: the C0d generated predicates (seven seeds, ~7,900) give identical
transcripts on the C0d build, the C0e build and C0e with
`DOTTALK_CLOCK_SNAPSHOT=0`; all registered specs give the same verdicts;
SCAN_BOUND_EVAL B19 checks that two SECONDS() reads in one row agree and
that one SQLSEL statement sees one instant.

Not changed: ISO `CURRENT_DATE` / `CURRENT_TIMESTAMP` are not SQLSEL
keywords today (SQLSEL reads them as column names); DATE() and NOW() are the
spellings that work. A FOR whose function calls read a field (such as
`YEAR(D) = YEAR(DATE())`) keeps the per-row text path, but its clock reads now
share the scan's instant.

### C0e follow-up (2026-12-18 PT): ISO CURRENT_DATE and friends in SQLSEL

Owner "yes to time/date". SQLSEL read `CURRENT_DATE` and `CURRENT_TIMESTAMP`
as column names. Each bare ISO datetime value function (outside quotes, not
qualified, not followed by `(`) now becomes the engine function that already
means it, so the statement's clock pin covers it:

| ISO word | engine function | zone |
| --- | --- | --- |
| `CURRENT_DATE` | `DATE()` | local calendar date |
| `CURRENT_TIME` | `UTIME()` | UTC (ISO: with time zone) |
| `CURRENT_TIMESTAMP` | `UNOW()` | UTC, the zone T fields are stored in |
| `LOCALTIME` | `TIME()` | local |
| `LOCALTIMESTAMP` | `NOW()` | local |

No column of these names exists in the tree (Cascade, TPC-derived and
pseudo-SAP schemas and fixtures checked); ISO reserves them. The FOR grammar
is unchanged. SQLSEL_STANDARD_SQL gains DT-S19..S22 against SQLite, which
passes in UTC, Los Angeles and Tokyo.

Found on the way (DQ-0116, not fixed here): a date-time minus
`INTERVAL n DAY` subtracts n from the YYYYMMDDhhmmss number, so
`NOW() - INTERVAL 1 DAY` is one second earlier. Only D values do day
arithmetic today.

### C0e follow-up (2026-12-18 PT): INTERVAL on date-times (DQ-0116)

Found while testing `CURRENT_TIMESTAMP - INTERVAL`: the parser turned
`x - INTERVAL n DAY` into plain `x - n`. That is right for a D value (date
arithmetic) and wrong for a date-time, whose value is the number
YYYYMMDDhhmmss: `NOW() - INTERVAL 1 DAY` came out one second earlier, and
`T + INTERVAL 1 MONTH` lost its time (GOMONTH returns a date). A FOR
condition had a second form of the same bug: its constant calls reach the
parser as bare numbers, so `CTOD("2024-03-01") - INTERVAL 1 DAY` was
20240300.

Fix (SQL standard: a timestamp plus an interval is a timestamp). The parser
still builds the same nodes (an Arith for DAY, GOMONTH for MONTH/YEAR), so
every walker that collects columns or checks names is unchanged, but it
marks them as INTERVAL nodes. When the row is evaluated, a date-time base
(a T field, TIMESTAMP '..', NOW(), UNOW(), DATETIME(), UDATETIME(), or a
whole 14-digit number that reads as a valid stamp) moves as a date-time:
DAY, MONTH and YEAR move the date part and keep the clock time (MONTH clamps
the day, as GOMONTH does), and the new HOUR, MINUTE and SECOND units carry
across midnight. A D value, or an 8-digit number that reads as a date, does
date arithmetic as before; HOUR/MINUTE/SECOND on a date, a blank date-time
and a fractional count refuse. SQLSEL projects the result as a T column.

Proof (Linux, core-lmdb build):

- SQLSEL_STANDARD_SQL: seven more row sets (DT-S23..S29) equal SQLite's
  `datetime(TS, '-1 day' | '+1 month' | '+90 minutes' | ...)` and
  `date(DT, ...)`, plus a projected line and two refusals: 29/29 (UTC,
  Los Angeles and Tokyo).
- SCAN_BOUND_EVAL B20: the same rules in a FOR, where NOW() and CTOD() reach
  the parser as bare numbers; 20/20, also with each of DOTTALK_BOUND_EVAL,
  DOTTALK_CONST_FOLD and DOTTALK_CLOCK_SNAPSHOT set to 0.
- Differential against Python `datetime`: 750 random predicates
  (`T +/- INTERVAL k unit op T2`, `D +/- INTERVAL k unit op D2`, month ends,
  23:59:59 rows), each run as COUNT FOR and as SQLSEL COUNT(*): 0 differ.
  The previous build differs on 44 of the first 150.
- Every regression spec: the same verdicts before and after.

Note: SQLite's `+1 month` overflows (Jan 31 -> Mar 3) where x64base clamps
(Jan 31 -> Feb 28/29, as GOMONTH and most SQL engines do), so the oracle rows
avoid month-end starts.

### C0 follow-up: number fields read with std::from_chars (DQ-0122, 2026-12-18 PT)

Profile of `COUNT FOR C > 50` over 1M rows (Linux): strtod and its helpers
(str_to_mpn, round_and_return) took about 38% of the scan, because every
N/F field value is text in the row and is parsed per row.
`DbArea::fieldNumFromBuffer` (src/xbase/record_view.cpp, engine core; owner
approved the change 2026-12-18 PT) now trims blanks and tries
`std::from_chars` first. It takes the value only when the whole trimmed text
parses; anything else (signs or forms from_chars refuses, junk, overflow)
goes to the old strtod path unchanged. `DOTTALK_FAST_NUM=0` turns the fast
path off (fallback).

| Measure (Linux, 1M rows) | strtod | from_chars first |
|---|---:|---:|
| 5 x `COUNT FOR C > 50`, incl. start-up | 0.45 s | 0.27 s |

Proof: a test program compared both parsers on 5,300,030 strings (edge
cases, every N width and scale, random doubles): 0 differ. All registered
specs give the same verdicts with and without the change.

### C0e follow-up (2026-12-18 PT): DATE and TIMESTAMP literals in a FOR (DQ-0123)

SQLSEL has read `DATE 'YYYY-MM-DD'` and `TIMESTAMP 'YYYY-MM-DD hh:mm:ss'`
since TPC-H round A and OI-085, and the shared expression parser knows both,
but `COUNT FOR D > DATE '2024-01-01'` refused ("unexpected input after the
end of the expression"). The cause was not the grammar: the FOR text
normalizer (normalize_unquoted_rhs_literals, which turns `NAME = SMITH` into
`NAME = "SMITH"`) quoted the bare word DATE, so the parser saw
`D > "DATE" '2024-01-01'`. A parenthesised condition or a literal on the
left already worked, which is how the cause was found.

Fix: the normalizer leaves DATE, TIMESTAMP and DATETIME alone when a quoted
text follows them. Two related gaps closed at the same time:

- An impossible `DATE '2024-13-01'` or `DATE '2024-02-30'` passed the shape
  check and matched no row, silently, in SQLSEL and in FOR. It now refuses
  ("is not a calendar date"), as SQL does.
- The Visual FoxPro strict date `{^2024-01-01}` is not part of this grammar
  (`{..}` is the DotScript bridge form). It still refuses, now with a message
  that names `DATE '...'` instead of "unexpected character '{'".

A FOR with a DATE literal binds like one with ISO text (C0c date leaf): on
1M rows `D > DATE '1995-06-01'`, `D > '1995-06-01'` and
`D > CTOD("1995-06-01")` take the same time. Proof: SCAN_BOUND_EVAL B21
(TIMESTAMP with and without a zone offset, TIMESTAMP + INTERVAL, the two
refusals) and B22 (B13/B14 with DATE literals): 22/22, also with each switch
off; every spec the same verdicts before and after.
