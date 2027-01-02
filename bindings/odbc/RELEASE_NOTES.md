# x64base ODBC driver: release notes

Experimental. No installer; see `docs/manuals/user/odbc.md`, section 2.

## 0.3.17 -- locks and crash recovery are safer

One version number and the same source for Windows and Linux. The Linux
requirements are those of 0.3.8 (below). No index needs a rebuild when you come
from 0.3.9 or later; from 0.3.8 or earlier, read the 0.3.9 notes first.

- **Update every program that writes to a shared table.** When a program ends in
  the middle of a commit, it leaves a journal file beside the table, and the next
  program finishes the work. Driver 0.3.16 and earlier cannot finish the new
  journal. It refuses it and keeps the file, so that a newer program can.
- **Fixed: an UPDATE or DELETE that used the value of a memo field worked with the
  memo's internal number instead of its text** (0.3.16 and earlier). `SET NOTES =
  NOTES + ' more'` lost the text, and `WHERE NOTES = '1'` could change or delete a
  row that you did not mean. Reading memos was right. Rows that such a statement
  changed earlier are not repaired. An UPDATE or DELETE that needs a memo it cannot
  read is now refused and changes nothing. Guards: odbc_memo_write and the
  `write.memo-*` probes.
- **Fixed: on Windows, a program that ended without closing its connection
  crashed as it exited** (access violation in the driver, 0.3.16 and earlier).
  Saved changes stay and an open transaction is undone, as before. The lock
  files of that open transaction now stay until the next program on the same
  computer writes to the table; see the user guide, section 7, for a table on a
  network share. Guard: odbc_driver_manager_connection.
- **Fixed: a leftover lock file could look held because its process number had
  been given to another program.** A lock now also records when its program
  started. Files written by 0.3.16 and earlier do not have this, so they keep the
  old rule until they are cleared. Old and new versions can share a table.
  Guard: dottalkpp_lock_protocol_test, G14.
- **Fixed: on Linux, two containers could both write to one table.** A program in
  one container could not see that the owner of a lock in another was running, and
  took the lock. It now respects it. A lock left by a crashed container stays until
  the computer restarts or you delete it; see the user guide, section 7.
  Guard: dottalkpp_lock_protocol_test, G14.
- **Fixed: a write could be refused `HY000` "owner unreadable" although nothing was
  locked any more.** It happened when another program released its lock at the moment
  the driver looked at it. Guard: dottalkpp_lock_protocol_test, G3b.
- **Fixed: after a crash in the middle of a commit, new rows could be stored
  twice.** Recovery now adds each new row once.
- **Fixed: crash recovery could undo another program's change.** A row that
  another program changed after the crash now keeps that change, and the journal
  is set aside as `<table>.dbf.tbj.conflict`.
- **Fixed: after a crash in the middle of a commit, a key number could be given
  twice** to a program that already had the table open.
- **Fixed: a write that the disk refused could still reach the table later.** It is
  now thrown away.
- **Fixed: a date compared with a date and time kept the wrong rows.** `D <=
  '2024-12-31 23:59:59'` compared the two as text. The date now counts as midnight
  of its day.
- **Faster:** `WHERE RECNO() = n` reads one row instead of the whole table, and a
  transaction that adds many rows no longer gets slower with every row.
- **New in each download: the license.** `LICENSE` is x64base's own. The lmdb flavor
  also has `licenses/lmdb.txt`, the license of LMDB.

## 0.3.16 -- foreign keys are checked

One version number and the same source for Windows and Linux. The Linux
requirements are those of 0.3.8 (below). No index needs a rebuild when you come
from 0.3.9 or later; from 0.3.8 or earlier, read the 0.3.9 notes first.

- **New: a foreign key declared HARD is checked on every write** (DQ-0279). An
  `INSERT` or `UPDATE` that names no parent row is refused `23000`, and so is a
  `DELETE` of a parent row that still has children. Only the foreign keys kept in
  the table's own database are checked (`FKEY LIST` in DotTalk++ shows them).
  `CASCADE` and `SET NULL` are not carried out yet: they refuse the delete.
- **Changed: a field is no longer numbered because it is named `SID`.** An
  `INSERT` that leaves an undeclared `SID` out now stores a blank. To keep
  the numbers, declare it in DotTalk++: `SET UNIQUE FIELD SID PRIMARY`.
- **Changed: a new row whose number does not fit its key field is refused,
  `23000`.** The number was cut to fit, so a one-digit key held 1 again after 9.
- **Fixed in the lmdb flavor: a repeated key could be stored after the key index
  lost its data file.** The driver now notices that the index is incomplete and
  builds it again.
- **Update every program that writes to a shared table.** Driver 0.3.15 and
  earlier checks no foreign key.

## 0.3.15 -- two programs that write at once keep both changes

Windows and Linux together, one version number and the same features. The
Linux requirements are those of 0.3.8 (below). No index needs a rebuild when you
come from 0.3.9 or later; from 0.3.8 or earlier, read the 0.3.9 notes first.

- **Fixed: `UPDATE` and `DELETE` could undo another program's change** (OI-101).
  From 0.3.9 to 0.3.14, a statement read its rows, locked them, and wrote what it
  had read. A change saved by another program in between was lost, and both
  programs were told that they had succeeded. The driver now reads each row again
  once it holds the lock, checks the `WHERE` again and works out the new value
  again. A row that no longer matches is left alone and is not counted.
- **Fixed: a CNX index could lose another program's entries** (OI-102). When two
  transactions overlapped, the second `COMMIT` saved its own copy of the whole
  index. The row stayed in the table, but `SEEK` in DotTalk++ did not find it. Two
  programs now take turns, and each keeps the other's entries. LMDB indexes
  (`.cdx`) did not have this fault.
- **Update every program that writes to a shared table.** An older one can still
  undo a change, also one made by this version.
- **An index damaged by an earlier version stays damaged until it is rebuilt.**
  If two programs wrote to a table with a CNX index, open the table in DotTalk++
  and run `REBUILD` once.

## 0.3.14 -- a removed row's number does not come back

Windows and Linux together, one version number and the same features. The
Linux requirements are those of 0.3.8 (below). No index needs a rebuild when you
come from 0.3.9 or later; from 0.3.8 or earlier, read the 0.3.9 notes first.

- **Changed: new rows take their PRIMARY key number from a counter in the
  table** (AIF-156, owner 2026-12-25 PT). This is for x64 tables with a one-field
  PRIMARY key. The driver used the highest value plus one, so after `PACK` had
  removed the last row, the next `INSERT` handed out that row's number again.
- **Programs older than the counter refuse a table that uses it.** This driver up
  to 0.3.13 answers `HY000` "Native table open failed"; an older CLI says "x64
  table_flags contain unknown bits".
  Reading, `UPDATE` and `DELETE` never start the counter. An `INSERT` by this
  driver does, and so does adding a row, `PACK` or `ZAP` in a CLI, server or app
  built with the counter. Update every program that opens the table before you
  add rows; there is no switch to turn the counter off.
- **Fixed on Linux: a quoted column name when the table's file name is not upper
  case** (AIF-117). With 0.3.13 on Linux, `UPDATE pay SET SAL = 1 WHERE "SAL" >
  250` still changed **every row** when the file was `pay.dbf`. Windows was not
  affected.
- **Fixed: a memo that was never written reads as empty.** A row added with
  `APPEND BLANK` made a query of its memo field fail.
- **Changed: the driver says that it cannot sort by an expression**
  (`SQL_EXPRESSIONS_IN_ORDERBY` is `N`, AIF-177). It said `Y`, but
  `ORDER BY CREDIT + 1` is refused `42000`. Name the expression and sort by the
  name: `SELECT CREDIT + 1 AS K ... ORDER BY K`.

## 0.3.13 -- a quoted column name is the column

Windows and Linux together, one version number and the same features. The
Linux requirements are those of 0.3.8 (below). No index needs a rebuild when you
come from 0.3.9 or later; from 0.3.8 or earlier, read the 0.3.9 notes first.

- **Fixed: a double-quoted column name is the column** (AIF-117, owner
  2026-12-24 PT). Up to 0.3.12, `"SAL"` without its table's name was the text
  SAL, so `DELETE FROM T WHERE "SAL" > 250` deleted **every row** and `UPDATE`
  changed every row. If you write through an earlier version, do not quote
  column names there.
- **Changed: text in double quotes that is also a column's name is read as the
  column.** Write text in single quotes. A double-quoted word that is no column
  is still text beside a column (`MAJOR = "CSCI"`).
- **Changed: a double-quoted word that is no column, with only constants beside
  it, is refused, `42S22`** (`WHERE "SLA" > 250`).
- The driver still tells programs that it has no quote character
  (`SQL_IDENTIFIER_QUOTE_CHAR` is a space). Quoted names with spaces do not work.

## 0.3.12 -- a division by zero is an error

Windows and Linux together, one version number and the same features. The
Linux requirements are those of 0.3.8 (below). No index needs a rebuild when you
come from 0.3.9 or later; from 0.3.8 or earlier, read the 0.3.9 notes first.

- **Changed: a division by zero is an error, `22012`** (AIF-117, owner
  2026-12-24 PT), and so is `MOD(x, 0)`. Both answered 0, and an `UPDATE` saved
  that 0. Nothing is written now. Dividing by a blank or a NULL gives NULL.
- **Changed: `CAST` of a text that is no number, to a number type, is an error,
  `22018`.** It answered 0. `CAST` of a blank gives NULL.
- **New: `NULLIF(a, b)`.** `A / NULLIF(B, 0)` gives NULL where B is 0.
- For a program that needs the old 0, set `DOTTALK_DIV0_ZERO=1` in its
  environment.
- **Fixed: a DBeaver connection marked read-only connects** (AIF-177). DBeaver
  adds a `ReadOnly` option to the connection string, and the driver refused it as
  unknown. `READONLY=1` (or `TRUE`, `YES`, `ON`) now makes the connection
  read-only, even when `ACCESS=READWRITE` is in the string or in the data source.
  `READONLY=0` changes nothing: writes still need `ACCESS=READWRITE`.
- **New: `SQLStatistics` lists a table's UNIQUE keys**, one row per field in key
  order, after the PRIMARY key. Up to 0.3.11 only a one-field PRIMARY key was
  listed; a PRIMARY key of several fields is listed too now. Index tags (CDX,
  CNX, INX) are still not listed.
- `SQLGetConnectAttr` with no buffer returns the length. It failed with `HY009`,
  which DBeaver logged at every connect.

## 0.3.11 -- a repeated key is refused

Windows and Linux together, one version number and the same features. The
Linux requirements are those of 0.3.8 (below). No index needs a rebuild when you
come from 0.3.9 or 0.3.10; from 0.3.8 or earlier, read the 0.3.9 notes first.

- **Changed: a write that would repeat a UNIQUE or PRIMARY key is refused
  `23000`** (DQ-0149, owner 2026-12-23 PT), as the CLI does. It covers keys of
  one or several fields, INSERT and UPDATE, in Access, DBeaver and every other
  client. The message names the key and the record that holds the value. Up to
  0.3.10 the driver stored the repeat. A table with no such key behaves as
  before.
- With autocommit on, only the refused statement is undone. **In a transaction
  the repeat is found at the COMMIT**: the commit fails with `23000` and the
  whole transaction is rolled back.
- A row with NULL in any field of a UNIQUE key is left out of that key, so
  such rows may repeat. A blank is a value and may not. Upper and lower case
  are different values.
- **The first write to a big table takes longer**, because the driver reads the
  whole table once to learn its keys. Measured on Linux with a two-field key and
  1 million rows: 2.1 s without LMDB, 3.6 s with it. Later writes take about 1 to
  3 ms. With 100,000 rows the first write took 0.2 s (without LMDB).
  - Without LMDB the keys are kept in memory, about 205 MB at 1 million rows, so
    each program that writes pays this once.
  - With LMDB they are kept on disk, in a `<table>.kix` folder with the table's
    other LMDB files, and the next program finds them ready.
  - When a program that does not know the keys changes the table, the next write
    reads it again.
- Driver 0.3.10 and earlier can still write a repeat into the same table.
  Update every program's driver. `VALIDATE UNIQUE KEY ALL` in the CLI lists
  repeats that are already there.
- **Fixed: a number may start with its decimal point** (AIF-117): `WHERE PRICE =
  .5`, `VALUES (-.75)` and `SET RATE = .1` work. Up to 0.3.10 they were refused as
  an unknown column.
- **New: `SQLColumns` reports a field's DEFAULT in `COLUMN_DEF`** (AIF-184, owner
  2026-12-23 PT): text and written-out dates in single quotes, numbers bare, a
  logical as 1 or 0, today and now as `CURRENT_DATE` and `CURRENT_TIMESTAMP`. A
  field with no default still reports NULL. `NULLABLE` does not change.
- A default set on one table (`RULE BIND ... DEFAULT`) is used for new rows. Up to
  0.3.10 the driver knows only the default of a named rule.

## 0.3.10 -- exact decimals for money

Windows and Linux together, one version number and the same features. The
Linux requirements are those of 0.3.8 (below). No index needs a rebuild when you
come from 0.3.9; from 0.3.8 or earlier, read the 0.3.9 notes first.

- **Fixed: a logical column alone in WHERE took every row** (AIF-117, 2026-12-23).
  `WHERE ACTIVE` also matched the rows where ACTIVE is F, so `UPDATE ... WHERE
  ACTIVE` and `DELETE ... WHERE ACTIVE` changed or removed rows they should not
  have; `WHERE NOT ACTIVE` found none of them. 0.3.9 has this fault and earlier
  drivers may too. On those, write `WHERE ACTIVE = 1`. A blank logical counts as
  false, and NULL matches neither. A number alone (`WHERE QTY`) now means "not
  zero"; it used to match 0 as well.
- **Money is worked out in exact decimals** (DQ-0235, owner 2026-12-22 PT), as in
  the CLI: `+`, `-`, `*`, `ROUND`, `CAST AS DECIMAL`, `SUM` and comparisons over
  N, Y and I fields and written numbers, up to 38 digits. `PRICE * 3 = 0.3` finds
  a price of 0.10, and 1.005 rounds to 1.01. Up to 0.3.9 the driver used floating
  point. An exact answer past 38 digits is refused `42000`. F and B fields and
  division stay floating point.
- **New: `SQL_C_NUMERIC`**, in `SQLBindCol`, `SQLGetData`, `SQLBindParameter` and
  `SQLPutData`, 38 digits both ways. A value read with no scale asked for keeps
  every decimal and the structure names its scale (the ODBC text says scale 0,
  which would drop the cents). `SQLSetDescField`, a new export, sets the type,
  precision, scale and data pointer on the row and parameter descriptors, and
  `SQL_ARD_TYPE` reads by them. Decimals cut by a scale the program set give
  `01S07`; a value that does not fit gives `22003`.
- A computed column never reports a precision above 38; its display size still
  covers the whole text.
- Accented text in C fields follows the table's code page (DQ-0243, owner
  2026-12-22 PT), the rule LIST, SQLSEL and EXPORT use: the table's `.cpg` file,
  else text that is already UTF-8, else the page the DBF header names, else
  Windows-1252. Up to 0.3.9 every C field was read in the machine's ANSI code
  page, so a UTF-8 table (Chinook) and a DOS 850 table both came out garbled.
  A value written through a Unicode parameter is stored in the same page, and
  `column = ?` or `column <> ?` finds a value in the page's bytes or in UTF-8,
  so a client that looks a row up by its old values still finds it. Other
  comparisons (`<`, `LIKE`) use the page's bytes only. `SQL_C_CHAR` still hands
  over the stored bytes. Guard: odbc_driver_manager_connection.
- **Changed: a new row gets its DEFAULT values, and is refused when it leaves out
  a REQUIRED field** (AIF-184, owner 2026-12-23 PT). The INSERT is refused
  `23000` and the transaction stays open; `VALUES (DEFAULT)` works. Writing NULL
  into a REQUIRED field is refused the same way. Up to 0.3.9 a
  field left out was stored blank. Tables with no such rule behave as before.
- **New: a table with a PRIMARY key of 2 to 15 fields opens** (DQ-0149, owner
  2026-12-23 PT), and `SQLPrimaryKeys` lists its fields in key order. The key is
  not enforced yet. Driver 0.3.9 and earlier refuses to open such a table.

## 0.3.9 -- datetime columns, to the millisecond

Windows and Linux together again, one version number and the same features.
The Linux requirements are those of 0.3.8 (below).

Built from commit aecfe2fb8 (development fe5268970 plus the version number).
Downloads: one zip per Windows flavor and one tarball per Linux flavor, each with
this file and the user guide. Evidence, 2026-12-22 PT, run against the packaged
driver files themselves:

- Windows (Grimwood, MSVC Release): driver CTest 8/8; ODBC probes nolmdb 269
  PASS, lmdb 277 PASS, 0 FAIL.
- Linux (cloud Ubuntu 24.04, g++ 13.3, unixODBC 2.3.12): driver CTest 8/8;
  ODBC probes nolmdb 268 PASS, lmdb 275 PASS, 0 FAIL (network share probes
  skipped: Windows only).

**Before you update: rebuild each index on a datetime (T) field once.** Any
such index built before 2026-12-22 must be rebuilt, with `BUILDLMDB` for an x64
table or `REINDEX` for an `.inx` file, in a DotTalk++ built from development on
or after that date. Until then the index is refused. Update DotTalk++ and the
lmdb driver at the same time: driver 0.3.8 and earlier refuses a table whose
datetime index has been rebuilt. The released DotTalk++ 1.4.0-beta still builds
the old kind: if you use it with datetime indexes and the lmdb driver, stay on
driver 0.3.8 until the next DotTalk++ release. Other indexes, and tables with no
datetime index, need nothing.

**Changed: index keys of datetime (T) fields hold the time** (DQ-0250 step 2,
2026-12-22). The lmdb driver refuses an older index with a tag on a T field,
naming `BUILDLMDB`. The other way round, an older lmdb driver refuses a table
with a T field once its index was rebuilt by the new engine; update both.

**New: a datetime (T) field keeps milliseconds** (DQ-0250 step 3, 2026-12-22).
A literal such as `'2024-01-15 12:00:00.250'` is stored to the millisecond
instead of refused; finer digits round, with warning `01S07`. An UPDATE of
another column no longer drops the milliseconds already in the row. If a table already held milliseconds, rebuild its T
indexes once with `BUILDLMDB`.

**New: a datetime (T) column can be read** (DQ-0250 step 5, 2026-12-22). It is
`SQL_TYPE_TIMESTAMP` with 3 decimals (size 23), always UTC; it used to be refused
`0A000`. It converts to a timestamp, a date (warning `01S07` when a time of day is
left out) and text; to a number is `07006`. A blank T follows the blank date rule:
`22007`, or NULL when the connection opts in. SQLColumns and SQLDescribeCol report
the type instead of unknown, and SQLGetTypeInfo lists TIMESTAMP, its twelfth type.

**New: a timestamp parameter keeps its milliseconds** (DQ-0250 step 5). Digits
finer than a millisecond round to the nearest one, with warning `01S07`; until now
any fraction was refused `22008`. In a WHERE the parameter compares exactly. A
timestamp parameter bound as text now carries its fraction too, which was dropped.

**Fixed: SQL_DESC_BASE_COLUMN_NAME names the field under an AS alias.**
`SELECT ID AS ITEM_ID ...` reported ITEM_ID as the base column; it now reports
ID, the field the column copies (the origin the SQL core records since AIF-201
U5b), also through joins. An expression keeps its old answer. BASE_TABLE_NAME
is unchanged: still filled for one-table SELECTs only (WM-11), so clients do not
write through joins. Owner 2026-12-15 ("if we don't fix it now it won't get
done").

**New: BLOB columns** (x64 field type W, DQ-0084, 2026-12-18). A BLOB column is
`SQL_LONGVARBINARY` and reads as its exact bytes. It is written from a
`SQL_C_BINARY` parameter or an `X'...'` literal. Text into it, and comparing,
sorting or grouping by it, are refused `0A000`. `LENGTH`, `OCTET_LENGTH` and
`SHA256` work on it. An older driver refuses a table that has a BLOB column.

**Changed: two connections can write to one table at the same time** (record-level
write locks, DQ-0194, on by default since 2026-12-19). An UPDATE or DELETE locks
the rows it changes. A row another transaction holds is refused `HYT00`; only
that statement fails and the transaction stays open. Until now the second
writer was refused `40001` for the whole table. A transaction about to hold 100
row locks on one table takes the whole table instead (DQ-0225), and then other
writers do get `40001`. Set the environment variable `DOTTALK_ROW_WRITE_LOCKS=0`
for the old rule, and set it for every program that writes the table.

**Changed: a write that meets another transaction's commit waits** up to one
second for it to finish, instead of being refused (2026-12-20).
`DOTTALK_REPROCESS_MS` sets the wait in milliseconds; 0 refuses at once. A row
held by an open transaction is still refused at once.

**Fixed: an index on a field with a name longer than 10 characters is kept
current** (lmdb flavor, DQ-0050, 2026-12-17). An ODBC write to such a table, for
example `CUSTOMER_CODE` in Cascade ERP, left that index out of date with no
message. If you wrote to such a table with 0.3.8 or earlier, run `BUILDLMDB` on
it once.

**Changed: joins, GROUP BY and DISTINCT ignore letter case, as WHERE does**
(2026-12-16). Before, `'abc'` and `'ABC'` matched in WHERE but not in a two-table
join, so such a query can now return more matches or fewer groups.

**Fixed: numbers.** SUM and AVG over a B (double) field keep their decimals; SUM
used to round to a whole number (DQ-0233). Numbers longer than 15 digits are
compared by all their digits, so two different long numbers no longer match,
group or join as one (DQ-0250 step 1).

**Fixed: the test-only crash points are out of the released files.** The 0.3.8
downloads were taken from the test build. If the environment variable
`X64BASE_ODBC_TEST_CRASH_AT` was set, a commit could end the program on purpose.
Nothing sets it outside our tests. Release files now come from the plain build.

**New in SQL:** `CURRENT_DATE`, `CURRENT_TIME`, `CURRENT_TIMESTAMP`, `LOCALTIME`
and `LOCALTIMESTAMP`; `INTERVAL` on a datetime, which used to move it by seconds
instead of days; double-quoted table names in FROM; `||` to join text; and
`alias.field` inside an aggregate's expression. Joins of three or more tables,
date ranges, and OR and NOT in a WHERE use indexes and table sizes better.

## 0.3.8 -- Windows and Linux together

Owner rulings 2026-12-15 PT: the Windows driver and the Linux (unixODBC)
driver are released together, with one version number and the same features,
after the engine comparison tests ("we want them but after testing and also
sync odbc and unix_odbc"). 0.3.7 was built and installed for those tests but
never tagged; 0.3.8 is 0.3.7 plus the items below, so its notes follow here.

Built from development c50cc2c30 (PRs 256 and 259 merged). Downloads: one
zip per Windows flavor (`x64base_odbc.dll`, `x64base_odbc_lmdb.dll`) and one
tarball per Linux flavor (`libx64base_odbc.so`, `libx64base_odbc_lmdb.so`),
each with this file and the user guide. Release evidence, 2026-12-15 PT:

- Windows (Grimwood, MSVC Release): driver CTest 7/7; driver regression
  nolmdb 247 PASS / lmdb 255 PASS, 0 FAIL, 0 known gaps; both DLLs report
  version 0.3.8; curated CLI suite 39/39.
- Linux (cloud Ubuntu 24.04, g++ 13.3, unixODBC 2.3.12, the shipped
  stripped `.so` files): driver CTest 7/7; probe matrix nolmdb 246 PASS /
  lmdb 253 PASS, 0 FAIL (UNC share probes skipped: Windows only).

**Linux requirements.** unixODBC 2.3.x (its 2-byte SQLWCHAR; iODBC is not
supported yet), x86-64, glibc 2.38 or newer and libstdc++ from GCC 13.2 or
newer (measured from the symbol versions: GLIBC_2.38, GLIBCXX_3.4.32; for
example Ubuntu 24.04, Debian 13, Fedora 39 or newer). The lmdb flavor also needs the LMDB
shared library (`liblmdb.so.0`; on Ubuntu `sudo apt install liblmdb0`).
Register the driver in `odbcinst.ini`, for example:

    [x64base ODBC]
    Driver = /opt/x64base/odbc/libx64base_odbc.so

**Fixed: PACK, ZAP, TURBOPACK and FIELDMGR APPEND no longer run under an
open ODBC transaction** (MW3, owner ruling 2026-12-15 PT, PR 256). Those CLI
commands replace a table's files. They now take the table exclusively and are
refused, with nothing changed, while any other session holds a lock, a reader
lease or a pending commit on the table. Before, Windows refused them only by
accident of OS file sharing, and on Linux a CLI PACK or ZAP during an ODBC
write transaction lost the staged update. Probes `lock.pack-during-txn` and
`lock.zap-during-txn` now pass on the refusal on both systems.

**Added: a Linux driver** (AIF-203, phases L1-L4, PRs 223, 224, 250, 251).
`libx64base_odbc.so` (nolmdb) and `libx64base_odbc_lmdb.so` (lmdb), built for
unixODBC 2.3.12 (`cmake --preset odbc-linux` / `odbc-linux-lmdb` in
`bindings/odbc`), exporting exactly the entry points of `driver.def`. Same
source as the Windows DLL: the same SQL core, the same probes. Platform rows,
measured: Linux has no ANSI code page, so engine text and C fields are
Windows-1252 (the code page the tables are written in on Windows); unixODBC
refuses a descriptor read of the row descriptor before the statement is
prepared (`HY007`), which the Windows Driver Manager passes through; network
share (UNC) probes do not apply. Evidence: driver CTest 7/7 in both flavors
(cloud Ubuntu 24.04, g++ 13.3) and in Grimwood's WSL (nolmdb); the shared
probe matrix on Linux (nolmdb and lmdb, 0 FAIL); pyodbc, isql and iusql against
the Cascade ERP oracle 8/8.

**Added: Unicode text parameters (SQL_C_WCHAR) with characters above
U+007F** (AIF-177 MW1, the write side of the 0.3.7 read rule). Until 0.3.7
such a parameter was refused with 22018. Now:

- stored into a memo field, it is written as UTF-8 and reads back unchanged
  (`write.memo-wchar-nonascii`, which was expected-red);
- stored into a character (C) field, it is written in the ANSI code page
  (Windows-1252 on Linux), the code page a C field is read in since 0.3.7
  (`write.char-wchar-nonascii`, `write.char-wchar-insert`);
- in a WHERE, or inside an expression, it is ANSI-code-page text, so it
  matches an accented C field (`params.wchar-nonascii-where`,
  `write.wchar-in-expression`);
- a character the code page cannot hold (for example Chinese text into a C
  field) is refused with 22018 and nothing is written -- never stored as a
  question mark or a best-fit look-alike (`write.char-wchar-unencodable`,
  `params.wchar-unencodable-where`). A memo field takes any Unicode text.

How: the driver cannot see which column a parameter feeds (parameters are
bound into the SQL text), so a value that is stored travels beside the SQL,
the way binary parameters do since WM-10b, and the SQL core's store step
picks UTF-8 or the code page once it knows the target column
(`sqlsel::WideTextScope`). Guard: odbc_text_boundary checks the Windows-1252
write table both ways for all 256 bytes, UTF-16 to UTF-8, and refusals of
lone surrogates; on Windows it also checks the write table against
WideCharToMultiByte(1252). SQL_C_CHAR parameters are unchanged: their bytes
are taken as the client's code page, as before.

## 0.3.7 (built and installed for the comparison tests, never tagged; folded into 0.3.8)

Comparison-readiness release (owner card 2026-12-15 PT "Rounds 1-4, then
freeze"): the build every engine comparison runs on. Built from development
6f7c4f3df or later. The driver compiles the CLI's SQL core
(`cmake/X64baseSqlselCore.cmake`), so the SQLSEL entries below reach ODBC by
a rebuild. Grimwood results go here when the release is cut.

**Fixed: a date-time (T) field compared with a date or date-time value
compares as a date-time** (OI-085, PR 243). `ts >= '2005-01-03 00:00:00'`,
`ts >= DATE '2005-01-03'` and `ts > d` returned every row; they now compare
the instants, and `TIMESTAMP '...'` / `DATETIME '...'` literals and
`CAST(x AS TIMESTAMP)` are accepted. A value that is not a date-time is
refused in words. Also from PR 243: `EXISTS (SELECT 1 ...)` (OI-086) and
`LIKE p ESCAPE 'c'`.

**Changed: joins hold far less memory (same rows)** (PR 246). An INNER or
CROSS joined row the WHERE rejects is dropped as it is built, the inner
side's own WHERE terms also drop index-probe candidates, and a large inner
side with its own filter is read once instead of probed per outer row.
TPC-H-derived Q12 at SF 0.1 (cloud Linux): 2,061 MB -> 48 MB, 5.6 s -> 1.4 s;
at SF1 it peaked at 21 GB on Grimwood.

**Changed: many-row SQLSEL INSERT is no longer quadratic** (PR 242). Past
10,000 buffered entries each new record recounted the buffer; 10,000 rows
2.7 s -> 0.11 s (cloud Linux).

**Fixed, lmdb flavor: a full LMDB index map grows instead of failing the
write** (OI-076, PR 245). An index write that hits MDB_MAP_FULL now doubles
the map and retries once (said in one line), a map another process grew is
adopted, and one warning prints at 80% used. Before, the write failed, and on
Linux the engine crashed (a failed commit was followed by an abort of the
freed transaction).

**Changed: a character field read as SQL_C_WCHAR decodes accented bytes as
the Windows ANSI code page** (owner ruling 2026-12-15 PT, MW1). A C field
holding a byte above 0x7F used to fail SQLGetData with 22018 ("Non-ASCII text
encoding is not defined by this slice"); it now returns the same characters
the narrow read shows, converted through the ANSI code page. Memo fields stay
UTF-8. Binding a SQL_C_WCHAR *parameter* with such a character is still
refused with 22018 (the ruling covers reads).

**Confirmed: SUM over a plain decimal field keeps the field's scale** (owner
ruling 2026-12-15 PT, SQL standard, CLI and ODBC alike). This was already the
engine's behaviour, so nothing changed in code: SUM over N(10,2) returns two
decimals. The Cascade general-ledger probe's six decimals come from DEBIT and
CREDIT being N(20,6); its explanation said otherwise and is corrected. AVG
keeps max(2, scale) and an expression keeps six.

**Added: result-set column labels carry a field's stored caption (AIF-201 U5b).**
SQLColAttribute(SQL_DESC_LABEL) for a result column that is a plain copy of a
table field, under that field's own name, now returns the caption the field's
database stores (DDL schema `"display": {"caption": ...}`, or its display
domain). This holds through joins, derived tables and GROUP BY keys, and for a
UNION only when both branches copy the same field. An AS alias, an expression,
an aggregate or a field with no stored caption keeps today's label (the column
name). SQL_DESC_NAME, SQLDescribeCol's column name, COLUMN_NAME and the rows do
not change, so Access and other clients that title columns by name see nothing
new. Inside the SQL core each result column now records the table field it
copies (an interned id), which the session reads after the statement; catalogs
are read once per table per statement.

## 0.3.6 nolmdb and lmdb -- 2026-12-15 (tags `odbc-v0.3.6-nolmdb`, `odbc-v0.3.6-lmdb`)

Owner ask 2026-12-15 PT ("we need a new odbc"), built from development
6e51c5127 (the code-page fix merged; owner "fix it") without waiting for
result-set labels (AIF-201 U5b, a later release). Grimwood, 6e51c5127:
ODBC_DRIVER regression PASS both flavors (nolmdb 240, lmdb 248, 0 FAIL),
driver CTest 6/6, odbc_text_test PASS (parity with MultiByteToWideChar for
UTF-8 and 1252), 43/43 Cascade row counts match, GL journal balances.

**Changed: SQLSEL INSERT and COMMIT through the driver are faster (same rows).**
The driver compiles the CLI's SQL core, so it carries the bulk-write lane
(OI-088) since 0.3.5: one field-rule snapshot per INSERT statement instead of
one per row (PR 235); COMMIT counts minted primary keys forward instead of
scanning the table per insert (PR 230); while COMMIT holds the table lock it
takes no per-row record lock file, because no other owner can lock a record
under that lock (PR 236; update-only commits keep their per-row locks); an
insert under the held fence skips the per-row table-lock borrow (PR 238); the
shared append path gains a deleted-flag/count guard (PR 226). Measured on
cloud Linux, a 2,000-row SQLSEL INSERT: 1.12 s -> 0.27 s, fsync 2,008 -> 8
(PR 236's own gate; not a Windows or driver measurement).

**Internal, no behavior change on Windows:** the session core moved to a
shared library `x64base_session` (src/session, AIF-203 L1, PR 223) and the
driver's text conversions moved behind one header, `odbc_text.hpp` (AIF-203
L2, PR 224).

**Fixed: accented and other non-ASCII engine text arrives as the right
characters** (AIF-203 finding LX-m, owner "fix it" 2026-12-15 PT, ruling MW1).
Up to 0.3.5 the driver turned engine text into wide text by copying signed
`char`s, so every byte 0x80-0xFF became U+FF80-U+FFFF: 0xE9 (e-acute) arrived
as U+FFE9, 0x80 (euro) as U+FF80. Now that text is read as the process ANSI
code page (MultiByteToWideChar(CP_ACP), Windows-1252 on Grimwood), as MW1
ruled. Where it shows: column and table names (SQLColumns, SQLDescribeCol,
SQLColAttribute) and the text of engine messages in SQLGetDiagRec. Not
changed: a C column fetched as SQL_C_WCHAR with a byte above 0x7F is still
refused with 22018 (a C field's own code page is not ruled yet), SQL_C_CHAR
data is passed through as stored, and memo text stays UTF-8 as before.
Linux has no ANSI code page and uses Windows-1252 (AIF-203 platform row).
Guard: odbc_text_boundary checks the 1252 table, and on Windows checks all
256 bytes against MultiByteToWideChar(1252).


**Added: SQLColumns REMARKS carries a field's stored help text** (AIF-201
phase U5a, owner rulings U-a..U-h, 2026-12-14). A table in a database whose
DDL schema gives a field a `"display": {"help": ...}` (or binds it to a
display domain with help) now reports that line in REMARKS; every other field
still reports NULL, so a table with no display catalog -- the Cascade ERP,
for one -- describes exactly as before. The session reads the catalog through
its reader half (`src/cli/display_catalog_read.cpp`), the same one DESCRIBE
and the GUI use. Not changed: COLUMN_NAME and the result-set labels stay the
field names; DISPLAY_SIZE stays the ODBC data width.

## 0.3.5 nolmdb and lmdb -- 2026-12-11 (tags `odbc-v0.3.5-nolmdb`, `odbc-v0.3.5-lmdb`)

Owner go 2026-12-11 PT ("go", thread "Build an SAP-style ERP test schema"),
after the TPC-C-derived run found the 0.3.4-era driver about 17,000 times
slower than the CLI on a two-table join.

**Changed: the SQL core catches up with the CLI's SQLSEL (speed only, same
rows).** The driver compiles the CLI's SQLSEL (`cmake/X64baseSqlselCore.cmake`),
so a rebuild carries every SQLSEL change since 0.3.4 (7d2566031). They change
how fast a query runs, not what it returns:

- joins: hash buckets for equality joins, join-source rows read once in blocks
  decoding only named fields, single-table WHERE conditions applied before the
  join (two-table and multi-table, ahead of LEFT stages too), OR-implied
  filters, multi-join rows kept as row ids, only the columns the statement
  names, composite hash keys, and the leading INNER stages joined smallest
  filtered table first (be8b1b29, 2f5e7a0b, 979c6787, 23460963, ed890551);
- single-table scans and aggregates faster, hash grouping, streaming SUM/COUNT/AVG
  (3eede403, ed890551);
- ORDER BY: several keys, typed comparison (a C column sorts as text, so '10'
  sorts before '9'), ordinals and select-list aliases, Top-N under LIMIT
  (018476af). That is a visible change for a query that sorted a numeric-looking
  C column: 0.3.4 compared such text as numbers.

Measured before the rebuild (Grimwood, TPC-C-derived Stock-Level, a join of
order_line and stock, 30,080 x 1,000 rows): 0.3.4-era driver 1,364 s per
transaction; the CLI's SQLSEL 0.08 s.


**Changed (lmdb flavor): LMDB indexes move to key format 3 -- REBUILD ONCE.**
Owner ruling 2026-12-09 (AIF-186). Records with equal keys now come back in
record order; before, the record number at the end of each LMDB key was
little-endian, so a tag walked 256 before 1 (measured: 301, 256, 1, 257, 2 ...
ending on 255). The record number is now big-endian, the sidecar says
`KEY_FORMAT=3` and `LMDB_HOST=le64` (the machine that built it), and a container
in an older format, or from another kind of machine, is refused with "run
BUILDLMDB". **Upgrade step on every machine (Grimwood, the Surface) and for
both the CLI and this driver:** open each table with an LMDB index in the new
CLI and run `BUILDLMDB YES` once. An OLDER binary -- including an installed
0.3.x driver -- refuses a format-3 index with "needs a rebuild: rows were
recovered without index maintenance" (that is the guard, not a crash
recovery); do not run old and new binaries against the same data. If an old
binary's BUILDLMDB runs, it rebuilds the index in the old format, and the new
binary then refuses until rebuilt again. The nolmdb flavor does not read LMDB
and is unaffected. Test `dottalkpp_lmdb_key_format_test`.

**Changed: extra decimals round, with a warning.** Owner ruling 2026-12-09.
A number written with more decimals than its N or F field holds is rounded
half away from zero, the same rule as the CLI (engine 2179d6054), instead of
being refused `22003`. The statement returns `SQL_SUCCESS_WITH_INFO` with
SQLSTATE `01S07` ("Fractional truncation") naming the column, once per column
per statement. A value with exactly the field's decimals (or only trailing
zeros past them) stays plain `SQL_SUCCESS`. Probes `write.decimals-over`,
`write.decimals-exact`, `write.decimals-exact-insert`. CLI `REPLACE` is
unchanged; CLI `SQLSEL` rounds as before and records the warning but prints
no warning unless `SET VERBOSE` is ON (default OFF), so script output is
unchanged; with it ON the note prints once per rounded column (Derald
ruling 2026-12-09).

**Fixed: `SQL_MULT_RESULT_SETS` answers `N`.** It answered `Y`, but stacked
statements are refused and `SQLMoreResults` is not exported: one statement and
one result set per call. Probe `info.mult-result-sets`.

**Verified** on Windows x64 (Grimwood), MSVC Release, both flavors built from
development 0fdddb6ac, 2026-12-11 PT: `REGRESSION RUN ODBC_DRIVER` verdict PASS,
nolmdb 240 PASS, lmdb 248 PASS, 4 expected-red each, 0 FAIL
(`ODBC_INSPECTION_20261211-043734.md`, `ODBC_INSPECTION_20261211-043933.md`);
driver CTest 5/5; Cascade ERP 43 row counts equal to the SQLite carrier, GL
debit = credit = 14,794.75.

**Installed-driver check (TPC-C-derived, not a TPC result):** the mini
warehouse (1 terminal, 200 transactions, no think times) through the installed
0.3.5 lmdb driver: replay against SQLite 0 output differences, 0 tables differ,
PASS. 64.6 new orders per minute (TPC-C-derived), against 1.2 with the
0.3.4-era driver on the same run; Stock-Level 61 ms per transaction (was
1,364 s), New-Order 471 ms, Payment 164 ms, Delivery 3.96 s.

## 0.3.4 nolmdb and lmdb -- 2026-12-07 (tags `odbc-v0.3.4-nolmdb`, `odbc-v0.3.4-lmdb`)

**Fixed: DBeaver could not read any rows.** DBeaver Enterprise's JDBC-ODBC
bridge reads every row with `SQLFetchScroll(SQL_FETCH_NEXT)` and never calls
`SQLFetch`. The driver did not export `SQLFetchScroll`, and the Windows Driver
Manager does not stand in `SQLFetch` for an ODBC 3 driver, so every result set
failed `IM001` "Driver does not support this function" on its first row (seen
when expanding Tables). `SQLFetchScroll` is now exported and advertised:
`SQL_FETCH_NEXT` is exactly `SQLFetch` (one-row rowset, `ROWS_FETCHED_PTR` and
`ROW_STATUS_PTR` filled); any other orientation is `HY106`, and the cursor stays
usable.

**New: empty catalog answers.** `SQLForeignKeysW`, `SQLProceduresW` and
`SQLProcedureColumnsW` return the standard ODBC 3 result sets (14, 8 and 19
columns), always empty: x64base declares no foreign keys and has no stored
procedures. DBeaver calls them for the ER diagram, a table's Foreign Keys tab
and the Procedures node.

**Unchanged, open:** no `ConfigDSN` (so `Add-OdbcDsn` fails with installer
error 6; create a DSN in the registry, manual section 3); a non-empty `UID` or
`PWD` is still refused (DBeaver sends what is typed in its user and password
boxes; leave them empty).

**Verified** on Windows x64, MSVC Release, both flavors built: driver CTest 5/5
nolmdb and 5/5 lmdb; inspection nolmdb 222 PASS, lmdb 230 PASS (no new probes
yet); `check_odbc_surface` 45 exported / defined / advertised, 0 FAIL, 0
REVIEW; a Driver Manager probe over the Cascade ERP sample through
`SQLFetchScroll` (SQLTables 60 rows; Items 18, Customers 6, GL_Journal 20,
GL_Accounts 12; debit = credit = 14,794.75; HY106 on SQL_FETCH_FIRST; the
three catalog functions empty with 14/8/19 columns).

**Regression (2026-12-07, after the fix):** the new `REGRESSION RUN ODBC_DRIVER` runs the inspection matrix for both flavors and grades one summary. It PASSED: nolmdb 237 PASS, lmdb 245 PASS, 0 FAIL (`tools/odbc_inspect/reports/ODBC_INSPECTION_20261207-194254.md`, `ODBC_INSPECTION_20261207-194405.md`), with new probes for `SQLFetchScroll` (NEXT, `ROWS_FETCHED_PTR`, HY106 on FIRST and PRIOR), the three empty catalog sets (column names checked), and the Cascade ERP (43 row counts equal to the SQLite carrier, GL debit = credit = 14,794.75). `SQL_DRIVER_VER` answers `00.03.0004 nolmdb` or `00.03.0004 lmdb`.

## 0.3.3 nolmdb and lmdb -- 2026-12-07 (tags `odbc-v0.3.3-nolmdb`, `odbc-v0.3.3-lmdb`)

**Fixed: SQL Server linked server, four-part names (Msg 7356).** A query such
as `SELECT COUNT(*) FROM CASCADE_X64...CASCADE_Items` failed with "supplied
inconsistent metadata for a column ... DBCOLUMNFLAGS_ISNULLABLE of 0 at compile
time and 32 at run time". The driver reported every field not declared NULL as
SQL_NULLABLE_UNKNOWN. MSDASQL, the OLE DB provider SQL Server uses for ODBC,
reads that as "not nullable" from SQLColumns and as "nullable" from
SQLDescribeCol, and SQL Server refuses the difference. SQLColumns,
SQLDescribeCol and SQLColAttribute now share one answer: every table field is
SQL_NULLABLE, with IS_NULLABLE `YES`. A blank N or F reads as NULL, and a
blank D or L can (D1, attribute 12001). C, M and the other types never read as
NULL, but SQL_NO_NULLS for them made Access mark every linked text field
Required (measured over DAO on CASCADE_Items), so they are reported nullable as
well. Writing NULL into a field not declared NULL is still refused `23000`.
Columns of a catalog result set (SQLTables, SQLColumns...) now say exactly
whether they can be NULL. OPENQUERY was not affected.

**Fixed: four-part names that return rows (Msg 7320).** SQL Server writes
the remote query for a row query as `SELECT Tbl1002.Journal_ID Col1005, ...
FROM CASCADE_GL_Journal Tbl1002 ORDER BY Col1005 ASC`: a column alias without
`AS`, and a column qualified by the table alias. SQLSEL refused both. Owner
ruling 2026-12-07 (option A): SQLSEL now accepts a select-list alias without
`AS`, as SQL-92 allows, in the driver and in the CLI alike, and ORDER BY can
name it. Over one table, a column qualified by that table's alias or name
resolves too; any other qualifier is still refused. An item is read as
`<expr> <alias>` only when the word after the expression is an identifier and
not a keyword (`x IS NULL`, `NOT y` and `a + b` are unchanged).

**Not a driver fault: `sp_columns_ex` returns no rows.** SQL Server's
`sp_columns_ex` joins the provider's column list to its type list on
`BEST_MATCH = 1`, and MSDASQL leaves BEST_MATCH empty for every type of every
ODBC driver (measured with this driver, ODBC Driver 17 for SQL Server and the
Access dBASE driver). Use `sp_describe_first_result_set` over OPENQUERY to see
the columns, as shown in `docs/manuals/user/odbc.md`, section 3.

**Verified** on Windows x64, MSVC Release: inspection nolmdb 222 PASS
(`tools/odbc_inspect/reports/ODBC_INSPECTION_20261207-125952.md`), lmdb 230
PASS (`ODBC_INSPECTION_20261207-130106.md`), each with driver CTest (a new
nullability assertion), seven new `catalog.nullability-*` probes that require
the three calls to agree for every column, and seven new `select.alias-*`
probes for the alias forms SQL Server sends. The 13 SQLSEL and SQL-mode
regression specs (SQLSEL_SELECT_V1 ... SQLSEL_BUFFER_VIS, SQLMODE_SMOKE) PASS
on the CLI; dual_build_check PASS on Windows and WSL. Access 16 (64-bit) over
DAO: CASCADE_Items links with no field Required, as in 0.3.2. SQL Server 2022
Developer, temporary linked server on the dev build (nullability fix, before
the alias fix): four-part `COUNT(*)` on Items, Customers, GL_Journal and
GL_Accounts returns 18, 6, 20 and 12, no 7356.

## 0.3.2 nolmdb and lmdb -- 2026-12-06 (tags `odbc-v0.3.2-nolmdb`, `odbc-v0.3.2-lmdb`)

**Fixed: a blank number reads as NULL.** A blank N or F field (an xBase
numeric with no digits, such as a top employee's REPORTS_TO) used to come back
as empty text, or as SQLSTATE 22018 when read as a number. Microsoft Access
threw on the row and .NET raised "input string was not in a correct format".
Opening Cascade ERP in Access, 5 of 43 tables failed this way. Owner ruling
2026-12-05: it now reads as SQL NULL in both flavors, always, with no
diagnostic and no connection setting. This is not D1: a blank date or logical
is still refused by default (attribute 12001 opts it into NULL). NULL is not
zero, and SQLSEL filtering is unchanged.

**Verified** on Windows x64, MSVC Release: inspection nolmdb 201 PASS
(`tools/odbc_inspect/reports/ODBC_INSPECTION_20261205-190222.md`), lmdb 209
PASS (`ODBC_INSPECTION_20261205-190344.md`), each with driver CTest and four
new probes (`type.numeric-blank-null`, `-as-number`, `-where`,
`dotnet.numeric-blank`). Access 16 (64-bit) over the installed 0.3.2 nolmdb:
all 43 Cascade ERP linked tables open, row counts unchanged, blank numbers
shown as empty cells.

## 0.3.1 nolmdb and lmdb -- 2026-12-06 (tags `odbc-v0.3.1-nolmdb`, `odbc-v0.3.1-lmdb`)

**Fixed: LMDB numeric index order.** In 0.3.0 (and in the CLI before it) an
LMDB index tag on a numeric field (N, F, I, B, Y) ordered its keys as text:
40, 10, 30, 5, -3, 100, 2.5 walked -3, 10, 100, 2.5, 30, 40, 5. SEEK found
the right rows, but GO TOP, SKIP and every ordered read did not follow the
numbers. The engine now stores numeric keys in numeric order, negatives and
decimals included, and the lmdb driver writes the same keys.

**Rebuild your LMDB indexes.** An LMDB index built before this fix that has a
numeric tag is refused, in the CLI and the driver, with "built before numeric
keys were stored in numeric order ... run BUILDLMDB". Open the table in the
CLI and run `BUILDLMDB AUTO` once. Indexes whose tags are all character or
date fields are not affected. A numeric key is now 34 bytes whatever the
field width, so an index with numeric tags grows: a 5.5 million row table
with two N tags filled a 1100 MiB map and needed `BUILDLMDB MAPSIZE 3072M
AUTO`. If BUILDLMDB reports `MDB_MAP_FULL`, rerun it with a larger MAPSIZE.

**Also changed (engine and CLI):** SEEK on a numeric field compares numbers,
so `SEEK 30` finds 30.00; a blank I, B or Y field keys as zero, which removes a
stale index entry a Y tag could keep after APPEND.

The nolmdb flavor changes only its version (`00.03.0001 nolmdb`).

**Verified** on Windows x64, MSVC Release: inspection nolmdb 197 PASS
(`tools/odbc_inspect/reports/ODBC_INSPECTION_20261205-175147.md`), lmdb 205
PASS (`ODBC_INSPECTION_20261205-175359.md`); driver CTest 5/5 in each flavor;
engine CTest 51/51, journal 121/121, the 18 SQLSEL specs, the curated suite
39/39 and the numeric order probe 26/26
(`labtalk/proofs/runs/20261206_lmdb_numeric_order/`).

## 0.3.0 nolmdb and lmdb -- 2026-12-06 (tags `odbc-v0.3.0-nolmdb`, `odbc-v0.3.0-lmdb`)

Two flavors from one source, released together. Pre-release: no installer,
Windows x64 only.

**New: the lmdb flavor (WM-14).** `x64base_odbc_lmdb.dll` writes tables whose
CDX index lives in LMDB, which 0.2.0 refused. Every tag is kept current inside
the commit, in one LMDB transaction, and a CLI in another process sees each
row in `SEEK` and `SET ORDER` as soon as the write is committed. LMDB is built
into the DLL; there is no `lmdb.dll` to install. It has its own file name, so
it registers beside the nolmdb flavor under its own driver name.
`SQL_DRIVER_VER` answers `00.03.0000 lmdb`.

- A missing LMDB index (the `.cdx` without its `lmdb\<table>.cdx.d`) refuses
  the write `HY000` and names `BUILDLMDB`.
- After a crash whose recovery wrote rows past the LMDB index, the index is
  marked needs-rebuild: writes to that table are refused `HY000` and the CLI
  refuses the index at `SET ORDER` until `BUILDLMDB` rebuilds it and clears
  the mark.
- On a network share, LMDB-indexed tables stay read-only (`0A000`).

**nolmdb flavor.** Unchanged apart from the version (`00.03.0000 nolmdb`) and
a clearer refusal on an LMDB-indexed table, which now says the lmdb flavor
writes it.

**Engine and CLI change.** The needs-rebuild mark is a new line,
`NEEDS_REBUILD=1`, in the CDX `.meta` sidecar. The CLI refuses a marked index
at `SET ORDER`, `USE` skips attaching it, and `BUILDLMDB` clears it. Only the
driver sets the mark, in either flavor: when its recovery replays rows into a
table with an LMDB index, or a decided commit was not fully applied.

**Found:** an LMDB tag on a numeric field orders its keys as text
(10, 30, 40, 5), in the CLI as well as through the driver. SEEK is correct.
Fixed in 0.3.1.

**Verified** on Windows x64, MSVC Release: inspection nolmdb 197 PASS
(`tools/odbc_inspect/reports/ODBC_INSPECTION_20261205-171550.md`), lmdb 205
PASS (`ODBC_INSPECTION_20261205-171748.md`, nine new `lmdb.*` probes); driver
CTest 5/5 in each flavor; engine gates CTest 51/51, journal 121/121, the 18
SQLSEL specs and the curated suite (`labtalk/proofs/runs/20261206_aif177_wm14_gates/`).

## 0.2.0 nolmdb -- 2026-12-06, first versioned release (tag `odbc-v0.2.0-nolmdb`)

The first release with a version number. It is everything in the 2026-12-05
entries below, from the first write release through network shares, under
one name. Pre-release: no installer, Windows x64 only.

**Version and flavor.** `SQLGetInfo(SQL_DRIVER_VER)` and `SQL_DBMS_VER` now
answer `00.02.0000 nolmdb` (they said `00.01.0000` since the read-only spike),
and the DLL's file properties say `0.2.0 nolmdb`. "nolmdb" is the flavor: this
driver keeps indexes in files only (CNX, INX, native CDX) and does not link or
load LMDB. A second flavor, `lmdb`, comes with WM-14 and gets its own release;
both stay available, so a site that does not want LMDB keeps this one.

**What it does,** in one place: read SELECT over x64, dBASE, FoxPro and VFP
tables; with `ACCESS=READWRITE`, INSERT, UPDATE and DELETE on x64 tables with
transactions, crash recovery and the engine's cross-process locks; text and
binary memo writes; CNX indexes kept current; named DSNs; .NET, Access linked
tables, LibreOffice Base and Excel measured; data roots on network shares,
with locks that respect the host that wrote them.

**Not in it:** writes to dBASE, FoxPro or VFP tables, or to tables indexed in
LMDB (`0A000`); DDL; isolation levels other than READ COMMITTED; reading
datetime (T) columns; a setup dialog or an installer.

**Two machines (WM-12).** On 2026-12-06 Derald ran the two-machine lock check
between Grimwood and a second Windows 10 machine over a share and reported it
correct. Its log folder was cleaned up before the result was recorded, so the
logs were not kept; the measured record is WSL beside Windows and SMB through
the local admin share.

**Verified** on Windows x64, MSVC Release: inspection harness 197 PASS (report `tools/odbc_inspect/reports/ODBC_INSPECTION_20261205-161646.md`, which shows `SQL_DRIVER_VER` `00.02.0000 nolmdb`); driver CTest 5/5.
The engine code is unchanged since WM-12's gates (CTest 51/51, journal 121/121,
the 18 SQLSEL specs, the curated suite).
## 2026-12-05 -- network shares (AIF-177, WM-12)

**Changed**

- A data root on a network share (a UNC path or a mapped drive) is written
  like a local one. It used to be refused `HY000`.
- Lock files record the host that wrote them. A lock whose process has died
  is cleared automatically only on that host; from any other machine it is
  refused `40001`, naming the host ("held from host NAME"). WSL counts as its
  own host. Fixes AIF-178 F-4, where one machine could take another's live
  lock. The CLI has the same rule, and its start-up sweep no longer deletes a
  lock file it cannot read.

**Not yet claimed**

- A run between two physical machines (measured so far: WSL beside Windows,
  and SMB through the local admin share). Since run by Derald and reported
  correct, logs not kept: see 0.2.0 above.

## 2026-12-05 -- the client matrix: .NET, Access, LibreOffice (AIF-177, WM-11)

**New**

- Named data sources: `DSN=` in a connection string and `SQLConnect`. A
  per-user DSN works without an administrator (`docs/manuals/user/odbc.md`,
  section 3).
- `SQLSpecialColumns` (the PRIMARY key as the best row identifier) and
  `SQLStatistics` (the PRIMARY key as a unique index named PRIMARY), which
  Access needs before it lets a linked table be edited.
- ODBC 2 applications (Access declares `SQL_OV_ODBC2`): the old date type
  codes, and dates fetched as `SQL_C_DATE` or `SQL_C_TIMESTAMP`.
- Timestamp parameters (`SQL_C_TYPE_TIMESTAMP`, what .NET binds for a
  `DateTime`): into a date at midnight, into a datetime (T) as UTC; a time of
  day into a date is refused `22007`, fractional seconds `22008`.
- Column attributes a client needs to generate its own UPDATE and DELETE
  (.NET `OdbcCommandBuilder`): the base table name, updatable, auto-unique for
  the PRIMARY key; and a prepared SELECT can be described before it runs.

**Changed**

- Integer N fields are typed by width: N(<=4,0) SMALLINT, N(<=9,0) INTEGER,
  N(<=18,0) BIGINT (was BIGINT for all). Owner ruling 2026-12-05.
- An INSERT that leaves out the PRIMARY key now gets it minted, as APPEND
  does (it used to store a blank key). Fixed in the engine, so the CLI's
  `SQLSEL INSERT` too.

**Not supported (recorded)**

- Isolation levels other than READ COMMITTED (`HYC00`).
- `SQLStatistics` does not list index tags (CNX, CDX, INX) yet.
- No setup dialog (`ConfigDSN`): a DSN is written in the registry.
- DBeaver Community has no ODBC.

## 2026-12-05 -- empty string into a date column refused (AIF-177)

- `''` into a date column, literal or parameter, is now refused `22007`, the
  mirror of reading a blank date. It used to store a blank date that could
  not then be read back. CLI SQL (`SQLSEL INSERT` / `UPDATE`) refuses it
  the same way, so SQL behaves the same in both; native xBase commands still
  write blank dates.

## 2026-12-05 -- binary memos and data-at-execution (AIF-177, WM-10b)

- `SQLParamData`, `SQLPutData` and `SQLCancel`: a parameter bound
  `SQL_DATA_AT_EXEC` / `SQL_LEN_DATA_AT_EXEC(n)` is sent in pieces after
  `SQL_NEED_DATA`, text or binary.
- `SQL_C_BINARY` parameters write binary memo columns, INSERT or UPDATE, as a
  new Binary memo object holding exactly the bytes. A binary parameter
  anywhere else is refused (`07006` in a WHERE, `0A000` into a text column).
- A binary memo is still refused `0A000` from SQL text, which cannot carry
  its bytes.

## 2026-12-05 -- memo writes (AIF-177, WM-10)

- INSERT and UPDATE write text memo columns on x64 tables, copy-on-write:
  each write is a new memo object, synced to disk before the commit is
  decided, and the old object is kept. Long values bound in one buffer work.
- Refused `0A000`: binary memos, memos holding an engine container (MiniDB,
  workspace snapshot), and container values. `SQLPutData` stays `HYC00`.
- Fixed in the engine (the CLI too): two processes writing memos to one table
  could overwrite each other's memo objects, and after a crash the memo store
  could give out an id twice. Both measured, both fixed.

## 2026-12-05 -- first write release (AIF-177, WM-1..WM-9, WM-13)

The driver can now change data. Until this release it was read-only.

**New**

- `ACCESS=READWRITE` in the connection string makes a connection writable.
  Read-only stays the default; DML there is refused `25006`.
- INSERT (several rows per VALUES), UPDATE and DELETE (WHERE required) on x64
  tables, through `SQLExecDirect` or `SQLPrepare`, with parameters.
  `SQLRowCount` is exact.
- Transactions: autocommit, or `SQL_ATTR_AUTOCOMMIT` off and `SQLEndTran`.
  Several tables commit together. A SELECT in a transaction sees its own
  rows. A failed statement does not end the transaction; a failed commit or a
  lock conflict rolls it back (`40001` = retry). Isolation READ COMMITTED.
- Two writers, readers during a commit and the CLI are coordinated by the
  engine's locks: never a torn read, never two writers on one table.
- CNX indexes are kept current for every tag on every write.
- Crash recovery: a commit interrupted after its decision is finished by the
  next read-write connection or CLI `USE`; a read-only connection refuses
  that table rather than show stale rows.

**Refused, on purpose** (each with a message): writes to dBASE, FoxPro and VFP
tables, to tables indexed in LMDB, to memo columns, on a network share, and
SQL-text BEGIN/COMMIT/ROLLBACK. UPDATE or DELETE without WHERE.

**Known limits**

- A blank date written with `''` cannot be read back over ODBC (`22007`). Use
  NULL in a nullable field. (Since the later 2026-12-05 release `''` into a
  date column is refused `22007` instead.)
- Datetime (T) columns can be written but not yet read.
- Field names STATUS, STATE, PRICE, AMOUNT, BALANCE, GPA, AGE and DRIVER_AGE
  carry engine-wide value rules (`23000`). (Engine change 2026-12-09, AIF-184
  P5: these hidden rules are retired; a field has a rule only when its own
  database binds one. A driver built from that engine or later behaves so.)
- The copy of the driver Excel loads (`C:\ProgramData\x64base\odbc`) is not
  updated by a build; copy the new DLL there from an elevated shell with
  Excel closed.

**Changed behaviour a client might notice**

- DML used to be refused `0A000` on every connection; it is now `25006` on a
  read-only connection.
- `SQL_ATTR_AUTOCOMMIT` off used to be refused; it is now accepted.
- `SQL_DBMS_NAME` no longer says "read-only"; `SQL_TXN_CAPABLE` is
  `SQL_TC_DML`.

**Fixed in the engine along the way** (these affect the CLI too; list and
evidence in `docs/maintenance/X64BASE_ODBC_CODEVELOPMENT_CLI_GAINS_V1.md`):
CNX tags other than the active order went stale on writes; a committed
transaction could be deleted by `USE` when its decision lived in another data
root; recovery left CNX indexes stale; history-mode buffers wrapped at 255
writes; `CTOD('01/15/2024')` returned blank; CALCWRITE cut values before
checking them; VFP and dBASE INX re-sort at COMMIT; a Windows lock-sidecar leak.

**Verified** on Windows x64, MSVC Release: inspection harness 164 PASS,
driver CTest 5/5, full CTest 51/51, journal version gate 121/121, the 18
SQLSEL specs and the curated regression suite.

## Before 2026-12-05 -- read-only releases (ODBC-004..ODBC-018)

SELECT over x64, dBASE, FoxPro and VFP tables; catalog functions; parameter
markers; Excel and Power Query; text and binary memo reads. Recorded in
`docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md`, section 12.
