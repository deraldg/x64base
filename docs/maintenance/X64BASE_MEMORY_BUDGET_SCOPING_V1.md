# One memory budget for the engine -- scoping (V1)

Status: review-needed until committed. Author: Claude (member.ai.claude.cowork),
for member.derald. Written 2026-12-17 PT, thread "Scope one memory budget for
the engine". Dev queue item DQ-0082. Scoping only: no engine code changes until
the owner rules.

**Owner ruling 2026-12-17 ~8:42 PM PT: all rulings M-a..M-l approved as
recommended, and "start fixes" (B1 = DQ-0089, then B2 = DQ-0090, each its
own PR).**

Owner, 2026-12-17 PT: "we have not optimized our app to take advantage of lots
of ram, we have such a tiny 12mb footprint, and we are building tiny little
baby buffers" and "we should of done it first".

## 1. The finding in plain words

The idle footprint is small (measured 14.6 MB peak on Linux). The engine does
build small fixed buffers in some places. But measuring showed a second
problem, and it is the bigger one: several paths have NO limit at all. They
hold a whole table (or a whole join) in memory, at many times the table's size
on disk, and nothing checks the machine first.

Measured on a 1,000,000-row table that is about 49 MB on disk (49 bytes a row):

| Operation | Peak memory |
|---|---|
| idle start, no table | 14.6 MB |
| COUNT FOR (xBase scan) | 37 MB |
| COPY TO ... AS X64 | 17 MB |
| INDEX ON B TAG B (LMDB) | 95 MB |
| SORT TO ... ON B DESC | 122 MB |
| SQLSEL ... ORDER BY B DESC LIMIT 5 | 178 MB |
| IMPORTSQL of the 1M-row file | 259 MB |
| SQLSEL ... GROUP BY G (1,000 groups) | 404 MB |
| SQLSEL UPDATE ... WHERE A < 0 (changes NO rows) | 1,561 MB |
| SQLSEL 2-table JOIN, 1M x 1M on A | 1,779 MB |

On the 4 GB Surface, a 2-3 million row join or UPDATE would exhaust RAM and
end in swapping or a crash, with no message. On Grimwood the same statement
"works" only because RAM is plentiful.

So the job is two-sided, and one budget answers both sides:

- **lift** the small fixed caps that are policy, not format (the 10,000-record
  table buffer is the clearest one), so big machines get big buffers;
- **bound** the paths that have no cap, so small machines refuse with a clear
  message, or chunk, or spill, instead of failing silently.

A third result changes what "bigger buffers" can buy: making the SQLSEL read
block bigger did not make scans faster (section 4.3). The speed lever is
fewer copies and less memory per row, not larger read blocks.

## 2. Prior art (rule: list what exists before proposing anything)

### 2.1 In our tree

