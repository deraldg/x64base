# What writing the user manual did for the engine (full-stack doc run, 2026-12-06)

Status: review-needed until committed. Author: Claude (member.ai.claude.cowork),
for member.derald. Written 2026-12-06 PT, during the user-manual slice of the
full-stack documentation run.

Sibling of `docs/maintenance/X64BASE_ODBC_CODEVELOPMENT_CLI_GAINS_V1.md`, which
records the same thesis for the ODBC driver. This document uses the same
admission test and the same section shape, so the two can be read side by side.

Source of every claim: the four user-manual proof scripts and their console
captures in `docs/manuals/user/proofs/`, the known-issues table in
`docs/manuals/user/troubleshooting.md`, and the source lines named in section
C. The proof scripts teach only the forms that work (owner ruling
2026-12-06), so the defect symptoms in section C come from the triage runs of
the same day, not from the published captures. Where that is so, the row says
"triage".

## The thesis, and how this document tests it

The public statement of the thesis, from x64base.com
(`/docs/dev/recursive-co-development`, source
`D:\dev\x64base-site\content\docs\dev\recursive-co-development.mdx`):

> Source and runtime remain authoritative, but documentation completeness is
> itself an engineering test.

The home page (`D:\dev\x64base-site\app\page.tsx`) states the goal as "a
glass-but-real system whose development can be inspected, taught, and improved
from the same evidence". Its "Project mode: Co-development" proof point links
to that page.

The ODBC record tested the claim with a second client, the driver. This one
tests it with the user manual. Under the owner's maturity-model ruling
(`DOTTALKPP_MANUAL_MATURITY_MODEL_V1.md`, 2026-12-06), a workflow may be
taught only once it is runtime-proven (M3), and a user page needs M4: purpose,
syntax, example, readback, caveats and proof. That ruling turns the manual
into a client. A beginner's page has to run every command it shows, from a
cold start, and read back what happened. The CLI's regression suites do not
walk that path in that way. They run from fixtures, use the forms their
authors already knew worked, and do not read HELP.

The test is the ODBC record's test, with "the ODBC work" read as "the manual
work":

1. The change or finding is in code the CLI runs, or in a build the CLI ships.
2. Writing or proving the manual is what found it or required it.
3. There is a measurement, not a reading of code: a red run before, a green
   run after, or a measured behaviour recorded as a finding.

Changes that only reshape the manual itself count in section B only where they
change how the engine is proved or cited.

## Result in one paragraph

Writing four beginner pages to M4 on 2026-12-06 **measured 7 engine and HELP
defects** that green builds and passing gates had not reported, plus **1
by-design default that HELP does not explain**. Six of the seven are silent:
the user gets a wrong or partial result with no message. **None is fixed yet.**
The process also made **4 structural changes** to how the engine's behaviour is
proved and cited for users. Every defect is listed for users in
`docs/manuals/user/troubleshooting.md` as KI-1 to KI-7, with the form that
works, and has been handed to the fix thread "Fix engine bugs found by manual
proofs".

## A. Defects fixed in the CLI or engine

None yet. When the "Fix engine bugs found by manual proofs" work lands, each C
row it closes moves here, in the ODBC record's columns: defect as the CLI user
would have seen it | Silent? | how the manual found it | fix | commit | proof.
The proof for a fix is a rerun of the user-manual proof scripts (or a new one)
showing the plain form working. At the same time the KI row is removed from
troubleshooting.md and the page that names it is updated.

## B. Structural changes the CLI now runs on

These are not bug fixes. Each is a place where the documentation process
changed how the engine's behaviour is proved and cited, and the engine is now
held to that contract.

| # | Change | What the engine and manual gained | Where |
|---|---|---|---|
| B1 | User proofs live in a tracked folder, `docs/manuals/user/proofs/`, because `docs/manuals/developer/proofs/` is gitignored and a page cannot cite an untracked file | a user page's "Proof" line names a file that exists in every clone; a rerun after an engine change can be diffed | `docs/manuals/user/proofs/README.md`, uncommitted 2026-12-06 |
| B2 | Full console capture (`dottalkpp.exe --script x.dts > x.console.txt 2>&1`) replaced `DOTSCRIPT ... OUT` as the proof format, because OUT captures only part of the output (C5) | a proof is the whole console, errors included, so a capture cannot look green by omission | same README, "Run" section |
| B3 | The user README's undefined "review items" block became a per-section maturity table (M0 to M4, next step per section) | each section's distance from proof is stated, and the owed proofs (Installation, SET reference, HELP/CMDHELP guide) are named, not implied | `docs/manuals/user/README.md`, "Section maturity" |
| B4 | `getting-started.md` became the single source for the website Quickstart | the public Quickstart cannot teach a command form the proof scripts did not run | `docs/manuals/user/getting-started.md`, page header |

