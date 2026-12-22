---
page_id: USER-IDX-01
title: Indexes and orders on x64 tables
audience: users who have done Getting started
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-06
runtime_scope: "Windows x64; release v1.3.0-beta (beta 1.d, 33674082), also development 7b87b7fe3"
proofs:
  - proofs/user_index_order_v1.dts
---

# Indexes and orders on x64 tables

An x64 table keeps its index tags in a **CDX** container. LMDB stores each
tag's data. On disk, `indexes\<table>.cdx` holds the tag list and
`lmdb\<table>.cdx.d\` holds the keys. A tag is named after the field it
orders.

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
- Other INDEX ON options (for example DESC) are listed in `HELP INDEX ON`;
  this page proves only the ascending tag.

**Proof:** `proofs/user_index_order_v1.dts` and
`proofs/user_index_order_v1.console.txt`. The refusal of a mismatched tag
name is from `proofs/user_known_issues_v1.console.txt`.
