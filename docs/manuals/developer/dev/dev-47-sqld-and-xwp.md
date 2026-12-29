# DEV-47 x64base_sqld and the XWP Wire Protocol

```yaml
page_id: DEV-47
title: "x64base_sqld and the XWP Wire Protocol"
status: DRAFT
review: PENDING
anchor: ANCHOR-SQLD-XWP
last_verified: 2026-12-19
evidence_classes: [SOURCE, CONTRACT]
lane: sqld_server_readonly
related_lanes: [AIF-196]
related_chapters: [DEV-22, DEV-24, DEV-28, DEV-37, DEV-42]
summary: "How the x64base SQL server runs, how its XWP wire protocol frames reads, writes by primary key and generated keys, and how the Cascade sample app talks to it as a client."
```

`x64base_sqld` is the SQL server built from this tree. Clients connect over TCP,
log in as a member, and run SQLSEL statements against named databases. The wire
protocol is XWP (the x64base Wire Protocol), 1.0 to 1.3. The two contracts are the
authority: "contract S" below is `docs/contracts/X64BASE_SQLD_SERVER_V1.md`, "XWP" is
`docs/contracts/X64BASE_XWP_V1.md`.

## 1. What it is and why

- A small C++ server that lets clients on the same machine run SQL against x64base
  tables over TCP (contract S, section 0).
- **Process per connection** (the PostgreSQL model, sub-ruling S-a): a listener
  hands each socket to a fresh worker process that owns one session. The engine's
  per-connection core sits behind one process-wide lock and keeps process-wide state
  (stdout, transaction state, lock owner); one process per connection makes that
  per-connection with no engine change, and a crash kills one worker, not the server
  (contract S, 2.1-2.2). Hand-off: Linux fork+exec, socket on fd 3; Windows a
  suspended worker and `WSADuplicateSocketW` over an anonymous pipe (9a).
- The session is the ODBC driver's session core, moved into the shared library
  `x64base_session` (`src/session/`, `include/session/`; ruling J-d), so answers and
  SQLSTATEs match the ODBC driver (contract S, section 3; DEV-37).
- Clients name a **database key** from the server config, never a path. Unknown keys
  get `3D000` (contract S, section 6.1).
- **XWP carries values, never storage.** No DBF byte, record number, memo pointer
  or file name crosses the wire (XWP section 1).
- Server first, in-process stays: a GUI may link the engine in-process; XWP is how
  every out-of-process client reaches it (XWP section 1a).

Sources: `src/sqld/` -- `sqld_main.cpp` (listener), `sqld_worker.cpp` (one
connection), `sqld_values.cpp` (XWP 10 mapping), `sqld_config.cpp` (contract S, 9a).

## 2. How to run it

### 2.1 Build

Target `x64base_sqld` in the root `CMakeLists.txt` (option `DOTTALK_BUILD_SQLD`, ON),
which also sets `X64BASE_SQLD_VERSION 1.0.0` / `X64BASE_SQLD_MATURITY alpha`, shown as
"alpha 1.a" (`src/sqld/sqld_version.hpp`, `src/sqld/RELEASE_NOTES.md`).

### 2.2 Configuration

`sqld.json`, untracked; the tracked example is `tools/sqld/sqld.example.json`.
JSON with `//` and `/* */` comments allowed, read with nlohmann/json (contract S,
section 6.1, sub-ruling S-f as amended). Keys:

| Key | Meaning |
| --- | --- |
| `listen` | `host` and `port`; default `127.0.0.1` and `8766` |
| `limits` | `max_connections` (16), `statement_timeout_s` (300), `idle_timeout_s` (1800), `max_batch_rows` (5000) |
| `member_limits` | member key -> `statement_timeout_s`, `memory_mb` or both, lower than the server's; a member with `memory_mb` may only read (contract S, 9l), and a statement still running 3 seconds after its limit ends that connection (9m) |
| `databases` | key -> folder that holds the tables; or an object with `path`, `access`, `lmdb` |
| `access` | `read_only` (default) or `read_write`; a database object may override it |
| `data_root` | required: the DATA folder whose `metadata/identity` catalog members log in against |
| `log` | the server log file |

Unknown keys, a non-loopback host and a missing folder are start-up errors
(contract S, section 9a). The `lmdb` key names the folder of a database COPY's own
index environments; without it writes use `<data root>/lmdb` (section 6.1, 9d).

