# ODBC Capability Matrix

```yaml
page_id: USER-ODBC-02
title: ODBC capability matrix
audience: evaluates or connects a database client to x64base over ODBC
status: GENERATED
generator: tools/odbc_inspect/odbc_capability_matrix.py
```

> **Generated file. Do not edit by hand.** Every status below is derived from
> evidence: what the installed driver answers to `SQLGetFunctions` and
> `SQLGetInfo`, the verdicts of the `REGRESSION RUN ODBC_DRIVER` probe matrix,
> and client runs recorded in the tree. To change a row, change the driver or
> the evidence, then rerun the generator (see "How this page is made" below).

## Where the evidence comes from

| Flavor | Installed driver (asked directly) | Regression run (probe verdicts) |
| --- | --- | --- |
| nolmdb | `x64base ODBC (experimental)` 0.3.4 nolmdb, sha256 `d845bf2919561e4c`, asked 2026-12-08T23:46:58-08:00 on GRIMWOOD: 63 functions, 60 tables in the sample folder | run 20261209-000405, driver built from `4ac2b18e2` + 16 uncommitted file(s); gate PASS (EXPECTED-RED 4, PASS 240) |
| lmdb | `x64base ODBC lmdb (experimental)` 0.3.4 lmdb, sha256 `1324dd07c2c192e1`, asked 2026-12-08T23:46:58-08:00 on GRIMWOOD: 63 functions, 60 tables in the sample folder | run 20261209-000542, driver built from `4ac2b18e2` + 16 uncommitted file(s); gate PASS (EXPECTED-RED 4, PASS 248) |

The two sources can describe different builds: the installed driver is the
released DLL in `C:\ProgramData\x64base\odbc`, while the regression builds the
driver from the working tree it ran on.

**Statuses.** *Supported*: advertised and every mapped probe passes. *Partial*:
works with a documented limit, or a mapped probe is a known red. *Not supported*:
the driver does not offer it, or refuses it on purpose. *Untested*: no evidence
either way. **FAILING**: advertised, but a mapped probe fails in the cited run.

## Compliance summary

| | nolmdb | lmdb |
| --- | --- | --- |
| Driver version (`SQL_DRIVER_VER`) | "00.03.0004 nolmdb" | "00.03.0004 lmdb" |
| Driver file date | 2026-12-07 20:21 | 2026-12-07 20:22 |
| Functions supported | 45 exported by the driver (63 answered yes, Driver Manager included, of 78 ODBC 3.8 functions) | 45 exported by the driver (63 answered yes, Driver Manager included, of 78 ODBC 3.8 functions) |
| Functions tested | 28/45 covered by a mapped probe (not mapped: SQLAllocHandle, SQLCancel, SQLCloseCursor, SQLDisconnect, SQLFreeHandle, SQLFreeStmt, SQLGetConnectAttr, SQLGetDescField, SQLGetDiagField, SQLGetDiagRec, SQLGetEnvAttr, SQLGetStmtAttr, SQLNumResultCols, SQLRowCount, SQLSetConnectAttr, SQLSetEnvAttr, SQLSetStmtAttr) | 28/45 covered by a mapped probe (not mapped: SQLAllocHandle, SQLCancel, SQLCloseCursor, SQLDisconnect, SQLFreeHandle, SQLFreeStmt, SQLGetConnectAttr, SQLGetDescField, SQLGetDiagField, SQLGetDiagRec, SQLGetEnvAttr, SQLGetStmtAttr, SQLNumResultCols, SQLRowCount, SQLSetConnectAttr, SQLSetEnvAttr, SQLSetStmtAttr) |
| Functions with a failing probe | 0 | 0 |
| Probes not passing | 4 (EXPECTED-RED 4: `cli.memo-accented-ansi-then-odbc`, `read.memo-blank-slot`, `write.memo-blank-slot-prev`, `write.memo-wchar-nonascii`) | 4 (EXPECTED-RED 4: `cli.memo-accented-ansi-then-odbc`, `read.memo-blank-slot`, `write.memo-blank-slot-prev`, `write.memo-wchar-nonascii`) |
| Read-only access | Supported | Supported |
| Metadata: SQLTables | Supported | Supported |
| Metadata: SQLColumns | Supported | Supported |
| Metadata: SQLPrimaryKeys | Supported | Supported |
| Metadata: SQLStatistics | Partial | Partial |
| Metadata: SQLGetTypeInfo | Supported | Supported |
| Read-write access | Supported | Supported |
| Writes on x64 tables | Supported | Supported |
| Transactions | Supported | Supported |

## Capabilities

### Connecting

