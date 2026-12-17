---
ai_report_audit:
  schema: ai-report-audit-v1
  report_id: AIPR-20261217-098
  recorded_at_utc: 2026-12-17T16:03:04Z
  run_id: CLAUDE-20261217-LABTALK-CAMPUS
  authored_by: member.ai.claude.chan_01E54hBVYg3FnjySv4ty66vo
  planned_by: member.derald
  agent:
    provider: Anthropic
    product: Claude Code
    model: not_exposed
    access_mode: local_write
  session:
    id: not_exposed
    chat_reference: LabTalk project thread, campus review steps 1-3
  project:
    id: project.labtalk.campus
    root: D:/code/ccode/labtalk
  git:
    branch: development
    baseline_commit: 94555d2b6
  authorization:
    requested_by: maintainer
    scope: Steps 1-3 of the campus review (Derald "do it", 2026-12-17 PT); envelope added at landing by the x64base project session
  report:
    path: docs/maintenance/SESSION_CLOSEOUT_LABTALK_CAMPUS_BUILDINGS_2026-12-17.md
    kind: session_closeout
---

# Session closeout -- LabTalk campus buildings, steps 1-3 (2026-12-17)

Session: Claude (Opus 5.5), Laboratory Campus LabTalk project, cloud session with
folder access to D:\code\ccode through a Linux VM. No git was run except the
read-only allow-list (`status --no-optional-locks`, `cat-file`, `log`,
`check-attr`, `check-ignore`). Nothing is staged or committed.
Authority: Derald's "do it" (2026-12-17 PT) to the prioritized steps of a
read-only campus review; this session did steps 1-3. Remaining steps: OI-098.
Stage: Dev (uncommitted, review needed).

## Changed

Step 1 -- the website building names get a source
- NEW `labtalk/registries/campus_buildings.yaml` -- one row per building
  (hub, six labs/libraries, Academic Start Here, plus lms and
  ai_assisted_development_lab, which campus_services.yaml already names).
- NEW `labtalk/campus/tests/test_campus_buildings.py` (6 tests).
- `labtalk/registries/portal.yaml` -- section `portal.campus_buildings`.
- `labtalk/LABTALK_CAMPUS_ARCHITECTURE_v0.md` -- section "Building ids and
  website names (2026-12-17)".
- `labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md` -- one row (campus buildings).

Step 2 -- drift that hid finished work
- `labtalk/portal/labtalk_portal.py` -- `REPO_RELATIVE_SECTIONS` and
  `section_base()`: proofs.yaml paths (and campus_buildings.yaml) now resolve
  from the repository root, as `tools/gates/validate_registries.py` already
  reads them. Measured: all 188 relative proof paths exist from the repo root
  and none from labtalk/; before the fix the portal reported them missing
  (e.g. all 20 `proof.gui.uidef_workbench_*` rows).
- NEW `labtalk/portal/tests/test_repo_relative_sections.py` (3 tests).
- `labtalk/registries/apps.yaml` -- `app.labtalk.dataset_library`
  draft -> candidate, root -> labtalk/house_schema, points at datasets.yaml.
- NEW lesson rows for three documents that carried a Registry ID but had no
  row: `lesson.student.lmdb_map_growth_80_20`,
  `lesson.student.sorted_array_vs_btree`,
  `lesson.student.schema_change_real_world_field_types` (lessons.d/), then
  `registry_fragments.py merge --write` (lessons.yaml; ai_runs.yaml and
  proofs.yaml were rewritten byte-identical to HEAD).
- NOT changed, on purpose: ENG-010..050 case rows. The review said they were
  stale; reading the proofs showed they are catalog-read only ("behavioral
  fixture proof still open"), so `needs_runtime_proof_attachment` is right.

Step 3 -- SelfDoc toward student_ready
- NEW `labtalk/reports/selfdoc/LAB_SELFDOC_FIRST_PROOF_REVIEW_V1.md` -- AI
  review of the first proof artifact, findings F1-F6.
- `labtalk/lessons/student/comments_to_contracts_to_help_v0.md` -- setup and
  safe-data notes, student questions, instructor notes, review checklist;
  status proof_linked -> student_ready_pending.
- `labtalk/registries/lessons.d/lesson.student.selfdoc_comments_to_help.yaml`
  -- status and next_gate to match.
- `labtalk/registries/labs.yaml` and the lab document -- next gate updated.

Also: `coordination/OPEN_ITEMS.md` row OI-098.

## Verified (Linux VM, Python 3.10, no pytest; unittest)

- test_campus_buildings.py 6/6 OK; test_dataset_registry.py 6/6 OK;
  test_repo_relative_sections.py 3/3 OK; test_headless_audit.py and
  test_launcher_paths_tracked.py OK.
- test_runtime_paths.py: 1 FAIL, not from this work --
  `portal.cascade_erp` section removed by commit 96db71621 today; logged in OI-098.
- registry_fragments.py check: OK (51 / 109 / 19 records).
- validate_registries.py: lessons 16 ok, 0 missing (3 idea rows skipped);
  remaining missing/untracked findings predate this session.
- Not run: the portal `--audit-write` (registries hold Windows absolute paths;
  a Linux run would write a misleading report) and any engine run (the staged
  bin-wsl-lean binary needs GLIBC 2.38; this VM has older).

## Not mine, left alone

18 dirty files repo-wide before and after this session that are not listed
above (e.g. docs/manuals/... anchor map and command pages,
labtalk/portal/tests/test_headless_audit.py untracked, labtalk/labtalk/).

## Residue

None outside the files listed. A scratch dir in the VM home was removed.
The four 2026-10-07 selfdoc transcripts the review cites are UNTRACKED
(they predate this session); commit them or repoint the review.

## Still open

OI-098 (host SelfDoc rerun and owner review; steps 4-7).
