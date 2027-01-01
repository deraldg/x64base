---
page_id: USER-CORE-01
title: Core commands - change, delete, recall, pack
audience: users who have done Getting started
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-24
runtime_scope: "Windows x64; release v1.4.0-beta (beta 1.e, b82e4015) for the USR_GS_V1 steps; the notes dated 2026-12-12 or later, exact numbers and datetime sections are not part of that proof"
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

### Exact numbers

`?`, `CALC`, `REPLACE`, `MULTIREP`, `SUM`, `AVG`, `MIN` and `MAX` work on the
decimal digits, as you would on paper:

```text
? ROUND(1.005, 2)
? 12345678901234567890 * 3
REPLACE TOTAL WITH ROUND(PRICE * QTY, 2)
SUM PRICE * QTY
```

The first two print `1.01` and `37037036703703703670`. Half rounds away from
zero. Until 2026-12-22 these ran in floating point: the first printed `1`, and
`SUM` showed six digits, so a total of 1234568.896 appeared as `1.23457e+06`.

- **Exact:** `N`, `Y` and `I` fields, numbers you type, and `+`, `-`, `*` and
  `ROUND` over them. `SUM`, `MIN` and `MAX` of these are exact. `AVG` divides the
  exact total once and shows up to six decimals, or more when the total has more.
- **Floating point, 15 digits:** `F`, `B` and `C` fields, memory variables, any
  division, and functions other than `ROUND`.
- **The limit is 38 digits.** A result that needs more is refused with a message,
  and `REPLACE` writes nothing.
- **Dividing by zero is refused** (since 2026-12-24), and so is `MOD(x, 0)`. No
  answer is shown and nothing is written, not even for the other rows of a
  `REPLACE ALL`. It used to answer 0. `SUM`, `AVG` and `FOR` conditions stop too.
  Dividing by a blank gives NULL, which only a field declared `NULL` can store. For
  NULL instead of a refusal, write `A / NULLIF(B, 0)`.

An `N` field that happens to hold eight digits is a number, not a date: 20261231
in an `N(8)` field plus 1 is 20261232. A `D` field plus 1 is still the next day.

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
 *   3 3      ZEKE                 CARA            3.40 F
3 record(s) listed.
 *   3 3      ZEKE                 CARA            3.40 F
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

## Files with fixed places, in and out

Many older systems write files without commas or a header line. Every column
sits at its own places on the line, and blanks fill the rest. DotTalk++ calls
such a file SDF.

Say which places each column has, counted from 1, both ends included. Look
first, then load into an open table (new on 2026-12-31):

```text
IMPORTSQL PREVIEW old/BOOKS.DAT FORMAT SDF (BOOK 1-6, TITLE 7-24, PRICE 25-31)
USE BOOKS
IMPORTSQL FILE old/BOOKS.DAT TO BOOKS FORMAT SDF (BOOK 1-6, TITLE 7-24, PRICE 25-31)
```

- **The whole file loads, or none of it.** A value that does not fit its field
  names its line, and the table stays as it was.
- **Text at a place you did not name refuses the file**, because that is how a
  wrong layout shows itself. To pass over places on purpose, use a dash for the
  name: `(BOOK 1-6, - 7-24, PRICE 25-31)`.
- Blanks after a text are dropped, and blanks before it are kept. Numbers and
  dates lose both. `NULL AS ''` at the end of the command makes an empty cell
  NULL in a field declared `NULL`.
- Places count bytes, so in a UTF-8 file an accented letter takes two or more.

`EXPORT TO <file> SDF` writes such a file from the open table. To read it back
into a table with the same fields, leave the places out:

```text
EXPORT TO out/BOOKS SDF
IMPORTSQL FILE out/BOOKS.sdf TO BOOKS2 FORMAT SDF
```

A memo field has no text in an SDF file, so a table with one needs the places of
its other fields. Files written before 2026-12-31 can hold integer (`I`), double
(`B`) or currency (`Y`) values with digits missing: they were cut to 4 or 8
places. Export those tables again.

## Somebody else's file: a map file

