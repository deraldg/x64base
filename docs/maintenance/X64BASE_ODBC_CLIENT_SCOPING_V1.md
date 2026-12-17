# x64base ODBC client: dottalkpp reads other databases (scoping V1)

Status: rulings OC-a..OC-l APPROVED 2026-12-15 PT ("ok all", all as
recommended). Step C0 built (section 14). Date: 2026-12-15 (PT).
Lane: AIF-205, `odbc_client` under project.x64base.odbc
(claim coordination/aif/AIF-205.claim). Owner member.derald; steward
member.ai.claude.cowork.

## 1. What this is

The x64base ODBC driver (AIF-177) lets other programs read x64base: Access,
Excel, DBeaver and SQL Server already do. This lane is the reverse. dottalkpp
becomes an ODBC *client*: it opens any ODBC data source (SQL Server, Access,
Excel, SQLite, PostgreSQL, a DSN, or our own driver as a loopback test), looks
at its catalog, runs a read-only query, and lands the result as an ordinary
x64 table that every other command can use.

Plain words: the driver is the door into x64base; the client is the door out.

## 2. What already exists (measured in D:\code\ccode, 2026-12-15)

| Piece | Where | What it gives this lane |
| --- | --- | --- |
| x64base ODBC driver | bindings/odbc/src/driver.cpp (2,540 lines) | the type map x64 -> SQL (sql_type(), line ~930) to run in reverse; NULL/blank rulings D1-D7; WM-11 integer-by-width rule |
| SQLITE command | src/cli/cmd_sqlite.cpp, src/sqlite/sqlite_adapter.cpp | the pattern: a thin adapter that keeps the foreign C headers out of the engine, OPEN/TABLES/COLUMNS/SCHEMA/SELECT verbs, capped SELECT output. It has no "land as x64 table" verb |
| IMPORTSQL | src/cli/cmd_importsql.cpp | the gold landing path: table fence once, PRIMARY-key policy (source keys become data columns, house key minted), per-value typing by target field, all-or-nothing, index upkeep. Delimited files only today |
| IMPORT | src/cli/cmd_import.cpp | CSV by header name into the open table; simpler, not the model |
| DDL | src/cli/cmd_ddl.cpp | DDL CREATE DBF ... FROM schema_json_v1, DDL VALIDATE: the single source for table shape |
| LMS core | src/cli/lms/lms_core.{hpp,cpp} (MOODLE/CANVAS) | vendor-neutral secret store (DPAPI on Windows, 0600 elsewhere), identity + network gates, and an x64 table writer that reads its shape from schema_json_v1 |
| console_secret | src/cli/console_secret.cpp | no-echo prompt (used by USER and TOKEN SET) |
| Credential Manager | tools/reports/report_notify.py (CredReadW, generic target) | the Windows Credential Manager pattern already in use for the SMTP password |
| M365 / Entra | src/cli/cmd_m365.cpp + tools/m365 (MSAL helper) | Entra sign-in, token kept in memory only; reusable later for Azure SQL |

Nothing in the tree is an ODBC client today: no src/cli file calls
SQLDriverConnect, and there is no ODBC command name in use.

## 3. Proposed command surface (ruling OC-a)

One command, ODBC, modelled on SQLITE (connect, look, query) plus an IMPORT
verb that lands rows through the IMPORTSQL gates.

```
ODBC USAGE
ODBC STATUS                                   connections open, gates, build flavour
ODBC DRIVERS                                  installed drivers (SQLDrivers)
ODBC DSNS                                     user + system DSNs (SQLDataSources)
ODBC CONNECT <alias> DSN <dsn> [CRED <target>]
ODBC CONNECT <alias> DRIVER "<driver>" [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA]
ODBC DISCONNECT <alias> | ALL
ODBC TABLES <alias> [<pattern>]               SQLTables
ODBC COLUMNS <alias> <table>                  SQLColumns, with the x64 type each would land as
ODBC QUERY <alias> <select...> [LIMIT <n>]    print rows (capped like SQLITE SELECT)
ODBC SCHEMA <alias> <table>|QUERY "<select>" TO <schema.json>
                                              write a schema_json_v1 file (no data)
ODBC IMPORT <alias> <table>|QUERY "<select>" TO <x64 table>
            [SCHEMA <schema.json>] [APPEND] [LIMIT <n>]
ODBC CRED SET <target>                        no-echo prompt, stored encrypted
ODBC CRED CLEAR <target>
ODBC CRED LIST                                targets only, never secrets
```

