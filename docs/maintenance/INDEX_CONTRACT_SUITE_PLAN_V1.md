---
title: Index contract suite -- one fixture, every container/engine pair
status: approved (owner card "Suite first, own PR", 2026-12-14 PT); built
author: member.ai.claude (thread "Scope reusing the B+tree for IDX and minidb")
relates_to: INDEX_OBJECT_DESIGN_NOTE_V1.md (rulings I-a..I-h)
---

# Index contract suite

## The problem

Derald, 2026-12-14 PT: "we have a lot of regression tests to make if we go
with this design".

Today each index change has added its own spec:
- CNX_SEEK
- CNXSEEKTREE
- CDXSEEK
- CNX_SKIPORDER
- CNX_TREEWALK

Each one builds its own table and checks one container or engine. If we kept
working that way, rulings I-c and I-d would each add another spec, and so
would AUTO later.

## The proposal

Add one spec, **INDEX_CONTRACT**. It builds one fixture in each
container/engine pair. It then runs the same command block on each and grades
everything against one table of expected answers.

Adding a backend or an engine then means adding one setup block and one
column. It does not mean writing a new spec.

## Pairs (columns)

| Pair | How the script gets it | Today |
|---|---|---|
| CNX SORTED | SET INDEXENGINE TO SORTED, CNX CREATE / ADDTAG / REBUILD | yes |
| CNX BPTREE | SET INDEXENGINE TO BPTREE, same | yes |
| CDX disk (LMDB) | CDX CREATE / ADDTAG, BUILDLMDB YES | yes |
| CDX RAM (CDX-V64) | VDISK MOUNT, same commands under the RAM path | yes |
| CNX AUTO | SET INDEXENGINE TO AUTO | later |

## Checks (rows)

Each row runs on every pair. A cell is the exact answer.

| Group | What runs | Calls it reaches |
|---|---|---|
| R1 walk | GO TOP + SKIP to EOF, GO BOTTOM + SKIP -1 to BOF, SKIP n / -n | walkAll, walkAfter |
| R2 DESC | the same walks after SET ORDER ... DESC | walk direction |
| R3 SEEK | exact hit, duplicate key, miss with SET NEAR OFF and ON, DESC near, INDEXSEEK | walkValue, seek |
| R4 edits | REPLACE that moves a key, APPEND, DELETE, no rebuild, then R1 again | upsert, erase, maintainsIncrementally |
| R5 deleted | R1 under SET DELETED ON and OFF | deleted rows in the order |
| R6 reopen | CLOSE, USE, SET ORDER, then R1 again | save, open |
| R9 builders | the pair's own builder after the edits (REBUILD, BUILDLMDB, REINDEX CDX), walk + SEEK | rebuild (curriculum, owner 2026-12-14) |
| R10 ADDTAG | ADDTAG RID on the built index, walk RID, walk AMT again | builder, first tag survives |
| R7 engine | the engine and pin reported by DISPLAY STATUS / INDEXENGINE | engineName, enginePinned |
| R8 types | C, N with negatives, D, and a NULL key | key ordering per type |

## Checked against the code: where the answers will not all match

The coordinator's idea was "same fixture, same expected answers on every
pair". Mostly that holds. Three places in the code break it, so the
answer table needs an explicit cell wherever a pair differs. A blank cell
means the pair gives the common answer.

1. **R5, deleted rows.** Proposed as a difference (CNX drops deleted rows,
   CDX keeps them). MEASURED 2026-12-14 PT: wrong. A deleted record leaves
   the order on EVERY pair, so R5 is a common cell. Corrected here.
2. **R4, edits on CDX RAM.** `CdxNativeBackend` does not maintain itself on
   edits (`maintainsIncrementally() == false`; IDXSTALE proves this). After
   an edit its order is stale. The expected cell is the stale report or the
   refusal, not the walk.
3. **R7, engine.** Only CNX has more than one engine. For CDX the expected
   cell is "no engine line" (ruling B-j: shown only where more than one
   engine is possible).

The marked cells are the point of the suite. They are the list of places
where the index object is not yet one contract.

## Existing specs it can fold in

| Spec | What it checks | Folds in? |
|---|---|---|
| CNX_TREEWALK | walks on CNX SORTED/BPTREE | yes (R1, R2, R4, R5) |
| CNX_SKIPORDER | SKIP order, ERSATZ, DESCENDING word | walks yes (R1, R2); ERSATZ and the DESCENDING words stay as a small spec, or join as R9 |
| CNXSEEKTREE | SEEK on BPTREE after edits | yes (R3, R4) |
| CDXSEEK | SEEK on CDX disk | yes (R3) |
| CNX_SEEK | keyed SEEK / INDEXSEEK on CNX | yes (R3) |
| CNXENGINE | SORTED and BPTREE give one order through 6 phases | mostly yes (R4, R6); its P6 engine switch stays |

