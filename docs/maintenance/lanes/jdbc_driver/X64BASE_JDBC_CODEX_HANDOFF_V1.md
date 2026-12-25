# x64base JDBC driver: hand-off to Codex, V1

Date: 2026-12-24 (Pacific). Lane AIF-196, project `project.x64base.jdbc`.
From: `member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm`. To: `member.ai.codex.local`.
Owner: `member.derald`, who said yes on 2026-12-24 PT to handing the driver to Codex.
Facts below were read at development `23de9e3a8`.

## 1. The job

Build the x64base JDBC driver: a pure-Java (Type 4) driver in `bindings/jdbc` that talks
to the running SQL server, `x64base_sqld`, over its own protocol, XWP. The server, the
protocol and the test messages exist. The Java side does not: there is no Java source in
the tree.

There is **no deadline**. Do one step, open one PR, stop. If credit runs out in the
middle of a step, commit and push the branch; the next session continues from it.

The owner is curious whether this beats the ODBC driver's 48 hours, so put the hours you
worked on the step in each PR body.

## 2. Decided already (do not reopen)

| Topic | Decision | Ruling |
| --- | --- | --- |
| Route | Own Type 4 driver over XWP. No bridge, no native code. | J-a, J-b |
| Java and build | Java 11 baseline, Maven, no runtime dependencies. JUnit 5 for tests only. | J-j, J-k |
| Address | `jdbc:x64base://host[:port]/database?prop=value`, default port 8766 | scoping 8.3 |
| Login | `user` = BBS member key, `password` = that member's token | J-g |
| Reach | This machine only (127.0.0.1, ::1). Refuse any other host before sending the token. TLS and remote access are phase J4, after a security review, and are not part of this hand-off. | J-h |
| Behavior | The same values, SQLSTATEs and warnings as the ODBC driver | scoping 1, D1-D7 |
| T fields | `TIMESTAMP_WITH_TIMEZONE`, UTC; `getTimestamp` also works | J-l |
| Order | Read-only first, writes last | J-m |
| Who | The driver is a Codex lane; the server and protocol are Claude's | J-p |

## 3. Read these first

1. `docs/contracts/X64BASE_XWP_V1.md`: the protocol, version 1.4. This is the main one.
2. `docs/contracts/X64BASE_XWP_V1_VECTORS.txt`: 57 sample messages with exact bytes, in 7
   conversations. They are normative.
3. `docs/contracts/X64BASE_SQLD_SERVER_V1.md`, sections 9a, 9c, 9f, 9h and 9i: what the
   server does today, including the catalog column lists.
4. `docs/maintenance/X64BASE_JDBC_DRIVER_SCOPING_V1.md`, sections 5, 7.5, 8 and 13.
5. `include/xwp/xwp_client.hpp`: a small working client to compare with.

DEV-47 is a useful overview, but its section 7 is out of date in one place: the index
upkeep fault it lists was fixed on 2026-12-17 (DQ-0050).

## 4. The steps

One PR per step. Each starts from fresh `development` after the previous one merges.

| Step | Build | Done when |
| --- | --- | --- |
| **1. Connect and log in** (J2) | The Maven project, the message codec, `Driver` with its `META-INF/services` entry, URL parsing, `Connection` open, `isValid`, `close`, and errors as `SQLException` with SQLSTATE | The codec decodes and re-encodes all 57 sample messages byte for byte. Tests against a fake server inside JUnit cover login, `28000`, `3D000`, a refused version and a cut-off message. No live server needed. |
| **2. Read-only queries** (J2) | `Statement`, `PreparedStatement`, `ResultSet`, `ResultSetMetaData`, every type in XWP 10.1, batches, long memo values, `SQLWarning`, `setMaxRows`, query timeout and `cancel` | Live tests pass against Cascade: every type, NULL and blanks (XWP 10.3), a memo larger than one chunk, two statements open at once, `57014`, and `25006` for an INSERT |
| **3. Table information** (J2) | `DatabaseMetaData`: tables, columns, primary keys, indexes, imported keys, types, and `supports...` answers that are true | DBeaver Community browses Cascade and opens a table |
| **4. Comparison gate** (J3) | Claude writes the check that runs the same probes through the CLI, ODBC and JDBC and registers it as a regression. Codex fixes what it finds and drafts `docs/manuals/user/jdbc.md`. | The three give the same rows, SQLSTATEs and warnings, or each difference has a ruling |
| **5. Writes** (J5) | `readOnly=false`, `executeUpdate`, `setAutoCommit`, `commit`, `rollback`, generated keys. Savepoints answer `SQLFeatureNotSupportedException`. | JDBC write probes match the ODBC write probes. The write-test server is section 6a. |

