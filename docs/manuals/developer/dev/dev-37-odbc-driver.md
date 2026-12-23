# DEV-37 ODBC Driver Internals

```yaml
page_id: DEV-37
title: ODBC Driver Internals
status: ACCEPTED
review: ACCEPT
accepted_by: member.derald (2026-12-07)
review_note: "Owner accepted without line review, 2026-12-07; Known-gaps decisions remain open."
anchor: ANCHOR-ODBC-DRIVER
last_verified: 2026-12-06
evidence_classes: [SOURCE, MEASURED]
lane: AIF-177
```

How the x64base ODBC driver is built, what it exports, how a statement travels
from the Windows Driver Manager to the same SQL core, table buffer, journal and
locks the DotTalk++ CLI uses, and how the driver is tested. The user view
(installing, connecting, what can be written) is `docs/manuals/user/odbc.md`;
this chapter is the inside.

**This chapter was written from the source and from fresh measurements, not
from memory.** Every path, line and ruling below was read out of
`bindings/odbc/src/driver.cpp`, `src/session/session.cpp`,
`include/session/session.hpp`, `bindings/odbc/CMakeLists.txt`,
`bindings/odbc/RELEASE_NOTES.md`, `cmake/X64baseSqlselCore.cmake`,
`include/sqlsel/dml_context.hpp`, `include/sqlsel/select_context.hpp`,
`include/xbase_locks.hpp`, `src/cli/sqlsel_statement.cpp`,
`src/CMakeLists.txt`, `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md`
and `docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` at commit
`94f35f9b0` (2026-12-06), with none of those files modified in the working
tree. The measurements are in `docs/manuals/developer/evidence/dev-37/`, taken
the same day on Windows x64, MSVC Release. Line numbers are as of that commit
and will drift; the function names next to them will not. The chapter carries
**no counts**: section 10 gives the command that measures each one.

## 1. Why this exists

A database client (Excel, Access, .NET `System.Data.Odbc`, `pyodbc`,
LibreOffice Base) speaks ODBC, not DotTalk++. The driver lets such a client
read and write x64base tables **without a second database engine**: a
statement sent over ODBC runs through the same SQLsel core, table buffer,
write-ahead journal, group commit, cross-process locks and index maintenance
as the same statement typed at the CLI. A CLI user and an ODBC client on the
same table are two owners of one engine, not two engines.

The driver is **experimental**. Every source file in `bindings/odbc` carries
`status: experimental` in its `@dottalk.file` banner. There is no installer,
it is Windows x64 only, and production security is an open gate
(`bindings/odbc/README.md`). The contract is
`docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md` (experimental,
review-needed); its "Write mode (WM-1..WM-9)" section governs where it
disagrees with the read-only spike text above it.

## 2. Architecture

A call goes through four layers, top to bottom.

**2.1 The ODBC ABI: `bindings/odbc/src/driver.cpp`.** Every exported entry
point is a `X64_ODBC_API` function. Handles (environment, connection,
statement, descriptor) are one `Handle` struct (`driver.cpp:75`) in a handle
table; the connection handle owns a `Session`. The seams worth knowing:

- `SQLDriverConnectW` (`driver.cpp:539`) and `SQLConnectW` (`:307`) parse
  `DRIVER=`/`DSN=`, `DATABASE=` (the data root) and `ACCESS=READWRITE` (the
  write opt-in, OW2), and construct the `Session`.
- `SQLExecDirectW` (`driver.cpp:2010`) is the statement router. It refuses
  non-ASCII SQL text (`HYC00`), runs data-at-execution first when a parameter
  asks for it (WM-10b), binds parameter markers, refuses transaction-control
  text (`0A000`, OW11), and then splits on the leading verb: INSERT, UPDATE
  and DELETE go to `Session::execute_dml` (refused `25006` on a read-only
  connection), everything else to `Session::execute_select`. SQLsel
  diagnostics become ODBC diagnostics by their own `sqlstate()`.
- `SQLEndTran` (`driver.cpp:602`) and its helper `end_transaction`
  (`driver.cpp:589`) commit or roll back one connection's transaction; on an
  environment handle, every connected connection in turn, with no two-phase
  commit across connections.
