# x64base SQL Server (`x64base_sqld`) -- Design Contract V1 (ruling J-c)

Date: 2026-12-12 (Pacific). Status: **Sub-rulings S-a..S-g APPROVED by Derald
2026-12-12 1:28 PM PT, all as recommended. Design only, no code.**
Part of phase J0 (with the XWP protocol spec, still to write). Lane AIF-196. Parent:
`docs/maintenance/X64BASE_JDBC_DRIVER_SCOPING_V1.md` sections 7 and 13; ruling J-c
(APPROVED 2026-12-12: a new dedicated process, reusing the BBS auth code but not the BBS
daemon process). The owner named J-c a focus item. Author: Claude, requested by Derald.

Marks: **[V]** verified in source at development 8a3b41b9c (file:line given), **[I]**
inferred, **[REC]** recommendation, **[RULED]** already decided.

---

## 0. Summary

`x64base_sqld` is a small C++ server, built from this tree, that lets clients on the same
machine (and later, after a security review, other machines) run SQL against x64base
tables over TCP. The JDBC driver is its first client. It:

1. **runs one worker process per client connection** (the PostgreSQL model), started by a
   small listener process, because the engine's per-connection core is serialized behind
   one process-wide lock today (section 2);
2. reuses the ODBC driver's session core (`x64odbc::Session`), lifted into a shared
   library that the ODBC DLL and the server both link (ruling J-d);
3. authenticates each connection with the BBS member-token check, through a new pure
   verify function that does not touch the process-wide login state (section 4);
4. serves **named databases** from a config file, never client-supplied paths;
5. binds 127.0.0.1:8766 by default and is read-only by default.

---

## 1. Decisions already made (do not re-derive)

| Ruling | Source | Effect here |
| --- | --- | --- |
| J-a own Type 4 driver + own protocol | JDBC scoping s13 | this server speaks XWP |
| J-c dedicated server process | JDBC scoping s13 | this document |
| J-d reuse the ODBC session core | JDBC scoping s13 | section 3 |
| J-f port 8766, loopback | JDBC scoping s13 | section 6 |
| J-g member token auth, TLS off loopback | JDBC scoping s13 | section 4 |
| J-h loopback until the J4 security review | JDBC scoping s13 | section 6 |
| J-i new grants through `USER GRANT` | JDBC scoping s13 | section 5 |
| J-m read-only first; writes after ODBC WM-3 | JDBC scoping s13 | section 8 |
| D1-D7, SQLSTATE table | ODBC hand-off s6, s10 | answers match ODBC exactly |
| OW2 writes opt-in, default read-only | ODBC write-mode s3 | section 8 |
| OW3 each connection is its own lock owner | ODBC write-mode s3 | free in the process model |

---

## 2. Process model (the central design choice)

### 2.1 What the session core can do today [V]

- `bindings/odbc/src/driver.cpp:131` declares one `std::recursive_mutex mutex;` for the
  whole driver, taken by every entry point (`:172`, `:339`, `:380`, `:712`, `:734`, ...).
- `bindings/odbc/src/session.cpp:74-78`: "The engine's index and recovery code reports on
  std::cout ... The driver's global lock serializes connections, so one statement at a time
  holds the stream." `QuietStdout` swaps `std::cout`'s buffer, which is process-wide.
- The SQL hand-off section 7 lists the other process-wide state: the shell engine,
  `static SqlTransactionState`, table buffer state keyed by work-area slot, and
  `current_owner()` "singleton per process" (`include/xbase_locks.hpp:50`).
- On the other side, **cross-process** coordination is the engine's strong point: lock
  sidecars are pid-stamped with stale-owner recovery, D6 added shared reader lock files,
  and WM-12 made locks host-aware. Two processes reading and writing one folder is
  the case the engine already handles best.

### 2.2 Options

| # | Model | For | Against | Verdict |
| --- | --- | --- | --- | --- |
| P1 | **Process per connection.** A listener accepts, authenticates nothing itself, and hands the socket to a fresh worker process (`x64base_sqld --worker`) that owns one `Session` for the life of the connection. | Real parallelism across connections **today**, with no engine change; every process-wide global (stdout, transaction state, lock owner) becomes per-connection for free; a crash or runaway query kills one worker, not the server; lock ownership is per process, which is what the lock code already expects. PostgreSQL has used this model for decades. | Process start cost per connection (tens of milliseconds on Windows) [I]; memory per connection; socket hand-off differs by OS (section 2.3). Clients should pool connections (most JDBC tools do). | **[REC] for J1.** |
| P2 | Thread per connection over today's core | One process, cheap connections. | Every statement serialized behind the driver's global mutex; a crash takes all connections down; stdout and transaction globals shared. | Not now. Revisit after OW1/WM-3 and a thread-safety audit (P3). |
| P3 | Thread per connection after the core is made thread-safe | Best throughput. | Needs the engine globals removed or made thread-local first: a large lane of its own. | Later optimization, same protocol, same clients. |
| P4 | Inside `dottalk_bbsd` | No new process. | Ruled out by J-c. | Rejected. |

### 2.3 How P1 hands a connection to a worker

- **Linux and Linux on Z:** listener `accept()`s, then `fork()`s and `exec()`s the worker
  binary with the socket on a fixed descriptor (fork+exec, not bare fork, so the worker
  starts with clean engine state).
- **Windows:** listener `accept()`s, creates the worker suspended, duplicates the socket
  into it with `WSADuplicateSocketW`, passes the protocol info over an anonymous pipe,
  resumes it. (Standard Winsock pattern; PostgreSQL on Windows does the equivalent.)
- The listener enforces `max_connections` and accepts nothing else. All protocol work,
  including AUTH, happens in the worker, so a bug in parsing never runs in the listener.
- A worker exits when its client says BYE, the socket drops, or the idle timeout passes;
  the listener reaps it and logs the exit code.

---

## 3. The shared session library (ruling J-d)

**Done 2026-12-14 PT by AIF-203 L1** (`docs/maintenance/X64BASE_ODBC_LINUX_PDLC_V1.md`):
`src/session/session.cpp`, `include/session/session.hpp`, target `x64base_session` made by
`x64base_add_session()` in `cmake/X64baseSession.cmake` (plus `x64base_session_support`
for the order/path helpers the SQL core and xindex also need). J1 calls that function;
it does not copy the session.

- New CMake library target (working name `x64base_session`) built from
  `bindings/odbc/src/session.cpp` and `bindings/odbc/include/session.hpp`, moved to
  `src/session/` and `include/session/`. Namespace stays `x64odbc` for one release, then
  renamed (`x64session`) with a forwarding header, so the ODBC driver's history and
  regression stay intact.
- Links into: the ODBC DLL (unchanged behavior, same `ODBC_DRIVER` regression as the
  guard), `x64base_sqld`, and later the MCP server (AIF-183) if it moves off the CLI.
- No behavior change in the move. The `REGRESSION RUN ODBC_DRIVER` pass counts on
  Grimwood before and after are the acceptance test.
