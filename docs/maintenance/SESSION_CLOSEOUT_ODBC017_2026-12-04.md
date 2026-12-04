---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261204-017
  recorded_at_utc: 2026-12-04T19:21:40Z
  run_id: CODEX-20261204-ODBC-017
  authored_by: member.ai.codex
  planned_by: member.derald
  agent:
    provider: OpenAI
    product: Codex
    model: not_exposed
    access_mode: local_write
  session:
    id: not_exposed
    chat_reference: not_exposed
  project:
    id: project.x64base.odbc
    root: D:/code/ccode
  git:
    branch: development
    baseline_commit: f2e809b36b324038c2a6b0831f2c708d0978ecfd
  authorization:
    requested_by: maintainer
    scope: Resume D7 memo work; inspect own diff first; real memo fixtures; close two known gaps; run 18 SQLSEL specs, full CTest and inspection; local own-hunk commit and BBS handoff; no push
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_ODBC017_2026-12-04.md
    kind: session_closeout
---

# ODBC-017 D7 text memo reads

At resume, Git status and the scoped diff showed no uncommitted D7 source work.
ODBC-016 was committed, followed by two owner release commits. The extensive
unrelated work was left alone. Tier 0 was stale (recorded 848957c4a versus
HEAD f2e809b36); current Git, section 10 D7 and the owner request governed.

## Behavior

The connection resolves M(8) object IDs and M(16) tokens using the canonical
x64 slot predicate and the existing MemoStore read-only API. Sidecars must
canonicalize under the data root. Handles are connection-owned and released
after each statement, avoiding a stale object index on subsequent statements.
The SQL table-open gate permits memo-bearing tables; direct projections decode
only their selected fields, and predicate plans retain their existing AST
field pruning. ORDER BY passes through the caller-owned decoder as well.

Metadata stays SQL_LONGVARCHAR. Narrow reads preserve UTF-8 bytes and trailing
spaces; wide reads convert UTF-8 strictly to UTF-16. Chunk indicators count
remaining bytes in the target encoding. Partial reads return 01004, the final
read succeeds and the next returns NO_DATA. Stored NULL differs from empty
text. The SQLSEL result remains materialized; this is not bounded-memory DTX
streaming. Native CLI memo behavior and native cursor API scope are unchanged.

Fixtures now create real DTX objects and verify their text before storing the
in-row link. An empty M(8) fixture explicitly stores zero instead of leaving
the append buffer's space-filled bytes as a nonzero object ID. Tests cover
M(16), two roots, missing/corrupt sidecars without creation or repair, memo
predicates, JOIN, text ordering rather than ID ordering, Unicode/supplementary
characters, UTF-8 narrow reads, NULL/empty, read-only filesystem attributes,
and unchanged DBF/DTX bytes. No memo backend format changes were made.

## Verification

Inspection reports under tools/odbc_inspect/reports retain the sequence:
111452 failed (result-type gate and blank fixture link); 111602 closed both
original gaps; 111716 and 111835 record subsequent regression additions;
111935 is final: 82 PASS, 0 KNOWN-GAP, 0 FAIL, 0 SKIP, ODBC CTest 3/3.
The initial build failed on an unsigned initializer narrowing in the new
fixture helper; corrected before the first executable test run.

Rebuilt the full Release tree. All 18 expected SQLSEL spec names passed with
exact set comparison. Full CTest passed 45/45; output is in the proof folder.
Proof folder: labtalk/proofs/runs/20261204_aif177_odbc017/.
CTest/build validation used process-local GIT_CONFIG_COUNT=0, avoiding inherited
empty credential-helper environment entries dropped by child processes.
No persistent Git configuration was changed.

## Remaining D7 scope

The two original text-memo gaps are closed, not the entire D7 type family.
Binary-flagged M and General remain explicitly unsupported. Their
SQL_LONGVARBINARY / SQL_C_BINARY mapping needs its own payload reader and proof.
JOIN/expression source materialization still consumes fields beyond the final
select list; unselected invalid or unsupported payloads there need dependency
pruning. No claim that these broader cases are proven by the two original
probes. The ODBC-016 empty-result qualified-AS finding also remains separate.

## Ownership / handoff

WHAT_CHANGED: ODBC session/driver/tests; SQLSEL decoder boundary and sort key;
inspection fixtures/probes/chunk checker; source contract, handoff, reports.
WHOSE_AREA: AIF-177 Codex; owner member.derald. No identity/BBS source edits.
AUTHORIZATION: explicit owner resume, validation, local commit and BBS handoff.
VERIFY: inspection -Label ODBC-017; exact 18 REGRESSION RUN commands;
cmake --build build --config Release; ctest --test-dir build -C Release.
UNDO: revert only this scoped commit, preserving concurrent work.
RESIDUE: ignored build-odbc-spike logs and inspection-work fixtures. Initial
failed native fixtures remain under the user TEMP directory (identifiers in
the failed inspection report). No deletion of other sessions' files.

The pre-edit shared-tree path inventory is retained as shared-tree-residue.txt.
It records unrelated manual/HELP, BBS, Portal, build configuration and data
work that was not staged. Runtime tests may leave generated sandbox artifacts.
Evidence is from this shared worktree; it is not a clean-clone certification.
Another session staged .gitignore, messaging docs and the messaging manifest
builder during validation. The ODBC commit uses explicit paths and leaves that
staged package intact.
No staging/website edits or push. BBS handoff follows the verified local commit.