Up to 6 specs fold in. They would not be deleted on day one: each is retired
only after INDEX_CONTRACT has two greens covering its checks, then it is
removed from the registry.

These stay as they are, because each tests something other than the shared
contract:

| Spec | What it tests instead |
|---|---|
| CNX_VDISK | RAM disk lifecycle |
| CNX_ADDTAG | ADDTAG after REBUILD bug |
| CNX_RAMLOAD | workspace LOAD reattach |
| DTSCHEMA_ENGINE | the B-j pin in the posture file |
| IDXORACLE | C++ oracle of the tree itself |
| INDEXBENCH | timing and logging |
| IDXSTALE | stale reporting |
| INDEX_X64, NULL_INDEX, NULL_INX | v64 rule, NULL keys in CDX/INX |

## Cost

- One script, generated from one block (the same Python-generated literal
  style as CNX_TREEWALK).
- One validator, with the answer table as a C++ array of
  `{row, pair, expected}`.
- One registry entry.
- Answers are recorded on the binary before any change, the same rule as
  CNX_TREEWALK.

## Order

1. INDEX_CONTRACT first, as its own PR. It is test-only: no engine change,
   and it records today's answers including the marked cells.
2. Then the I-c / I-d PR. It must leave every common cell unchanged, and it
   flips the marked cells that it fixes, for example R3 on CDX RAM, where
   SEEK becomes keyed and gives the same answer faster.
3. Then retire the folded specs after two greens.
4. AUTO adds one column.

A C++ contract test that calls `IIndexBackend` directly for each backend is
possible later (IDXORACLE shows how for the tree). It is not proposed now:
CdxBackend needs a DbArea and an LMDB environment, and the CLI spec covers
the user-visible contract.

## 2026-12-17 PT: rulings D1-D4 and the first growth (AIF-202)

Derald ruled D1-D4 as recommended (card, after an independent review by
member.ai.grok.xai agreed with all four):

- D1: deleted records stay in the order and SET DELETED filters them (the
  dBASE / Clipper / VFP rule). Its own lane, with a scope check before code.
- D2: option A now (RAM CDX staleness kept with the container, then SEEK
  through the order when fresh); option B (RAM CDX maintains) later.
- D3: AUTO waits until D1 and D2 land and the Grimwood bench is rerun.
- D4: grow this suite first; retire a folded spec only after two Grimwood
  greens cover its checks.

Growth, test-only (no engine change), answers recorded on development
4b416fef (Linux), the same under SORTED and BPTREE:

| Row | What | Taken from |
|---|---|---|
| R7.1 | SET INDEXENGINE: CNX shows the area engine, CDX none | plan R7, ruling B-j |
| R1.4, R2.3 | ERSATZ TOP / BOTTOM, ascending and DESC | CNX_SKIPORDER K5/K6 |
| R2.4, R2.5 | SET ORDER ... DESCENDING / ASCENDING words | CNX_SKIPORDER K8/K9 |
| R3.7 | INDEXSEEK hit, miss, SOFT | CNX_SEEK |
| R8.2, R8.3 | NULL keys on a nullable tag, ascending and DESC | NULL_INDEX |
| R11.1, R11.2 | walks under SET DELETED OFF after each builder | Grok review, CNX REBUILD finding |

New marked cells (found by the growth itself):

- **CDX ERSATZ** (ICD, ICR R1.4 and R2.3): ERSATZ TOP / BOTTOM land on
  physical records 1 and 6 under a CDX order, ascending and DESC. CNX
  follows the order (5 and 6, DESC 6 and 5). The CDX path of DbTupleStream,
  which ERSATZ uses, is the place to look.
- **RAM CDX INDEXSEEK** (ICR R3.7): INDEXSEEK returns 0 for every key,
  hits included. Same family as the RAM CDX SEEK fallback (D2).
- **BUILDLMDB vs the other builders** (ICD R11): after a DELETE, CNX REBUILD
  and REINDEX CDX keep the deleted record in the rebuilt order; BUILDLMDB
  leaves it out. Under ruling D1 the common answer (kept) is the target, and
  the D1 lane also flips R5 on every pair.

Also seen, not graded: after one pair has run ERSATZ, ERSATZ on the next
table prints "Root alias not found: <previous table>" even after CLOSE ALL;
the record ERSATZ lands on is unaffected.