- `QuietStdout` stays: in a worker process stdout belongs to the worker and is
  redirected to the worker's log, so engine chatter is kept, not lost.

---

## 4. Authentication

### 4.1 What exists [V]

- `dottalk::identity::login(member, secret, LoginChannel::Socket)`
  (`include/identity/identity_admin.hpp:101`, `src/identity/identity_admin.cpp:493`)
  verifies the credential and then **sets process-wide state** (`g_principal`,
  `assign_acting`, `g_authenticated`, `:511`, `:516`). Its failure messages name the cause
  ("unknown member", "has no login account", "authentication failed"); the BBS daemon
  hides them behind one "ERR auth failed" (`src/bbs/bbs_server.cpp:321`).
- Permission checks are already pure: `authorize(store, member_id, perm, scope, rt)`
  (`include/identity/identity_repository.hpp:107`), as `USER CAN` uses it
  (`src/cli/cmd_user.cpp:768-790`), after `identity_refresh_clock()` so expired grants
  are denied.
- The identity store is loaded from DBF at process start; changes need a restart to be
  seen (CLAUDE.md, "Shared store + locking").

### 4.2 Design [REC]

- **New pure function** `verify_member_credential(member, secret, channel)` returning the
  member id or one opaque failure, with no global side effects. `login()` is refactored to
  call it (one implementation of the check). This is the only identity-code change J1
  needs, and it is small.
- In P1 each worker is one member for its whole life, so after verification the worker
  may also call `login()` itself to set its own process state; the pure function exists
  so the check can be unit-tested and reused by a threaded P3 later.
- Wire answer on any failure: `ERROR 28000 "authentication failed"`. The real cause goes
  to the server log only.
- Failed AUTH: the worker closes after one failure; the listener rate-limits by source
  address (default 5 failures per minute, then refuse for 60 s).
- **Fresh identity per connection:** because each worker loads the identity store when it
  starts, a token revoked or a grant expired with `USER` commands takes effect on the next
  connection without a server restart. (Long-lived connections keep their check until
  they reconnect; `identity_refresh_clock()` runs before each statement's permission
  check so time-based expiry still applies.)
- The owner's credential is never placed in the server config, a test, or a service
  account. Services and tests use their own members (`member.ai.regression` precedent).
- TLS: not in J1-J3 (loopback only). J4 adds TLS and the remote bind after the security
  review; the AUTH message is refused off loopback without TLS.

---

## 5. Authorization [REC]

Two new permissions in the identity catalog, granted with `USER GRANT`:

| Permission | Allows | Default holders |
| --- | --- | --- |
| `data.sql.read` | connect, catalog, SELECT on any named database the server serves | owner; granted per member |
| `data.sql.write` | DML and transaction control (phase J5 only) | owner only until J5 rulings |

Names are proposals (sub-ruling S-d). Checked with `authorize(...)` at AUTH (read) and
per DML statement (write). A per-database grant scope is possible later through the
`Scope` argument; v1 is server-wide.

---

## 6. Configuration, network and files

### 6.1 Config file [REC]

`sqld.json` (path given with `--config`; default beside the data root, untracked; an
example `sqld.example.json` tracked). JSON per the owner, 2026-12-17 ("i like json too"),
amending S-f: read with nlohmann/json, which the tree already uses, with `//` and
`/* */` comments allowed (`ignore_comments`), so no YAML library is added:

    {
      "listen":    { "host": "127.0.0.1", "port": 8766 },   // J1-J3: loopback only
      "limits":    { "max_connections": 16, "statement_timeout_s": 300,
                     "idle_timeout_s": 1800, "max_batch_rows": 5000 },
      "databases": {                                       // named, never client paths
        "cascade":    "D:/code/ccode/dottalkpp/data/systems/cascade_erp",
        "tpch_sf001": "D:/code/ccode/dottalkpp/data/systems/tpch_derived/sf0_01"
      },
      "access": "read_only",                               // default; J5: read_write allowed
      "log": "D:/code/_sqld_logs/sqld.log"
    }

J5 (2026-12-17): a database value may also be an object,
`"cascade": { "path": "D:/...", "access": "read_write" }`, which overrides the top-level
`access` for that database. `access` is `read_only` (default) or `read_write`.

The object form may also carry `"lmdb": "D:/..."`, the folder that holds that database's
LMDB index environments (`<table>.cdx.d`). Without it the session derives the folder as
the CLI does from its data root (`<data root>/lmdb`, the data root being the nearest
folder at or above the database whose `sys` holds the engine catalog). That is right for
a database inside the main data tree and WRONG for a copy of one: a copy has no `sys` of
its own, so its writes would open the main tree's environments of the same name and
leave the copy's own indexes stale. A copy that carries its own environments names them
here. The folder must exist (startup error otherwise). The worker logs the folder it
used on `auth_ok` (`lmdb="..." lmdb_from=config|derived`) for a read-write session.

One member's connections may be given lower limits than the server's (AIF-215, 9l and 9m):

    "member_limits": {
      "member.ai.sqlpage": { "statement_timeout_s": 10, "memory_mb": 1024 }
    }

`statement_timeout_s` is 1 to the server's own value; `memory_mb` is 128 to 1048576. Either
may be left out. A member not named here is served as before.

Database paths are resolved and canonicalized at start; a database whose folder does not
exist is a startup error, not a runtime surprise. Client requests name a database key;
unknown keys get `3D000` (invalid catalog name).

### 6.2 Network [RULED J-f, J-h]

- Default `127.0.0.1:8766`. Exclusive bind (`SO_EXCLUSIVEADDRUSE` on Windows,
  `SO_REUSEADDR` on POSIX), copying the BBS daemon's reasoning.
- Remote access is phase J4: TLS, then non-loopback bind, then the Tailscale route as in
  open PR 25. Not before the security review.

### 6.3 Data root and shared files

The server opens tables in place, in the same folders the CLI, the BBS daemon and the
ODBC driver use, and relies on the engine's cross-process locks. It never copies data.
LMDB flavor follows the build (as the ODBC driver has nolmdb and lmdb flavors); J1
starts with the nolmdb flavor, matching the non-LMDB ODBC driver that is a permanent
supported flavor.

---

## 7. Operations

