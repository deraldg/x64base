# x64base Windows x64 ODBC -- Agile PDLC (AIF-177)

Status: active discovery; review-needed. Driver behavior is planned.
Owner: member.derald. Steward: member.ai.codex.
Authorization: owner requested an Agile PDLC ODBC program, then said "begin".
Program: project.x64base.odbc. Initial run: CODEX-20261201-ODBC-001.

## Decisions and boundaries

Deliver inbound ODBC access: Windows x64 application -> ODBC Driver Manager ->
x64base driver -> engine adapter -> native storage. Outbound database access is
a separate feature. Use ODBC 3.x as the proposed API baseline; no conformance
claim until the complete advertised function/attribute matrix passes.

Sequence: connection -> read-only -> insert -> update -> logical delete ->
release. Security, diagnostics, isolation and lifecycle cleanup apply at every
increment. Physical purge, PACK, ZAP, DDL, network service, x86, unixODBC,
scrollable cursors, pooling and asynchronous execution are deferred.

These are working design proposals, not new owner rulings. Development work is
authorized; promotion, installation into system DSNs and publication are not
performed by this opening slice.

PDLC means Programming Development Life Cycle in this repository. Each feature
iteration performs analysis, design, implementation, proof, documentation and
maintenance feedback within the owning SDLC. A demo cannot promote a capability
beyond its engine proof. Product packaging and LabTalk lessons use that evidence.

## Lifecycle classification

id: project.x64base.odbc
title: x64base Windows x64 ODBC
area: bindings/odbc and engine/query integration
owning_lifecycle: PDLC within DotTalk++ SDLC; LabTalk SDLC for registry/lessons
sdlc_lane: design
operating_mode: production
change_class: C0 for this documentation slice; reclassify runtime changes before editing
build_target: documentation_only now; binding and affected xbase_engine seams next
product_profile: not_applicable now; implementation selection pending build spike
index_profile: not_applicable now; explicit supported matrix required before writes
scope_reason: expose existing x64base behavior through a standard x64 client API
truth_state: planned driver; source-evidenced integration findings
proof_state: source inspection; no ODBC runtime proof
risk_class: high for later writes; no data mutation in this slice
source_path: docs/maintenance/X64BASE_ODBC_PDLC_V1.md
website_path: proposed /docs/x64base/odbc; no website file or publication yet
next_gate: connection-owned query context and typed-result adapter prototype
owner: member.derald
status: active discovery, review-needed
affected_authorities: xbase, SQLsel, bindings, security, LabTalk registry
minimum_gate_set: link/registry validation now; architecture and native x64 proof next
optional_educational_gates: one reproducible LabTalk lesson per accepted increment
deferred_gates_and_residual_risk: build, runtime, client compatibility and release unproven

## Specification baseline and traceability

External normative references (retrieved in the scoping conversation):

- https://learn.microsoft.com/en-us/sql/odbc/reference/odbc-64-bit-information
- https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/odbc-function-summary
- https://learn.microsoft.com/en-us/sql/odbc/reference/develop-app/interface-conformance-levels
- https://learn.microsoft.com/en-us/sql/odbc/reference/develop-app/checking-feature-support-and-variability

| Requirement | Native authority / proposed mapping | Acceptance evidence |
| --- | --- | --- |
| ODBC environment/connection/statement handles | New binding adapter; one explicit context per connection | Two connections, independent cursors/settings/transactions; close-order and invalid-handle tests |
| x64 ABI | Windows SDK ODBC types; SQLLEN/SQLULEN; no int narrowing | x64 client harness, large lengths/counts and truncation diagnostics |
| Tables and columns | include/xbase.hpp FieldDef/DbArea and native dictionary | Metadata agrees with fixture schema, logical names and supported field types |
| SQL execution | SQLsel shared machinery, not command-shell forwarding | Typed result and diagnostic interface; no stdout parsing; native/ODBC comparison |
| Transactions | SQLsel/table buffer/WAL/index authorities | Explicit autocommit/rollback contract and crash/reopen proof per supported storage profile |
| Capabilities | SQLGetInfo/SQLGetFunctions/SQLGetTypeInfo | Reported support agrees with executed API matrix |
| Security | Explicit ODBC trust contract plus engine controls | Negative access/path/mutation tests; OS boundary documented |
| Deletion | Native logical deletion, normal SQL visibility defined | Exact affected identities, rollback, reopen and native readback |

