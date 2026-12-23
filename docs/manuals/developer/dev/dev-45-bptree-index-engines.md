# DEV-45 Index Engines: SORTED, the B+tree, and the Index Object

```yaml
page_id: DEV-45
title: "Index Engines: SORTED, the B+tree, and the Index Object"
status: DRAFT
review: PENDING
anchor: ANCHOR-X64-INDEX-ENGINES
last_verified: 2026-12-22
evidence_classes: [SOURCE, MEASURED]
lane: bptree_reuse
related_lanes: [AIF-202, XIDX-TXN-02, AIF-070, AIF-168, AIF-186]
parent_chapter: DEV-09
sibling_chapter: DEV-43
```

How a CNX index keeps its order during a session, and how you choose the
structure that does it. DEV-43 is the CNX container: the file, the
permutation, realtime maintenance and persistence. This chapter is the
**engine** that sits on top of that container, the in-memory B+tree that
became the second engine, the benchmark that compares them, and the index
object that both live behind.

**Written from the tree.** The lane record is
`docs/maintenance/BPTREE_REUSE_IDX_MINIDB_SCOPING_V1.md` (sections 7 to 18;
section 17 is the 2026-12-14 hand-over and section 18 is what changed after
it). The user's view, which index to use and when, is
`docs/manuals/user/indexes-and-orders.md`. The
object's contract is `docs/maintenance/INDEX_OBJECT_DESIGN_NOTE_V1.md`. Every
section below cites the PR and commit that landed it, and the spec that proves
it. This chapter teaches only forms a spec grades. Anything else is marked
planned or source-evidenced.

## 0. Evidence key

The house tiers, as in DEV-43:

    [P]  planned           -- intended or declared, not built or not wired
    [S]  source-evidenced  -- read in the code at the cited path, not run
    [R]  runtime-proven    -- measured on the named platform; transcript cited

Platforms named here: **Grimwood** (Windows 11, MSVC Release, the owner's
host) and **Linux cloud** (g++ 13, a cloud clone). A green in one is not a
green in the other; each claim says which.

## 1. Two axes: container and engine