An old program's file has its own names, its own way to write a day, and codes
in place of words. A map file says how each of its columns becomes a field of
your table. It is a small text file you write once (new on 2026-12-31):

```text
# The books of an old DOS program (made up), as it wrote them out.
[FILE]
FORMAT=SDF
PLACES=number 1-6, title 7-24, bought 25-32, price 33-39, kind 40
ENCODING=CP437
DATES=YYYYMMDD
CENTS=PRICE
EMPTY=00000000
ROWS=3

[COLUMNS]
BOOK=number
TITLE=title
BOUGHT=bought
PRICE=price
KIND=kind
SHELF='main'

[CHANGE KIND]
A=adult
C=child

[TOTALS]
PRICE=1018.04
```

Try it first, as often as you like, then load:

```text
USE BOOKS
IMPORTSQL MAP CHECK books.map BOOKS.DAT TO BOOKS
IMPORTSQL MAP LOAD books.map BOOKS.DAT TO BOOKS
```

`MAP CHECK` reads the whole file, shows the first value of every field, and
writes nothing:

```text
  BOOK   <- number  B00001
  BOUGHT <- bought  1999-04-12
  PRICE  <- price   12.99
  KIND   <- kind    adult

MAP CHECK: OK
  Rows that would be imported: 3. Nothing was imported.
```

| In `[FILE]` | Means |
| --- | --- |
| `FORMAT` | `CSV`, `SEMICOLON`, `TAB`, `PIPE`, `SDF`, `JSON`, `NDJSON` or `SQLITE`. Always needed |
| `PLACES` | for `SDF`: the places of each column |
| `TABLE` | for `SQLITE`: which table |
| `HEADER=NO` | the file has no line of names; its columns are called 1, 2, 3 |
| `ENCODING` | `WINDOWS-1252`, `CP437`, `CP850` and others; without it UTF-8 |
| `DATES` | such as `MM/DD/YYYY` or `YYYYMMDD`; without it `YYYY-MM-DD` |
| `CENTURY` | for years of two digits: with `1950`, 50 is 1950 and 49 is 2049 |
| `DECIMAL` | `POINT` or `COMMA`; takes `$1,234.50` or `1.234,50`, and a minus at either end |
| `CENTS` | your fields whose amounts leave the point out: `0001299` is 12.99 |
| `EMPTY` | values that mean there is none, such as `n/a` |
| `NUMBER` | your field that gets 1, 2, 3, when their rows had no key |
| `LEFT OUT` | their columns that you agreed not to bring in |
| `ROWS` | how many rows there must be |

Put a file name with a space in double quotes: `"old books.map"`.
Under `[COLUMNS]`, a value in single quotes is the same text for every row.
Under `[CHANGE <field>]`, a code you do not list stays as it is. An empty cell
is NULL in a field declared `NULL`, and blank elsewhere.

**Nothing is dropped in silence.** A column the map does not name, a day that is
no day, an amount with more decimals than the field, or another number of rows
or another total than you wrote refuses the whole file and says which line. The
first eight wrong lines are named at once, and the others counted. So
ask the customer how many rows there are and for a total they know, and write
both in the map.

### Give a file back by the same map

`EXPORT MAP` writes the file the other program expects, by the map that reads
it (new on 2026-12-31):

```text
USE BOOKS
EXPORT MAP books.map TO BOOKS.DAT
EXPORT MAP books.map TO CHEAP.DAT SELECT * FROM BOOKS WHERE PRICE < 10
```

The first line writes the open table. The second writes the answer to a question,
so the rows can come from more than one table, in the order you ask for. Every
row is read back by the map before it is written. One that would come back
different refuses the export, and no file is left: a title that needs more places
than its column has, a letter the code page lacks, a code with two ways back.

- A column under `LEFT OUT` is written empty.
- The first word under `EMPTY` is written where you have no value.
- `DECIMALS=PRICE 2` writes 12.5 as 12.50.
- `ROWS` and `TOTALS` are for a file that comes in, and are not asked here.
- A file of that name is replaced.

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
