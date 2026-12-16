# x64base JDBC Driver Scoping V1

Date: 2026-12-12 (Pacific). Status: **SCOPED. Rulings J-a..J-p APPROVED by Derald
2026-12-12 ~3:09 AM PT, all as recommended** ("all as recommended. I like the plan, and
yes we focus on J-n and J-c as well"). J-n (driver license) and J-c (dedicated server)
are the owner's named focus items (section 13.1). Still design only, no code. Lane AIF-196 (claim
`coordination/aif/AIF-196.claim`, run project-thread-jdbc, member.ai.claude.cowork).
Author: Claude (project thread "Scope a JDBC driver for x64base"), requested by Derald.

Trigger: an outside AI's survey of JDBC-ODBC bridges (pasted by the owner 2026-12-12)
recommended a commercial bridge (CData, Simba, OpenLink) on top of the x64base ODBC
driver. The coordinator replied that paid bridges break the house rule "build with the
tools we teach with" (open source, free for students) and that a bridge needs an ODBC
driver manager, which z/OS does not have. The owner approved scoping a JDBC lane as a
new AIF, design only.

---

## 1. The question, and the short answer

**Question.** How should Java programs (BI and ETL tools, DBeaver Community, app
servers, student Java code, and later a JVM on a mainframe) read and write x64base
tables?

**Short answer (recommended, gold standard).**

1. Build **our own pure-Java Type 4 JDBC driver** (`bindings/jdbc/`), open source,
   with no native code, so one jar runs on every JVM: Windows, Linux, macOS,
   Linux on IBM Z, and z/OS.
2. It talks to **a new, dedicated x64base SQL server process** (working name
   `x64base_sqld`) over **a small, documented, binary wire protocol of our own**
   (working name XWP, "x64base wire protocol").
3. The server reuses the **ODBC driver's per-connection session core**
   (`bindings/odbc/include/session.hpp`, `odbc_session::Session`) and the **BBS
   identity and token check** (`login()`, Argon2id). It does **not** run inside
   `dottalk_bbsd`.
4. **Read-only first.** Writes come after the ODBC write-mode lane has settled, and
   reuse its rulings OW1-OW13 unchanged.
5. JDBC mirrors the ODBC contract exactly: NULL and blank rulings D1-D7, the SQLSTATE
   table, the type mapping. A client should get the same answer, the same SQLSTATE and
   the same warning whether it came in through ODBC or JDBC.
6. A **PostgreSQL wire-protocol front end** on the same server is kept as a later,
   optional phase (J7), not the first step. Section 6 says why.

This is the pattern every serious database follows: a native protocol plus a native
Type 4 driver (Oracle thin, IBM Db2 JCC, SQL Server mssql-jdbc, MySQL Connector/J,
Firebird Jaybird, H2, HSQLDB). It is bigger work than a bridge, so it sits after ODBC
write mode in priority. It is not "platinum": the pieces are ordinary and well
understood, and the protocol is small enough to teach.

---

## 2. Vocabulary (for readers new to JDBC)

| Term | Meaning |
| --- | --- |
| JDBC | Java Database Connectivity, the standard Java API for SQL databases (`java.sql`). Current spec level JDBC 4.3 (Java 9 and later). |
| Type 1 | JDBC-ODBC bridge. Java calls an ODBC driver through a driver manager. Sun's own bridge was removed from the JDK in Java 8 (2014). |
| Type 2 | Java plus native code (JNI) that calls a native client library or embeds the engine. Example: xerial sqlite-jdbc embeds SQLite. |
| Type 3 | Pure-Java driver to a middleware server that translates to the database. Rare today. |
| Type 4 | Pure-Java driver that speaks the database's own network protocol directly. The modern standard. |
| Wire protocol | The bytes a client and server exchange over TCP: connect, authenticate, send SQL, receive rows and errors. |

---

## 3. Prior art in the tree (measured 2026-12-12 at development 8a3b41b9c, read-only)