An index has two independent properties (ruling I-b, owner: "I STRONGLY
AGREE - Orthogonal").

| Axis | What it is | Values | Set by |
|---|---|---|---|
| Container | The file format and where the index lives | CDX (disk: an LMDB environment; RAM: native CDX-V64), CNX, INX (read directly by order_nav, not behind the object), SIX/SCX (recognised, not served) | the file extension, `xindex::fmt::IndexFormat` |
| Engine | The in-memory structure that keeps the order during a session | SORTED, BPTREE (AUTO planned) | `SET INDEXENGINE`, or a WORKSPACE LOAD pin |

Only CNX has an engine choice today. CDX and INX have one structure each, so
nothing about them changes with SET INDEXENGINE [S, design note section 2].

## 2. The index object

The index object is one per work area [S, `include/xindex/index_manager.hpp`,
`include/xindex/index_backend.hpp`]:

- `xindex::IndexManager` is what the area holds: one open container, one
  active tag, `orderGeneration()`, and the engine pin.
- `xindex::IIndexBackend` is the contract every index type answers.
- A concrete backend (`CdxBackend`, `CdxNativeBackend`, `CnxBackend`) serves
  one container type and may hold more than one engine.

It sits **beside** `DbArea`, reached from `src/xbase` only through
`index_hooks`; the memo object, by contrast, sits inside `DbArea`. That keeps
the table core independent of the index layer.

Callers ask for a **capability**, never the concrete type. Three walk calls
answer `Walked`, `Absent` or `Unsupported`, and every caller has a safe
fallback for `Unsupported`:

| Call | Meaning | Landed |
|---|---|---|
| `walkValue(value, backward, visit)` | keyed walk from a value's place (SEEK) | PR 178, `48f055aff` |
| `walkAll(backward, visit)` | the whole order | PR 181, `542a1891f` |
| `walkAfter(from, backward, visit)` | from the entry after record `from` (SKIP) | PR 181 (CNX); PR 183, `bc1084a57` (CDX, ruling I-c) |

`engineName()` and `enginePinned()` are on the interface too, so SET
INDEXENGINE and WORKSPACE SAVE need no cast. After PR 178 no command outside
`src/xindex` casts to a concrete backend except two on purpose:
`cmd_indexbench` (a CNX engine benchmark) and the pin call
`IndexManager::pinCnxEngine` [S, scoping doc section 14].

The CNX and CDX container builders and maintainers are curriculum: no change
to them without the owner's OK (owner, 2026-12-14 PT). None of the work in
this chapter changed them.

## 3. Where the B+tree came from

The in-memory B+tree in `include/xindex/bptree.hpp` was first committed on
2025-08-16 (`06ba79e93`), with no source named. PR 161 (`17f7cc7db`) credited an
open-source library of about 1992, from the owner's unsure recollection. No trace
of one was found, and on 2026-12-23 the owner agreed that the memory could have
been of "The C Toolbox" by William Hunt, the book credited in the 1993 C index
(`CREDITS.md`, "Software we build on").

When the lane opened, nothing included it. Reading it found seven defects
(scoping doc section 1, D1 to D7), among them a separator convention that sent
erases to the wrong leaf, no merge on erase, no cursor, and int32 values.
Ruling B-a fixed it **in place** rather than replacing it: PR 163, `55a1e4889`
added the cursor, the BPT2 stream and an oracle CTest
(`dottalkpp_bptree_oracle_test`, every operation checked against `std::set`).
PR 128's AIF-186 work had already made its XIDX save file little-endian
(`d1f95df8c`).

## 4. The B+tree in the IDX sort lab

IDX is the memory-only lab for teaching sort and index ideas (DEV-09). PR 164,
`af733c9af`, added the tree as a sort method [R, Grimwood, MSVC Release, build
`61c10205`, 2026-12-13 15:23 PT, run by the owner: ctest bptree_oracle passed;
IDXALGO_BPTREE, IDXALGO_STABLE, IDXORACLE and IDXRUNLOG PASS]:

    IDX ON <field> TAG <tag> SORT BPTREE [ORDER <n>]
    IDX ON <field> TAG <tag> SORT STABLE
    IDX SHOW <tag> TREE

- `ORDER` is 4 to 4096, default 64, and is refused for every other method.
- The tree holds row positions and compares them through the lab's one counted
  comparison, so `KEYS TYPED`/`KEYS TEXT` and the compare counts work unchanged.
- The run log IDXRUNS gained ORDER_N, HEIGHT, NODES and SPLITS (blank for other
  methods).
- On five rows at ORDER 4, sorted input costs 6 compares, mixed 12, reversed 20,
  graded exactly by IDXALGO_BPTREE.

## 5. SET INDEXENGINE: the second CNX engine

PR 167, `f114ee103` [R, Grimwood: REGRESSION CURATED SUITE under
`DOTTALK_INDEX_ENGINE=BPTREE` read 39 passed, 0 failed, run by the owner after
PRs 167 and 168]:

    SET INDEXENGINE TO SORTED
    SET INDEXENGINE TO BPTREE
    SET INDEXENGINE

- A session setting. SORTED is the default. Bare `SET INDEXENGINE` reports it.
- `DOTTALK_INDEX_ENGINE=BPTREE` at startup sets the starting value, so a whole
  suite can run under the tree.
- Scope: every CNX index, RAM and disk. CDX and LMDB are untouched.
- Under BPTREE each tag gets a session `BasicBPlusTree<EntryLess,
  sortkey::Entry>`. It uses the **same** `sortkey::Entry` and `sortkey::less`
  that a REBUILD sorts with, so the two orders agree by construction; there is
  no second key encoding to drift.
- The engine is latched when the order is attached (open, SET ORDER, tag
  select). A tree is built on first need, so a read-only session pays nothing.
- One deliberate difference: an upsert of a record already in the tree moves
  it. The SORTED path would insert a second copy, which no REBUILD produces.

Spec **CNXENGINE** runs one literal script under both engines and requires
them to agree in every phase, with maintained = saved = rebuilt. A reversed
tree comparator turns it red.

### 5.1 The engine= pin on a CNX AREA line (ruling B-j)

PR 174, `ad07f31a8` [R, Linux cloud; spec DTSCHEMA_ENGINE]. WORKSPACE SAVE ends
every AREA line whose index type is CNX with the engine **that area** runs:

    AREA ... | engine=SORTED
    AREA ... | engine=BPTREE

- No other index type gets the field, since none has a choice.
- On LOAD, `engine=` pins that area. The pin lives on the area's
  `IndexManager`, not the backend, because SET ORDER reopens the backend on
  every tag change. A different container clears it; it dies with the table.
- A CNX AREA line with no `engine=` (every file written before B-j) pins SORTED.
  An unknown word warns and leaves the area to the session setting.
- Bare `SET INDEXENGINE` adds `INDEXENGINE AREA: <engine>`, with
  `(pinned by WORKSPACE LOAD)` when pinned. LOAD echoes
  `ENGINE: AREA n (slot s) pinned <engine>`.

The field needed no format bump: DTSCHEMA 4 readers ignore AREA fields they do
not know (R154 S-d). See DEV-12, "DTSCHEMA 4".

### 5.2 RAM LOAD reattaches its CNX

PR 176 [R, Linux cloud; spec CNX_RAMLOAD]. Found while building B-j. WORKSPACE
LOAD checked an AREA line's index with `std::filesystem` in three places, and
the in-process RAM disk is invisible to it, so a VDISK table came back with no
order and no message. `index_file_exists` now asks ramfs for RAM paths and the
OS otherwise. An index that still does not attach prints
`! AREA n (slot s): index not attached (...)` instead of passing silently.

### 5.3 A MiniDB and a writeback carry the edits still in memory

PR 679, `46c792665`, DQ-0251 [R, Linux cloud; spec WORKSPACE_MINIDB, DB_T8
SORTED, DB_T9 BPTREE, DB_T10 writeback]. Found while testing the user manual's
MiniDB example. A CNX order keeps its edits in the session until the index is
saved, under either engine. `WORKSPACE SAVE ... MEMO MINIDB` and
`WORKSPACE WRITEBACK ... WITH INDEXES` read the container's bytes without that
save, so after a load the newest rows were in the table but not in the order:
LIST skipped them and SEEK said "Not found". Both now call
`IndexManager::saveIndex` first and stop if it fails. The three markers are
false without the fix.

PR 681, `d3c78fc20`, put the two calls behind the `DOTTALK_HAS_XINDEX` guard. PR
679 had left them outside it, and the `core` preset (`DOTTALK_INDEX_MODE=NONE`)
stopped compiling.

A CDX in a MiniDB takes another route: the save builds the in-RAM keys for the
carried copy (DQ-0155), and a carried tag with no keys opens stale (DQ-0154).

### 5.4 INDEX ON in RAM

DQ-0253 [R, Linux cloud, 2026-12-22; spec CNX_VDISK CV_T7 to CV_T11]. INDEX ON for
an x64 table always ran BUILDLMDB. LMDB must map a real file, so on the RAM disk
the build failed and the CDX stayed empty. INDEX ON now runs REINDEX CDX for a
container on the RAM disk, which builds it with `CdxNativeBackend`. A container
on disk still goes through BUILDLMDB.

## 6. INDEXBENCH and the IDXBENCH log

PR 169, `66a460fea` [R, Grimwood, MSVC Release, after PR 170, run by the owner;
spec INDEXBENCH]:

    INDEXBENCH [ROWS n[,n...]] [OPS n] [ENGINES SORTED,BPTREE] [WORKERS n[,n...]] [SEED n] [LOGDIR dir] [NOLOG]

- It times the CNX index layer by calling `CnxBackend` directly, so record
  writes are outside the timer: BUILD, SEEK, RANGE, INSERT, UPDATE, DELETE and
  MIXED 90/10 per engine and size, plus SKIP since PR 181. Each engine gets a
  fresh scratch table from the same seed.
- SCAN is a SQLSEL range COUNT under each `WORKERS` value (`SET PARALLEL`,
  AIF-168). CNX work is serial, so its rows record WORKERS 1.
- **IDXBENCH is a log table, not a command.** One row per engine x size x
  operation lands in `<DBF_X64>/edu/IDXBENCH.dbf`: RUN_AT, ENGINE, ROWS, OP,
  N_OPS, US_TOTAL, US_PER_OP, HEIGHT, NODES, WORKERS, HWTHREADS, STORAGE,
  PLATFORM, BUILD, NOTE. Query it with SQLSEL like any table. The DBF_X64 slot
  is chosen on purpose, so the log outlives VDISK UNMOUNT.
- `NOTE` is filled on **every row where an engine lost**, saying why and what
  could improve it. That is the house rule: a slower result is a lesson.

The spec INDEXBENCH grades the shape (36 rows land, then restore), not the
timings. It goes red with only one size.

### 6.1 The lesson

`labtalk/lessons/student/sorted_array_vs_btree_v0.md` (draft, registered in
`labtalk/registries/lessons.yaml`) runs the matrix and asks a student to explain
the curves: why binary search over a sorted array wins small reads and loses on
writes (an insert shifts the array, O(n)), why the tree costs memory and build
time, and where the crossover sits.

### 6.2 The numbers

From the scoping doc, section 17 (IDXBENCH, microseconds per operation unless
stated):

| Where | Rows | Op | SORTED | BPTREE |
|---|---|---|---|---|
| Grimwood, Release, RAM, 2026-12-13 | 1,000,000 | INSERT | 37,380 | 2.9 |
| Grimwood, after tree-direct SEEK and BPTBULK | 1,000,000 | SEEK | 8.2 | 1.5 |
| same | 1,000,000 | MIXED 90/10 | 6,474 | 2.1 |
| same | 1,000,000 | BUILD (s) | 1.06 | 1.88 |
| Linux cloud, 2026-12-14 | 100,000 | SKIP (one step) | 86.9 | 0.98 |
| Linux cloud, 2026-12-14 | 10,000 | SKIP (one step) | 7.9 | 0.48 |

- The edit gap grows with n (an O(n) copy against O(log n)): on Grimwood INSERT
  is 17x at 1k rows and 13,000x at 1M.
- At 1M rows the tree's extra BUILD time is paid back after about 20 edits.
- SQLSEL range COUNT at 1M rows on Grimwood: 1.86 s at 1 worker, 0.23 s at 16;
  flat after 16. At 1k rows workers do not help: the split costs more than the
  scan.

## 7. Making the tree win reads too

The first Grimwood run (section 6) showed the tree losing SEEK (48.9 against
9.3 us at 1M) and BUILD. Each loss got a NOTE, and each note became a change.

### 7.1 Tree-direct SEEK

PR 175, `c2ac863f1` [R, Linux cloud; owner paste from Grimwood 2026-12-13 PT:
CNXSEEKTREE PASS, CNX_SEEK PASS with 12 markers and 3 INDEXSEEK lines, L3
catalog isolation 6/6]. Before, a SEEK under BPTREE refreshed the flat
permutation from the tree after any edit (O(n)), then binary-searched it.
`CnxBackend::walkFrom` now takes the lower bound from the tree itself: no
refresh and no record reads for the bound. SEEK, SET NEAR and INDEXSEEK walk
through it and keep their confirm-against-the-field and skip-deleted checks.
Spec **CNXSEEKTREE**: eleven SEEK, NEAR and INDEXSEEK answers, each after an
edit and after every SET ORDER, exact on both engines.

### 7.2 SEEK through the backend interface

PR 178, `48f055aff` [R, Linux cloud; spec CDXSEEK, the first CDX SEEK spec].
`cmd_seek` has one route for CDX and CNX: keyed walk (`walkValue`), then
"absent with SET NEAR OFF" as the answer, then the ordered walk through
`IIndexBackend::scan` that CDX always used. One behaviour change, CNX only:
when the keyed walk cannot vouch for an answer, the fallback is now that
ordered walk instead of a table scan. CDXSEEK's seventeen answers were recorded
on the binary **before** the change and required unchanged.

### 7.3 BPTBULK: build the tree bottom-up

PR 177, `0407ac9e7` [R, Linux cloud; the bptree oracle CTest].
`BasicBPlusTree::bulkLoad(sorted)` builds the tree in one pass from entries
already in (key, recno) order: no splits, no descents, every non-root node at
or above the minimum fill. It refuses input that is not strictly ascending.
`CnxBackend` tries the bulk load in the file's own order and sorts only when
that order disagrees with the live values, so after a REBUILD or SAVE the first
SEEK no longer rewrites the permutation. Linux cloud BUILD at 1M rows: BPTREE
2.11 s before, 1.81 s after, against SORTED 1.25 s. What remains is the n
record reads that key the tree, since the sorted payload stores no keys; that
is noted on the BUILD loss row.

## 8. SKIP and SET ORDER direction

### 8.1 SKIP follows the index's own order

PR 179, `bf87b7537` [R, Linux cloud; spec CNX_SKIPORDER]. With SET DELETED OFF,
SKIP, GO TOP and GO BOTTOM under a CNX order, and ERSATZ TOP/BOTTOM and
relations, each rebuilt the order themselves by sorting the keys **as text**.
A numeric, negative or date tag stepped in an order the index did not have,
the relation stream ignored DESC, and the cache was keyed only on RECCOUNT(),
so a REPLACE left it stale. Both now take the order LIST walks, and the record
cache is also keyed on `IndexManager::orderGeneration()`, which every index
edit moves. Before the fix every graded walk was wrong on both engines
(GO TOP + SKIP read 5 6 1 4; correct is 5 2 3 1 4 6).

### 8.2 SKIP walks the tree

PR 181, `542a1891f` [R, Linux cloud; spec CNX_TREEWALK]. Under BPTREE,
`walkAfter` finds the current record's key in the tree's record-to-key map,
positions with one O(log n) descent and steps to the neighbour.
`order_stream_after` uses it when the attached manager holds exactly the active
order, and falls back to streaming from the top otherwise. SORTED, CDX and INX
are still O(position) per step, on purpose. CNX_TREEWALK's nine walks per table
(GO TOP, GO BOTTOM, SKIP n, SKIP -n, ascending and DESC, SET DELETED ON and OFF,
after a REPLACE, an APPEND and a DELETE with no rebuild) were recorded on the
binary before the change and are the same on both engines. At the prompt
(Linux cloud, 50k rows, 20,000 SKIPs, SET DELETED ON): BPTREE 2.2 s before,
0.27 s after; SORTED unchanged at 1.8 s.

### 8.3 SET ORDER ... ASCENDING | DESCENDING

PR 180, `1d3f518ec` [R, Linux cloud; spec CNX_SKIPORDER K8 and K9]. Found
during 8.1: SET ORDER ignored the word DESCENDING and stayed ascending.
Owner card, "Accept it as DESC":

    SET ORDER TO TAG <tag> ASC
    SET ORDER TO TAG <tag> DESC
    SET ORDER TO TAG <tag> ASCENDING
    SET ORDER TO TAG <tag> DESCENDING

ASCENDING and DESCENDING are read as ASC and DESC. INDEX ON and LIST LMDB
already took DESCENDING. K8/K9 grade it: GO TOP after `SET ORDER TO TAG AMT
DESCENDING` lands on record 4 (it was 6, ascending).

## 9. One contract suite: INDEX_CONTRACT

PR 182, `013723f37` (plan: `docs/maintenance/INDEX_CONTRACT_SUITE_PLAN_V1.md`;
owner card "Suite first, own PR"). Each change in sections 7 and 8 had added its
own spec. INDEX_CONTRACT replaces that habit: one fixture, one command block,
four pairs (CNX SORTED, CNX BPTREE, CDX disk, CDX RAM), 22 graded rows each when
it landed and 37 since PR 409: walks, DESC and the words ASCENDING and
DESCENDING, SEEK, NEAR and INDEXSEEK, ERSATZ, a date tag, NULL keys, edits with no
rebuild, SET DELETED OFF, reopen, each pair's own builder, ADDTAG on a built
index, and which engine is reported. A new backend or engine is one setup block
and one column, not a new spec.

Nine marked cells record a difference between pairs on purpose. Two are by
design: only CNX has an engine to report. The other seven are one fact, that RAM
CDX does not maintain its order on edits until REINDEX CDX.

### 9.1 What changed after the suite landed

| PR | Commit | Change |
|---|---|---|
| 400 | `4ad7e1909` | the suite grew from 22 to 32 rows, tests only |
| 403 | `344ddd46e` | deleted rows stay in the order (9.2) |
| 408 | `c9ac3b548` | a RAM CDX remembers that it is stale (9.3) |
| 409 | `39217dbad` | ERSATZ reads a CDX order through the index object, and its moves obey SET DELETED and SET FILTER |
| 562 | `e5693d37b` | CNX CREATE makes a missing index folder, as CDX CREATE does (DQ-0156) |

### 9.2 Deleted rows stay in the order

PR 403 [R, Linux cloud and Grimwood; INDEX_CONTRACT R5, CNX_TREEWALK]. Until
2026-12-17 DELETE removed a row's keys, so SET DELETED OFF could not show the row
under an index, while a CNX REBUILD put it back. Owner ruling D1: the order keeps
deleted rows and SET DELETED filters them.

- DELETE and a buffered COMMIT leave the keys in place. The CDX builders key
  deleted rows too.
- SEEK and INDEXSEEK pass over a deleted row only under SET DELETED ON.

### 9.3 A RAM CDX knows when it is stale

PR 408 [R, Linux cloud and Grimwood; INDEX_CONTRACT R3.4, R3.7, R6.2]. Owner ruling
D2, option A. The first edit writes a `<cdx>.stale` mark beside the container on
the RAM disk, opening the container reads it, and a rebuild erases it. SEEK, with
or without SET NEAR, and INDEXSEEK now use a fresh RAM CDX through the same keyed
walk as the other pairs. On a stale one they scan the table, so the answer is
still right. LIST and SKIP follow the stale order, which leaves out new rows
until REINDEX CDX.

## 10. Parked and planned

Nothing here is built. The scoping doc's sections 17 and 18 hold the state.

- **AUTO v1** [P] and its lesson. A third engine value that chooses SORTED or
  BPTREE per area. Design: INDEXENGINE_AUTO_DESIGN_V1 (rulings A-a to A-k,
  approved 2026-12-13), kept in the project files until AUTO is built. Owner
  ruling D3 (2026-12-17) has it wait for the changes in 9.2 and 9.3, which have
  landed, and a fresh Grimwood benchmark run, which is owed.
- **Derald's AUTO theory** (credit: Derald, member.derald, 2026-12-13):

  > scope vs session time vs worktype = index type selection

  The right engine for an area is a function of SCOPE (size, reach and
  residence), SESSION TIME (how many operations before the area closes) and
  WORK TYPE (the mix of edits, keyed reads and scans). Neither engine wins
  everywhere, and section 6.2 shows why: the sorted index pays O(n) per edit,
  the tree O(log n) per edit but more to build. BPTBULK and the tree-direct
  SEEK were built first because the AUTO design (ruling A-j) needed them.
- **Maintaining a RAM CDX on edits** [P] (D2, option B). It would clear the
  seven marked cells in section 9.
- **Retiring the specs INDEX_CONTRACT folds in**, after two Grimwood greens (D4).
  The first was 2026-12-17.
- **A position map for SORTED**, so SKIP is not O(position) there [P].

## 11. Evidence index

| Section | PR | Commit | Spec or test |
|---|---|---|---|
| 3 | 161, 163 | `17f7cc7db`, `55a1e4889` | ctest `dottalkpp_bptree_oracle_test` |
| 4 | 164 | `af733c9af` | IDXALGO_BPTREE, IDXALGO_STABLE, IDXORACLE, IDXRUNLOG |
| 5 | 167, 168 | `f114ee103` | CNXENGINE; curated suite under BPTREE |
| 5.1 | 174 | `ad07f31a8` | DTSCHEMA_ENGINE |
| 5.2 | 176 | (PR 176) | CNX_RAMLOAD |
| 6 | 169, 170 | `66a460fea`, `8a2312e01` | INDEXBENCH |
| 7.1 | 175 | `c2ac863f1` | CNXSEEKTREE |
| 7.2 | 178 | `48f055aff` | CDXSEEK |
| 7.3 | 177 | `0407ac9e7` | bptree oracle (bulk loads, refusals, BPT2 round trip) |
| 8.1 | 179 | `bf87b7537` | CNX_SKIPORDER |
| 8.2 | 181 | `542a1891f` | CNX_TREEWALK |
| 8.3 | 180 | `1d3f518ec` | CNX_SKIPORDER K8, K9 |
| 9 | 182 | `013723f37` | INDEX_CONTRACT |
| 2 (I-c) | 183 | `bc1084a57` | INDEX_CONTRACT |
| 5.3 | 679, 681 | `46c792665`, `d3c78fc20` | WORKSPACE_MINIDB DB_T8 to DB_T10; `core` preset build |
| 9.1 | 400, 409 | `4ad7e1909`, `39217dbad` | INDEX_CONTRACT |
| 9.2 | 403 | `344ddd46e` | INDEX_CONTRACT R5, CNX_TREEWALK |
| 9.3 | 408 | `c9ac3b548` | INDEX_CONTRACT R3.4, R3.7, R6.2 |

### 11.1 Re-run on Grimwood for this chapter

[R, Grimwood, Windows 11, MSVC Release, built from development `1bb0560cf`
plus the HELP store commit `b823c8a7e` in a clean worktree, 2026-12-13 PT, one
`./datarun.ps1 -CommandLines 'REGRESSION RUN <spec>'` per spec]: CNXENGINE,
CNXSEEKTREE, CNX_SEEK, CNX_SKIPORDER, CNX_TREEWALK, CNX_RAMLOAD, CDXSEEK,
INDEX_CONTRACT, IDXALGO_BPTREE, IDXORACLE, INDEXBENCH, DTSCHEMA_READ,
DTSCHEMA_WRITE and DTSCHEMA_ENGINE all PASS.

**Fresh-clone trap, found by that run.** On the first pass CNX_SKIPORDER and
CNX_TREEWALK failed with `CNX CREATE: open/create failed`. Their scripts
`SET PATH INDEXES indexes/sandbox`, which does not exist in a fresh checkout
(it is gitignored), and the engine only warns `path does not exist`. With no
index the walks came back in natural order. Once a later spec had created the
folder, both passed unchanged. A spec that uses `indexes/sandbox` should
create it first, or run after one that does. Fixed since: CNX CREATE now makes
the missing folder (DQ-0156).

### 11.2 Later runs

- [R, Grimwood, MSVC Release, development `69edf54bd`, 2026-12-17 PT]: 34 of 38
  index-related specs PASS under both engines, INDEX_CONTRACT 37 of 37 on all
  four pairs, curated suite 39 of 39. TUPTALK failed, as it also did on Linux
  before these changes, and three specs are not graded.
- [R, Linux cloud, g++ 13, development `cc28bb815`, 2026-12-22 PT]: the specs in
  11.1 plus IDXALGO_STABLE, CNX_VDISK, CNX_ADDTAG and WORKSPACE_MINIDB, 18 in
  all, PASS with `DOTTALK_INDEX_ENGINE` set to SORTED and to BPTREE.

The changes in 5.3 have no Windows result recorded here yet.

Lane record: `docs/maintenance/BPTREE_REUSE_IDX_MINIDB_SCOPING_V1.md`. Object
contract: `docs/maintenance/INDEX_OBJECT_DESIGN_NOTE_V1.md`.

## 12. Maintenance rule for this chapter

This chapter teaches what landed and cites the lane record; the lane record
owns state and open items. When a parked item is built, move it out of
section 10 with its PR, commit and spec. Re-run the specs in section 11 on the
named platform before raising `last_verified`.
