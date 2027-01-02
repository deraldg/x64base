# Writing to x64base Tables over ODBC

```yaml
page_id: USER-ODBC-01
title: ODBC write mode
audience: uses a database client (Excel, .NET, a script) and knows SQL; may not know xBase
status: DEVELOPMENT-RUNTIME-VERIFIED
last_verified: 2026-12-05
runtime_scope: development, Windows x64
```

> Experimental. This page describes the first write release of the x64base
> ODBC driver (AIF-177, steps WM-1 to WM-9). Every behaviour below is checked
> by a probe in the ODBC inspection harness (`tools/odbc_inspect/probes.psd1`,
> 160 probes plus the 4 added for this page); the probe id is given where it
> helps. Nothing here is a promise about a build older than 2026-12-05.

## 1. What it is

The x64base ODBC driver lets an ordinary database client read and write
x64base tables: Excel and Power Query, .NET `System.Data.Odbc`, Python
`pyodbc`, or anything else that speaks ODBC. It is not a second database. A
write goes through the same SQL engine (SQLsel), table buffer, write-ahead
journal, group commit, locks and index maintenance as the same statement typed
in the DotTalk++ CLI. See [SQLsel](sqlsel.md) for the SQL itself.

## 2. Installing it (development only)

There is no installer yet. On the development machine the driver is
registered by hand, 64-bit, under the name **`x64base ODBC (experimental)`**,
with its DLL at `%ProgramData%\x64base\odbc\x64base_odbc.dll`.

- Which one you have: the DLL's Properties > Details shows its version and
  flavor, for example `0.3.1 nolmdb`, and a client sees the same through
  `SQLGetInfo(SQL_DRIVER_VER)` as `00.03.0001 nolmdb`. There are two
  flavors, and either can be installed, or both side by side:
  - `nolmdb` (`x64base_odbc.dll`) keeps indexes in files only and never
    loads LMDB. It reads a table with an LMDB-backed CDX but will not write it.
  - `lmdb` (`x64base_odbc_lmdb.dll`, 0.3.0 on) has LMDB built in and keeps
    LMDB-backed CDX indexes current (section 8). Register it under its own
    name, for example **`x64base ODBC lmdb (experimental)`**, with its DLL
    at `%ProgramData%\x64base\odbc\x64base_odbc_lmdb.dll`; it needs no
    `lmdb.dll`.
  Builds before 0.2.0 said `00.01.0000`.
- To update it, build the driver (`ctest --test-dir build -C Release -R
  odbc_driver_build_and_test` builds it into `build\odbc-check`), close every
  program that has it loaded (Excel holds it), and copy the new
  `x64base_odbc.dll` over the old one **from an elevated shell**: the folder
  belongs to Administrators.
- The driver is 64-bit. A 32-bit program cannot load it (`IM003`, system error
  193). On the development machine the default `pwsh` is the 32-bit one; use
  `%ProgramFiles%\PowerShell\7\pwsh.exe`.
- A development build can be registered beside the installed one, under its
  own name, without touching it. Remove that name when you are done: it stays at
  the version it was built from. On the development machine `x64base ODBC (dev)`
  was one, left at 0.3.8 and retired 2026-12-30.

### Linux (unixODBC, since 0.3.8)

The same driver builds on Linux for unixODBC 2.3.12: in `bindings/odbc`,
`cmake --preset odbc-linux && cmake --build --preset odbc-linux` gives
`build/odbc-linux/libx64base_odbc.so` (`odbc-linux-lmdb` builds the lmdb
flavor and needs vcpkg). Register it in `odbcinst.ini`
(`[x64base ODBC]` with `Driver=/path/to/libx64base_odbc.so`) and connect as
in section 3. Linux has no ANSI code page: table names and messages are
Windows-1252 there. C fields are read by the table's code page on every system
(section 5, Unicode text).

## 3. Connecting

```text
DRIVER={x64base ODBC (experimental)};DATABASE=D:\code\ccode\dottalkpp\data\DBF;ACCESS=READWRITE;
```

| Key | Meaning |
| --- | --- |
| `DRIVER` | the registered name above |
| `DATABASE` (or `DBQ`) | the folder that holds the tables |
| `ACCESS` | `READONLY` (the default) or `READWRITE`. Anything else, or the key twice, is refused, as is any other key. |
| `READONLY` | 0.3.12 and later. `1`, `TRUE`, `YES` or `ON` makes the connection read-only, over any `ACCESS`. `0`, `FALSE`, `NO` or `OFF` changes nothing. DBeaver adds it for a connection marked read-only; up to 0.3.11 such a connection was refused. |