- `SQLFetch` (`driver.cpp:2245`) applies the read-side NULL policy (section 5).
- `supported()` (`driver.cpp:278`) is the list `SQLGetFunctions` advertises
  (section 4).
- `ColumnFacts facts(...)` (`driver.cpp:1080-1100`) is the one description of a
  column, shared by `SQLDescribeColW`, `SQLColAttributeW` and `SQLColumnsW` so
  the three cannot disagree.

**2.2 The session: `include/session/session.hpp`,
`src/session/session.cpp`** (moved from `bindings/odbc/` by AIF-203 L1 into
the shared library `x64base_session`, `cmake/X64baseSession.cmake`, which the
JDBC server `x64base_sqld` will link too; same code and line numbers).
`odbc::Session` (`session.hpp:46`) is one
connection's view of a data root. It owns cursors; callers never see a
`DbArea`. Per connection it holds a `sqlsel::SelectContext` and its own
`sqlsel::DmlContextPtr` (`session.cpp:109`, `:122`), created at
`session.cpp:256` by `sqlsel::create_dml_context`: its own lock owner, table
buffers, journals and transaction. Other seams:

- `settle_journal` (`session.cpp:473`): before a table is first read or
  written, a committed-but-unapplied journal is replayed by a read-write
  connection (`dottalk::table::recover_table_buffer_journal`, `:492`) and
  refused by a read-only one (`:522`, section 9 of the user page).
- `attach_indexes` (`session.cpp:418`): after a write table opens, binds the
  indexes the write must keep current, or refuses the statement.
- `mark_indexes_after_partial_commit` (`session.cpp:384`): after a decided
  commit that did not finish applying, marks bound indexes for rebuild; for
  an LMDB index it sets the needs-rebuild mark
  (`xindex::cdxmeta::set_needs_rebuild`, `:395`).
- `execute_dml` (`session.cpp:544`) opens a transaction in manual-commit mode
  (`BEGIN` at `:569`) and runs the statement (`:572`); `end_transaction`
  (`:528`) sends `COMMIT` or `ROLLBACK` (`:538`); `execute_select` (`:670`)
  calls `sqlsel::execute_select` (`:738`).

**2.3 The SQL core: one source list, two builds.**
`cmake/X64baseSqlselCore.cmake` holds the one list of engine sources the SQL
core is built from (`X64BASE_SQLSEL_CORE_SOURCES`): `sqlsel_statement.cpp`,
the tuple builder, the expression engine, field validation and constraints,
and the commit and rollback cores (`table_commit_core.cpp`,
`table_rollback_core.cpp`, `group_log.cpp`). The CLI compiles them into
`dottalkpp`; the driver compiles them as `sqlsel_native` with
`SQLSEL_CORE_ONLY`, which drops the shell adapters. The CLI's configure checks
that every file in the list is compiled into `dottalkpp`, so the two builds
cannot drift apart silently (WM-3e). The entry points the session calls are
in `src/cli/sqlsel_statement.cpp`: `create_dml_context` (`:4632`),
`execute_select(const SelectContext&, ...)` (`:6318`) and
`execute_dml_statement(DmlContext&, ...)` (`:6465`), declared in
`include/sqlsel/select_context.hpp:76` and `include/sqlsel/dml_context.hpp:56-60`.

**2.4 The engine underneath.** `bindings/odbc/CMakeLists.txt` adds
`src/xbase`, `src/memo` and `src/xindex` from the tree as they stand: the same
`DbArea`, memo store and index providers the CLI links. Locking is
`include/xbase_locks.hpp`: `new_owner()` per connection, the write-intent
ladder `try_lock_table_intent` (OW4, `xbase_locks.hpp:164`), shared reader
leases `try_lock_read` (D6, `:113`), and the host-aware stale rule
`sidecar_owner_provably_dead` (WM-12, `:145-149`).

No ODBC diagram exists under `docs/manuals/assets/diagrams/` (checked
2026-12-06); none is linked here.

