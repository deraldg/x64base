# DEV-49 The ODBC Command: Reading Other Databases

```yaml
page_id: DEV-49
title: "The ODBC Command: Reading Other Databases"
status: DRAFT
review: PENDING
anchor: ANCHOR-ODBC-CLIENT
last_verified: 2026-12-17
evidence_classes: [SOURCE, CONTRACT]
lane: odbc_client
related_lanes: [AIF-205, AIF-177]
related_chapters: [DEV-37, DEV-42, DEV-28, DEV-24]
summary: "The ODBC command reads other databases such as SQLite, Access or SQL Server, read-only, and lands their tables as ordinary x64 tables, with saved connections and an import history."
```

The ODBC command makes dottalkpp an ODBC *client*. Design and rulings:
`docs/maintenance/X64BASE_ODBC_CLIENT_SCOPING_V1.md` (lane AIF-205); usage
contract in `src/cli/cmd_odbc.cpp`, status `experimental`.

## 1. What it is: client, not driver

Two ODBC pieces point in opposite directions: "the driver is the door into
x64base; the client is the door out" (scoping doc).

- The **x64base ODBC driver** (AIF-177) lets other programs -- Access, Excel,
  DBeaver, SQL Server -- read and write x64base tables. Its internals are
  DEV-37; its user pages are `docs/manuals/user/odbc.md` and
  `docs/manuals/user/odbc-capability-matrix.md`.
- The **ODBC command** (this chapter) is the reverse: dottalkpp opens any ODBC
  data source (SQL Server, Access, Excel, SQLite, a DSN, or the x64base driver
  itself as a loopback test) and only ever reads it.

Code layout (scoping doc section 14): the command and gates in
`src/cli/cmd_odbc.cpp`; a portable adapter (`include/odbc_client/odbc_client.hpp`,
`src/odbc_client/odbc_client_text.cpp`: connection strings, read-only scanner,
type map); `src/odbc_client/odbc_client_live.cpp`, the only file that includes
sql.h; the catalog in `src/cli/odbc_catalog.{hpp,cpp}`. The build switch
`DOTTALK_WITH_ODBC_CLIENT` (default ON, `cmake/X64baseOdbcClient.cmake`) links
odbc32 + advapi32 on Windows and unixODBC elsewhere; a build without a driver
manager still builds and the command says which piece is missing. No change
was made to `src/xbase`.

## 2. Commands and syntax

From the `@dottalk.usage` block in `src/cli/cmd_odbc.cpp`, verbatim:

```
ODBC USAGE
ODBC STATUS
ODBC DRIVERS
ODBC DSNS
ODBC CONNECT <alias> DSN <dsn> [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA] [SAVE]
ODBC CONNECT <alias> DRIVER <driver> [<KEY>=<value> ...] [CRED <target>] [AUTH ENTRA] [SAVE]
ODBC CONNECT <alias>
ODBC FORGET <alias>
ODBC DISCONNECT <alias>
ODBC DISCONNECT ALL
ODBC TABLES <alias> [[<schema>.]<pattern>]
ODBC COLUMNS <alias> [<schema>.]<table>
ODBC QUERY <alias> [LIMIT <n>] <select statement>
ODBC SCHEMA <alias> <table> TO <schema.json> [OVERWRITE]
ODBC SCHEMA <alias> TO <schema.json> [OVERWRITE] QUERY <select statement>
ODBC IMPORT <alias> <table> TO <x64 table> [SCHEMA <schema.json>] [OVERWRITE] [LIMIT <n>]
ODBC IMPORT <alias> TO <x64 table> [SCHEMA <schema.json>] [OVERWRITE] [LIMIT <n>] QUERY <select statement>
ODBC IMPORT <alias> <table> TO <open table> APPEND [LIMIT <n>]
ODBC IMPORT <alias> TO <open table> APPEND [LIMIT <n>] QUERY <select statement>
ODBC CRED SET <target> USER <user name>
ODBC CRED CLEAR <target>
ODBC CRED LIST
```

Examples from the same block:

```
ODBC CONNECT chin DRIVER SQLite3 DATABASE=data/chinook.sqlite
ODBC COLUMNS chin Invoice
ODBC QUERY chin LIMIT 5 SELECT InvoiceId, Total FROM Invoice ORDER BY Total DESC
ODBC IMPORT chin Invoice TO INVOICE
ODBC IMPORT chin TO BIGINV QUERY SELECT InvoiceId, Total FROM Invoice WHERE Total > 15
ODBC CRED SET pgdemo USER reporter
ODBC CONNECT pg DSN PostgresDemo CRED pgdemo
```