`ODBC IMPORT` without SCHEMA does two steps the user could do by hand:
`ODBC SCHEMA` to a file beside the table, then `DDL CREATE DBF X64 ... FROM`
that file, then the rows. So the DDL file is always the single source of the
landed shape, and it can be edited and re-run. With APPEND it feeds an
existing table and refuses if the shapes disagree.

Connection strings that contain `PWD=` or `Password=` are refused at the
prompt (OC-e). Writes (`ODBC EXEC`, `ODBC EXPORT`) are not in this lane (OC-c).

## 4. Type mapping: the driver's map run backwards (ruling OC-d)

The driver maps x64 -> SQL. The client maps SQL -> x64, choosing the
narrowest x64 type that holds every value the source column can hold, so a
round trip x64 -> driver -> client -> x64 gives back the same field.

| ODBC SQL type (source) | x64 field | Note |
| --- | --- | --- |
| CHAR/VARCHAR(n), n <= 254 | C(n) | ANSI code page, as MW1; unencodable character refuses the import, never `?` |
| WCHAR/WVARCHAR(n), n <= 254 | C(n) | same code-page rule; option to land as M (UTF-8) |
| longer text, LONGVARCHAR, WLONGVARCHAR, VARCHAR(MAX) | M | UTF-8 memo (D7) |
| BIT | L | |
| TINYINT, SMALLINT | N(6,0) | sign + digits |
| INTEGER | I | the driver reports I as INTEGER, so it round-trips |
| BIGINT | N(20,0) | driver's WM-11 rule backwards |
| DECIMAL/NUMERIC(p,s) | N(p+2,s) | refused when wider than the N maximum, unless the query CASTs |
| money/smallmoney (SQL Server) | Y | |
| REAL, FLOAT, DOUBLE | B | double; F only if the schema file says so |
| TYPE_DATE | D | |
| TYPE_TIMESTAMP | T | whole seconds, stored UTC; see OC-f for the time zone |
| TIME | C(8) | x64 has no time-of-day type |
| GUID | C(36) | |
| BINARY, VARBINARY, LONGVARBINARY | W (binary memo) | |
| anything else | refused, naming the column | the user can CAST in a QUERY |

NULL: a source NULL lands as x64 native NULL, and the emitted schema declares
the field NULL whenever the source column is nullable (rulings R1-R5). A NULL
is never written as a blank, the mirror of driver ruling D1.

Keys: a source primary key lands as an ordinary data column, and the x64
house key is minted, exactly the IMPORTSQL PRIMARY-key policy (AIF-156).
Source indexes are listed in the schema file as suggestions, not built, until
the user runs INDEX/CDX on the landed table.

## 5. Security (ruling OC-e)

- Secrets are never in a command line, a script, a DSN we write, a log or
  the history file. `ODBC CRED SET <target>` reads the password with the
  no-echo prompt and stores it in the **Windows Credential Manager** as a
  generic credential `x64base odbc <target>` (the CredReadW pattern already
  used for SMTP; the user can see and delete it in Control Panel or with
  `cmdkey`). On Linux: a 0600 file, as lms_core does, until libsecret.
- At CONNECT the client reads the secret into memory, adds UID/PWD to the
  string it hands the driver manager, and wipes it. STATUS and errors show the
  connection string with every secret replaced by `***`.
- Better than any password: Windows integrated sign-in
  (`Trusted_Connection=Yes`) for SQL Server, no password at all for
  Access/Excel files, and Entra for Azure SQL (section 7).
- Gates: CONNECT loads a third-party driver DLL into dottalkpp, which is as
  powerful as a host command. So every verb except USAGE/STATUS/CRED LIST
  needs `DOTTALK_ALLOW_HOST_COMMANDS=1` and the `host.shell` permission
  (owner exempt, AI members refused unless granted), and a non-local server
  also needs `DOTTALK_ALLOW_NETWORK=1`. Same gates as M365 and MOODLE.

## 6. Read-only, enforced twice (ruling OC-c)

1. The client sets `SQL_ATTR_ACCESS_MODE = SQL_MODE_READ_ONLY` before connect
   (a hint; many drivers ignore it).
