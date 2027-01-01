# x64base ODBC native-session spike contract v1

Status: experimental, source-defined, review-needed. Owner: member.derald.
Lane: AIF-177. Scope: bindings/odbc and additive native read-only open; no distribution.

> **Superseded in part, 2026-12-05 (WM-13).** The paragraphs below describe the
> read-only spike as it was built. Since WM-1..WM-9 the driver also writes:
> read-write connections, SQL DML, transactions and index maintenance. Where
> they disagree, section "Write mode (WM-1..WM-9)" at the end governs. In
> particular "no mutating method is exposed", "calls are serialized;
> concurrent calls and SQL transaction isolation are not implemented" and "no
> SQL parser" are no longer true of the driver as a whole; the native adapter
> statements about read-only opens still hold for read-only connections.

## Current exported function surface (2026-12-05)

This table covers every export in `bindings/odbc/src/driver.def`, for both
`nolmdb` and `lmdb`. Implementation limits are source-evidenced in
`bindings/odbc/src/driver.cpp`; this table supersedes the historical spike
statements below where they describe these functions as absent.

The conformance column is the function's **ODBC 3 interface classification**
from Microsoft's [Function Conformance](https://learn.microsoft.com/en-us/sql/odbc/reference/develop-app/function-conformance)
reference. It is not a claim that this driver implements every feature of
Core or Level 1. Some Core functions have higher-level features, and attribute
support also depends on the value requested. In particular, descriptor,
parameter-array, cursor and cancellation limits remain as stated below.

| Export | ODBC conformance level | Implemented behavior and limits |
| --- | --- | --- |
| `SQLConnectW` | Core | DSN connection through SQLDriverConnectW; nonempty credentials refused. |
| `SQLAllocHandle` | Core | Environment, connection and statement handles; implicit descriptors only. Explicit descriptor allocation is refused. |
| `SQLFreeHandle` | Core | Owned handle teardown; children must be freed first and connections disconnected; implicit descriptors cannot be freed directly. |
| `SQLFreeStmt` | Core | SQL_CLOSE, SQL_DROP, SQL_UNBIND and SQL_RESET_PARAMS. |
| `SQLGetStmtAttrW` | Core | Implemented statement attributes and implicit descriptor handles; forward-only, one-row rowsets. |
| `SQLGetDescFieldW` | Core | Limited implicit descriptor headers: allocation type, count, array size and bind type; on the application descriptors also the type, precision and scale that SQLSetDescFieldW stored. Other fields return HYC00. |
| `SQLSetDescFieldW` | Core | Row and parameter application descriptors: type, precision (1 to 38), scale (0 to 38) and data pointer, for SQL_C_NUMERIC (DQ-0235); array size 1 and column-wise binding accepted. The implementation row descriptor is HY016; other fields return HYC00. |
| `SQLSetEnvAttr` | Core | ODBC version only: 2, 3 or 3.8; other attributes refused. |
| `SQLGetEnvAttr` | Core | Returns the selected ODBC version; other attributes refused. |
| `SQLDriverConnectW` | Core | DSN or DRIVER/DATABASE connection string with optional ACCESS; no interactive prompt. |
| `SQLDisconnect` | Core | Releases connection-owned resources; an active transaction is refused with 25000. |
| `SQLSetConnectAttrW` | Core | Implemented access, autocommit, isolation and compatibility attributes plus blank-value policy; unsupported values refused or substituted. |
| `SQLGetConnectAttrW` | Core | Readback of implemented connection attributes; not an unrestricted attribute surface. |
| `SQLGetDiagRecW` | Core | Ordered diagnostic records with SQLSTATE, native code and wide message; SQL_NO_DATA past the last record. |
| `SQLGetDiagFieldW` | Core | Implemented diagnostic header/record fields, including count, return code, SQLSTATE, message and origins; other fields refused. |
| `SQLGetInfoW` | Core | Implemented identity, type and capability information; unknown information types return HYC00. |
| `SQLGetFunctions` | Core | Individual, ODBC 2 array and ODBC 3 bitmap queries over the advertised export set. |
| `SQLExecDirectW` | Core | SQLsel SELECT and opt-in INSERT/UPDATE/DELETE; access checks and shared execution diagnostics. No general SQL or DDL claim. |
| `SQLPrepareW` | Core | Stores ASCII SELECT/INSERT/UPDATE/DELETE text; syntax and resolution are deferred to execution. |
| `SQLExecute` | Core | Executes prepared SQL with current input bindings; may request data-at-execution values. |
| `SQLParamData` | Core | Sequences waiting input-parameter tokens and executes after the final value; no output-parameter streaming. |
| `SQLPutData` | Core | Appends data-at-execution input pieces; NULL supported, fixed-size values require one piece. |
| `SQLCancel` | Core | Cancels pending data-at-execution state. No asynchronous or cross-thread running-query cancellation. |
| `SQLNumResultCols` | Core | Result column count; can describe a prepared executable SELECT before row fetch. |
| `SQLDescribeColW` | Core | Column label, SQL type, size, scale and nullability for the current/prepared result. |
| `SQLFetch` | Core | Forward-only, one-row fetch with bound-column conversion and row status; no scrolling or positioned updates. |
| `SQLFetchScroll` | Core | SQL_FETCH_NEXT only, identical to SQLFetch (one-row rowset, ROWS_FETCHED_PTR and ROW_STATUS_PTR filled); every other orientation HY106. Added 0.3.4 for DBeaver's JDBC-ODBC bridge, which fetches only through it. |
| `SQLGetData` | Core | Supported C target conversions and chunked text/binary retrieval from the current row. |
| `SQLBindCol` | Core | Column-wise result binding for supported C targets; no bookmarks or multirow arrays. |
| `SQLCloseCursor` | Core | Closes an open materialized result; 24000 if no cursor is open. |
| `SQLRowCount` | Core | Affected rows for DML; -1 for SELECT. |
| `SQLMoreResults` | Level 1 | Compatibility endpoint: closes the current result and returns SQL_NO_DATA. Multiple result sets are not implemented. |
| `SQLColAttributeW` | Core | Implemented numeric and string result-column attributes; unsupported identifiers refused. |
| `SQLTablesW` | Core | Tables under the connection root with implemented catalog/schema/type and name-pattern filtering. |
| `SQLColumnsW` | Core | Table field metadata and supported pattern filters; no cross-database catalog traversal. |
| `SQLPrimaryKeysW` | Level 1 | Declared primary-key column metadata for a named table. |
| `SQLForeignKeysW` | Level 2 | Standard 14-column ODBC 3 result set, always empty: no foreign keys are declared. HY009 when neither table name is given. Added 0.3.4 (DBeaver ER diagram / Foreign Keys tab). |
| `SQLProceduresW` | Level 1 | Standard 8-column ODBC 3 result set, always empty: there are no stored procedures. Added 0.3.4 (DBeaver Procedures node). |
| `SQLProcedureColumnsW` | Level 1 | Standard 19-column ODBC 3 result set, always empty. Added 0.3.4. |
| `SQLSpecialColumnsW` | Core | SQL_BEST_ROWID uses the declared primary key; SQL_ROWVER returns an empty result. |
| `SQLStatisticsW` | Core | Limited catalog: declared primary-key index row only; does not enumerate every physical index. |
| `SQLBindParameter` | Core | One input parameter set, supported C/SQL types, NULL and data-at-execution; output parameters and parameter arrays are not implemented. |
| `SQLNumParams` | Core | Counts markers in prepared SQL, excluding quoted text. |
| `SQLGetTypeInfoW` | Core | Catalog rows for driver-reported SQL types, optionally filtered by type. |
| `SQLSetStmtAttrW` | Core | Implemented attributes; unsupported cursor/rowset choices are refused or substituted. No async execution or parameter arrays. |
| `SQLEndTran` | Core | Connection commit/rollback, or each connected handle in an environment; no distributed transaction across connections. |