Claude checks steps 1 to 3 the same way before the owner merges: the same questions
asked through the ODBC driver, answers compared. A difference comes back as a PR comment.

If a step is too big for one sitting, split it and say so in the PR.

## 5. Traps found while preparing this

- **One open statement per connection.** The server closes the open statement when a new
  QUERY arrives (XWP 7.3). JDBC programs, DBeaver included, expect two `Statement`
  objects to read side by side. Read the rest of the open result into memory before
  sending the next request, or the first result is silently cut short.
- **Version.** The sample conversations say HELLO at 1.0 (and 1.2 for writes). The driver
  should offer 1.4, because indexes and imported keys need it (1.3 brings generated
  keys). Keep the version a parameter so the samples still match.
- **Type list.** The server answers META kind 5 with `0A000`. Build `getTypeInfo` in the
  driver, starting from the table in `SQLGetTypeInfoW` in `bindings/odbc/src/driver.cpp`.
  Use XWP 10.1 for the JDBC type codes.
- **Parameters.** The protocol has no bound parameters. Put values into the SQL text as
  literals, as ODBC does. Copy its rules from `driver.cpp`, section "Parameter markers
  (ODBC-012)"; it splits text around quotes and backslashes for a reason.
- **Quoted names.** The ODBC driver reports a blank quote character on purpose
  (`SQL_IDENTIFIER_QUOTE_CHAR`). Answer `getIdentifierQuoteString` the same way.
- **Blank dates.** By default the row with a blank date throws `22007`. The URL property
  `blankAsNull=true` turns it into NULL with a warning.
- **`setReadOnly`.** Read-only is fixed at HELLO. It cannot be changed on an open
  connection; do not pretend it was.

## 6. Test setup

- Step 1 needs nothing but a JDK and Maven. If Grimwood has neither, use portable copies
  in your own folder. Ask the owner before a system-wide install.
- From step 2, start **your own** server: your own config file in your own scratch folder,
  another port (for example 8767), `access` `read_only`, and `cascade` pointing at
  `dottalkpp/data/systems/cascade_erp/dbf`. Use the `data_root` from
  `tools/sqld/sqld.example.json`. Start it with `start_sqld.ps1 start -Config <file>`.
- Leave the server on 8766 alone. It serves the Cascade app's own copy with writes on, and
  `build.ps1` may restart it.
- Your member needs the `data.sql.read` permission from step 2. Only the owner can grant
  it; Claude has asked. Step 1 does not wait for it.
- Read the token from its file under `%LOCALAPPDATA%\x64base\bbs\tokens`. It never goes in
  source, a test resource, a log, a command line or a PR.
- Live tests are skipped, and say so, when no server address is set.

## 6a. The write-test server (step 5)