## 3. Build and flavors

**Two flavors, one source** (`bindings/odbc/CMakeLists.txt`, cache variable
`X64BASE_ODBC_FLAVOR`):

| Flavor | DLL | Index layer | Configure |
| --- | --- | --- | --- |
| `nolmdb` (default) | `x64base_odbc.dll` | file-backed only (CNX, INX, native CDX), like `DOTTALK_INDEX_MODE=LEGACY`; nothing links LMDB | `cmake -S bindings/odbc -B build/odbc-check -A x64` |
| `lmdb` (WM-14) | `x64base_odbc_lmdb.dll` | a disk `.cdx` is an LMDB index, like `DOTTALK_INDEX_MODE=LMDB`; LMDB linked statically from vcpkg (`x64-windows-static-md`), so no `lmdb.dll` | add `-DX64BASE_ODBC_FLAVOR=lmdb -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake` |

The two DLLs have different file names so both can be registered side by side.

**Version stamping.** `X64BASE_ODBC_VERSION` is set in
`bindings/odbc/CMakeLists.txt` and nowhere else. CMake zero-pads it and writes
`x64base_odbc_version.hpp` and `.rc` from `src/driver_version.hpp.in` and
`src/driver_version.rc.in`; the driver answers it with the flavor through
`SQLGetInfo(SQL_DRIVER_VER)` and `SQL_DBMS_VER` (`driver.cpp:778`) in the form
`##.##.#### <flavor>`, and the DLL's file version resource says the same.
What each version changed: `bindings/odbc/RELEASE_NOTES.md`, with one tag per
flavor (`odbc-vX.Y.Z-nolmdb`, `odbc-vX.Y.Z-lmdb`).

**Test hooks.** `X64BASE_ODBC_TEST_HOOKS` (default OFF) compiles the commit's
crash points (`X64BASE_ODBC_TEST_CRASH_AT`, WM-9). The shipped driver has them
off; the inspection harness turns them on for its own build.