`SQLGetFunctions` advertises presence, not completeness of every optional
feature. `tools/selfdoc/check_odbc_surface.py` checks exports, definitions,
advertisements, contract mentions and direct probe coverage. Its NOTE verdict
for an entry without a direct harness call is not a runtime conformance proof.

This first executable spike owns native DbArea cursors per Session. Handles
belong to exactly one session and are not reused. Disconnect destroys only that
session's cursors. No engine handle or mutating method is exposed to callers.
Calls are serialized; concurrent calls and SQL transaction isolation are not
implemented or advertised. There is no SQL parser or prepared execution.
The ODBC-004 continuation adds an experimental Driver Manager connection ABI.

The fixture value contract covers native character strings (padding preserved,
ASCII fixture data only), integral N fields parsed as int64, and native nulls
represented separately. Other field types are rejected. Blank numeric values
fail conversion rather than becoming zero or NULL (spike-era rule; superseded
2026-12-05, see "Blank numbers" below: a blank N or F reads as NULL). No general Unicode, memo,
decimal or SQL value-conversion claim is made.

The native adapter carries typed internal errors. The ODBC connection ABI maps
failures to SQLSTATE records; query error mapping remains future work.
Cursor lookup validates ownership before touching storage. Paths
accept only simple table names and must resolve directly under the canonical
root. This is a fixture safety check, NOT a secure sandbox: check/open races,
reparse-point replacement and broader Windows path security remain unproven.

Native DbArea now accepts OpenMode::ReadOnly for disk tables; the original
one-argument open retains read/write behavior. The adapter uses an input-only
stream. Native append/delete/write/replace/primary-metadata operations reject
read-only areas before altering state or taking write locks. Read-only areas
cannot acquire native table/record write locks. Native release_held already
tracks acquisition by DbArea address, so no read-only-specific close guard is
needed (E1 corrected the earlier explanation). Reopening resets access mode.
Read-only RAM opens are explicitly unsupported. No memo/index manager is attached
by this adapter; separate sidecar permissions are not certified here.

CODEX-20261201-ODBC-003 proves Windows read-only-file access with a writable-open
negative control, rejected mutations, byte stability after raw stream attempts,
and sibling lock preservation. Stream failbit is not reliable evidence of a
failed raw write on MSVC: the byte readback is authoritative. This does not
restrict a trusted caller from opening another writable handle, nor establish
an application sandbox. Tests still use exclusive disposable fixtures.
SQL/ODBC read-only end-to-end milestone is not done. CLI behavior is unchanged;
ODBC-006 relocates the unchanged SQLsel typed carriers to shared headers.

