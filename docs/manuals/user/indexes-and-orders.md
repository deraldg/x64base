---
page_id: USER-IDX-01
title: Indexes and orders on x64 tables
audience: users who have done Getting started
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-06
runtime_scope: development, Windows x64, build beta 1.c 23452b21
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
CDX CREATE
CDX ADDTAG LNAME
CDX TAGS
BUILDLMDB TINY YES
SET ORDER TO TAG LNAME
GO TOP
SMARTLIST ALL
```

```text
. CDX: created: "...\tmp\userproof\indexes\USR_GS_V1.cdx"
. CDX ADDTAG: added 'LNAME'.
.   [1] LNAME
. BUILDLMDB: target container ...\USR_GS_V1.cdx
BUILDLMDB: LMDB env        ...\lmdb\USR_GS_V1.cdx.d
 [1] LNAME : OK
BUILDLMDB: done OK=1 tags rebuilt.
. SET ORDER: CDX TAG 'LNAME' (ASC)
     2 2      ADAMS                BEN             3.05 T
     4 4      BROWN                ELI             2.4  T
     3 3      CLARK                DAN             3.6  T
     1 1      MARTIN               ADA             3.75 T
4 record(s) listed.
```

- `CDX CREATE` makes an empty container. It refuses to overwrite an existing
  one.
- `CDX ADDTAG <field>` adds a tag. The tag name must be a field name. There
  are no expression tags.
- `BUILDLMDB` builds the keys. `TINY` uses a small map size, and `YES`
  confirms.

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

- **Do not use `INDEX ON ... TAG` on an x64 table.** It writes a separate
  `.inx` file, which x64 tables refuse, so you get no usable order (KI-4).
  Use the CDX route above.
- `SET ORDER TO 1` (a tag by number) is not implemented. Name the tag.
- Under an active order, LOCATE and CONTINUE FOR disagree (KI-3). Use SEEK,
  or switch to `SET ORDER TO 0` first.
- The sample tables (DO X64) come with their CDX and LMDB already built. Use
  `SET ORDER TO TAG <name>`. You do not need to build anything.

**Proof:** `proofs/user_index_order_v1.dts` and
`proofs/user_index_order_v1.console.txt`.
