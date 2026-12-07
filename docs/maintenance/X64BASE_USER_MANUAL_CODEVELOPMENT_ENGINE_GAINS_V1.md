# What writing the user manual did for the engine (full-stack doc run, 2026-12-06)

Status: review-needed until committed. Author: Claude (member.ai.claude.cowork),
for member.derald. Written 2026-12-06 PT, during the user-manual slice of the
full-stack documentation run. Updated 2026-12-06 after the green run on build
beta 1.c 7b87b7fe3: six of the seven defects and the HELP gap in C8 are fixed
in c53e59e04 (section A); two items stay open as OI-053 and OI-054 (section C).
The fixes shipped in release v1.3.0-beta (main 336740829); green captures
retaken on the release package 2026-12-06.

Sibling of `docs/maintenance/X64BASE_ODBC_CODEVELOPMENT_CLI_GAINS_V1.md`, which
records the same thesis for the ODBC driver. This document uses the same
admission test and the same section shape, so the two can be read side by side.

Source of every claim: the five user-manual proof scripts and their console
captures in `docs/manuals/user/proofs/`, the known-issues table in
`docs/manuals/user/troubleshooting.md`, and the source lines named in sections
A and C. The proof scripts teach only the forms that work (owner ruling
2026-12-06), so the red evidence for each defect comes from the triage runs of
the same day, recorded in the appendix, not from the published captures. The
green evidence is `docs/manuals/user/proofs/user_known_issues_v1.console.txt`.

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
by-design default that HELP did not explain**. Six of the seven are silent:
the user gets a wrong or partial result with no message. **Six defects (C1 to
C5, C7) and the C8 HELP gap are fixed in c53e59e04** and proven by a green
rerun on 7b87b7fe3 (section A). **Two items stay open** (section C): OI-053
(C6, SET ECHO ON in `--script` runs) and OI-054 (bare SMARTLIST prints its
usage, split out of C7). The process also made **4 structural changes** to how
the engine's behaviour is proved and cited for users. The open items are listed
for users in `docs/manuals/user/troubleshooting.md` with the form that works;
the fixed ones are listed there under "Fixed".

## A. Defects fixed in the CLI or engine

Each row was a C row until the fix thread "Fix engine bugs found by manual
proofs" landed. The proof for every row is the green capture
`docs/manuals/user/proofs/user_known_issues_v1.console.txt` (build beta 1.c
7b87b7fe3, 2026-12-06), which runs the plain form, set against the red
evidence in the appendix. The pages that named each issue were updated in the
same pass.

| # | Defect, as the CLI user would have seen it | Silent? | How the manual found it | Fix | Commit | Proof |
|---|---|---|---|---|---|---|
| A1 (C1, KI-1) | Plain `CONTINUE` after `LOCATE` reported "not found" when a later record matched | yes, wrong result | the Getting started LOCATE/CONTINUE example, run as a beginner would type it | CONTINUE resumes the last LOCATE from the record after the current one (`src/cli/cmd_continue.cpp`, `src/cli/cmd_locate.cpp`) | c53e59e04 | green: `CONTINUE` gives `Found at 3.` (ZEKE); red: appendix KI-1 |
| A2 (C2, KI-2) | `LIST NEXT <n>` ignored n and listed up to 20 rows | yes, wrong result | a "move around" example for the core-commands page | LIST honours the NEXT scope (`src/cli/cmd_list.cpp`) | c53e59e04 | green: `2 record(s) listed (NEXT 2).`; red: appendix KI-2 |
| A3 (C3, KI-3) | Under an active order, LOCATE stopped at the first match in physical order, but CONTINUE FOR followed the order, so matches were skipped | yes, wrong result | the quickstart, which searches after setting the LNAME order | LOCATE walks the active order (`src/cli/cmd_locate.cpp`) | c53e59e04 | green: under LNAME, LOCATE gives record 4 (CLARK), CONTINUE FOR `Found at 1.` (MARTIN); the quickstart now runs LOCATE / CONTINUE under the LNAME order (137 then 132); red: appendix KI-3 |
| A4 (C4, KI-4) | `INDEX ON <f> TAG <t>` on an x64 table wrote `<t>.inx`, which SET INDEX refused, so the user got no usable order | no (refused later), but the command that made the unusable file succeeded | the Indexes and orders page, which first tried the classic xBase form | on an x64 table INDEX ON adds the tag to the structural CDX, builds it and sets the order; a tag name other than the field name is refused with a hint (`src/cli/cmd_index.cpp`) | c53e59e04 | green: the refusal hint in the known-issues capture, and `INDEX ON LNAME TAG LNAME` working in `user_index_order_v1.console.txt`; red: appendix KI-4 |
| A5 (C5, KI-5) | `DOTSCRIPT ... OUT <file>` captured only part of the output, mostly LIST and STRUCT | yes, partial result | the first attempt to capture proofs for the pages | OUT tees the whole run through the output router (`src/cli/cmd_dotscript.cpp`, `src/cli/shell_transcript.cpp`, `src/cli/output_router.cpp`) | c53e59e04 | green: `user_known_issues_ki5_out.txt` matches the console block line for line (21 lines, 0 differences); red: appendix KI-5 |
| A6 (C7, KI-7) | HELP was wrong or missing: HELP CONTINUE described a loop verb; HELP INDEX ON found nothing; HELP SET ORDER omitted `TO TAG`; HELP DOTSCRIPT omitted OUT; INDEX STATUS printed usage | yes, a reader is misled | every page: the manual defers syntax to HELP, so each page checked HELP for its commands | HELP rows corrected and INDEX STATUS reports the order (`include/dotref.hpp`, `include/foxref.hpp`, `src/cli/reference_collection.cpp`, `src/help/helpdata_messages.cpp`, `src/cli/cmd_index.cpp`) | c53e59e04 | green: the KI-7 block of the known-issues capture; red: appendix KI-7. The bare-SMARTLIST part of C7 is open as OI-054 |
| A7 (C8) | HELP did not say that SET DELETED starts ON (deleted records hidden), the opposite of classic xBase | yes, by design | the core-commands delete/recall example | HELP SET DELETED states the default (`src/cli/reference_collection.cpp`); the default itself is unchanged (`include/cli/settings.hpp:104`) | c53e59e04 | green: `SET DELETED ON\|OFF  (default ON: deleted records are hidden)` in the known-issues capture |

