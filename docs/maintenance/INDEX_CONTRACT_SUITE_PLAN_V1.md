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