## C. Measured, not fixed

Each is recorded for users in `docs/manuals/user/troubleshooting.md`; none is
hidden by the manual, which teaches the working form and names the defect.

| # | Defect, as the CLI user would have seen it | Silent? | How the manual found it | Evidence | Status |
|---|---|---|---|---|---|
| C1 (KI-1) | Plain `CONTINUE` after `LOCATE` reports "not found" when a later record matches | yes, wrong result | the Getting started LOCATE/CONTINUE example, run as a beginner would type it | triage; `src/cli/cmd_locate.cpp:381`, `:394`, `:416`; `src/cli/cmd_continue.cpp:137-158`, `:269-276` | handed to the fix thread |
| C2 (KI-2) | `LIST NEXT <n>` ignores n and lists up to 20 rows | yes, wrong result | a "move around" example for the core-commands page | triage: `LIST NEXT 5` on STUDENTS printed 20 rows | handed to the fix thread |
| C3 (KI-3) | Under an active order, LOCATE stops at the first match in physical order, but CONTINUE FOR follows the order, so matches are skipped | yes, wrong result | the quickstart, which searches after setting the LNAME order | triage on the quickstart: records 5 vs 116 vs 137; the published quickstart runs LOCATE under `SET ORDER TO 0` (`proofs/user_quickstart_v1.dts`) | handed to the fix thread |
| C4 (KI-4) | `INDEX ON <f> TAG <t>` on an x64 table writes `<t>.inx`, which SET INDEX refuses; SET ORDER TO TAG then looks for `<table>.cdx` | no (refuses), but the command that creates the unusable file succeeds | the Indexes and orders page, which first tried the classic xBase form | triage: refusal text "True x64/v128 tables require CDX" (`src/cli/cmd_setindex.cpp:79`; `src/help/helpdata_messages.cpp:9967`, `:10021`); the working route is proven in `proofs/user_index_order_v1.dts` | handed to the fix thread |
| C5 (KI-5) | `DOTSCRIPT ... OUT <file>` captures only part of the output, mostly LIST and STRUCT | yes, partial result | the first attempt to capture proofs for the pages | triage; `src/cli/cmd_dotscript.cpp:320`, `:367`; the `ScopedShellTranscript` guard at `:475-490`, which is commented as the full transcript | handed to the fix thread; B2 is the workaround |
| C6 (KI-6) | `SET ECHO ON` is accepted, but nothing is echoed in a `--script` run | yes | the proof scripts, which needed the commands in the capture | triage; every proof script now carries `ECHO` markers (`proofs/user_quickstart_v1.dts` line 10 sets ECHO ON, line 12 is the marker) | handed to the fix thread |
| C7 (KI-7) | Some HELP is wrong or missing: HELP CONTINUE describes a loop verb; HELP INDEX ON finds nothing; HELP SET ORDER omits `TO TAG`; HELP DOTSCRIPT omits OUT; INDEX STATUS prints usage; bare SMARTLIST prints its usage before the listing | yes, a reader is misled | every page: the manual defers syntax to HELP, so each page checked HELP for its commands | triage, per command | handed to the fix thread |

For each of C1 to C7. Red evidence: triage runs on 23452b21 (2026-12-06),
recorded in the evidence note below; green check: user_known_issues_v1 after
the fix commit.

By design, not a defect, recorded because it is a HELP and documentation gap:

| # | Finding | Silent? | How the manual found it | Evidence | Status |
|---|---|---|---|---|---|
| C8 | SET DELETED starts ON, so a new session hides deleted records. Classic xBase starts with them shown. HELP does not say so, and LIST ALL after DELETE looked like the record was gone | yes, by design | the core-commands delete/recall example | `include/cli/settings.hpp:104` (`deleted_on{true}`); `proofs/user_change_delete_v1.dts` runs `SET DELETED OFF` first | documented in core-commands and troubleshooting; HELP wording owed |