Read-only source preflight: include/xbase.hpp; src/xbase/dbf_file.cpp,
dbarea.cpp, record_view.cpp, x64_field_meta.cpp and xbase_locks.cpp; adapter/test.
Inherited contract shelf, database safety and value contracts remain applicable.
Classification: C3 shared engine access contract. Additive overload preserves
existing source callers; consumers must rebuild because DbArea layout changed.
Proof: standalone MSVC engine rebuild plus the native CTest harness. Full CLI,
LEGACY/LMDB profiles and other platforms were not rebuilt or certified.

## Source mutation preflight

Source target: bindings/odbc/CMakeLists.txt, include/session/session.hpp,
src/session/session.cpp (moved from bindings/odbc by AIF-203 L1, e2bc87400; built by
cmake/X64baseSession.cmake as x64base_session), bindings/odbc/tests/session_test.cpp.
Owning subsystem: ODBC binding, experimental native adapter.
Contracts read: contract shelf/registry/lifecycle; Python binding trust contract;
DATABASE_SAFETY_CONTRACT_V1; VALUE_LOCALE_COLLATION_CONTRACT_V1.
Evidence states: existing binding trust is source-defined with bounded historical
proof; database/value contracts are draft blocking design constraints.
Constraints: independent ownership, no live mutations, no display-text parsing,
no second SQL implementation, no inherited distribution authorization.
Behavioral effect: standalone native test seam; existing CLI behavior unchanged.
Build profile: standalone binding spike; index NONE; explicit component flags;
shared native source lists/build vectors; Windows x64 MSVC dynamic CRT.
Classification: production-intended program, laboratory spike, C2 binding API.
Proof plan: CTest native harness, interleaved exact rows and cursor identities,
invalid inputs, close isolation, repeated lifecycle and unchanged fixture bytes.
HELP/metadata impact: no command surface changes; no generated HELP/manual work.
Known uncertainty: SQLsel context extraction, transaction ownership, same-file
writer transaction isolation, memo/index sidecars and full type/encoding semantics.

## Review triggers and ownership

Adding SQL, writes, memo/index support, threads, release exports or installer
requires an expanded contract and corresponding behavioral proof. Preserve
native engine semantics; do not treat this fixture contract as a release policy.
Tests: bindings/odbc/tests/session_test.cpp, registered with CTest by the standalone
CMakeLists. Detailed run evidence belongs in the AIF-177 closeout.

## ODBC-004 connection ABI and peer-review disposition

This is an ODBC 3.x development subset, not Core conformance. Driver exports
environment/connection/statement lifecycle, read-only connection attributes,
selected information/capabilities and Unicode diagnostics. Statements own four
distinct implicit descriptors (ARD/APD/IRD/IPD); GetStmtAttrW exposes them, and
supported descriptor headers report automatic allocation and no bound columns.
Explicit descriptors and SQL execution remain unsupported. Disconnect frees
statements and their descriptors automatically.

Source preflight: bindings/odbc/src/driver.cpp, driver.def, CMakeLists.txt and
tests/connection_test.cpp; shelf/safety/value contracts apply. Native engine is
unchanged by this ABI addition except peer-review E1/E2 corrections. The driver
catches C++ exceptions at the ABI, validates opaque identities, owns diagnostic
records per handle and serializes registry access. This is not a general SQL
threading guarantee. API trace logs no credentials, roots or SQL text.
SQLGetFunctions advertises only implemented functions.

Review: docs/maintenance/ODBC_PEER_REVIEW_AIF177_2026-12-01.md.
B1: exit 0xC0000005; WER fault in odbc32.dll+0x285bb reading address 0x40;
API trace never entered driver SQLDisconnect. The faulting instruction reads
through a null descriptor. Added implicit descriptors and their accessors;
the same live-statement disconnect now passes. The suggested detach fix was
not used: it cannot address a crash before driver disconnect is entered.
E1 removed the dead close guard; E2 disables WriteRows/DeleteRows capabilities
on read-only areas. R2 builds every test target; R3 records the ABI and failed
pre-fix run in the ODBC-004 closeout. Compatibility decisions follow below.

### Explicit compatibility decisions (D1-D3)

- D1: NOPROMPT, COMPLETE and COMPLETE_REQUIRED accept a complete supplied string
  without UI. PROMPT is unsupported; incomplete strings fail with a diagnostic.
- D2: READ_WRITE is substituted with READ_ONLY and warning 01S02. Nonzero
  LOGIN_TIMEOUT is substituted with zero and the same warning; this local root
  connection makes no timeout guarantee. Reads report the actual effective
  values. Invalid mode values fail; AUTOCOMMIT_OFF remains unsupported.
- D3: DBQ aliases DATABASE; duplicates across either spelling fail. APP is
  accepted as ignored descriptive metadata, never logged or echoed. Unknown
  options and credentials such as UID/PWD remain refused; no silent credential
  discard. Completed strings normalize to DRIVER/DATABASE with brace escaping.

These are explicit working compatibility policies, not claims of Excel/BI
compatibility. E3: native set()/setFieldNull() still stage memory values; this
legacy buffer API is not a persistence operation. The read-only adapter exposes
neither setter. Native persistence methods refuse read-only writes. Before
SQLsel integration, its execution path must reject mutation intent before
staging so it cannot present a dirty buffer as committed data.