| Capability | nolmdb | lmdb | Evidence | Notes |
| --- | --- | --- | --- | --- |
| Connect with a connection string (SQLDriverConnect) | Supported | Supported | functions: `SQLDriverConnect`<br>nolmdb: 2/2 probes pass<br>lmdb: 2/2 probes pass<br>probes: `conn.*` |  |
| Connect by DSN name (SQLConnect) | Supported | Supported | functions: `SQLConnect`<br>nolmdb: 12/12 probes pass<br>lmdb: 12/12 probes pass<br>probes: `dotnet.*` |  |
| DSN setup dialog (ConfigDSN) | Not supported | Not supported | limit cited from `bindings/odbc/src/driver.def` | No ConfigDSN export, so the ODBC Administrator and Add-OdbcDsn cannot create a DSN (installer error 6); write the DSN keys in the registry. |
| User name and password | Partial | Partial | limit cited from `docs/manuals/user/odbc.md` | Empty UID and PWD are accepted (clients send them); a non-empty one is refused, never ignored. No authentication yet. |
| Read-only connection (the default) | Supported | Supported | nolmdb: 3/3 probes pass<br>lmdb: 3/3 probes pass<br>`SQL_DATA_SOURCE_READ_ONLY`="Y"<br>probes: `write.readonly-default`, `info.read-only`, `journal.readonly-refused` |  |
| Driver information (SQLGetInfo) | Supported | Supported | functions: `SQLGetInfo`<br>nolmdb: 4/4 probes pass<br>lmdb: 4/4 probes pass<br>`SQL_ODBC_INTERFACE_CONFORMANCE`=SQL_OIC_CORE; `SQL_SQL_CONFORMANCE`=SQL92_ENTRY; `SQL_DRIVER_ODBC_VER`="03.80"<br>probes: `info.*` |  |
| Function discovery (SQLGetFunctions) | Supported | Supported | functions: `SQLGetFunctions`<br>nolmdb: 2/2 probes pass<br>lmdb: 2/2 probes pass<br>probes: `functions.*`, `fetchscroll.functions-advertised` |  |

### Metadata (catalog)

| Capability | nolmdb | lmdb | Evidence | Notes |
| --- | --- | --- | --- | --- |
| List tables (SQLTables) | Supported | Supported | functions: `SQLTables`<br>nolmdb: 4/4 probes pass<br>lmdb: 4/4 probes pass<br>probes: `catalog.tables*`, `cascade.tables`, `dotnet.schema-tables` |  |
| Column definitions and nullability (SQLColumns) | Supported | Supported | functions: `SQLColumns`<br>nolmdb: 14/14 probes pass<br>lmdb: 14/14 probes pass<br>probes: `catalog.columns*`, `catalog.nullability-*`, `cascade.items-nullability`, `dotnet.schema-columns` |  |
| Result column description (SQLDescribeCol, SQLColAttribute) | Supported | Supported | functions: `SQLDescribeCol`, `SQLColAttribute`<br>nolmdb: 3/3 probes pass<br>lmdb: 3/3 probes pass<br>probes: `dotnet.join-labels`, `dotnet.explicit-labels`, `type.blob-describe` |  |
| Primary keys (SQLPrimaryKeys) | Supported | Supported | functions: `SQLPrimaryKeys`<br>nolmdb: 2/2 probes pass<br>lmdb: 2/2 probes pass<br>probes: `catalog.primary-keys*` |  |
| Indexes (SQLStatistics) | Partial | Partial | functions: `SQLStatistics`<br>nolmdb: 1/1 probes pass<br>lmdb: 1/1 probes pass<br>probes: `wm11.statistics`<br>limit cited from `bindings/odbc/src/driver.cpp` | Reports the PRIMARY key index. CDX, CNX and INX index tags are not yet mapped, and no SQL_TABLE_STAT row is returned. Open design question, not only a gap: some xBase tags (FOR filters, expression keys, descending tags) may not map cleanly onto ODBC index semantics, so exposing every tag could misdescribe the index to a client. |
| Row identifier (SQLSpecialColumns) | Supported | Supported | functions: `SQLSpecialColumns`<br>nolmdb: 3/3 probes pass<br>lmdb: 3/3 probes pass<br>probes: `wm11.special-columns*` |  |
| Data types (SQLGetTypeInfo) | Supported | Supported | functions: `SQLGetTypeInfo`<br>nolmdb: 4/4 probes pass<br>lmdb: 4/4 probes pass<br>probes: `typeinfo.*` |  |
| Foreign keys (SQLForeignKeys) | Partial | Partial | functions: `SQLForeignKeys`<br>nolmdb: 2/2 probes pass<br>lmdb: 2/2 probes pass<br>probes: `catalog.foreignkeys*`<br>limit cited from `bindings/odbc/src/driver.cpp` | Answers with an empty result set: x64base has no declared foreign keys to report yet. |
| Procedures (SQLProcedures, SQLProcedureColumns) | Partial | Partial | functions: `SQLProcedures`, `SQLProcedureColumns`<br>nolmdb: 2/2 probes pass<br>lmdb: 2/2 probes pass<br>`SQL_PROCEDURES`="N"<br>probes: `catalog.procedure*`<br>limit cited from `bindings/odbc/src/driver.cpp` | Answers with empty result sets: there are no stored procedures. |
| Privileges (SQLTablePrivileges, SQLColumnPrivileges) | Not supported | Not supported | functions: `SQLTablePrivileges`, `SQLColumnPrivileges`<br>nolmdb: not offered (SQLTablePrivileges, SQLColumnPrivileges)<br>lmdb: not offered (SQLTablePrivileges, SQLColumnPrivileges) |  |

