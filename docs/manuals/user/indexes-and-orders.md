---
page_id: USER-IDX-01
title: Indexes and orders on x64 tables
audience: users who have done Getting started
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-22
runtime_scope: "CDX sections: Windows x64, release v1.3.0-beta, 2026-12-06. Index choice, CNX, MiniDB and engine sections: Linux x64 (cloud), development cc28bb81, 2026-12-22; Windows run owed"
proofs:
  - proofs/user_index_order_v1.dts
  - proofs/user_index_engine_v1.dts
---

# Indexes and orders on x64 tables

An x64 table keeps its index tags in a **CDX** container. LMDB stores each
tag's data. On disk, `indexes\<table>.cdx` holds the tag list and
`lmdb\<table>.cdx.d\` holds the keys. A tag is named after the field it
orders.

## Which index to use

Use **CDX** for a table on disk and **CNX** for a table you edit in RAM. Both
hold several named tags in one file, and a tag is named after its field.

| Your table | Use | Why |
| --- | --- | --- |
| x64, on disk | CDX: `INDEX ON <field> TAG <field>` | APPEND and REPLACE keep it current, and it comes back when you reopen the table |
| In RAM or in a MiniDB, and you will edit it | CNX | its order follows every edit |
| In RAM or in a MiniDB, read only | CDX or CNX | a MiniDB carries both, ready to use |

**An edit does not update a CDX order in RAM.** `LIST` then leaves out the new
rows without saying so. `SEEK` still finds them, because it reads the table
instead. Run `REINDEX CDX` and set the order again to bring `LIST` up to date.
In the proof run, a table with MARTIN and CLARK gained a BROWN row:

```text
. Recno: 2
.       RID    LNAME        
     2        CLARK        
     1        MARTIN       
2 cdx(lmdb) indexed record(s) (tag=LNAME) listed.
. Found at 3.
```

CNX has one more choice, the **index engine**: how it keeps the order in memory
while you work. The file is the same either way.

- `SORTED` (the default) is a sorted list. Every edit copies the list, so edits
  slow down as the table grows.
- `BPTREE` is a B+tree. It takes longer to build on a large table, but edits stay
  quick as the table grows. Choose it when you will make many edits to a large CNX table.

You don't have to choose for a small table. To see the difference on your own
machine, run [INDEXBENCH](#command-entry-indexbench).

## Build an order

```text
USE USR_GS_V1
INDEX ON LNAME TAG LNAME
INDEX STATUS
CDX TAGS
GO TOP
SMARTLIST ALL
```

```text
. INDEX: x64 table -- adding tag LNAME to the structural CDX.
CDX: created: "...\tmp\userproof\indexes\USR_GS_V1.cdx"
CDX ADDTAG: added 'LNAME'.
BUILDLMDB: target container ...\tmp\userproof\indexes\USR_GS_V1.cdx
BUILDLMDB: LMDB env        ...\tmp\userproof\lmdb\USR_GS_V1.cdx.d
BUILDLMDB: mapsize         134217728 bytes (128 MiB)
 [1] LNAME : OK
BUILDLMDB: done OK=1 tags rebuilt.
CDX container   : ...\tmp\userproof\indexes\USR_GS_V1.cdx
LMDB environment: ...\tmp\userproof\lmdb\USR_GS_V1.cdx.d
Mapsize         : 134217728 bytes (128 MiB)
SET ORDER: CDX TAG 'LNAME' (ASC)
. SET ORDER: CDX '...\tmp\userproof\indexes\USR_GS_V1.cdx' TAG 'LNAME' (ASC)
.   [1] LNAME
...
     2 2      ADAMS                BEN             3.05 T
     4 4      BROWN                ELI             2.4  T
     3 3      CLARK                DAN             3.6  T
     1 1      MARTIN               ADA             3.75 T
