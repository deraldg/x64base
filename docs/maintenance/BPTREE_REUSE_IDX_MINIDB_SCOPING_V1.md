# Reusing the 2025 B+tree for IDX and minidb: scoping V1

Status: rulings B-a..B-h given 2026-12-13 PT (B-a fix in place; steps 1-3 go; index-update layer not core). B-i..B-k open. Step 1 lands with this file. Measured on
D:\code\ccode at ea9b3edf6 (development, after PR 127), read only.

## 1. What the B+tree is today (include/xindex/bptree.hpp, 249 lines)

- A real in-memory B+tree: `xindex::BPlusTree`, nodes in a vector arena (int ids),
  default order 64 (clamped to at least 8), leaf and internal nodes, leaf split,
  internal split, a forward-linked leaf chain (`nextLeaf`), duplicate keys allowed.
- Keys are raw byte vectors compared with `std::vector<uint8_t>::operator<`
  (memcmp order). Values are `int32_t` record numbers.
- API: `insert`, `erase`, `seekGE` (returns ONE recno), `clear`, `save`, `load`.
- `save`/`load` write a BPT1 stream with every integer written big-endian byte by
  byte, so the file is endian-safe today (it does not need PR 128's fix).
- Nothing includes it. Header-only, so it is not even compiled.

### Defects and gaps found while reading (none matter until something uses it)

| # | Finding | Effect |
|---|---------|--------|
| D1 | Descent uses `lower_bound` on separators, but a leaf split puts the separator key in the RIGHT child. | `erase` of a key equal to a separator goes to the left leaf, finds nothing and returns silently. `seekGE` survives only by falling through to the next leaf. Standard fix: descend with `upper_bound`. |
| D2 | No merge or redistribution on erase (the "split/merge" description is half true). | Leaves can go empty. `seekGE` looks at only ONE next leaf, so after deletes it can answer "nothing" while later leaves still hold keys. |
| D3 | Duplicates that span leaves: `erase` scans only the first leaf it lands in. | A duplicate key's later copies can't be erased. |
| D4 | No cursor: no first/last/next/prev, no backward link, no range scan. | Can't serve an index order or `IIndexBackend::Cursor` as is. |
| D5 | Values are int32; the engine's RecNo is uint64 (RECNO64 "build for big"). | 2^31 record ceiling, signed. |
| D6 | `load` checks the root id but not child ids or leaf links. | A damaged BPT1 file can index out of range. |
| D7 | Byte-order keys only. | Needs typed keys turned into order-preserving bytes first (see 4.3). |

### The two backends named after it

- `src/xindex/bptree_backend.cpp` (BPlusTreeBackend) and `src/xindex/bpt_backend.cpp`
  (BptMemBackend) are compiled (the xindex CMake glob picks them up) but nothing
  calls them. Both are `std::multimap` wrappers. BPlusTreeBackend persists XIDX
  with native-endian u32, which is what PR 128 fixes. July notes already called
  BPlusTreeBackend "orphaned" (VFS_INMEMORY_MILESTONE_PLAN_V1_20260721.md:98).

## 2. Prior art: IDX (the sort lab)

- `IDX` (src/cli/cmd_idx.cpp, src/edu/edu_idx.cpp, include/cli/edu_idx.hpp) is the
  EDU memory-only index lab. `IDX ON <field> TAG <t> [SORT <algo>] [ASC|DESC]
  [KEYS TYPED|TEXT]`, `IDX SHOW`, `IDX ALGOS`, `IDX LOG`.
- Algorithms today: STD and BUBBLE. Each counts comparisons, swaps, moves and
  microseconds, and every build appends a row to the x64 run log IDXRUNS
  (dogfooding: `SQLSEL ALGO, RECS, COMPARES, SWAPS FROM IDXRUNS`).
- Adding an algorithm is a documented three-step recipe: an enum value, a function
  that compares ONLY through `less_entry` and moves through `counted_swap`/
  `counted_move`, and one row in `kAlgorithms`. The IDXORACLE regression goes red
  until its script exercises the new name, on purpose.
- Typed keys share `xindex/sort_key.hpp` with CNX, so IDX and CNX must agree row
  for row.
- Hard rule in the header: IDX must not write index files, implement
  IIndexBackend, register with IndexManager or touch SET ORDER.

## 3. Prior art: minidb and its "binary sort" indexes

- minidb is OPTIONAL and is its own version layer. Measured 2026-12-13: the
  container tag is `MINIDB 1` (the only value written or read anywhere in src/
  and include/), and the posture it carries is always `DTSHEMA 3` ("MINIDB
  implies V3"). So "v3" is the posture version inside a version-1 container.
- The container: `WORKSPACE SAVE <name> MEMO MINIDB`
  stores posture + table bytes + attached index bytes + memo sidecars in one memo;
  `WORKSPACE LOAD <name> MEMO RAM` hydrates into the RAM VFS (ramfs) with zero disk
  reads (include/dottalk/minidb.hpp, minidb_hydrate.hpp, cmd_workspace.cpp).
- ramfs has no rename and no truncate. LMDB is not carried (it must mmap a real
  file); the LMDBROOT line is dropped on hydration and a .cdx under ramfs is
  served by the LMDB-free native CDX-V64 backend.
- So in a minidb the indexes are sorted arrays searched by binary search:
  - CNX (src/xindex/cnx_backend.cpp): a keyless permutation of record numbers.
    Build = `stable_sort`. Keyed SEEK binary-searches the permutation and reads the
    LIVE field at every probe. Realtime maintenance (XIDX-TXN-02 M1) inserts into
    the vector, which is O(n) per change. Save = append-and-switch shadow paging.
    Two open CNX bugs on vdisk (ADDTAG/REBUILD/SET CNX; ADDTAG after REBUILD).
  - Native CDX-V64 (src/xindex/cdx_native_backend.cpp): sorted runs built by
    `stable_sort`; `maintainsIncrementally()` is false, so it is rebuild-only.
  - INX (inx_payload): sorted entries with `seekExact`/`seekFirstGe`.
- SORT (src/cli/cmd_sort.cpp) and INDEX ON both materialize rows and
  `stable_sort` them. Neither has an algorithm choice.

## 4. Options

### 4.1 IDX sort methodologies (Derald's idea 1)

- **I-A. BPTREE as a new IDX algorithm (recommended).** Build the order by inserting
  every key into the B+tree and reading the leaf chain. Report what a tree costs:
  comparisons, node splits, node count, height, fill factor. Add `IDX SHOW <tag>
  TREE` to print the tree level by level. Students see why every real database
  uses a tree and not a sorted array.
  Pros: stays inside EDU (no engine core), uses the existing recipe, oracle and
  IDXRUNS log; tree shape is the best lesson in the lab. Cons: the tree must
  compare through `less_entry` to keep counts honest, so BPlusTree needs a
  comparator parameter (or IDX wraps keys); swaps/moves mean little for a tree, so
  IDXRUNS needs new columns or a documented "n/a".
- **I-B. Also teach ORDER as a variable:** `ORDER <n>` on IDX ON (e.g. 4, 16, 64)
  to show height vs fan-out. Cheap once I-A exists.
- **I-C. Bulk load vs insert:** a second algorithm BPTBULK that sorts first and
  builds bottom-up, the way real systems build an index, against BPTREE's
  one-at-a-time inserts. Good lesson; later.

### 4.2 minidb index option beside the binary sort (Derald's idea 2)

- **M-A. Session-only B+tree accelerator, no new file (recommended first step).**
  On attach/hydrate, build a B+tree in memory from the existing CNX/CDX order;
  serve SEEK, range scans and realtime maintenance from it in O(log n). The files
  and the MINIDB 1 container (with its DTSHEMA 3 posture) stay byte-for-byte what
  they are today, minidb stays optional, so WRITEBACK,
  posture and the BOM registry don't change. Natural home: rewire BptMemBackend so
  the backend named after the tree finally uses it.
  Pros: no new format, measurable against CNX, easy to turn off. Cons: build cost
  on every attach; memory roughly 2-3x CNX; CNX save still writes the permutation.
- **M-B. New persistent BPT index family (a .BPX file, BPT1 bytes, carried as a
  minidb member).** Pros: a true third option the posture can choose
  (index=BPX), instant load. Cons: new format end to end: detect, posture,
  WRITEBACK, BOM sidecar registry, docs, ODBC SQLStatistics, regression. This is
  the "platinum" end; only if M-A's numbers earn it.
- **M-C. Teaching only (IDX), no production use.** Pros: zero risk. Cons: leaves
  the O(n) CNX maintenance as is.

### 4.3 Shared groundwork (needed by every option)

1. Fix D1-D6 in bptree.hpp, add `first/last/next/prev` cursors and a backward link,
   widen values to uint64.
2. Keys: reuse the LMDB key builder (include/xindex/lmdb_key.hpp, KEY_FORMAT=3),
   which already turns typed values into memcmp-ordered bytes, so the tree's byte
   compare matches CNX and LMDB order with no new rules. For IDX, a comparator
   template parameter keeps `less_entry` counting.
3. A CTest unit test with a `std::multimap` oracle: random inserts, duplicate keys,
   deletes down to empty, save/load round trip, compared step by step.
4. Benchmark on TPC-H-derived tables vs CNX (build, SEEK, 10k REPLACEs); slower
   results get reported as lessons (Pinocchio rule).

### 4.4 How the B+tree is chosen in a minidb (Derald 2026-12-13: an OPTION beside the sorted index, not a replacement)

- The sorted index (CNX permutation / native CDX, binary search) stays the
  DEFAULT. Nothing changes for anyone who does not ask for the tree.
- Step 3 selection, first cut: a session SET option, e.g. `SET INDEXENGINE TO
  BPTREE` / `SET INDEXENGINE TO SORTED` (names in 4.6, ruling B-i). It is read when
  an order is attached, so the same minidb can be timed both ways in one session.
- Because the tree is built in memory and the files do not change, a session SET
  needs no recording and no version bump: the MINIDB 1 container and its
  DTSHEMA 3 posture stay as they are.
- Recording the choice WITH the workspace (so a saved minidb reopens with the
  tree) would be a per-table posture key beside index=/indextype=. That is a
  posture change and needs its own ruling on whether DTSHEMA 3 readers tolerate
  the extra key or it needs DTSHEMA 4 (B-j). Not in step 3 unless you say so.

### 4.5 The benchmark is a lesson (Derald 2026-12-13)

Larger in-memory databases may need a faster index than the sorted one, so this
is measured, and the measuring is itself a LabTalk lesson.

- Matrix: sorted (CNX) vs B+tree, in a RAM-hydrated minidb, at 1k, 10k, 100k and
  1M rows (TPC-H-derived lineitem/orders keys plus a synthetic C and N key).
- Operations: attach/build, point SEEK, range scan, insert (APPEND), update
  (REPLACE that moves the key), delete, and a mixed 90/10 read/write run.
- Recorded as x64 rows, dogfooding like IDXRUNS: a new table IDXBENCH (one row
  per engine x size x operation: ENGINE, TABLE, ROWS, OP, N_OPS, US_TOTAL,
  US_PER_OP, COMPARES, HEIGHT, NODES, MEM_B, BUILD, PLATFORM, UTC), queried with
  SQLSEL in the lesson.
- Lesson: a LabTalk page/script that runs the matrix and asks students to explain
  the curves: why binary search wins small reads and loses on writes (an insert
  shifts the array, O(n)), why the tree costs memory and build time, where the
  crossover sits.
- House rule: a slower result is a teaching moment. Every row where the tree
  loses gets a "why, and can it improve" note (for example bulk load instead of
  one-by-one inserts, or a larger order).

### 4.6 Switch names for every index kind and IDX sort method (Derald 2026-12-13; ruling B-i)

One rule for all of them: one upper-case token per thing, at most 8 characters
(fits a C(8) field in IDXRUNS/IDXBENCH), no SORT suffix. The same token is used in
IDX ALGOS, IDX ON ... SORT, the SET option, the posture, the run-log columns and
HELP. The old spellings stay as aliases (today's IDX already accepts BUBBLESORT and
BUBBLE_SORT).

Three kinds of switch, because they answer three different questions:

**A. Index FAMILY: what file is on disk.** These names exist already (the file
extension) and do not change. The posture records them as `indextype=`.

| Token | What it is | Where it applies |
|---|---|---|
| INX | single-order index file; variants 1INX and 2INX | INDEX ON ... [1INX\|2INX], SET INDEX |
| CNX | keyless permutation container (DEV-43) | SET CNX, REINDEX, minidb |
| CDX | compound tag container | SET CDX, SET INDEX, minidb |
| SIX / SCX | lab local-index files | SIX, SCX, REINDEX SIX/SCX |
| SNX | future compound family (spec only, include/snx) | none yet |
| XIDX | the old multimap backend's file (PR 128) | none (unused backend) |
| BPX | proposed B+tree index file (option M-B, only if benchmarks earn it) | none yet |

**B. Index ENGINE: how an attached order is served in memory.** New, the B-i
setting. Default SORTED.

| Token | What it is | Where it applies |
|---|---|---|
| SORTED | sorted array or permutation + binary search (CNX, native CDX-V64, INX) | `SET INDEXENGINE TO SORTED` (default), IDXBENCH.ENGINE |
| BPTREE | in-memory B+tree built on attach (include/xindex/bptree.hpp) | `SET INDEXENGINE TO BPTREE`, IDXBENCH.ENGINE |
| LMDB | LMDB memory-mapped B+tree on disk (not carried into a minidb) | existing SET LMDB, reported as IDXBENCH.ENGINE |

Setting name: `SET INDEXENGINE` (replaces the working name INDEXACCEL, which
presumes the answer the benchmark is meant to find). `SET INDEXENGINE` with no
argument reports the current one. Recording it in a saved workspace waits for DTSCHEMA 4 (B-j): an optional,
ignorable AREA field `engine=SORTED|BPTREE` beside `indextype=`, absent = SORTED,
no separate version bump (agreed with the DTSCHEMA 4 thread, its ruling S-d).

**C. IDX SORT METHOD: how the lab builds an order.** IDX ON ... SORT <token>.

| Token | What it is | Status |
|---|---|---|
| STD | C++ std::sort (introsort; not stable) | exists |
| BUBBLE | bubble sort, early exit on a pass with no swap | exists |
| STABLE | C++ std::stable_sort: what INDEX ON, SORT, CNX and native CDX really use | proposed; lets IDX reproduce production exactly |
| INSERT | insertion sort | proposed |
| SELECT | selection sort | proposed |
| MERGE | top-down merge sort, written out (counted) | proposed |
| QUICK | quicksort, written out (counted) | proposed |
| HEAP | heapsort | proposed |
| BPTREE | insert every key into the B+tree, read the leaf chain (step 2) | approved (step 2) |
| BPTBULK | sort, then build the B+tree bottom-up, as real systems do | later |

Option for the two tree methods: `ORDER <n>` (fan-out, default 64, minimum 8).
Note the deliberate overlap: BPTREE is both an engine (B) and a sort method (C)
because it is the same structure; the lesson compares them on purpose.

## 5. Rulings Derald needs to make

| # | Question | Recommendation |
|---|----------|----------------|
| B-a | Keep the 2025 adaptation as history: fix in place (git history + provenance note list the changes), or freeze a copy (bptree_2025.hpp) and fix a new one? | Fix in place; git history is the record. |
| B-b | Order of work: IDX first, minidb second? | Yes: groundwork, then I-A, then M-A. |
| B-c | IDX: add BPTREE now; ORDER <n> and BPTBULK later? | Yes. |
| B-d | IDXRUNS: add SPLITS, NODES, HEIGHT columns (x64 table change) or put tree stats in IDX SHOW only? | Add the columns; they are what the lesson measures. |
| B-e | minidb: M-A (session-only accelerator) first, M-B only if numbers earn it? | Yes. |
| B-f | Home for M-A: rewire BptMemBackend (and rename or retire BPlusTreeBackend after PR 128), or a new backend? | Rewire BptMemBackend; keep BPlusTreeBackend until PR 128 lands, then decide. |
| B-g | Scope check: M-A touches the index maintenance seam (IIndexBackend, IndexManager), not src/xbase record semantics. Do you treat that seam as core? | Your call; I'd treat it as core and check with you before M-A starts. |
| B-h | Key bytes: reuse lmdb_key.hpp (one builder for LMDB and B+tree)? | Yes. |
| B-i | Switch names (table 4.6) and how the tree is chosen in step 3. | Adopt 4.6; session `SET INDEXENGINE TO SORTED|BPTREE`, SORTED default. |
| B-j | Record the engine in the saved workspace posture (`engine=`)? | Ride in DTSCHEMA 4 (the spelling-fix version, own thread) if you want it; decide after the benchmark. |
| B-k | Benchmark log as new x64 table IDXBENCH + LabTalk lesson. | Yes. |

## 6. Scope of step 1 (the PR that lands this file)

Changes only include/xindex/bptree.hpp (fixes D1-D7, cursor, BPT2), its oracle
test src/tests/test_bptree_oracle.cpp, and the header-reachability baseline line
it makes stale. No change to SORT, INDEX ON, IDX, the two multimap backends, the
MINIDB 1 container or its DTSHEMA 3 posture; minidb stays optional. Only M-B
would need a new container or posture version, and M-B waits for benchmarks.

## 7. Step 2 as built (2026-12-13)

- `IDX ON <f> TAG <t> SORT BPTREE [ORDER <n>]` (4..4096, default 64) and
  `SORT STABLE`; `IDX SHOW <tag> TREE`. ORDER is refused for other methods.
- The tree holds row positions (K = uint32_t) and compares them through the lab's
  one counted comparison, so KEYS TYPED/TEXT and the counts work unchanged.
  Tree minimum order lowered 8 -> 4 so five rows split (oracle test runs 4 and 5).
- IDXRUNS gained ORDER_N, HEIGHT, NODES, SPLITS (blank for other methods). An
  existing 14-column log keeps working and gets no tree numbers.
- Specs IDXALGO_STABLE (orders only) and IDXALGO_BPTREE (orders, exact compares
  12/12/6/20, swaps 0, tree line) and IDXORACLE extended to four methods: all
  green on Linux g++ 13 with IDXALGO_STD, IDXALGO_BUBBLE and IDXRUNLOG.
- On five rows at ORDER 4: sorted input costs 6 compares, mixed 12, reversed 20
  (each insert lands at the front of its leaf, the far end of a binary search's
  first probe). Growth with n is for the IDXBENCH lesson to measure, not claimed.
- Windows proof (Grimwood, MSVC Release, build 61c10205, 2026-12-13 15:23:57
  PT, run by Derald after PRs 163 and 164 merged): ctest bptree_oracle passed;
  IDXALGO_BPTREE, IDXALGO_STABLE, IDXORACLE (4 algorithms x 9 tags) and
  IDXRUNLOG all PASS.

## 8. Step 3 as built (2026-12-13, owner card "Go as planned")

- `SET INDEXENGINE [TO] SORTED|BPTREE`, session setting, SORTED default;
  `SET INDEXENGINE` reports. `DOTTALK_INDEX_ENGINE=BPTREE` at startup sets the
  initial value so a whole suite can run under the tree. State lives in
  include/xindex/index_engine.hpp (header-only, so table-only builds link).
- Scope is CNX, RAM and disk (the card chose all CNX, not RAM only). Native
  CDX-V64 and LMDB are untouched.
- Inside CnxBackend only. Under BPTREE each tag gets a session
  `BasicBPlusTree<EntryLess, sortkey::Entry>` plus a recno -> Entry map. The
  tree uses the SAME `sortkey::Entry` / `sortkey::less` a REBUILD sorts with,
  so the two orders agree by construction. This replaces the section 4.3 idea
  of LMDB key bytes: one comparator, no second encoding to drift.
- The map exists because the commit seam erases a REPLACEd record after the
  live field already holds the new value, so the old key cannot be re-derived.
- The permutation (InxPayload) is refreshed from the leaves lazily: before
  save(), before any positional reader (lowerBoundLive, recnoAt, entryCount,
  seek, scan), and in document(), which order_iterator reads through. So
  order_iterator.cpp, IIndexBackend and IndexManager did not change.
- The engine is latched at attach (open, SET ORDER / tag select). Leaving
  BPTREE syncs the permutation first and drops the trees. A tree is built on
  first need (an edit), so a read-only session pays nothing.
- One behaviour difference, on purpose: an upsert of a record already in the
  tree moves it; the SORTED path would insert a second copy, which no REBUILD
  produces.
- Known first-cut cost: after a batch of edits, the first positional read
  (SEEK, SET NEAR) or traversal pays one O(n) refresh. IDXBENCH (B-k) measures it.
- Spec CNXENGINE (cnx_engine_regression.dts, CnxEngineV1): one literal script,
  run on CEXS under SORTED and CEXB under BPTREE, phases P0..P6; the two engines
  agree in every phase, maintained = saved = rebuilt, and leaving BPTREE keeps
  the order. Mutation-checked: a reversed tree comparator turns it red.
- Linux g++ 13 (cloud): CNXENGINE, CNX_VDISK, CNX_ADDTAG, CNX_SEEK, CNXLIVE
  markers, IDXORACLE, IDXSTALE markers all the same under both engines. The
  curated suite gives the identical 24 pass / 15 fail list under both engines;
  the 15 are cloud-environment failures: an unchanged development build
  (61c10205) gives the same 24 / 15 list in the same cloud data tree.
- Windows proof (Grimwood, MSVC Release, development after PRs 167 and 168,
  2026-12-13 PT, run by the owner): REGRESSION CURATED SUITE under
  `DOTTALK_INDEX_ENGINE=BPTREE` read 39 passed, 0 failed, VERDICT PASS. So the
  whole default suite is green with every CNX index on the tree. Not recorded:
  the build stamp (not in the pasted lines).
- Same Grimwood check, single REGRESSION RUN under BPTREE, from specs.log:
  CNXENGINE PASS (4 markers), CNX_VDISK PASS (6), CNX_SEEK PASS (12 markers
  + 3 INDEXSEEK lines), CNX_ADDTAG PASS (7), IDXORACLE PASS (4 algorithms x
  9 tags, STD/BUBBLE/STABLE/BPTREE all match CNX). L3 catalog isolation 6/6
  around every spec. (A single run prints `<SPEC>: PASS`, not VERDICT.)

## 9. B-k as built: INDEXBENCH, IDXBENCH and the lesson (2026-12-13)

- Rulings: B-k "yes"; B-j "yes but only where more than one engine is possible"
  (card: CNX areas always write `engine=`; waits for DTSCHEMA 4 PR 2). Owner,
  same day: "dottalkpp can be configured to run with different processors
  numbers for testing too". The worker count is `SET PARALLEL <n>` /
  `DOTTALK_PARALLEL` (AIF-168). Only SQLSEL read-only scans use it.
- `INDEXBENCH [ROWS ..] [OPS n] [ENGINES ..] [WORKERS ..] [SEED n] [LOGDIR d] [NOLOG]`
  (src/cli/cmd_indexbench.cpp). It times the CNX index layer, calling
  CnxBackend directly, so record writes are outside the timer:
  BUILD, SEEK, RANGE, INSERT, UPDATE, DELETE and MIXED 90/10, per engine and
  size. Each engine gets a freshly loaded scratch table from the same seed.
  SCAN is a SQLSEL range COUNT run under each WORKERS value. CNX work runs
  serial, so its rows record WORKERS 1.
- IDXBENCH (`<DBF_X64>/edu/IDXBENCH.dbf`): RUN_AT, ENGINE, ROWS, OP, N_OPS,
  US_TOTAL, US_PER_OP, HEIGHT, NODES, WORKERS, HWTHREADS, STORAGE (RAM/DISK),
  PLATFORM, BUILD, NOTE. NOTE is filled on every row where an engine lost.
- Lesson: labtalk/lessons/student/sorted_array_vs_btree_v0.md (draft,
  registered in labtalk/registries/lessons.yaml).
- Spec INDEXBENCH (IndexBenchV1): 32 rows land, shape and restore. Timings are
  not graded. Falsified: with one size the spec goes red.
- First cloud numbers (Linux g++ 13, RAM, 100k rows, 200 ops, us/op), sorted vs
  tree: UPDATE 2678 vs 3.8, INSERT 2392 vs 1.8, DELETE 1247 vs 1.8, MIXED 274 vs
  147, SEEK 4.9 vs 25.6, BUILD 94 ms vs 146 ms; SCAN 82 ms at 1 worker, 24 ms at
  4. The tree loses SEEK and BUILD for the reasons its notes give (the flat
  refresh, one-by-one inserts). Those are the next improvements: a tree-direct
  SEEK and BPTBULK.

- Windows benchmark proof (Grimwood, MSVC Release, development after PR 170,
  2026-12-13 PT, run by the owner): `DO mem`, then `INDEXBENCH ROWS
  1000,10000,100000,1000000 OPS 1000 WORKERS 1,2,4,8,12,16,22`. Storage RAM
  (the run says so); 84 rows logged to `dbf\x64\edu\IDXBENCH.dbf`. The log
  goes to the DBF_X64 slot on purpose so it outlives VDISK UNMOUNT; only the
  spec uses LOGDIR to keep its rows on the RAM disk. Spec runs the same day:
  INDEXBENCH, DTSCHEMA_WRITE, DTSCHEMA_READ PASS.
- At 1M rows, us/op, sorted vs tree: INSERT 37,380 vs 2.9, UPDATE 61,927 vs
  5.9, DELETE 26,661 vs 3.2, MIXED 6,080 vs 3,174, SEEK 9.3 vs 48.9, RANGE 13.9
  vs 22.4; BUILD 1.25 s vs 2.50 s; tree height 4. The edit gap grows with n
  (O(n) copy vs O(log n)): INSERT is 17x at 1k rows and 13,000x at 1M.
- The tree's MIXED (90% reads) at 1M is still ~3 ms/op: each read after an edit
  pays the one O(n) permutation refresh (section 8, "known first-cut cost").
  A tree-direct SEEK/positional read removes it; that is the first improvement
  to make, then BPTBULK for BUILD.
- SQLSEL range COUNT at 1M: 1.86 s at 1 worker, 0.92 s at 2, 0.56 s at 4,
  0.30 s at 8, 0.26 s at 12, 0.23 s at 16, 0.23 s at 22 (8x at 16, flat after).
  At 1k rows workers do not help (about 2.1-2.4 ms at every count): the split
  costs more than the scan.

## 10. B-j as built: the engine recorded in DTSCHEMA 4 (2026-12-14 PT)

- Rulings: B-j "yes but only where more than one engine is possible"; card
  "CNX areas, always"; absent = SORTED. Owner "do it" (2026-12-13 PT), built on
  development after DTSCHEMA 4 PR 2 (PRs 171, 172).
- Save (src/cli/cmd_workspace.cpp): every AREA line whose indextype is CNX ends
  `| engine=SORTED` or `| engine=BPTREE`, the engine THAT AREA's backend runs,
  not the session setting. No other index type gets the field, since none has
  a choice.
- Load: `engine=` pins that area. The pin is held by the area's IndexManager
  (`pinCnxEngine`), not the CnxBackend, because SET ORDER closes and reopens
  the backend on every tag change; each openCnx of the same container
  re-applies it, a different container clears it, and it dies with the table.
  A CNX AREA line with no `engine=` (every file written before B-j) pins
  SORTED. An unknown word warns and leaves the area to the session setting.
- Seeing it: bare `SET INDEXENGINE` adds `INDEXENGINE AREA: <engine>` for the
  current area, with `(pinned by WORKSPACE LOAD)` when pinned. LOAD echoes
  `ENGINE: AREA n (slot s) pinned <engine>`.
- Spec DTSCHEMA_ENGINE (DtschemaEngineV1, array 142): three saved files read
  from disk, six fenced INDEXENGINE readings, the QUICKSORT warning, and two
  value markers. Mutation-checked on Linux: taking the pin re-apply out of
  openCnx turns P1-REORDERED and dte_pinned red.
- Linux g++ 13 (cloud): DTSCHEMA_ENGINE, DTSCHEMA_WRITE, DTSCHEMA_READ,
  CNXENGINE, CNX_ADDTAG, CNX_SEEK, CNX_VDISK, IDXORACLE and INDEXBENCH PASS;
  curated suite 24 passed of 39, the same count as the unchanged base (the 15
  are cloud fixtures).
- Found, not fixed (predates B-j): a RAM (VDISK) posture does not re-attach
  its CNX on WORKSPACE LOAD at all, because attach_workspace_index checks the
  path with std::filesystem, which cannot see the in-process RAM disk. The
  order comes back only at the next SET ORDER. That is why the spec runs on
  disk.

## 11. Tree-direct SEEK (2026-12-14 PT; AUTO design ruling A-j, approved 2026-12-13)

- Before: under BPTREE, SEEK / SET NEAR / INDEXSEEK refreshed the flat
  permutation from the tree after any edit (O(n)), then binary-searched it with
  about log2(n) record reads, because CNX stores no keys. Grimwood 1M rows:
  SEEK 48.9 us vs SORTED 9.3; MIXED 90/10 about 3.2 ms/op.
- Now: `CnxBackend::walkFrom(value, backward, visit)` gives the ordered walk
  from the lower bound. Under BPTREE with a session tree it takes the bound
  from the tree (keys in memory, recno 0 lands on the first equal value): no
  refresh, no record reads for the bound. Otherwise it is lowerBoundLive plus
  the permutation, as before. cmd_seek.cpp and cmd_indexseek.cpp walk through
  it, keeping their confirm-against-the-field and skip-deleted checks and
  their fall back to the scan; INDEXBENCH's SEEK, RANGE and MIXED time it.
- Linux g++ 13 (cloud, RAM, 100k rows, 1000 ops, us/op), sorted vs tree:
  SEEK 4.9 vs 1.7, RANGE 4.8 vs 3.2, MIXED 407 vs 1.5 (was 332 for the tree
  before this change). The tree now wins every op except BUILD.
- Spec CNXSEEKTREE (CnxSeekTreeV1, array 143): eleven SEEK / NEAR / INDEXSEEK
  answers exact on a SORTED and a BPTREE table, each editing before it seeks
  and after every SET ORDER. Mutation-checked: starting the tree walk at the
  first entry instead of the bound turns it red.
- INDEXBENCH spec fix: its script now sets SET INDEXENGINE TO SORTED first, so
  its restore check holds under DOTTALK_INDEX_ENGINE=BPTREE (it went red there
  for a reason that is not a defect).
- Checks, both engines (DOTTALK_INDEX_ENGINE=SORTED and BPTREE): CNXSEEKTREE,
  CNX_SEEK, CNXENGINE, CNX_VDISK, CNX_ADDTAG, IDXORACLE, INDEXBENCH,
  DTSCHEMA_ENGINE PASS; curated suite 24 of 39 under both, the unchanged count
  (15 cloud fixtures).
- Still to do: SKIP / SCAN / GO TOP still refresh the permutation once after
  edits (order_iterator reads document()); walking the tree there is the step
  after BPTBULK.

## 12. RAM posture LOAD reattaches its CNX (2026-12-14 PT, owner "yes")

- Found while building B-j (section 10). WORKSPACE LOAD tested an AREA line's
  index with std::filesystem in three places (the index resolver,
  attach_workspace_index, open_into_area). The in-process ramfs is invisible
  to it, so a VDISK table reloaded with NO order and nothing was printed: the
  order came back at the next SET ORDER, edits before that were not indexed,
  and the B-j pin had no backend to land on.
- Fix (src/cli/cmd_workspace.cpp): `index_file_exists` asks ramfs for RAM
  paths and the OS otherwise; all three sites use it. An AREA line whose
  index still does not attach now prints `! AREA n (slot s): index not
  attached (...)` instead of passing silently.
- Spec CNX_RAMLOAD (CnxRamLoadV1, array 144): five true markers read straight
  after LOAD with no SET ORDER, plus the BPTREE pin and the absence of the
  warning. Before the fix (Linux, same day): RL_T1..T4 false, no pin.
- Linux g++ 13: CNX_RAMLOAD, DTSCHEMA_ENGINE, DTSCHEMA_WRITE, DTSCHEMA_READ,
  CNX_VDISK, CNXSEEKTREE, CNXENGINE PASS; curated suite 24 of 39, unchanged.

## 13. BPTBULK: bottom-up tree build (2026-12-14 PT; AUTO design ruling A-j)

- `BasicBPlusTree::bulkLoad(sorted)` (include/xindex/bptree.hpp) replaces the
  tree in one pass from entries already in (key, recno) order: no splits, no
  descents. It refuses input that is not strictly ascending (returns false,
  tree unchanged). Each level is cut into the fewest groups of at most ORDER
  and the entries spread evenly, so every non-root node meets the min fill
  that verify() checks; a separator is the first entry of its right subtree,
  the convention splitLeaf_ already uses.
- `CnxBackend::ensure_tree_` reads the keys as before, tries the bulk load in
  the file's own order, and sorts only when that order disagrees with the live
  values. When the file listed every record once in live order (the normal
  case after a REBUILD or SAVE), the tree starts in sync with the payload, so
  the first SEEK after a build no longer rewrites the permutation.
- Oracle CTest (dottalkpp_bptree_oracle_test): bulk loads at orders 4, 5, 6,
  7, 16, 64 and sizes 0..700, with duplicate keys, each verified and walked
  against std::set, then 300 random inserts/erases on top; three refusal
  cases; a bulk-loaded tree through BPT2 save/load. Mutation-checked: putting
  the remainder in the last leaf turns it red (leaf over order).
- Measured, Linux g++ 13 cloud, INDEXBENCH BUILD in ms (REBUILD plus the
  session tree; same binary except cnx_backend.cpp, runs interleaved):
  100k rows, three runs each: SORTED about 95; BPTREE 167 before, 134 after.
  1M rows, two runs each: SORTED about 1.25 s; BPTREE 2.11 s before, 1.81 s
  after. The tree's cost over SORTED falls by about 40 to 45 percent. What is
  left is the n record reads that key the tree (the sorted payload stores no
  keys); that is the next lever, and it is noted on the BUILD loss row.
- Checks, both engines: CNXSEEKTREE, CNX_SEEK, CNXENGINE, CNX_VDISK,
  CNX_ADDTAG, CNX_RAMLOAD, IDXORACLE, INDEXBENCH, DTSCHEMA_ENGINE PASS; curated
  suite 24 of 39, the same failing list as the binary before the change.

## 14. SEEK through the backend interface (2026-12-14 PT; owner "gold standard", option b)

- Layering audit (same day): the commands outside src/xindex that cast to a
  concrete backend were cmd_seek (CdxBackend::seekRecnoUserKey and
  CnxBackend::walkFrom), cmd_indexseek (CnxBackend::walkFrom), cmd_set and
  cmd_workspace (CnxBackend::engineName/enginePinned, added by B-j).
  order_iterator and order_nav were not touched by any B+tree PR.
- `IIndexBackend::walkValue(value, backward, visit)` is the one neutral keyed
  lookup. It answers Walked (visited from the value's place), Absent (the
  backend knows no entry carries the value) or Unsupported (the default; the
  caller falls back). CnxBackend's override is walkFrom; CdxBackend's wraps
  its exact LMDB lookup (forward only: an exact hit is visited once, "not
  found" is Absent, anything else Unsupported). `engineName()` and
  `enginePinned()` moved onto the interface too (empty / false for a
  one-engine backend), so SET INDEXENGINE and WORKSPACE SAVE need no cast.
- cmd_seek now has one route for CDX and CNX (seek_via_active_order):
  keyed walk, then "absent with SET NEAR OFF" as the answer, then the linear
  walk of the order through IIndexBackend::scan that CDX always used. Behaviour
  change, CNX only: when its keyed walk cannot vouch for an answer, the
  fallback is now that ordered walk (with SET NEAR) instead of a table scan.
  INDEXSEEK under CDX tries the keyed lookup first, ascending only (a
  descending walk meets a duplicate's highest recno, and INDEXSEEK keeps
  answering that), then its linear walk as before.
- Spec CDXSEEK (CdxSeekV1, array 145), the first CDX SEEK spec: seventeen
  answers recorded on the binary BEFORE the change and required unchanged.
  Mutation-checked: treating Absent as the answer with SET NEAR on turns C5
  and C12 red.
- Linux g++ 13 cloud, both engines (DOTTALK_INDEX_ENGINE=SORTED and BPTREE):
  CDXSEEK, CNXSEEKTREE, CNX_SEEK, CNXENGINE, CNX_VDISK, CNX_ADDTAG,
  CNX_RAMLOAD, IDXORACLE, INDEXBENCH, DTSCHEMA_ENGINE, DTSCHEMA_WRITE PASS.
  INDEX_X64, NULL_INDEX, NULL_INX and the three SQLSEL_*_SEEK specs give the
  same verdicts as the binary before the change. Curated suite 24 of 39, same
  failing list. Full build clean; ctest all pass but dottalkpp_demo_erp_tour,
  which needs the Cascade LMDB envs a cloud clone does not have.
- Still CNX-specific on purpose: cmd_indexbench (a CNX engine benchmark) and
  the B-j pin call (IndexManager::pinCnxEngine).

## 15. SKIP follows the index's own order (2026-12-14 PT; owner "gold standard", option c)

- Found during the section 14 audit. With SET DELETED OFF, SKIP / GO TOP /
  GO BOTTOM under a CNX order step through order_nav's record cache
  (include/cli/order_nav.hpp, cnx_cache_build), and ERSATZ TOP / BOTTOM and
  relations through DbTupleStream (src/cli/db_tuple_stream.cpp). Both rebuilt
  the order themselves: rescan the table, sort the keys AS TEXT
  (build_cnx_recnos_from_db). A numeric, negative or date tag stepped in an
  order the index did not have; DbTupleStream also ignored DESC; and the cache
  was keyed only on RECCOUNT(), so a REPLACE left it stale. SET DELETED ON
  takes logical_nav and was already right.
- Fix: both take the order LIST walks, `order_collect_recnos_asc` (the CNX
  permutation through the backend, brought up to date from the session tree
  under BPTREE), reversed for DESC in the stream: the same source the CDX
  cache already used. `build_cnx_recnos_from_db` is removed (no callers). The
  cache (CNX and CDX) is also keyed on `IndexManager::orderGeneration()`,
  which every index insert / replace / delete snapshot and every backend close
  moves. No src/xbase change.
- Spec CNX_SKIPORDER (CnxSkipOrderV1, array 146), disk sandbox, KSS under
  SORTED and KST under BPTREE: six exact walks per table. Before the fix every
  walk was wrong on both engines (GO TOP + SKIP: 5 6 1 4, then "at end";
  correct: 5 2 3 1 4 6). Mutation-checked: dropping the generation from the
  cache key turns the after-REPLACE walk red (6, then at end).
- Also found: SET ORDER ignores the word DESCENDING (it takes DESC, DESCEND or
  --desc) and stays ascending without a word. CNXSEEKTREE C7 and CDXSEEK C7
  used DESCENDING, so their "descending" case graded an ascending near; both
  now use DESC and expect near 5, the answer every binary since gives. Whether
  SET ORDER should accept or refuse DESCENDING is left for the owner.
- Linux g++ 13 cloud: CNX_SKIPORDER, CNXSEEKTREE, CNX_SEEK, CNXENGINE,
  CNX_VDISK, CNX_ADDTAG, CNX_RAMLOAD, CDXSEEK, IDXORACLE, INDEXBENCH,
  DTSCHEMA_ENGINE, EOF_SEMANTICS, SCOPE_NAV PASS under both engines;
  NAV_NATURAL, RELSAVE, SQLSEL_ORDERBY, INDEX_X64, NULL_INDEX, NULL_INX PASS
  and RELJOIN, RELSCOPE2 FAIL (cloud fixtures), the same verdicts as before
  the change. Curated suite 24 of 39, same failing list. ctest all pass but
  dottalkpp_demo_erp_tour (Cascade LMDB envs absent in a cloud clone).
- Owner card (2026-12-14 PT, "Accept it as DESC"): SET ORDER now takes
  DESCENDING and ASCENDING as DESC and ASC (src/cli/cmd_setorder.cpp; INDEX ON
  and LIST LMDB already took DESCENDING). CNX_SKIPORDER K8/K9 grade it: GO TOP
  after SET ORDER TAG AMT DESCENDING lands on 4 (was 6, ascending).

## 16. SKIP walks the tree (2026-12-14 PT; owner "go", then "do it" on the plan)

- Was parked in section 14 ("SKIP tree walk PARKED"); unparked by the owner
  once (b) and (c) landed. Same rule as SEEK: behind the common backend
  interface, no CNX casts in the order pipeline, CDX / INX / LMDB walks
  unchanged. No src/xbase change.
- Interface (include/xindex/index_backend.hpp), both default Unsupported:
  `walkAll(backward, visit)` walks the whole order, and
  `walkAfter(from, backward, visit)` walks from the entry after record `from`.
  CnxBackend answers both. walkAll walks the session tree under BPTREE and
  the permutation otherwise. walkAfter is BPTREE only: it finds `from`'s key
  in the tree's record-to-key map, positions with `bptree::lowerBound(key,
  from)` (one O(log n) descent, new public wrapper over the existing
  lowerBoundEntry_) and steps to the neighbours. It builds the session tree
  on first use. A record not in the index answers Unsupported.
- Callers (src/cli): order_iterator's CNX arms (collect and stream) call
  walkAll instead of casting to CnxBackend and reading its document; the
  include of cnx_backend.hpp is gone. New `order_stream_after(area, from,
  reverse, visit)` tries walkAfter when the attached manager holds exactly
  the active order, else streams from the top and skips until `from`, the
  old way. logical_nav next/prev (SET DELETED ON) call it. order_nav
  (SET DELETED OFF): SKIP tries walkAfter first and falls back to the record
  cache; GO TOP / GO BOTTOM under CNX stream and stop at the first record
  instead of building the cache.
- Still O(position) per step, on purpose: SORTED (the permutation has no
  record-to-position map; walkAfter stays Unsupported) and CDX / INX
  (unchanged). A lazily built position map for SORTED is possible later; it
  is not part of this step.
- Found by timing, fixed in the same PR: handing the caller's visitor to
  walkAll inside a counting lambda doubled the per-entry cost of the SORTED
  stream (2000-step SKIP at 50k rows, SET DELETED ON: 1.8 s became 4.1 s).
  The stream now probes for one entry first and passes the visitor straight
  through; SORTED is back to the old time.
- Spec CNX_TREEWALK (CnxTreeWalkV1, array 147), disk sandbox, TWS under
  SORTED and TWT under BPTREE: nine exact walks per table, GO TOP / GO BOTTOM
  / SKIP n / SKIP -n, ascending and DESC, SET DELETED ON and OFF, after a
  REPLACE, an APPEND and a DELETE with no rebuild. The expected answers were
  recorded on the binary before the change (development 07b15809) and are
  the same on both engines. Mutation-checked: skipping one neighbour in
  walkAfter's forward step turns five TWT walks red and leaves TWS green.
- INDEXBENCH gains a SKIP row (one step in index order from a random record,
  a key moved every 10th op, untimed). IndexBenchV1 now expects 36 rows.
  Linux g++ 13 cloud, us per step: 10k rows SORTED 7.9 vs BPTREE 0.48;
  100k rows SORTED 86.9 vs BPTREE 0.98. Both rows carry a loss note.
- At the prompt (Linux cloud, 50k rows, 20000 SKIPs from record 25000,
  wall time above the same script with no SKIPs): SET DELETED ON, BPTREE
  2.2 s before, 0.27 s after; SORTED 1.8 s before and after. SET DELETED OFF
  was already about 0.2 s on both (the record cache), and stays so; what it
  gains is that an edit no longer forces the cache to rebuild before a SKIP.
- Finding, not changed: the CNX index holds no deleted record, so under SET
  DELETED OFF a deleted row is absent from LIST, SKIP and GO under a CNX
  order, on both engines, before and after this step. Left for the owner.
- Linux g++ 13 cloud, both engines: CNX_TREEWALK, CDXSEEK, CNX_SKIPORDER,
  CNXSEEKTREE, CNX_SEEK, CNXENGINE, CNX_VDISK, CNX_ADDTAG, CNX_RAMLOAD,
  IDXORACLE, INDEXBENCH, DTSCHEMA_ENGINE, EOF_SEMANTICS, SCOPE_NAV,
  NAV_NATURAL, SQLSEL_ORDERBY, RELSAVE, INDEX_X64 PASS. Curated suite 24 of
  39 on both engines, the same failing list as before. Full build clean;
  ctest all pass but dottalkpp_demo_erp_tour (Cascade LMDB envs absent in a
  cloud clone).

## 17. Wrap-up state (2026-12-14 PT; owner "can we stabilize on what we have", then "we can do wrap up")

Owner asked to stabilize for a demo and the full-stack doc update: finish what
was approved and in flight, then stop. This section is the hand-over for the
docs thread.

### The index object (owner rulings I-a..I-h, all approved; I-b "I STRONGLY AGREE - Orthogonal")

- docs/maintenance/INDEX_OBJECT_DESIGN_NOTE_V1.md. The index object is
  `IndexManager` (one per work area) plus the `IIndexBackend` contract.
  Two axes: CONTAINER type (file format and storage: CDX on disk = LMDB
  environment, CDX in RAM = native CDX-V64, CNX; INX read directly by
  order_nav, not behind the object; SIX/SCX recognized, not served) and
  ENGINE type (in-memory structure: SORTED, BPTREE, later AUTO; CNX only).
- It sits BESIDE DbArea, reached by src/xbase only through index_hooks; the
  memo object sits inside DbArea. That keeps the core independent of the
  index layer (I-b, the owner's orthogonality rule).
- Callers ask capabilities (walkValue / walkAll / walkAfter answer Walked,
  Absent or Unsupported, each with a safe fallback), never the concrete type.
- The CNX and CDX container builders and maintainers are curriculum (owner,
  2026-12-14 PT): no change to them without his OK. None was made.

### One contract suite instead of a spec per change (owner card "Suite first, own PR")

- INDEX_CONTRACT (docs/maintenance/INDEX_CONTRACT_SUITE_PLAN_V1.md): one
  fixture, one command block, four pairs (CNX SORTED, CNX BPTREE, CDX disk,
  CDX RAM), 22 rows each: walks, DESC, SEEK/NEAR, a date tag, edits with no
  rebuild, SET DELETED OFF, reopen, each pair's own builder, ADDTAG on a
  built index. A new backend or engine is one block and one column.
- Marked cells (today's behaviour, recorded on purpose): RAM CDX ignores SET
  NEAR ON; RAM CDX does not maintain its order on edits until REINDEX CDX.
- Measured: a deleted record leaves the order on EVERY pair (CDX included),
  so SET DELETED OFF cannot show it under an index. Whether indexes should
  keep deleted rows is an open owner question.

### Benchmark numbers (IDXBENCH, us per op unless stated)

| Where | Rows | Op | SORTED | BPTREE |
|---|---|---|---|---|
| Grimwood, Release, RAM, 2026-12-13 | 1,000,000 | INSERT | 37,380 | 2.9 |
| Grimwood, after tree-direct SEEK + BPTBULK | 1,000,000 | SEEK | 8.2 | 1.5 |
| same | 1,000,000 | MIXED 90/10 | 6,474 | 2.1 |
| same | 1,000,000 | BUILD (s) | 1.06 | 1.88 |
| Linux cloud, 2026-12-14 | 100,000 | SKIP (one step) | 86.9 | 0.98 |
| Linux cloud, 2026-12-14 | 10,000 | SKIP (one step) | 7.9 | 0.48 |

- The tree's extra BUILD is paid back after about 20 edits at 1M rows.
- SQLSEL range scan at 1M rows (Grimwood, SET PARALLEL): 1.86 s at 1 worker,
  0.23 s at 16 workers.
- At the prompt (cloud, 50k rows, 20,000 SKIPs, SET DELETED ON): BPTREE 2.2 s
  before section 16, 0.27 s after; SORTED unchanged at 1.8 s.
- A slower result is a lesson (owner rule): every losing IDXBENCH row carries
  a NOTE saying why and what could improve it.

### Derald's AUTO theory (credit: member.derald, 2026-12-13)

"scope vs session time vs worktype = index type selection". The right engine
for an area is a function of SCOPE (three parts, all answered: S1 size,
S2 reach, S3 residence), SESSION TIME (expected operations before the area
closes) and WORK TYPE (the mix of edits, keyed reads and scans). Neither
engine wins everywhere, and the numbers above show why: the sorted index pays
O(n) per edit, the tree O(log n) per edit but more to build. Design:
INDEXENGINE_AUTO_DESIGN_V1 (rulings A-a..A-k approved 2026-12-13), kept in the
project files; it enters the tree when AUTO is built.

The same break-even question was measured for buffered writes on
2026-12-15 (Derald tied the two: "it ties in with our questions of which is
the right index/sort/search to use"): `X64BASE_BULK_WRITE_CODEVELOPMENT_GAINS_V1.md`,
section D3, and its sweep `tools/bench/bulk_crossover.py`.

### Landed, in review, parked

- Merged: PRs 163, 164, 167-180 (sections 1-15).
- In review: PR 181 (SKIP walks the tree, section 16), PR 182
  (INDEX_CONTRACT, stacked on 181), and the I-c PR (CDX walkAfter, labels,
  this section; stacked on 182).
- PARKED until the owner restarts: AUTO v1 and its lesson; the deleted-rows
  question; I-d (RAM CDX SEEK with SET NEAR, which needs RAM CDX staleness to
  survive a reopen, a builder/maintainer question); retiring the specs that
  INDEX_CONTRACT folds in (after two greens); a keyed SEEK for RAM CDX.

## 18. After the wrap-up (2026-12-17 to 2026-12-22 PT)

Sections 16 and 17 call deleted rows an open question and park I-d and a keyed
SEEK for RAM CDX. Those are settled. DEV-45 sections 5.3 and 9 describe the
result.

- D1 (owner card, 2026-12-17): deleted rows stay in the order and SET DELETED
  filters them. PR 403.
- D2 option A (same card): a RAM CDX records that it is stale, and SEEK, SET NEAR
  and INDEXSEEK use it while it is fresh. PR 408. Option B, maintaining a RAM CDX
  on edits, is later work.
- D3: AUTO v1 waits for D1, D2 and a fresh Grimwood benchmark run. The run is
  owed.
- D4: INDEX_CONTRACT grew first (PR 400, now 37 rows with 9 marked cells). The
  folded specs retire after two Grimwood greens; the first was 2026-12-17.
- ERSATZ follows a CDX order through the index object. PR 409.
- DQ-0251: MINIDB save and WRITEBACK WITH INDEXES save a CNX index before copying
  it. PRs 679 and 681.
