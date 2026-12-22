# Comments to Contracts to HELP v0

Status: student_ready_pending (owner review needed)
Audience: advanced student, developer, maintainer
Registry ID: lesson.student.selfdoc_comments_to_help

## Purpose

Teach that a software system can explain and check part of itself when source
comments, usage contracts, HELP output, and validation reports are kept in one
evidence chain.

## Campus Path

```text
source comment
-> @dottalk.usage contract
-> comments evidence
-> CMDHELP
-> CMDHELPCHK
-> proof.lab.selfdoc.comments_to_contracts.first_run
-> lesson.student.selfdoc_comments_to_help
```

## Student Path

1. Read the lab document for Comments to Contracts to HELP.
2. Identify the command being documented.
3. Compare source intent, HELP output, and validation output.
4. Classify the claim as source-defined, help-documented, validated, or review-needed.

## Expected Observations

- Comments are useful only when they can be collected and checked.
- HELP text should stay tied to command behavior and source contracts.
- A validation report is not decoration; it is part of the lesson evidence.

## Proof Links

- `proof.lab.selfdoc.comments_to_contracts.first_run`
- `labs/self_documenting_systems/LAB_SELFDOC_COMMENTS_TO_CONTRACTS_v0.md`
- `reports/selfdoc/lab_selfdoc_first_crosswalk_v0.md`

## Setup Notes

- Windows host with a built DotTalk++ (`.\datarun.ps1` stages it).
- Run the lab from the LabTalk Portal (Runtime -> SelfDoc lab), or headless:
  `python .\labtalk\portal\labtalk_portal.py --run-item runtime.selfdoc.comments_to_contracts.first_lab`
- Safe data handling: the lab is report-only. It reads HELP output, source
  headers and the contracts scanner summary, and writes only a transcript under
  `labtalk/proofs/runs/` and the crosswalk report. No table, HELP DATA, source
  or manual file changes.

## Student Questions

1. Which source file declares the usage contract for `CMDHELP`? Quote the
   `command:` and `usage-access:` lines from the crosswalk.
2. Compare the USAGE list in `CMDHELP CMDHELPCHK` with the output of
   `CMDHELPCHK USAGE`. Which forms appear in one and not the other?
3. Read the NOTE section of `CMDHELP CMDHELP` in order. Does every sentence
   read correctly from start to end? Now read the `notes:` block in
   `src/cli/cmdhelp.cpp`. What would explain a difference?
4. For each claim below, give its proof state (source_defined,
   help_documented, validated or review-needed) and the evidence line:
   a. "CMDHELP BUILD writes the current HELP DATA DBFs."
   b. "CMDHELPCHK reads HELP/catalog files but does not mutate table data."
   c. "COMMANDSHELP is the registered compatibility alias of CMDHELP."
5. The lab reports PASS. Name one thing PASS does not prove.

## Instructor Notes

- Questions 2 and 3 have real answers in the 2026-12-22 proof run. Question 2:
  the USAGE lists differ (`CMDHELPCHK USAGE` is missing from HELP). Question 3:
  the NOTE lines come out in text order, which breaks sentences; the list opens
  with "(nearest parent with CMakeLists.txt and src/)", the middle of a
  sentence. The stored notes are in source order; the display sorts them
  (OI-099). See `reports/selfdoc/LAB_SELFDOC_FIRST_PROOF_REVIEW_V1.md`,
  findings F2 and F3 and the section "Rerun 2026-12-22".
  Re-check both on the current build before class: if either has been fixed,
  the question still works, but the expected answer changes.
- The contracts scanner numbers (finding F5) count documents that look like
  contracts across the whole tree; they are not errors in CMDHELP. Tell
  students so, or skip that block.
- Question 5: PASS proves the runner finished and found the expected markers.
  It does not prove the HELP text is correct or complete; that is what the
  comparison in questions 2 to 4 is for.

## Review Checklist (for student_ready)

- [ ] Owner has read `reports/selfdoc/LAB_SELFDOC_FIRST_PROOF_REVIEW_V1.md`.
- [x] Fresh host run; transcript has no unrelated startup failure lines
      (finding F1). Done 2026-12-22 on build `984597ae`.
- [x] Expected answers to questions 2 and 3 checked against that run
      (2026-12-22).
- [x] Proof row points at the newest run (finding F6; 2026-12-22).
- [ ] Setup notes tried by someone other than the author.

## Next Gate

Owner review of this lesson and the proof review, and a setup trial by someone
other than the author. The fresh host run was done 2026-12-22. Promote to
`student_ready` only after both.