Still to do before retiring anything: CNXENGINE's P6 engine switch stays in
its own spec (plan above). Next per the rulings: the Grimwood check, then
the D1 scope check.

## 2026-12-17 PT: ruling D1 landed (deleted records stay in the order)

Scope check approved by Derald (card "Go as scoped"). What changed:

| Path | Before | After |
|---|---|---|
| DELETE (cmd_delete.cpp) | erased the record's keys | sets the flag only; keys stay |
| buffered COMMIT of a DELETE (table_commit_core.cpp) | erased the keys | post-image snapshot, keys stay |
| RECALL (cmd_recall.cpp) | inserted the keys | erase-then-insert (idempotent; repairs a pre-D1 index) |
| BUILDLMDB, row and bulk paths | skipped deleted records | keys them |
| CdxBackend::rebuild | skipped deleted records | keys them |
| REINDEX INX (build_inx) | skipped deleted records | keys them (INDEX ON already did) |
| SEEK, INDEXSEEK | skipped deleted records always | skip them only under SET DELETED ON |
| CNX REBUILD, REINDEX CDX, BROWSE delete, SQL ERASE | already kept the keys | unchanged |

The scope check said the buffered COMMIT already kept the keys; reading the
code showed it erased them too, so it is in the change.

Graded answers that flipped, all expected by the ruling:

- INDEX_CONTRACT R5.1 / R5.2 (SET DELETED OFF walks) now show deleted record
  2 on CNX SORTED, CNX BPTREE and CDX disk; CDX RAM stays its marked
  pre-edit order. The ICD R11 marks are gone. New R5.3 / R5.4: SEEK
  "ADAMS" lands on deleted record 2 under SET DELETED OFF and on record 6
  under ON.
- CNX_TREEWALK W6, W7, W9 (SET DELETED OFF) include record 2.
- SQLSEL_WHERE_SEEK, SQLSEL_RANGE_SEEK, SQLSEL_JOIN_EDGES, SQLSEL_LEFT_JOIN,
  SQLSEL_JOIN_FAMILY: the "candidates=" count on an access-path line rises
  by the deleted rows (they are index candidates now; SQLSEL still drops
  them when it reads the row). Every result row set is unchanged.

Upgrade note: an index built before D1 has no keys for records deleted
before it was built, so under SET DELETED OFF those records are missing
from the order until REINDEX / BUILDLMDB / REBUILD runs once (or the record
is recalled). Under SET DELETED ON, the default, nothing visible changes.

## 2026-12-17 PT: ruling D2 option A landed (truthful RAM CDX staleness)

Owner "go" 2026-12-17 PT on the scope check. The RAM CDX (native CDX-V64 on
the RAM disk, CdxNativeBackend) never maintains itself: an edit only marked
it stale in memory, and the mark was lost when the table was closed and
reopened, so a reopened stale RAM CDX looked fresh. SEEK and INDEXSEEK never
used it at all (they required the disk form, CdxBackend), which is why ICR
R3.4 and R3.7 were marked.

| Where | Before | After |
|---|---|---|
| CdxNativeBackend::upsert / erase | stale_ = true in memory | also writes `<cdx>.stale` beside the container on the RAM disk |
| CdxNativeBackend::open | always fresh | stale when `<cdx>.stale` is present |
| CdxNativeBackend::rebuild | fresh in memory | also erases `<cdx>.stale` |
| SEEK through the order (cmd_seek.cpp) | disk CDX only | any backend on the container; a stale RAM CDX falls to the table scan |
| INDEXSEEK (cmd_indexseek.cpp) | disk CDX only, else 0 | any backend; a stale RAM CDX uses a table scan (exact = lowest live record, SOFT = smallest value >= key) |
| ERASE / OVERWRITE companions (table_companions.hpp) | - | `<cdx>.stale` listed |
| File-set inventory (TABLE_FILE_SET_BOM_SCOPING_V1.md) | - | row 27, RAM CDX stale mark |

The mark lives only on the RAM disk (ramfs), so it lasts as long as the
container it describes and never reaches a real disk. The stale gate applies
only to CDX backends other than CdxBackend: on CNX wasStale() can also mean
a failed load, and that path is unchanged.

INDEX_CONTRACT: the ICR R3.4 and R3.7 marks are gone (RAM CDX now gives the
common answers), and new R6.2 (SEEK "BAKER" and INDEXSEEK "BAKER" after the
edits and reopen of R6.1) answers "T. 7 INDEXSEEK(): 7" on every pair. 35
rows, 11 marked cells.