| What | Where | What it gives JDBC |
| --- | --- | --- |
| ODBC driver (AIF-177) | `bindings/odbc/` (`driver.cpp` 2,435 lines, `session.cpp` 855 lines, `session.hpp` 119 lines); released 0.3.4 both flavors | **The session core to reuse.** `odbc_session::Session(root, read_write)` has `execute_select`, `execute_dml`, `end_transaction`, `open_table`/`fetch`, `list_tables`, `describe_table`. It is per-connection state over the engine, which is exactly what a server needs per JDBC connection. `driver.cpp` is the ODBC C API skin; JDBC replaces only that skin. |
| ODBC contract | `docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`; hand-off `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` sections 4.4 (type map), 6 (SQLSTATEs), 10 (rulings D1-D7) | The behavior JDBC must match. |
| ODBC write mode | `docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md`, rulings OW1-OW13 | OW1 option A (per-connection DML core) is the same seam a server needs. Its option C "out-of-process server" was **parked** for ODBC because it changes ODBC from a file-based driver to client/server. For JDBC Type 4 the server is not optional: it is the design. |
| DBeaver via a JDBC-ODBC bridge | `docs/manuals/user/odbc.md` clients table; `odbc-capability-matrix.md` | **A bridge already works today** on Windows: DBeaver Enterprise 26.3.0 uses its own JDBC-ODBC bridge over our driver (needed `SQLFetchScroll`, added 0.3.4). DBeaver Community has no ODBC at all, which is recorded as a gap. A Type 4 driver closes that gap. |
| BBS daemon (AIF-052) | `src/bbs/bbs_server.cpp` (401 lines), `src/tools/bbsd_main.cpp` | A working socket server with token auth. It is a **serialized, single-threaded** accept loop ("one connection at a time"), the identity session is process-global, the protocol is line-based text, and it binds 127.0.0.1 only. Good to borrow from (auth, bind discipline, `SO_EXCLUSIVEADDRUSE`), wrong to host SQL in (section 7.1). |
| Conch lease (AIF-195) | `src/bbs/conch_lease.cpp`, `docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md` | Precedent for adding verbs to the daemon. Also shows the cost: one slow request in a serial loop blocks everyone. |
| BBS remote over Tailscale | open PR 25 (`claude/project-thread-vx86vb`) | Precedent for reaching a loopback-only service from another machine without opening a public port. |
| MCP server (AIF-183) | intake row only, not designed | Its phase 1 reads SQLSEL through the CLI. Once a SQL server exists, MCP could read through it instead. Noted, not proposed here. |
| Mainframe port (AIF-186) | `docs/maintenance/X64BASE_MAINFRAME_PORT_SCOPING_V1.md` | Lane `odbc_linux` exists. Files stay little-endian on every platform (ruling M-b); z/OS EBCDIC is phase Z. |
| Oracles | `REGRESSION RUN ODBC_DRIVER` (Cascade, 43 counts vs SQLite, GL totals); `dottalkpp/data/systems/tpch_derived`, `tpcds_derived`, `tpcc_derived` (DuckDB oracle) | Ready-made answer keys (section 10). |
| JDBC code | whole tree | **None.** No Java source, no `java.sql` use, no wire protocol for SQL. |

---

## 4. Outside prior art

### 4.1 JDBC-ODBC bridges (Type 1)

| Product | License | Note |
| --- | --- | --- |
| Sun/Oracle JDBC-ODBC bridge | was part of the JDK | Removed in Java 8 (2014). |
| CData JDBC-ODBC Bridge | commercial | Pure Java front, needs an ODBC driver manager underneath. |
| Simba (insightsoftware) JDBC bridge | commercial | Enterprise BI. |
| OpenLink JDBC-ODBC bridges | commercial | Both directions, single- and multi-tier. |
| DBeaver Enterprise's bridge | part of a paid edition | Already proven against our driver (section 3). |
| Open-source bridges | various | Thin and experimental, as the outside survey said. |

**Credited as prior art only.** All usable bridges are paid, Windows-centric in
practice, and depend on a driver manager (unixODBC or iODBC on Linux; none on z/OS).
They also inherit every ODBC limit, and add their own type-mapping layer between the
client and our rulings.

### 4.2 Type 4 drivers with their own protocol (the pattern we follow)

| Driver | Protocol | License | What we take from it |
| --- | --- | --- | --- |
| PgJDBC (PostgreSQL) | PostgreSQL frontend/backend protocol v3 | BSD-2-Clause | Message framing (type byte + length), extended query (Parse/Bind/Execute), SQLSTATE on every error, SCRAM-SHA-256 auth. The model for a clean protocol. |
| Jaybird (Firebird) | Firebird wire protocol | LGPL (2.1 or later from Jaybird 7) | A small database with a pure-Java Type 4 driver and optional native (Type 2) modes. |
| H2 | H2 TCP server protocol | MPL 2.0 or EPL 1.0 | Same jar is embedded engine and network client. |
| HSQLDB | HSQL/HTTP protocols | BSD-style | Teaching-friendly; long-lived. |
| Apache Derby | DRDA (Open Group) | Apache 2.0 | Network server speaking IBM's DRDA. **Retired to read-only on 2025-10-10**; last release 10.17.1.0 (2023). A warning that a heavy, standards-committee protocol costs a small team dearly. |
| IBM Db2 JCC | DRDA | proprietary | The driver mainframe Java shops know. Sets the expectation of quality. |
| MySQL Connector/J | MySQL protocol | GPLv2 with the Universal FOSS Exception | Licensing precedent for a GPL product's driver (section 12). |

### 4.3 Type 2, embedded (the in-process alternative)

| Driver | License | Note |
| --- | --- | --- |
| xerial sqlite-jdbc | Apache 2.0 | Ships SQLite native libraries for many OS/CPU pairs inside the jar; no server. The direct analogue of our in-process ODBC driver. |