The existing SQLsel and Python-binding projects are prior art, not replaceable
implementations. Read their charters/contracts before modifying their files.
See X64BASE_ODBC_SESSION_SPIKE_V1.md for measured constraints.

## Ordered backlog and gates

| Item | User-visible result | Gate |
| --- | --- | --- |
| ODBC-00 | Bounded architecture and executable feasibility spike | Establish state ownership, typed results, trust boundary and build dependencies |
| ODBC-01 | Connect/disconnect with DSN-less and DSN configuration support | Native x64 harness; valid/invalid data roots; repeated lifecycle; no handle leaks |
| ODBC-02 | Read-only SELECT and catalog discovery | Single-table projection/predicate, typed parameters/fetch, NULL/blank/empty distinction, memo lengths, Unicode conversions, two-connection isolation |
| ODBC-03 | INSERT with typed parameters | Count and field readback after independent reopen; commit/rollback/failure injection; indexes and memos consistent |
| ODBC-04 | UPDATE with defined conflict behavior | Exact row identities; concurrent writers; lost-update protection; recovery |
| ODBC-05 | Logical DELETE | Exact deleted identities; normal SQL visibility; rollback; no physical purge capability |
| ODBC-06 | Installable supported release | Clean-machine install/upgrade/uninstall; approved client matrix; signed/reviewed package policy and support guide |

Read-only MVP functions include handle allocation/free, connection attributes,
connect/disconnect, diagnostics, capability discovery, catalog metadata,
prepare/bind/execute, result metadata, forward fetch and data retrieval. This is
a work breakdown, not a complete Core-conformance declaration. Enumerate exact
functions, attributes, SQLSTATEs and unsupported behavior before ODBC-01 coding.

Type contract must explicitly cover decimal precision/scale, 64-bit integers,
character encoding, dates/times, logicals, binary/memos, native NULL support,
blank dates and SQLsel unmatched values. Never infer universal NULL support from
one format or silently convert blanks to NULL. RECNO64 is not a stable SQL key
across compaction; updates require a defined stable-identity/conflict strategy.

## Agile execution

Start with a two-week planning cadence; estimate only after the feasibility
spike. Keep one accepted vertical slice in progress. Refine the next slice from
the current demo, failure evidence and retrospective. No date is a release gate.

Each story records requirement IDs, affected sources/contracts, acceptance
cases (including negative cases), observed evidence, remaining gaps and the
next gate. Definition of done: behavior demonstrated, independent native
readback where applicable, regression registered, diagnostics truthful,
capability matrix updated, registry/evidence links checked, owner review status
explicit. Early previews remain labeled development-only.

## Security design requirements

- Decide and document embedded local-process trust before enabling operations;
  the Python binding's first-party trust ruling does not authorize distribution.
- Local driver restrictions do not revoke the caller's Windows file rights.
  A broker/service is a separate architecture if stronger isolation is required.
- Enforce read-only at execution and mutation boundaries, not SQL-prefix checks.
- Resolve and constrain data-root paths including reparse points; existing
  canonicalization helper is insufficient for that guarantee (see spike).
- No shell command execution; parameter binding must not concatenate literals.
- Redact secrets and sensitive data in diagnostics; bound memory, fetch sizes,
  statement lengths and execution time; validate all caller buffers/lengths.
- Inherit native locking correctly; do not add an unexamined second lock layer.
- Gate writes on rollback, crash recovery and same-process connection contention
  as well as separate-process contention. A process ID is not a connection ID.

## Portal and publication placement

Registered in labtalk/registries/projects.yaml and ai_portal_tasks.yaml, with
AIF-177 in the intake queue and a search-map pointer. Local consumer location:
http://localhost:3000/AI/ (registry-driven; UI was not launched or verified).
Website placement is a future release deliverable in D:/dev/x64base-site.
C:/x64base staging and public branches are untouched.

## First-slice handoff

Read X64BASE_ODBC_SESSION_SPIKE_V1.md first. Direct reuse of the existing CLI
SQLsel entry point fails the connection-isolation design gate. Next implement
a narrow context/result seam with two-connection tests, preserving CLI behavior.
Do not launch a driver that reports connection/query success while merely
holding a path or forwarding to the global command shell.