Checks, cloud Linux g++ 13, both SORTED and BPTREE: INDEX_CONTRACT 35/35 on
all four pairs; the 36-line index + DELETE + curated list gives the same
PASS/FAIL lines as the D1 build (29 PASS; SQLSEL_JOIN_EDGES, LEFT_JOIN,
JOIN_FAMILY fail the same way on base in the cloud); curated suite 24/39
with identical failure lines; ctest 72/73 (dottalkpp_demo_erp_tour,
pre-existing). Not yet run: MSVC on Grimwood.

Still open from D2: option B (keep the RAM CDX maintained) waits, per the
ruling.

## 2026-12-17 PT: ERSATZ order fixes

Owner "go" 2026-12-17 PT on the three ERSATZ findings from the D4 growth.
All in src/cli; no core, no curriculum builder.

| Finding | Cause | Fix |
|---|---|---|
| ERSATZ walks a CDX order as physical order (ICD/ICR R1.4, R2.3) | DbTupleStream opened the LMDB env itself at `<cdx>.d`, not where SET PATH LMDB puts it, found nothing and fell back to physical | the stream reads CNX and CDX alike through the index object (`order_collect_recnos_asc`, as LIST does); the private LMDB reader is deleted |
| ERSATZ TOP / BOTTOM / SKIP land on deleted records under SET DELETED ON | the stream moved over every record in the order | its moves skip what `filter::visible` hides (SET DELETED, SET FILTER), the gate SKIP / GO / LIST / LOCATE use; no change under SET DELETED OFF with no filter |
| "Root alias not found: <table>" after CLOSE ALL | the ERSATZ session kept the old root alias | ERSATZ drops a root alias that is no longer open and picks a root as if none were set |

INDEX_CONTRACT: the four ERSATZ marks are gone; new R4.4 (ERSATZ TOP, SKIP 2,
BOTTOM, SKIP -4 across deleted record 2 under SET DELETED ON, "6 3 4 5") and
R5.5 (the same under OFF, "6 2 4 2"); RAM CDX marks both (pre-edit order).
The validator fails on "Root alias not found". 37 rows, 9 marked cells.

The visibility change reaches every DbTupleStream user (ERSATZ, TUPLE, the
smart browser, ERSATZ DELTA). Checks, cloud Linux g++ 13, SORTED and BPTREE:
INDEX_CONTRACT 37/37 on all four pairs; the index + DELETE + curated list
plus BULKNUM, SQLSEL_BUFFER_VIS and TUPTALK gives the same PASS/FAIL lines
as before the change (TUPTALK TT-T6 fails identically on development in the
cloud: an extra "Recno: 2" line); curated 24/39 unchanged; ctest 72/73
(dottalkpp_demo_erp_tour, pre-existing). Not yet run: MSVC on Grimwood.

## 2026-12-19 PT: key-less RAM CDX counts as stale (DQ-0154)

Found by the Workbench save test (uidef_save_test), red since D2 A (PR 408).
A CDX built under the LMDB backend keeps its keys in the LMDB env; the `.cdx`
holds only the tag directory. A MINIDB image carries the `.cdx` and not the
env, so after a restore to the RAM disk the native CDX-V64 backend opened a
tag with no RUN8 payload as fresh. Since D2 A, SEEK answers from any fresh
RAM CDX, so it said "Not found" for a row that exists. Before D2 A, SEEK
never used a RAM CDX and scanned, which hid the gap.

Fix: CdxNativeBackend::open marks the backend stale when any tag has no
RUN8 payload, so SEEK and INDEXSEEK fall to the table scan (D2 A behaviour
for a stale RAM CDX). INDEX_CONTRACT, IDXSTALE, INDEX_RIDE_ANY and the
curated suite give the same verdicts as before the fix (Linux). Follow-up
DQ-0155: make the image carry keys so a restored order answers without a
scan.

## 2026-12-19 PT: first run on a fresh data tree (DQ-0156)

INDEX_CONTRACT failed its first run on a fresh clone or data copy (CNX SORTED
and BPTREE 1/37 rows) and passed every run after. `indexes/sandbox` is
gitignored, so it does not exist on a fresh tree; CNX CREATE did not make a
missing folder (CDX CREATE does, cdx_file.cpp ensure_parent_dir), so both CNX
pairs ran with no index. The CDX pairs then made the folder, which is why the
next run passed. Fix: cnx_file open makes the parent folder before it creates
a container. Proven on Linux: a fresh `git archive` copy passes first time;
INDEX_CONTRACT, IDXSTALE, INDEX_RIDE_ANY, the curated suite and the ten CNX
specs give the same verdicts as before the fix.