D4-D7: HY diagnostic class origin is ISO 9075; ODBC subclass origins use the
applicable listed subclasses. Unsupported SQLConnectW reports HYC00. Explicit
descriptor allocation reports HY092 on its parent connection. SQLFreeHandle
validates and erases directly, outside the diagnostic callback that holds a
Handle reference. Only implicit descriptor headers are implemented.

## ODBC-006 SQLsel extraction preflight (2026-12-02)

Source targets: src/cli/sqlsel_statement.cpp/.hpp and a shared result header;
trigger_veto_arm_work.dts plus a standalone transcript grader for the autocommit
reproduction. Subsystems: SQLsel AIF-074, trigger test AIF-087, ODBC AIF-177.
Contracts read: shelf README/registry/lifecycle, this contract, database safety
and value/locale contracts, SQLsel source contracts, Claude's seam handoff and
owner D1-D5 rulings. Evidence states: experimental binding; source-defined SQLsel;
database/value blocking design constraints. The reconciled integration plan is
X64BASE_ODBC_SQL_INTEGRATION_V1.md under docs/maintenance.

Behavioral effect of the first extraction: move the existing QueryResult carrier
to a reusable header without changing parsing, evaluation, cell kinds or CLI
rendering. A carrier alone is not an executable connection-isolation seam.
The failing test checks the second implicit DML after actual commit refusal;
retaining the original failed transaction is existing intentional behavior.
Do not discard that retained transaction to make the new test green.

Proof plan: full MSVC DEVELOPMENT/LMDB CLI rebuild and Curated Suite before
extraction; all 18 named SQLSEL specs before/after; real trigger-veto control and
refusal before grading the autocommit probe. No ODBC fetch or DML implementation
in this slice. HELP syntax and generated documentation are unchanged. Source
usage drift already identified in the handoff remains separately recorded.

ODBC-006 observed: full CLI build and Curated Suite 39/39 passed before extraction;
the exact 18-spec SQLSEL set passed before/after. include/sqlsel/query_result.hpp
and tuple_types.hpp compile for a consumer with only the public include path.
The old CLI tuple_types.hpp forwards to the one shared definition. No resolver,
diagnostic sink, query API, driver capability, fetch or DML behavior is added.
Autocommit continuation test is RED: the second implicit UPDATE silently stages
after a vetoed commit. Existing trigger control/refusal/recovery checks stay green.
New evidence is local pending commit; see the ODBC-006 closeout.

## ODBC-007 context/diagnostic extraction preflight

Targets: sqlsel_statement.cpp/.hpp, tuple_builder.cpp/.hpp, public SQLsel
context header, and a focused native context regression exposed by REGRESSION.
Owning subsystems: SQLsel AIF-074, typed tuple seam, consumer AIF-177.
Contracts: inherited shelf/lifecycle, database safety/value contracts, existing
SQLsel and tuple source contracts, reconciled handoff and owner D1-D5.
Effect: explicit resolver and per-invocation diagnostic/result transport through
SELECT, nested queries and set operations. CLI adapter preserves current text,
workspace policy and settings. Direct-area tuple plans avoid global slot lookup.
No global engine swap, thread-local context or stdout scraping. JOIN contention
with another owner is classified 40001. A permanent capability refusal is
Unsupported/0A000; inability to create a lock sidecar is non-retryable. Diagnostic
severity distinguishes Information, Warning and Error independently of category.
External memo decoding requires a caller-owned field decoder (supplied by
ODBC-017 for x64 text memos). External parallel execution remains refused.
Proof: two independent native roots with the same logical table names; exact
interleaved values, nested SELECT, error categories, blank-vs-NULL, rejected DML,
cursor restoration and unchanged files; all 18 existing SQLSEL specs green.
No ODBC function is advertised or enabled by this internal extraction. No push.

Review correction (Claude / owner D6, 2026-12-02): the initial ODBC-007 note
incorrectly classified every JOIN lock refusal as 40001. A read-only area's
permanent inability to take an exclusive lock is not contention. D6 authorizes
shared reader sidecars without table-byte writes. The engine substep must prove
race-safe reader/writer arbitration, distinct same-process connection ownership,
reader coexistence, both conflict directions, stale cleanup, access failure and
LOCK WHO reporting, retaining the 18 SQLSEL specs and test_lock_protocol.
ODBC-007 implemented the explicit context/diagnostic path and native shared
reader leases. Exact SQLSEL 18/18, SQLCONTEXT, expanded native lock protocol and
ODBC connection CTest 2/2 pass locally. Sidecars are unique per acquisition,
owned by an explicit context token, and released per area/lease. Writers honor
readers at both lock entry points; readers publish then inspect writers. No
DBF bytes are written by the read path. LOCK WHO READERS exposes lease owners.
See SESSION_CLOSEOUT_ODBC_SQLSEL_CONTEXT_2026-12-02.md for captured evidence,
known boundaries and undo. ODBC-006 is local commit 255a04c23; ODBC-007 remains
an uncommitted candidate. The standalone SQLsel consumer/link boundary and
ODBC execution/fetch remain next; no driver SQL capabilities were enabled.
## ODBC-008 standalone linkage and read-only ABI preflight