| Item | Design |
| --- | --- |
| Binary | `x64base_sqld` (`.exe` on Windows), CMake target beside `dottalk_bbsd`; Linux build from J1 (WSL), s390x under AIF-186 |
| Start/stop | `start_sqld.ps1 start|stop|restart|rebuild|refresh|status|register|unregister` (pattern of `start_dtbbsd.ps1`); Linux `start_sqld.sh` (as built: 9e) |
| Windows service | scheduled task `X64baseSQLD`, boot trigger, runs as a **dedicated low-privilege local account**, not SYSTEM (the BBS daemon's SYSTEM task is why rebuilding it needs an elevated kill) [REC, sub-ruling S-e] |
| Linux service | systemd unit, own user |
| Log | one line per event: time, worker pid, member, database, event (connect, auth ok/fail, statement class, rows, SQLSTATE, ms, disconnect). No row data, no tokens, no SQL text unless the server's own `--log-sql` switch is on |
| Health | `PING` on the protocol; `status` prints listener pid, workers, uptime, config path |
| Shutdown | listener stops accepting, sends workers a shutdown signal, waits `grace_s` (default 10), then kills; an open write transaction (J5) rolls back, which the journal already guarantees after a crash |

---

## 8. Read-only first, writes later

- J1-J4: the worker opens its `Session` with `read_write=false`. DML gets `25006`
  (read-only SQL transaction), the same SQLSTATE the ODBC driver gives on a read-only
  connection (OW2).
- J5: `access: read_write` per database in the config **and** `readOnly=false` on the
  connection **and** `data.sql.write` granted. All three, or `25006`/`42501`.
- J5 waits for ODBC WM-3 (the per-connection DML core) so the server's write path is
  the ODBC driver's write path, not a second one. (WM-3 landed; J5 built 2026-12-17,
  section 9c.)

---

## 9. Acceptance for J1

1. CTest `sqld_smoke` (Windows and WSL): start the server on a scratch config, connect
   with a test client, AUTH with a test member, list tables, `SELECT COUNT(*)` on a
   fixture table, read a memo column larger than one batch, get `25006` on an INSERT,
   get `28000` on a bad token, disconnect; server log has one line per step and no token.
2. Parallelism: two clients each run a slow SELECT; elapsed time is close to one, not two
   (proves P1).
3. Crash isolation: a worker killed mid-query leaves the listener and the other worker
   running; no lock sidecar is left behind after stale-owner recovery.
4. `REGRESSION RUN ODBC_DRIVER` pass counts unchanged after the session-library move.

## 9a. J1 as built (step 3, 2026-12-17 PT)

Measured in the cloud (Linux, g++ 13): `sqld_smoke` PASS, 70 checks; negative control
(the `data.sql.read` check removed) fails the no-grant case. Windows (MSVC) is owed: the
Windows branches compile under MinGW only, so the hand-off below is unproven until the
smoke runs on Grimwood.

| Item | As built |
| --- | --- |
| Target | `x64base_sqld` in the root `CMakeLists.txt` beside `dottalk_bbsd` (option `DOTTALK_BUILD_SQLD`, ON). The SQL core is built from `cmake/X64baseSqlselCore.cmake` as `sqld_sqlsel_core`; the session and its support sources (`cmake/X64baseSession.cmake` lists) are compiled into the exe, as `dottalk_bbsd` compiles `path_state`/`path_resolver`, so the root `xindex` target is unchanged. Identity and `src/security` sources as `dottalk_bbsd`. |
| Sources | `src/sqld/`: `sqld_main.cpp` (listener, hand-off), `sqld_worker.cpp` (one connection), `sqld_values.cpp` (XWP 10 mapping), `sqld_text.cpp` (accented text in searches), `sqld_config.cpp`. Codec `include/xwp/xwp.hpp`; sockets `include/xwp/xwp_net.hpp` (moved from `src/sqld/sqld_net.hpp` in step 4 so clients share it). |
| Hand-off | Linux: fork+exec, socket on fd 3. Windows: worker created suspended, `WSADuplicateSocketW`, protocol info over an anonymous pipe whose read end is the only inherited handle (`PROC_THREAD_ATTRIBUTE_HANDLE_LIST`). The cancel key goes by environment, never the command line. |
| Config | `sqld.json` as 6.1, plus `data_root` (required): the DATA folder whose `metadata/identity` catalog members log in against. Unknown keys, a non-loopback host, a missing folder and `access` other than `read_only` are start-up errors. Example: `tools/sqld/sqld.example.json`. A database value is the folder that holds the tables (as the ODBC driver's DBQ). |
| Capacity | The listener counts live workers; at `max_connections` it still hands the socket to a worker started with `--at-capacity`, which answers `53300` after HELLO, so the listener never parses the protocol. |
| Rate limit | A worker exits 28 after a failed AUTH; the listener counts those per address (5 a minute, then refuse for 60 s, by closing at accept). |
| AUTH | `verify_member_credential`, then `login` (Socket channel), then `agent_permitted("data.sql.read")` after `identity_refresh_clock()`. Every failure answers `28000`; the log line names the cause and never the token. |
| Text | C values are decoded in their table's code page (`include/xbase/code_page.hpp`: `.cpg` override, else already UTF-8, else header byte 29, else Windows-1252; DQ-0243, 2026-12-22 PT), never the OS's, so a client sees the same text whichever OS serves it. Memo text arrives UTF-8 from the session (D7). SQL text arrives UTF-8 and the engine compares stored bytes, so accented text in a comparison is rewritten to the bytes of the statement's tables (`src/sqld/sqld_text.hpp`, AIF-196, 2026-12-24 PT): `=`, `<>`, `!=`, `IN`, `LIKE` and `NOT LIKE` try the page's bytes and UTF-8; other uses (`<`, `BETWEEN`, function arguments) take the page's bytes, but stay UTF-8 in a Windows-1252 table with no override. The column list, `GROUP BY` and `ORDER BY` stay as sent. A statement over tables with different pages is treated as Windows-1252. Text that is a column's whole value in `VALUES` or `SET` is stored as the column holds it: the table's code page in a C field, UTF-8 in a memo, `22018` when the page lacks a character (the same store step as the ODBC driver's Unicode parameters). Accented text inside a larger stored expression, and an `INSERT .. SELECT`, stay as sent. |
| META | Kinds 1 (`getTables`, 10 columns), 2 (`getColumns`, 24 columns) and 3 (`getPrimaryKeys`, 6 columns) in JDBC order. JDBC `short` columns (`KEY_SEQ`, `SOURCE_DATA_TYPE`) go as INTEGER: XWP 1.0 has no SMALLINT. `TABLE_CAT` is the database key, `TABLE_SCHEM` NULL, `PK_NAME` `PK_<TABLE>`. Kinds 4 and 5 answer `0A000` until a client needs them. |
| Added SQLSTATEs | `24000` FETCH of an id that is not open; `08006` the database folder could not be opened after AUTH (then close). |
| Log | One line per event (listen, connect, auth_ok, auth_fail, statement with class/rows or SQLSTATE/ms, meta, disconnect, worker_exit, stopping, stopped). Worker stdout (engine chatter) goes to `<log>.engine` on Linux. |
| Shutdown | SIGTERM/Ctrl-C to the listener: it stops accepting, signals workers (SIGTERM on Linux; a named event `Local\x64base_sqld_stop_<pid>` on Windows), waits 10 s, then kills. An idle worker answers `57P01` and closes. |

### 9b. Step 4 as built (2026-12-17 PT): display hints and the Cascade app as a client