### Queries

| Capability | nolmdb | lmdb | Evidence | Notes |
| --- | --- | --- | --- | --- |
| SELECT, WHERE, ORDER BY, aggregates (SQLExecDirect) | Supported | Supported | functions: `SQLExecDirect`<br>nolmdb: 22/22 probes pass<br>lmdb: 22/22 probes pass<br>`SQL_AGGREGATE_FUNCTIONS`=none<br>probes: `select.*`, `error.*`, `cascade.row-counts-match-oracle`, `cascade.gl-journal-balances`, `cascade.alias-no-as` |  |
| Joins | Supported | Supported | nolmdb: 2/2 probes pass<br>lmdb: 2/2 probes pass<br>`SQL_OUTER_JOINS`="N"; `SQL_CORRELATION_NAME`=SQL_CN_ANY<br>probes: `join.*` |  |
| Subqueries | Supported | Supported | nolmdb: 1/1 probes pass<br>lmdb: 1/1 probes pass<br>`SQL_SUBQUERIES`=IN<br>probes: `select.subquery-in` |  |
| Prepared statements (SQLPrepare, SQLExecute) | Supported | Supported | functions: `SQLPrepare`, `SQLExecute`<br>nolmdb: 3/3 probes pass<br>lmdb: 3/3 probes pass<br>probes: `prepare.*` |  |
| Parameter markers (SQLBindParameter) | Partial | Partial | functions: `SQLBindParameter`, `SQLNumParams`<br>nolmdb: 14/14 probes pass<br>lmdb: 14/14 probes pass<br>`SQL_DESCRIBE_PARAMETER`="Y"<br>probes: `params.*`, `dotnet.parameter`<br>limit cited from `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` | Input parameters only, bound as literals into the statement text (quoted and escaped, so injection probes pass); true engine-side binding is a later lane. SQLDescribeParam is not offered. |
| Fetch rows (SQLFetch, SQLBindCol, SQLGetData) | Partial | Partial | functions: `SQLFetch`, `SQLBindCol`, `SQLGetData`<br>nolmdb: 2/3 probes pass (expected-red 1)<br>nolmdb not passing: `read.memo-blank-slot` EXPECTED-RED<br>lmdb: 2/3 probes pass (expected-red 1)<br>lmdb not passing: `read.memo-blank-slot` EXPECTED-RED<br>`SQL_GETDATA_EXTENSIONS`=ANY_COLUMN|ANY_ORDER|BOUND<br>probes: `read.*`, `dotnet.read-values`, `dotnet.typed-values` |  |
| Scrolling cursors (SQLFetchScroll) | Partial | Partial | functions: `SQLFetchScroll`<br>nolmdb: 7/7 probes pass<br>lmdb: 7/7 probes pass<br>`SQL_SCROLL_OPTIONS`=FORWARD_ONLY<br>probes: `fetchscroll.*`, `cascade.gl-journal-fetchscroll`, `stmtattr.scrollable-refused`<br>limit cited from `bindings/odbc/src/driver.cpp` | Forward-only: SQLFetchScroll answers SQL_FETCH_NEXT only (FIRST, PRIOR and the rest are refused). Enough for DBeaver's bridge. |
| Data types: character, numeric, date, logical, integer, currency, float, double | Supported | Supported | nolmdb: 14/14 probes pass<br>lmdb: 14/14 probes pass<br>probes: `type.decimal`, `type.date-*`, `type.numeric-*`, `type.logical-*`, `type.integer`, `type.currency`, `type.float`, `type.double`, `select.bigint-above-32bit` |  |
| Memo and blob reads (long data) | Supported | Supported | nolmdb: 10/10 probes pass<br>lmdb: 10/10 probes pass<br>probes: `type.memo*`, `type.blob-*`, `type.general-*`, `dotnet.memo`, `dotnet.blob` |  |
| Datetime (T) columns | Partial | Partial | nolmdb: 2/2 probes pass<br>lmdb: 2/2 probes pass<br>probes: `write.iso-datetime`, `wm11.timestamp-into-t`<br>limit cited from `docs/manuals/user/odbc.md` | A T column can be written over ODBC but not read by driver 0.3.8 and earlier; the next release reads it as a timestamp with milliseconds. |
| Batches and multiple result sets (SQLMoreResults) | Partial | Partial | functions: `SQLMoreResults`<br>nolmdb: 3/3 probes pass<br>lmdb: 3/3 probes pass<br>`SQL_MULT_RESULT_SETS`="Y"<br>probes: `guard.stacked`, `write.stacked`, `info.mult-result-sets`<br>limit held by passing probes `guard.stacked`, `write.stacked` | One statement and one result set per call; stacked statements are refused. The released 0.3.4 driver wrongly answers SQL_MULT_RESULT_SETS = Y; fixed for the next release. |
| Asynchronous execution | Not supported | Not supported | `SQL_ASYNC_MODE`=SQL_AM_NONE | Synchronous only (SQL_AM_NONE). |