4 record(s) listed.
```

- On an x64 table, `INDEX ON <field> TAG <field>` adds a tag to the table's
  structural CDX (creating the CDX if needed), builds its LMDB keys and sets
  the order, all in one step.
- The tag name must be the field name. Any other name is refused with a hint:

  ```text
  . INDEX: on an x64 table the index is a CDX tag, and a CDX tag is named after its field.
    Use: INDEX ON LNAME TAG LNAME
  ```

- `INDEX STATUS` reports the active order; `CDX TAGS` lists the tags.
- The lower-level steps INDEX ON runs (`CDX CREATE`, `CDX ADDTAG`,
  `BUILDLMDB`) remain available; see `HELP CDX` and `HELP BUILDLMDB`.

## Seek in an order

```text
SEEK CLARK
SEEK LNAME BROWN
```

```text
. Found at 3.
. Found at 4.
```

- `SEEK <value>` searches the active order.
- `SEEK <field> <value>` names the field to search.
- On a datetime field, write the value as digits: `SEEK "20240115180000"` finds
  6:00 PM on January 15, 2024. A date alone, `SEEK "20240115"`, means midnight.

An index on a datetime field orders rows by date and time. One built before
December 22, 2026 held only the date. It is refused until you rebuild it: run
`BUILDLMDB` for an x64 table, or `REINDEX` for an `.inx` file. Other indexes
keep working.

Datetime fields hold milliseconds: `SEEK "20240115180000.250"` finds a quarter
of a second past 6:00 PM. Before December 22, 2026 the program read whole
seconds only. If a table already held milliseconds, for example a FoxPro table,
rebuild its datetime indexes once (`BUILDLMDB`, `CNX REBUILD` or `REINDEX`), and
run `BUILDCOL` again if you keep a column copy. Nothing warns you about these:
until then rows within one second can come back out of order, and `SEEK` can miss
them. Tables written only by this program held whole seconds and need nothing.

## Back to physical order

```text
SET ORDER TO 0
GO TOP
LIST ALL
```

The records come back in record-number order: MARTIN, ADAMS, CLARK, BROWN.

## A CNX order in a MiniDB, step by step

This example builds a small table in RAM, gives it a CNX order, saves it as a
MiniDB and loads it back. [Workspaces and MiniDBs](workspaces-and-minidbs.md)
explains the workspace commands.

**1. Create the table and its CNX order.**

```text
VDISK MOUNT
CREATE X64 IXDEMO (RID N(6), LNAME C(12))
APPEND
REPLACE RID WITH 1
REPLACE LNAME WITH "MARTIN"
APPEND
REPLACE RID WITH 2
REPLACE LNAME WITH "ADAMS"
APPEND
REPLACE RID WITH 3
REPLACE LNAME WITH "CLARK"
CNX CREATE
CNX ADDTAG LNAME
REBUILD
```

**2. Choose the engine, then attach the order.** The engine is read when an
order is attached, so set it first.

```text
SET INDEXENGINE TO BPTREE
SET CNX
SET ORDER TAG LNAME
SET INDEXENGINE
```

```text
. INDEXENGINE: BPTREE
INDEXENGINE AREA: BPTREE
```

**3. Add a row.** It takes its place in the order with no rebuild.

```text
APPEND
REPLACE RID WITH 4
REPLACE LNAME WITH "BROWN"
GO TOP
LIST ALL
SEEK BROWN
```

```text
     2 2      ADAMS        
     4 4      BROWN        
     3 3      CLARK        
     1 1      MARTIN       
4 cnx indexed record(s) (tag=LNAME) listed.
. Found at 4.
```

**4. Save it as a MiniDB and drop the RAM disk.** The MiniDB is stored in your
workspace catalog on disk.

```text
WORKSPACE SAVE ixdemo_db MEMO MINIDB
WORKSPACE CLOSE
VDISK UNMOUNT
```

**5. Load it back.** The order, the new row and the engine all return. Here the
session was set to SORTED before the load, and the loaded table still runs
BPTREE.

```text
SET INDEXENGINE TO SORTED
VDISK MOUNT
WORKSPACE LOAD ixdemo_db MEMO RAM
SELECT IXDEMO
SET INDEXENGINE
GO TOP
LIST ALL
```

```text
  ENGINE: AREA 0 (slot 0) pinned BPTREE
...
. INDEXENGINE: SORTED
INDEXENGINE AREA: BPTREE (pinned by WORKSPACE LOAD)
...
     2 2      ADAMS        
     4 4      BROWN        
     3 3      CLARK        
     1 1      MARTIN       