## B. Structural changes the CLI now runs on

These are not bug fixes. Each is a place where the documentation process
changed how the engine's behaviour is proved and cited, and the engine is now
held to that contract.

| # | Change | What the engine and manual gained | Where |
|---|---|---|---|
| B1 | User proofs live in a tracked folder, `docs/manuals/user/proofs/`, because `docs/manuals/developer/proofs/` is gitignored and a page cannot cite an untracked file | a user page's "Proof" line names a file that exists in every clone; a rerun after an engine change can be diffed | `docs/manuals/user/proofs/README.md`, uncommitted 2026-12-06 |
| B2 | Full console capture (`dottalkpp.exe --script x.dts > x.console.txt 2>&1`) replaced `DOTSCRIPT ... OUT` as the proof format, because OUT captured only part of the output (C5, since fixed as A5; the console capture stays the format because it also records startup) | a proof is the whole console, errors included, so a capture cannot look green by omission | same README, "Run" section |
| B3 | The user README's undefined "review items" block became a per-section maturity table (M0 to M4, next step per section) | each section's distance from proof is stated, and the owed proofs (Installation, SET reference, HELP/CMDHELP guide) are named, not implied | `docs/manuals/user/README.md`, "Section maturity" |
| B4 | `getting-started.md` became the single source for the website Quickstart | the public Quickstart cannot teach a command form the proof scripts did not run | `docs/manuals/user/getting-started.md`, page header |

## C. Measured, not fixed

Each is recorded for users in `docs/manuals/user/troubleshooting.md` as an
open item; none is hidden by the manual, which teaches the working form and
names the defect. C1 to C5, C7 and C8 moved to section A on 2026-12-06.
C10 to C14 come from the developer-manual slice instead: the dev-38 survey
(`docs/manuals/developer/dev/dev-38-bbs-chat-daemon.md`, evidence in
`docs/manuals/developer/evidence/dev-38/`, build 7b87b7fe3, Windows x64,
2026-12-06). C15 comes from the dev-41 survey of the Python binding
(`docs/manuals/developer/dev/dev-41-pydottalk.md`, evidence in
`docs/manuals/developer/evidence/dev-41/`, module built at 15e414af1, Windows
x64, 2026-12-06). C11 is a reading of code, not a measurement, so it does not yet
meet test 3; it is listed so the ruling on it is not lost, and it is admitted
when it is measured.

