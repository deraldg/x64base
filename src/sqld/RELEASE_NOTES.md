# x64base_sqld (the x64base SQL server): release notes

Experimental. The design and the as-built record are in
`docs/contracts/X64BASE_SQLD_SERVER_V1.md`; the wire protocol is
`docs/contracts/X64BASE_XWP_V1.md`.

The version is set once, in the root `CMakeLists.txt` (`X64BASE_SQLD_VERSION`
and `X64BASE_SQLD_MATURITY` on the `x64base_sqld` target), and shown by the same
rule as the engine's: 1.0 with maturity alpha reads "alpha 1.a". The next bump
is 1.1 ("alpha 1.b"); at beta only the word changes.

## Unreleased (version not bumped yet)

- `UPDATE` and `DELETE` read a memo's text. They used its number in the memo file, so
  `SET NOTES = NOTES + ' more'` stored "2 more", and `DELETE ... WHERE NOTES = '2'` deleted
  the row whose memo had that number. A memo that the statement needs and cannot read now
  refuses it. So does a row that cannot be read at all: it used to be passed over without a
  word (DQ-0466).
- Builds and runs on a Mac (AIF-181, 2026-12-29), memory limits included:
  `docs/getting-started/MACOS_QUICKSTART.md`.
- A computer with a very long name (about 40 letters) could lose a finished save of
  several tables if it crashed at that moment. Fixed (AIF-181).
- Safer for statements from strangers (AIF-215, 2026-12-28 PT, contract 9m). A login with a
  memory limit has a backstop for time too: a statement still running 3 seconds after its
  limit ends its connection. Work inside one row used to ignore the limit. More than 250
  nested brackets, `CASE` or `NOT` answer `54001`; many thousands used to end the
  connection. The member list is opened to read, so the server's user need not own it.
- `sqld_new_login` makes a new member list with one login that may only read, for a server
  on a computer of its own (`tools/sqld/public_page`).
- Limits for one login (AIF-215, 2026-12-28 PT, contract 9l): `member_limits` in
  `sqld.json` gives a member a shorter statement timeout, a memory limit, or both. A
  query past the memory limit answers `53200` and the connection stays. A login with a
  memory limit may only read. Members not listed are served as before.
- XWP 1.5 (AIF-120, 2026-12-25 PT): the server says which keys are unique (META kind 8)
  and which fields a new row must fill, with their defaults (META kind 6), so the house
  apps follow the same rules through the server as without it. Older clients get the
  same answers as before.
- Operations (2026-12-24): `build.ps1` builds the server on every Release run,
  even while it is running, and restarts it on the new build when nobody is
  connected (`start_sqld.ps1 rebuild` / `refresh`, contract 9e).
- C and V text is read in the table's own code page (DQ-0243, 2026-12-22 PT):
  the `.cpg` file, else text already UTF-8, else the page the header names, else
  Windows-1252. It was always read as Windows-1252, which garbled UTF-8 tables
  (Chinook) and DOS 850 tables.
- Searching for accented text finds its rows (AIF-196, 2026-12-24 PT): `NAME =
  '<accented text>'` matched nothing in a Windows-1252 or DOS 850 table, because the
  server compared the UTF-8 it was sent with the bytes stored. SELECT, UPDATE and
  DELETE now look for both forms with `=`, `<>`, `!=`, `IN` and `LIKE`.
- A join's columns are named by the field alone (AIF-196, 2026-12-24 PT): `SELECT o.ID` was
  sent as "o.ID", so a JDBC program that asked for column "ID" failed. ODBC already did this.
- Accented text is stored in the table's own code page (AIF-196, 2026-12-24 PT).
  INSERT and UPDATE used to put the UTF-8 they were sent into every table, which
  other programs read as garbage in a Windows-1252 or DOS 850 table. A memo still
  holds UTF-8. A character the page does not have is refused with `22018`, and
  nothing is written; it used to be stored as UTF-8.
- A computed value with a fraction can be read (AIF-196, 2026-12-24 PT). `CREDIT / 7`
  or `SAL + 0.5` in the column list ended the query with `22018`, because the
  column was described with no decimals. The server now fits a numeric column to
  the values it holds, as the ODBC driver does (ODBC-015), so `CREDIT / 7` is
  DECIMAL with 6 decimals. Found by running the ODBC probes over JDBC.
- Datetime (T) columns can be read (DQ-0250 step 5, 2026-12-22): TIMESTAMP WITH
  TIME ZONE, scale 3, as milliseconds since 1970 UTC, the encoding XWP 1.0
  already defined (10.1). They used to end the statement with an error. A
  blank T follows the blank date rule: `22007`, or NULL with `blank_as_null=1`.
- Indexes and relations over the wire (XWP 1.4, metadata viewer M5a, DQ-0095):
  META kind 4 answers index tags (JDBC `getIndexInfo` shape) and the new kind 7
  answers the relations a table declares in its DDL sidecar (JDBC
  `getImportedKeys` shape), from the same readers `DESCRIBE DATABASE` uses.
  Older clients get `0A000` for both (server contract 9i).
- Statement timeout and CANCEL (DQ-0051, contract 9h): `limits.statement_timeout_s`
  is now enforced, and CANCEL stops the target's running statement. Either one
  answers `ERROR 57014`, then READY; the connection stays. Writes are stopped only
  before anything is staged; COMMIT is never stopped.

## alpha 1.a (1.0.0) -- 2026-12-17, first versioned build

Owner 2026-12-17: "we version it starting alpha". What this build is:

- J1: process per connection, member + token login, `data.sql.read`; XWP 1.0
  to 1.3 (section 9a onward of the server contract).
- Writes by declared primary key (`data.sql.write`, per-database
  `access: read_write`), transactions, and an INSERT that returns the key the
  engine minted (XWP 1.3).
- Operations: `start_sqld.ps1` / `start_sqld.sh`, the quit event, a scheduled
  task or systemd unit.

Where the version shows: `x64base_sqld --version` (with the engine version and
commit), the listener's first log line (`event=listen version=1.0.0
maturity=alpha`), and WELCOME `server_version` ("alpha 1.a (1.0.0)").
Before this build WELCOME said "0.1.0", a placeholder.
