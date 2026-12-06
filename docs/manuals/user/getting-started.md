---
page_id: USER-GS-01
title: Getting started
audience: new DotTalk++ users, with or without xBase experience
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-06
runtime_scope: "development, Windows x64, build beta 1.c 7b87b7fe3 (fixes c53e59e04)"
anchor: ANCHOR-USER-GETTING-STARTED
proofs:
  - proofs/user_quickstart_v1.dts
  - proofs/user_first_table_v1.dts
---

# Getting started

This page takes you through your first session. First you read the sample
database, then you make a small table of your own. Every command shown here
was run, and its output is saved in the transcript named in each section's
**Proof** line.

The website's Quickstart is built from this page. Do not edit it separately.

## Which build these pages assume

These pages are proven on the development build `7b87b7fe3`. That build
includes the engine fixes of 2026-12-06 (`c53e59e04`). Release v1.2.0-beta
(beta 1.c, `db086d79`) and public main as of 2026-12-04 come before those
fixes. On those builds, use these forms, which were proven on the earlier
build `23452b21` (proofs at commit `103d8acb5`):

| On this page | On v1.2.0-beta, use instead |
| --- | --- |
| `LOCATE ...` then `CONTINUE` | `CONTINUE FOR <same condition>`, with `SET ORDER TO 0` before LOCATE |
| `LIST NEXT <n>` | `DISPLAY` with `SKIP` (LIST NEXT ignores n) |
| `INDEX ON <field> TAG <field>` | `CDX CREATE`, `CDX ADDTAG <field>`, `BUILDLMDB TINY YES`, `SET ORDER TO TAG <field>` |
| no trace lines | `[APPEND TRACE]` lines print on APPEND unless `DOTTALK_APPEND_TRACE=0` is set (`datarun.ps1` sets it) |

A 1.2.x beta carrying the fixes is planned. When it ships, this section will
be removed.

## 1. Build, sample data and the shell

Build the engine, build the sample databases, then start the shell with
`datarun.ps1`. The website Quickstart has the build and sample-data steps
(`cmake --preset pro-md`, `build_mcc_demo_bases.ps1`). An Installation page
that proves them is still owed (see the README maturity list).

```powershell
cd D:\code\ccode
.\datarun.ps1
```

`datarun.ps1` stages the newest `dottalkpp.exe` into `dottalkpp\bin`. It then
starts the shell with `dottalkpp\data` as its **data root**.

At startup the shell prints its paths, its version and a short banner from
`init.ini`.

> **Trap:** if you start `dottalkpp.exe` straight from the build folder, the
> data root is that folder. Tables you create there end up under
> `build\src\Release\dbf`. Start with `datarun.ps1`, or start in
> `dottalkpp\data` and run `..\bin\dottalkpp.exe`.

## 2. Read the sample database

**Purpose:** open the sample student tables and read them in name order.

```text
DO X64
WORKSPACE OPEN DBF CDX
SELECT STUDENTS
STATUS
SET ORDER TO TAG LNAME
GO TOP
SMARTLIST 10
```

- `DO X64` points the DBF, INDEXES and LMDB paths at the x64 sample lane.
- `WORKSPACE OPEN DBF CDX` opens every table in that lane, each with its CDX
  index.
- `SELECT STUDENTS` makes STUDENTS the current table.

**Readback** (excerpt):

```text
SETPATH: DBF = D:\code\ccode\dottalkpp\data\DBF\x64
...
  Area 8: opened 'STUDENTS.dbf'  [index: STUDENTS.cdx, attached]
...
WORKSPACE: 13 table(s) opened into area(s) 0..12.
. Selected area 8.
...
. SET ORDER: CDX TAG 'LNAME' (ASC)
      SID      LNAME                FNAME  ...
    21 50000020 Anderson             Taylor ...
    47 50000046 Anderson             Avery  ...
...
    17 50000016 Brown                Logan  ...
10 record(s) listed (limit 10). Use SMARTLIST ALL to show more.
```

In LNAME order, the first record is Anderson (record 21). The left-hand
number is the physical record number. In an order, those numbers are not
consecutive.

### Find a record

```text
SEEK Anderson
DISPLAY
SEEK LNAME Brown
DISPLAY
COUNT FOR GPA > 3.5
```

```text
. Found at 21.
. Record 21
  SID = 50000020
  LNAME = Anderson
  ...
. Found at 17.
. 43
```

- **SEEK value** searches the active order.
- **SEEK field value** names the field to search. It works whether or not an
  order is active.