2. The client itself refuses any statement in QUERY/IMPORT that is not a
   single SELECT (or WITH ... SELECT), using SQLsel's own tokenizer, before it
   reaches the source.

Writing back (EXPORT x64 -> SQL Server, EXEC) gets its own scoping doc later,
with its own rulings on transactions and keys.

## 7. Entra (ruling OC-h)

Microsoft Entra ID is Microsoft's sign-in service for work and school
accounts (it was called Azure Active Directory until 2023). It matters here
only for cloud sources such as Azure SQL. The Microsoft ODBC Driver 18 for
SQL Server signs in to Entra by itself (`Authentication=ActiveDirectoryInteractive`
or the device-code mode), so the first cut needs no Entra code in dottalkpp:
`AUTH ENTRA` just adds that keyword. A later step could hand the driver a
token from our M365 MSAL helper instead. Derald's Entra app is on a personal
Microsoft account, so school-tenant Azure SQL would need the school's admin.
No Azure SQL source exists today, so this is last in the order.

## 8. Landing as x64 tables (dogfooding, ruling OC-g)

- The landed shape always comes from a schema_json_v1 file through DDL
  CREATE (section 3).
- Rows go through the same gate path as IMPORTSQL FILE (fence once, field
  store gate, rules, PK policy, all-or-nothing, index upkeep). The client is a
  second *source* for that path, not a second writer. If IMPORTSQL's row
  loop cannot take a non-file source cleanly, the first code step is to split
  it into "source -> typed rows" and "typed rows -> table", with IMPORTSQL
  FILE re-graded unchanged.
- Saved connections and the import history are x64 tables:
  `SYSODBCSRC` (alias, DSN or driver, non-secret keywords, cred target, auth
  mode, read-only flag) and `SYSODBCIMP` (when, alias, source table or query
  text, target table, rows, column count, result, refusal text). No secrets
  in either.

## 9. Proof and the loopback test (ruling OC-i)

- REGRESSION RUN ODBC_CLIENT, a curated spec, Windows first:
  1. Loopback: connect to `x64base ODBC (experimental)` over a *copy* of the
     Cascade sample, import all 43 tables, compare row counts and a per-row
     hash with the originals; GL journal still balances 14,794.75.
  2. Access: import the TPC-H-derived tables back out of the ACE database the
     access-tpch harness already builds, compare with the x64 originals.
  3. SQLite: the same Chinook database through the SQLite ODBC driver and
     through the SQLITE command must agree (two roads, one answer).
  4. SQL Server: OPENQUERY counts already measured on Grimwood become the
     oracle the other way round.
- Risk to measure first on loopback: the driver DLL carries its own copy of
  the engine, so dottalkpp would hold two engines in one process. Lock files
  are keyed by host and process, so the two could each think the other's
  lock is their own. The loopback test runs on a copy, read-only, and checks
  this before anything else. If it misbehaves, loopback runs the client in a
  second dottalkpp process instead.

## 10. Build and platforms (ruling OC-j)

- Windows: links odbc32 (the Microsoft ODBC Driver Manager, part of Windows).
  dottalkpp is 64-bit, so it sees only 64-bit drivers: Access/Excel need the
  64-bit Access Database Engine (ACE), which Grimwood has since Access opens
  Cascade through our driver.
- Linux: unixODBC (LGPL-2.1, linked dynamically, already used by AIF-203 for
  the driver). macOS later: iODBC or unixODBC.
- Optional at build time, like SQLite (`DOTTALK_WITH_ODBC_CLIENT`), so a build
  without a driver manager still builds and `ODBC STATUS` says so.
- New code in src/cli/cmd_odbc.cpp plus a thin adapter src/odbc_client/
  that keeps sql.h/sqlext.h out of the rest of the engine. No change to
  src/xbase (core is protected).

## 11. Order of work (ruling OC-k)

| Step | What | Proof |
| --- | --- | --- |
| C0 | adapter + DRIVERS, DSNS, CONNECT, DISCONNECT, TABLES, COLUMNS, QUERY, CRED | ctest on Linux (unixODBC + SQLite ODBC driver in CI), Grimwood live against Access + loopback |
| C1 | SCHEMA + IMPORT through the IMPORTSQL gate path; SYSODBCSRC/SYSODBCIMP | ODBC_CLIENT spec steps 1-3 |
| C2 | SQL Server (Trusted_Connection) on Grimwood | spec step 4 |
| C3 | Linux/WSL build check; Excel sheets as tables | prepush |
| C4 | AUTH ENTRA (Azure SQL), only when there is a source | live |
| W | writes: separate scoping | - |