**Outputs.** `ctest ... -R odbc_driver_build_and_test` (section 7) builds the
nolmdb flavor into `build\odbc-check\Release\`. The inspection harness builds
into `build-odbc-inspect` (nolmdb) or `build-odbc-inspect-lmdb`.

**Registration (development only).** There is no installer. On the
development machine a driver is registered by hand, 64-bit, from an elevated
shell, with its DLL under `%ProgramData%\x64base\odbc\`
(`docs/manuals/user/odbc.md`, section 2). A development build can be
registered beside it under its own name. The driver is 64-bit only: a 32-bit
process gets `IM003` (system error 193), and on the development machine the
default `pwsh` is 32-bit, so every ODBC command is run with
`%ProgramFiles%\PowerShell\7\pwsh.exe`. The tests never register anything:
see section 7.

## 4. The exported surface

Four lists describe the surface and must agree:

1. `bindings/odbc/src/driver.def` -- what the DLL exports.
2. The `X64_ODBC_API` definitions in `driver.cpp` -- what is implemented.
3. `supported()` (`driver.cpp:278`) -- what `SQLGetFunctions` advertises.
4. The "Current exported function surface" table in
   `docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md` -- what is promised.

`tools/selfdoc/check_odbc_surface.py` (`status: candidate`, AIF-181) reads all
four as text, plus the `[DllImport]` entry points in
`tools/odbc_inspect/OdbcProbe.cs` (what the probe matrix calls), and grades
each export: **FAIL** (exported but not defined, or the like), **REVIEW**,
**NOTE**, **OK**. It builds nothing and changes nothing.

The 2026-12-06 run is
`docs/manuals/developer/evidence/dev-37/odbc_surface.json` with its console
`odbc_surface.console.txt`. In that run the four lists agree for every export,
and every export is named in the contract; the NOTE rows are exports the probe
client does not call directly. The anchor row's earlier note, that the
contract left many exports unnamed, no longer holds: the contract's export
table now covers `driver.def`.

## 5. Read path

**Types.** `sql_type` and `ColumnFacts facts` (`driver.cpp:1080` on) map DBF
field types to ODBC types; the storage types themselves are dev-08's subject
(`dev-08-dbf-x32-x64-formats.md`). Rulings that shape the mapping:

- C is `SQL_CHAR`, never `SQL_VARCHAR` (D5).
- Integer N is typed by width (owner ruling 2026-12-05): N(1..4,0)
  SMALLINT, N(5..9,0) INTEGER, N(10..18,0) BIGINT; wider or with decimals
  DECIMAL.
- A result column outside the decodable types is refused `0A000`
  (`driver.cpp:2077-2078`).
- A datetime (T) column is `SQL_TYPE_TIMESTAMP`, size 23, 3 decimals, always
  UTC (DQ-0250 step 5, 2026-12-22; read since driver 0.3.9; 0.3.8 and
  earlier refused it, `0A000`). `timestamp_struct` in `driver.cpp` parses the text with the
  same rule the index keys use (`include/xindex/datetime_key.hpp`).

- **Numbers stay text until the last step** (DQ-0235 step 5, 2026-12-23). SQLsel
  hands the driver decimal digits, and `copy_cell` converts them to the C type
  asked for. `copy_numeric` fills a `SQL_NUMERIC_STRUCT` from an `ExactDecimal`
  (`include/cli/expr/exact_decimal.hpp`); `numeric_struct_text` goes the other
  way for a parameter, whose digits then reach SQLsel as a written number. No
  double is involved in either direction. The precision and scale a program sets
  live in `DescRecord`, one per bound column or parameter, filled by
  `SQLSetDescFieldW`. With no scale set the driver keeps every decimal and names
  the scale in the structure. ODBC's own default is 0, which would silently turn
  12.50 into 12.
- `fit_numeric_columns` widens a computed column to its values. The precision
  reported stops at 38, the most any client takes for a DECIMAL.

**NULL and blank.** ODBC has no "blank"; xBase has no NULL in most fields.
`SQLFetch` (`driver.cpp:2263-2285`) applies two rules:

- A blank **N or F** field reads as SQL NULL, always, in both flavors, with
  no diagnostic (owner ruling 2026-12-05, from 0.3.2; `RELEASE_NOTES.md`).
- A blank **D or L** field is refused (`22007` for a date, `22018` for a
  logical) unless the connection set attribute `12001`
  (`X64_ATTR_BLANK_AS_NULL`, `driver.cpp:39`), which returns it as NULL with
  an `01000` info diagnostic (D1).

The rulings D1-D7 (owner, decision cards, 2026-12-01 to 2026-12-03) are
recorded in `X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` section 10:

| Ruling | Summary |
| --- | --- |
| D1 | Blank date or logical: error on fetch by default; a connection attribute opts in to NULL with an info diagnostic. No sentinel values. |
| D2 | A refused table lock is `40001`, retryable. |
| D3 | SELECT inside an open transaction sees that transaction's own staged rows. |
| D4 | UPDATE or DELETE without WHERE stays refused, `0A000`. |
| D5 | x64 C columns are reported as `SQL_CHAR`. |
| D6 | Shared reader lock files for JOIN and SELECT reads; a read-only connection may create lock sidecars but never writes table bytes. |
| D7 | Memo columns use the traditional mapping: text memo as long character data, binary memo and General as long binary, both read in chunks by repeated `SQLGetData`; an unselected memo never blocks its table. |

**Memo reads.** x64 memos are read from the table's `.dtx` sidecar
(`session.cpp:144-160`, `memo_payload`); a binary-flagged memo returns its
payload bytes (D7, ODBC-018). FoxPro and VFP `.fpt` memos and General fields
are read through `xbase::fpt::read_memo` (`session.cpp:183-198`,
`fpt_payload`): a General field returns the FPT block payload byte-exact, as
the classic drivers did. Picture fields and dBASE `.dbt` memos are refused.
The memo system itself is dev-10, which is **stale** (see section 8).

## 6. Write mode

Writes are opt-in per connection (`ACCESS=READWRITE`) and x64 tables only.
The design and its rulings are
`docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md`; its section 3 is the
ruling table, summarised here. "Ruled" means an owner decision is recorded;
"recommendation" means the design follows the proposal but no ruling is
recorded in that table.

| # | Topic | Status | Summary |
| --- | --- | --- | --- |
| OW1 | Architecture | ruled (2026-12-04) | Extract the DML core with per-connection state; the driver links the CLI's core. |
| OW2 | Write access | ruled (2026-12-04) | Off by default; `ACCESS=READWRITE` opts in; DML on a read-only connection is `25006`. |
| OW3 | Lock owner, granularity | recommendation | Each connection is its own lock owner; writers stay table-level. |
| OW4 | Readers vs writer | ruled (2026-12-04) | Write-intent lock at enlistment with readers allowed; exclusivity at commit with a pending flag; single-table SELECT takes the D6 reader file. |
| OW5 | Failed commit | ruled (2026-12-04) | Roll back and report; `40001` always means the whole transaction was rolled back. |
| OW6 | Failed statement in a transaction | recommendation | Statement-level atomicity: the failing statement leaves no trace and the transaction continues. |
| OW7 | Indexes | ruled (2026-12-04, refined same day) | Every index of a written table is current before the commit releases it; CNX maintains every tag per record; never silently stale. |
| OW8 | Memo | recommendation | Memo writes copy-on-write if the store never overwrites in place; built that way in WM-10 and WM-10b. |
| OW9 | NULL vs blank on write | recommendation | Same rules as SQLsel DML; with the D1 opt-in, NULL into a non-nullable D or L stores blank. |
| OW10 | Writable formats | ruled (2026-12-04) | x64 only; dBASE, FoxPro and VFP tables are read-only, `0A000`. |
| OW11 | Transaction-control text | recommendation | `BEGIN`, `COMMIT`, `ROLLBACK` as SQL text are refused `0A000`; use `SQLEndTran` and `SQL_ATTR_AUTOCOMMIT`. |
| OW12 | Network shares | recommendation, lifted in WM-12 | Was: refuse writes on a remote root. Lifted 2026-12-05 after the host-aware stale rule and SMB measurement; two-machine run owner-reported correct 2026-12-06, logs not kept. |
| OW13 | Versioned field edits in the table buffer | ruled (2026-12-04, option B) | Make `TABLE BUFFER HISTORY` sound (64-bit write sequence, statement mark per write) and use it for OW6 savepoints. |

The scoping doc's own text says OW8, OW9 and OW11 are built (sections 8, 9,
4.2) even though their rows still read REC; the status column above copies the
ruling table and does not upgrade them.

**Transactions.** Autocommit is the default: each DML statement is its own
transaction. With autocommit off, the session begins a transaction at the
first DML statement (`session.cpp:569`) and `SQLEndTran` ends it. A
transaction may span tables and commits them under one decision. Isolation is
READ COMMITTED only.

**Locks (WM-12, host-aware).** Every lock sidecar records the host that wrote
it, by name and by a host id. A lock whose process died is cleared only on
the host that wrote it; from any other host it is presumed alive and refused
`40001` naming the host (`include/xbase_locks.hpp:145-149`). WSL counts as its
own host.

**WAL and recovery.** Writes go through the table buffer journal and group
commit of the CLI's commit core. A crash before the decision leaves nothing; a
crash after it is finished by the next read-write opener
(`Session::settle_journal`). A read-only connection refuses such a table
rather than show old rows. The ACID framing of all this belongs to dev-25,
which is **still a stub** (section 8).

**The lmdb flavor keeps CDX current.** In the lmdb flavor every LMDB-backed
CDX tag of a written table is updated inside the commit in one LMDB
transaction; a missing LMDB index refuses the write `HY000` naming
`BUILDLMDB`, and a recovery that wrote rows past the index sets the
needs-rebuild mark (`session.cpp:395`, `:498`), which the CLI honours at
`SET ORDER` until `BUILDLMDB` clears it (`RELEASE_NOTES.md`, 0.3.0). The
nolmdb flavor reads such a table and refuses to write it `0A000`. LMDB numeric
keys are stored in numeric order since 0.3.1, and an index built before that
with a numeric tag is refused until rebuilt. Indexing is dev-09
(`dev-09-indexing-inx-cnx-cdx-lmdb.md`), which is **stale**: it does not yet
describe numeric key order, the `KEY_FORMAT=2` stamp, or the refusal of an
unstamped environment (`ANCHOR-LMDB`).

**Memo writes.** Text memos on x64 tables are written copy-on-write (WM-10);
binary memos from a `SQL_C_BINARY` parameter, and long data through
`SQLParamData`/`SQLPutData` (WM-10b). M(16) token memos and engine containers
are refused `0A000`. What is left (blank-slot reads, PACK/ZAP under a writer,
Unicode, size bounds) is scoped in
`docs/maintenance/X64BASE_ODBC_MEMO_WRITE_SCOPING_V1.md`. The memo store is
dev-10 (`dev-10-memo-system.md`), which is **stale** (last verified
2026-05-24, before the memo regression set and the MW rulings).

## 7. Testing

| Check | Run (64-bit PowerShell 7) | What it covers | Evidence (2026-12-06) |
| --- | --- | --- | --- |
| Driver CTest | `ctest --test-dir build -C Release -R odbc_driver_build_and_test --output-on-failure` | Builds `bindings/odbc` into `build/odbc-check` (`src/CMakeLists.txt:659`) and runs its own suite: native session isolation, a Driver Manager connection, standalone SQLsel, the commit core, DML contexts | `evidence/dev-37/odbc_ctest.console.txt`; the inner suite, `ctest --test-dir build/odbc-check -C Release --output-on-failure`, is `odbc_ctest_inner.console.txt` |
| Probe matrix | `& "$env:ProgramFiles\PowerShell\7\pwsh.exe" -NoProfile -File .\tools\odbc_inspect\Invoke-OdbcInspection.ps1 -Label <label>` (add `-Flavor lmdb` for the other flavor) | Builds the harness, reruns the driver CTest, generates fixtures, runs every probe in `tools/odbc_inspect/probes.psd1` through `odbc32.dll`, writes a dated report and compares it with the last | nolmdb: `evidence/dev-37/odbc_inspection.md` and `odbc_inspection.console.txt`; lmdb: `odbc_inspection_lmdb.md` and `odbc_inspection_lmdb.console.txt` |
| Surface check | `python tools/selfdoc/check_odbc_surface.py --json <out>` | Section 4 | `evidence/dev-37/odbc_surface.json`, `odbc_surface.console.txt` |

**Registration in tests.** Neither the CTest nor the probe matrix installs a
driver or a DSN. Each loads the DLL through a process-local view: a volatile
scratch key under `HKCU\Software\x64base\...` holds the driver entry, and
`RegOverridePredefKey` redirects HKLM and HKCU for that process only
(`tools/odbc_inspect/OdbcProbeRunner.ps1:43-60`; `bindings/odbc/README.md`).
The harness fails its own gate if the scratch key survives
(`guard.registry-view-removed`). A crash can leave a volatile key until
logoff.

**What the 2026-12-06 evidence is.** The probe matrix ran **both flavors**
at `94f35f9b0`: nolmdb (label `DEV37-20261206`, build `build-odbc-inspect`)
and lmdb (label `DEV37-LMDB-20261206`, `-Flavor lmdb`, build
`build-odbc-inspect-lmdb`, vcpkg from `VCPKG_ROOT` or the main build's
CMake cache). Each
gate passed with no FAIL, KNOWN-GAP or SKIP rows, and each harness run reran
the driver CTest for its own flavor. The lmdb matrix has more probes than the
nolmdb one: the `lmdb.*` probes exist only there. The lmdb flavor's CLI-side
probes run the staged `dottalkpp\bin\dottalkpp.exe` (the harness's default
`-CliExe`). Both reports' source fingerprints list one untracked file,
`include/cli/workspace_persistence_grader.hpp`, which belongs to other work
and is not part of the driver build. In the console captures the user-profile
part of the scratch report path is redacted to `<USERPROFILE>`; nothing else
in the evidence is edited.

## 8. Known gaps and owed work

- **Unprobed exports.** The surface check's NOTE rows
  (`evidence/dev-37/odbc_surface.json`) are exports the probe client does not
  call directly. They are covered, if at all, by the CTest and by real
  clients. Probe them or record why not.
- **Open recommendations.** OW3, OW6, OW8, OW9, OW11 and OW12 carry no
  recorded ruling in the scoping doc's table (section 6). Either rule them or
  mark them built-and-accepted there.
- **Rulings in five places.** D1-D7 (seam hand-off), OW1-OW13 (scoping doc),
  W-a..W-g (FPT doc), the blank N/F ruling (contract) and the T-field UTC
  ruling are not in `docs/ai-friendly/R_RULING_REGISTER_V1.md`
  (`X64BASE_ODBC_MEMO_WRITE_SCOPING_V1.md`, P5).
- **Not supported** (user page, section 10): positioned updates, parameter
  arrays, DDL, `INSERT ... SELECT`, a last-inserted id, writes to non-x64
  tables, non-ASCII SQL text, isolation above READ COMMITTED,
  index tags in `SQLStatistics`, a setup dialog, an installer.
- **Chapters this one leans on:** dev-09 (indexing) and dev-10 (memo) are
  stale; dev-25 (ACID) and dev-30 (the open engine API) are stubs that point
  at the website. Until they are written, this chapter's WAL and index
  statements rest on the source and the user page, not on them.
- **UNVERIFIED** here: the two-machine lock run (owner-reported, logs not
  kept) and the client matrix (Access, LibreOffice, Excel), which this
  chapter cites from `RELEASE_NOTES.md` and the user page without rerunning.

## 9. Where to look

- `docs/manuals/user/odbc.md` -- the user page.
- `bindings/odbc/README.md`, `bindings/odbc/RELEASE_NOTES.md`.
- `docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md` -- the contract.
- `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` -- D1-D7, the
  SQLsel seam, the work-order history.
- `docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` -- OW1-OW13 and the
  WM-1..WM-14 progress log.
- `docs/maintenance/X64BASE_ODBC_MEMO_WRITE_SCOPING_V1.md` -- MW rulings.
- `docs/maintenance/X64BASE_ODBC_PDLC_V1.md`,
  `X64BASE_ODBC_SQL_INTEGRATION_V1.md`, `X64BASE_ODBC_SESSION_SPIKE_V1.md`,
  `X64BASE_ODBC_CODEVELOPMENT_CLI_GAINS_V1.md`,
  `ODBC_PEER_REVIEW_AIF177_2026-12-01.md`, and the `SESSION_CLOSEOUT_ODBC*`
  files, all under `docs/maintenance/`.
- `tools/odbc_inspect/README.md` -- the harness; `tools/odbc_inspect/reports/`
  -- earlier dated reports.

## 10. Measuring

No count is stated above; each is one command away. Run from the clone root
(`cd (git rev-parse --show-toplevel)`), in 64-bit PowerShell 7.

| Quantity | Command |
| --- | --- |
| Exports, definitions, advertised functions, verdicts | `python tools/selfdoc/check_odbc_surface.py` |
| Driver CTest results | `ctest --test-dir build -C Release -R odbc_driver_build_and_test --output-on-failure`, then `ctest --test-dir build/odbc-check -C Release` for the inner tests |
| Probe PASS/FAIL per flavor | `& "$env:ProgramFiles\PowerShell\7\pwsh.exe" -NoProfile -File .\tools\odbc_inspect\Invoke-OdbcInspection.ps1 -Label <label> [-Flavor lmdb]` |
| Banner coverage of the ODBC files | `python tools/selfdoc/audit_contracts.py --scripts-verbose` (groups `bindings/odbc`, `tools/odbc_inspect`) |
| Driver version and flavor | `X64BASE_ODBC_VERSION` in `bindings/odbc/CMakeLists.txt`, or `SQLGetInfo(SQL_DRIVER_VER)` |
| OW ruling states | section 3 of `docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` |