Rules worth knowing (usage notes and scoping doc sections 14-15):

- Aliases: a letter, then letters, digits or `_`, at most 30.
- `LIMIT <n>` comes BEFORE the statement, because a trailing LIMIT belongs to
  the SQL of SQLite, MySQL and PostgreSQL. QUERY prints 20 rows by default, at
  most 1000, and says when more were waiting. NULL prints as `.NULL.`; binary
  columns print as 0x hex.
- `QUERY <select ...>` is always LAST on SCHEMA and IMPORT lines: the rest of
  the line is the statement, so its quotes and words need no escaping.
- COLUMNS shows, per column, the x64 field it would land as (or "refused").
- 64-bit dottalkpp sees only 64-bit drivers (Access/Excel need 64-bit ACE).

## 3. Type mapping and what IMPORT writes

Ruling OC-d: the driver's map run backwards. As built in `land_type()`
(`src/odbc_client/odbc_client_text.cpp`):

| ODBC source type | x64 field | Note in source |
| --- | --- | --- |
| CHAR, VARCHAR, WCHAR, WVARCHAR, size 1..254 | C(n) | wide types: ANSI code page; unencodable text refused |
| the same, wider or unbounded; LONGVARCHAR, WLONGVARCHAR | M | UTF-8 memo |
| BIT | L | |
| TINYINT, SMALLINT | N(6,0) | |
| INTEGER | I | |
| BIGINT | N(20,0) | |
| DECIMAL/NUMERIC(p,s) | N(p+1, or p+2 with decimals; s) | capped at N(20,s), each value checked on import; more than 20 digits refused |
| MONEY, SMALLMONEY, CURRENCY (type name) | Y | |
| DATETIMEOFFSET | T | offset converted to UTC |
| REAL, FLOAT, DOUBLE | B | |
| DATE | D | |
| TIMESTAMP | T | milliseconds, taken as UTC (OC-f); finer digits round and are counted |
| TIME | C(8) | time of day as HH:MM:SS |
| GUID | C(36) | |
| BINARY, VARBINARY, LONGVARBINARY | W | reported, but refused when a schema is written (below) |
| anything else | refused | names the ODBC type; CAST it in a QUERY |

A declared `DECIMAL(p,s)` / `NUMERIC(p,s)` in the type name wins over the
reported code, because SQLite's ODBC driver reports NUMERIC(10,2) as
SQL_DOUBLE (measured on Chinook).

**ODBC SCHEMA** writes a schema_json_v1 file, the same format DDL SCHEMA FROM
SQLITE writes: each column's x64 field, `source_name` = the column name, NOT
NULL or primary-key columns required and every other field nullable, and an
`x-odbc` block (alias, DBMS, driver, the MASKED connection string, the source
key, the source indexes as suggestions only, the source columns as reported).
A column with no x64 field refuses the whole schema. A binary column (BINARY,
VARBINARY, LONGVARBINARY) lands as a BLOB field W (DQ-0084 B3b, 2026-12-18 PT):
IMPORT stores its bytes unchanged and prints the BLOB check line (values,
bytes, NULLs, SHA-256). A relative schema path goes
under SCHEMAS. A QUERY schema is described from a one-row read.