### 2.3 Binding

Default `127.0.0.1:8766`, exclusive bind. 1.x is plaintext and accepted only on
loopback; a server configured to bind elsewhere refuses to start until the J4
security review defines TLS (XWP section 2; contract S, section 6.2). The source
address is never an authorization input (XWP section 1a).

### 2.4 Start, stop, status

| Platform | Script | Actions |
| --- | --- | --- |
| Windows | `start_sqld.ps1` (clone root) | `start`, `stop`, `restart`, `rebuild`, `refresh`, `status`, `register -Account <user>`, `unregister`; `-Config` (default `dottalkpp\data\sqld.json`), `-Exe` (default the newest Release `x64base_sqld.exe` under `build*`), `-GraceSeconds` (20) |
| Linux | `start_sqld.sh` (clone root) | `start`, `stop`, `restart`, `status`; `--config`, `--exe`, `--grace` |
| Linux service | `tools/sqld/x64base-sqld.service` | example systemd unit, own user |

Behaviour (contract S, section 9e; header of `start_sqld.ps1`):

- `start` creates the listener detached (`Win32_Process.Create`) and waits up to
  15 s for the port. It keeps running when the window that started it closes, and ends at
  sign-out or a restart of Windows. `register` (scheduled task `X64baseSQLD`) is the
  route for a server that must start at boot and run without a signed-in user.
- `stop` sets the named quit event `Local\x64base_sqld_quit_<pid>`, waits the grace
  period, then kills; an open write transaction rolls back.
- `rebuild` links a new server while the old one runs, then does `refresh`.
  `build.ps1` (Release) calls it, so every house build updates the server.
- `refresh` restarts a server that is older than its exe, but only when nobody is
  connected; otherwise it says the old build is still running. It never starts a
  stopped server.
- `status`: pid, uptime, workers, STALE if the exe is newer, task, last log lines.
- `register` refuses SYSTEM, LocalService, NetworkService, Administrator and members
  of Administrators: a dedicated low-privilege local account (sub-ruling S-e).
`x64base_sqld --version` prints the version (`src/sqld/RELEASE_NOTES.md`).

### 2.5 Credentials and grants

- AUTH is a member key plus that member's token, checked against the identity
  catalog with `verify_member_credential`, then `login` (Socket channel), then the
  `data.sql.read` grant after `identity_refresh_clock()` (contract S, section 9a).
- Grants: `data.sql.read` (connect, catalog, SELECT) and `data.sql.write` (DML and
  transaction control), granted with `USER GRANT` (sub-ruling S-d; section 5).
- Every AUTH failure answers one `ERROR 28000` "authentication failed" and closes;
  the cause goes to the log only, never the token (XWP 7.2). The listener refuses an
  address after 5 failures a minute, for 60 s (contract S, 9a).
- The owner's credential is never placed in the server config, a test or a service
  account (contract S, 4.2). No XWP message administers identity (XWP 1a).

## 3. The protocol

### 3.1 Framing (XWP sections 2-4)

- The client opens with an 8-byte preamble: `'X' 'W' 'P' 0x00`, `u16 major`,
  `u16 minor` (the highest version it speaks).
- Then frames in both directions: `u8 type`, `u32 length`, payload. `length` counts
  itself (4) plus the payload, not the type byte (PostgreSQL v3 convention). Maximum
  frame 16 MiB.
- Upper-case type = client to server, lower-case = server to client, no exceptions.
- Integers big-endian; text UTF-8 without BOM or NUL; `str` and `bytes` carry a
  `u32` length; `kv` is a `u16` count of key/value pairs; `sqlstate` is 5 ASCII bytes.

### 3.2 Messages (XWP section 5)

| Client -> server | Server -> client |
| --- | --- |
| `H` HELLO, `A` AUTH, `Q` QUERY, `F` FETCH, `C` CLOSE, `M` META, `P` PING, `K` CANCEL (own connection), `X` BYE, `T` TXN (1.2) | `w` WELCOME, `a` AUTH_OK, `d` ROW_DESC, `r` ROWS, `l` LONG_CHUNK, `c` COMPLETE, `n` NOTICE, `e` ERROR, `p` PONG, `z` READY |