Background lane, no deadline. Suitable for Claude; not time-sensitive, so it
could go to Codex if Derald prefers, with C0 handed over as a whole design.

## 12. Credits (ruling OC-l)

Credit lines for the manual and the site credits page: Microsoft ODBC
(the ODBC API and the Windows Driver Manager), unixODBC (Peter Harvey, Nick
Gorham and contributors, LGPL-2.1), iODBC (OpenLink, if macOS), the Microsoft
Access Database Engine and ODBC Driver for SQL Server (used, not shipped),
the SQLite ODBC driver by Christian Werner (if used in tests), and Luis Rocha's
Chinook (MIT) for the cross-check data.

## 13. Rulings (APPROVED 2026-12-15 PT, all as recommended)

- **OC-a Command name and surface.** One command `ODBC` with the verbs in
  section 3. Recommended. (Alternative: put it under SQLSEL; rejected because
  SQLSEL is the x64base query surface, not a connector.)
- **OC-b Shape like SQLITE, land like IMPORTSQL.** Browsing verbs copy the
  SQLITE pattern; landing reuses the IMPORTSQL gate path, never a second writer.
- **OC-c Read-only first.** Enforced twice (access-mode hint + own SELECT-only
  check). Writes get their own scoping later.
- **OC-d Type map** as section 4, the driver's map run backwards; unknown types
  refused by column name; NULL lands as NULL, never blank.
- **OC-e Secrets** in Windows Credential Manager via `ODBC CRED SET` (no-echo);
  `PWD=` in a connection string refused; secrets masked everywhere; host.shell
  + host-commands gate, plus the network switch for remote servers.
- **OC-f Timestamps without a time zone** (SQL Server datetime2) are taken as
  UTC by default, with `TZ LOCAL` on IMPORT to convert from the machine's zone.
  Recommended UTC default because the house T rule is "stored as UTC".
- **OC-g Dogfooding.** Landed shape always from a schema_json_v1 file via DDL
  CREATE; saved connections and import history in x64 tables SYSODBCSRC and
  SYSODBCIMP.
- **OC-h Entra.** Use the SQL Server driver's own Entra sign-in (`AUTH ENTRA`),
  no Entra code of ours, and only when an Azure SQL source exists.
- **OC-i Proof.** REGRESSION RUN ODBC_CLIENT with loopback, Access, SQLite and
  SQL Server as in section 9; loopback runs on a copy and checks the
  two-engines-in-one-process lock risk first.
- **OC-j Build.** Optional build flag; odbc32 on Windows, unixODBC on Linux;
  new files only, no change to src/xbase.
- **OC-k Order** C0 -> C1 -> C2 -> C3 -> C4 as section 11; background lane,
  no deadline.
- **OC-l Credits** as section 12.

## 14. C0 as built (2026-12-15 PT, cloud)

Files: `src/cli/cmd_odbc.cpp` (command, gates, usage contract),
`include/odbc_client/odbc_client.hpp` + `src/odbc_client/odbc_client_text.cpp`
(portable: connection strings, read-only scanner, type map) +
`src/odbc_client/odbc_client_live.cpp` (the only file with sql.h: driver
manager through the W entry points, UTF-8 <-> UTF-16, credential store),
`cmake/X64baseOdbcClient.cmake` (`DOTTALK_WITH_ODBC_CLIENT`, odbc32 + advapi32
on Windows, FindODBC/unixODBC elsewhere, `DOTTALK_HAVE_ODBC`), ctest
`dottalkpp_odbc_client_test`. Registered with the other external connectors
(DOTTALK_COMPONENT_EXTERNAL, as M365/MOODLE/CANVAS). No change to src/xbase.
Proof: `labtalk/proofs/runs/20261215_aif205_c0_cloud.txt`.

Measured (cloud, Ubuntu 24.04, unixODBC 2.3.12, SQLite ODBC driver 0.99991):

- ctest: 50 checks PASS, live half included (Chinook copy: 11 tables, 412
  invoices totalling 2328.60, "Antonio" with its accent intact, NULL read as
  NULL, row cap reports truncation, DELETE refused before the driver).