| # | Defect, as the CLI user would have seen it | Silent? | How the manual found it | Evidence | Status |
|---|---|---|---|---|---|
| C6 (KI-6, OI-053) | `SET ECHO ON` is accepted, but nothing is echoed in a `--script` run | yes | the proof scripts, which needed the commands in the capture | triage; still red on 7b87b7fe3: the KI-6 block of `proofs/user_known_issues_v1.console.txt` prints `Echo is ON` and then no command; every proof script carries `ECHO` markers as the workaround | open as OI-053 (`coordination/OPEN_ITEMS.md`) |
| C9 (from KI-7, OI-054) | Bare `SMARTLIST` prints its usage text before the listing | no (the listing follows), but a reader is misled | the HELP checks of item 7 (KI-7), run for every page | triage on 23452b21 (appendix KI-7); not exercised by the green run, which uses `SMARTLIST 10` and `SMARTLIST ALL` | open as OI-054 (`coordination/OPEN_ITEMS.md`) |
| C10 (OI-055) | The CLI `BBS READ` reads any board with no `bbs.read` check, which the socket path enforces | yes, an unauthenticated session reads `board.governance` (the `SYSGRANT` projection) | the dev-38 survey ran `REGRESSION RUN BBS_LANE` unauthenticated as evidence | `evidence/dev-38/bbs_lane.console.txt`: `member.public` lists and reads boards, POSTs refused | open as OI-055; ruling 2026-12-06: fix after AIF-176 lands |
| C11 (OI-056) | The CLI `BBS CLOSE` closes any thread with no permission or opener check | yes | reading `do_close` (`src/cli/cmd_bbs.cpp:194` at be3cac1ca) for dev-38 section 3 | read, NOT measured: measuring mutates the board store | open as OI-056; ruling 2026-12-06: fix after AIF-176 lands, measure on a scratch store then |
| C12 | `BBS SERVE` works but `HELP BBS`, `BBS USAGE` and the `include/dotref.hpp` syntax line do not list it | yes, a reader cannot find it | dev-38's HELP check of every BBS verb in the source | `evidence/dev-38/help_bbs.console.txt` | open, no OI yet |
| C13 | `HELP CHAT` and `CMDHELP CHAT` answer "No help found"; nothing a user can read says CHAT is a socket-only daemon verb | yes, a reader is misled | dev-38's HELP check | `evidence/dev-38/help_bbs.console.txt` | open, no OI yet |
| C14 | `REGRESSION RUN BBS_LANE` is ungraded although its spec text says the round-trip "self-asserts", and it runs without an owner session instead of reporting UNMEASURED | yes, a run looks like coverage | dev-38's evidence run | `evidence/dev-38/bbs_lane.console.txt` ends `BBS_LANE: not graded  (it ran, and NOTHING checked it)` | open, no OI yet; folds into the OI-055 fix |
| C15 (OI-062) | Opening an x64 table whose `.dtx` memo sidecar is missing CREATES a 4,096-byte `.dtx` beside it, so an open that looks read-only writes (`memo_auto_on_use`, `src/memo/memo_auto.cpp:101-102`, autocreate); reached from Python by `pydottalk` `DbArea.open()` | yes, nothing says a file was created | the dev-41 survey (`docs/manuals/developer/dev/dev-41-pydottalk.md` section 5) opened scratch copies before tracked tables and compared the directory before and after | `evidence/dev-41/read_scratch_copy_nosidecar.console.txt` (the `.dtx` appears) against `evidence/dev-41/read_scratch_copy.console.txt` (sidecar present: byte-identical); Windows x64, module built at 15e414af1, 2026-12-06 | open as OI-062 |
| C16 (OI-066) | Through `pydottalk`, `skip(1)` on the last record returns `False` and stays there, so `eof()` never becomes `True` on a non-empty table and a `while not t.eof(): ... t.skip(1)` loop never ends (`DbArea::skip`, `src/xbase/dbf_file.cpp:383`; `DbArea::eof`, `include/xbase.hpp:560`) | yes, the loop hangs with no message | the pydottalk user-page proof: the first draft of its read loop hung and was killed | `docs/manuals/user/proofs/user_pydottalk_read_v1.console.txt` (`after loop: recno 200 eof() False`); Windows x64, Python 3.12.9, module built at 15e414af1, run at 992adadb5, 2026-12-06 | open as OI-066 |

## D. What this does and does not show

It shows that a green build and passing gates did not report any of C1 to C7,
and that writing a beginner's page did, on the first day. The gates were green
because they run the forms their authors knew: none of them typed plain
`CONTINUE`, `LIST NEXT 5`, or `INDEX ON ... TAG` on an x64 table, and none of
them read HELP as a newcomer would. The manual asked a question the suites
never asked: "does the form a newcomer would type do what HELP says?" The
maturity ruling is what forced the question. Without M3, a page could have
described those forms from HELP and never run them.

Section A shows the fixes hold for the forms the proofs run, on one build
(7b87b7fe3, Windows x64); it does not show they are correct beyond those
forms. It also does not show coverage. The five
proof scripts touch the commands listed in the proofs README table. The rest
of the command surface has not been walked this way, and the README's maturity
table names the sections still owed (SET reference, command reference,
HELP/CMDHELP guide, ERSATZ).

## E. Where to look

- User pages: `docs/manuals/user/getting-started.md`, `core-commands.md`,
  `indexes-and-orders.md`, `troubleshooting.md` (open items OI-053 and
  OI-054; KI-1 to KI-5 and KI-7 under "Fixed").
- Proofs: `docs/manuals/user/proofs/user_quickstart_v1.dts`,
  `user_first_table_v1.dts`, `user_change_delete_v1.dts`,
  `user_index_order_v1.dts`, each with its `.console.txt`; how to rerun them
  is in `docs/manuals/user/proofs/README.md`.
- Known-issues proof: `docs/manuals/user/proofs/user_known_issues_v1.dts`
  (with `user_known_issues_ki5_inner_v1.dts`). It runs KI-1 to KI-7 in their
  plain forms. Its capture, `user_known_issues_v1.console.txt` (with
  `user_known_issues_ki5_out.txt`), is the green run for section A, made on
  7b87b7fe3 after the fix commit c53e59e04.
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