**ODBC IMPORT** never writes a second way (ruling OC-b, "land like
IMPORTSQL"). Without APPEND it writes `<table>.schema.json` beside the table
(or uses `SCHEMA <file>`), then runs `DDL CREATE DBF X64 <table> FROM` that
file `[OVERWRITE] EMIT SIDECARS SEED ODBC <alias> ...`. The rows enter
IMPORTSQL through a registered `FORMAT ODBC` reader (`importsql_ext`,
`src/cli/cmd_importsql.hpp`) and pass the same gates as CSV, JSON and SQLite:
every value typed for its field, all-or-nothing, the primary-key policy, memo
store. Per the sources:
a bare table name lands in the DBF path slot; `<table>.load.json` records the
source (type ODBC, alias, table or query, DBMS, driver, masked connection
string, network flag, rows; no sha256); a failed import removes the new table;
the source primary key lands as an ordinary column and no source index is
built; NULL into a field not declared NULL is stored blank and counted (ruling
S-c); a timestamp with a fraction of a second is refused (house T rule); an
empty source table lands empty. With APPEND the target is the table open in
the current area (USE it first, so its indexes stay current), through
`IMPORTSQL FILE ... FORMAT ODBC` with no schema step.

## 4. Saved connections and import history

Both tables are x64 tables in the current database's SCHEMAS folder, like
SYSRULE / SYSRULEBIND, made on first use by the engine's own DDL: the
schema_json_v1 text in `src/cli/odbc_catalog.cpp` is written as
`<TABLE>.schema.json` and `DDL CREATE DBF X64 ... FROM` runs. Every write
holds the table's FLOCK. Saved connections belong to the database, as Visual
FoxPro named connections live in the DBC (scoping section 16).

**SYSODBCSRC** -- saved connections:

| Field | Type | Meaning |
| --- | --- | --- |
| SRC_ID | N(10,0) | minted id |
| ALIAS | C(30) | connection alias |
| FORM | C(6) | DSN or DRIVER |
| SRC_NAME | C(128) | the DSN or driver name |
| KEYWORDS | M | non-secret KEY=value, one per line |
| CRED_TGT | C(64) | credential-store target NAME, never the secret |
| AUTH | C(10) | ENTRA or blank |
| READ_ONLY | C(1) | T |
| ACTIVE | C(1) | T live, F retired |
| VER_AT | C(20) | UTC stamp |
| BY_MEMBER | C(48) | who saved it |

- `ODBC CONNECT <alias> ... SAVE` saves only after the connection opened. A
  change retires the live row (ACTIVE F) and appends a new one; an identical
  save writes nothing ("already saved, unchanged").
- `ODBC CONNECT <alias>` alone reconnects from the live row through the same
  gates, and re-checks every saved keyword as a typed one, so a row edited by
  hand to carry PWD= or SAVEFILE= is refused.
- `ODBC FORGET <alias>` retires the live row (kept, ACTIVE F); an open
  connection stays open.

**SYSODBCIMP** -- import history, append-only:

| Field | Type | Meaning |
| --- | --- | --- |
| IMP_ID | N(10,0) | minted id |
| AT | C(20) | when |
| BY_MEMBER | C(48) | who |
| ALIAS | C(30) | connection alias |
| SRC_TABLE | C(128) | source table; empty for a QUERY import |
| QUERY | M | the SELECT, for a QUERY import |
| TARGET | C(254) | the x64 table path |
| MODE | C(6) | CREATE or APPEND |
| ROWS | N(12,0) | rows landed (APPEND: rows added) |
| COLS | N(5,0) | columns |
| RESULT | C(8) | OK or REFUSED |
| MESSAGE | C(254) | the line that explained a refusal |
| LOAD_JSON | C(254) | the `<T>.load.json` path when one was written |

One row is appended for every ODBC IMPORT that reached a live connection, OK
or refused. An import refused before a connection exists (unknown alias, a
gate) is not recorded. Read both tables with USE, LIST and SQLSEL; there is no
second viewer.

## 5. Safety

**Read-only, enforced twice (ruling OC-c).** CONNECT asks the driver for a
read-only connection (`SQL_ATTR_ACCESS_MODE`, a hint many drivers ignore).
Then the adapter's own scanner -- SQLsel exports no statement tokenizer --
accepts only one SELECT, WITH ... SELECT or VALUES statement. It understands
quoted strings, `"..."`, `[...]`, backquotes and both comment forms, and
refuses a second statement and any data-changing word outside quotes (INSERT,
UPDATE, DELETE, MERGE, INTO, CREATE, ALTER, DROP, TRUNCATE, EXEC, CALL, SET,
LOCK, PRAGMA and the rest of the list in the source). So SELECT ... INTO and
FOR UPDATE are refused too; a column literally named like one of those words
must be quoted.

**Credentials (ruling OC-e).** A password is never typed on the command
line. A KEY=value whose key is PWD, or contains PASSWORD, SECRET or TOKEN, is
refused, and so are SAVEFILE and FILEDSN (a File DSN can hold a password in
plain text). `ODBC CRED SET <target> USER <name>` takes the user name on the
line and reads the password with the no-echo prompt, so a script cannot run
it. On Windows it is a Credential Manager generic credential named
`x64base odbc <target>` (visible in Control Panel or `cmdkey /list`); elsewhere
a mode-0600 file under `~/.local/share/x64base/odbc/creds` (or
`$X64BASE_ODBC_STATE/creds`). CONNECT ... CRED reads it into memory and wipes
it after use; connection strings are always shown with every secret as `***`.
Prefer no password: `Trusted_Connection=Yes` for SQL Server, none for
Access, Excel and SQLite files. `AUTH ENTRA` adds
`Authentication=ActiveDirectoryInteractive` so Microsoft's SQL Server driver
does the Entra sign-in itself; leave out CRED with it.

**Gates.** Every verb except USAGE, STATUS and CRED LIST needs the
`host.shell` permission (owner exempt, AI members refused unless granted) and
`DOTTALK_ALLOW_HOST_COMMANDS=1`, because a driver is foreign code loaded into
the process. CONNECT also needs `DOTTALK_ALLOW_NETWORK=1` unless the driver is
one known to read local files (SQLite, Microsoft Access/Excel/Text/dBASE/
Visual FoxPro/Paradox, x64base). A DSN does not say where its server is, so
every other driver counts as network (fail-safe).

**Risk block**, as `src/cli/cmd_odbc.cpp` states it:

```
loads_external_code: CONNECT (the ODBC driver named by DRIVER or the DSN)
network_access: CONNECT and later verbs, for server drivers
reads_remote_data: TABLES COLUMNS QUERY
writes_os_credential_store: CRED SET CRED CLEAR
writes_catalog: CONNECT ... SAVE and FORGET write SYSODBCSRC; every IMPORT that reached a connection appends SYSODBCIMP (both in SCHEMAS)
mutates_table_data: IMPORT creates (or with APPEND grows) an x64 table; the ODBC source is never written
personal_data: whatever the queried database holds; printed, never stored
```

Caution: `personal_data` says "never stored", yet IMPORT, by the line above
it, stores source rows in a local x64 table. The contract has not been
reconciled on this point.

**Two engines in one process** (loopback through the x64base driver): measured
on Linux, each engine copy treats the other's locks as foreign (scoping 14).

## 6. Proofs and tests

- **ctest `dottalkpp_odbc_client_test`** (`src/tests/test_odbc_client.cpp`):
  portable checks always; live checks on a copy of the tracked Chinook.db when
  a driver manager and a SQLite ODBC driver are present, else SKIPPED -- never
  a fake pass. It accepts "SQLite3" (unixODBC) or "SQLite3 ODBC Driver" (the
  Windows installer), commit c2b4e42b1. Cloud: 50 checks at C0, 57 at C1.
- **`REGRESSION RUN ODBC_CLIENT`** (`dottalkpp/data/scripts/odbc_client_regression.dts`,
  explicit-run): PASS at C1 and again after the catalog tables.
- **Two roads agree** (C1): Chinook Invoice via SEED SQLITE and via ODBC
  IMPORT gave byte-identical `EXPORT ... CSV` files.
- Proof runs in `labtalk/proofs/runs/`: `20261215_aif205_c0_cloud.txt`,
  `20261216_aif205_c1_cloud.txt`, `20261216_aif205_catalog_cloud.txt`. All on
  cloud Ubuntu 24.04, unixODBC 2.3.12, SQLite ODBC 0.99991 -- not MSVC.

## 7. Open rulings and what is NOT built

All twelve rulings OC-a..OC-l were approved 2026-12-15 as recommended. What
landed, by commit: C0 read-only command (f2d84372c), C1 SCHEMA / IMPORT
(26f832e56), SYSODBCSRC / SYSODBCIMP (14afab42e). Not built or not proven:

- **C2** SQL Server (Trusted_Connection) on Windows; **C3** Linux/WSL build
  check, Excel sheets as tables; **C4** AUTH ENTRA against Azure SQL (no such
  source exists today).
- **Writes** (`ODBC EXEC`, `ODBC EXPORT`): a separate scoping doc (OC-c).
- **`TZ LOCAL` on IMPORT** (OC-f) is ruled but absent from the usage contract.
- **Binary columns**: land as BLOB (W) since DQ-0084 B3b; a binary column into a
  non-BLOB field, or a text column into a BLOB field, is refused by name.
- Not proven in the cloud, left for the Windows host check: the MSVC build,
  the Credential Manager round trip, Access (ACE) and Excel drivers, SQL
  Server, and loopback through the installed Windows x64base driver.

## 8. References

- `docs/maintenance/X64BASE_ODBC_CLIENT_SCOPING_V1.md` -- design, rulings, as built (sections 14-16).
- Source: `src/cli/cmd_odbc.cpp`, `src/cli/odbc_catalog.{hpp,cpp}`, `src/odbc_client/`,
  `src/cli/cmd_importsql.hpp` (`importsql_ext`), `src/tests/test_odbc_client.cpp`.
- The other direction: `docs/manuals/user/odbc.md` (user) and DEV-37 (internals).
