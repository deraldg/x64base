---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261222-098
  recorded_at_utc: 2026-12-22T17:05:00Z
  run_id: CLAUDE-20261222-LABTALK-CAMPUS-4-7
  authored_by: member.ai.claude.chan_01E54hBVYg3FnjySv4ty66vo
  planned_by: member.derald
  agent:
    provider: Anthropic
    product: Claude Code
    model: not_exposed
    access_mode: local_write
  session:
    id: not_exposed
    chat_reference: LabTalk project thread, campus steps 4-7
  project:
    id: project.labtalk.campus
    root: D:/code/ccode/labtalk
  git:
    branch: claude/project-thread-pik3p3
    baseline_commit: ebd1c8eb0
  authorization:
    requested_by: maintainer
    scope: Laboratory Campus steps 4 to 7 of OI-098 (Derald "yes", 2026-12-22 PT)
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_LABTALK_CAMPUS_STEPS_4_7_2026-12-22.md
    kind: session_closeout
---

# Session closeout -- LabTalk campus steps 4 to 7 (2026-12-22)

Host: Grimwood, Windows. Build: Release `f8d4c8bf`, built 2026-12-22 08:43 PT.
No rebuild was needed: the sync to `ebd1c8eb0` brought no engine source.
Stage: development, by pull request. Nothing was published.

## What each step produced

| Step | Result | Proof state |
|---|---|---|
| 4 Runtime Lab | The Database Literacy lab reads the house college tables, with HELP and CMDHELP readback; the lesson's expected observations come from the run | `runtime_observed` (`proof.lab.database_literacy_starter.house_run`) |
| 5 Interface Lab | New `lab.interface.workbench_starter`, one exercise: the same table in the workbench and at the prompt | `runtime_observed` (`proof.lab.interface.workbench_starter.first_run`); a script typed the commands, no learner has done it |
| 6 Academic Start Here | `labtalk/docs/ACADEMIC_START_HERE_V0.md`: each site claim with its tree source, or none | Draft, owner approval needed. The site was not edited |
| 7 History Lab | `labtalk/reports/history/HIST_FIRST_WAVE_REVIEW_SHEET_V1.md`: 25 questions | Waiting for owner answers. No case status changed, no lab document written |

The portal item for step 4 now checks six fixed answers and fails the run when
one is missing.

## Checks

- House college: feed verified; 41 of 41 checks pass on this build.
- Read-only: every file under the house `dbf/`, `indexes/` and `lmdb/` was
  hashed before and after the portal run and after the first workbench runs.
  Only `lock.mdb` for STUDENTS and TEACHERS changed. That is LMDB's reader file.
- Campus, house schema and portal tests: 21 files, 20 pass.
  `test_runtime_paths.py` fails on the removed `portal.cascade_erp` section, as
  OI-098 already recorded.
- `registry_fragments.py check`: OK (51, 111, 20 records).
- `validate_registries.py`: 3 missing and 21 untracked citations. Five of the
  untracked ones are files in this change; the rest were there before.
- Not run: the portal `--audit-write`, Linux or WSL, the engine regression suite
  (no engine source changed).

## Found on the way

- `CMDHELP HELP` prints the usage of CMDHELP, not a HELP entry. In OI-098.
- The HELP /ED text uses `SET ORDER TO TAG LNAME`; the house STUDENTS table has
  no such tag. The lab says so.
- The DOCX sources of the HIST cases are saved AI chats, so they cannot confirm
  a fact by themselves. They are untracked and stay so; nothing private from
  them is in the review sheet.
- The research agenda on the site has no source in the tree.

## Not mine, left alone

Modified before this session and untouched: three command-reference pages under
`docs/manuals/developer/manualgen/published/`, and `SYSACCANCH.dbf`,
`SYSACCOMP.dbf`, `SYSACCOMP.dtx`, `SYSMODEL.dbf` under
`dottalkpp/data/metadata/`. Many untracked files were also left alone.

## Residue

- `%TEMP%\ccode_sync_20261222T085109`: Sync-Development's backup of one
  transcript identical to the committed one.
- The lane worktree under `D:\code\ccode.worktrees\`, removed by
  `Sync-Development.ps1 -RemoveLane` after the merge.
- The house `proofs/check_transcript.txt` was rewritten by the check (derived,
  not tracked).
- No accounts, grants, environment variables or test tables were created.

## Next

OI-098 lists what is left. The labs need the house tables, which are not
committed: on a clean clone, build them first or the run fails its check.