### Writing

| Capability | nolmdb | lmdb | Evidence | Notes |
| --- | --- | --- | --- | --- |
| Read-write connection (ACCESS=READWRITE) | Supported | Supported | nolmdb: 3/3 probes pass<br>lmdb: 3/3 probes pass<br>probes: `write.access-*` |  |
| INSERT, UPDATE, DELETE on x64 tables | Supported | Supported | nolmdb: 13/13 probes pass<br>lmdb: 13/13 probes pass<br>`SQL_INSERT_STATEMENT`=INSERT_LITERALS<br>probes: `write.insert*`, `write.update-param`, `write.delete-param`, `write.multi-row-values`, `write.second-statement`, `write.no-where`, `write.rowcount-zero`, `guard.insert`, `guard.update`, `guard.delete`, `prepare.dml-refused`, `wm11.insert-mints-key` |  |
| Value rules on write (NULL, blanks, widths, overflow, dates) | Supported | Supported | nolmdb: 19/19 probes pass<br>lmdb: 19/19 probes pass<br>probes: `write.null-*`, `write.empty-*`, `write.overwide`, `write.overflow`, `write.decimals-*`, `write.iso-date`, `wm11.n-*`, `wm11.timestamp-*` |  |
| Memo writes (text and binary, data-at-execution) | Partial | Partial | functions: `SQLParamData`, `SQLPutData`<br>nolmdb: 22/25 probes pass (expected-red 3)<br>nolmdb not passing: `cli.memo-accented-ansi-then-odbc` EXPECTED-RED, `write.memo-blank-slot-prev` EXPECTED-RED, `write.memo-wchar-nonascii` EXPECTED-RED<br>lmdb: 22/25 probes pass (expected-red 3)<br>lmdb not passing: `cli.memo-accented-ansi-then-odbc` EXPECTED-RED, `write.memo-blank-slot-prev` EXPECTED-RED, `write.memo-wchar-nonascii` EXPECTED-RED<br>probes: `write.memo*`, `write.txn-text*`, `soak.memo-growth`, `cli.memo-*` |  |
| Writes to dBASE, FoxPro and VFP tables | Not supported | Not supported | nolmdb: 2/2 probes pass<br>lmdb: 2/2 probes pass<br>probes: `write.foreign-format-*`<br>limit cited from `docs/manuals/user/odbc.md` | Refused on purpose: those programs do not see x64base locks and x64base cannot keep their index files current. |
| Positioned updates and bulk operations (SQLSetPos, SQLBulkOperations) | Not supported | Not supported | functions: `SQLSetPos`, `SQLBulkOperations`<br>nolmdb: not offered (SQLSetPos, SQLBulkOperations)<br>lmdb: not offered (SQLSetPos, SQLBulkOperations) |  |
| DDL over ODBC (CREATE, ALTER, DROP TABLE) | Not supported | Not supported | `SQL_CREATE_TABLE`=none; `SQL_ALTER_TABLE`=none; `SQL_DROP_TABLE`=none | No table DDL over ODBC; the driver reports no CREATE TABLE support. |

### Transactions and concurrency