| What | Where | What it gives the budget |
|---|---|---|
| Build vectors (AIF-044) | `config/build_vectors.cmake`, `config/build_vectors.hpp.in`, `BUILD VECTORS` command, `docs/maintenance/BUILD_VECTORS_LANE_V1.md` | The doctrine: "format geometry is fixed, engine policy is vectored". Its step 1 already asked to classify every limit as format-fixed / build vector / **runtime setting** / guardrail. A memory budget is the "runtime setting" class it named and never built. |
| VDISK sizing config (AIF-043) | `include/cli/vdisk_config.hpp`, `src/cli/vdisk_config.cpp`, `bin/vdisk.ini`, spec `src/AIPortal/sessions/2026-07-21_claude_recno64_indextxn_onboarding/VDISK_RAM_SIZING_AND_ADMIN_CONFIG_V1_20260721.md` | The exact pattern: mode auto/fixed/percent (25% default), floor 64 MB, ceiling 2048 MB, "never above half of physical RAM", warn at 80%, on_full warn/spill/fail. Physical and available RAM probes for Windows and POSIX already exist (`physical_ram_bytes()`, `available_ram_bytes()`). Note: `cmd_workspace.cpp:4604` says spill is NOT implemented and is treated as permission. |
| RAM posture | `xbase::ramfs` (`include/xbase/ramfs.hpp`), VDISK, WORKSPACE LOAD into RAM, `docs/maintenance/RAM_MINIDB_MEMO_WORKSPACE_OPERATIONS_V1.md` | Data residency in RAM. It is a user choice about where tables live, not working memory, so this plan keeps it as its own budget and reports the two together. |
| Bulk layer (12-14 universal buffering plan, rulings B-a..B-g approved 2026-12-14, PRs 226-238 merged) | `include/cli/bulk_source.hpp` RowSource (4 MiB blocks), `src/xbase/dbf_file.cpp:630` bulkAppend (4 MiB chunks), `include/cli/bulk_rows.hpp` (`DOTTALK_BULK`), plan https://claude.ai/artifact/CpgH4iazrYpyWzASDfVbJB, `docs/maintenance/X64BASE_BULK_WRITE_CODEVELOPMENT_GAINS_V1.md` | The shared read and write layers that a budget would size. The crossover sweep there found buffering never slower at any size. |
| Chunked COMMIT (rulings C-a..C-k approved 2026-12-17) | thread "Cut per-command and COMMIT overhead", design https://claude.ai/artifact/3mokgyqEDPjoQsrJptp69R; default in `cli::detail::default_commit_chunk_rows()` (`include/cli/settings.hpp`, phase 1 merged as PR 423, DQ-0080) | The first consumer. Its default lives in one function with a source tag (DEFAULT / ENV / SET); the budget adds a BUDGET source with no grammar change (agreed with that thread 2026-12-17 PT). |
| SET PARALLEL (AIF-168) | `src/cli/cmd_set.cpp:1747`, `DOTTALK_PARALLEL_ON` | The grammar pattern (`<n>|ON|OFF|DEFAULT <n>`, env at startup, STATUS) and a consumer: n workers each hold a private DbArea. |
| BUILDLMDB sort cap | `src/cli/cmd_buildlmdb.cpp:697` `kDefaultSortCapMiB = 2048`, env `DOTTALK_BUILDLMDB_MEM_MIB`; map 128 MiB and doubling | The one place that already has a memory cap and an env knob. It becomes a share of the budget. |
| Table buffer cap refusal (PR 421) | `include/cli/table_state.hpp:68` `kMaxChanges` = build vector `DOTTALK_TABLE_BUFFER_MAX_CHANGES` = 10,000 | Past 10,000 records the buffer now refuses instead of losing changes. The cap is a build vector, so today it can only move by rebuilding. |
| ABOUT memory line | `src/cli/about_info_win.cpp:141`, `about_info_posix.cpp:113` | A second copy of the physical-RAM probe (gap G8). |

### 2.2 Outside the tree

| Engine | Knob | Default | On exhaustion |
|---|---|---|---|
| PostgreSQL 18 | `shared_buffers` (page cache), `work_mem` (per sort or hash operation, not per query), `hash_mem_multiplier`, `maintenance_work_mem` (CREATE INDEX etc.), `temp_file_limit` | 128 MB, 4 MB, 2.0, 64 MB, no limit | each sort/hash spills to temp files past `work_mem`; a transaction over `temp_file_limit` is cancelled |
| DuckDB | `memory_limit`, `temp_directory`, `max_temp_directory_size` | 80% of physical RAM; `<db>.tmp`; 90% of free disk | sorts, aggregates, joins and windows spill; when spilling fails the query is cancelled with an out-of-memory error |
| SQL Server | `max server memory`, `min server memory` | effectively unlimited, 0 | dynamic within the bounds; Microsoft recommends setting max to about 75% of memory not used by other processes |
| SQLite | `PRAGMA cache_size`, `sqlite3_soft_heap_limit64` / `hard_heap_limit64` | about 2 MB page cache | frees cache pages first; otherwise SQLITE_NOMEM |