### 4.4 Generic protocol frameworks (use someone else's driver)

| Framework | License | Note |
| --- | --- | --- |
| PostgreSQL wire protocol, with PgJDBC as the driver | protocol is openly documented; PgJDBC BSD-2 | Used by CockroachDB, YugabyteDB, QuestDB, CrateDB, Materialize and Google's PGAdapter. One server unlocks JDBC, psql, psycopg, Npgsql and psqlODBC. Cost: clients send PostgreSQL SQL and query `pg_catalog` (section 6, option B). |
| Apache Calcite Avatica | Apache 2.0 | A generic remote JDBC driver over HTTP with JSON or Protocol Buffers. Server side is expected to be Java. |
| Apache Arrow Flight SQL | Apache 2.0 | gRPC + Arrow columnar batches; the Arrow project ships a Flight SQL JDBC driver, an ODBC driver and ADBC drivers; C++ server library exists. Heavy dependency stack (Arrow, gRPC, protobuf). |

---

## 5. What a JDBC client needs (the surface to build)

Minimum useful driver (read-only), in the order a tool like DBeaver touches it:

1. `java.sql.Driver` registered through `META-INF/services/java.sql.Driver`, URL
   `jdbc:x64base://host:port/database` (section 8.3).
2. `Connection`: `isValid`, `getMetaData`, `setReadOnly`, `setAutoCommit`,
   `getAutoCommit`, `close`, `getWarnings`, client info, network timeout.
3. `DatabaseMetaData`: product and driver versions, `getTables`, `getColumns`,
   `getPrimaryKeys`, `getIndexInfo` (CDX/CNX/INX tags, the gap DBeaver showed over
   ODBC), `getTypeInfo`, `getImportedKeys` (empty until relations are exposed),
   identifier quoting, the SQL keywords list, `supportsXxx` flags that tell the truth.
4. `Statement` / `PreparedStatement` with `?` markers. First release binds on the
   client and sends a literal, exactly as ODBC-012 does (literal binding); true server
   binding follows the SQLsel parameter lane (hand-off 12.8).
5. `ResultSet`: forward-only, read-only, `getXxx` for every mapped type, `wasNull`,
   fetch size honored (rows come in batches), `getMetaData`.
6. `SQLException` carrying SQLSTATE, vendor code and message; `SQLWarning` chains for
   what ODBC reports as `SQL_SUCCESS_WITH_INFO` (for example `01S07`, `01004`).

Later (writes): `executeUpdate`, `commit`, `rollback`, `setAutoCommit(false)`,
`Savepoint` (OW6), batch updates, generated keys if x64 grows them.

---

## 6. Options

### Option A: own pure-Java Type 4 driver + own small protocol + dedicated server [RECOMMENDED]

Server `x64base_sqld` (C++, same tree, same build) owns one `odbc_session::Session`
per connection. Driver `bindings/jdbc` is plain Java with no dependencies beyond the
JDK.

- **For:** full control of metadata, SQLSTATEs and types, so JDBC matches the ODBC
  rulings by construction; no foreign SQL dialect to emulate; the protocol is small
  enough to be a teaching chapter ("how a database talks on the wire"); pure Java
  runs on z/OS unchanged; the server is the same C++ the engine already builds on
  Windows, Linux and (AIF-186) Linux on Z.
- **Against:** two new components (server and driver); only JVM clients benefit
  until another front end is added; we must write a conformance kit for our own
  protocol.
- **Cost:** L. Comparable to the ODBC driver: the session core already exists, the
  Java side is roughly the size of `driver.cpp`.

### Option B: speak the PostgreSQL wire protocol; use PgJDBC as the driver

- **For:** zero client code to write; one server gives JDBC, Python, .NET, psql,
  and even ODBC on Linux through psqlODBC; DBeaver Community works with its stock
  PostgreSQL connection.
- **Against:** clients do not just "speak the protocol", they **speak PostgreSQL**.
  PgJDBC's `DatabaseMetaData` runs large queries against `pg_catalog` and
  `information_schema`; DBeaver and psql run their own startup queries (`SET`,
  `SHOW`, `version()`, type OID lookups). Every compatible engine (CockroachDB,
  QuestDB, CrateDB) carries a long, never-finished tail of catalog emulation. Our
  SQLsel would have to parse or fake those queries, and an error would surface as a
  PostgreSQL-flavored message, not ours. Types are keyed by PostgreSQL OIDs; DBF
  blank dates and D1 have no natural PostgreSQL shape. The name "PostgreSQL" is a
  trademark of the PostgreSQL Community Association of Canada, so we could say
  "speaks the PostgreSQL wire protocol" but nothing more.
- **Cost:** M to start, open-ended to finish.
- **Verdict:** valuable as a **second front end on the same server, later (J7)**, once
  the session core and catalog are solid. Not the first step.

### Option C: Type 2 JNI driver, engine in-process (like xerial sqlite-jdbc)