| Item | As built |
| --- | --- |
| XWP 1.1 | `kMinor` 1. WELCOME negotiates min(client, server); a 1.0 client is served 1.0 unchanged. |
| META kind 6 | Display hints, 22 columns: `TABLE_CAT`, `TABLE_SCHEM`, `TABLE_NAME`, `COLUMN_NAME`, `ORDINAL_POSITION`, `X64_TYPE`, `FIELD_LENGTH`, `FIELD_DECIMALS`, `CAPTION`, `CAPTION_SOURCE`, `CAPTION_MSGID`, `FORMAT`, `FORMAT_SOURCE`, `DISPLAY_WIDTH`, `DISPLAY_WIDTH_SOURCE`, `ALIGN`, `ALIGN_SOURCE`, `HIDDEN` (`YES`/`NO`), `HIDDEN_SOURCE`, `HELP`, `HELP_SOURCE`, `DOMAIN`. Every hint is sent, derived ones included, with its provenance (AIF-201 `DESCRIBE`). Read on the server by `x64odbc::Session::describe_display` = `describe_fields` + `overlay_all`, the reader `DESCRIBE`, the GUI and the ODBC driver already use. A 1.0 client asking kind 6 gets `0A000`. |
| Client library | `include/xwp/xwp_client.hpp`: blocking client (connect, AUTH, QUERY with FETCH/CLOSE, META, BYE). `sqld_smoke` keeps its own client on purpose. |
| Cascade app | `gui/uidef/uidef_data_server.cpp`: the `uidef::data::Provider` over XWP, built into `cascade_app` (`UIDEF_WITH_SERVER`). Chosen when `UIDEF_SERVER=host:port/db` is set (`cascade_app.run.ps1 -Server`); the host then makes no engine and opens no table. Grid = `SELECT` with fetch_size = the grid's row limit (rest CLOSEd); ordered = `ORDER BY` the declared key (META 3); drill-down FOR `FIELD = value` = `WHERE`, any other FOR refused on the status bar; status = row N / M of the result; table spelling from META 1 (the server is case-sensitive on Linux); edits refused until J5; `blank_as_null=1` so blank dates do not stop a grid. |
| Web page | `gui/web` (Next.js) over the JavaScript client `bindings/js`: one shared connection, `read_only=1`, `blank_as_null=1`; menu, designed screens, table list, first rows and display hints (META 1 and 6). `cascade_app.run.ps1 -Web`. Its SQL box, `/sql` (AIF-215), has a second connection and its own login, `member.ai.sqlpage`, held by `member_limits` (9l). A program on the same computer asks `POST /api/sql` with its own member and token and gets JSON (AIF-215 step 2; `gui/web/README.md`, "SQL for programs"). |
| Smoke | `sqld_smoke` 79 checks: kind 6 shape, stored caption/format/width/help, hidden, derived caption provenance `default:name`, type facts, and `0A000` for a 1.0 client. |

Measured in the cloud (Linux, g++ 13, Xvfb): `cascade_app` in client mode against a local
`x64base_sqld` over the Cascade copy shows the same captions, formats and drill-downs as
local mode (Customers -> Sales orders, AR invoices -> AR payments, Reports); closing the
window sends BYE (worker exit 0). Windows not run.

NOT CLAIMED in step 3 (CANCEL and the timeout done in 9h): CANCEL closes without a reply but does not yet stop the target's
statement (a SELECT runs to completion inside the session before rows stream);
`statement_timeout_s` is read but not enforced; acceptance items 2 (timed parallel slow
SELECT) and 3 (crash isolation) are not automated yet (the smoke proves two sessions in
two workers at once, nothing about timing); `start_sqld.ps1` / `.sh` and the service
registration (S-e) are not written; Windows not run.

### 9c. Step 5 as built (2026-12-17 PT): writes by primary key (phase J5, XWP 1.2)

| Item | As built |
| --- | --- |
| XWP 1.2 | `kMinor` 2. `read_only=0` in HELLO (refused `0A000` from a 1.0/1.1 client); DML answered COMPLETE with the affected count and the verb as tag; TXN `T` (autocommit on/off, commit, rollback); READY `'T'` while a transaction is open. Spec section 7.11; golden conversation 7. |
| Config | `access` per database (6.1). WELCOME's `access` param is the database's. |
| Gates | In order: `read_only=0` asked, database `read_write`, `data.sql.write` held now (`identity_refresh_clock` + `agent_permitted` per statement; log `event=write_denied`), one statement, target table declares a primary key (`55000` otherwise, 7.7a). Other write verbs `0A000`; transaction verbs as text `0A000`. |
| Write path | `x64odbc::Session::execute_dml` (opened `read_write` only when both the client and the database ask), `set_manual_commit`, `end_transaction`: the ODBC driver's own path, so locks, journals, index upkeep and refusals (an LMDB index that cannot be opened is refused, not skipped) are the same. A connection that ends with a transaction open is rolled back by the session. |
| Engine rules seen | The primary key is minted by the engine and never written (`23000`), so INSERT names other fields and UPDATE cannot change the key; NULL into a field not declared NULL is `23000`. |
| Cascade app | Connects `read_only=0` (falls back to read-only against an older server). edit_begin reads the cell and the row's key (the key is selected even when the grid hides it); the key field, keyless tables and a read-only database are refused with a sentence. edit_stage = TXN autocommit off (first edit) + `UPDATE <table> SET <field> = <literal> WHERE <key> = <value>`; the grid refills and shows the staged value; status bar `[N staged, not committed]`. Commit edits / Roll back = TXN commit / rollback, then autocommit on. One connection = one transaction across all grids. Literals: text `'...'` with `''`, numbers checked, dates `DATE 'YYYY-MM-DD'`, logicals `TRUE`/`FALSE`, blank number/date `NULL`. |
| Smoke | `sqld_smoke` 133 checks, adding: each gate, `42501`, `55000` (UPDATE and INSERT), `0A000` for DDL, BEGIN text and two statements, autocommit UPDATE/INSERT/DELETE seen by a second connection, minted key, key write `23000`, manual commit with READY `'T'`, rollback, commit, no-op commit, rollback on disconnect, autocommit on commits, literal round trip, TXN from a 1.1 client `08P01`. Negative control (the key gate disabled) fails the two `55000` checks. |

Measured in the cloud (Linux, g++ 13, Xvfb): `cascade_app` against `x64base_sqld` on a
keyed Cascade copy with `access: read_write` and `data.sql.write` granted: a Customers
contact edit staged (another connection still saw the old value), committed (then it
saw the new one); a phone edit rolled back; the Customer ID cell refused as the key.
Windows not run.

NOT CLAIMED in step 5 (both done in 9f): no optimistic check that the cell still holds the value it was
read with (last write wins); no INSERT or DELETE from the app; READY `'F'` not sent;
CANCEL and `statement_timeout_s` as in 9b; Windows not run.

### 9d. Per-database LMDB folder (2026-12-17 PT)