Owner authorizes local ODBC-007 commit, then standalone SQLsel linkage and
read-only execution/fetch; no push. Targets: sqlsel_statement/tuple_builder
build boundaries, bindings/odbc session/driver/tests/CMake, public SQLsel API.
Use one parser/executor with CLI-only adapters excluded from standalone target.
No fake shell engine or mutable global session substitution. Preserve 18 SQLSEL
specs; native standalone tests must prove resolver isolation and shared locks.
Driver tests must use Windows Driver Manager, typed metadata/fetch, NULL versus
blank, truncation, cursor lifecycle, diagnostics, rejected DML and two roots.
Start with current C/integral-N type gate; report unsupported surfaces honestly.

## ODBC-009 read-only completeness preflight

Authorization: owner 2026-12-03, section 12 order, no push. Baseline ODBC
3/3 and main CTest 44/44 pass after AIF-178. Targets are bindings/odbc
driver, session and tests. Preserve the shared SQLsel executor and 18 specs.
First preserve successful query informational diagnostics as ordered 01000
records and SQL_SUCCESS_WITH_INFO; subsequent calls replace the diagnostic
area normally. Test through the Windows Driver Manager, including multiple
records and continued fetch. Wider types with D1/D5 and reparse preparation
follow in that order. Owner split 2026-12-03: SQLColAttribute and catalogs
belong to Claude after this commit; the incomplete catalog code and capability
advertisements were removed. DML and AUTOCOMMIT_OFF stay refused.
Experimental connection attribute 12001 takes SQLUINTEGER values 0 (default,
blank D/L fetch error) or 1 (NULL_WITH_INFO); it is private to each connection.
**Blank numbers (owner ruling 2026-12-05, AIF-177).** A blank N or F field
reads as SQL NULL, always, with no diagnostic; attribute 12001 does not apply
to it. How it differs from D1: a blank date or logical is still refused by
default, because a client can mistake a guessed date or flag for real data. A
blank number had no safe reading at all: it came back as empty text, and as
22018 when asked for a number. Access threw on the row, and .NET raised a
format error. Found opening Cascade ERP in Access: blank REPORTS_TO,
PARENT_ID, LIST_PRICE, CUSTOMER_ID and SO_ID broke 5 of 43 tables. NULL is
not zero: SQLSEL comparisons are unchanged (a blank fails `> 0`), and a
stored NULL still reads as NULL. I, B and Y are binary and have no blank
form. Probes `type.numeric-blank-*`, `dotnet.numeric-blank`.
N maps to DECIMAL except integral widths: <=4 SMALLINT, <=9 INTEGER, <=18
BIGINT (owner ruling 2026-12-05, WM-11; until then every integral width <=18
was BIGINT, which Access links as Text(255)); F maps to DOUBLE,
I to INTEGER, Y to DECIMAL(19,4), D to DATE, L to BIT, C remains CHAR.
SQLPrepare stores SELECT text; SQLExecute reparses through the shared executor.
Parameter markers remain refused and are not assigned to this step.

## ODBC-010 conversion preflight

Owner assigns date/logical character spelling and B double conversion after
ODBC-009. Driver character conversion uses yyyy-mm-dd and 1/0. Standalone B
reads exact little-endian bytes from the connection's table, serializes with
max_digits10, and passes through a caller-owned SQLsel decode callback on both
single-source and JOIN paths. CLI contexts omit the callback and keep existing
native text behavior. Decoder failures abort external SELECT, never drop rows.
Proof: real Driver Manager exact >10dp double and JOIN; three harness gaps
closed and promoted to regression guards; SQLSEL 18 and full CTest retained.

## ODBC-017 D7 text memo preflight

The SQL session resolves native x64 M(8) object IDs and M(16) reference tokens
through MemoStore::open_read_only. Sidecars must resolve inside the configured
root. Empty references produce empty text; stored NULL remains SQL_NULL_DATA.
Missing, corrupt or invalid selected references fail without creating or
repairing a sidecar. The SQL table-open gate no longer rejects a table merely
for containing a memo; field decoding happens when execution consumes it.
An unselected memo is not decoded by a direct single-table projection.

Text memo metadata is SQL_LONGVARCHAR. SQL_C_CHAR returns the UTF-8 payload;
SQL_C_WCHAR converts it strictly to UTF-16. Chunk indicators count remaining
bytes in the requested encoding, partial chunks return 01004, the last returns
SUCCESS and exhaustion returns NO_DATA. SQLSEL ORDER BY uses decoded values.
The connection owns sidecar handles; they are released after each statement.

This slice is text-only: binary-flagged M and General remain unsupported, and
D7's SQL_LONGVARBINARY / SQL_C_BINARY branch remains work to do. JOIN and
expression source materialization may consume fields beyond the final select
list; skipping invalid/unimplemented fields there requires dependency pruning.
These limits are not represented by the two original text-memo gap probes.

## ODBC-018 D7 binary memo, General and source-field pruning

A binary memo is an x64 M(8) or M(16) field whose descriptor carries the VFP
binary flag (0x04 at byte 18). The session reads its payload through
MemoStore::get_payload_id, a read-only reader that returns the bytes of a live
object of either DTX payload kind. A text memo still requires a TextUtf8
object. No DTX format change and no engine write path were added; the fixtures
write the payload with the ordinary text writer, then set the flag and flip
the object kind, and verify both by reading them back.