- **For:** no server; same file-based model as the ODBC driver; fastest path for a
  Java program on the same machine.
- **Against:** native code per OS/CPU (Windows x64, Linux x64, Linux s390x, ...);
  z/OS needs a native z/OS build of the engine (phase Z, far off); a JVM crash takes
  the engine with it; does not give remote access, which is half the point.
- **Verdict:** not first. Could come later as an "embedded" mode of the same driver
  jar (H2 and Jaybird both do this) if students want zero-setup Java labs.

### Option D: Apache Arrow Flight SQL server

- **For:** modern, columnar, Apache-2.0; stock JDBC, ODBC and ADBC drivers exist; C++
  server library available.
- **Against:** pulls Arrow, gRPC and protobuf into the engine build (large, and an
  s390x build risk under AIF-186); built for analytic column batches, while x64base
  is record-oriented; protocol is not something a student reads in an afternoon.
- **Verdict:** this is the "platinum" option. Worth revisiting if analytics (TPC-H/DS
  scale-out) becomes a goal in its own right.

### Option E: Apache Calcite Avatica

- **For:** stock remote JDBC driver; Apache 2.0.
- **Against:** the server side is designed as Java around Calcite's `Meta` interface;
  a C++ server would implement Avatica's HTTP + protobuf protocol by hand, at which
  point Option A is simpler and ours.
- **Verdict:** prior art only.

### Option F: recommend a JDBC-ODBC bridge and stop

- **For:** works today on Windows with DBeaver Enterprise.
- **Against:** paid; Windows-only in practice; no z/OS; breaks the free-for-students
  rule.
- **Verdict:** documented in the user manual as a working path for people who already
  own such a tool. Not the project's answer.

---

## 7. Recommended architecture (Option A)

```mermaid
flowchart LR
  subgraph JVM["Any JVM (Windows, Linux, Linux on Z, z/OS)"]
    APP["Java app / DBeaver / JMeter"] --> DRV["x64base JDBC driver (pure Java)"]
  end
  DRV -- "XWP over TCP (TLS off loopback)" --> SRV["x64base_sqld"]
  subgraph HOST["x64base host (Windows, Linux, Linux on Z)"]
    SRV --> AUTH["identity: login(), member tokens"]
    SRV --> S1["Session per connection (odbc_session::Session)"]
    S1 --> ENG["engine: SQLsel, DbArea, locks, journal"]
    ENG --> FILES[("x64 / VFP / dBASE tables")]
  end
  ODBC["ODBC driver DLL (in-process)"] --> S2["same Session core"] --> ENG
```

### 7.1 Why a dedicated server, not the BBS daemon (ruling J-c)

| Concern | `dottalk_bbsd` today | What SQL needs |
| --- | --- | --- |
| Concurrency | serialized accept loop, one connection at a time | many connections, each with an open cursor or transaction |
| Session state | process-global identity session | one identity and one engine session per connection |
| Protocol | line-based text, capped request size | binary frames, large results in batches, long memo values |
| Failure blast radius | a crash stops the BBS, CHAT and the conch | a bad query must not take the agents' coordination down |
| Lifecycle | `DotTalkBBSD` task as SYSTEM | own task/service, own port, own log |

**Reuse its code, not its process:** the token check (`login()`), the bind discipline
(loopback by default, `SO_EXCLUSIVEADDRUSE` on Windows), the "do not leak which of
member/token was wrong" rule, and the start/stop/status script pattern
(`start_dtbbsd.ps1` becomes `start_sqld.ps1`).

### 7.2 Server shape

- One thread per connection (or a small pool), each owning one `Session`. The
  session core is already per-connection for reads. For writes it depends on the
  ODBC write lane's per-connection DML context (OW1 option A, built as WM-3); each
  connection is its own lock owner (OW3).
- Databases are **named, not pathed**: a server config maps `cascade` to a folder.
  Clients never send a file-system path (path confinement; the ODBC PDLC already
  flagged a missing confinement helper).
- Default bind 127.0.0.1. Any other bind requires TLS (J-h).
- Every statement runs under the authenticated member, with permission checks
  through the existing grant model (J-i).
- Logging: one line per connect, auth result, statement class, rows, SQLSTATE and
  elapsed time; no row data; no tokens.

### 7.3 XWP, the wire protocol (sketch, for the J0 spec)

Deliberately close to PostgreSQL protocol v3 in shape, so a student who learns one
recognizes the other.

- **Frame:** 1-byte message type, 4-byte length (big-endian, network byte order,
  includes itself), payload. Strings: 4-byte length + UTF-8 bytes. Big-endian on the
  wire is independent of the host and of the on-disk format (AIF-186 M-b keeps files
  little-endian; values cross the wire already decoded).
- **Startup:** client sends `HELLO` (protocol major.minor, driver name/version,
  requested database, options); server answers `WELCOME` (chosen version, server
  version, capabilities bitmap) or `ERROR`.