- **COUNT FOR** counts the records that match a condition.

### Search by any condition

```text
LOCATE FOR MAJOR = "ARTS"
DISPLAY
CONTINUE
DISPLAY
```

With the LNAME order still active, LOCATE stops at the first ARTS student in
name order, record 137 (Anderson Casey). CONTINUE moves on to the next one,
record 132 (Brown Quinn). LOCATE and CONTINUE follow the active order.

```text
. Located.
. Record 137
  SID = 50000136
  LNAME = Anderson
  FNAME = Casey
  ...
  MAJOR = ARTS
  ...
. Found at 132.
. Record 132
  SID = 50000131
  LNAME = Brown
  FNAME = Quinn
  ...
  MAJOR = ARTS
  ...
```

**Caveats:**

- Treat the sample tables as read-only. Practise changes on a table of your
  own, as in section 3.

**Proof:** `proofs/user_quickstart_v1.dts` and
`proofs/user_quickstart_v1.console.txt`. The run left the STUDENTS `.dbf`
and `.cdx` timestamps unchanged.

## 3. A table of your own

**Purpose:** create a table, add records, move around, and close and reopen
it. The proof keeps its scratch table under `dottalkpp\data\tmp\userproof`.

```text
SET PATH DBF tmp/userproof/dbf
SET PATH INDEXES tmp/userproof/indexes
SET PATH LMDB tmp/userproof/lmdb
CREATE X64 USR_GS_V1 (SID N(6,0), LNAME C(20), FNAME C(15), GPA N(4,2), ACTIVE L)
STRUCT
```

```text
. Created D:\code\ccode\dottalkpp\data\tmp\userproof\dbf\USR_GS_V1.dbf [X64]
Opened ...\USR_GS_V1.dbf with 0 records.
. Fields (5)
  #  Name          Type   Len   Dec
   1  SID           N        6     0
   2  LNAME         C       20     0
   3  FNAME         C       15     0
   4  GPA           N        4     2
   5  ACTIVE        L        1     0
```

`SET PATH` values are relative to the data root. `CREATE X64` creates the
table and opens it.

### Add and list records

```text
APPEND
REPLACE LNAME WITH "MARTIN"
REPLACE FNAME WITH "ADA"
REPLACE GPA WITH 3.75
REPLACE ACTIVE WITH .T.
```

Add ADAMS BEN 2.90 .T. and ZEKE CARA 3.40 .F. the same way. Then list them:

```text
GO TOP
LIST ALL
COUNT
```

```text
      SID    LNAME                FNAME           GPA  ACTIVE
     1 1      MARTIN               ADA             3.75 T
     2 2      ADAMS                BEN             2.9  T
     3 3      ZEKE                 CARA            3.4  F
3 record(s) listed.
. 3
```

- APPEND adds a blank record and fills **SID** with the next number by itself.
- **REPLACE** changes one field of the current record.

> **Trap:** plain `LIST` starts at the **current** record, shows at most 20
> rows and hides deleted records. After the APPENDs above, plain `LIST` would
> show only ZEKE. Use `GO TOP` followed by `LIST ALL`.

### Move around and find

```text
GO TOP          && record 1
SKIP            && record 2
GO BOTTOM       && record 3
GO 2            && record 2
DISPLAY
GO TOP
LIST NEXT 2
GO TOP
LOCATE FOR GPA > 3
CONTINUE
COUNT FOR GPA > 3
LIST FOR GPA > 3
SEEK LNAME ADAMS
```

What each line did in the proof:

- LIST NEXT 2 listed two rows (`2 record(s) listed (NEXT 2).`).
- LOCATE stopped on record 1 (MARTIN). CONTINUE moved on to record 3
  (ZEKE).
- COUNT FOR returned `2`.
- LIST FOR listed MARTIN and ZEKE.
- SEEK printed `Found at 2.`

### Close and reopen

```text
CLOSE
USE USR_GS_V1
STATUS
```

```text
. Opened USR_GS_V1 (v64) : Record count 3
...
Order       : NATURAL
Index file  : (none)
```

**Proof:** `proofs/user_first_table_v1.dts` and
`proofs/user_first_table_v1.console.txt`. Rerunning it erases and recreates
USR_GS_V1.

## Next

- [Core commands](core-commands.md): change, delete, recall and pack.
- [Indexes and orders](indexes-and-orders.md): put your own table in order.
- [Troubleshooting and known issues](troubleshooting.md).
- `HELP <command>` gives the current syntax of any command.
