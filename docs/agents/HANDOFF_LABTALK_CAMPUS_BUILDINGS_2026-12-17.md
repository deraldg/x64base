# Handoff -- LabTalk campus buildings (2026-12-17)

For the next session on the Laboratory Campus. Start here, then OI-098.

- Building names on x64base.com now come from
  `labtalk/registries/campus_buildings.yaml`. Change a name there first.
- The portal resolves proofs.yaml paths from the repo root (it used to use
  labtalk/). If the host truth audit still shows GUI proofs missing, the fix
  did not reach the running portal.
- SelfDoc lesson is `student_ready_pending`. It goes to `student_ready` only
  after the owner reviews `labtalk/reports/selfdoc/LAB_SELFDOC_FIRST_PROOF_REVIEW_V1.md`
  and a fresh host run clears F1/F2.
- Everything from this session is uncommitted on development in D:\code\ccode;
  file list in `docs/maintenance/SESSION_CLOSEOUT_LABTALK_CAMPUS_BUILDINGS_2026-12-17.md`.
  Commit from the host.
- Trap: ENG-010..050 runtime proofs look like proofs but are catalog-read only.