Conversation: HELLO -> WELCOME; AUTH -> AUTH_OK, READY; QUERY -> ROW_DESC, ROWS...,
COMPLETE, READY; FETCH -> ROWS..., COMPLETE, READY; BYE. Every answer ends with one
READY (`'I'` idle; from 1.2 `'T'` transaction open; `'F'` reserved, not sent); no
pipelining (XWP 6). WELCOME picks minor = min(client, server) and carries
`session_id` and a random `cancel_key` (XWP 7.1).

Values follow `jdbc_type` (XWP 7.6, 10.1): C -> right-trimmed `str`, N(n,0) n<=18 ->
`i64`, other N/F/Y -> canonical decimal text, D -> `i32` days since 1970-01-01, T ->
`i64` UTC ms, L -> `u8`, memo/general -> possibly LONG_CHUNK frames. Blank N/F is
NULL; blank D/L is `22007`/`22018` unless `blank_as_null=1` (XWP 10.3).

### 3.3 Versions

| Version | Added | Source |
| --- | --- | --- |
| 1.0 | connect, negotiation, AUTH, read-only SQL, batched fetch, long values in chunks, META kinds 1-3 (tables, columns, primary keys), notices and errors, PING, CANCEL, BYE | XWP section 1; contract S, 9a |
| 1.1 | META kind 6, display hints: 22 columns per field (caption, format, display width, alignment, hidden, help, domain, each with its `*_SOURCE` provenance); a 1.0 client asking kind 6 gets `0A000` | XWP 7.7; contract S, 9b |
| 1.2 | writes: option `read_only=0`, INSERT / UPDATE / DELETE answered by COMPLETE with the affected count, the TXN message, READY `'T'` | XWP 7.11; contract S, 9c |
| 1.3 | generated keys: an INSERT that commits answers with the primary keys the engine minted | XWP 7.12; contract S, 9f |
| 1.4 | META kind 4, indexes (JDBC `getIndexInfo` shape, one row per tag) and kind 7, imported keys (JDBC `getImportedKeys` shape, the relations a table's DDL sidecar declares), each with `X64_*` columns after the JDBC ones, read by the same code as `DESCRIBE DATABASE`; an older client asking either gets `0A000` | XWP 7.7; contract S, 9i |

Codec: `kMajor = 1`, `kMinor = 4` (`include/xwp/xwp.hpp`). Minor versions only add
(XWP 13). The server's own release, "alpha 1.a (1.0.0)", is WELCOME `server_version` (9g).

### 3.4 Golden vectors

`docs/contracts/X64BASE_XWP_V1_VECTORS.txt`, generated by `tools/jdbc/xwp_vectors.py`,
holds every example conversation as named frames with exact hex. It is **normative**:
a disagreement with the spec text is a bug, and changing a vector is a protocol
change (XWP section 12). Seven conversations, from connect/authenticate to 1.2
writes by primary key; no kind-6 or 1.3 answer frame yet (XWP, NOT CLAIMED).

    python3 tools/jdbc/xwp_vectors.py --write       regenerate the file
    python3 tools/jdbc/xwp_vectors.py --check       exit 1 if the file differs
    python3 tools/jdbc/xwp_vectors.py --self-test   decode every frame back and compare

## 4. Reads and writes

### 4.1 Reads

QUERY carries one SQLSEL statement, a `fetch_size` and `max_rows`. Rows come in ROWS
batches; COMPLETE says whether more remain (`more` = 1: the client sends FETCH or
CLOSE). At most one statement is open at a time (XWP sections 7.3-7.5).

### 4.2 Row identity by primary key

A row is named on the wire only by its table's **declared primary key** (the x64
field flag `X64_FIELD_FLAG_PRIMARY`, at most one field, never nullable; see DEV-24).
META kind 3 answers it. Writes target rows with `UPDATE ... WHERE <pk> = <value>`
and `DELETE ... WHERE <pk> = <value>`. A keyless table is read-only over XWP
(`55000`); the server never falls back to a record number or row position
(XWP section 7.7a).

### 4.3 Write gates (1.2)

Checked in order; the first failure answers ERROR then READY (XWP section 7.11):

1. connection opened with `read_only=0`, else `25006`;
2. database served `read_write`, else `25006`;
3. member holds `data.sql.write` now (checked per statement), else `42501`;
4. one statement, else `0A000`;
5. target table declares a primary key, else `55000`.