| Capability | nolmdb | lmdb | Evidence | Notes |
| --- | --- | --- | --- | --- |
| Commit and rollback (SQLEndTran, autocommit off) | Supported | Supported | functions: `SQLEndTran`<br>nolmdb: 16/16 probes pass<br>lmdb: 16/16 probes pass<br>`SQL_TXN_CAPABLE`=SQL_TC_DML; `SQL_CURSOR_COMMIT_BEHAVIOR`=SQL_CB_PRESERVE<br>probes: `txn.commit`, `txn.rollback`, `txn.nothing-open`, `txn.read-own-writes`, `txn.statement-atomic`, `txn.multi-table`, `txn.autocommit-on-commits`, `txn.disconnect-open`, `txn.cursor-preserved`, `txn.info-*`, `attr.*` |  |
| Isolation levels | Partial | Partial | nolmdb: 4/4 probes pass<br>lmdb: 4/4 probes pass<br>`SQL_DEFAULT_TXN_ISOLATION`=READ_COMMITTED; `SQL_TXN_ISOLATION_OPTION`=READ_COMMITTED<br>probes: `txn.isolation-*`, `txn.no-dirty-read` | READ COMMITTED only; READ UNCOMMITTED is substituted, higher levels are refused HYC00. |
| Locking between writers, readers and the CLI | Supported | Supported | nolmdb: 5/5 probes pass<br>lmdb: 5/5 probes pass<br>probes: `lock.*` |  |
| Data folder on a network share (host-aware locks) | Supported | Supported | nolmdb: 6/6 probes pass<br>lmdb: 6/6 probes pass<br>probes: `wm12.*`, `write.network-share` |  |
| Crash recovery (write-ahead journal) | Supported | Supported | nolmdb: 12/12 probes pass<br>lmdb: 12/12 probes pass<br>probes: `crash.*`, `journal.*`, `index.rebuild-fails-after-decision` |  |

### Indexes kept current by writes

| Capability | nolmdb | lmdb | Evidence | Notes |
| --- | --- | --- | --- | --- |
| CNX index tags | Supported | Supported | nolmdb: 7/7 probes pass<br>lmdb: 7/7 probes pass<br>probes: `index.insert-every-tag`, `index.update-key`, `index.update-other-tag`, `index.delete`, `index.manual-*`, `index.unopenable-refused` |  |
| LMDB-backed CDX indexes | Not supported | Supported | nolmdb: 2/2 probes pass<br>lmdb: 10/10 probes pass<br>probes: `lmdb.*`, `index.lmdb-*`<br>limit cited from `docs/manuals/user/odbc.md` | The nolmdb flavor reads a table with an LMDB index but refuses to write it (0A000); use the lmdb flavor. |

## Clients

A client counts as verified only when a file in the tree records the run; the
generator checks that the file exists and still says what the row cites.

| Client | Edition | Connects with | Reads | Writes | Metadata | Status | Measured | Evidence | Notes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Microsoft Access | 64-bit (ACE/DAO linked tables) | DSN | yes | yes | yes | Verified | 2026-12-05 | `labtalk/proofs/runs/20261205_aif177_wm11_clients/access.txt` | link, edit, add (key minted), delete, dates, memos, pass-through SQL, rollback. A table with no PRIMARY key links read-only until Access is told a unique column. |
| Microsoft Excel / Power Query | Excel 16.0 64-bit | DRIVER= or DSN | yes | not tried | yes | Verified | 2026-12-03 | `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` | Power Query reads a broad SQLGetInfo set at connect (probe info.client-sweep) and filters through SQL (probe client.powerquery-filter). |
| LibreOffice Base | headless and table view | DSN | yes | yes | yes | Verified | 2026-12-05 | `labtalk/proofs/runs/20261205_aif177_wm11_clients/libreoffice.txt` | connect, list tables, read, UPDATE, INSERT (key minted on save). |
| .NET System.Data.Odbc | .NET 8 | DRIVER= or DSN | yes | yes | yes | Verified | every regression run | `tools/odbc_inspect/clients/Test-DotNetClient.ps1` | queries, parameters, transactions, OdbcCommandBuilder on a keyed table; the dotnet.* and wm11.* probes run in every ODBC_DRIVER regression. Isolation other than ReadCommitted is refused HYC00. |
| DBeaver Enterprise | 26.3.0 (JDBC-ODBC bridge) | User DSN | yes | not tried | yes | Verified | 2026-12-07 | `docs/manuals/user/odbc.md` | lists all 60 sample tables with their indexes, COUNT(*) per table, GL_Journal totals 14794.75. Needs 0.3.4 (SQLFetchScroll). Leave user name and password empty. |
| SQL Server linked server | SQL Server 2022 Developer via MSDASQL (in process) | provider string | yes | not tried | partial | Partial | 2026-12-07 | `docs/manuals/user/odbc.md` | OPENQUERY counts on all 43 Cascade tables, joins and aggregates; four-part names from 0.3.3. sp_columns_ex returns no rows (an MSDASQL limit). Out of process fails 7399/7301. |
| DBeaver Community | 26.3.0 | none | no | no | no | Not supported | 2026-12-07 | `docs/manuals/user/odbc.md` | The Community edition has no ODBC support; use a paid edition. |
| PostgreSQL (odbc_fdw) |  |  |  |  |  | Untested |  |  | No evidence in the tree yet. |
| Python pyodbc |  |  |  |  |  | Untested |  |  | No evidence in the tree yet. |