**A connection is read-only unless it says `ACCESS=READWRITE`.** On a
read-only connection INSERT, UPDATE and DELETE are refused `25006`
(`write.readonly-default`). `SQL_ATTR_ACCESS_MODE` can always make a
connection read-only, but can make it read-write only if the connection
string allowed it (otherwise `01S02`).

### A named data source (DSN)

LibreOffice Base connects only by DSN name, and Access can use one too. A DSN
holds the same keys: `DATABASE`, and optionally `ACCESS`. A per-user DSN needs
no administrator; its `Driver` value is the DLL's full path:

```powershell
$k = 'HKCU:\Software\ODBC\ODBC.INI\x64dev'
if (-not (Test-Path $k)) { New-Item $k | Out-Null }
Set-ItemProperty $k -Name Driver -Value 'C:\ProgramData\x64base\odbc\x64base_odbc.dll'
Set-ItemProperty $k -Name DATABASE -Value 'D:\code\ccode\dottalkpp\data\DBF'
Set-ItemProperty $k -Name ACCESS -Value 'READWRITE'
Set-ItemProperty 'HKCU:\Software\ODBC\ODBC.INI\ODBC Data Sources' -Name x64dev -Value 'x64base ODBC (experimental)'
```

**Trap: never `New-Item -Force` the `ODBC Data Sources` key.** It recreates
the key and drops every other DSN listed in it (measured 2026-12-05: it hid the
Office DSNs; restored by hand). Add a value to the key that is there.

**Trap: a DSN whose driver name is not registered connects but does not
list.** The connection works by name (`DSN=x64dev`), but Windows' listing, the
one LibreOffice's Browse button and `Get-OdbcDsn` use, leaves it out. Register
the driver name (section 2), or type the name. `Get-OdbcDsn` still warns
"Registry is corrupt" for an x64base DSN: the driver has no setup dialog
(`ConfigDSN`) yet.

**If LibreOffice says "Data source name not found" (IM002) after you set up
the DSN,** close every LibreOffice window, including the Quickstarter, and
open the `.odb` again. Measured 2026-12-05: a LibreOffice running while the
DSN and driver name were being registered kept reporting IM002; a LibreOffice
started later opened the same document and connected. Which step cleared it
was not pinned down.

`DSN=` in a connection string reads the DSN's keys; `ACCESS` in the connection
string wins over the DSN's, and `DATABASE` may come from one or the other, not
both. `SQLConnect` takes a DSN name. Empty `UID` and `PWD` are accepted (clients
send them); a non-empty one is refused, never ignored.

### Clients measured (WM-11, 2026-12-05; DBeaver Enterprise and SQL Server 2026-12-07; Power BI 2026-12-30)

