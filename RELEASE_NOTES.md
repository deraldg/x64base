# x64base 1.4 (beta 1.e) -- release notes

Tag `v1.4.0-beta`. This is an evaluation release of the DotTalk++ / x64base
educational DBF runtime. It is not production-ready and is not a drop-in
replacement for a commercial xBase product.

## Changes since beta 1.e (not released yet)

Datetime (`T`) fields keep milliseconds. A value shows as `20240115120000`, or
`20240115120000.250` when the milliseconds are not zero. The table format is
the same; the room was always there. `UNOW(3)` and SQLSEL
`CURRENT_TIMESTAMP(3)` give the time with milliseconds.

Before you use an indexed datetime field, rebuild its index once: `BUILDLMDB`
for an x64 table, `REINDEX` for an `.inx` file. Until then the program refuses
that index. If a table already held milliseconds, for example one written by
FoxPro, also run `CNX REBUILD` on a CNX index and `BUILDCOL` on a column copy.
Nothing warns you about those two. Other indexes need nothing.

The ODBC driver reads datetime columns in a release newer than 0.3.8; driver
0.3.8 and earlier cannot. Update the driver at the same time as the program if
you use the LMDB one: an older driver refuses a table whose datetime index was
rebuilt.

## Upgrading from beta 1.d

LMDB indexes move to key format 3 (AIF-186): records with equal keys now come
back in record order (beta 1.d could return record 256 before record 1), and
each index records the kind of machine that built it. Every LMDB environment
built by beta 1.d or earlier is refused until it is rebuilt, with a message
that says "run BUILDLMDB". Run `.\start.ps1 -FirstRun` once after unzipping,
or `BUILDLMDB YES` on each table you indexed yourself. A fresh install builds
its indexes on first run and needs nothing more. An index copied from a
different kind of machine is refused the same way; rebuild it where it runs.

## M365: Microsoft Graph sign-in (experimental)

The DEVELOPMENT build adds `M365`, an optional connector to a Microsoft 365 or
personal Microsoft account. This release signs in (`M365 AUTH`, a device code
you enter in any browser), shows your profile (`M365 ME`) and lists your
calendar (`M365 LIST CAL`); mail and OneDrive come later. It needs Python
with `pip install msal msal-extensions`, both network switches, and the `host.shell` permission. School accounts may
need an administrator to approve the app. `M365 STATUS` shows the setup without
touching the network.

## WEB needs the network switches

Breaking change: `WEB GET`, `WEB HEAD` and `WEB FETCH` now stop with
`network is off -- set DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1`
unless both variables are set, the same rule every other network command
already follows. Set both in the shell before starting DotTalk++ if a script
of yours uses them. `WEB OPEN` and the named pages (`WEB DEFAULT`, `WEB RETRO`)
still open the browser without them. Also new: an HTTP error shows the
server's error text, `WEB HEAD` lists the response headers, and `WEB FETCH`
leaves no file behind when the server answers with an error.

## Changes since beta 1.d

New:

- Remote BBS for beta testers. `USER INVITE <member> [HOURS n] [MAIL <address>]
  [HOST <bbs-host>]` issues a one-time setup code. `BBS REMOTE SETUP`, `LOGIN`,
  `LOGOUT`, `STATUS`, `BOARDS`, `READ` and `POST` use a BBS on another machine
  over a private network such as Tailscale, and the person sets their own
  password (8 or more characters). The BBS daemon picks up USER changes made at
  the console without a restart. `BBS REMOTE REPLY` is refused by the daemon in
  this release.
- `TALK`: a house-AI talk mode at the dot prompt. It answers from the manual,
  the portal and the site FAQ, and quotes exact command help. It needs the
  local model server.
- `CONCH`: a lease lock held through the BBS daemon (`CONCH STATUS`, `QUEUE`,
  `LOG`).
- Connectors, all experimental and read-only: `MOODLE`, `CANVAS` (local verbs
  only so far) and `M365` (sign-in, profile, calendar).
- SQLSEL coverage: window functions, RIGHT and FULL JOIN, WITH and derived
  tables, ROLLUP, CAST, STDDEV, comma joins, subqueries inside AND/OR/NOT and
  inside joins, multi-key ORDER BY and Top-N.
- SQLSEL speed: WHERE uses an index when one fits (equality, range, text,
  date, IN list), hash joins and semi-joins, a planned join order, and
  constant folding.
- Benchmark bundles derived from TPC-H, TPC-DS, TPC-C and TPC-E, each with a
  reference oracle.

Changed:

- `SET INDEXTXN` is ON by default: COMMIT keeps CDX and LMDB tags current.

Fixed:

- SQLSEL compared a date field with an ISO date literal as text and returned
  wrong rows. It now also refuses an unknown name, or a qualifier that names
  no FROM table, before reading any row.
