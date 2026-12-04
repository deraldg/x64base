---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261204-016
  recorded_at_utc: 2026-12-04T16:15:23Z
  run_id: CODEX-20261204-ODBC-016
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
    baseline_commit: 49b9c74565648d98af4cfff049ab8e3bd3985fd0
  authorization:
    requested_by: maintainer
    scope: Fix column labels preserving AS and internal resolution; run inspection, 18 SQLSEL specs and full CTest; commit own hunks locally; no push
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_ODBC016_2026-12-04.md
    kind: session_closeout
---

# ODBC-016 result-column labels

The driver presents alias.field as field through SQLDescribeColW and
SQLColAttributeW NAME/LABEL. Only the exact shape of two simple identifiers
is shortened; AS identifiers and expressions retain their labels. The SQLSEL
result is never mutated. The current parser rejects dotted AS identifiers;
quoted-identifier support will require revisiting this presentation rule.

Driver Manager tests cover qualified single-table reads, self-joins, duplicate
labels, explicit AS, empty results, expressions containing dots, and metadata
lengths in characters versus bytes. A standalone test asserts that qualified
names and qualified WHERE/ORDER BY resolution remain intact. Two .NET harness
probes check client names and AS labels with an ordered Columns expectation.

## Verification

- Inspection 20261204-081156: 78 PASS, 2 KNOWN-GAP, 0 FAIL, 0 SKIP; binding
  CTest 3/3. Memo probes type.memo and type.memo-not-selected remain open.
- Rebuilt CLI; all 18 expected SQLSEL spec names passed, exact membership
  compared with the requested set. Capture: sqlsel-18.txt in the proof folder.
- Full CTest: 45/45 passed; capture: full-ctest.txt in the proof folder.
- Proof folder: labtalk/proofs/runs/20261204_aif177_odbc016/.
- Report pairs under tools/odbc_inspect/reports: 20261204-080422 is the
  ODBC-015 catch-up baseline; 081021 retains the initial failed test case;
  081156 is the final green gate. Fixture bytes and registry cleanup passed.
- CTest used process-local GIT_CONFIG_COUNT=0 to avoid inherited empty Git
  credential-helper environment entries being dropped by child processes.
  No persistent Git configuration change was made.

The initial test exposed a separate SQLSEL limitation:
SELECT r.ID AS ITEM_ID FROM rows r WHERE r.ID=0 reports that r.ID was not found
in the aggregate source, before metadata access. The empty-AS test uses a
supported unqualified projection; qualified labels on empty joins and AS
labels on nonempty joins are independently tested. No engine fix is claimed.

## Ownership and handoff

WHAT_CHANGED: three bindings/odbc source/test files, harness expectations and
two probes, handoff section 12.11, this closeout, run/proof fragments and logs.
WHOSE_AREA: AIF-177 Codex, owner member.derald. BBS handoff 36 ACK was reply 39.
AUTHORIZATION: explicit owner request for this fix, tests and local commit.
VERIFY: Invoke-OdbcInspection.ps1 -Label ODBC-016; REGRESSION RUN for each
SQLSEL spec; ctest --test-dir build -C Release --output-on-failure.
UNDO: revert this scoped commit while preserving concurrent work.
RESIDUE: ignored build-odbc-spike logs, inspection-work directories, and two
failed-test temp fixtures x64odbc-dm-248710041625000 and
x64odbc-dm-248745800941900; no cleanup of other sessions' files attempted.

Unrelated dirty-tree paths are captured in shared-tree-residue.txt. They belong
to concurrent or prior work, including manuals/HELP, Portal registries, BBS,
identity and build configuration. They were neither edited nor staged by this
fix. Runtime tests can leave generated sandbox artifacts; those are not staged.
Tier 0 was stale at entry (recorded 396d8e92c versus HEAD 49b9c7456); current
Git and the owner request governed the work. No staging or website changes,
no push, and no fresh Excel certification claim. D7 memo work remains open.