| Client | How it connects | What works | Limits |
| --- | --- | --- | --- |
| .NET `System.Data.Odbc` | `DRIVER=` or `DSN=` | queries, parameters (DateTime, decimal, byte[], long text), transactions, `OdbcCommandBuilder` on a keyed table | isolation other than ReadCommitted is `HYC00`; a table with no PRIMARY key has no key for CommandBuilder |
| Access (linked tables, 64-bit) | `ODBC;DSN=x64dev;` | link, edit, add (key minted), delete, dates, memos, pass-through SQL, rollback | a table with no PRIMARY key links read-only until Access is told a unique column (a pseudo-index) |
| LibreOffice Base | ODBC, DSN `x64dev` | connect, list tables, read, UPDATE, INSERT (key minted) | measured headless, and in the Base table view: edit a cell, add a row (ID shown as AutoField, minted on save) |
| DBeaver Community | none | | no ODBC in the Community edition (paid editions, or a commercial JDBC-ODBC bridge); recorded as a gap |
| DBeaver Enterprise 26.3.0 | its own JDBC-ODBC bridge, User DSN `x64base_cascade` written to the registry (section 3, "A named data source"; there is no ConfigDSN, so `Add-OdbcDsn` fails with installer error 6) | nolmdb: lists all 60 tables of the sample folder with their indexes, COUNT(*) per table, GL_Journal debit and credit totals 14,794.75 each. lmdb (DSN `x64base_cascade_lmdb`): lists all 60 tables with their indexes (PRIMARY on `t_primary.ID`, Index Type "Other"); counts and totals not re-run | needs `SQLFetchScroll`, added after 0.3.3 (candidate 0.3.4): the bridge reads every row with it, and 0.3.3 fails IM001 "Driver does not support this function" on every row read. Leave the user name and password empty: non-empty credentials are refused. Up to 0.3.11, a connection marked read-only does not connect (section 3, `READONLY`) |
| Power BI Desktop 2.161 (Store, 64-bit) | Get Data, ODBC, DSN `x64base_cascade_lmdb`. For credentials choose "Default or Custom" and leave it blank; the "Database" tab insists on a user name | lists all 60 tables of the sample folder and previews rows: `CASCADE_Purchase_Orders` (6 rows, 0.3.15), `CASCADE_Inventory_Movements` (16 rows, 0.3.16). Load works: `CASCADE_PO_Lines` (12 rows, 8 columns, 0.3.16), every value equal to the table. Seen by Derald Grimwood, 2026-12-30. A report project over 26 tables (`docs/demos/power_bi_cascade`) refreshed the same day, and its ten totals equal the sample's saved report tables | Columns take the type the table declares. In the Cascade sample every number is N(20), too wide for a whole-number type, so IDs show as decimal; dates are C(10) text, so they show as text. Change the type in Power Query. An N field of up to 18 digits with no decimals is reported as a whole number, and a D field as a date |
| SQL Server 2022 | linked server `CASCADE_X64` over MSDASQL, in process, DSN-less provider string (see "SQL Server linked server" below) | OPENQUERY counts on all 43 Cascade tables, joins and aggregates; with 0.3.3: four-part counts, TOP 3, a four-part join and WHERE | `sp_columns_ex` returns no rows (an MSDASQL limit, below); out of process (`AllowInProcess` 0) fails "Access denied" (7399/7301) and OPENQUERY 7350 |

Scripts: `tools\odbc_inspect\clients\` (see the README there).

Every ODBC function, info answer and client status, derived from evidence: [ODBC capability matrix](odbc-capability-matrix.md).

### SQL Server linked server (2026-12-07)

SQL Server 2022 reaches the driver through MSDASQL, the OLE DB provider for
ODBC. It must run in process: set `AllowInProcess` to 1 for MSDASQL, or schema
calls fail "Access denied" (7399/7301) and OPENQUERY fails 7350. A DSN-less
linked server, read-only:

```sql
EXEC master.dbo.sp_addlinkedserver @server=N'CASCADE_X64', @srvproduct=N'x64base', @provider=N'MSDASQL',
  @provstr=N'DRIVER={x64base ODBC (experimental)};DATABASE=C:\ProgramData\x64base\odbc\sample;ACCESS=READONLY;';