- `IMPORTSQL` loads in bulk (chunked writes, identical rows), and text fields
  keep the feed's text as written (Y/N had become T/F).
- Lock files are published complete, and aged empty ones are reclaimed.
- `datarun` warns when Windows runs it under a compatibility layer.

## Upgrading from beta 1.c

LMDB index environments now record a key format, and numeric keys sort in
numeric order. An LMDB environment built by beta 1.c that holds a numeric tag
is refused until it is rebuilt. Run `.\start.ps1 -FirstRun` once after
unzipping, or `BUILDLMDB` on the affected tables.

## Changes since beta 1.c

Commands (found while proving the user manual):

- A plain `CONTINUE` after `LOCATE` finds the next match. It used to find
  nothing.
- `LOCATE` walks the active order, the same sequence `CONTINUE` walks, and
  leaves the record pointer where it was when nothing matches.
- `LIST NEXT <n>` and `LIST REST` scope a listing from the current record.
  A bare `NEXT` is refused.
- `DOTSCRIPT OUT` captures the whole transcript, messages and errors
  included.
- `INDEX ON <field> TAG <field>` on an x64 table adds the tag to the table's
  CDX and selects it, as Visual FoxPro does. Classic tables still write
  `.inx`. `INDEX STATUS` reports the controlling order.
- `APPEND` trace output is off by default. HELP rows corrected.

Indexes and locking:

- LMDB numeric keys sort numerically, and `SEEK` compares numbers on every
  index backend (see "Upgrading from beta 1.c").
- A record write keeps every tag of a CNX index current, not only the active
  order. A buffered `COMMIT` on a VFP table with an INX index reindexes
  correctly.
- Lock files record the host that wrote them, and a stale lock is reclaimed
  only on that host, so tables on a network share are safe from two machines.
  A lost lock race no longer leaves its lock file behind.

Memo fields:

- FoxPro and Visual FoxPro `.fpt` memos are readable. Writing them is not
  supported yet, and a write is refused instead of corrupting the memo
  pointer, which earlier builds did.
- `CREATE VFP` and `COPY TO ... AS VFP` produce tables Visual FoxPro 9 opens.
  `COPY MEMO` unwraps a General field to its file.

SQL (`SQLSEL`):

- `INSERT` and `UPDATE` accept ISO dates (`YYYY-MM-DD`) into D fields and ISO
  datetimes into T fields. A T field holds UTC: a value with `Z` or no zone is
  stored as written, and an offset is converted.
- An empty value into a D field is refused with SQLSTATE 22007. Type
  refusals report 22007, 22003 or 22018.
- `CTOD` reads `M/D/YYYY`, and `INSERT` assigns the PRIMARY key when the row
  is created, as `APPEND` does.
- Transactions: savepoints per statement, a `SELECT` inside a transaction
  sees its own pending rows, and a transaction locks out other writers but
  not readers.

Identity:

- `USER TOKEN` writes the new token to a file and prints only its path.
  `USER LOGIN` and `USER PASSWD` prompt without echo.

Source only, not in this package: the experimental ODBC driver
(`bindings/odbc`) now reads and writes, including memo fields, in a plain
and an LMDB build. It still has no installer.

## Changes in beta 1.c

- Native NULL for x64 tables. A field declared NULL is stored in a trailing
  null bitmap; VFP tables keep using `_NullFlags`. `ISNULL()`, `IS NULL`
  and `COALESCE` read both.
- NULL survives conversion: `COPY TO ... AS`, `SORT TO` and the
  `MODIFY STRUCTURE` rewrite carry NULL between x64 and VFP tables. A target
  that cannot store NULL (for example `AS FOX26`) refuses and names the field
  and the count instead of writing a blank.
- NULL has its own index key and sorts lowest in an index.
- SQLSEL: NULL, `CASE`, `COALESCE`, `IS NULL`, expression aggregates,
  typed date arithmetic, and `INSERT`/`UPDATE` that write NULL.
- Character `+` and `-` concatenate as in xBase.
- Hardening: `USER SAVE` and `USER VERIFY` are owner-only and take no path;
  the journal takes an owner lock and syncs memo before the DBF.
- Source only, not in this package: an experimental read-only ODBC driver
  (`bindings/odbc`). It has no installer yet and does not return memo
  fields.

## Included

- Windows x64 runtime built from the `pro-md` preset -- the build `BUILDING.md`
  recommends: LMDB indexing and the Turbo Vision UI. The binary is built from
  the same source as the tag.
- Runtime data: the sample databases (MCC x32, VFP and x64 lanes), scripts and
  help tables.
- The Cascade ERP sample system: a 34-table manufacturing ERP as a sealed
  SQLite package (`data\systems\cascade_erp\sqlite`) and its x64base mirror
  (43 DBFs with CDX indexes, plus the `cascade_all` workspace that restores
  all 43 tables and 58 relations).