What the gold standard has in common: one top-level number per process, a
per-operation share for sorts and hashes, an explicit exhaustion policy
(spill, then a clear error), and a way to see what was used. The two
interactive or embedded engines (DuckDB, SQLite) derive their default from the
machine or keep it small; the server engines expect an administrator to set it.

Sources: [PostgreSQL resource settings](https://www.postgresql.org/docs/18/runtime-config-resource.html),
[DuckDB memory management](https://duckdb.org/2024/07/09/memory-management.html),
[SQL Server memory options](https://learn.microsoft.com/sql/database-engine/configure-windows/server-memory-server-configuration-options),
[SQLite memory allocation](https://sqlite.org/malloc.html).

## 3. Inventory of fixed sizes and unbounded paths

Measured against development `dd1dcf5` (2026-12-17 20:15 PT). "Class" uses
the build-vectors lane's words: format = must not change; policy = should come
from the budget; guard = a safety bound that stays fixed.

### 3.1 Fixed sizes

| Size | Value | Where | Class |
|---|---|---|---|
| Table buffer records per area | 10,000 | `config/build_vectors.cmake:24`, `include/cli/table_state.hpp:68` | policy (build vector today) |
| COMMIT chunk default | 10,000 rows (floor 1,000, ceiling 10M) | `include/cli/settings.hpp:85` (PR 423) | policy |
| SQLSEL source read block | 64 KiB | `src/cli/sqlsel_statement.cpp:1096` | policy (measured: no speed effect, 4.3) |
| RowSource read block | 4 MiB | `include/cli/bulk_source.hpp:50` | policy |
| Bulk append chunk | 4 MiB | `src/xbase/dbf_file.cpp:630` | policy (src/xbase) |
| RECALL bulk chunk | 10,000 records | `src/cli/cmd_recall.cpp:270` | policy |
| BUILDLMDB in-memory sort cap | 2048 MiB, env `DOTTALK_BUILDLMDB_MEM_MIB` | `src/cli/cmd_buildlmdb.cpp:697` | policy |
| BUILDLMDB entries per write txn | 1,000,000 | `src/cli/cmd_buildlmdb.cpp:695` | policy |
| BUILDLMDB start map | 128 MiB, doubles up to 16 times | `src/cli/cmd_buildlmdb.cpp:162`, `:696` | guard (LMDB grows it) |
| Runtime LMDB map | adopts the persisted size | `src/xindex/lmdb_backend.cpp:103`, `cdx_backend.cpp:243` | format/file-owned |
| CDX / CNX / SNX page | 4096 | `include/cdx/cdx.hpp:32`, `include/cnx/cnx.hpp:24`, `include/snx/snx.hpp:37` | format |
| WHERE expression cache | 256 entries, env `DOTTALK_WHERECACHE` | `include/cli/where_eval_shared.hpp:277` | policy (small) |
| Shell output buffer | 256 KiB | `src/cli/shell.cpp:166` | guard |
| x64base_sqld result frame | 4 MiB or 65,535 rows | `src/sqld/sqld_worker.cpp:72` | wire protocol, guard |
| SET PARALLEL width | ON = 8, range 2..64 | `src/cli/cmd_set.cpp:1747` | policy (threads, not bytes; workers split the work share) |
| VDISK budget | auto/percent 25%, 64..2048 MB, half of RAM max | `include/cli/vdisk_config.hpp:37-42` | its own budget |
| Record size ceiling / advisory | 16 MiB / 64 KiB | `config/build_vectors.cmake:18-19` | format and creation policy, stays a build vector |
| Table file stream | std::fstream default buffer (libstdc++ 8 KiB, MSVC 4 KiB) | `include/xbase.hpp:871` `_fp` | src/xbase; per-row readCurrent goes through it |
| Small display caps | ODBC 20/1000 rows, M365 50/200/500, SQLite 200/500, LOOP 10,000 iterations, BBS exchange 64 | `cmd_odbc.cpp:135`, `cmd_m365.cpp:158-169`, `cmd_sqlite.cpp:127`, `cmd_loop.cpp:143`, `bbs_store.cpp:46` | guard (output and safety, not memory); out of scope |

### 3.2 Paths with no bound

Each of these grows with the table and checks nothing first.

| Path | Where | What it holds |
|---|---|---|
| SQLSEL source materialization | `src/cli/sqlsel_statement.cpp:1592` `materialize_join_source`, `:2306` `materialize_where_source`, `:2739` `materialize_lean_source` | every row of every joined source |
| SQLSEL UPDATE / DELETE source | `src/cli/sqlsel_statement.cpp:12198` `materialize_dml_source` | measured: the whole table even when WHERE matches nothing (1.56 GB for 1M rows) |
| SQLSEL GROUP BY, DISTINCT, ORDER BY, set operations, hash join | same file (`:629` apply_order, `:1684` hash join) | materialized rows plus hash tables |
| SQLSEL subqueries, WITH, derived tables | `:5100`, `:7620`, `:7781` | each materialized once per statement |
| SORT TO | `src/cli/cmd_sort.cpp:877` `rows.reserve(recCount)` then `stable_sort` `:1060` | one key row per record |
| INDEX ON / CDX / CNX builds | `std::sort` in `src/xindex/index_tag.cpp`, `cnx_backend.cpp`, `cdx_native_backend.cpp` | all keys |
| IMPORTSQL / IMPORT JSON | `src/cli/cmd_importsql.cpp:393`, `:401` | the whole input file as rows (259 MB for 1M rows; the SF1 run peaked at 3.9 GB, ruling B-g "stream after validation") |
| Table buffer | `include/cli/table_state.hpp` | bounded by count (10,000), not bytes |

## 4. Measurements

### 4.1 Setup

Linux cloud container, 4 vCPU Xeon 2.3 GHz, 15 GB RAM, g++ 13, Release,
`cmake --preset core -DDOTTALK_INDEX_MODE=LMDB -DDOTTALK_PRODUCT=DEVELOPMENT
-DDOTTALK_WITH_DEV=ON -DDOTTALK_PROFILE=DEV`, development `dd1dcf5`. One
process per operation, peak resident memory from `wait4` (ru_maxrss), wall
time from the harness. Table `MB<n>`: `A N(10,0), B C(20), G C(6), C N(12,2)`,
loaded by IMPORTSQL from a generated pipe file; B nearly unique, G has 1,000
values. Harness kept in the thread's scratch (not committed); it is a small
Python script and can be added to `tools/bench/` beside `bulk_crossover.py`
if the owner wants it kept.

A Linux green is not a Windows green. Windows numbers are owed (phase B0).

### 4.2 Peak memory per operation

| Operation | 100k rows MB / s | 1M rows MB / s |
|---|---|---|
| idle | 14.6 / 0.01 | |
| IMPORTSQL load | 41 / 0.26 | 259 / 2.44 |
| COUNT FOR C > 50 | 15 / 0.16 | 37 / 1.46 |
| same with DOTTALK_BULK=0 | 16 / 0.16 | 37 / 1.48 |
| SQLSEL COUNT(*) WHERE | 15 / 0.04 | 15 / 0.34 |
| SQLSEL ORDER BY ... LIMIT 5 | 30 / 0.04 | 178 / 0.43 |
| SQLSEL GROUP BY G | 53 / 0.08 | 404 / 0.89 |
| SORT TO ON B DESC | 27 / 0.41 | 122 / 5.28 |
| COPY TO AS X64 | 17 / 0.31 | 17 / 2.78 |
| SQLSEL JOIN 1:1 on A | 191 / 0.59 | 1,779 / 6.34 |
| INDEX ON B TAG B | 22 / 0.06 | 95 / 0.60 |
| SQLSEL UPDATE, 0 rows match | 162 / 0.22 | 1,561 / 2.19 |
| TABLE ON alone | | 13 / 0.01 |

The bounded paths (SQLSEL COUNT, COPY AS, the bulk layer) stay flat. The
unbounded ones grow linearly, and SQLSEL holds about 1.5 KB per materialized
row of a 49-byte record.

### 4.3 Does a bigger read block help?

SQLSEL `COUNT(*) WHERE C > 50` over 1M rows, test builds with only
`kBlockBytes` changed, 5 runs each, warm file cache:

| Block | Seconds (5 runs) | Peak MB |
|---|---|---|
| 4 KiB | 0.353 0.358 0.360 0.368 0.368 | 15.1 |
| 64 KiB (today) | 0.338 0.338 0.343 0.346 0.347 | 15.8 |
| 1 MiB | 0.340 0.345 0.348 0.349 0.357 | 14.9 |
| 4 MiB | 0.350 0.351 0.353 0.419 0.421 | 19.0 |

Flat within noise. With the file in the OS cache, the scan is CPU-bound;
the block size is not the bottleneck. The same is true of COUNT FOR with and
without the bulk reader. This may differ on Windows (MSVC's 4 KiB stream
buffer, Defender, cold cache), which is why B0 re-measures it there.

### 4.4 Why SQLSEL uses about 1.5 KB per row

`dottalk::TupleRow` (`include/sqlsel/tuple_types.hpp:127`) carries its own
copy of the column list (`std::vector<TupleColumn>`, each with name and field
strings) plus a provenance fragment string (`"SQLSEL:" + alias`) for EVERY
row (`sqlsel_statement.cpp:1608-1613`). For a 4-column table that metadata is
most of the 1.5 KB; the values themselves are about 50 bytes. This is the
cheapest large win in the whole plan, and it does not need the budget.

### 4.5 Measured after B1 and B2 (correction to 4.4)

Same 1M-row table, Linux cloud, peak resident memory, one process per run,
two runs each (B1 = development `11f5a6dfe`, B2 = this change):

| Operation | B1 | B2 |
|---|---|---|
| SQLSEL UPDATE matching 0 rows (B1 itself; before B1: 1,561 MB / 2.19 s) | 15 MB / 0.52 s | same |
| GROUP BY G, COUNT(*) | 393 MB / 0.86 s | 282 MB / 0.67-0.80 s |
| ORDER BY B DESC LIMIT 5 | 172 MB / 0.41 s | 174 MB / 0.39-0.46 s |
| SELECT ... WHERE C > 50 ORDER BY A LIMIT 3 | 77 MB / 0.54 s | 80 MB / 0.54-0.57 s |
| JOIN 1M x 1M, COUNT(*) | 1,736 MB / 6.4-6.5 s | 1,777 MB / 6.3-7.0 s |

**4.4 overstated the win.** B1 is the order-of-magnitude fix it promised
(about 100 times less for an UPDATE or DELETE that matches few rows). B2 is
not: the column header was the cost only where rows are materialized with a
full header, which is GROUP BY (28% less). The join path had already been
made "lean" (2026-12-13, TPC-E rounds: join sources keep only the needed
fields and no header), ORDER BY ... LIMIT and the single-table SELECT already
shared one prototype header through `tuple_builder.cpp`. The join's 1.7 GB
is therefore NOT the header; at about 870 bytes per source row it is more
than the row structs, the one-value list, the fragment and the hash table
add up to (about 300 bytes). That is the next measurement target, and it
belongs to B4/B7, not B2.

What B2 does: `dottalk::TupleColumns` is one copy-on-write list shared by
every row of a result (ruling M-g, the tuple lane's one `shared_ptr`
exception). Reads never copy. There is no non-const element access, so a
read through a non-const row cannot copy by accident; a write says
`columns.mut()` and gets a private copy first, so a row still behaves as a
snapshot by value. `sqlsel::QueryResult::columns` is the same type, so
`row.columns = result.columns` shares.

### 4.6 Windows check of B1 (Grimwood, 2026-12-17 PT)

MSVC Release at development `11f5a6dfe` (the PR 429 merge) against the exe
built just before it, 1M rows, peak working set, one run each:

| Operation | before B1 | after B1 |
|---|---|---|
| SQLSEL UPDATE matching 0 rows (timed alone, 2 runs) | 1,526 MB / 2.4-2.6 s | 29 MB / 1.25-1.33 s |
| SQLSEL DELETE matching 0 rows (+ COUNT) | 1,526 MB / 2.46 s | 16 MB / 1.44 s |
| COUNT FOR C > 50 | 35 MB / 19.6 s | 34 MB / 17.2 s |
| SQLSEL COUNT(*) WHERE C > 50 | 12.5 MB / 0.80 s | 12.5 MB / 0.97 s |
| ORDER BY B DESC LIMIT 5 | 143 MB / 0.77 s | 143 MB / 0.92 s |
| GROUP BY G LIMIT 3 | 380 MB / 1.15 s | 380 MB / 1.71 s |

Curated suite 39/39, SQLSEL_DML / CASCADE / WORKSPACE / JOIN_EDGES /
LEFT_JOIN and NULL_CONVERT pass on Windows (they fail on the Linux cloud
build on the base too, so those are Linux-side issues), ODBC regression
nolmdb 247 / lmdb 255 PASS. The read-only rows differ by single-run noise
only (memory identical).

**Finding (DQ-0098):** COUNT FOR takes 17-20 s on 1M rows on Windows, the
same before and after B1, while SQLSEL COUNT(*) with the same filter takes
about 1 s and Linux COUNT FOR takes 1.5 s. Measure first.

## 5. Gaps

- **G1** No engine-wide memory setting. Sizes are scattered literals, one
  build vector and one env var.
- **G2** Unbounded paths (3.2) check nothing before they allocate. On the
  Surface they end in swap or a crash, not a message.
- **G3** SQLSEL row layout copies column metadata into every row (4.4):
  about 30 times the data size.
- **G4** SQLSEL UPDATE / DELETE materializes the whole table before applying
  WHERE (1.56 GB to change nothing in 1M rows).
- **G5** The table buffer cap is a build vector: a big machine cannot raise it
  without a rebuild, and the cap is in records, not bytes.
- **G6** Nothing spills. The only "spill" word in the tree (VDISK on_full)
  says itself that it is not implemented.
- **G7** No STATUS shows what memory each buffer got or used.
- **G8** The physical-RAM probe exists twice (vdisk_config.cpp, about_info).
- **G9** Read-block size is not a speed lever on Linux (4.3); the
  "big buffers make it fast" expectation needs Windows numbers before it
  drives any design.

Side findings while measuring (not memory, reported so they are not lost):

- **S1** The `core` preset (DOTTALK_INDEX_MODE=NONE) does not build:
  `src/cli/set_relations.cpp:994` uses `orderstate::` outside the
  `#if DOTTALK_HAS_XINDEX` block that includes `cli/order_state.hpp`
  (the INX hop code from PR 411). One-line guard fix; owner's call which thread.

## 6. Proposal

### 6.1 One number, with shares

```
SET MEMORY <MB>|AUTO|DEFAULT
SET MEMORY STATUS
SET MEMORY USAGE
env DOTTALK_MEMORY_MB=<MB>|AUTO        (read at startup, like DOTTALK_PARALLEL_ON)
```

`SET MEMORY` in `init.ini` also works, because init.ini is a command script
(dogfood: no new config file). The grammar copies SET PARALLEL and
SET COMMIT CHUNK, including the source tag (DEFAULT, ENV, SET).

**AUTO** = 25% of physical RAM, at least 128 MB, never more than half of
physical RAM (the VDISK rule "never starve the host"). The Surface (4 GB)
gets 1 GB; a 64 GB machine gets 16 GB. This is lower than DuckDB's 80%
because dottalkpp shares the machine with dottalk_bbsd, ODBC clients, sqld
and the house Ollama, and it is one interactive process, not a dedicated
analytics server.

Shares of the budget B (first cut, adjustable later per share):

| Share | Of B | Consumers |
|---|---|---|
| work | 60% | one statement's sorts, hashes and materialized rows: SQLSEL sources, GROUP BY, ORDER BY, JOIN, subqueries; SORT TO; INDEX ON and BUILDLMDB sort (replaces the fixed 2048 MiB); SET PARALLEL workers split it evenly |
| staging | 20% | IMPORTSQL / IMPORT validation and staging, bulk append chunks |
| buffer | 10% | table buffer across open areas, COMMIT chunk default |
| reserve | 10% | expression caches, read blocks, output, everything not named |

One statement runs at a time per process, so the work share is per
statement, like PostgreSQL's work_mem but sized from the machine. Each
process (dottalkpp, dottalk_bbsd, sqld, the ODBC driver host) has its own
budget from the same knob.

### 6.2 What each consumer does with its share

- **Table buffer:** runtime cap = min(build-vector ceiling, buffer share /
  measured bytes per buffered record). The build vector becomes a hard
  ceiling (proposal: 10,000,000) instead of the working value. PR 421's
  refusal message stays and names the number in force.
- **COMMIT chunk:** `default_commit_chunk_rows()` returns
  clamp(buffer share / bytes per staged row, 1,000, 10,000,000) with source
  BUDGET. An explicit SET COMMIT CHUNK still wins (agreed with that thread).
- **Read/write blocks:** stay fixed (4.3 says size does not matter), listed
  in STATUS so they are visible. Re-decide only if Windows says otherwise.
- **Unbounded paths (3.2):** reserve before they grow (6.3).

### 6.3 When the budget runs out

Order of preference, gold standard first, never silent:

1. **Chunk** where the work is naturally sequential (COMMIT, bulk append,
   IMPORT streaming after validation per ruling B-g). Already the pattern.
2. **Spill** to the TMP slot where the operation can be done in pieces:
   external merge sort for SORT TO, INDEX ON and SQLSEL ORDER BY first
   (classic run-and-merge, the oldest database technique there is); hash
   spill for GROUP BY / JOIN later, if ever.
3. **Refuse** with a clear message before allocating, for everything else:
   `SQLSEL: this JOIN needs about 1.8 GB; the work share is 600 MB
   (SET MEMORY 1000 AUTO). Raise SET MEMORY or narrow the query.`

Accounting: a small reservation ledger (reserve bytes / release) called at
the materialization points in 3.2, not a global allocator hook. Each point
reserves by estimate (rows x measured bytes per row) before it starts and
checks again as it grows. STATUS shows the budget, each share, the peak each
share reached in this session, and the VDISK budget beside it.

### 6.4 Rulings to make

| # | Question | Recommendation | Main alternative |
|---|---|---|---|
| M-a | Grammar | `SET MEMORY <MB>/AUTO/DEFAULT/STATUS/USAGE` + `DOTTALK_MEMORY_MB`, source tags | a `[memory]` block in an ini file (VDISK style) |
| M-b | AUTO size | 25% of physical RAM, floor 128 MB, max half of RAM | DuckDB's 80%; or 50% |
| M-c | Default when nothing is set | AUTO | OFF (no checks, today's behavior) |
| M-d | Shares | fixed 60/20/10/10, per-share override later | per-operation knobs like work_mem from day one |
| M-e | Exhaustion | chunk, then spill (sorts first), then refuse with a message | refuse only, no spill ever |
| M-f | Fix G3 and G4 first, before the budget | yes, two small PRs | fold them into the budget work |
| M-g | G3 method | one shared, read-only column header per result instead of a copy per row; needs the tuple lane's "zero shared_ptr" doctrine relaxed for that one immutable header | keep copies, shrink TupleColumn instead |
| M-h | Table buffer cap | budget-derived runtime cap under a raised build-vector ceiling (10M) | keep it a build vector, just raise the number |
| M-i | VDISK | stays its own budget; STATUS shows both and warns when the two together pass 60% of RAM | VDISK becomes a share of SET MEMORY |
| M-j | Read-block sizes | leave fixed, report in STATUS, re-measure on Windows | size them from the reserve share now |
| M-k | Accounting | reservation ledger at the 3.2 points | global allocator hook (operator new counter) |
| M-l | Other processes | same knob per process, AUTO for each | bbsd and sqld get a fixed small default |

### 6.5 Phases (each its own PR, each its own owner go)

| Phase | What | Touches |
|---|---|---|
| B0 | Windows numbers on Grimwood (and one run on the Surface if wanted): this table, the block-size sweep, bytes per buffered record, ABOUT memory | measurement only |
| B1 | G4: UPDATE/DELETE materialize only matching rows | `src/cli/sqlsel_statement.cpp` |
| B2 | G3: shared column header per result | `include/sqlsel/tuple_types.hpp`, SQLSEL, tuple producers |
| B3 | Budget module: SET MEMORY, env, STATUS, one RAM probe (G8), shares; COMMIT chunk BUDGET source; no behavior change except reporting | `src/cli` settings + cmd_set, `vdisk_config.cpp` |
| B4 | Reservations and refusals at the 3.2 points; BUILDLMDB cap from the work share | SQLSEL, cmd_sort, cmd_importsql, cmd_buildlmdb, xindex builds |
| B5 | Table buffer cap from the buffer share; build-vector ceiling raised | `config/build_vectors.cmake`, `table_state.*` |
| B6 | External merge sort spill: SORT TO, INDEX ON, ORDER BY | cmd_sort, xindex builds, SQLSEL order |
| B7 | Hash spill for GROUP BY / JOIN (only if B4's refusals show real need) | SQLSEL |

**B3 as built (2026-12-22 PT, DQ-0260, owner "Start it").** `SET MEMORY`,
`SET MEMORY <MB>|AUTO`, `SET MEMORY DEFAULT [<MB>|AUTO]`, `SET MEMORY STATUS`
and `DOTTALK_MEMORY_MB=<MB>|AUTO` (read once at start; a bad value is ignored
and named in STATUS). Code: `src/cli/memory_budget.cpp`, the `SET MEMORY`
branch of `cmd_set.cpp`. An explicit size outside 128 MB .. physical RAM is
refused with the limit named, never clamped (the SET COMMIT CHUNK rule).
STATUS prints the budget and its source, the four shares, "enforced: no", the
default, and the limits still in force (table buffer cap, COMMIT chunk, the
4 MB bulk read block) plus the VDISK budget and the 60% warning (M-i). ABOUT's
installed-RAM line now reads the same probe as VDISK (G8). Nothing obeys the
number yet: B4..B7 apply it, each with its own go. Spec MEMBUDGET
(explicit-run).

**Core scope check.** No phase plans an edit in `src/xbase`. B6 touches the
index builders in `src/xindex`, and the bulk chunk constant is in
`src/xbase/dbf_file.cpp:630` (left fixed by M-j). If any phase finds it needs
`src/xbase`, it stops and brings the exact change to the owner first.

## 7. Recommendation

Do B1 and B2 first: they are small and need no new setting. (Measured
afterwards, 4.5: B1 cut UPDATE/DELETE by about 100 times; B2 cut GROUP BY by
28% and left joins unchanged, because joins were already lean. The join's
1.7 GB per million-row pair is still open.) Then B3
(the knob and STATUS, reporting only), then B4 (refuse instead of crash), then
B5 (big table buffers on big machines). Spill (B6) after that, sorts first.
Take the ruling recommendations in 6.4 as a set.

## 8. Evidence

- Harness and raw outputs: thread scratch on the cloud container (membench.py,
  out/*.out, results.json); numbers copied into section 4.
- Build: development `dd1dcf5`, Linux g++ 13 Release, LMDB index mode.
- Outside sources: section 2.2.
