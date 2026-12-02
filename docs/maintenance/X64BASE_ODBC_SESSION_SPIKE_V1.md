# ODBC session-boundary discovery spike (AIF-177)

Status: native session slice runtime-observed; SQL/session integration remains open.

## Continuation: native executable slice, 2026-12-01

Latest continuation CODEX-20261201-ODBC-003: native disk read-only open is now
implemented and tested; the adapter selects it. CTest 1/1 passed (0.58 seconds).
The Windows read-only attribute blocks the writable control while the adapter
reads exact rows. Append/delete/record/field/metadata mutations and write-lock
acquisition are refused; raw write attempts leave bytes unchanged after close.
Reader close preserves a sibling writer's table lock. Legacy writable reopen
works. Evidence: labtalk/proofs/runs/20261201_aif177_readonly/ctest.txt.
This supersedes the read/write-open limitation in the earlier continuation
below. RAM, memo/index-sidecar, full CLI/profile and SQL/ODBC coverage remain open.

Run CODEX-20261201-ODBC-002 added bindings/odbc, a standalone Windows x64
native adapter and CTest harness. MSVC Release built successfully; CTest passed
1/1. Evidence: labtalk/proofs/runs/20261201_aif177_native_session/ctest.txt and
sha256.txt; proof.x64base.odbc.native_session.

Two native contexts over distinct disposable X64 data roots returned exact,
interleaved typed rows, including values above 32-bit range. Cross-session and
closed cursors were rejected. Closing one connection left the other readable.
Invalid roots, traversal names, unsupported field types, blank numeric values,
repeated lifecycle and EOF behavior were tested; main DBF bytes stayed identical.

This is a partial executable spike: native C/integral-N fixture reads only,
without SQL or ODBC exports. The SQLsel context/result extraction remains open.
Native DbArea opens read/write, so this API's lack of mutation methods does not
prove OS-enforced read-only access. No same-file writer/transaction or hostile
path-race guarantee is claimed. Contract: X64BASE_ODBC_SPIKE_CONTRACT_V1.md
under docs/contracts. Reproduction: bindings/odbc/README.md.

The original discovery record below is retained as history; its statement that
nothing was compiled applies to CODEX-20261201-ODBC-001, not this continuation.

## Original discovery record
Run: CODEX-20261201-ODBC-001. Baseline: 43bda4973 (development).
Scope: current working-copy inspection, not runtime certification.

## Result

Directly wrapping SQLsel's CLI entry point cannot establish independent ODBC
connections. The API has no caller-owned context/result arguments, resolves a
global shell engine, keeps a static transaction state, and prints results and
errors to stdout. Serialization alone would prevent simultaneous calls but
would not separate transaction ownership across calls/connections.

This is a source-level feasibility result, not an observed concurrency failure.
The existing SQLsel implementation is valuable prior art; this finding does not
claim a defect in its supported CLI use.

## Reproducible evidence

| Source at inspection | Observed fact | Implication |
| --- | --- | --- |
| src/cli/sqlsel_statement.hpp:25-31 | Entry points accept statement text and return bool | Need structured status/result and connection context |
| src/cli/sqlsel_statement.cpp:69,266 | shell_engine() declaration and lookup | Resolve tables through a supplied engine/session |
| src/cli/sqlsel_statement.cpp:480-496 | Typed rows exist internally; renderer writes std::cout | Extract/reuse typed result transport, not rendered text |
| src/cli/sqlsel_statement.cpp:4126-4157 | SqlTransactionState and function-static instance | Move state ownership behind an explicit session before multi-connection DML |
| include/xbase.hpp:249,287 | DbArea and authoritative gotoRec64 | Native engine can supply table/64-bit navigation building blocks |
| src/xbase/CMakeLists.txt:11 | xbase STATIC target | Driver build should reuse engine libraries |
| bindings/pydottalk/CMakeLists.txt | Standalone binding builds native libraries without full CLI | Build-isolation precedent; not an ODBC implementation |
| docs/contracts/PYTHON_BINDING_TRUST_CONTRACT_V1.md | Trusted first-party process boundary with explicit distribution/network exclusions | ODBC needs its own explicit trust posture |
| include/xbase_security.hpp:178-186 | canonicalize rejects any '..' substring and returns original path | Does not establish canonical-root containment or reparse-point safety |

The last finding corrects the tempting inference from the security header's
description. No security source was changed. ODBC must not claim path confinement
on the strength of this helper. This evidence is routed to the engine/security
owner through this registered lane document.

Replay from any PowerShell location:

```powershell
Push-Location D:/code/ccode
try {
  rg -n 'shell_engine\(|sql_transaction_state|static SqlTransactionState|std::cout' src/cli/sqlsel_statement.cpp
  rg -n 'try_execute|transaction_active' src/cli/sqlsel_statement.hpp
  rg -n 'canonicalize|symlink|path.find' include/xbase_security.hpp
} finally { Pop-Location }
```

## Proposed executable spike contract

The future internal adapter must accept an explicit session, typed parameters,
statement text and result/diagnostic sink. A session owns catalog root, engine
access, policy, settings, transaction and its statements. Do not use thread-local
state as a substitute: ODBC connections can be used sequentially on one thread
or moved between threads subject to the driver's declared threading rules.

1. Establish two contexts A and B over disposable fixtures with different roots
   but identical table names and distinguishable values.
2. Interleave SELECT and cursor fetches; verify exact identities and values, not
   just equal row counts. Close A while B remains usable.
3. Verify failed opens, invalid handles and unsupported operations produce
   structured diagnostics without leaking state or writing live files.
4. Prove read-only rejection below syntax dispatch, including prepared execution.
5. Before writes: hold an uncommitted mutation in A and prove B cannot commit,
   roll back, read uncommitted values from or reuse A's transaction accidentally.
6. Test same-process locking separately from cross-process locking and document
   supported isolation. Exercise commit failure, rollback and independent reopen.
7. Keep CLI regressions green through an adapter that supplies its existing
   context and renders the structured output. Avoid a second SQL implementation.

Success requires an actual native x64 executable and captured assertions. None
was compiled or run in this opening slice; no ODBC DLL or DSN exists from it.

## Good Neighbor / ownership

WHAT_CHANGED: New ODBC discovery/charter and additive Portal registration.
WHOSE_AREA: AIF-177; SQLsel AIF-074 and engine/security are read-only dependencies.
AUTHORIZATION: Current owner ODBC program request followed by "begin".
VERIFY: Replay the source queries above; validate registry links to both documents.
UNDO: Remove only AIF-177 authored additions after owner review; retain the spent
  lane claim as allocation history. Do not reset shared files or other work.
RESIDUE: New documentation and registry entries; no fixtures, processes, grants,
  DSNs, engine data, generated manuals or public output.

Next gate: executable connection-context/result adapter spike. The scope is
ready for implementation, but multi-connection correctness is not yet proven.