- The CLI: DRIVERS, CONNECT, TABLES, COLUMNS (with LANDS AS), QUERY, DSNS,
  STATUS, DISCONNECT; refusals for DELETE, SELECT ... INTO, a second
  statement, PWD=, SAVEFILE=, and a server driver with the network switch off.
- **The section 9 lock risk, measured first: no clash.** dottalkpp loaded our
  own Linux driver (`libx64base_odbc.so`, linked -Bsymbolic; neither binary
  exports engine symbols, so the two engine copies are private). The lock
  owner token is minted per engine copy (`host:pid:ms`), so each copy sees the
  other's locks as foreign. With the CLI holding `LOCK TABLE` on
  CASCADE_GL_Journal, the in-process ODBC read was refused `40001 ... table
  locked`, exactly as a separate `isql` process was; after `UNLOCK ALL` both
  read 20 rows. No lock files were left after exit. Watch item for any future
  write verb: `cleanup_owned_locks()` at SHUTDOWN removes sidecars by pid, so it
  would also remove a lock the in-process driver held; C0/C1 never hold driver
  locks between commands (every cursor is closed before the command returns).

Where C0 differs from the text above, and why:

1. `ODBC QUERY <alias> [LIMIT <n>] <select>`: LIMIT comes BEFORE the
   statement, not after (section 3), because a trailing LIMIT is SQLite's,
   MySQL's and PostgreSQL's own clause. Default 20 rows, at most 1000.
2. Read-only check (OC-c, second enforcement): SQLsel has no exported
   statement tokenizer (its parser scans strings in place), so the adapter has
   its own small scanner that understands '...' with '', "...", [...], `...`,
   -- and /* */ comments. It refuses a second statement and a list of
   data-changing words outside quotes (INSERT UPDATE DELETE MERGE INTO CREATE
   ALTER DROP TRUNCATE EXEC CALL SET LOCK PRAGMA ...), so SELECT ... INTO,
   WITH x AS (DELETE ...) and FOR UPDATE are refused. A column literally named
   like one of those words must be quoted.