## Appendix A: SQLGetFunctions, as a client sees it

Asked with `SQL_API_ODBC3_ALL_FUNCTIONS` through the Windows Driver Manager.
*Driver* means the driver DLL exports the function (`bindings/odbc/src/driver.def`);
*Driver Manager* means the Driver Manager answers it itself or maps it to an
ODBC 3 call.

| Function | nolmdb | lmdb | Answered by |
| --- | --- | --- | --- |
| `SQLAllocConnect` (1) | yes | yes | Driver Manager |
| `SQLAllocEnv` (2) | yes | yes | Driver Manager |
| `SQLAllocStmt` (3) | yes | yes | Driver Manager |
| `SQLBindCol` (4) | yes | yes | Driver |
| `SQLCancel` (5) | yes | yes | Driver |
| `SQLColAttribute` (6) | yes | yes | Driver |
| `SQLConnect` (7) | yes | yes | Driver |
| `SQLDescribeCol` (8) | yes | yes | Driver |
| `SQLDisconnect` (9) | yes | yes | Driver |
| `SQLError` (10) | yes | yes | Driver Manager |
| `SQLExecDirect` (11) | yes | yes | Driver |
| `SQLExecute` (12) | yes | yes | Driver |
| `SQLFetch` (13) | yes | yes | Driver |
| `SQLFreeConnect` (14) | yes | yes | Driver Manager |
| `SQLFreeEnv` (15) | yes | yes | Driver Manager |
| `SQLFreeStmt` (16) | yes | yes | Driver |
| `SQLGetCursorName` (17) | no | no |  |
| `SQLNumResultCols` (18) | yes | yes | Driver |
| `SQLPrepare` (19) | yes | yes | Driver |
| `SQLRowCount` (20) | yes | yes | Driver |
| `SQLSetCursorName` (21) | no | no |  |
| `SQLSetParam` (22) | yes | yes | Driver Manager |
| `SQLTransact` (23) | yes | yes | Driver Manager |
| `SQLBulkOperations` (24) | no | no |  |
| `SQLColumns` (40) | yes | yes | Driver |
| `SQLDriverConnect` (41) | yes | yes | Driver |
| `SQLGetConnectOption` (42) | yes | yes | Driver Manager |
| `SQLGetData` (43) | yes | yes | Driver |
| `SQLGetFunctions` (44) | yes | yes | Driver |
| `SQLGetInfo` (45) | yes | yes | Driver |
| `SQLGetStmtOption` (46) | yes | yes | Driver Manager |
| `SQLGetTypeInfo` (47) | yes | yes | Driver |
| `SQLParamData` (48) | yes | yes | Driver |
| `SQLPutData` (49) | yes | yes | Driver |
| `SQLSetConnectOption` (50) | yes | yes | Driver Manager |
| `SQLSetStmtOption` (51) | yes | yes | Driver Manager |
| `SQLSpecialColumns` (52) | yes | yes | Driver |
| `SQLStatistics` (53) | yes | yes | Driver |
| `SQLTables` (54) | yes | yes | Driver |
| `SQLBrowseConnect` (55) | no | no |  |
| `SQLColumnPrivileges` (56) | no | no |  |
| `SQLDataSources` (57) | yes | yes | Driver Manager |
| `SQLDescribeParam` (58) | no | no |  |
| `SQLExtendedFetch` (59) | no | no |  |
| `SQLForeignKeys` (60) | yes | yes | Driver |
| `SQLMoreResults` (61) | yes | yes | Driver |
| `SQLNativeSql` (62) | no | no |  |
| `SQLNumParams` (63) | yes | yes | Driver |
| `SQLParamOptions` (64) | yes | yes | Driver Manager |
| `SQLPrimaryKeys` (65) | yes | yes | Driver |
| `SQLProcedureColumns` (66) | yes | yes | Driver |
| `SQLProcedures` (67) | yes | yes | Driver |
| `SQLSetPos` (68) | no | no |  |
| `SQLSetScrollOptions` (69) | no | no |  |
| `SQLTablePrivileges` (70) | no | no |  |
| `SQLDrivers` (71) | yes | yes | Driver Manager |
| `SQLBindParameter` (72) | yes | yes | Driver |
| `SQLAllocHandle` (1001) | yes | yes | Driver |
| `SQLBindParam` (1002) | yes | yes | Driver Manager |
| `SQLCloseCursor` (1003) | yes | yes | Driver |
| `SQLCopyDesc` (1004) | no | no |  |
| `SQLEndTran` (1005) | yes | yes | Driver |
| `SQLFreeHandle` (1006) | yes | yes | Driver |
| `SQLGetConnectAttr` (1007) | yes | yes | Driver |
| `SQLGetDescField` (1008) | yes | yes | Driver |
| `SQLGetDescRec` (1009) | no | no |  |
| `SQLGetDiagField` (1010) | yes | yes | Driver |
| `SQLGetDiagRec` (1011) | yes | yes | Driver |
| `SQLGetEnvAttr` (1012) | yes | yes | Driver |
| `SQLGetStmtAttr` (1014) | yes | yes | Driver |
| `SQLSetConnectAttr` (1016) | yes | yes | Driver |
| `SQLSetDescField` (1017) | no | no |  |
| `SQLSetDescRec` (1018) | no | no |  |
| `SQLSetEnvAttr` (1019) | yes | yes | Driver |
| `SQLSetStmtAttr` (1020) | yes | yes | Driver |
| `SQLFetchScroll` (1021) | yes | yes | Driver |
| `SQLCancelHandle` (1550) | no | no |  |
| `SQLCompleteAsync` (2000) | no | no |  |