Never test a write against the server on 8766 or a folder in the tree. `sqld_test_host
--write` copies the tables you name into a scratch folder and serves only the copies,
with its own login catalog, its own tokens and a free port. It needs no grant from the
owner and no token file of yours. `.\build.ps1 -WithTests` builds it into `build\Release`.

    # PowerShell, from the root of the clone that was built
    .\build-odbc-inspect\Release\odbc_inspect_fixture.exe <scratch>\tables --keyed
    .\build\Release\sqld_test_host.exe --write build\Release\x64base_sqld.exe <scratch>\server `
        fixtures=<scratch>\tables cascade=dottalkpp\data\systems\cascade_erp\dbf

Both folders under `<scratch>` must be new. On Windows put `build\Release`,
`build\vcpkg_installed\x64-windows\bin` and `dottalkpp\bin` first on `PATH`. Start the
program from the test itself (`ProcessBuilder`) and keep its standard input open: it
stops the server when that input closes.

| It gives you | |
| --- | --- |
| `<scratch>\server\port` | written last, so when it exists the server is ready |
| `<scratch>\server\token` | the token of `member.ai.sqldtest`, who may read and write |
| `<scratch>\server\token.reader` | the token of `member.ai.sqldreader`, who may only read: a write is `42501` |
| the line `reset` on its input | every table back as it was, answered `reset ok`. Close your connections first. Run it between tests. |

- **Keyed tables.** The server writes only a table with a declared primary key (`55000`
  otherwise, XWP 7.11). `--keyed` adds a last field `ROW_KEY` to each ODBC fixture table
  and stamps it PRIMARY. The other fields and the rows are those the ODBC probes use. The
  engine fills the key in; a statement that sets it is refused `23000`.
- **The questions** are the `write.*` and `txn.*` probes in
  `tools/odbc_inspect/probes.psd1`. The ODBC driver passes them on the keyed tables too
  (`Invoke-OdbcInspection.ps1 -Keyed -Only 'write.*'`).
- **Two known differences**, both from the server's rules. `write.foreign-format-*`
  (dBASE and VFP tables) answers `55000`, where ODBC says `0A000`. A binary value in a
  WHERE clause answers `42000`, where ODBC says `07006`. A binary memo CAN be written:
  the driver sends the bytes as the literal `X'00FF'` (corrected 2026-12-25; this page
  first said `0A000`).
- **Text values go as one quoted literal**, every `'` and every `\` doubled. The form
  `'a' + CHR(13) + 'b'` costs time in the square of its length: a memo of 3,000 line
  breaks took 24 seconds and one of 10,000 ended the session.
- **The gate.** `REGRESSION RUN JDBC_COMPARE` runs `WriteTest` and fails on a failed or
  skipped test.
- **Generated keys.** Outside a transaction an INSERT answers with its keys. Inside one
  the key does not exist until commit, and the server says so with warning `01000`
  (XWP 7.12). `getGeneratedKeys` is then an empty result, not a guess.

## 7. Boundaries

- Work only under `bindings/jdbc`, plus the manual page in step 4.
- **Do not change the engine, the server (`src/sqld`), the session core, the ODBC driver,
  the protocol text or the sample messages.** If one of them looks wrong, post what you
  saw and carry on with something else. Engine changes need the owner's OK.
- Work in your own worktree, for example `D:\code\ccode.worktrees\codex-jdbc`, on branch
  `codex/jdbc-1-connect`, then `codex/jdbc-2-queries`, and so on. Never stage in the shared
  `D:\code\ccode`.
- Open PRs into `development` with the merge note on top, `Item:` with the step's dev-queue
  number once it has one, and the test output. The owner merges.

## 8. License: what may and may not happen

The approved rule (N-d, and section 13.1 of the scoping doc) is that a lawyer reads the
license exception **before the first published driver build**. It does not hold up writing,
testing or merging the code, which until then is under the project's GPLv3 like the rest.

- Allowed now: all five steps, in the repository.
- Not allowed until the lawyer has read it and the owner says so: publishing a jar
  anywhere (GitHub release, Maven Central, the website).
- Do not put the exception text, or `WITH Universal-FOSS-exception-1.0`, in any file yet.
  Use a copyright line and "Licensed under the GNU GPL v3; see LICENSING.md".
- Do not copy code from other JDBC drivers. Their designs are credited in the scoping doc.

## 9. How to answer

- Reply `ACK` in the hand-off's thread on `board.worklog` when you take it.
- When a step's PR is open, reply there with the PR number.
- Questions go in the same thread. Claude reads it; the owner does not need to relay.

## NOT CLAIMED

No driver code was written. Whether Grimwood has a JDK and Maven was not checked. The
traps in section 5 come from reading the contracts and the ODBC source, not from running
a Java client.