| Item | As built |
| --- | --- |
| Config | `"lmdb"` in a database's object form (6.1); allowed keys `path`, `access`, `lmdb`. |
| Session | `x64odbc::Session::set_lmdb_root(folder)`: every `SysScope` the session opens sets the engine's `LMDB` path slot to that folder instead of `<sys parent>/lmdb`. Default unchanged, so the ODBC driver behaves as before. |
| Worker | Calls it right after making the session when the database names a folder; logs `lmdb=` / `lmdb_from=` on `auth_ok` for a read-write session. |
| Smoke | 134 checks: the writable test database names its own folder and the log says `lmdb_from=config`. |

Measured in the cloud (Linux, strace): with `"lmdb"` set, the worker's UPDATE opened
`<copy>/CASCADE_Customers.cdx.d`; without it, `<data root>/lmdb/CASCADE_Customers.cdx.d`
(the main tree's environment of the same name).

FINDING, not fixed here (engine core, owner's scope call): the same measurement showed
the LMDB data file byte-identical after the UPDATE. The commit's index upkeep
(`IndexManager::capture_delete_snapshot_for_current_record`, `listTags`) assumes a CDX
tag is named exactly like its field; Cascade's long field names have shortened tags
(`CUSTOMER_C` for `Customer_Code`), so no tag is found and none is maintained, with no
message. This affects the ODBC driver and buffered COMMIT too. Until it is fixed, a
Cascade database stays `read_only` in the server.

The ODBC driver derives the folder the same way and has no setting for it: a DSN over a
copy of a database writes the main tree's environments. Not changed here.

### 9e. Operations as built (2026-12-17 PT): start, stop, status, service

| Item | As built |
| --- | --- |
| Windows | `start_sqld.ps1 start|stop|restart|status|register|unregister` at the clone root (`-Config`, default `dottalkpp\data\sqld.json`; `-Exe`, default the newest Release `x64base_sqld.exe` under `build*`). start creates the listener through `Win32_Process.Create`, so it has no parent shell (a server started from a Remote Control shell died with it, 2026-12-17), and asks for `CREATE_BREAKAWAY_FROM_JOB`. Corrected 2026-12-24: the server is still in a job object, but not the WMI provider host's, as this row used to say. Measured on Grimwood with probe processes: that host is not a member, hundreds of ordinary programs are, the job has no kill-on-close and no limits, and a probe started this way outlived its killed starter. So start no longer warns about the job. Not measured: the WMI host itself exiting, and sign-out (which normally ends the session's programs). One server ended silently on 2026-12-17 between 08:05 and 08:22 with no crash event and no log line; the cause is still unproven. `register` (the scheduled task) is the route for a server that must start at boot and run without a signed-in user. start then waits up to 15 s for the port. stop sets the listener's named event `Local\x64base_sqld_quit_<pid>` (new: a detached listener has no console for Ctrl-C; log `event=quit_requested`), waits `-GraceSeconds` (20), and only then kills the listener and its workers. status: pid, start time, uptime, workers, STALE when the exe on disk is newer than the running server, the task, the last log lines. |
| Windows, new build (2026-12-24) | `build.ps1` (Release, Visual Studio) brings the server up to date on every run (only what changed is compiled), by calling `start_sqld.ps1 rebuild`. rebuild links in place; if the running server holds the exe (LNK1104) it renames the exe to `x64base_sqld.exe.prev-<stamp>` and links again. Then refresh: a server older than the exe is restarted only when it has no workers, because a restart ends connections and rolls back their open transactions. With clients connected, or when it runs from the task or from another exe, it is left alone and the script says so. refresh never starts a stopped server, and deletes `.prev-*` copies nobody runs. After a rebuild and before the restart, the old listener starts new connections from the exe path, so they run the new worker. `rebuild -NoRestart` only links. |
| Windows service (S-e) | `register -Account <user>` (elevated): scheduled task `X64baseSQLD`, at startup, run level Limited, restart 3 times a minute apart. Refuses SYSTEM, LocalService, NetworkService, Administrator, a missing local user, and a member of Administrators. Asks the account's Windows password once (Get-Credential) and hands it to `Register-ScheduledTask`. A task-started server runs in another session, where `Local\` events are not visible, so stop falls back to killing it: stop the task first. |
| Linux | `start_sqld.sh start|stop|restart|status` (`--config`, `--exe`, `--grace`): `setsid nohup`, the listener found by its exact `--config` argument (setsid may fork), pid in `<config dir>/tmp/sqld/sqld.pid`, console output in `sqld.console.log` there; port checked in `/proc/net/tcp` (a test connection would start a worker); stop = SIGTERM, grace, then SIGKILL of the listener and its children. |
| Linux service | `tools/sqld/x64base-sqld.service` (example systemd unit): own user, `KillMode=mixed`, `TimeoutStopSec=20`, `Restart=on-failure`, `NoNewPrivileges`, `ProtectSystem=full`. |

Measured in the cloud (Linux): `start_sqld.sh` start (twice: the second says already
running), a query served, status with the pid file removed (found by command line),
stop -> log `stopping` / `stopped`, nothing left running. `start_sqld.ps1` parses with
0 errors in PowerShell 7.4 on Linux and reads ports and logs from a config with `//`
comments; its Windows actions are NOT run (no Windows in the cloud). The listener's quit
event compiles under MinGW; not run on Windows yet.

NOT CLAIMED (both done in 9h): `statement_timeout_s` is still read and not enforced, and CANCEL still does
not stop the target's statement (9b); both change what a client sees, so they wait for a
plan.

### 9f. Rows from the app (2026-12-17 PT, DQ-0047, XWP 1.3)

Owner choices that day: after "works" on server editing, the next dev-queue item; on the
card "How should the app learn the key of a row it just added?" Derald chose "Server
returns the new key".

| Item | As built |
| --- | --- |
| XWP 1.3 | `kMinor` 3. An INSERT that commits answers ROW_DESC (the declared primary key fields) + ROWS (one per inserted row) + COMPLETE; inside a transaction NOTICE `01000` instead (the key is minted at COMMIT). Spec section 7.12. |
| Engine seam | `dottalk::rowkeys::minted_rows_arm` / `minted_rows_take` (include/cli/row_key_plan.hpp): COMMIT's `apply_one_recno` (src/cli/table_commit_core.cpp) notes each appended row's minted keys when, and only when, the calling thread armed it. Observer only; it writes nothing and changes no decision. Worker log adds `keys=N` to an INSERT's `affected=`. |
| Optimistic edits | edit_begin keeps what the cell showed; edit_stage sends `UPDATE t SET f = new WHERE key = k AND f = <shown>` (an empty cell: `(f IS NULL OR EMPTY(f))`, because a blank N or D reads NULL over the wire but is not `IS NULL` in SQLSEL, measured). 0 rows: the app reads the row again and says "Someone changed this row since the grid read it: F was X, now Y. Nothing staged" (or that it was deleted). B, M, T and G cells are not compared. |
| Delete row | Button and the Delete key. Confirmation names the row (key and the first shown values). Staged like an edit: `DELETE FROM t WHERE key = k AND <every shown comparable field still reads what the grid showed>`; Commit edits removes it, Roll back keeps it. |
| Add row | Button "Add row...": a form with one box per field the grid shows (captions from META kind 6; never the key; B, T, G left out). Refused while edits are staged (the key is minted only when a row is written), against a keyless table, a read-only database and a pre-1.3 server. INSERT names only the filled fields, commits at once, the reply's key selects the new row in the grid ("Added the row with Customer_ID 7."). |
| In-process mode | DONE in DQ-0057 (same day): Delete row takes the Workbench's own delete route (TABLE BUFFER ON, `DELETE` on the row, checked on the buffer's delete flag), staged until Commit edits. Add row runs the same `SQLSEL INSERT` the server runs, inside the app; the key comes from the same COMMIT observer. Refused while an SQL transaction is open or edits are staged. The literal rules both providers use live in `gui/uidef/uidef_sql_literal.hpp`. The grids hide this table's deleted rows under `SET DELETED ON` (the session default), as LIST and the server's SQL do; before that a committed delete stayed on screen in-process. |
| Re-reads | Owner 2026-12-17: "shouldn't it be automatic". No Refresh button. A grid re-reads after an edit, a refused edit or delete (so the current value shows), Commit edits, Roll back, Add row, Delete row, and whenever a tab change brings it on screen. Resetting the sample data stays the launcher's `-Reset` (owner: "you already have it in"). Owner 2026-12-25 PT ("yes"): without the server, a grid that comes back on screen keeps its rows, its picked row and its place when nothing was written to its table since; anything written, by this app or another program, makes it read again. The check compares the table file itself (`Cursor::since_read`, `gui/uidef/uidef_data.hpp`). It reads each time, as before, where it cannot be certain: changes staged, a memo field, an index's order, a table over 64 MB, and over the server, whose protocol has no sign that a table changed. |
| Smoke | `sqld_smoke` 151 checks, adding: WELCOME 1.3; one-row INSERT returns its key (BIGINT, the minted value); two-row INSERT both keys in order; a 1.2 client's INSERT gets COMPLETE only; INSERT inside a transaction gets the NOTICE and no rows, and its rollback leaves no row; the app's optimistic predicates for C, N(8,2), D, L, a changed value (0 rows) and an empty cell (N and D blank); log `affected=2 keys=2`. |

