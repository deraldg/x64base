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