## Appendix B: SQLGetInfo answers

| Info type | id | nolmdb | lmdb |
| --- | --- | --- | --- |
| `SQL_DRIVER_NAME` | 6 | "x64base_odbc.dll" | "x64base_odbc_lmdb.dll" |
| `SQL_DRIVER_VER` | 7 | "00.03.0004 nolmdb" | "00.03.0004 lmdb" |
| `SQL_DRIVER_ODBC_VER` | 77 | "03.80" | "03.80" |
| `SQL_DBMS_NAME` | 17 | "x64base experimental SQL" | "x64base experimental SQL" |
| `SQL_DBMS_VER` | 18 | "00.03.0004 nolmdb" | "00.03.0004 lmdb" |
| `SQL_DATA_SOURCE_READ_ONLY` | 25 | "Y" | "Y" |
| `SQL_ACCESSIBLE_TABLES` | 19 | "Y" | "Y" |
| `SQL_PROCEDURES` | 21 | "N" | "N" |
| `SQL_CURSOR_COMMIT_BEHAVIOR` | 23 | SQL_CB_PRESERVE | SQL_CB_PRESERVE |
| `SQL_DEFAULT_TXN_ISOLATION` | 26 | READ_COMMITTED | READ_COMMITTED |
| `SQL_IDENTIFIER_QUOTE_CHAR` | 29 | " " | " " |
| `SQL_MAX_COLUMN_NAME_LEN` | 30 | 128 | 128 |
| `SQL_MAX_TABLE_NAME_LEN` | 35 | 128 | 128 |
| `SQL_MULT_RESULT_SETS` | 36 | "Y" | "Y" |
| `SQL_MULTIPLE_ACTIVE_TXN` | 37 | "Y" | "Y" |
| `SQL_OUTER_JOINS` | 38 | "N" | "N" |
| `SQL_SCROLL_OPTIONS` | 44 | FORWARD_ONLY | FORWARD_ONLY |
| `SQL_TXN_CAPABLE` | 46 | SQL_TC_DML | SQL_TC_DML |
| `SQL_CONVERT_FUNCTIONS` | 48 | 0 | 0 |
| `SQL_NUMERIC_FUNCTIONS` | 49 | 0 | 0 |
| `SQL_STRING_FUNCTIONS` | 50 | 0 | 0 |
| `SQL_TIMEDATE_FUNCTIONS` | 52 | 0 | 0 |
| `SQL_TXN_ISOLATION_OPTION` | 72 | READ_COMMITTED | READ_COMMITTED |
| `SQL_CORRELATION_NAME` | 74 | SQL_CN_ANY | SQL_CN_ANY |
| `SQL_NON_NULLABLE_COLUMNS` | 75 | SQL_NNC_NULL | SQL_NNC_NULL |
| `SQL_GETDATA_EXTENSIONS` | 81 | ANY_COLUMN|ANY_ORDER|BOUND | ANY_COLUMN|ANY_ORDER|BOUND |
| `SQL_NULL_COLLATION` | 85 | SQL_NC_LOW | SQL_NC_LOW |
| `SQL_ALTER_TABLE` | 86 | none | none |
| `SQL_GROUP_BY` | 88 | SQL_GB_GROUP_BY_CONTAINS_SELECT | SQL_GB_GROUP_BY_CONTAINS_SELECT |
| `SQL_SUBQUERIES` | 95 | IN | IN |
| `SQL_SQL_CONFORMANCE` | 118 | SQL92_ENTRY | SQL92_ENTRY |
| `SQL_CREATE_TABLE` | 132 | none | none |
| `SQL_DROP_TABLE` | 141 | none | none |
| `SQL_FORWARD_ONLY_CURSOR_ATTRIBUTES1` | 146 | 1 | 1 |
| `SQL_ODBC_INTERFACE_CONFORMANCE` | 152 | SQL_OIC_CORE | SQL_OIC_CORE |
| `SQL_PARAM_ARRAY_ROW_COUNTS` | 153 | 2 | 2 |
| `SQL_SQL92_PREDICATES` | 160 | 4100 | 4100 |
| `SQL_STATIC_CURSOR_ATTRIBUTES1` | 167 | 0 | 0 |
| `SQL_AGGREGATE_FUNCTIONS` | 169 | none | none |
| `SQL_INSERT_STATEMENT` | 172 | INSERT_LITERALS | INSERT_LITERALS |
| `SQL_CURSOR_SENSITIVITY` | 10001 | 1 | 1 |
| `SQL_DESCRIBE_PARAMETER` | 10002 | "Y" | "Y" |
| `SQL_CATALOG_NAME` | 10003 | "N" | "N" |
| `SQL_ASYNC_MODE` | 10021 | SQL_AM_NONE | SQL_AM_NONE |