DDL and transaction verbs as SQL text are `0A000`: TXN (`op` 1 autocommit on, 2 off,
3 commit, 4 rollback) is the only transaction control; autocommit is the default.
Writes run on the ODBC driver's path (`x64odbc::Session::execute_dml`): same locks,
journals, index upkeep. Writing the engine-minted key is `23000`. A connection that
ends inside a transaction is rolled back (contract S, 9c).

### 4.4 Generated keys (1.3)

On 1.3 an INSERT that commits answers NOTICE..., ROW_DESC (one column per PRIMARY
field), ROWS (one per inserted row, COMMIT order), COMPLETE, READY. Inside a
transaction the key is minted only at COMMIT, so it answers NOTICE `01000` and
COMPLETE; a 1.0-1.2 connection gets COMPLETE only. The keys come from a COMMIT
observer, `dottalk::rowkeys::minted_rows_arm` / `minted_rows_take`
(`include/cli/row_key_plan.hpp`) (XWP 7.12; contract S, 9f).

### 4.5 Statement timeout and CANCEL

Owner ruling: check points in the engine (contract S, section 9h).

- Each statement arms a stop flag (`include/sqlsel/interrupt.hpp`) with
  `limits.statement_timeout_s` (0 = none); check points in
  `src/cli/sqlsel_statement.cpp`. A stopped SELECT answers one `ERROR 57014` with no
  rows (never a cut result as success), then READY; the connection stays.
- INSERT, UPDATE and DELETE check once, after the rows are found and before anything
  is staged. A stopped autocommit statement rolls back its own scope; COMMIT is
  never stopped.
- CANCEL is sent on a **new** connection: preamble, then `K` with `session_id` and
  `cancel_key`. The server closes that connection without a reply; a wrong key
  changes nothing (XWP section 7.9). Inside the server the cancel worker tells the
  target through a marker file under `<data root>/tmp/sqld_cancel/<port>/`, named
  with a BLAKE2b-128 hash of the cancel key.
- Not covered: one long engine call with no check point (a huge sort, an index
  build) stops only when it returns; the CLI cannot arm the flag (9h NOT CLAIMED).

## 5. The client side

### 5.1 The C++ client library

`include/xwp/xwp_client.hpp`: header-only blocking client (connect, HELLO, AUTH, QUERY
with FETCH/CLOSE, META, BYE), over `xwp.hpp` (codec) and `xwp_net.hpp` (sockets).
`sqld_smoke` keeps its own client on purpose, so it does not share this file's mistakes.

### 5.2 The Cascade app in client mode

The Cascade sample app (`cascade_app`) has two providers behind the UIDEF data seam
`gui/uidef/uidef_data.hpp` (DEV-22): `uidef_data_local.cpp` (in-process) and
`uidef_data_server.cpp` (XWP, built with `UIDEF_WITH_SERVER`).

Start it from the clone root (header of `cascade_app.run.ps1`):

    .\cascade_app.run.ps1 -Server 127.0.0.1:8766/cascade [-Member <member.key>]

Default member `member.ai.cascadeapp`; its token is read from
`%LOCALAPPDATA%\x64base\bbs\tokens\<member>.token` (if missing, the launcher prints
the `USER ADD` / `USER GRANT data.sql.read` / `USER TOKEN` / `USER SAVE` steps). It
sets `UIDEF_SERVER`, `UIDEF_SERVER_MEMBER`, `UIDEF_SERVER_TOKEN_FILE`; the token is
never on the command line or in the environment, and never logged
(`dottalkpp/data/systems/cascade_erp/app/Start-CascadeApp.ps1`).

What each seam call becomes on the wire (`gui/uidef/uidef_data_server.cpp`;
contract S, 9b, 9c, 9f):

| Seam call | On the wire |
| --- | --- |
| grid page | `SELECT` with `fetch_size` = the grid's row limit; the rest CLOSEd |
| ordered view | `ORDER BY` the declared key (META kind 3) |
| drill-down filter | a FOR of the shape `FIELD = value` becomes `WHERE`; any other FOR is refused on the status bar |
| status | "row N / M" of the rows held; no record number |
| describe | META kind 6: captions, formats, widths, hidden, help |
| edit | TXN autocommit off, then `UPDATE t SET f = new WHERE key = k AND f = <shown>`; 0 rows means someone changed the row, and nothing is staged |
| delete row | staged `DELETE FROM t WHERE key = k AND ...` |
| add row | INSERT naming only filled fields, committed at once; the 1.3 reply's key selects the new row |
| commit / roll back | TXN commit / rollback, then autocommit on |