- **Auth:** `AUTH member token` inside TLS, or on loopback (J-g). Answer `AUTH_OK`
  with the member's display name, or a single non-revealing `ERROR 28000`.
- **Query:** `QUERY sql` (simple) and, later, `PREPARE` / `BIND` / `EXECUTE`.
  Answer: `ROW_DESC` (columns: name, x64base type letter, length, scale, nullable,
  JDBC type), then `ROWS` batches (fetch size from the client), then `COMPLETE`
  (row count, more-rows flag), each possibly preceded by `NOTICE` (SQLSTATE class
  01) records.
- **Values:** per cell a 1-byte tag (NULL, VALUE) then the value in a declared
  canonical form: integers as fixed-width big-endian, DECIMAL as text in canonical
  form (`-123.4500`, never locale), DATE as `YYYY-MM-DD`, TIMESTAMP as UTC ISO text
  with milliseconds (T holds UTC per the 2026-12-04 ruling), BOOLEAN as 0/1, text as
  UTF-8, binary as bytes. Memo and General fields are sent in chunks so a 10 MB memo
  never needs one buffer (D7).
- **Catalog:** `META kind args` (tables, columns, primary keys, indexes, types) answered
  as ordinary result sets, so the driver's `DatabaseMetaData` is thin.
- **Transactions (writes phase):** `BEGIN`, `COMMIT`, `ROLLBACK`, `SAVEPOINT`.
- **Control:** `CANCEL` on a side connection with a per-session secret (the
  PostgreSQL pattern), `PING`, `BYE`.
- **Errors:** `ERROR sqlstate vendor_code message [detail]`. The SQLSTATE is the same
  one the ODBC driver reports for the same condition, taken from the session's error
  category, never by parsing text.

### 7.4 Text and code pages

The wire carries Unicode (UTF-8). The server converts from the table's code page
using the same rules as ODBC (MW1 ruling 2026-12-06: Windows ANSI code page for narrow
text today). Bytes that do not convert are refused with `22021`, never guessed. z/OS
EBCDIC belongs to the server side in AIF-186 phase Z; a Java client on z/OS needs
nothing special because Java strings are Unicode.

### 7.5 Type mapping (mirrors hand-off 4.4 and D1-D7)

| x64base | JDBC type | Java value | Note |
| --- | --- | --- | --- |
| C(n) | CHAR (n) | String | D5: report CHAR, not VARCHAR, for x64 |
| V (VFP only) | VARCHAR (n) | String | |
| N(n,d) | DECIMAL (n,d), BIGINT when d=0 and n<=18 | BigDecimal / long | blank N/F = SQL NULL (owner ruling, ODBC 0.3.2) |
| F(n,d) | DECIMAL (n,d) | BigDecimal | same rule as ODBC |
| I | INTEGER | int | |
| B | DOUBLE | double | |
| Y | DECIMAL (19,4) | BigDecimal | |
| D | DATE | LocalDate | D1: blank date raises an error on fetch unless the connection property `blankAsNull=true`, then NULL plus an `SQLWarning` |
| T | TIMESTAMP_WITH_TIMEZONE (UTC) or TIMESTAMP | OffsetDateTime / Timestamp | J-l decides which one is advertised |
| L | BOOLEAN | boolean | D1 applies to blank logical |
| M (text) | LONGVARCHAR / CLOB | String, Reader | D7 chunked |
| M (binary), G | LONGVARBINARY / BLOB | byte[], InputStream | D7 chunked |

---

## 8. Driver shape (Java)

### 8.1 Toolchain (all free and open source)

| Tool | License | Use |
| --- | --- | --- |
| OpenJDK (for example Eclipse Temurin, or IBM Semeru on z/OS) | GPLv2 with Classpath Exception | build and run |
| Apache Maven (or Gradle) | Apache 2.0 | build, test, package (J-k) |
| JUnit 5 | EPL 2.0 | unit tests |
| DBeaver Community | Apache 2.0 | GUI client acceptance |
| SQuirreL SQL Client | LGPL 2.1 | second GUI client |
| Apache JMeter | Apache 2.0 | load and timing (JDBC sampler) |

### 8.2 Baseline

Java 11 minimum (J-j): it is LTS, has JDBC 4.3, runs on every target including IBM
Semeru on z/OS, and does not lock out older school lab images. The jar is a single
file with no third-party dependencies, so a student can put it on a classpath and go.

### 8.3 URL and properties

`jdbc:x64base://host[:port]/database?prop=value&...`

