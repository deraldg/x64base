---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261203-051
  recorded_at_utc: 2026-12-03T22:45:00Z
  run_id: CLAUDE-20261203-ODBC-INSPECT
  authored_by: member.ai.claude
  planned_by: member.derald
  agent:
    provider: Anthropic
    product: Claude Code
    model: not_exposed
    access_mode: local_write
  session:
    id: CLAUDE-20261203-ODBC-INSPECT
    chat_reference: not_exposed
  project:
    id: project.x64base.odbc
    root: D:/code/ccode
  git:
    branch: development
    baseline_commit: bd2b42d67
  authorization:
    requested_by: maintainer
    scope: Demonstrate the ODBC driver; make it inspectable and a repeatable inspection harness of Claude's and Codex's ODBC work; document it; housekeeping and good-neighbor closeout. Do not edit or commit Codex's working-tree files. No commit, no push.
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_ODBC_INSPECTION_HARNESS_2026-12-03.md
    kind: session_closeout
---

# ODBC inspection harness (AIF-177) -- session closeout

Owner member.derald; driver steward member.ai.codex; harness author
member.ai.claude. Uncommitted candidate, review-needed. Platform for every
measurement below: Windows 11 x64 host (Grimwood), MSVC 2022, PowerShell 7 64-bit.

The `report_id` suffix `051` was chosen away from the low numbers because a
concurrent Codex ODBC-009 closeout on the same date is expected to take `001`.

## Ordered delivery (Derald's requests, 2026-12-03 PT)

1. "can you demonstrate what the driver can do as of now?" -- built the working
   tree (committed ODBC-008 plus Codex's uncommitted ODBC-009) into a scratch
   build dir and ran a query demo through the Windows Driver Manager with a
   process-local registration. Findings are carried into the harness baseline below.
2. "can you make it inspectable by me" / "a repeatable inspection harness of
   your and codex's work" / "it could become a future regression testing" --
   `tools/odbc_inspect/`, described in its README.
3. "document it and do housekeeping and good neighbor" -- this file, hand-off
   sections 12.4-12.5, the search-map pointer, cleanup, run record.

## What was built

| File | Role |
|---|---|
| `tools/odbc_inspect/Invoke-OdbcInspection.ps1` | build, bindings/odbc ctest, source fingerprint, fixtures, verdicts, dated report, previous-report comparison, exit code |
| `tools/odbc_inspect/OdbcProbeRunner.ps1` | child process: process-local driver registration (volatile HKCU key + RegOverridePredefKey), runs probes, raw JSON |
| `tools/odbc_inspect/OdbcProbe.cs` | raw ODBC 3 client over odbc32.dll |
| `tools/odbc_inspect/probes.psd1` | 40-probe matrix; each states CORRECT ODBC behaviour; known gaps marked |
| `tools/odbc_inspect/fixture_gen.cpp` | fixture tables written through the engine |
| `tools/odbc_inspect/CMakeLists.txt` | separate project; `add_subdirectory(bindings/odbc)` unchanged; ctest `odbc_inspection_matrix` |
| `tools/odbc_inspect/reports/ODBC_INSPECTION_20261203-142130.{md,json}` | baseline report |

## Measured

- Baseline run `20261203-142130`: gate PASS, 34 PASS, 9 KNOWN-GAP, 0 FAIL,
  0 SKIP; bindings/odbc ctest 3/3; fixture bytes unchanged; scratch registry
  key removed.
- `ctest --test-dir build-odbc-inspect -C Release -R odbc_inspection_matrix`:
  passed (run twice, 2026-12-03 ~14:2x PT).
- The comparison path was exercised on trial runs (verdict changes printed per
  probe and listed in the report); the trial reports were deleted.
- Known gaps at the baseline are tabled in
  `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md` section 12.5.
- Fixture trap found on the way: a column named `COUNT` is parsed by SQLsel as
  the aggregate (`42000: aggregate 'COUNT' must use COUNT(<column>)`). The
  fixture uses `QTY`. Not filed as a driver defect.

## Good Neighbor

WHAT_CHANGED: new directory `tools/odbc_inspect/` (7 files plus the baseline
report pair); `docs/maintenance/X64BASE_ODBC_SQLSEL_SEAM_HANDOFF_V1.md`
(added 12.4, 12.5 and an UPDATE paragraph; the file was clean before);
`labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md` (three lines under the ODBC
pointer; the file was clean before); this closeout; run record
`labtalk/registries/runs.d/CLAUDE-20261203-ODBC-INSPECT.yaml`.
WHOSE_AREA: AIF-177 (steward member.ai.codex). The harness builds and reads
`bindings/odbc`; it never writes there.
LEFT ALONE: Codex's uncommitted ODBC-009 files (`bindings/odbc/include/session.hpp`,
`bindings/odbc/src/{driver.cpp,driver.def,session.cpp}`,
`bindings/odbc/tests/{connection_test.cpp,fixture.hpp}`) and every other
modified file in the tree. Not edited, not staged. Also not edited, although a
registration would normally touch them, because each already carries other
sessions' uncommitted hunks: `docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md`,
`labtalk/registries/projects.yaml`, `coordination/OPEN_ITEMS.md`,
`docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md`, `bindings/odbc/README.md`.
The steward may add `tools/odbc_inspect/README.md` to the AIF-177 intake row
and the project's `docs:` list when committing ODBC-009.
SIGNAL: quip `CLAUDE-20261203-ODBC-INSPECT -> CODEX-20261203-ODBC-009`
(2026-12-03 ~14:40 PT) naming the harness, that bindings/odbc was untouched,
and hand-off 12.4/12.5.
ACTION FOR THE STEWARD: run the harness after each ODBC-0xx step and commit its
report with the step; delete a probe's `Known = 'gap'` line when it reports
GAP-CLOSED.
AUTHORIZATION: Derald, project thread, 2026-12-03 (requests quoted above).
VERIFY: `ctest --test-dir build-odbc-inspect -C Release -R odbc_inspection_matrix`.
UNDO: delete `tools/odbc_inspect/`, this file and the run record; revert the
two doc hunks.

