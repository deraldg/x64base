# Demos as a first-class part of x64base: scoping V1

Date: 2026-12-08 (Pacific). Measured read-only in D:\code\ccode at a7c5e4053
and D:\dev\x64base-site (branch claude/project-thread-s6mew5). Lane: AIF-173 (repeatable demos), extended.

**RULED 2026-12-09 (Pacific) by Derald: option C.** "Record" means (a): collected into
the system so it can be re-run. asciinema (generated from golden transcripts)
and OBS (a one-off meeting video) are not chosen yet.

## 1. The ask

Derald: "record and collect the demo for our system. I don't think we have a
demo section, although a lot of my regression scripts looked like demos.
Perhaps demos is a class of regression scripts, or a new chapter in the
manual/site?" The first tenant is the walkthrough for an MIS faculty member
(the walkthrough's talk track and demo card, kept outside the tree), dry-run on Grimwood 2026-12-08.

## 2. Prior art found (more than expected)

There is no demo section anywhere a reader would look, but the tree already
holds two different ideas of "demo", and they disagree.

| What | Where | What it says a demo is |
| --- | --- | --- |
| Narrated tours | dottalkpp/data/scripts: mcc/mcc_demo.dts, workspace_multi_demo.dts, messaging_surface_demo.dts, stable_demo.dts, cdxdemo.dts | A read-only walkthrough that prints what it does. workspace_multi_demo.dts states a house rule: "It asserts NOTHING ... a demo that also carries assertions is a test that nobody maintains, and a green from it would be read as evidence when it was only narration." Each tour is PAIRED with the regression that really gates the behaviour (workspace_multi_regression.dts). |
| Repeatable demo harness, lane AIF-173 "repeatable-demos" (Oct 2026) | docs/maintenance/HANGMAN_REPEATABLE_DEMO_PLAN_V1.md; labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md line 52 | Four properties copied from the memo zoo: committed target, seeded and deterministic, shadow oracle, one-command runner that VERIFIES recorded counts. Ruled 2026-10-22: home is src/demos/ (named demos, not games). Ruled: consolidate the CATALOG, not the files; the search-map row "IS the catalog, no separate index by design" (AIF-082 6.8). src/demos/ was never created; hangman and chess are unbuilt. |
| Educational commands | developer manual section educational_and_demo_commands.md (MCC, CHRISTMAS, CANARY, BIBLETALK...) | Commands, not demos. Skeleton section, no prose. |
| Regression registry | src/cli/cmd_regression.cpp (9,360 lines, compiled in) | RegressionSpec = name, script, summary, in_default_suite, mints_catalog, validator. No kind or tag field. About 55 validators, each a C++ enum entry; a new graded spec needs a rebuild. HARVEST's summary mentions "holiday demos". |
| Manual anchor map | docs/manuals/anchors/manual_generation_anchor_map_v1.csv | 0 rows mention demo. |
| Site section matrix | tools/fullstack_docs/website_section_matrix_v1.csv | 0 rows mention demo. |
| Site repo | D:\dev\x64base-site | No demo, tour or walkthrough page. No recordings (.cast, .gif, .mp4). |

The faculty walkthrough itself is mixed media: Parts A and B are shell
commands (scriptable, with verified outputs), Part C runs in Access, SQL
Server Management Studio and DBeaver (GUI, not scriptable by a .dts), and the
BBS part needs an owner login.

## 3. What "gold standard" looks like elsewhere

Industry practice for demos that must not rot is executable documentation
with golden transcripts: Python doctest, Rust doctests, Mercurial's cram
tests, notebooks run in CI (nbval). The demo script is the single source.
CI replays it and compares the output to a committed golden transcript. The
docs render from the same script and transcript. Recordings are generated
from the script, not hand-captured, so the video can never disagree with the
docs.

That fits both house ideas at once: the demo itself stays pure narration (no
markers, as the house rule wants), and the grading lives outside it, as a
transcript compare (as AIF-173 wants). The verdict must not read as test
evidence, so it should say CURRENT or DRIFTED, never PASS or FAIL.

## 4. Options

**A. Demos become a kind of regression spec** (the coordinator's first idea).
Add demo entries to REGRESSION, explicit-run, graded by an exact-transcript
validator.
- Pros: reuses the runner and transcript capture that already exist; one place to run everything.
- Cons: breaks the written house rule (a green demo reads as evidence); every demo needs a C++ validator and a rebuild; the registry has no kind field, so demos would blur into specs in REGRESSION LIST and the curated counts; GUI parts cannot live there at all.

**B. A Demos chapter in the manual and a Demos page on the site, prose only.**
- Pros: cheapest; nothing in the engine or shell changes.
- Cons: rots. The walkthrough rehearsal itself proved this: two BBS READ gaps surfaced only because someone ran it (fixed in a7c5e4053). Nothing would catch the next drift.

**C. Demos as their own first-class kind, graded by golden transcript, rendered into the manual and site (recommended).**
1. Home: dottalkpp/data/scripts/demos/ for narrated .dts tours (shell-level demos); src/demos/ stays the AIF-173 home for compiled harnesses like hangman. One lane: extend AIF-173 rather than open a new number.
2. Each demo = a narrated .dts + a header block (title, audience, minutes, needs, paired regression specs, segments) + a committed golden transcript next to it.
3. Runner: tools/demos/run_demo.py (free, Python). It runs the shell on the .dts, normalizes volatile lines (build banner, timings, wscat ids, dates), diffs against the golden copy and says CURRENT or DRIFTED. Hook it into CTest as one test per demo, outside the curated regression count. No engine or shell change in phase 1. A shell verb (DEMO LIST / DEMO RUN) can come later if wanted; it would live in src/cli, not engine core.
4. Mixed media: a demo is split into segments. Shell segments are graded by transcript. External segments are graded by a script where one exists (the SQL Server trial balance can be a pwsh ODBC query that must return 14794.75 both sides) and are labelled MANUAL otherwise, with a dated screenshot. The label is honest, so nothing claims more than it checked.
5. Catalog: the demo headers are the source. The full-stack pipeline harvests them (step 2), the anchor map gets a DEMOS anchor (step 3), the manual build renders a Demos part with each demo's script, its transcript and its paired specs (step 4), and the site gets a Demos page with a section-matrix row tagged dynamic/automatic (step 5, reviewed by Derald in dev first). The portal search-map row points at the generated list instead of being hand-kept, which keeps the AIF-082 6.8 "one catalog" ruling.
6. Recording: generated from the golden transcript as an asciinema .cast file (open JSON-lines format) and played on the site with asciinema-player (Apache 2.0). The asciinema recorder itself runs on Linux and macOS, so on Grimwood it would run under WSL; PowerSession-rs (MIT) records the same format natively on Windows. A live screen video of the whole meeting, GUI parts included, would use OBS Studio (GPL, free).
- Pros: can't rot silently; keeps the house rule and the AIF-173 rulings; free tools only; follows the full-stack pipeline; the faculty walkthrough becomes the first tenant with almost no new writing (its demo card already has verified outputs).
- Cons: one more artifact kind to maintain; the volatile-line normalizer is the risky part (too loose hides drift, too strict cries wolf); GUI segments stay partly manual.

## 5. Recommendation

C. It costs about as much as A, avoids A's rule break and rebuilds, and fixes
B's rot. First slice (built 2026-12-09): dottalkpp/data/scripts/demos/erp_tour.dts
(the faculty walkthrough Parts A and B; scratch table under tmp/demos/erp_tour), its golden transcript, run_demo.py, one CTest,
and a pwsh check for the trial balance. Manual and site pages come in the next
full-stack run.

## 6. Questions for Derald

1. Which option (A, B or C)?
2. What does "record" mean here: (a) collect it into the system so it can be
   re-run, (b) a terminal recording people can replay on the site, or (c) a
   screen video of the actual meeting with an MIS faculty member? These are not exclusive;
   C covers (a) and (b), and (c) is OBS on the day.
3. OK to extend AIF-173 (repeatable demos) instead of claiming a new AIF?

## Sources

- asciinema 3.0 announcement: https://blog.asciinema.org/post/three-point-o/
- Windows discussion: https://discourse.asciinema.org/t/can-i-install-asciinema-on-windows/94
- PowerSession-rs: https://github.com/Watfaq/PowerSession-rs
- asciicast v3 format: https://docs.asciinema.org/manual/asciicast/v3/