- `bin\sqlite3.exe`, the standalone SQLite shell (public domain), for opening
  the Cascade SQLite database outside DotTalk++.
- Source archive supplied automatically by GitHub.
- SHA-256 checksum for the Windows ZIP.

## First run

Unzip, then start DotTalk++ with the launcher in the unzipped folder. The first
time, add `-FirstRun` to build the LMDB indexes for the MCC x64 lane and Cascade
ERP (they are derived files and are not shipped):

```powershell
.\start.ps1 -FirstRun
```

`start.cmd` does the same for cmd.exe or a double-click, without the index
build. From it, run `DO scripts\mcc\mcc_build_x64_lmdb.dts` once inside the
shell, then `CLOSE ALL` so the session starts clean (the build leaves the twelve
x64 tables open).
Then, at the DotTalk++ prompt:

```text
DO X64                    && sets the DBF, INDEXES and LMDB paths to the x64 lane
WORKSPACE OPEN DBF CDX    && opens every x64 table with its CDX index set (LMDB-backed)
SELECT STUDENTS
SET ORDER TO TAG LNAME
SMARTLIST 10
```

Record 1 by `LNAME` should read `Anderson`. `DO X64` sets the lane's paths;
`WORKSPACE OPEN DBF CDX` opens its tables with their CDX index sets, whose tags
are LMDB subindexes. `WORKSPACE LOAD <name>` instead restores a saved workspace,
relations included -- see `cascade_all` below.

## Cascade ERP

```text
DO systems/cascade_erp/scripts/cascade_erp.dts    && x64base side: 7 tables, ordered
DO systems/cascade_erp/scripts/cascade_sql.dts    && the same data through SQLite
WORKSPACE LOAD cascade_all                        && all 43 tables + 58 relations
```

Outside DotTalk++: `bin\sqlite3.exe data\systems\cascade_erp\sqlite\cascade_precision_mfg_erp.sqlite`.
`DO scripts/cascade_env_regression.dts` checks both sides agree.
## Shell commands are off by default

`!` (run a host command), and the SFTP and SMTP helpers, are refused out of the
box: the runtime starts as the unauthenticated `member.public`, and host
commands also require an explicit opt-in. To see where you are without the
shell, use `PWD` (working directory, DATA and DBF slots) or `SETPATH` with no
arguments. To enable host commands for one session, deliberately:

1. Set `DOTTALK_ALLOW_HOST_COMMANDS=1` in the environment before starting, for
   example `$env:DOTTALK_ALLOW_HOST_COMMANDS = '1'; .\start.ps1`.
2. Act as an identity that holds `host.shell`: the owner, or a member the owner
   granted it with `USER GRANT host.shell TO <member>`. See `USER USAGE`.

Both are required; neither alone enables `!`. Leave them off unless you need
them.

## Verified for this build

- Beta 1.d, in the publication staging tree that became `main`: Windows
  `pro-md` Release builds, ctest passes 46/46, and after the LMDB rebuild
  `REGRESSION CURATED SUITE` passes 39/39. WSL (`wsl-lean`) builds from the
  same tree and its ctest passes.
- Carried from beta 1.b, not re-run for 1.d: from a fresh clone the demo
  databuild creates the three MCC lanes (STUDENTS 200 records) and the
  quickstart returns `Anderson`; the installed package (`cmake --install`)
  does the same after the first-run step above.

## Known limitations

- No atomic transaction guarantee spans DBF, memo, and index persistence.
- wxWidgets (the Workbench GUI) and the Python bindings are optional lanes and
  are not in this artifact; build them from source per `BUILDING.md`.
- The ctest profile smoke can fail on a machine where an unrelated `data`
  folder sits above the build directory: the runtime looks for `data` by
  walking up from the executable before trying the working directory.
- x64 widening is not yet proven for every command and index backend.
- Only `pro-md` and `windows-core` have been built from a fresh clone; the
  other edition presets (`windows-lean-*`, `windows-educational-lmdb`,
  `windows-development-lmdb`) have not been cold-clone certified.
- Back up data before evaluation and use disposable copies for mutation tests.
- Localization is partial: with `SET LANGUAGE TO it` (or es/fr/de) some
  report headings and labels still print in English.
- The cursor footer after `LIST` reads `Area 8 of 0 ... 511`, meaning area 8 of
  the slot range 0 to 511; the wording is being clarified.

## License

Dual-licensed: **GPL-3.0-only** (`LICENSE`), free for everyone, or a separate
commercial license for closed or proprietary use. Educational and
non-commercial use is free under the GPL. Terms: `LICENSING.md` and
<https://x64base.com/licensing/>.