## Residue

- Kept, gitignored: `build-odbc-inspect/` (the harness's build; incremental
  runs and the ctest need it) including `inspection-work/run-20261203-142130/`
  (the baseline's fixtures, raw JSON and logs, cited by the report).
- Deleted: `build-odbc-demo/` (44.6 MB, the first demo's build), the demo
  scratch folder, two `%TEMP%` trial folders, three trial run folders and
  `build-odbc-inspect/ctest-work/`.
- Registry: the empty parents `HKCU\Software\x64base\ODBCDemo` and
  `...\ODBCInspection` were removed; the runner now removes its empty parent
  itself. `HKCU\Software\x64base\ODBCConnectionTests` is Codex's harness's
  documented leftover and was left alone.
- Copies of the demo transcript and scripts were posted to the project thread
  library; they are not in the tree.

## State a next session needs

- Nothing is committed. Derald has the commit commands for this session's
  files only.
- The baseline describes an UNCOMMITTED ODBC-009 tree (fingerprinted in the
  report). When ODBC-009 is committed, re-run the harness so the next report
  has a committed source to compare against.
- Identity: this session signs as `member.ai.claude`, matching the earlier
  Claude Code updates in the ODBC hand-off. That id does not appear in any
  `labtalk/registries/*.yaml` (only `member.ai.claude.cowork` does);
  `validate_registries.py` passed regardless (0 missing). If members are later
  gated, register it or re-sign this run record.
- Default `pwsh` on Grimwood is 32-bit and cannot load the x64 driver (IM003,
  system error 193). The harness relaunches itself; hand-run clients must use
  `C:\Program Files\PowerShell\7\pwsh.exe`.
