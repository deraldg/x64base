# SelfDoc Lab -- review of the first proof artifact v1

Status: AI review done 2026-12-17; OWNER REVIEW PENDING.
Lab: `lab.selfdoc.comments_to_contracts`
Proof: `proof.lab.selfdoc.comments_to_contracts.first_run` (state `validated`)
Lesson: `lesson.student.selfdoc_comments_to_help`
Reviewed by: Claude (Laboratory Campus LabTalk project), read-only, no runtime run.

This is the review the lab's "Next Gate" asks for. It reads the newest transcript
and the crosswalk; it does not rerun the lab. A review by the owner is still
required before the lesson can move from `student_ready_pending` to
`student_ready`.

## Artifacts read

- `labtalk/proofs/runs/20261007_183242_runtime_selfdoc_comments_to_contracts_first_lab.txt`
  (newest of five runs; build `beta 1.b, e0a55877`, Sep 23 2026; `lab_result=PASS`)
- `labtalk/proofs/runs/20260704_075057_runtime_selfdoc_comments_to_contracts_first_lab.txt`
  (the run the proof row cites)
- `labtalk/reports/selfdoc/lab_selfdoc_first_crosswalk_v0.md` (generated 2026-10-07)
- `src/cli/cmdhelp.cpp` usage contract header (current tree)

## What the proof does show

1. Runtime HELP explains both commands (`CMDHELP CMDHELP`, `CMDHELP CMDHELPCHK`).
2. `CMDHELPCHK USAGE` prints its validation modes.
3. The crosswalk ties each command to its `@dottalk.usage v1` header in source.
4. The run is report-only: no HELP DATA, DBF, source or manual writes.

So the `validated` state holds for what the lab claims.

## Findings for a student-facing version

| # | Finding | Effect on a student | Suggested handling |
|---|---|---|---|
| F1 | The transcript opens with the startup `init.ini` output: a Christmas tree banner and `EDU_BIBLETALK QUOTE failed: BibleTalk SQLite seed not found`. | A student's first lab shows a "failed" line unrelated to the lab. Teaching-Grade Standard (AIF-037): learners read what we show. | Run the lab with a lab-only init (or the runner suppresses user init), then recapture. |
| F2 | In the 2026-10-07 HELP output, the DOT CMDHELP NOTE lines appear in sorted order, which splits sentences: "One or more explicit source roots ... when omitted," is followed by "Preview falls back ..." and the sentence ends later with "the source-root list defaults to ./src." The current source header (`src/cli/cmdhelp.cpp` lines 34-49) has the notes in reading order and has been reworded since. | Students compare source intent with HELP output; this mismatch is exactly what the lab teaches them to spot. | Rerun on the current build. If NOTE lines still come out sorted, that is a HELP DATA defect to ticket; it also makes a good built-in exercise. |
| F3 | `CMDHELP CMDHELPCHK` shows SYNTAX as bare `CMDHELPCHK` and its USAGE omits `CMDHELPCHK USAGE`, while `CMDHELPCHK USAGE` itself lists eight forms including USAGE. | A second, real HELP-vs-runtime gap. | Keep as an exercise; ticket only if the owner wants HELP to list USAGE. |
| F4 | Two SUMMARY lines for DOT CMDHELP say nearly the same thing ("Build or report the current HELP DATA catalogs ..." and "Build / report the HELP command catalogs."). | Duplication is a teaching defect (AIF-037). | Record; fix belongs to the HELP lane, not this lab. |
| F5 | The contracts scanner reports `likely_unregistered_contract_docs=179` and `registered_but_not_discovered=15`. | Large numbers with no explanation will confuse a student. | Instructor note explains what they count, or the lab hides them. |
| F6 | The proof row cites the July run; four newer runs (2026-10-07) exist and the crosswalk was regenerated then. | None for students; a proof-hygiene gap. | Point the proof row at the newest run after the fresh host run. |

## Verdict

The proof is sound for its narrow claim. The lesson is ready for owner review
(`student_ready_pending`), with one condition before `student_ready`: a fresh
host run on the current build that clears F1 and settles F2.

## Host steps (Windows, owner or a Remote Control session)

```powershell
cd D:\code\ccode
python .\labtalk\portal\labtalk_portal.py --run-item runtime.selfdoc.comments_to_contracts.first_lab
```

Then read the new transcript under `labtalk\proofs\runs\` for F1 and F2.
