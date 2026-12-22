# SelfDoc Lab -- review of the first proof artifact v1

Status: AI review done 2026-12-17; rerun 2026-12-22 (see the last section); OWNER REVIEW PENDING.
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

## Rerun 2026-12-22

- Platform: Windows (Grimwood), MSVC Release, run through the portal item
  `runtime.selfdoc.comments_to_contracts.first_lab`; return code 0, `lab_result=PASS`.
- Build: `beta 1.e, 984597ae`, built 2026-12-21 20:57:56 PT.
- Not the newest source. A rebuild was tried first and failed: this checkout
  (`0c1c4bbf1`) did not compile under MSVC (`src/cli/sqlsel_statement.cpp`,
  C3861 `__builtin_ctzll`). PR 682 fixes that upstream; the checkout had not been
  synced to it. Between `984597ae` and `origin/development` at `f8d4c8bf9` no
  file under `dottalkpp/data/help` changed, nor did `src/cli/cmdhelp.cpp` or
  `src/cli/command_helpchk.cpp`, so the findings below are expected to hold there.
- Transcript: `labtalk/proofs/runs/20261222_083337_runtime_selfdoc_comments_to_contracts_first_lab.txt`

| # | 2026-12-22 | Evidence |
|---|---|---|
| F1 | Fixed | No Christmas banner and no `EDU_BIBLETALK QUOTE failed` line. The banner commands run from `init_interactive.ini`, which is skipped when output is captured. The INIT path list and the short startup greeting remain; neither reports a failure. |
| F2 | Still present | The DOT CMDHELP NOTE lines are still in text order. "(nearest parent with CMakeLists.txt and src/) ..." now comes first, before the sentence it continues, and "harvested (recursively) and must exist ..." comes last. See the cause below. Ticketed as OI-099. |
| F3 | Still present | HELP for CMDHELPCHK still omits `CMDHELPCHK USAGE`. HELP for CMDHELP likewise omits `CMDHELP USAGE`, which its source contract declares. |
| F4 | Still present, new form | The DOT CMDHELP SUMMARY has the contract sentence followed by the older text in parentheses, "(Build / report the HELP command catalogs. ...", with its Examples and Notes. DOT CMDHELPCHK also has two similar SUMMARY lines. |
| F5 | Still present | `likely_unregistered_contract_docs=190` (was 179), `registered_but_not_discovered=16` (was 15). The lesson's instructor note covers it. |
| F6 | Fixed | The proof row now cites the 2026-12-22 transcript. |

**F2 cause (read from the store and source, not yet fixed).** `HELP_LINE.dbf` holds
the notes in source order: `LINEID` 14949 to 14963 match the `notes:` block. Each note is
its own artifact, so every row has `LINE_NO` 1 and `PART_NO` 1. The CMDHELP topic
display in `src/cli/cmdhelp.cpp` sorts by `LINE_NO`, then `PART_NO`, then text, so
the tie falls to text. The defect is in the display order, not in the stored data.

The lab also rewrote `labtalk/reports/selfdoc/lab_selfdoc_first_crosswalk_v0.md`.
The committed copy is still the 2026-10-07 one; the transcript above
carries the new crosswalk and scanner numbers in full.

**Verdict after the rerun.** The fresh-run condition is met: F1 is cleared and F2
is settled as a real defect that works as an exercise. What remains before
`student_ready` is the owner's review and a setup trial by someone other than the
author.