SQLColumns and result metadata report a binary memo as SQL_LONGVARBINARY, type
name BLOB (session type letter 'W'). SQL_C_BINARY returns raw bytes with no
terminator; the indicator counts remaining bytes, partial chunks return 01004,
the last returns SUCCESS and exhaustion returns NO_DATA. SQL_C_CHAR and
SQL_C_WCHAR return upper-case hex, two characters per byte. SQL_C_DEFAULT is
SQL_C_BINARY. SQLBindCol accepts SQL_C_BINARY. A result column is marked binary
by field name across the tables the statement resolved; if same-named memo
fields disagree on the flag the statement is refused 0A000 rather than guessed.

General (G): no flavour creates a G field and x64 has no G storage convention,
so there is no payload to read. A G column describes as SQL_LONGVARBINARY, type
name GENERAL; a selected G column is refused 0A000; an unselected one never
blocks its table. Real General reads need a VFP FPT reader, a separate lane.
SQLGetTypeInfo lists BLOB and GENERAL (eleven types).

Source-field pruning: with a caller-owned decoder, a materialized JOIN source
decodes a field only when its name appears as an identifier anywhere in the
statement. The set is a superset by construction (keywords, aliases and table
names only widen it). A select-all star (SELECT *, alias.*), a macro (&) or a
name-indirect function (FIELD, EVAL, EVALUATE) keeps every field. An
unreferenced field keeps its native text and no consumer reads it. CLI
execution is unchanged. A table or alias that shares a field's name makes that
field referenced; this costs a decode, never a wrong answer.

## Write mode (WM-1..WM-9, 2026-12-05)

Design, rulings OW1-OW13 and the per-step record:
`docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` (s3 rulings, s15.1
progress). User-facing page: `docs/manuals/user/odbc.md`. This section states
the contract; each clause names the probe or test that holds it.

**Access (OW2).** `ACCESS=READONLY|READWRITE` in the connection string,
default READONLY; any other value, a repeated key or an unknown key is refused.
`SQL_ATTR_ACCESS_MODE` may tighten to read-only, and loosen only as far as the
connection string allowed (`01S02`). DML on a read-only connection is `25006`
before it reaches the engine. A read-only connection never writes table bytes
(fixture byte guard). Probes `write.readonly-default`, `write.access-*`.

**One engine (OW1).** DML runs through the shared SQL core
(`cmake/X64baseSqlselCore.cmake`, compiled by the CLI and the driver from one
list; CTest `odbc_driver_build_and_test` builds the driver from the same
commit). Each read-write connection owns one `sqlsel::DmlContext`: its own lock
owner, table-state store, buffers, journals and transaction (OW3). No second
SQL implementation exists in the driver.

**Statements.** `SQLExecDirect` and `SQLPrepare` accept SELECT, INSERT, UPDATE
and DELETE, one statement per call. `SQLRowCount` after DML is exact. UPDATE
and DELETE require WHERE (`0A000`, D4). Transaction-control text (BEGIN,
COMMIT, ROLLBACK, START, END, SAVEPOINT, RELEASE) is `0A000` (OW11).

**Transactions.** Autocommit by default. `SQL_ATTR_AUTOCOMMIT` off begins a
transaction at the first DML; `SQLEndTran` on a connection or environment
ends it (no two-phase commit across connections). A multi-table transaction
commits under one group decision. A failed statement is undone to its mark
and the transaction continues (OW6). A commit that reaches no decision, and
any refused enlistment lock, roll the transaction back: `40001` for
contention, `HY000` otherwise (OW5). A decided commit whose apply or index
save did not finish returns `SQL_SUCCESS_WITH_INFO` `01000`; it is committed.
`SQLDisconnect` with a transaction open is `25000`; a session destroyed with
one open rolls it back. At process exit the driver closes nothing: an open
transaction has reached no decision, so it is undone, and its lock files are
reclaimed as a dead owner's. Isolation READ COMMITTED; a SELECT inside a
transaction sees that transaction's staged rows (D3). Advertised per s12.1:
`SQL_TC_DML`, READ COMMITTED, `SQL_MULTIPLE_ACTIVE_TXN` Y, `SQL_CB_PRESERVE`.
Probes `txn.*`, `lock.*`; tests `odbc_dml_context` D1-D15.

**Locks (OW4, ruling A).** Enlistment takes a write-intent table lock: it
refuses other writers and admits readers; the commit publishes a
commit-pending mark that refuses new readers and is refused by held reader
leases. A reader and a committer can both be refused, never both admitted
(`dottalkpp_lock_protocol_test` G7, G8).

**Network shares (WM-12).** A UNC or remote-drive data root is written like a
local one (OW12 lifted; `write.network-share`). The stale-lock rule is
host-aware (AIF-178 F-4): each sidecar records `host=` and `hostid=` (FNV-1a
64 of the machine identity: on Windows the computer name and the system
volume serial, no registry; Linux `/etc/machine-id`; the host name when
neither can be read), and a lock is reclaimed only when it
was written on this host and its pid is dead, or belongs by now to a process
that started at another time than the recorded `pstart=` (2027-01-01;
`dottalkpp_lock_protocol_test` G14). A sidecar without `hostid=` (an older
writer) is judged by the host name in its owner token, and one without
`pstart=` by its pid alone. On Linux the pid counts only in the PID namespace
and boot that `pidspace=` records: a lock from another namespace is kept, one
from an earlier boot is reclaimed if both boot ids are the kernel's own. Another
host's lock is `40001`, never reclaimed (`wm12.*`).