EXEC master.dbo.sp_addlinkedsrvlogin @rmtsrvname=N'CASCADE_X64', @useself=N'False', @locallogin=NULL;
SELECT * FROM OPENQUERY(CASCADE_X64, 'SELECT COUNT(*) AS c FROM CASCADE_Items');
SELECT COUNT(*) FROM CASCADE_X64...CASCADE_Items;   -- four-part names need driver 0.3.3 or later
```

Before 0.3.3 every four-part name failed 7356 ("inconsistent metadata ...
DBCOLUMNFLAGS_ISNULLABLE"). Since 0.3.3 every table field reports
SQL_NULLABLE, identically in SQLColumns, SQLDescribeCol and SQLColAttribute
[`catalog.nullability-*`].

Row queries over four-part names need 0.3.3 too: SQL Server writes them as
`SELECT Tbl1002.Journal_ID Col1005, ... FROM CASCADE_GL_Journal Tbl1002`, a
column alias without `AS`, which SQLSEL accepts since 0.3.3
[`select.alias-no-as-*`].

**`sp_columns_ex` returns no rows over MSDASQL**, for this driver and any
other ODBC driver: it keeps only types whose BEST_MATCH is 1, and MSDASQL
leaves BEST_MATCH empty. To see a table's columns and types, ask SQL Server to
describe a query instead:

```sql
EXEC sp_describe_first_result_set N'SELECT * FROM OPENQUERY(CASCADE_X64, ''SELECT * FROM CASCADE_GL_Journal'')';
```

**Point `DATABASE` inside the CLI's data tree** (for example
`dottalkpp\data\DBF`) when the CLI uses the same tables. A commit records its
decision in a `sys` folder: the driver uses the nearest `sys` above `DATABASE`
that already holds engine tables, and the CLI uses its own. With both under one
data root they share one, and each can finish the other's interrupted commit.
A folder outside any data root gets its own `DATABASE\sys` on the first commit.

## 4. What you can write

- `INSERT INTO t (a, b) VALUES (...)`, several rows in one VALUES list.
- `UPDATE t SET ... WHERE ...` and `DELETE FROM t WHERE ...`. **A WHERE clause
  is required**: without one the statement is refused `0A000`
  (`write.no-where`). Write `WHERE 1 = 1` if you mean every row.
- Parameter markers (`?`) with `SQLBindParameter` work for writes as for reads.
- `SQLRowCount` after a write is the exact number of rows it inserted, updated
  or deleted. 0 means none matched (`write.rowcount-zero`).
- One statement per call. A second statement after `;` is refused `0A000`.

**Only x64 tables are writable.** A dBASE, FoxPro or VFP table is refused
`0A000` "is not an x64 table; dBASE, FoxPro and VFP tables are read-only over
ODBC" (`write.foreign-format-*`). Those programs do not see x64base locks and
x64base cannot maintain their index files, so a write could corrupt them.
Reading them is unaffected.

**Memo columns.** A text memo on an x64 table is written like any other
column: INSERT, UPDATE, literals or parameters, a value of any length bound in
one buffer (`write.memo`, `write.memo-long-param`). Every write stores a NEW
memo object and points the row at it; the old object is kept, so a rollback
or a failed commit never loses a memo. A binary memo is written from a binary
parameter (`SQL_C_BINARY`), never from SQL text; the bytes are stored exactly,
NULs included (`write.memo-binary-param`). A binary parameter anywhere else (a
text column, a WHERE clause) is refused before anything runs. A long value can
be sent in pieces: bind it with `SQL_LEN_DATA_AT_EXEC`, answer `SQL_NEED_DATA`
with `SQLParamData` and `SQLPutData` (`write.memo-dae-binary`,
`write.memo-dae-text`). Refused `0A000`: a memo that holds an engine container
(a MiniDB or a workspace snapshot), and a value that is one; those stay
readable, and you change them in the CLI. Deleting a row that has a memo is
allowed.

## 5. Values

Measured through the driver (probe ids in brackets):

| You send | Into | Result |
| --- | --- | --- |
| `NULL` | a field declared NULL | stored NULL [`write.null-nullable`] |
| `NULL` | a field not declared NULL | refused `23000` [`write.null-not-nullable`] |
| `''` | character | stored blank (spaces), not NULL [`write.empty-string-c`] |
| `''` | number | refused `22018` [`write.empty-numeric`] |
| Unicode text (`SQL_C_WCHAR`) with accented or other non-ASCII characters (0.3.8) | memo | stored as UTF-8, reads back unchanged [`write.memo-wchar-nonascii`] |
| the same | character | stored in the table's code page, reads back as the same characters [`write.char-wchar-nonascii`]. The page is the table's `.cpg` file if it has one (`CODEPAGE TO`), else the one its header names, else Windows-1252; until driver 0.3.9 it was the machine's ANSI code page. A character that code page cannot hold is refused `22018`, nothing written, never stored as `?` [`write.char-wchar-unencodable`] |
| text wider than the field | character | refused `22001`, never cut [`write.overwide`] |
| a number too large | number | refused `22003` [`write.overflow`] |
| more decimals than the field holds | number | rounded half away from zero, as the CLI does (1.257 into N(12,2) stores 1.26); the statement returns `SQL_SUCCESS_WITH_INFO`, warning `01S07` naming the column [`write.decimals-over`]. Exactly the field's decimals is plain `SQL_SUCCESS` [`write.decimals-exact`, `write.decimals-exact-insert`]. Driver 0.3.4 and earlier refused it `22003`. The CLI's SQLSEL rounds the same way but prints no warning unless `SET VERBOSE` is ON (default OFF), so scripts see the same output as before; with it ON the 01S07 note prints once per rounded column (Derald ruling 2026-12-09) |
| `'2024-01-15'` (ISO) | date | stored [`write.iso-date`]. `'01/15/2024'` (always month first) is the other accepted form, the same SQL rule as in the CLI |
| `''` | date | refused `22007`, literal or parameter [`write.empty-date`, `write.empty-date-param`] |
| `'2024-01-15T23:30:00-08:00'` | datetime (T) | stored, converted to UTC [`write.iso-datetime`] |
| a timestamp parameter at midnight (.NET `DateTime`) | date | stored [`wm11.timestamp-into-date`] |
| a timestamp parameter with a time of day | date | refused `22007`, never cut [`wm11.timestamp-time-into-date`] |
| a timestamp parameter | datetime (T) | stored, read as UTC [`wm11.timestamp-into-t`] |
| a literal with fractional seconds, `'2024-01-15 12:00:00.250'` | datetime (T) | stored to the millisecond; finer digits round to the nearest one with warning `01S07` (since 2026-12-22) |
| a timestamp parameter with fractional seconds | datetime (T) | stored to the millisecond [`wm11.timestamp-fraction`]; finer digits round to the nearest one with warning `01S07` [`wm11.timestamp-fraction-rounds`] (since 2026-12-22; driver 0.3.8 and earlier refused it `22008`) |

**A row's PRIMARY key is minted when the row is created**, as APPEND does, so an
INSERT leaves it out [`wm11.insert-mints-key`]; naming it is refused `23000`. The
CLI's `SQLSEL INSERT` does the same.

**The number comes from a counter in the table (0.3.14 and later).** This is for
x64 tables with a one-field PRIMARY key. The first new row starts the counter at
the highest value plus one, and a number that was handed out does not come back,
even after `PACK`. Up to 0.3.13 every new row got the highest value plus one, so a
removed last row's number was used again.

**Trap: an older program refuses a table that uses the counter.** Driver 0.3.13 and
earlier answers `HY000` "Native table open failed", and an older CLI says "x64
table_flags contain unknown bits". An INSERT starts the counter; reading, UPDATE
and DELETE do not. Update every program that opens the table before you add rows.

**A field is no longer numbered because it is named `SID` (0.3.16 and later).** An
INSERT that leaves out an undeclared `SID` stores a blank. To keep the numbers,
declare it in the CLI: `SET UNIQUE FIELD SID PRIMARY`.

**A foreign key declared HARD is checked (0.3.16 and later).** An INSERT or UPDATE
that names no parent row is refused `23000`, and so is a DELETE of a parent row that
still has children. `FKEY LIST` in the CLI shows a database's foreign keys. Driver
0.3.15 and earlier checks none.

**A new row is completed before it is stored (0.3.10 and later).** A field left
out gets its DEFAULT, and an INSERT that leaves a REQUIRED field empty is refused
`23000`; the transaction stays open. Driver 0.3.9 and earlier stores such a field
blank.

**A repeated key is refused (0.3.11 and later).** An INSERT or UPDATE that would
repeat a UNIQUE or PRIMARY key, of one field or several, is refused `23000`, as
in the CLI. The message names the key and the record that holds the value.

- With autocommit on, only that statement is undone. In a transaction the repeat
  is found at the COMMIT, which fails with `23000` and rolls the whole
  transaction back.
- A row with NULL in any field of a UNIQUE key may repeat. A blank is a value and
  may not.
- The first write to a big table takes longer, because the driver reads the table
  once to learn its keys: 2 to 4 seconds for 1 million rows, then about 1 to 3 ms
  per write (Linux, a two-field key).

**Trap: driver 0.3.10 and earlier stores the repeat.** Update the driver of every
program that writes. In the CLI, `VALIDATE UNIQUE KEY ALL` lists repeats already in
the open table.

**Integer N fields are typed by width** (owner ruling 2026-12-05): N(1..4,0)
SMALLINT, N(5..9,0) INTEGER, N(10..18,0) BIGINT, wider or with decimals DECIMAL
[`wm11.n-integer`, `wm11.n-smallint`]. Access links a BIGINT as Text(255).

**Money is exact (0.3.10 and later).** The driver
works out `+`, `-`, `*`, `ROUND`, `CAST AS DECIMAL`, `SUM` and comparisons on the
decimal digits, by the same rules as the CLI ("Money is exact" in the
[SQLsel manual](sqlsel.md)). Driver 0.3.9 and earlier uses floating point, where
`PRICE * 3 = 0.3` misses a price of 0.10. To keep every digit in your program:

- **Reading:** ask for text (`SQL_C_CHAR`, `SQL_C_WCHAR`) or `SQL_C_NUMERIC`,
  not `SQL_C_DOUBLE`. A DECIMAL column is text by default. A `SQL_C_NUMERIC`
  value carries up to 38 digits and says how many of them are decimals in
  `scale`: read it, do not assume it.
- **Sending:** bind text or `SQL_C_NUMERIC` as `SQL_DECIMAL`. A double is taken
  at its shortest decimal form, so 0.1 arrives as 0.1, but a sum your program
  made in floating point arrives with its error in it.
- To choose the scale yourself, set `SQL_DESC_TYPE`, `SQL_DESC_PRECISION`,
  `SQL_DESC_SCALE` and `SQL_DESC_DATA_PTR` with `SQLSetDescField`, or read with
  `SQL_ARD_TYPE`. Decimals past that scale are cut with warning `01S07`; a value
  that does not fit the precision is refused `22003`.
- An exact answer that needs more than 38 digits is refused `42000`.

**A calculation with no answer is an error (0.3.12 and later).** Dividing by 0 and
`MOD(x, 0)` fail with `22012`, and `CAST` of a text that is no number to a number
type with `22018`. Nothing is written. Up to 0.3.11 they answered 0. Dividing by a
blank and `CAST` of a blank give NULL, and `A / NULLIF(B, 0)` gives NULL where B
is 0.

**A double-quoted column name is the column (0.3.13 and later).** `WHERE "SAL" > 250`
tests the column SAL. A double-quoted word that is no column is text beside a
column (`MAJOR = "CSCI"`), and is refused `42S22` where only constants stand
beside it. Write text in single quotes. **Up to 0.3.12, `"SAL"` was the text SAL,
and that condition was true for every row: an `UPDATE` or `DELETE` changed the
whole table.** With those versions, do not quote column names. On Linux, 0.3.13 did
the same when the table's file name was not upper case; 0.3.14 fixes that.

Text loses trailing spaces when read back (`'abc '` reads as `'abc'`): the
fixed-width DBF rule.

**Blank dates.** Reading a blank date over ODBC is refused `22007` "Blank
date/logical is not NULL" (owner ruling D1: the driver does not guess whether
a blank means NULL), and writing `''` into a date column is refused `22007` the
same way (owner ruling 2026-12-05). Use NULL for "no date" in a field declared
NULL. Omitting the column writes NULL in a field declared NULL and a blank date
otherwise [`write.empty-date-omitted`]; a blank date written that way, or by the
CLI, is still unreadable over ODBC until it is filled in.

**Datetime columns.** A T column reads as `SQL_TYPE_TIMESTAMP` with 3 decimals
of a second, always UTC [`type.datetime-struct`, `dotnet.datetime`]. As text it is
`2024-01-15 12:00:00.250`; a value on a whole second shows no fraction
[`type.datetime-as-text`, `type.datetime-whole-second-text`]. Read as a date it
gives the date, with warning `01S07` when a time of day is left out. A blank T is
refused `22007`, as a blank date is [`type.datetime-blank-default`]. A comparison
is exact: `STAMP = ?` with `12:00:00.250` finds only that millisecond
[`wm11.timestamp-where`]. Some clients cut finer digits themselves before the
driver sees them, so nothing is rounded or warned: Python's pyodbc does.

**Trap: driver 0.3.8 and earlier cannot read a datetime column.** They can write
one, but selecting it is refused `0A000`. Driver 0.3.9 and later read it.

**Trap: an index on a datetime field built before 2026-12-22 is refused.** Rebuild
it once: `BUILDLMDB` for an x64 table, `REINDEX` for an `.inx` file. Update
DotTalk++ and the lmdb driver at the same time, because driver 0.3.8 and earlier
refuses a table whose datetime index has been rebuilt.

**BLOB columns (0.3.9).** An x64 BLOB (W) column reads as `SQL_LONGVARBINARY`, its
exact bytes [`type.wblob-hex`]. Write it from a `SQL_C_BINARY` parameter
[`write.wblob-param`] or an `X'...'` literal [`write.wblob-hex`]. Text into it is
refused `0A000` [`write.wblob-text`], and so is comparing it
[`type.wblob-compare`].

**Field rules come from the table's own database.** A field has a value rule
only when its database binds one: `<db>/schemas/tables/<TABLE>.rules` naming a
rule in `<db>/schemas/rules.meta`, or the `SYSRULE`/`SYSRULEBIND` tables after
`RULE IMPORT`. The CLI and ODBC enforce the same rules, and a violation over
ODBC is `23000`. `RULE STATUS` and `RULE SHOW` in the CLI list what applies.
A field's DEFAULT is reported by `SQLColumns` in `COLUMN_DEF` (0.3.11 and
later).
Until AIF-184 P5 (engine, 2026-12-09) the engine also applied hidden rules by
field NAME to every table (`STATUS` A/I/S, `STATE` two letters, `PRICE`,
`AMOUNT`, `BALANCE` at least 0, `GPA` 0 to 4, `AGE` and `DRIVER_AGE` at least
16); a driver built before that change still does.

## 6. Transactions

**Autocommit (the default).** Each statement is its own transaction: it is
committed, or nothing of it lands.

**Manual commit.** Turn autocommit off (`SQL_ATTR_AUTOCOMMIT` =
`SQL_AUTOCOMMIT_OFF`, or `OdbcTransaction` in .NET). The first write starts a
transaction; end it with `SQLEndTran` (COMMIT or ROLLBACK). Turning autocommit
back on with a transaction open commits it.

- Writing `BEGIN`, `COMMIT` or `ROLLBACK` as SQL text is refused `0A000`
  "use SQLEndTran or SQL_ATTR_AUTOCOMMIT".
- A transaction may span several tables. They commit together: one decision,
  all or none.
- **A SELECT inside your transaction sees your own uncommitted rows.** Other
  connections never do.
- **A failed statement does not end the transaction.** A refused INSERT (a
  bad value, a NULL where none is allowed) is undone by itself and the rest of
  the transaction stays open.
- **A failed commit, or a lock conflict, rolls the whole transaction back** and
  says so. `40001` means "someone else had the table; retry the transaction".
  `HY000` means something else stopped it.
- `SQLDisconnect` with a transaction open is refused `25000`; end the
  transaction first.
- A program that ends with a transaction open leaves it undone. Its lock files
  stay until the next program on that computer writes to the table. For a table
  on a network share, end the transaction before the program ends: another
  computer cannot clear those locks (below).
- Lock files left by driver 0.3.16 and earlier, or by DotTalk++ built before
  2027-01-01, have one more limit. Rarely, Windows or Linux gives the ended
  program's process number to another program. The lock files then look held,
  and a write is refused ("held by process N") while that other program runs.
  Newer builds also record when the program started and are not misled. If
  process N has
  nothing to do with x64base, close every program that uses the table, then
  delete the files `<table>.dbf.lock*` and `<table>.dbf.tbj.lock` beside it.
- On Linux, a program in one container cannot tell whether a program in another
  container, or outside it, is still running. So it respects that program's lock
  files. If such a program crashes, its locks stay until the computer restarts.
  To clear them sooner, close every program that uses the table, in every
  container, then delete the same files. This also applies to a restarted
  container and to a WSL distribution that was terminated. Some containers
  (systemd-nspawn) hide when the computer last started; their locks stay after a
  restart too, and you clear them the same way.
- Isolation is READ COMMITTED. `SQL_TXN_READ_UNCOMMITTED` is raised to it
  (`01S02`); REPEATABLE READ and SERIALIZABLE are `HYC00`.

**`01000` on a commit means it DID commit.** If the commit's decision was
recorded but a table or index could not be finished, you get
`SQL_SUCCESS_WITH_INFO` with `01000`. The data is committed; the engine
finishes it the next time the table is opened.

## 7. Other users at the same time

- Two writers on the same table may work at the same time (record-level
  write locks, the default since 2026-12-19): each UPDATE or DELETE locks only
  the rows it stages, and an edit of a row another writer holds is refused
  `HYT00` (that statement only; the transaction stays open). A transaction
  that would hold 100 or more row locks on one table takes the whole table
  instead (lock escalation, `SET LOCKESCALATE` in the CLI, env
  `DOTTALK_ROW_LOCK_ESCALATE` for the server); while it does, other writers on
  that table are refused `40001`. Details and measurements: the SQLsel user
  manual, section 9a. `DOTTALK_ROW_WRITE_LOCKS=0` restores the older rule: the
  second writer is refused `40001` while the first holds the table.
- **Use 0.3.15 or later when two programs write to one table.** From 0.3.9 to
  0.3.14, an UPDATE or DELETE could undo a change that another program saved at
  the same moment, and a CNX index could lose the other program's entries. Both
  programs were told that they had succeeded. Update every program that writes to
  the table; if it has a CNX index, run `REBUILD` on it once in DotTalk++.
- A reader can read a table that a writer is still staging (it sees the
  committed rows only). Once the writer starts its commit, a reader is
  refused `40001` for that moment rather than shown half a commit.
- The CLI sees an ODBC commit from its next statement, and the driver sees a
  CLI commit the same way.
- A table on a network share (a UNC path, or a drive Windows reports as
  remote) is read and written like a local one (since WM-12). Every lock file
  records the host that wrote it, by name and by a host id derived from the
  machine's own identity. A lock whose owner process has died is cleared
  automatically only on the host that wrote it; from any other machine it is
  presumed alive and refused `40001`, with the message naming the host
  ("held from host NAME"). If that machine crashed and will not come back,
  delete the `.lock` file beside the table by hand, after making sure nothing
  on that machine still has the table open. WSL counts as its own host, even
  though it reports the same host name as Windows.

## 8. Indexes

- `SQLStatistics` tells a client which keys a table has: the PRIMARY key, as an
  index named `PRIMARY`, and from 0.3.12 each UNIQUE key by its own name, one row
  per field in key order. Index tags (CDX, CNX, INX) are not listed.
- A table's **CNX** index is kept current by every ODBC write, every tag at
  once, when the CNX is where the engine looks for it: beside the table, in an
  `indexes` folder beside it, or under the data root's `indexes` folder. A CNX
  anywhere else is not maintained.
- A CNX that cannot be opened stops the write (`HY000`), so a write never
  leaves an index silently wrong.
- **A table indexed with an LMDB-backed CDX** (built in the CLI with
  `BUILDLMDB`) is written only by the **lmdb flavor**, which keeps every tag
  current inside the commit; the CLI's `SEEK` and `SET ORDER` see each row
  as soon as the write is committed. The `nolmdb` flavor reads it and refuses
  writes `0A000` "... this driver is the nolmdb flavor, and the lmdb flavor
  (x64base_odbc_lmdb.dll) writes it". (Measured: the CLI does not notice rows
  written past its LMDB index, so a write that skipped it would leave its SEEK
  wrong with no message.)
- An LMDB index built before 0.3.1 that has a tag on a numeric field is
  refused ("built before numeric keys were stored in numeric order ... run
  BUILDLMDB") by the CLI and by the lmdb flavor: it ordered numbers as text. Run
  `BUILDLMDB AUTO` on the table once.
- In the lmdb flavor, a missing LMDB index (the `.cdx` is there but its
  `lmdb\<table>.cdx.d` folder is not) stops the write `HY000` and says to
  run `BUILDLMDB`.
- On a network share a table with an LMDB-backed CDX is read-only in both
  flavors (`0A000`): LMDB is not used over a share.

## 9. Crashes and recovery

If a program dies in the middle of a commit:

- **before the decision**: nothing happened. The next opener sees the table as
  it was (`crash.before-decision`).
- **after the decision**: the transaction happened. The next **read-write**
  connection (or CLI `USE`) finishes it before it reads anything
  (`crash.after-decision-recovers`, `crash.mid-apply`). A **read-only**
  connection refuses that table with `HY000` "has a committed transaction not
  yet applied; open it once read-write or in the CLI to recover" rather than
  show you the old rows (`crash.after-decision-readonly`).
- An index the recovery could not maintain is marked, and rebuilt by whoever
  opens it next. The CLI prints `USE: <table>.cnx marked for rebuild`.
- An **LMDB** index the recovery could not maintain is marked needs-rebuild
  and is not rebuilt by itself: the driver refuses writes to that table
  (`HY000` "... needs a rebuild ... run BUILDLMDB") and the CLI refuses the
  index at `SET ORDER`. Open the table in the CLI and run `BUILDLMDB`; that
  rebuilds the index and clears the mark.
- Locks left by the dead program do not block the next writer
  (`crash.stale-lock-reclaimed`).
- A row that another program changed after the crash keeps that change (0.3.17 and
  later). The rest of the transaction is finished, and the journal is set aside
  beside the table as `<table>.dbf.tbj.conflict`.

**Trap: an older program cannot finish a newer journal.** Driver 0.3.16 and earlier
refuses a journal written by 0.3.17 and keeps the file. Open the table once
read-write with 0.3.17 or a current CLI. Update every program that writes to the
table.

## 10. Not supported

Positioned updates (`SQLSetPos`, `WHERE CURRENT OF`), parameter arrays,
`CREATE` / `DROP` / `ALTER`, `INSERT ... SELECT`, a last-inserted-id,
binary memo writes from SQL text, writes to non-x64 tables, writes to LMDB-indexed tables in the nolmdb flavor or on a network share, and non-ASCII
characters in the SQL text itself (send them as parameters). Each is refused with a message, never ignored.

## 11. Where the evidence is

- Design and the record of every step:
  `docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` (s15.1).
- Driver contract: `docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`,
  section "Write mode".
- Run the probes yourself:
  `pwsh -File tools\odbc_inspect\Invoke-OdbcInspection.ps1` (64-bit pwsh);
  a dated report lands in `tools\odbc_inspect\reports\`.