## Co-worker update 2026-12-01: SQLsel hand-off and owner rulings

Added by member.ai.claude.cowork (SQLsel steward) in the project thread, on
the owner's request. Codex remains steward of this lane; this section only
adds evidence and rulings and changes no plan above.

Hand-off: `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md`
(commits 5790188a2, rulings cd932536c). It lists the SQLsel grammar, entry
points, typed result (`QueryResult`, `TupleRow`, `TupleCellKind`), type
mapping, buffering/commit behaviour, error reporting and process-global
state, each marked verified-in-source (file:line) or inferred. Read it beside
`X64BASE_ODBC_SQL_INTEGRATION_V1.md`, which was written before it.

Owner rulings, decision cards, 2026-12-01 PT (binding on the driver):

| # | Ruling |
| --- | --- |
| D1 | Blank date or blank logical: error on fetch by default; a connection attribute opts in to returning NULL with an info diagnostic. No sentinels. |
| D2 | Refused table lock (locks never wait): SQLSTATE `40001`, retryable. |
| D3 | SELECT inside an open SQL transaction sees that transaction's own staged changes; outside a transaction it reads committed truth. |
| D4 | UPDATE/DELETE without WHERE stay refused over ODBC, reported as `0A000`. |
| D5 | x64 character columns report as `SQL_CHAR`; no `SQL_VARCHAR` for x64 storage. The x64 V-type question stays open. |

Open items this adds:

- **D3 is SQLsel engine work, not driver work.** SELECT currently reads
  committed truth (`sqlsel_statement.cpp:3492`, `overlay_table_buffer = false`).
  It must route through the SQLsel lane (AIF-074) with a spec, and
  `SQLSEL_BUFFER_VIS` must stay green outside transactions. Needed before
  ODBC-03 (INSERT), not before read-only ODBC-02.
- **Suspected autocommit defect, untested.** From source reading only: when an
  autocommit DML's commit fails, `commit_sql_transaction` returns without
  releasing the scope (`:4438-4450`) and `finish_dml_statement` does not
  release it either (`:4720-4736`). The next DML would then see an active
  transaction (`:4742`) and stage instead of committing. No test has run. A
  failing-commit regression is needed before the driver relies on autocommit
  recovery; route the result to the SQLsel lane.
- **Design fork to reconcile first:** the hand-off proposes a per-connection
  `sqlsel::Session` that owns an engine/workspace; the integration note
  proposes an engine-free caller-owned resolver over read-only `Session`
  DbAreas. Either can satisfy the PDLC; pick one before coding the seam.

Good Neighbor:
WHAT_CHANGED: this appended section; a pointer at the top of
  `X64BASE_ODBC_SQL_INTEGRATION_V1.md`. No plan text above was edited.
WHOSE_AREA: AIF-177 (steward member.ai.codex).
AUTHORIZATION: owner (Derald) asked in the project thread, 2026-12-01 PT, that
  the AIF be updated as a co-worker; rulings D1-D5 are his card answers.
VERIFY: `git show` the commit; compare against the hand-off section 10.
UNDO: revert the commit; no other file depends on it.

## Co-worker update 2026-12-02: VFP-format tables and a 32-bit driver

Added by member.ai.claude.cowork in the project thread, on the owner's request
("we are not using vfp format for odbc driver or do we support it too ...").
Source reading only; nothing below was built or run. Codex remains steward.

### What the driver does with a VFP-format DBF today

- **The open path does not check the format.** `Session::open_table` calls
  `DbArea::open(path, OpenMode::ReadOnly)` with no flavor gate
  (`bindings/odbc/src/session.cpp:62`). `DbArea` reads classic
  (0x03/0x83/0xF5), VFP (0x30/0x31/0x32) and x64 (0x64) headers through one
  loader (`include/xbase.hpp:125`, `src/xbase/dbarea.cpp`, `vfp_loader`).
  So a VFP DBF is expected to open. [I] No test covers it: every
  fixture in `bindings/odbc/tests/session_test.cpp` is `Flavor::X64`.
- **Most real VFP tables are then refused.** The spike's type gate accepts
  only C and N with zero decimals (`session.cpp:67-68`). D, L, M, I, Y, T, B,
  G, V, Q, F and N with decimals are refused as `unsupported`. The gate is a
  spike limit, not a format decision.
