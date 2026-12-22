---
page_id: USER-CORE-01
title: Core commands - change, delete, recall, pack
audience: users who have done Getting started
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-06
runtime_scope: "Windows x64; release v1.3.0-beta (beta 1.d, 33674082), also development 7b87b7fe3"
proofs:
  - proofs/user_first_table_v1.dts
  - proofs/user_change_delete_v1.dts
---

# Core commands: change, delete, recall, pack

This page uses the USR_GS_V1 table from [Getting started](getting-started.md).
For the syntax of any command, `HELP <command>` is the authority. This page
shows the steps in order and what you should see.

## Moving around (summary)

| Command | Does | Proven output |
| --- | --- | --- |
| `GO TOP` / `GO BOTTOM` | first / last record in the current order | `Recno: 1` / `Recno: 3` |
| `GO <n>` | goes to physical record n | `Recno: 2` |
| `SKIP` | moves to the next record | `Recno: 2` |
| `DISPLAY` | shows the current record, one field per line | `Record 2` / `SID = 2` ... |
| `LIST ALL` | lists every record in the current order | `3 record(s) listed.` |
| `LIST NEXT <n>` | lists n records from the current one | `2 record(s) listed (NEXT 2).` |
| `LIST FOR <cond>` | lists the records that match | `2 record(s) listed (limit 20)` |
| `LOCATE FOR <cond>` / `CONTINUE` | first match / next match, in the current order | `Located.` / `Found at 3.` |
| `COUNT` / `COUNT FOR <cond>` | counts records | `3` / `2` |

> **Trap:** plain `LIST` starts at the current record and stops at 20 rows.
> Put `GO TOP` before `LIST ALL`.

> **Unknown names refuse.** A FOR condition or a SUM value that names a
> field the table does not have is refused before any record is read:
> `COUNT FOR NOSUCH > 0` prints `Command error: unknown field 'NOSUCH'`,
> `LIST FOR` and `SUM` print their own refusal, and nothing is counted,
> listed, summed or deleted. Until 2026-12-12 `COUNT FOR NOSUCH + 1 > 0`
> counted every record and `DELETE FOR NOSUCH + 1 > 0` deleted every record.

## Change a value

```text
GO 2
REPLACE GPA WITH 3.05
DISPLAY
```

```text
Record 2
  SID = 2
  LNAME = ADAMS
  FNAME = BEN
  GPA = 3.05
  ACTIVE = T
```

Without a scope, REPLACE writes to the current record only, so move to the
record first. `ALL`, `REST`, `NEXT <n>`, `FOR` and `WHILE` widen it.

A datetime (`T`) field takes digits: year, month, day, hour, minute, second,
and, if you want them, a dot and the milliseconds:

```text
REPLACE STAMP WITH "20240115120000.250"
```

```text
Record 1
  STAMP = 20240115120000.250
```

The milliseconds show only when they are not zero. A date alone means
midnight. REPLACE refuses the dashed form (`2024-01-15 12:00:00`); SQLSEL and
IMPORTSQL take it (see [SQLsel](sqlsel.md)).

## Delete, look, recall

In DotTalk++, DELETE only marks a record. PACK removes marked records for
good.

```text
SET DELETED OFF
GO 3
DELETE
GO TOP
LIST ALL
LIST DELETED
COUNT DELETED
RECALL ALL
```

```text
. 1 deleted
      SID    LNAME                FNAME           GPA  ACTIVE
     1 1      MARTIN               ADA             3.75 T
     2 2      ADAMS                BEN             3.05 T
 *   3 3      ZEKE                 CARA            3.4  F
3 record(s) listed.
 *   3 3      ZEKE                 CARA            3.4  F
1 record(s) listed (limit 20). ...
. 1
. 1 recalled
```

A `*` marks a deleted record.

> **Caveat: SET DELETED starts ON.** In DotTalk++, a new session hides
> deleted records. Classic xBase starts with them shown. To see deleted
> records in LIST ALL, run `SET DELETED OFF` first. `LIST DELETED` shows
> them either way.

## Delete by condition, hide deleted records

```text
DELETE FOR LNAME = "ZEKE"
SET DELETED ON
GO TOP
LIST ALL
```

```text
. 1 deleted
. Deleted visibility: HIDE (ON)
     1 1      MARTIN  ...
     2 2      ADAMS   ...
2 record(s) listed.
```

## Remove deleted records for good

```text
SET DELETED OFF
PACK
USE USR_GS_V1
GO TOP
LIST ALL
COUNT
```

```text
. PACK complete. Kept 2 record(s), removed 1 deleted record(s).
USR_GS_V1.dbf ready for use.
Sidecar(s): none.
Table is closed. Reopen with: USE USR_GS_V1
Rebuild/rebind indexes as needed.
. Opened USR_GS_V1 (v64) : Record count 2
...
2 record(s) listed.
. 2
```

**Caveats:**

- PACK closes the table. Reopen it with `USE` before the next command.
- PACK cannot be undone.
- Never PACK the sample tables.

**Proof:** `proofs/user_change_delete_v1.dts` and
`proofs/user_change_delete_v1.console.txt`.