## D. What this does and does not show

It shows that a green build and passing gates did not report any of C1 to C7,
and that writing a beginner's page did, on the first day. The gates were green
because they run the forms their authors knew: none of them typed plain
`CONTINUE`, `LIST NEXT 5`, or `INDEX ON ... TAG` on an x64 table, and none of
them read HELP as a newcomer would. The manual asked a question the suites
never asked: "does the form a newcomer would type do what HELP says?" The
maturity ruling is what forced the question. Without M3, a page could have
described those forms from HELP and never run them.

It does not show that the fixes are correct. That is section A's job, row by
row, with a rerun of the proofs. It also does not show coverage. The four
proof scripts touch the commands listed in the proofs README table. The rest
of the command surface has not been walked this way, and the README's maturity
table names the sections still owed (SET reference, command reference,
HELP/CMDHELP guide, ERSATZ).

## E. Where to look

- User pages: `docs/manuals/user/getting-started.md`, `core-commands.md`,
  `indexes-and-orders.md`, `troubleshooting.md` (KI-1 to KI-7).
- Proofs: `docs/manuals/user/proofs/user_quickstart_v1.dts`,
  `user_first_table_v1.dts`, `user_change_delete_v1.dts`,
  `user_index_order_v1.dts`, each with its `.console.txt`; how to rerun them
  is in `docs/manuals/user/proofs/README.md`.
- Known-issues proof: `docs/manuals/user/proofs/user_known_issues_v1.dts`
  (with `user_known_issues_ki5_inner_v1.dts`). It reproduces KI-1 to KI-7 in
  their plain forms. No capture is committed yet: it is rerun after the fix
  commit, and that capture is the green run for section A.
- Evidence note: the red evidence is the triage runs on 23452b21
  (2026-12-06), recorded in the appendix below.
- Fix thread: "Fix engine bugs found by manual proofs".
- Doctrine: `labtalk/docs/co-development/recursive_coproject_model_v1.md`,
  "What documentation changes in development"; public form at
  https://x64base.com/docs/dev/recursive-co-development.
- Registry: `labtalk/registries/proofs.d/proof.user_manual_proofs_caught_engine_defects.yaml`.
- Sibling record: `docs/maintenance/X64BASE_ODBC_CODEVELOPMENT_CLI_GAINS_V1.md`.

### Appendix: evidence note (triage on 23452b21, 2026-12-06)

The red runs were made on build beta 1.c 23452b21 during the user-manual
triage. Each repro below is also a block in `user_known_issues_v1.dts`.

- KI-1: `GO TOP`, `LOCATE FOR GPA > 3`, plain `CONTINUE` reported not found
  although a later record matched. Source: `src/cli/cmd_locate.cpp:381`,
  `:394`, `:416`; `src/cli/cmd_continue.cpp:137-158`, `:269-276`.
- KI-2: `LIST NEXT 5` on STUDENTS printed 20 rows.
- KI-3: on the quickstart, under the LNAME order, LOCATE and CONTINUE FOR
  disagreed: records 5 vs 116 vs 137.
- KI-4: `INDEX ON <f> TAG <t>` on an x64 table wrote `<t>.inx`; SET INDEX
  refused it with "True x64/v128 tables require CDX"
  (`src/cli/cmd_setindex.cpp:79`; `src/help/helpdata_messages.cpp:9967`,
  `:10021`).
- KI-5: `DOTSCRIPT ... OUT` wrote only part of the output, mostly LIST and
  STRUCT. Source: `src/cli/cmd_dotscript.cpp:320`, `:367`;
  `ScopedShellTranscript` at `:475-490`.
- KI-6: `SET ECHO ON` was accepted, but nothing was echoed under `--script`.
- KI-7: HELP CONTINUE described a loop verb; HELP INDEX ON found nothing;
  HELP SET ORDER omitted `TO TAG`; HELP DOTSCRIPT omitted OUT; INDEX STATUS
  printed usage; bare SMARTLIST printed its usage before the listing.