4 cnx indexed record(s) (tag=LNAME) listed.
```

**A MiniDB saved before December 22, 2026** may be missing the newest rows from
its CNX order, because the save left out index edits still in memory (DQ-0251).
The rows themselves are in the table. After loading it, run `REBUILD`,
`SET CNX` and `SET ORDER TAG <name>`, then save it again.

## Command entry: SET INDEXENGINE

Chooses the engine that keeps a CNX order in memory.

```text
SET INDEXENGINE
SET INDEXENGINE TO SORTED
SET INDEXENGINE TO BPTREE
SET INDEXENGINE USAGE
```

- With no argument it reports the session setting. If the current table has a CNX
  order, a second line, `INDEXENGINE AREA`, reports that table's engine.
- The default is `SORTED`. To start with the tree, set the environment variable
  `DOTTALK_INDEX_ENGINE=BPTREE` before you start the program.
- It applies to orders attached after the change. An order that is already
  attached keeps its engine until you set it again.
- It affects CNX only. CDX and INX have no engine to choose.
- `WORKSPACE SAVE` records each CNX table's engine, and `WORKSPACE LOAD` pins the
  table to it. A pinned table ignores the session setting. A workspace saved
  with no engine recorded loads as `SORTED`.
- Any other word prints the usage and changes nothing.

Related: `CNX`, `REBUILD`, `SET ORDER`, `INDEXBENCH`.

## Command entry: INDEXBENCH

Times the two engines on this machine and logs the results to a table. Its status
is experimental.

```text
INDEXBENCH
INDEXBENCH [ROWS n[,n...]] [OPS n] [ENGINES SORTED,BPTREE] [WORKERS n[,n...]] [SEED n] [LOGDIR dir] [NOLOG]
INDEXBENCH USAGE
```

| Option | Default | Meaning |
| --- | --- | --- |
| `ROWS` | 1000,10000,100000,1000000 | table sizes to test |
| `OPS` | 1000 | operations timed for each measurement |
| `ENGINES` | SORTED,BPTREE | engines to test |
| `WORKERS` | 1 | worker counts for the SQLSEL scan rows |
| `SEED` | 20261213 | the same seed gives the same test data |
| `LOGDIR` | `edu` under the DBF_X64 path | folder for the IDXBENCH table, relative to the DBF path |
| `NOLOG` | off | print the results and write no table |

- **Plain `INDEXBENCH` starts at once** and tests up to a million rows. Start
  with a smaller `ROWS`, as below.
- Mount the RAM disk first (`VDISK MOUNT`) to test in RAM. Otherwise the test
  table goes to the DBF folder on disk and is erased at the end.
- The times cover the index work only, not the record write or the command line.
- It restores your `SET INDEXENGINE` and `SET PARALLEL` settings.

```text
VDISK MOUNT
INDEXBENCH ROWS 1000,10000 OPS 200 LOGDIR edu
USE ram/edu/IDXBENCH
SQLSEL OP, ENGINE, US_PER_OP FROM IDXBENCH WHERE ROWS = 10000 ORDER BY OP, ENGINE
```

Some of the rows from the proof run, in microseconds per operation:

| Operation, 10,000 rows | SORTED | BPTREE |
| --- | --- | --- |
| BUILD | 10102.599 | 13967.787 |
| SEEK | 4.620 | 0.697 |
| INSERT | 85.556 | 2.389 |
| UPDATE | 171.960 | 2.792 |

These numbers belong to one cloud machine and one short run, so expect your own to
differ. Where an engine lost, the `NOTE` column in IDXBENCH says why.

Related: `SET INDEXENGINE`, `SET PARALLEL`. The developer manual's DEV-45 covers
how the engines work and has the million-row results.

## What reattaches on reopen

```text
CLOSE
USE USR_GS_V1
STATUS
```

```text
. Opened USR_GS_V1 (v64) : Record count 4
Auto-attached order: USR_GS_V1.cdx (tag: LNAME)
Order       : ASCEND
Active tag  : LNAME
  Tags        : LNAME
  LMDB        : envdir=...\USR_GS_V1.cdx.d  tag=LNAME
```

The order comes back by itself on reopen. APPEND and REPLACE keep the tag up
to date. In triage, a new BROWN row went straight into its place in the
order.

**Caveats:**

- `SET ORDER TO 1` (a tag by number) is not implemented. Name the tag.
- The sample tables (DO X64) come with their CDX and LMDB already built. Use
  `SET ORDER TO TAG <name>`. You do not need to build anything.
- `INDEX ON <field> TAG <field>` also works on an x64 table in RAM since December
  22, 2026 (DQ-0253). An older program prints `BUILDLMDB: failed to build LMDB
  environment` there. Run `REINDEX CDX`, then `SET ORDER TO TAG <field>`.
- Other INDEX ON options (for example DESC) are listed in `HELP INDEX ON`;
  this page proves only the ascending tag.

**Proof:** `proofs/user_index_order_v1.dts` and
`proofs/user_index_order_v1.console.txt`. The index choice, CNX, MiniDB and
engine sections are from `proofs/user_index_engine_v1.dts` and
`proofs/user_index_engine_v1.console.txt`. The refusal of a mismatched tag
name is from `proofs/user_known_issues_v1.console.txt`.