The app connects `read_only=0` (read-only against an older server) with
`blank_as_null=1`; one connection is one transaction across all grids. SQL literal
rules: `gui/uidef/uidef_sql_literal.hpp` (contract S, 9c, 9f).

## 6. Proofs

| Proof | What it checks | How to run (as documented) |
| --- | --- | --- |
| `xwp_vectors_test` (`src/tools/xwp_vectors_test.cpp`) | the codec decodes every golden frame and re-encodes the same bytes; spec refusals (bad tag, short frame, trailing bytes, LONG row not last, bad UTF-8, frame length out of range) | `xwp_vectors_test <path to X64BASE_XWP_V1_VECTORS.txt>`; CTest `xwp_vectors_test` when `BUILD_TESTING` |
| `sqld_smoke` (`src/tools/sqld_smoke.cpp`) | builds a throwaway data root with test members and a fixture database, writes a scratch `sqld.json` on a free loopback port, starts the server and talks XWP to it: tables, keys, typed values, paging, memo chunks, refusals, grants, writes, transactions, generated keys, timeout and CANCEL, a log with no token | `sqld_smoke <path to x64base_sqld>`, exit 0 = PASS; CTest `sqld_smoke` when `BUILD_TESTING` |
| `xwp_vectors.py --check` | the vectors file matches the generator | section 3.4 above |

`sqld_smoke` checks: 70 (J1 step 3), 79 (1.1), 133 (1.2), 151 (1.3), 168 (timeout
and CANCEL), each measured on Linux (g++ 13); the contract records Windows as not
run (contract S, 9a-9h). SQLSEL regression specs re-run with the stop flag unarmed
gave the same results (9h). No REGRESSION spec dedicated to the server was found.

## 7. What is NOT built yet

- **No JDBC driver.** The server's first planned client is a Java Type 4 driver
  (`bindings/jdbc`, phase J2); that folder does not exist yet
  (`docs/maintenance/X64BASE_JDBC_DRIVER_SCOPING_V1.md`; `bindings/` today holds
  `odbc` and `pydottalk`).
- **No remote access.** TLS and a non-loopback bind are phase J4, after a security
  review (XWP section 2; contract S, section 6.2).
- Not in 1.4: server-side prepared statements, parameter binding, savepoints,
  isolation levels; READY `'F'` is not sent (XWP NOT CLAIMED).
- META kind 5 (types) answers `0A000` (contract S, 9a); kinds 4 and 7 are served from 1.4 (9i).
- Acceptance items 2 (timed parallel slow SELECTs) and 3 (crash isolation) are not
  automated (contract S, 9b).
- Index upkeep finding: on a Cascade database, COMMIT's index upkeep does not find
  CDX tags whose names are shortened from long field names, so no tag is maintained,
  with no message. Until that is fixed a Cascade database stays `read_only` in the
  server (contract S, 9d).
- The unreleased timeout/CANCEL work has not bumped the version yet
  (`src/sqld/RELEASE_NOTES.md`).

## 8. References

- Contracts: `docs/contracts/X64BASE_SQLD_SERVER_V1.md` (server, as-built 9a-9h),
  `docs/contracts/X64BASE_XWP_V1.md` (protocol 1.3, CC BY 4.0 text),
  `docs/contracts/X64BASE_XWP_V1_VECTORS.txt` (golden frames),
  `docs/maintenance/X64BASE_JDBC_DRIVER_SCOPING_V1.md` (rulings J-a..J-p).
- Server and codec: `src/sqld/`, `include/xwp/`.
- Tests: `src/tools/sqld_smoke.cpp`, `src/tools/xwp_vectors_test.cpp`,
  `tools/jdbc/xwp_vectors.py`.
- Operations: `start_sqld.ps1`, `start_sqld.sh`, `tools/sqld/`.
- Client: `cascade_app.run.ps1`, `dottalkpp/data/systems/cascade_erp/app/Start-CascadeApp.ps1`,
  `gui/uidef/uidef_data.hpp`, `gui/uidef/uidef_data_server.cpp`,
  `gui/uidef/uidef_sql_literal.hpp`.
- History: `git log --oneline -- src/sqld include/xwp`.