| Property | Default | Meaning |
| --- | --- | --- |
| `user`, `password` | none | member key and token (JDBC's standard names, mapped) |
| `ssl` | `true` unless host is loopback | TLS |
| `readOnly` | `true` | mirrors OW2: writes need an explicit opt-in |
| `blankAsNull` | `false` | D1 opt-in |
| `fetchSize` | 500 | rows per batch |
| `connectTimeout`, `socketTimeout` | 10 s, 0 | |

Default port: proposed 8766 (BBS is 8765), to be checked for conflicts (J-f).

---

## 9. Phases (after rulings)

| Phase | What | Done when |
| --- | --- | --- |
| **J0** | XWP v1 protocol spec as a contract doc (`docs/contracts/X64BASE_XWP_V1.md`) plus golden frames (hex test vectors) | owner approves the spec; vectors checked in |
| **J1** | `x64base_sqld` read-only: HELLO, AUTH, QUERY, ROWS, META, ERROR on loopback, one `Session` per connection; CTest with a tiny C++ or Python test client | CTest green on Windows and WSL |
| **J2** | `bindings/jdbc` read-only driver: Driver, Connection, Statement, PreparedStatement (client-side literal binding), ResultSet, metadata, exceptions | JUnit green against a live J1 server |
| **J3** | Regression: `REGRESSION RUN JDBC_DRIVER` mirroring `ODBC_DRIVER` (section 10); DBeaver Community and SQuirreL acceptance; capability matrix rows | PASS on Grimwood; user-manual page `jdbc.md` |
| **J4** | Remote: TLS, non-loopback bind, Tailscale route like PR 25; **security review before any work** (same rule as MCP phase 2) | review signed off by owner |
| **J5** | Writes: `readOnly=false`, autocommit, commit/rollback, savepoints, `40001`, `25006`; reuse OW1-OW13 | JDBC write probes mirror ODBC write probes |
| **J6** | Mainframe: driver on an s390x JVM under QEMU (free Temurin/Semeru s390x builds), server on Linux on Z under AIF-186; z/OS JVM client later | same regression green cross-endian |
| **J7** (optional) | PostgreSQL wire-protocol front end on the same server (Option B) | psql and PgJDBC read the Cascade sample |

Priority: background lane. ODBC (including write mode and the memo-write lane) keeps
priority, as the house rule already says. J0 can be written any time; J1 should wait
until WM-3 (per-connection DML core) is done, so the server is built on the final
session shape.

**Added 2026-12-14 PT (AIF-203, owner: "this will naturally upgrade to the jdbc or
branch off").** The ODBC-on-Linux lane (AIF-203,
`docs/maintenance/X64BASE_ODBC_LINUX_PDLC_V1.md`) does the J-d move first, as its phase
L1: the session core becomes `x64base_session` (`src/session/`, ruling S-b), and its L3
proves that library builds and runs on Linux. **J1 builds on that library and branches
off after L1**; it must not make a second copy of the session core. Proposed ruling LX-b.

---

## 10. Test oracle

The answer keys already exist; JDBC adds a third reader against them.

1. **Cascade ERP** (the `ODBC_DRIVER` regression's `cascade.*` probes): 43 table counts
   against the SQLite carrier through `cascade_oracle.py`; GL_Journal debit and credit
   totals 14,794.75 each. JDBC must give the same counts and totals.
2. **TPC-H-derived and TPC-DS-derived bundles** (`dottalkpp/data/systems/tpch_derived`,
   `tpcds_derived`): DuckDB answers the same queries; the bundle grader
   (`tpch_bundle.py`) compares. A JDBC runner feeds the same query files through the
   driver. Results are "TPC-H-derived" and "TPC-DS-derived", not TPC results.
3. **Three-way agreement:** for every probe, native CLI SQLSEL, ODBC and JDBC must
   return identical rows, SQLSTATEs and warnings. A difference is a bug in one of the
   two skins, never "close enough". This is the strongest check, because the ODBC
   driver is already proven against the same data.
4. **Protocol conformance:** the J0 golden frames, plus a fuzzed frame reader
   (truncated, oversized, wrong type byte, bad UTF-8) on the server; the same
   discipline as AIF-186's fuzzed readers.
5. **Timing:** JMeter or the TPC-C-derived driver through JDBC versus the in-process
   ODBC driver. Slower is expected (a network hop); per house rule the report says
   why, whether it can improve, and why others are faster (Pinocchio page, OI-079).

---

## 11. Security

- Loopback by default; remote only with TLS and after the J4 review.
- Tokens are member tokens from the identity store; the owner's token is never used
  by services or tests (same rule as the BBS).
- Auth failures are non-revealing (`28000`), rate-limited, logged.
- Path confinement: named databases only; `..` and absolute paths refused.
- Read-only by default at both ends (server config and driver property).
- Resource limits: max connections, max rows per batch, statement timeout, idle
  timeout; `CANCEL` works.
- No SQL text in logs beyond its statement class unless a debug switch is set on the
  server, not by the client.

---

## 12. Licensing and credits

**The license question is real.** The project is GPLv3 with a commercial license on
request (`LICENSING.md`, decided 2026-08-08). A JDBC driver is loaded into other
people's programs (DBeaver is Apache 2.0, Metabase is AGPL, a company's BI tool is
closed). Plain GPLv3 on the jar makes many open-source tools unable to bundle it, and
pushes every closed user to the commercial door even when they only want to read data.
Precedents:

| Driver | License choice |
| --- | --- |
| MySQL Connector/J | GPLv2 plus the Universal FOSS Exception (open-source projects under other OSI licenses may bundle it; closed products buy a commercial license). Same dual-license model as x64base. |
| MariaDB Connector/J | LGPL 2.1 |
| Jaybird | LGPL |
| PgJDBC | BSD-2-Clause |
| OpenJDK class library | GPLv2 with Classpath Exception |

Recommendation (J-n): keep the driver under the project's GPLv3 + commercial model,
**and add a FOSS exception** modeled on MySQL's Universal FOSS Exception, so
open-source tools can bundle it while closed commercial bundling still comes through
the commercial license. The server stays plain GPLv3 like the engine. `LICENSING.md`
says not to license subsystems separately; an *exception* on the client jar is an
added permission, not a separate license, but it is the owner's call and a lawyer
should read the final text.

**Credits to add when each item is first used** (house rule: everyone gets credited):

- PostgreSQL Global Development Group, for the frontend/backend protocol design XWP
  borrows from; PgJDBC project (BSD-2).
- Firebird Jaybird, H2, HSQLDB, Apache Derby (retired 2025-10-10), xerial sqlite-jdbc,
  Apache Calcite Avatica, Apache Arrow Flight SQL, MySQL Connector/J: prior art.
- OpenJDK / Eclipse Temurin / IBM Semeru, Apache Maven, JUnit 5, DBeaver Community,
  SQuirreL SQL, Apache JMeter: tools.
- CData, Simba (insightsoftware), OpenLink: named as commercial prior art only.
- DuckDB (MIT) and the TPC (trademarks TPC-H, TPC-DS, TPC-C) as already credited by the
  benchmark bundles; Luis Rocha's Chinook (MIT) if used as a JDBC sample.
- Java and JDBC are trademarks of Oracle and/or its affiliates; PostgreSQL is a
  trademark of the PostgreSQL Community Association of Canada.

---

## 13. Rulings (APPROVED 2026-12-12, all as recommended)

| # | Question | Options | Recommendation |
| --- | --- | --- | --- |
| J-a | Overall route | A own Type 4 + own protocol; B PostgreSQL wire + PgJDBC; C JNI Type 2; D Flight SQL; F bridge only | **A** (gold). B later as J7, C maybe later as an embedded mode, D only if analytics becomes its own goal. |
| J-b | Commercial bridges | mention as prior art only / recommend | **Prior art only**; the user manual keeps the DBeaver Enterprise bridge note as a "works if you own it" path. |
| J-c | Where the server runs | inside `dottalk_bbsd` / new dedicated process | **New process `x64base_sqld`**, reusing BBS auth code, not its process (7.1). |
| J-d | Session core | reuse `odbc_session::Session` / new core | **Reuse**; move it to a shared library target (for example `src/session/`) so the ODBC DLL and the server link one copy. |
| J-e | Protocol | own binary XWP / text line protocol / HTTP+JSON | **Own binary XWP**, PostgreSQL-v3-shaped, spec first (J0). |
| J-f | Default port | 8766 / other | **8766**, loopback; checked for conflicts on Grimwood and the Surface before J1. |
| J-g | Auth | member token in TLS (and on loopback) / SCRAM-SHA-256 | **Member token**, TLS required off loopback. SCRAM later only if the identity store grows SCRAM verifiers (Argon2id hashes cannot drive SCRAM). |
| J-h | Remote access | loopback only / TLS bind / Tailscale only | **Loopback in J1-J3**; J4 adds TLS bind and a Tailscale route after a security review. |
| J-i | Permissions | new grants (for example `data.read`, `data.write`) / reuse existing / none | **New grants through `USER GRANT`**, names decided at J1. |
| J-j | Java baseline | 8 / 11 / 17 / 21 | **11** (JDBC 4.3, every target, old lab images). |
| J-k | Build tool | Maven / Gradle | **Maven** (most common in teaching material, declarative). |
| J-l | T field type advertised | TIMESTAMP_WITH_TIMEZONE (UTC) / TIMESTAMP | **TIMESTAMP_WITH_TIMEZONE** since T holds UTC (2026-12-04 ruling); `getTimestamp` still works. |
| J-m | Phase order | read-only first, writes after ODBC write mode | **Yes**; J1 waits for WM-3. |
| J-n | Driver license | plain GPLv3 / GPLv3 + FOSS exception / LGPL / Apache 2.0 | **GPLv3 + FOSS exception** on the jar, server plain GPLv3; lawyer reads the text. |
| J-o | PostgreSQL wire front end | never / later optional (J7) / first | **Later, optional**. |
| J-p | Who builds it | Claude / Codex (no-deadline) / split | **Split**: Claude writes J0 and J1 (server touches the engine and the session core); J2 driver is a good no-deadline Codex or GitHub Copilot lane once J0 is approved. |

---

### 13.1 Owner focus: J-n and J-c

The owner approved every ruling and asked that two get focus. What that means in work:

- **J-n, driver license (GPLv3 + FOSS exception on the jar).** Next step: draft the
  exception text in `LICENSING.md` (a short "x64base JDBC Driver FOSS Exception",
  modeled on MySQL's Universal FOSS Exception), add an SPDX line plan for
  `bindings/jdbc`, and note how the commercial license covers closed bundling. The
  draft is review-needed and a lawyer reads the final text before the first driver
  release (J2). Until then nothing is published under the exception.
- **J-c, dedicated server `x64base_sqld`.** Next step: the server design goes into
  the J0 contract with the protocol: process model (thread per connection, limits),
  config file (named databases, bind, port 8766, TLS later), service/task
  registration beside `DotTalkBBSD`, start/stop/status script, log format, and the
  shared library target for the session core (J-d) so the ODBC DLL and the server
  link one copy. No code in the BBS daemon; only its auth helper is reused.

**Drafts (2026-12-12, review-needed, owner "focus" taken as go):**
`docs/maintenance/X64BASE_JDBC_LICENSE_EXCEPTION_DRAFT_V1.md` (J-n: recommends adopting
the Universal FOSS Exception 1.0 by reference; sub-rulings N-a..N-e; lawyer questions
L1-L5) and `docs/contracts/X64BASE_SQLD_SERVER_V1.md` (J-c: process per connection,
because the ODBC session core is serialized behind one process-wide mutex today;
sub-rulings S-a..S-g). **N-a..N-e and S-a..S-g APPROVED 2026-12-12 1:28 PM PT, all as
recommended.**

**J0 drafted 2026-12-12 (owner "go", 1:30 PM PT):** `docs/contracts/X64BASE_XWP_V1.md`
(XWP 1.0 spec, CC BY 4.0 per N-c) and golden frames `docs/contracts/X64BASE_XWP_V1_VECTORS.txt`,
generated and checked by `tools/jdbc/xwp_vectors.py --write|--check|--self-test`. Review-needed.

## 14. Open questions that are really the owner's

1. Is remote access (another machine, a mainframe JVM) a goal for 2027, or is local
   Java on Grimwood enough for now? It decides whether J4 is near or far.
2. Should students get a zero-setup embedded mode (Option C) for Java labs, or is
   "start the server, then connect" acceptable teaching?
3. Is there a target Java tool beyond DBeaver Community (Metabase, Pentaho, Jasper,
   an app server) that should be an acceptance client?

---

## 15. Findings from this scoping (co-development record)

- **The ODBC session core is already the shape a server needs.** `odbc_session::Session`
  is per-connection, takes a root and a read/write flag, and exposes select, DML,
  transaction end, table listing and description. The ODBC work built the JDBC
  server's heart without meaning to. Lifting it into a shared target (J-d) would also
  let the CLI and the MCP server (AIF-183) read through the same code.
- **The ODBC write-mode doc parked "out-of-process server" (option C) for ODBC.** That
  remains right for ODBC; for JDBC the server is required. Recording it here so the
  two docs are not read as contradicting each other.
- **DBeaver Community's gap (no ODBC) is closed by J2/J3**, which turns a recorded
  client gap into a client acceptance test.
- **Apache Derby retired on 2025-10-10.** A database built around a heavy standard
  protocol (DRDA) could not keep a team. Evidence for a small protocol of our own.

---

## References

- Owner's pasted survey and coordinator reply, project chat, 2026-12-12.
- `bindings/odbc/include/session.hpp`, `bindings/odbc/src/session.cpp`, `bindings/odbc/src/driver.cpp`.
- `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` (sections 4.4, 6, 7, 10).
- `docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` (section 2, rulings OW1-OW13).
- `docs/manuals/user/odbc.md`, `docs/manuals/user/odbc-capability-matrix.md`.
- `src/bbs/bbs_server.cpp`, `docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md`.
- `docs/maintenance/X64BASE_MAINFRAME_PORT_SCOPING_V1.md` (sections 3, 11).
- `LICENSING.md`, `CREDITS.md`.
- PostgreSQL frontend/backend protocol, postgresql.org/docs (protocol chapter).
- PgJDBC license: https://jdbc.postgresql.org/license
- Jaybird FAQ (license, Type 4): https://firebirdsql.org/docs/drivers/java/faq.html
- Apache Derby retirement notice: https://db.apache.org/derby/
- Arrow Flight SQL JDBC driver: https://arrow.apache.org/java/main/flight_sql_jdbc_driver.html
- Apache Calcite Avatica: https://calcite.apache.org/avatica/docs/

## NOT CLAIMED

No code, no build, no server, no protocol implementation, no driver. No change to the
ODBC driver, the BBS daemon or the engine. Every statement about a third-party
product's license or status was checked on 2026-12-12 against the links above and
should be rechecked before release.