**Formats and values.** Only x64 tables are writable; dBASE, FoxPro and VFP
are `0A000` and are opened read-only to decide it (OW10). Text memo columns on
x64 tables are writable since WM-10, copy-on-write (a new object per write,
synced before the decision). Since WM-10b a binary memo is written from an
`SQL_C_BINARY` parameter only (a new Binary object; a binary parameter
elsewhere is `07006` in a WHERE, `0A000` into another column), and
data-at-execution (`SQLParamData`, `SQLPutData`, `SQLCancel`) is provided.
Container memos and container values are `0A000`. Values go through the shared field-store gate:
`23000` NULL into a field not declared NULL, `22001` too wide (never
truncated), `22003` out of range, `22018` not a value of
the type, `22007` a date or datetime it cannot read. `''` into a D field
is refused `22007` (owner ruling 2026-12-05, the mirror of D1's read
refusal; `write.empty-date`, `write.empty-date-param`), and CLI SQL refuses it
the same way (second ruling the same day: SQL is consistent everywhere). A
blank date is written in SQL only by omitting the column; native xBase
commands (REPLACE, CALCWRITE) still write blank dates. Field rules apply only
where the table's own database binds one (SYSRULE/SYSRULEBIND or its text
rules); the hidden name-keyed rules (STATUS, GPA, AGE ...) were retired
2026-12-08 (AIF-184 P5, 849ad9636). Since 0.3.8 (AIF-177 MW1) an `SQL_C_WCHAR`
parameter may carry characters above U+007F: into a memo field it is stored as
UTF-8, into a C field in the ANSI code page (the code page a C field is read in
since 0.3.7), and in a WHERE or an expression it is ANSI-code-page text; a
character the code page cannot hold is refused `22018` and nothing is written.

**Extra decimals round, with a warning (owner ruling 2026-12-09, 0.3.5).** A
number with more decimals than its N or F field holds is rounded half away from
zero, the CLI's rule (2179d6054), instead of being refused `22003`. The
statement returns `SQL_SUCCESS_WITH_INFO` with `01S07` naming the column, once
per column per statement; exactly the field's decimals (or only trailing zeros
past them) stays `SQL_SUCCESS`. Probes `write.decimals-over`,
`write.decimals-exact`, `write.decimals-exact-insert`. One statement, one result
set: `SQL_MULT_RESULT_SETS` answers `N` (probe `info.mult-result-sets`).

**Keys (WM-11).** A row's PRIMARY or registered-unique key and a blank SID
are minted when the row is created, the column's highest value plus one, by
the same planner APPEND uses (`src/cli/row_key_plan.cpp`), in the shared
commit and in journal replay; a value staged for the key is kept only if not
blank, and naming a PRIMARY key in DML is still `23000`. Probe
`wm11.insert-mints-key`; CLI transcript `wm11_sql_insert_mints_key.dts`.

**Clients (WM-11).** Connection by DSN (`DSN=`, `SQLConnect`) reads `DATABASE`
and `ACCESS` from the DSN; the connection string's `ACCESS` wins, `DATABASE`
comes from one place only, and a non-empty `UID`/`PWD` is refused. ODBC 2
applications get the 2.x date type codes and may fetch dates as `SQL_C_DATE`
/ `SQL_C_TIMESTAMP`. `SQLSpecialColumns` returns the PRIMARY key for
`SQL_BEST_ROWID` and nothing for `SQL_ROWVER`; `SQLStatistics` returns it as a
unique index named PRIMARY (index tags are not listed). For a one-table
SELECT, `SQL_DESC_BASE_TABLE_NAME` names the table, `SQL_DESC_BASE_COLUMN_NAME`
names the source field even under an AS alias or through a join (an expression
keeps its alias), `SQL_DESC_LABEL` is the field's stored caption for a plain
field copy (AIF-201 U5b), SQLColumns REMARKS is the field's stored help text,
else NULL (U5a), COLUMN_DEF is the field's DEFAULT rule (text and dates quoted,
numbers bare, `CURRENT_DATE`, `CURRENT_TIMESTAMP`), else NULL (AIF-184 RD3), `SQL_DESC_UPDATABLE` is
READWRITE_UNKNOWN for a non-key field on a writable connection, and
`SQL_DESC_AUTO_UNIQUE_VALUE` is true for the PRIMARY key. A prepared SELECT
is described before execution by running it once. Timestamp parameters
render as ISO text under the s15.2 rule; fractional seconds are `22008`.
Probes `wm11.*`; client scripts `tools/odbc_inspect/clients/`.

**Indexes (OW7).** The nolmdb flavor builds xindex LEGACY (no LMDB; the DLL imports
no `lmdb.dll`). A CNX bound to a written table (beside it, its `indexes`
folder, `<data root>/indexes`, or that folder's mirror of the table's place
under `<data root>/dbf`) is maintained at commit for every tag and saved
before the decision row. An unopenable bound CNX refuses the write `HY000`. A
bound `.cdx` (LMDB) refuses the write `0A000` in the nolmdb flavor. A commit decided but
not fully applied, and any recovery replay that writes rows, marks each bound
CNX dirty; every opener rebuilds a dirty CNX. Probes `index.*`.