Measured in the cloud (Linux, g++ 13, Xvfb) on a writable Cascade copy: Add row with
code, name and credit limit -> key 7 returned, row selected; another connection then set
the new row's contact; editing that cell in the app was refused with "Contact_Name was
(blank), now Kim Ode. Nothing staged"; Delete row confirmed, staged (status bar
`[1 staged, not committed]`), Add row refused while staged, Commit edits removed it (a
second connection counts 6 rows). Windows not run.

In-process, measured the same day (Linux, Xvfb, a copy of the Cascade tables): Add row -> key 8, selected; Delete row confirmed, Commit edits -> the row is gone from the grid and flagged deleted in the DBF; a CLI `REPLACE` from another process while the app showed another tab appeared on switching back. Screens in the project files, cascade-sample-app/local-rows-2026-12-17. Windows not run.

NOT CLAIMED: the CDX/LMDB upkeep of an app INSERT/DELETE on a real Cascade copy is not
measured in the cloud (that copy's indexes were set aside); the Grimwood check covers it.

### 9g. Versions (2026-12-17 PT)

Owner: "we version it starting alpha"; "yes" to the Cascade app having its own.
The server and the app each carry their own version, set once in CMake
(`X64BASE_SQLD_VERSION` / `_MATURITY` in the root CMakeLists.txt;
`CASCADE_APP_VERSION` / `_MATURITY` in gui/uidef/CMakeLists.txt), rendered by
`dottalk::version::release_label_of`, the rule behind the engine's "beta 1.e".
Both start at 1.0 alpha = "alpha 1.a". The server shows it in `--version`, the
listener's first log line (`version=1.0.0 maturity=alpha`) and WELCOME
`server_version` ("alpha 1.a (1.0.0)"; was a "0.1.0" placeholder); the app in its
window title and console log. Smoke 153 checks both server places. Release
notes: src/sqld/RELEASE_NOTES.md and the app folder's RELEASE_NOTES.md.

### 9h. Statement timeout and CANCEL (2026-12-17 PT, DQ-0051)

Owner ruling (card, 2026-12-17 PT): "Check points in the engine". Rejected: stop only
while rows stream; end the worker process.

- Stop flag: `include/sqlsel/interrupt.hpp` (`sqlsel::interrupt`). One per process,
  which is one per session here (process per connection). Unarmed it costs one atomic
  load per check. Armed it reads the clock every 64 checks and asks the cancel poll at
  most every 100 ms. The reason is sticky: once a statement is stopped, every later
  check point in that statement stops too.
- Check points in `src/cli/sqlsel_statement.cpp` (marked `DQ-0051 check point`): the
  raw block cursor (sequential and positioned), the execution build, the join source
  materialize, the lean stages, the join outer and inner loops, the scan loop, the
  parallel scan workers and the row visitor. A stopped SELECT answers ONE diagnostic,
  `57014` (`DiagnosticCode::Canceled`), with no rows: a cut result is never returned
  as a success.
- Writes: INSERT, UPDATE and DELETE check once, after the rows to change are found and
  before anything is staged or a memo is written (`refuse_if_stopped`). A stopped
  autocommit statement rolls back its own scope; inside an explicit transaction the
  statement has no effect and the transaction stays open. COMMIT is never stopped.
- Server: each statement arms the flag with `limits.statement_timeout_s` (0 = no
  timeout) and disarms it after. The first page of rows is checked between rows too; a later FETCH
  sends rows that are already computed and is not stopped.
  The client gets `ERROR 57014` ("canceling statement due to statement timeout" or
  "... due to user request"), then READY; the connection and the session stay.
- CANCEL route: XWP 7.9. The cancel connection is served by its own worker, so it
  tells the target through a marker file: `<data root>/tmp/sqld_cancel/<port>/`
  `<session>-<hash>.live` while the session lives, `.cancel` to ask. `<hash>` is
  BLAKE2b-128 of the session's cancel key, so only a holder of that key can name the
  file; a wrong key or a closed session changes nothing (log `cancel_request
  delivered=no`). The cancel connection is still closed without a reply.
- Log: `cancel_request delivered=yes|no`, `statement_stopped reason=timeout|cancel`.

Measured in the cloud (Linux, g++ 13): `sqld_smoke` 168 checks, adding a 1,000-row
fixture and a three-way join that would run for minutes: timeout (limit 2 s) answers
57014 within the window and the next SELECT on the same connection works; CANCEL with
the right key answers 57014 "user request" in under 2 s and the connection continues;
a wrong key is ignored (the statement times out instead). SQLSEL regression specs run
unarmed (DML, DML_NULL, JOIN_FAMILY, PARALLEL, SUBQUERIES, AGGREGATES, SET_OPS,
SELECT_V1, ADVANCED_JOIN, LEFT_JOIN): same results as the base build. Windows not run.

NOT CLAIMED: the CLI has no way to arm the flag yet (no ESCAPE / SET TIMEOUT wiring;
`escape_on` in Settings is still unused); a statement stuck inside one long engine call
with no check point (a single huge sort, an index build) stops only when that call
returns.

### 9i. Indexes and relations (2026-12-19 PT, XWP 1.4, metadata viewer M5a, DQ-0095)

Owner "go" on M5 (2026-12-19 PT): the metadata viewer works over the server.
The server answers two more META kinds, from the readers `DESCRIBE DATABASE`
uses, so a client over the server and `DESCRIBE DATABASE` over the folder
cannot disagree.

| Item | As built |
| --- | --- |
| XWP 1.4 | `kMinor` 4. Kinds 4 and 7 are answered only to a 1.4 client; an older one gets `0A000` (as kind 6 to a 1.0 client). `column_pattern` is not used by either kind. |
| META kind 4 | Indexes, JDBC `getIndexInfo` shape, 17 columns: `TABLE_CAT`, `TABLE_SCHEM`, `TABLE_NAME`, `NON_UNIQUE` (BOOLEAN), `INDEX_QUALIFIER`, `INDEX_NAME`, `TYPE` (always 3, tableIndexOther), `ORDINAL_POSITION` (1: one key per tag), `COLUMN_NAME` (NULL for an expression tag or a renamed field), `ASC_OR_DESC`, `CARDINALITY`, `PAGES`, `FILTER_CONDITION` (the last four NULL), then `X64_CONTAINER` (path relative to the database folder, never absolute), `X64_FORMAT` (CDX/CNX/INX), `X64_KEY_LEN` (NULL after BUILDLMDB: the keys live in the env), `X64_ERROR`. One row per tag, unique tags first, then by name. Read by `cli::tableidx::table_index`: the container WORKSPACE OPEN would attach, the tag directory read read-only, each tag matched to its field. |
| META kind 7 | Imported keys (foreign keys), JDBC `getImportedKeys` shape, 19 columns: `PKTABLE_CAT`, `PKTABLE_SCHEM`, `PKTABLE_NAME`, `PKCOLUMN_NAME`, `FKTABLE_CAT`, `FKTABLE_SCHEM`, `FKTABLE_NAME`, `FKCOLUMN_NAME`, `KEY_SEQ`, `UPDATE_RULE`, `DELETE_RULE` (java.sql.DatabaseMetaData values: CASCADE 0, RESTRICT 1, SET NULL 2, NO ACTION 3, SET DEFAULT 4; unnamed = 3), `FK_NAME`, `PK_NAME` (`PK_<TABLE>` when the parent has a declared key, as kind 3 names it), `DEFERRABILITY` (7, not deferrable), then `X64_PKTABLE_DECLARED` and `X64_FKTABLE_DECLARED` (the names as the sidecar writes them), `X64_CARDINALITY`, `X64_ENFORCE`, `X64_SIDECAR`. One row per column pair; ordered by `PKTABLE_NAME`, `FK_NAME`, `KEY_SEQ`. `table_pattern` filters the foreign-key (declaring) table. Read by `cli::ddlrel::read_table_relations` from the table's `<T>.ddl.json` (DDL `EMIT SIDECARS`). |
| Table names | A sidecar may use logical names (Cascade: `Purchase_Orders` for `CASCADE_Purchase_Orders.dbf`). `cli::ddlrel::resolve_table_name` takes the table equal ignoring case, else the shortest table ending in `_<name>`: the rule the dictionary snapshot uses. An unresolved parent is sent as written. |
| Shared readers | `cli::tableidx::table_index` (new, `table_index_locate.cpp`) and `cli::ddlrel` (new, `ddl_sidecar_relations.cpp`) are compiled into `x64base_sqld` and into the CLI; `DESCRIBE DATABASE` now answers from them too (its JSON is unchanged: DESCRIBE_DATABASE, METADATA_REPORTS_GOLDEN, DDICT_FROM, DDICT_DIFF and DESCRIBE PASS). The ODBC driver is unchanged; `SQLStatistics` and `SQLForeignKeys` can call the same readers later. |
| Smoke | `sqld_smoke` 186 checks: kind 4 shape, tag order, the expression tag, X64 columns; kind 7 shape, logical names resolved (equal and by suffix), rules, PK_NAME, X64 columns; empty answers; `0A000` for 1.0 and 1.1 clients. |

Measured in the cloud (Linux, g++ 13). Windows: Check-M5 PASS on Grimwood 2026-12-19 PT.

### 9j. Two apps over one server (2026-12-19 PT, metadata viewer M5c, DQ-0095)

Owner: "open two guiapps over the server to see how they interact".
`uidef_two_client_test` runs two copies of the Cascade app's server provider
(`uidef::data::make_server_provider()`, new) as two members over one `read_write`
scratch server on a Cascade copy with CDX + LMDB, plus a plain reader and the
Workbench Metadata reader. Findings and the scenario table:
`docs/maintenance/lanes/self_describing_objects/METADATA_VIEWER_M5C_TWO_CLIENTS_V1.md`.
In short: no dirty reads; an open transaction holds the table lock
(`<T>.dbf.lock` + `.tbj.lock`, OW3), so another app's edit of any row in that table
is refused at once with `40001` and its whole transaction rolled back (D2);
optimistic checks refuse stale and deleted rows; quitting rolls back; the server's
writes keep the CDX/LMDB tag current (CLI SEEK after). App fix: after a `40001`
that ends the transaction the provider stops counting staged edits and says so.
Measured in the cloud (Linux, g++ 13); Windows: Check-M5C PASS on Grimwood 2026-12-19 PT (48/48).

### 9k. The row rules, for a client that shows them (2026-12-25 PT, XWP 1.5, AIF-120)

Owner: "all must sync", "processes and code". The student app has to follow the same
rules over its own copy and over the server, so the server says what they are.

| Item | As built |
| --- | --- |
| XWP 1.5 | `kMinor` 5. A connection below 1.5 gets kind 6 with 22 columns and `0A000` for kind 8. |
| META kind 8 | Unique keys, JDBC `getPrimaryKeys` shape, 6 columns: `TABLE_CAT`, `TABLE_SCHEM`, `TABLE_NAME`, `COLUMN_NAME`, `KEY_SEQ`, `KEY_NAME`. One row per field of each declared UNIQUE key (SYSKEY); the primary key is kind 3's. Read by `x64odbc::Session::unique_keys`, which the ODBC driver already used. |
| META kind 6 | Two more columns, `REQUIRED` (`YES`/`NO`) and `DEFAULT_VALUE` (NULL = none), from the same `describe_fields` reader. |
| The apps' client | Locks a saved row's unique codes (kind 8), refuses an ID its HARD relation's parent does not have (kind 7, one `SELECT` for each changed value), marks required boxes and shows defaults (kind 6). It edits only on 1.5 or later. The rules and their words are `gui/uidef/uidef_rules.hpp`, shared with the in-process provider, which now also commits every open window together. |
| What it is not | When this was built the server enforced no HARD relation. Since 2026-12-27 (DQ-0279 FK2) it does, for each relation recorded in the database's SYSFKEY: an unknown ID, or a delete of a record others name, is 23000, from any client. Kind 7 still reports relations from the sidecars, enforced or not. |
| Test | `uidef_same_rules_test`: the same questions to both providers over two copies of the student tables, the answers compared word for word. `sqld_smoke` checks the shapes and the refusals below 1.5. |

### 9l. Limits for one login (2026-12-28 PT, AIF-215)

Owner: "begin aif-215 -- aprroved". A row limit does not protect the computer, because a
SELECT is worked out in full before its first row is sent.

| Item | As built |
| --- | --- |
| Setting | `member_limits` in `sqld.json` (6.1). A mistake in it is a start-up error. It is read by each new worker, so it applies from a member's next login. The key is compared with the member that logged in, exactly. |
| Time | The statement timeout of 9h, with the member's own seconds. |
| Memory | Held by the operating system for the worker's process, which serves only that connection: `RLIMIT_DATA` on Linux, a job object's process memory limit on Windows (`src/sqld/sqld_memory.cpp`). macOS (since 2026-12-29) has no such limit that holds, so there the program counts its own `operator new`, which leaves out LMDB's and SQLite's memory. It counts the whole worker, not only the query. If the system refuses the limit, the connection is refused with `08006` and the log says why (`limit_fail`). |
| The answer | `53200` "This query needs more than the 1024 MB of memory this login may use. Add a WHERE or a join condition.", then READY. The worker opens a new session first, so nothing half-done is kept. |
| No short answers | The first failed allocation raises a flag that stays up until the statement ends, and sets the engine's stop flag. A SELECT that met one always answers `53200`, even where the engine's own code caught the failure and went on. |
| Reads only | A connection with a memory limit cannot write (`25006`), so running out of memory can never happen inside a commit. |
| Log | `auth_ok` carries `timeout_s=` and `memory_mb=` when they are the member's own; `statement_stopped reason=memory`. |

Measured in the cloud (Linux, g++ 13): `sqld_smoke` 344 checks. Eleven query shapes over a
Cascade copy (joins of 3 to 5 tables, DISTINCT, GROUP BY, ORDER BY, UNION, IN, SUM) with
128 MB and with 1,024 MB: each gave its answer or `53200` within a second, no worker died,
and every table read after it was correct.

NOT CLAIMED: catalog questions (META) run under the memory limit but not the time limit,
as before. Memory the engine takes outside C++ `new` (LMDB) fails with its own error.
A failure where no error can be passed on ends the worker; other connections go on.
Not run on Grimwood.

### 9m. Statements from strangers (2026-12-28 PT, AIF-215 step 3)

The owner asked for the safety work before any public page ("SURE"). The review looked at
what somebody can do who may type any SELECT as a login that only reads. The server stays
on this computer (J-f, J-h): a public page is another program in front of it
(`tools/sqld/public_page`).

| Found | Now |
| --- | --- |
| **A query could ignore the time limit.** The engine looks at the clock between rows (9h). Work inside one row, such as hashing 20 MB in each of 400 columns, ran past a 2-second limit for more than a minute, and went on after the client had gone. | The column list has its own check point for each row. For what is left, a login with `memory_mb` has a backstop: a statement still running 3 seconds after its limit ends its worker, with `event=hard_stop` in the log and exit code 57. The client sees the connection close, and the next connection is served. Such a login may only read, so no write is cut short. Other logins work as before. |
| **Very deep nesting ended the worker**, on a full stack (20,000 `ABS(`, on Linux). Other connections went on. | More than 250 levels of brackets, `CASE`, or `NOT` and signs in a row is refused with `54001`, for every login. |
| **The member list was opened for writing**, so the server's user had to be able to change its own logins. A list it could not write was not used. | It is opened to read. Only `USER SAVE` in the CLI writes it. |

Held already, and now in `sqld_smoke`: `FILE`, `FILETOBLOB` and `BLOBTOFILE`, which read
and write files in the CLI, are not functions here. Tried by hand and refused: a path or
an identity table as the table name, two statements in one, and every statement that
writes. The owner's login without a password works only at a console, never here (4).

Reading a table makes a lock file beside it, so the server's user needs to make files in
the folder, though not to change the tables.

Measured in the cloud (Linux, g++ 13): `sqld_smoke` 361 checks.

NOT CLAIMED: not run on Windows. The review read and probed the SELECT path; it was not a
fuzzing run, and no outside expert has looked. Passwords in the member list have a simple
salted hash (`set_password`), good enough on this computer only.

---

## 10. Sub-rulings (APPROVED 2026-12-12 1:28 PM PT, all as recommended)

| # | Question | Recommendation |
| --- | --- | --- |
| S-a | Process model for J1 | **P1, process per connection**; P3 (threads) later after a thread-safety audit. |
| S-b | Session library location and name | **`src/session/` + `include/session/`, target `x64base_session`**, namespace kept one release. |
| S-c | Identity change | **Add the pure `verify_member_credential`; `login()` calls it.** |
| S-d | Permission names | **`data.sql.read`, `data.sql.write`.** |
| S-e | Windows service account | **Dedicated low-privilege local account, not SYSTEM.** |
| S-f | Config format and home | **YAML `sqld.yaml`, untracked, with a tracked example.** AMENDED 2026-12-17 by the owner ("i like json too"): **JSON `sqld.json`**, comments allowed, read with nlohmann/json; untracked, tracked `sqld.example.json`. |
| S-g | `max_connections` default | **16** (Grimwood); the Surface (4 GB RAM) runs with 4. |

## 11. Open questions

- Should the listener also serve a plain-text "status" page on loopback for the AI
  Portal, or is `start_sqld.ps1 status` enough?
- When the MCP server (AIF-183) is designed, should it be a client of `x64base_sqld`
  instead of running the CLI? (Recommendation later, in that lane.)

## References

- `bindings/odbc/src/driver.cpp:131`, `bindings/odbc/src/session.cpp:74-82`,
  `bindings/odbc/include/session.hpp`.
- `include/identity/identity_admin.hpp:85-104`, `src/identity/identity_admin.cpp:493-518`,
  `include/identity/identity_repository.hpp:107`, `src/cli/cmd_user.cpp:768-790`.
- `include/xbase_locks.hpp:41-59, 109-115`.
- `src/bbs/bbs_server.cpp:308-322, 358-392`.
- `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` s7, s10;
  `docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` s2-s3.
- PostgreSQL documentation, "How Connections Are Established" (process per connection).

## NOT CLAIMED

As written 2026-12-12: no code, no CMake change, no identity change, no service registered.
Since then J1 steps 1-4 built the identity change, the codec, the server (section 9a) and the
display-hint META kind plus the Cascade app's client mode (section 9b), and later the index and relation META kinds (section 9i);
still no service registered. Process start cost on Windows is an estimate, to be measured
on Grimwood.