## Appendix C: probes not passing in the cited runs

- nolmdb `cli.memo-accented-ansi-then-odbc`: EXPECTED-RED. Observed: SQL_SUCCESS [22018]; rows=1; first=<SQL_ERROR>; check=-1; files unchanged; memo census PASS
- nolmdb `read.memo-blank-slot`: EXPECTED-RED. Observed: SQL_ERROR [HY000]; check=-1; files unchanged; memo census PASS
- nolmdb `write.memo-blank-slot-prev`: EXPECTED-RED. Observed: SQL_SUCCESS; rows=1; first=2 | first write; check=1; files changed; memo census PASS
- nolmdb `write.memo-wchar-nonascii`: EXPECTED-RED. Observed: SQL_ERROR [22018]; check=-1; files unchanged; memo census PASS
- lmdb `cli.memo-accented-ansi-then-odbc`: EXPECTED-RED. Observed: SQL_SUCCESS [22018]; rows=1; first=<SQL_ERROR>; check=-1; files unchanged; memo census PASS
- lmdb `read.memo-blank-slot`: EXPECTED-RED. Observed: SQL_ERROR [HY000]; check=-1; files unchanged; memo census PASS
- lmdb `write.memo-blank-slot-prev`: EXPECTED-RED. Observed: SQL_SUCCESS; rows=1; first=2 | first write; check=1; files changed; memo census PASS
- lmdb `write.memo-wchar-nonascii`: EXPECTED-RED. Observed: SQL_ERROR [22018]; check=-1; files unchanged; memo census PASS

## How this page is made

Run on Windows, in 64-bit PowerShell 7 (`C:\Program Files\PowerShell\7\pwsh.exe`):

```powershell
cd D:\code\ccode
& 'C:\Program Files\PowerShell\7\pwsh.exe' -NoProfile -File .\tools\odbc_inspect\capabilities\Get-OdbcCapabilities.ps1
& 'C:\Program Files\PowerShell\7\pwsh.exe' -NoProfile -File .\tools\odbc_inspect\Invoke-OdbcRegression.ps1
python tools\odbc_inspect\odbc_capability_matrix.py snapshot
python tools\odbc_inspect\odbc_capability_matrix.py write
```

`python tools\odbc_inspect\odbc_capability_matrix.py check` fails when this page
no longer matches its inputs, or when a cited limit or client record stopped
being true (for example, the driver gained `ConfigDSN`). The row map is
`tools/odbc_inspect/capabilities/capability_rows.json`; the client list is
`tools/odbc_inspect/capabilities/odbc_clients.csv`.