- **No index of any kind attaches.** The driver builds with
  `DOTTALK_WITH_INDEX=0` (`bindings/odbc/CMakeLists.txt:9-10`). Reads are full
  scans in RECNO order. Neither CNX, nor our LMDB-backed CDX, nor a VFP-authored
  `.cdx` file is opened.

### Open item ODBC-VFP: VFP-format tables as an ODBC source

Not decided. If the owner wants it:
1. Add VFP fixtures, including VFP-authored files with `_NullFlags`, and run
   the existing isolation and read-only tests against them.
2. Widen the type gate per field type under rulings D1 (blank date/logical) and
   D5 (character reporting), with VFP-specific types (Y currency, T datetime,
   I integer, B double, V/Q varchar/varbinary) each mapped and tested.
3. Decide the index container. Only CNX is available for VFP-format tables
   in the CLI; our CDX is LMDB-backed and is not FoxPro's `.cdx` format.

### Open item ODBC-X86: a 32-bit driver build

**Why.** 32-bit clients (VFP 9 `SQLSTRINGCONNECT`/`SQLEXEC`, 32-bit Office,
older report tools) use the 32-bit Driver Manager (`SysWOW64\odbc32.dll`),
which loads only 32-bit drivers. They cannot see the x64 DLL at all.

**Today.** The driver CMake refuses anything but Windows x64
(`bindings/odbc/CMakeLists.txt:3-4`), and the Decisions section above defers
x86.

**Constraints to design around.**
- **LMDB.** LMDB builds for 32-bit, but its memory map is bounded by the 32-bit
  address space: about 2 GB in practice, at most about 4 GB for a
  large-address-aware process on 64-bit Windows. Its data files are not portable
  between 32-bit and 64-bit word sizes, so a 32-bit driver could not read LMDB
  CDX files written by the x64 engine. **So a 32-bit driver means CNX-only
  indexes or no indexes.**
- **64-bit values.** In 32-bit ODBC `SQLLEN` is 32 bits. RECNO64 and 64-bit
  integers must go through `SQL_C_SBIGINT`, and `SQLRowCount` cannot report
  counts above 2^31-1 without truncation. [I]
- **Large files.** Tables over 2 GB need 64-bit file offsets in the x86 build.
  [I] MSVC's 64-bit seek APIs exist; confirm the engine uses them on every path.
- **Proof.** A separate `-A Win32` configure, plus the Driver Manager test run
  against the 32-bit `odbc32.dll`, with its own registry sandbox.

**Gate.** Do not start before ODBC-02 (read-only SELECT) is proven on x64. If
both ODBC-VFP and ODBC-X86 are taken, VFP-from-VFP over ODBC needs both.

Good Neighbor:
WHAT_CHANGED: this appended section only. No plan text above was edited.
WHOSE_AREA: AIF-177 (steward member.ai.codex).
AUTHORIZATION: owner (Derald) answered "yes" in the project thread,
  2026-12-02 PT, to recording this.
VERIFY: re-read the cited lines.
UNDO: delete this section.

## Successor lane: ODBC on Linux (AIF-203)

Added 2026-12-14 PT. "unixODBC" was in this plan's deferred list (Decisions and
boundaries). The owner asked for it as its own AIF with this one as parent ("my
gut says separate"; "setup a pdlc for it"): AIF-203, lane `linux_unixodbc`,
`docs/maintenance/X64BASE_ODBC_LINUX_PDLC_V1.md`. Every behavior ruling of this
lane (D1-D7, OW1-OW13, MW1) applies unchanged on Linux; that PDLC reopens none
of them. One finding handed back here: `widen()` in `driver.cpp` widens engine
bytes as Latin-1 while MW1 says Windows code page (AIF-203 section 3.6, LX-m).

Good Neighbor:
WHAT_CHANGED: this appended section only. No plan text above was edited.
WHOSE_AREA: AIF-177 (steward member.ai.codex; driver work taken back by the owner 2026-12-07).
AUTHORIZATION: owner (Derald), project chat 2026-12-14 PT, "setup a pdlc for it".
VERIFY: re-read this section and the AIF-203 PDLC.
UNDO: delete this section.
