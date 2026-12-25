# XWP v1 -- the x64base Wire Protocol, version 1.5

Status: **APPROVED 2026-12-17** by the owner ("ok", 5:37 AM PT, thread "Rough out a
Cascade ERP sample app"), as amended that day (sections 1a and 7.7a). Phase J0 of AIF-196
is closed; J1 (the read-only server) implements it. Owner: member.derald. Author: Claude (project thread "Scope a
JDBC driver for x64base"), requested by Derald on 2026-12-12 ("go").

License of THIS TEXT: **Creative Commons Attribution 4.0 International (CC BY 4.0)**,
per ruling N-c (2026-12-12): anyone may implement XWP, in any language and under any
license, with credit to the x64base project. The x64base server and the x64base JDBC
driver keep their own licenses (GPLv3; the driver jar with the Universal FOSS Exception,
ruling N-a, in force from J2).

Golden frames: `docs/contracts/X64BASE_XWP_V1_VECTORS.txt`, generated and checked by
`tools/jdbc/xwp_vectors.py` (section 12). The vectors are normative: where this text and
a vector disagree, that is a bug to fix in one of them before J1, not a choice.

Parents: `docs/maintenance/X64BASE_JDBC_DRIVER_SCOPING_V1.md` (rulings J-a..J-p),
`docs/contracts/X64BASE_SQLD_SERVER_V1.md` (S-a..S-g). Behavior contract it mirrors:
`docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` (D1-D7, SQLSTATE table) and
the ODBC driver as built (`bindings/odbc/src/driver.cpp`).

---

## 1. Scope of version 1.0

Version 1.1 (2026-12-17 PT, J1 step 4) adds one thing: META kind 6, display hints
(section 7.7). Version 1.2 (2026-12-17 PT, J1 step 5, phase J5) adds writes: the option
`read_only=0`, INSERT / UPDATE / DELETE answered by COMPLETE with the affected row count,
the TXN message (section 7.11) and READY state `'T'`. Version 1.3 (2026-12-17 PT, AIF-196,
dev queue DQ-0047; owner choice "Server returns the new key") adds generated keys: an
INSERT that commits answers with the primary keys the engine minted (section 7.12). No
new message type. Version 1.4 (2026-12-19 PT, metadata viewer M5a, DQ-0095) answers META
kind 4 (indexes) and a new kind 7 (imported keys); no new message type (section 7.7).
Version 1.5 (2026-12-25 PT, AIF-120) answers a new META kind 8 (unique keys) and adds two
columns to kind 6 (`REQUIRED`, `DEFAULT_VALUE`); no new message type (section 7.7).
Everything else below is 1.0 and unchanged.

In: connect, version negotiation, authentication, read-only SQL (simple query), batched
row fetch, long values in chunks, catalog requests, notices and errors, ping, cancel,
orderly close.

Reserved, NOT defined in 1.0 (each gets a minor version): writes and transaction control
(J5), server-side prepared statements and parameter binding (after the SQLsel parameter
lane), TLS negotiation (J4). A 1.0 peer that receives a reserved message type answers
`ERROR 08P01` and closes (section 9).

Design rule kept throughout: **XWP carries values, never storage.** No DBF byte, record
number, memo pointer or file name crosses the wire. Byte order of tables on disk
(little-endian, AIF-186 M-b) and of the host never reaches a client.

---

## 1a. Design goals and owner decisions added 2026-12-17

Added in project thread "Rough out a Cascade ERP sample app", where the generated
Cascade app (`cascade_app`) becomes the first XWP client. Status: **review-needed**
until the owner approves this draft as a whole.

- **Server first, in-process stays.** Owner, 2026-12-17: "If people want to bind their
  gui to the engine that is fine, but we want a server, we can even put it on a
  website." A GUI may still link the engine in-process (the UIDEF data seam,
  `gui/uidef/uidef_data.hpp`, `docs/maintenance/AIF120_HOST_CONTRACT_V1.md` 8c); XWP is
  the way every out-of-process client reaches the engine. The same seam gets a second
  provider that speaks XWP.
- **A web front end is a future XWP client, not a second protocol.** A website (an HTTP
  gateway or a browser app behind one) talks XWP to `x64base_sqld` like any other client.
  It is remote access, so it waits for the J4 security review (TLS, non-loopback bind),
  as rulings J-h and S-a..S-g already require. Nothing in 1.0 is loosened for it.
- **Rows are identified by the declared primary key** (owner's card answer,
  2026-12-17: "Primary keys, declared in DDL"). See 7.7a. This keeps the design rule
  above: no record number crosses the wire, now or in J5.
- **Writes come right after J1** (owner's card answer, 2026-12-17: "Writes right after
  J1"). The J5 write messages are the next minor version after the read-only J1 server,
  ahead of TLS (J4) and the Java driver's later phases, because the Cascade app edits.
  They still need `data.sql.write`, a write-enabled connection and a declared key (7.7a).
- **Security reuses the identity catalog, it does not grow a second one.** Prior art
  measured 2026-12-17 on `development` 591843ac3:
  - `USER` (`src/cli/cmd_user.cpp`, `src/identity/`): members, roles, grants with
    `HOURS` expiry, `USER CAN` resolution (deny precedence first), tokens, and Argon2id
    credential hashes via libsodium. AUTH (7.2) checks against it through
    `verify_member_credential` (ruling S-c, built 2026-12-17); the grants are
    `data.sql.read` / `data.sql.write` (S-d, seeded 2026-12-17).
  - BBS daemon AUTH (`src/bbs/bbs_server.cpp`): first line, one undifferentiated
    failure, no secret logged. XWP 7.2 follows the same pattern.
  - Finding carried over: `tailscale serve` hands remote tailnet clients to the server
    as 127.0.0.1, so **the source address is never an authorization input**; the member
    and its grants are.
  - `NET EGRESS` (`src/cli/cmd_net.cpp`): an owner-only, audited switch on host network
    policy. It is the model for the J4 switch that lets `x64base_sqld` bind off
    loopback; it is not part of AUTH.
  - `SECURITY LOGIN DEVELOPER|TEACHER|STUDENT` is a legacy diagnostic selector and grants
    nothing. Classroom servers grant through `USER` roles (`role.teacher`,
    `role.student`) and CLASS org units.
  - Server administration (members, grants, tokens) stays a `USER` command run by the
    owner under the AIF-179 owner gate. **No XWP message administers identity.**

---

## 2. Transport

- One TCP connection per session. Default port **8766** (ruling J-f).
- 1.0 is plaintext and is accepted **only on loopback** (127.0.0.1, ::1). A server
  configured to bind elsewhere refuses to start until J4 defines TLS (ruling J-h).
- Every multi-byte integer is **big-endian** (network byte order).
- Text is **UTF-8**, without BOM, without NUL bytes. A peer that receives invalid UTF-8
  in a protocol field answers `ERROR 08P01`.

---

## 3. Framing

### 3.1 Preamble (client, once, first 8 bytes)

    'X' 'W' 'P' 0x00   u16 major   u16 minor

The client states the HIGHEST version it speaks. A connection whose first 4 bytes are
not `XWP\0` is closed without a reply (it is not an XWP client; nothing is leaked to it).
A cancel connection uses the same preamble (section 7.9).

### 3.2 Frames (both directions, after the preamble)

    u8 type   u32 length   payload[length - 4]

- `type` is one ASCII byte (table in section 5). Upper case = client to server, lower
  case = server to client. The case rule has no exceptions, so a hex dump shows the
  direction of every frame at a glance.
- `length` counts itself (4) plus the payload, NOT the type byte (the PostgreSQL v3
  convention). Minimum 4.
- **Maximum frame length 16 MiB (16,777,216)** in 1.0. A larger length is a protocol
  error. Values longer than a frame travel in chunks (section 7.6).
- A frame whose payload is shorter or longer than its fields need is `08P01`.

---

## 4. Field encodings

| Name | Encoding |
| --- | --- |
| `u8`, `u16`, `u32`, `u64` | unsigned, big-endian |
| `i32`, `i64` | two's complement, big-endian |
| `f64` | IEEE 754 binary64, big-endian |
| `str` | `u32` byte length, then that many UTF-8 bytes |
| `bytes` | `u32` byte length, then the bytes |
| `kv` | `u16` count, then count pairs of (`str` key, `str` value); keys are lower case ASCII, unique |
| `sqlstate` | exactly 5 ASCII bytes, no length prefix |

---

## 5. Message table

| Type | Name | Direction | Section |
| --- | --- | --- | --- |
| `H` | HELLO | C -> S | 7.1 |
| `A` | AUTH | C -> S | 7.2 |
| `Q` | QUERY | C -> S | 7.4 |
| `F` | FETCH | C -> S | 7.5 |
| `C` | CLOSE | C -> S | 7.5 |
| `M` | META | C -> S | 7.7 |
| `P` | PING | C -> S | 7.8 |
| `K` | CANCEL | C -> S (own connection) | 7.9 |
| `X` | BYE | C -> S | 7.10 |
| `w` | WELCOME | S -> C | 7.1 |
| `a` | AUTH_OK | S -> C | 7.2 |
| `d` | ROW_DESC | S -> C | 7.4 |
| `r` | ROWS | S -> C | 7.4 |
| `l` | LONG_CHUNK | S -> C | 7.6 |
| `c` | COMPLETE | S -> C | 7.4 |
| `n` | NOTICE | S -> C | 8 |
| `e` | ERROR | S -> C | 8 |
| `p` | PONG | S -> C | 7.8 |
| `z` | READY | S -> C | 6 |

| `T` | TXN (1.2) | C -> S | 7.11 |

Reserved for later minor versions, refused in 1.0: `B` `O` `R` `S` `U` `V` `b` `o`
(`T` was on this list until 1.2 took it for TXN).

---

## 6. Conversation shape and READY

    client                         server
    preamble, HELLO        ->
                           <-      WELCOME          (or ERROR, close)
    AUTH                   ->
                           <-      AUTH_OK, READY   (or ERROR 28000, close)
    QUERY                  ->
                           <-      ROW_DESC, ROWS..., COMPLETE, READY
    FETCH                  ->
                           <-      ROWS..., COMPLETE, READY
    BYE                    ->      (server closes)

- The server ends every answer to a request with exactly one **READY** (`z`): `u8 state`,
  where `'I'` = idle and, from 1.2, `'T'` = this connection has a transaction open
  (manual-commit mode after its first DML statement). `'F'` (failed transaction) stays
  reserved: the engine rolls a failed transaction back itself, so a 1.2 server answers
  `'I'` after such an ERROR. A client sends its next request only after READY. 1.0 has no
  pipelining.
- Before AUTH_OK the only frames a client may send are HELLO (once) and AUTH (once).
  Anything else is `08P01` and close.

---

## 7. Messages

### 7.1 HELLO and WELCOME (version negotiation)

HELLO `H`:

    u16 major  u16 minor          same as the preamble; must match it
    str client_name               e.g. "x64base-jdbc"
    str client_version            e.g. "0.1.0"
    str database                  a NAMED database from the server config, never a path
    kv  options

Options defined in 1.0 (unknown keys are ignored by the server and echoed back as
not-accepted, see WELCOME):

| Key | Values | Default | Meaning |
| --- | --- | --- | --- |
| `blank_as_null` | `0`/`1` | `0` | ruling D1 opt-in (section 10.3) |
| `read_only` | `0`/`1` | `1` | `0` asks for writes (1.2; from a 1.0 or 1.1 client it is refused `0A000`). Writes also need the database served `read_write` and the `data.sql.write` grant (7.11) |
| `fetch_size` | decimal 1..5000 | `500` | default rows per ROWS batch |
| `application_name` | text | empty | shown in the server log |

WELCOME `w`:

    u16 major  u16 minor          the version the server chose: same major as the
                                  client's, minor = min(client, server)
    str server_name               "x64base_sqld"
    str server_version
    u32 session_id
    u64 cancel_key                random, for CANCEL (7.9)
    u32 capabilities              bit flags, all 0 in 1.0 except bit 0 = LONG_CHUNK
    kv  params                    at least: database, access (read_only),
                                  max_frame (16777216), max_batch_rows,
                                  accepted (comma list of option keys honored)

If the server does not speak the client's **major** version it answers `ERROR 08P01`
with message `unsupported protocol version` and the detail `server speaks X.Y` and
closes. An unknown database is `ERROR 3D000` and close. A server at capacity is
`ERROR 53300` and close.

### 7.2 AUTH and AUTH_OK

AUTH `A`:

    str member                    member key, e.g. member.ai.regression
    str token                     that member's token (never logged)

AUTH_OK `a`:

    str member                    the authenticated member key
    str display                   its display name

Any failure (unknown member, wrong token, no login account, missing `data.sql.read`
grant) is **one** answer: `ERROR 28000` message `authentication failed`, then close.
The real cause goes to the server log only (contract S, section 4.2). A missing grant is
deliberately not distinguished on the wire.

### 7.3 Statement ids

The client numbers its statements with `u32 stmt_id`, starting at 1, unique among the
statements it has open. In 1.0 at most **one** statement is open at a time; a QUERY while
one is open closes the old one implicitly (JDBC forward-only semantics). `stmt_id` 0 means
"connection-level" in ERROR and NOTICE.

### 7.4 QUERY, ROW_DESC, ROWS, COMPLETE

QUERY `Q`:

    u32 stmt_id
    str sql                       one SQLSEL statement, no trailing ';' required
    u32 fetch_size                0 = use the connection default
    u32 max_rows                  0 = no limit (JDBC setMaxRows)

Answer, for a statement that returns rows:

ROW_DESC `d`:

    u32 stmt_id
    u16 column_count
    column_count times:
      str  name                   result label (ODBC-016 labels: a.FIELD is sent as FIELD)
      str  table                  source table, or empty for computed columns
      u8   x64_type               ASCII storage letter: C N F I B Y D T L M G V, or '?' computed
      u32  length                 declared width (C, N, F, V); 0 when not applicable
      u16  scale                  decimals (N, F, Y); 3 for T (milliseconds); else 0
      u8   nullable               1 always in 1.0 (see 10.2)
      i32  jdbc_type              java.sql.Types code, section 10.1
      str  type_name              e.g. "CHAR", "DECIMAL"

ROWS `r` (zero or more):

    u32 stmt_id
    u16 row_count
    row_count rows, each: column_count cells, each:
      u8 tag                      0 = NULL, 1 = VALUE, 2 = LONG (value follows in LONG_CHUNK frames)
      value                       only when tag = 1, encoded by the column's jdbc_type (10.1)

A row count of 0 is legal but servers should not send it. **A ROWS frame that contains a
tag-2 cell ends with that row** (section 7.6).

COMPLETE `c`:

    u32 stmt_id
    u64 rows_sent                 rows delivered so far for this statement
    u8  more                      1 = rows remain: client sends FETCH or CLOSE; 0 = done
    str command_tag               "SELECT"

When `more` = 0 the statement is closed by the server; no CLOSE is needed.

A statement that returns no rows (1.2: INSERT, UPDATE, DELETE) answers COMPLETE with
`rows_sent` = affected rows, `more` = 0, `command_tag` = the verb (`INSERT`, `UPDATE`,
`DELETE`) and no ROW_DESC (from 1.3 an INSERT that commits also sends ROW_DESC and ROWS
with its generated keys, section 7.12). Warnings of the statement (e.g. `01S07`, a value rounded to
its field's decimals) come first as NOTICE.

### 7.5 FETCH and CLOSE

FETCH `F`: `u32 stmt_id`, `u32 count` (0 = the statement's fetch_size). Answer: ROWS...,
COMPLETE, READY.

CLOSE `C`: `u32 stmt_id`. Answer: READY. Closing an unknown or already closed id is not
an error (idempotent, like `ResultSet.close()`).

### 7.6 Long values (D7) and LONG_CHUNK

Memo (M) and General (G) values, and any value whose encoding would not fit the rest of
the frame, are sent as tag 2. The cell carries nothing more in the ROWS frame. Right
after that ROWS frame, before any other frame, come the LONG_CHUNK frames for each tag-2
cell of that last row, in column order:

LONG_CHUNK `l`:

    u32 stmt_id
    u16 column                    zero-based column index
    u64 total_length              byte length of the whole value, or 0xFFFFFFFFFFFFFFFF = unknown
    u8  last                      1 on the final chunk of this value
    bytes data                    a piece of the value (UTF-8 for text, raw for binary)

A text value split across chunks may split inside a UTF-8 sequence; the client joins the
bytes before decoding. An empty memo is tag 1 with an empty `str`, not tag 2. This is the
wire form of the ODBC `01004` / `SQLGetData` chunk contract (D7); the JDBC driver exposes it
as `getString`, `getCharacterStream`, `getBytes` and `getBinaryStream`.

### 7.7 META (catalog)

META `M`:

    u32 stmt_id
    u8  kind                      1 tables, 2 columns, 3 primary keys, 4 indexes (1.4), 5 types,
                                  6 display hints (1.1), 7 imported keys (1.4), 8 unique keys (1.5)
    str table_pattern             SQL LIKE pattern ('%', '_'); empty = all
    str column_pattern            kind 2 only; empty = all

The answer is an ordinary result set (ROW_DESC, ROWS, COMPLETE, READY) whose columns are
the JDBC `DatabaseMetaData` columns for that call (`getTables`, `getColumns`,
`getPrimaryKeys`, `getIndexInfo`, `getTypeInfo`), in the JDBC-specified order, so the
driver passes them through. The catalog and schema columns are empty (`TABLE_CAT` = the
database name, `TABLE_SCHEM` = NULL). The exact column lists are fixed in the J1 server
contract and the golden frames; 1.0 fixes only the message.

**Kind 6, display hints (added in 1.1, 2026-12-17).** One row per field: how the table
describes itself for display (AIF-201 `DESCRIBE`): caption, message key, format picture,
display width, alignment, hidden, help and domain, each hint with its provenance
(`*_SOURCE`), plus the field's x64 type, length and decimals. Derived hints are sent too
(a caption with source `default:name` is the field name), so a client needs no rules of its
own. `column_pattern` filters fields as for kind 2. The column list is in the server
contract (`X64BASE_SQLD_SERVER_V1.md` section 9b). A server answers kind 6 only on a
connection that negotiated 1.1 or later; on 1.0 it is `0A000`.

**Kinds 4 and 7, indexes and imported keys (added in 1.4, 2026-12-19).** Kind 4 answers
in the JDBC `getIndexInfo` shape, one row per index tag; kind 7 in the JDBC
`getImportedKeys` shape, one row per column pair of each relation the table declares
(foreign keys). Both add `X64_*` columns after the JDBC ones (the container and format of
an index; the names as declared, cardinality, enforcement and source of a relation). The
column lists are in the server contract (`X64BASE_SQLD_SERVER_V1.md` section 9i). A
server answers kinds 4 and 7 only on a connection that negotiated 1.4 or later; below
that it is `0A000`. Kind 5 stays reserved.

**Kind 8, unique keys, and the row rules in kind 6 (added in 1.5, 2026-12-25).** Kind 8
answers in the JDBC `getPrimaryKeys` shape, one row per field of each declared UNIQUE key
other than the primary key (kind 3). On a connection that negotiated 1.5 or later kind 6
ends with two more columns: `REQUIRED` (`YES` when a new row must be given a value) and
`DEFAULT_VALUE` (what it gets when none is given; NULL = none). With kind 7 they let a
client show a table's rules before the server refuses a row. A connection below 1.5 gets
kind 6 without the two columns, and `0A000` for kind 8.

### 7.7a Row identity (primary keys)

A row is named on the wire only by the values of its table's **declared primary key**.

- The declaration lives in the table: the x64 field flag `X64_FIELD_FLAG_PRIMARY`
  (`include/xbase_64.hpp`, at most one field per table, never nullable), stamped by DDL
  from the schema JSON (`primary_key`) or by `SET UNIQUE FIELD <name> PRIMARY`, and
  inherited by COPY (ruling R142).
- META kind 3 (primary keys) answers it in the JDBC `getPrimaryKeys` shape. A table
  with no declared key answers an empty result.
- 1.0 and 1.1 are read-only. 1.2 (J5) writes target rows with
  `UPDATE ... WHERE <pk> = <value>` and `DELETE ... WHERE <pk> = <value>`. A write to a
  table with no declared primary key is refused (`55000`, object not in prerequisite
  state, message names the missing key; PostgreSQL uses the same code to refuse an
  UPDATE on a table with no replica identity): **a keyless table is read-only over XWP.** The server never falls back to a
  record number, a row position or any other storage detail.
- Clients that edit a grid (the Cascade app) read META kind 3 once per table and keep
  the key column in each fetched row, even when the grid hides it.

### 7.8 PING and PONG

PING `P`: `u32 nonce`. PONG `p`: the same `u32 nonce`, then READY. Used by
`Connection.isValid` and keep-alive.

### 7.9 CANCEL

On a **new** TCP connection: the preamble, then CANCEL `K`: `u32 session_id`,
`u64 cancel_key`. The server closes this connection without a reply (a wrong key reveals
nothing). If the key matches, the target session's running statement stops at its next
row boundary and that session answers `ERROR 57014` (query canceled), then READY.

### 7.10 BYE

BYE `X`, empty payload. The server closes the connection without a reply. Closing the
socket without BYE is equivalent. A connection that ends with a transaction open has it
rolled back (1.2).

### 7.11 Writes and TXN (1.2, phase J5)

A QUERY whose statement is `INSERT`, `UPDATE` or `DELETE` writes. The server checks, in
this order, and answers the first that fails with ERROR then READY:

1. the connection was opened with `read_only=0`, else `25006`;
2. the database is served `read_write` in the server config, else `25006`;
3. the member holds `data.sql.write` now (checked per statement, so a grant that expires
   stops the next write), else `42501`;
4. the text is one statement, else `0A000`;
5. the target table (`INSERT INTO t`, `UPDATE t`, `DELETE FROM t`) declares a primary key
   (7.7a), else `55000`.

Other write verbs (`CREATE`, `DROP`, `ALTER`, ...) are `0A000` on a 1.2 connection, and
transaction verbs as SQL text (`BEGIN`, `COMMIT`, ...) are `0A000` on every version: TXN
is the only way to control a transaction. The statement then runs on the ODBC driver's
write path (the same per-connection DML context, locks, journals and index upkeep).
Engine rules keep their own SQLSTATE; for example the primary key is minted by the engine
when a row is created and is never written by INSERT or UPDATE (`23000`).

Autocommit is on by default: each DML statement commits on its own. TXN `T`:

    u8 op                         1 autocommit on, 2 autocommit off, 3 commit, 4 rollback

Answer: NOTICE..., READY (or ERROR, READY). With autocommit off, the first DML
statement opens a transaction (READY `'T'`) that lasts until commit or rollback (READY
`'I'`). Autocommit on commits an open transaction first (JDBC `setAutoCommit(true)`).
Commit or rollback with no transaction open is a no-op. TXN from a 1.0 or 1.1 client is
a protocol violation (`08P01`, close). Mapping: JDBC `setAutoCommit` / `commit` /
`rollback`; ODBC `SQL_ATTR_AUTOCOMMIT` / `SQLEndTran`.

### 7.12 Generated keys (1.3)

The engine mints a row's primary key when the row is written (7.11, `23000` if a
statement gives it), so a client that adds a row needs the server to say which key the
row got. JDBC `getGeneratedKeys`, ODBC `SQL_DESC_AUTO_UNIQUE_VALUE` readers and an app
that opens the row it just added all ask this.

On a 1.3 connection an `INSERT` that commits (autocommit on) answers:

    NOTICE...                       warnings, as for every DML statement
    ROW_DESC                        one column per declared PRIMARY field of the target
                                    table, in field order; name = the field, table = the
                                    target, types as for a SELECT of that field (10.1)
    ROWS...                         one row per inserted row, in the order COMMIT wrote them
    COMPLETE                        rows_sent = affected rows, command_tag = "INSERT"
    READY

So `rows_sent` equals the number of key rows, and the client reads them as an ordinary
result. Inside a transaction (autocommit off) the rows are only staged and have no key
until COMMIT: the INSERT answers NOTICE `01000` ("The new row's key is minted at COMMIT;
it is not known inside the transaction"), then COMPLETE, with no ROW_DESC. A 1.0 to 1.2
connection gets COMPLETE only, as before. UPDATE and DELETE are unchanged.

How the server knows: COMMIT reports what it minted to a caller that asked
(`dottalk::rowkeys::minted_rows_arm` / `_take`, include/cli/row_key_plan.hpp), per thread;
an observer that writes nothing. Measured 2026-12-17 in sqld_smoke (cloud Linux): a
one-row INSERT answers its key, a two-row INSERT both keys in order, a 1.2 client and an
INSERT inside a transaction get none.

---

## 8. NOTICE and ERROR

NOTICE `n` (a JDBC `SQLWarning`; an ODBC `SQL_SUCCESS_WITH_INFO` record):

    u32 stmt_id
    sqlstate state                class 01 (e.g. 01000, 01004, 01S07)
    str message
    str detail                    may be empty

A NOTICE attaches to the next ROW_DESC, ROWS or COMPLETE of the same statement, or to the
connection when `stmt_id` is 0.

ERROR `e`:

    u32 stmt_id                   0 = connection-level
    sqlstate state
    i32 vendor_code               0 unless a code is defined
    str message
    str detail                    may be empty

Rules:

1. The SQLSTATE is **the one the ODBC driver reports for the same condition** (section 11),
   derived from the session's error category, never from parsing message text.
2. After a statement ERROR the statement is closed; rows already delivered stay
   delivered. The server then sends READY and the connection is usable.
3. Errors of class `08` (connection), `28` (authorization) and `57P01` (shutdown) are
   followed by close, with no READY.
4. Message text is informative only. Clients and tests grade the SQLSTATE, never the text.

---

## 9. Protocol errors

A peer that cannot parse what it received (bad length, unknown or reserved type, field
overrun, invalid UTF-8, frame out of order, second HELLO) sends `ERROR 08P01` "protocol
violation" with the detail naming the frame type and offset, and closes. A server never
tries to resynchronize.

---

## 10. Values

### 10.1 Type map and value encodings

The column's `jdbc_type` decides the encoding of every tag-1 value. Mapping mirrors the
ODBC driver (hand-off 4.4, D5, D7):

| x64 | jdbc_type (code) | type_name | Value encoding |
| --- | --- | --- | --- |
| C(n) | CHAR (1) | CHAR | `str`, right-trimmed (ODBC parity; `length` gives the declared width) |
| V(n) (VFP) | VARCHAR (12) | VARCHAR | `str` |
| N(n,0) n<=18 | BIGINT (-5) | BIGINT | `i64` |
| N(n,d) otherwise, F(n,d) | DECIMAL (3) | DECIMAL | `str` canonical decimal (10.4) |
| Y | DECIMAL (3), scale 4 | DECIMAL | `str` canonical decimal |
| I | INTEGER (4) | INTEGER | `i32` |
| B | DOUBLE (8) | DOUBLE | `f64` |
| L | BOOLEAN (16) | BOOLEAN | `u8` 0 or 1 |
| D | DATE (91) | DATE | `i32` days since 1970-01-01, proleptic Gregorian |
| T | TIMESTAMP_WITH_TIMEZONE (2014) | TIMESTAMP WITH TIME ZONE | `i64` milliseconds since 1970-01-01T00:00:00Z (T holds UTC, ruling 2026-12-04; ruling J-l) |
| M (text) | LONGVARCHAR (-1) | LONGVARCHAR | `str`, or tag 2 chunks |
| M (binary), G | LONGVARBINARY (-4) | LONGVARBINARY | `bytes`, or tag 2 chunks |
| computed numeric | by the N rows above, once the length and decimals are widened to fit the values returned (ODBC-015) | | as above |
| computed logical | BOOLEAN (16) | BOOLEAN | `u8` |

Dates and times are binary, not text: fixed width, no parsing, no locale, and a direct
`LocalDate.ofEpochDay` / `Instant.ofEpochMilli` in Java. (The scoping doc's 7.3 sketch
suggested text forms; this contract replaces that sketch.) DECIMAL stays text because no
fixed-width binary form holds N(20,4) exactly and every language can parse the canonical
form.

### 10.2 Nullability

`nullable` is 1 for every table column, as the ODBC driver reports `SQL_NULLABLE` for every
field (`bindings/odbc/src/driver.cpp`, `column_nullability`, measured 2026-12-07 reason:
Access marks non-nullable text fields Required). A NULL stored in an x64 field is tag 0.

### 10.3 Blanks (rulings D1 and 2026-12-05)

| Stored value | Default (`blank_as_null=0`) | `blank_as_null=1` |
| --- | --- | --- |
| blank N or F | tag 0 (NULL), no notice, always (owner ruling 2026-12-05) | same |
| blank D | ROWS stop before this row; `ERROR 22007` "Blank date/logical is not NULL; explicit blank policy required" | tag 0, plus `NOTICE 01000` "Blank date/logical returned as NULL by connection policy" |
| blank T | as blank D: `ERROR 22007` (T is served since 2026-12-22, DQ-0250) | as above |
| blank L | as above with `ERROR 22018` | as above |
| blank C | tag 1, empty `str` (blank is the xBase "no value", not NULL) | same |

The error case matches ODBC exactly: rows before the blank are delivered, the statement
ends with the ERROR, READY follows. In JDBC, `ResultSet.next()` throws on that row.

### 10.4 Canonical decimal text

    ['-'] digit+ [ '.' digit{scale} ]

No '+', no exponent, no grouping, no leading zeros except a single `0` before the point,
exactly `scale` digits after the point (scale 0: no point), `-0` written as `0`. Examples
for N(8,2): `12.50`, `-3.00`, `0.05`. This is the right-justified value the engine stores
(numeric fix 2179d6054), with the padding removed.

---

## 11. SQLSTATEs used in 1.0

Engine and session conditions take the ODBC driver's SQLSTATE (hand-off s6 and the
driver source). Protocol conditions use the PostgreSQL-compatible codes where SQL
standard ones do not exist.

| SQLSTATE | When |
| --- | --- |
| `01000` | general warning (e.g. blank D/L returned as NULL by policy) |
| `01004` | reserved (truncation is not possible on the wire; chunks carry whole values) |
| `01S07` | fractional truncation (ODBC parity, write path, J5) |
| `08006` | the database could not be opened after AUTH (then close; added at J1 step 3) |
| `08P01` | protocol violation, unsupported version |
| `0A000` | feature refused by design (D4, joined-scope subquery, `read_only=0` in 1.0) |
| `22007` | blank date fetched without the D1 opt-in; bad date value |
| `22018` | blank logical fetched without the opt-in; conversion failure |
| `22003` | numeric value out of range for its encoding |
| `24000` | FETCH of a statement id that is not open (added at J1 step 3) |
| `25006` | DML on a read-only session (OW2 parity): `read_only=1`, or the database is served `read_only` |
| `42501` | DML without the `data.sql.write` grant (1.2) |
| `23000` | engine integrity rule, e.g. writing the primary key (1.2) |
| `28000` | authentication failed (any cause) |
| `3D000` | unknown database name |
| `40001` | lock or journal contention (D2, D6) |
| `42000` | SQL syntax or grammar refusal |
| `55000` | write to a table with no declared primary key (7.7a; 1.2) |
| `42S02` | unknown table |
| `42S22` | unknown column |
| `53300` | too many connections |
| `57014` | statement canceled |
| `57P01` | server shutting down |
| `HY000` | general error with a specific message (non-retryable journal states, hand-off s6) |

---

## 12. Golden frames

`tools/jdbc/xwp_vectors.py` builds every example conversation in this spec from the field
definitions above and writes `docs/contracts/X64BASE_XWP_V1_VECTORS.txt`: one block per
frame with a name, the direction, the fields in words and the exact hex bytes.

    python3 tools/jdbc/xwp_vectors.py --write     # regenerate the file
    python3 tools/jdbc/xwp_vectors.py --check     # exit 1 if the file differs

The J1 server CTest replays the client frames and compares the server's bytes with the
server frames (fields marked variable, such as `session_id` and `cancel_key`, are masked).
The J2 driver's JUnit suite does the reverse. Changing a vector is a protocol change and
needs a minor version or an owner ruling.

---

## 13. Versioning rules

- **Minor** versions only add: new message types from the reserved list, new options, new
  capability bits, new `kv` params. A 1.x peer ignores unknown `kv` keys and capability
  bits it did not ask for.
- **Major** versions may change anything; a server may speak several majors.
- The vectors file is per version (`..._V1_VECTORS.txt` covers every 1.x).

---

## 14. Credits

- PostgreSQL frontend/backend protocol v3 (PostgreSQL Global Development Group): the
  type-byte + self-inclusive length framing, ReadyForQuery, the cancel-key pattern, and
  the `08P01`, `3D000`, `53300`, `57014`, `57P01` codes are taken from its design.
- SQLSTATE codes: ISO/IEC 9075 and the ODBC specification (Microsoft).
- `java.sql.Types` codes: the JDBC specification (Java and JDBC are trademarks of Oracle
  and/or its affiliates).
- Creative Commons Attribution 4.0 for this text: Creative Commons.

## NOT CLAIMED

The META result columns, server limits and the J5 write messages are fixed in the server
contract, not here. Implemented: x64base_sqld (J1, 1.1 with META kind 6, 1.2 with writes,
1.3 with generated keys, 2026-12-17; 1.4 with META kinds 4 and 7, 2026-12-19; 1.5 with META kind 8, 2026-12-25) and the codec + golden-vector test (conversation 7 covers 1.2); the vectors
file has no kind-6 answer frame yet. READY `'F'` is not sent. Savepoints, isolation
levels and parameter binding are not in 1.3. The vectors file has no 1.3, 1.4 or 1.5 answer frame yet
(a 1.3 INSERT answer is ROW_DESC + ROWS + COMPLETE, frames already covered).