3. Network switch (OC-e): a DSN does not say where its server is, so the rule
   is fail-safe: CONNECT needs DOTTALK_ALLOW_NETWORK unless the driver (or the
   DSN's driver, from SQLDataSources) is one known to read local files
   (SQLite, Microsoft Access/Excel/Text/dBASE/Visual FoxPro/Paradox, x64base).
4. `ODBC CRED SET <target> USER <name>`: the user name is given on the line,
   the password is read with the no-echo prompt; a script cannot run it.
   Windows: Credential Manager generic credential "x64base odbc <target>",
   CRED_PERSIST_LOCAL_MACHINE. Linux: mode-0600 file under
   ~/.local/share/x64base/odbc/creds (or $X64BASE_ODBC_STATE/creds).
   FILEDSN= is refused with SAVEFILE= (a File DSN can hold a password in
   plain text).
5. Type map refinements found by measurement (OC-d):
   - The x64base driver reports an N field's WIDTH as the DECIMAL precision
     (N(20,6) -> DECIMAL(20,6)). A precision up to 20 therefore lands in N(20,s)
     ("capped; each value is checked on import"); more than 20 digits is
     refused (CAST in a QUERY).
   - SQLite's ODBC driver reports NUMERIC(10,2) as SQL_DOUBLE. A declared
     DECIMAL(p,s)/NUMERIC(p,s) in the type name wins over the reported code.
6. SQLite's ODBC driver returns no result set for a bare VALUES statement
   (the client says "the statement returned no result set"); VALUES is still
   accepted for drivers that support it.

Not proven in the cloud, for the Grimwood check: MSVC build (odbc32,
advapi32), Credential Manager round trip (CRED SET / CONNECT ... CRED / CRED
CLEAR), Access (ACE) and Excel drivers, SQL Server with Trusted_Connection,
and loopback through the installed Windows x64base driver.

Next: C1 = `ODBC SCHEMA` + `ODBC IMPORT ... TO` through the IMPORTSQL gate
path, SYSODBCSRC/SYSODBCIMP, REGRESSION RUN ODBC_CLIENT.

## 15. C1 as built (2026-12-16 PT, cloud; dev-queue item DQ-0009)

Owner "go" 2026-12-16 PT. Proof: `labtalk/proofs/runs/20261216_aif205_c1_cloud.txt`;
regression spec `ODBC_CLIENT` (`dottalkpp/data/scripts/odbc_client_regression.dts`,
explicit-run).

What was reused, not rebuilt (dogfooding, ruling OC-b "land like IMPORTSQL,
never a second writer"):

- **IMPORTSQL** takes rows from a plugged-in source: `importsql_ext`
  (`src/cli/cmd_importsql.hpp`) lets a command register a format name with a
  row reader and a describer. The ODBC command registers `FORMAT ODBC`. Rows
  enter the same pass-one gates and the same bulk sink as CSV, JSON and
  SQLite: per-value typing, the primary-key policy, all-or-nothing. A column
  that matches no field is refused by name. NULL into a non-nullable field is
  stored blank and counted (ruling S-c, as for SQLite).
- **DDL CREATE ... SEED ODBC <alias> [LIMIT n] TABLE t | QUERY sql** hands the
  rows to IMPORTSQL and writes `<T>.load.json` with `type ODBC`, the alias,
  table or query, DBMS, driver, driver file, the MASKED connection string and
  the network flag. No sha256 (there is no source file). A failed import
  removes the new table (the SEED CSV rule).
- **ODBC SCHEMA** writes schema_json_v1, the same file DDL SCHEMA FROM SQLITE
  writes: `source_name` per field, required/nullable from the driver, and an
  `x-odbc` block (alias, dbms, driver, masked connection, the source primary
  key, the source indexes as suggestions only, the source columns as
  reported). A QUERY schema is described from a one-row read.
- **ODBC IMPORT** = ODBC SCHEMA (written beside the table as
  `<T>.schema.json`, or `SCHEMA <file>` given) + `DDL CREATE DBF X64 ...
  EMIT SIDECARS SEED ODBC ...`. `APPEND` adds to the open table through
  `IMPORTSQL FILE ... FORMAT ODBC` with no schema step.

Where C1 differs from the text above, and why:

1. `QUERY <select ...>` is always LAST on the line: the statement is the
   rest of the line, so its own words (LIMIT, TO, TABLE) never collide with
   ours. `LIMIT <n>` comes before it, as in C0.
2. A bare table name lands in the DBF path slot; a relative `SCHEMA` file is
   under the SCHEMAS slot.
3. Binary columns (W) are refused by name when the schema is written: the
   bytes-safe BLOB field is OI-094, not built. Leave the column out with a
   QUERY.
4. A datetime with non-zero fractional seconds is refused by the house T
   rule (IMPORTSQL's own message); the table is removed.
5. The source primary key lands as an ordinary column (no x64 PRIMARY is
   declared), and source indexes are only listed in `x-odbc`: an index is a
   decision for the x64 table's owner.
6. SYSODBCSRC / SYSODBCIMP (section 8) are NOT in this PR: `<T>.load.json`
   records every import now; the catalog tables follow in a second PR.
7. The C0 nit is fixed: numeric columns whose driver prints no leading zero
   (".5") are read as "0.5" (`tidy_number_text`), so N values no longer show
   ".000000".

Measured (cloud, Ubuntu 24.04, unixODBC 2.3.12, SQLite ODBC 0.99991):

- ctest `dottalkpp_odbc_client_test` 57 checks PASS, live half included (new:
  tidy numbers, primary key InvoiceId, indexes reported, identifier quoting).
- `REGRESSION RUN ODBC_CLIENT` PASS (4 blocks, 2 markers).
- Chinook Invoice by ODBC IMPORT: 412 rows, I/T/C/N(12,2), NULL BillingState
  kept NULL. **Two roads agree**: DDL SCHEMA FROM SQLITE + SEED SQLITE and
  ODBC IMPORT give byte-identical `EXPORT ... CSV` files (413 lines).
- Loopback through our own Linux x64base driver: CASCADE_GL_Journal 20 rows,
  Debit 2600.000000 (leading zero fixed).
- QUERY import (11 rows), LIMIT 7, APPEND LIMIT 5 (7 -> 12), IMPORTSQL FORMAT
  ODBC QUERY append (13), empty source table lands empty.
- Refused with nothing left: BLOB column, fractional timestamp, DELETE
  statement, existing target without OVERWRITE, unknown alias, unmatched
  column, a closed connection.

Not proven in the cloud, for the Grimwood check: MSVC build, imports from
Access (ACE), SQL Server (ODBC Driver 18) and the installed Windows x64base
driver.

Next: Grimwood C1 check after merge; then SYSODBCSRC / SYSODBCIMP; HELP
store rebuild after merge.

## 16. Catalog tables as built (SYSODBCSRC / SYSODBCIMP, 2026-12-16 PT)

Owner's go 2026-12-16 PT ("go" on the catalog tables after C1). Plan posted in
the lane thread before code. Prior art followed:

- Outside: Visual FoxPro CREATE CONNECTION keeps named connections in the
  database container (DBC); SQL Server keeps linked servers in sys.servers;
  Access keeps linked-table connect strings in the database file. So saved
  connections belong to the DATABASE, not to the machine or the user.
- Tree: SYSRULE / SYSRULEBIND (AIF-184, `src/cli/rule_catalog_write.cpp`):
  per-database tables in SCHEMAS, a supersede chain (minted id, ACTIVE T/F,
  VER_AT UTC, BY_MEMBER), one FLOCK per write; `<T>.load.json` already
  records each import's source.

As built (`src/cli/odbc_catalog.{hpp,cpp}`, the ODBC command in
`src/cli/cmd_odbc.cpp`):

1. Both tables live in the current database's SCHEMAS folder. They are made on
   first use by the engine's own DDL: the schema_json_v1 text is written as
   `<TABLE>.schema.json` beside the table and `DDL CREATE DBF X64 ... FROM`
   runs (one definition, dogfooded).
2. SYSODBCSRC: SRC_ID, ALIAS, FORM (DSN/DRIVER), SRC_NAME, KEYWORDS (memo, one
   non-secret KEY=value per line), CRED_TGT (the credential-store target NAME),
   AUTH (ENTRA or blank), READ_ONLY (T), ACTIVE, VER_AT, BY_MEMBER.
   - `ODBC CONNECT <alias> ... SAVE` saves only after the connection opened.
     A change retires the live row (ACTIVE F) and appends a new one; an
     identical save writes nothing ("already saved, unchanged").
   - `ODBC CONNECT <alias>` alone reconnects from the live row through the same
     gates (host.shell, host commands, network for a non-local driver) and
     re-checks every saved keyword as CONNECT checks a typed one, so a row
     edited by hand to carry PWD= or SAVEFILE= is refused.
   - `ODBC FORGET <alias>` retires the live row; the row is kept (ACTIVE F) and
     an open connection stays open.
   - No password is ever stored: CONNECT refuses secret keys before SAVE is
     reached, and the password stays in the OS credential store.
3. SYSODBCIMP: IMP_ID, AT, BY_MEMBER, ALIAS, SRC_TABLE, QUERY (memo), TARGET,
   MODE (CREATE/APPEND), ROWS, COLS, RESULT (OK/REFUSED), MESSAGE, LOAD_JSON.
   One row is appended for every ODBC IMPORT that reached a live connection,
   OK or refused. MESSAGE is the line that explained the refusal (the IMPORT
   output is copied while it prints). An import refused before a connection
   exists (unknown alias, gate) is not recorded.
4. Read both with USE, LIST and SQLSEL; there is no second viewer.

Measured (cloud, Ubuntu 24.04, unixODBC 2.3.12, SQLite ODBC 0.99991; proof
`labtalk/proofs/runs/20261216_aif205_catalog_cloud.txt`):

- SAVE x2, reconnect from the saved row, identical SAVE = unchanged, changed
  keyword (READONLY=1) = new row, unknown and forgotten aliases refused.
- 4 imports recorded: CREATE 412 rows / 9 cols OK; existing target REFUSED
  with its message; QUERY CREATE 11 / 3 OK with the SELECT in the memo;
  APPEND 4 / 3 OK.
- `REGRESSION RUN ODBC_CLIENT` PASS (5 blocks, 3 markers: new OCL-T6 gated
  saved-connection verbs, OCL_T7 no catalog made); IMPORTSQL_CSV, DDL_SEED_CSV,
  SQLITE_IMPORT, JSON_ROWS, CMDHELP_ROOTS PASS.

Not proven in the cloud, for the Grimwood check: MSVC build, a saved
connection with CRED <target> (Credential Manager) and the Access / SQL Server
drivers.