**LMDB indexes (WM-14, lmdb flavor only).** The lmdb flavor writes a table
with a bound `.cdx`: it opens the LMDB env the CLI built (`<data root>/lmdb`,
the engine's LMDB path slot) and maintains every tag inside the commit, in
one LMDB transaction. A missing or unopenable env refuses the write `HY000`
and changes no file; the message names `BUILDLMDB`. A recovery replay that
writes rows, and a decided commit not fully applied, mark the container
needs-rebuild (`NEEDS_REBUILD=1` in its `.meta`); while marked, the driver
refuses writes `HY000` and the CLI refuses the index at `SET ORDER`, until
`BUILDLMDB` rebuilds it and clears the mark. On a network share a table with
a bound `.cdx` stays readable and refuses writes `0A000` in both flavors:
LMDB is not used over SMB. Numeric fields key in numeric order
(`xindex/lmdb_key.hpp`, from 0.3.1). Since 0.3.5 (AIF-186, owner 2026-12-09)
keys are KEY_FORMAT 3: the record-number suffix is big-endian, so equal keys
walk in record order, and the `.meta` carries `KEY_FORMAT=3` and `LMDB_HOST`
(`le64`/`be64`). A container with a built tag in an older key format, or
stamped by another host byte order, is refused `HY000` until `BUILDLMDB`.
Probes `lmdb.*`; test `dottalkpp_lmdb_key_format_test`.

**Version and flavors (owner 2026-12-05).** `bindings/odbc/CMakeLists.txt`
holds the driver version (`X64BASE_ODBC_VERSION`, first set to 0.2.0) and its
flavor (`X64BASE_ODBC_FLAVOR`), and nothing else does: a generated header feeds
`SQL_DRIVER_VER` and `SQL_DBMS_VER` (`00.03.0000 nolmdb` or `00.03.0000 lmdb`, the ODBC form plus the
flavor) and a generated resource feeds the DLL's file version. Two flavors are
permanent, built from the same source: `nolmdb` (this clause's OW7 build, no
LMDB linked or imported) and `lmdb` (WM-14: LMDB linked in statically, DLL `x64base_odbc_lmdb.dll`, so the two install side by side under different driver names). A driver release is tagged
`odbc-v<version>-<flavor>`, never `v*`, which would trigger the product
release workflow. Notes: `bindings/odbc/RELEASE_NOTES.md`. Since 0.3.8 the same
source also builds for unixODBC on 64-bit Linux as `libx64base_odbc.so` /
`libx64base_odbc_lmdb.so` (presets `odbc-linux`, `odbc-linux-lmdb`; export list
generated from driver.def); see `docs/maintenance/X64BASE_ODBC_LINUX_PDLC_V1.md`.

**SQL core (0.3.5, 2026-12-11).** The driver compiles the CLI's SQLSEL core
(`cmake/X64baseSqlselCore.cmake`), so each driver build carries the SQLSEL of
its commit; the SQLSEL usage contract in `src/cli/cmd_sql_select.cpp` is the
statement-language contract for both. 0.3.5 carried the join, scan and ORDER BY
work through 018476afd: same rows, faster, except that ORDER BY now compares by
declared type (a numeric-looking C column sorts as text).

**Recovery (s10).** A commit of one table decides by its own journal's `C`
marker, as plain COMMIT does: one-phase, with no GROUPS or GROUPMEM row (owner
ruling 2026-12-15, 42b77f34a). A commit spanning two or more tables decides by
a row in `GROUPS.dbf` under the
nearest `sys` at or above DATABASE holding an engine SYS table, else
`DATABASE/sys`. A read-write connection replays a decided, unapplied journal
before its first use of the table; a read-only connection refuses that table
`HY000` and writes nothing. CLI recovery asks its SYS slot and then the
table's own catalog by the same rule. Probes `journal.*`, `crash.*`.

**Test-only fault points.** `src/cli/table_commit_core.cpp` carries crash
points (`prepare`, `decision`, `apply-1`, `fail-index-save`, chosen by
`X64BASE_ODBC_TEST_CRASH_AT`) compiled only with `X64BASE_TEST_CRASH_HOOKS`,
which only the inspection harness build (`X64BASE_ODBC_TEST_HOOKS=ON`)
defines. The shipped driver, `build/odbc-check` and the CLI contain none.

**Not provided.** Positioned updates, parameter arrays, DDL, `INSERT ...
SELECT`, generated keys, binary memo writes from SQL text, non-ASCII characters in the SQL
text itself (`HYC00`; send them as an `SQL_C_WCHAR` parameter, see Formats and
values), writes to
LMDB-indexed or foreign-format tables, a busy-wait timeout, an installer.

**Open.** A CLI group commit on a table outside the CLI's data root records
its decision in the CLI's SYS, which a driver over that table does not read
(WM-9). T fields are writable but not readable over ODBC. D1's blank-as-NULL
write mirror is not implemented.

Proof: `labtalk/proofs/runs/2026120{4,5}_aif177_wm*`; latest full gate
`20261205_aif177_wm9/` (journal 121/121, SQLSEL 18, curated 0 failed, CTest
51/51, driver 5/5, inspection 160 PASS) plus WM-13's four `write.*`
measurements.
