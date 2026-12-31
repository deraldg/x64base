# SOAK EVIDENCE -- the runs a promotion actually stands on

Promotion doctrine says a spec enters the default suite on **two green runs on a
build nobody changed anything on**. Until 2026-09-08 nothing checked that. It was
enforced by whoever was promoting remembering to look, and on that day it came
within one edit of not being enforced at all: two green VARCHARRESET runs were
taken either side of a one-line string change, and only a deliberate third run on
an unchanged build made the soak real. Nobody would have known.

`tools/staging/check_soak_evidence.py` now reads this file whenever a spec's
`in_default_suite` flag flips false -> true in `src/cli/cmd_regression.cpp`, and
HARD-BLOCKS the commit unless this file carries **two or more rows for that spec
whose BANNER strings are byte-identical** and whose verdicts read PASS.

## WHAT THE BANNER IS, AND WHY IT IS THE RIGHT THING TO QUOTE

The engine prints it at startup, and every capture already contains it:

    dottalk++ v0.6 (2026-09-08, 8885ab99 dirty)  (Sep 08 2026 15:23:52)

It carries the version, the **commit hash**, the **dirty flag** and the **build
timestamp**, and it is written by the binary under test rather than by a tool
making claims about itself. Two runs whose banners are byte-identical were run
against the same build of the same tree. Two runs whose banners differ were not,
whatever anyone believes about the change between them.

## WHAT THIS CANNOT DO, STATED SO NOBODY READS MORE INTO A GREEN GATE

**It cannot prove a run happened.** Captures live in gitignored `tmp/`, so the
gate never sees them; these rows are transcribed by a person. What it *does* is
force the provenance to be written down and then check it for consistency --
which converts "I remembered to compare the build stamps" into a comparison the
gate performs and cannot forget. Transcribing a banner you did not observe is
falsifying evidence, not defeating a check.

**Copy the banner out of the capture file. Do not type it from memory.** The
rows below were taken with `grep` from `tmp/varreset2.txt` and
`tmp/varreset3.txt` rather than reconstructed.

## THE FLIP COMMIT'S OWN ORDERING (measured 2026-09-23, SQLMODE_SMOKE)

A default-suite flip moves numbers the SITE publishes (`in_default_suite`,
the oracle default/explicit split), and `check-site-artifacts` HARD-blocks a
commit whose tree disagrees with the published artifacts. So the site
re-derive is a PRECONDITION of the flip commit, not a follow-up: the
SQLMODE_SMOKE promotion commit was blocked exit 2 with check-soak-evidence
itself already PASSING, and could not exist until both artifacts were
re-derived in the site tree. The re-derive necessarily stamps the flip
commit's PARENT (the flip is uncommitted at derive time); the gate treats
exactly that -- facts current, provenance one behind -- as advisory.
Promotion order, in full: preconditions (mutation proof, review, soak) ->
rows here -> flag flip in the working tree -> rebuild + REGRESSION ALL off
the dirty tree -> site derive against this tree -> flip commit -> site
commit.

## ROWS

| SPEC | BANNER | VERDICT | RECORDED |
|---|---|---|---|
| VARCHARRESET | dottalk++ v0.6 (2026-09-08, 8885ab99 dirty)  (Sep 08 2026 15:23:52) | PASS 15/15 | 2026-09-08 |
| VARCHARRESET | dottalk++ v0.6 (2026-09-08, 8885ab99 dirty)  (Sep 08 2026 15:23:52) | PASS 15/15 | 2026-09-08 |
| SQLSEL_PARALLEL | dottalk++ beta 1.b, c559013d  (Sep 22 2026 17:46:44) | PASS 5/5 pairs, clamp, 3/3 declines | 2026-09-22 |
| SQLSEL_PARALLEL | dottalk++ beta 1.b, c559013d  (Sep 22 2026 17:46:44) | PASS 5/5 pairs, clamp, 3/3 declines | 2026-09-22 |

VARCHARRESET's rows are recorded **after** its promotion (50b85c3b4), which this
gate did not exist to guard. They are the genuine banners of the second and third
soak runs, read out of the capture files, and they are here so the first spec the
gate protects is not also the first spec with no history in it. A third run --
`Sep 08 2026 15:13:56`, also PASS -- is deliberately NOT listed: it was the first
green, on a different build, and listing it would imply the soak rested on three
matching runs when it rested on two.

SQLSEL_PARALLEL's banners were transcribed from the operator's console
transcripts of 2026-09-22 (the banner prints to the console, not into the
spec's routed .alt capture), both showing the identical string above: the
first run immediately after the c559013d rebuild, the second an explicit
`REGRESSION RUN SQLSEL_PARALLEL` minutes later with nothing changed. The
spec's FIRST green -- also PASS -- was on build e88408bb and is deliberately
NOT listed, the VARCHARRESET rule applied: a different build is not soak.

| METAREPORT | dottalk++ beta 1.b, 632c737a  (Sep 22 2026 20:44:51) | PASS 8/8 blocks | 2026-09-23 |
| METAREPORT | dottalk++ beta 1.b, 632c737a  (Sep 22 2026 20:44:51) | PASS 8/8 blocks | 2026-09-23 |

METAREPORT's run 2 banner was transcribed directly from the operator's
console paste of 2026-09-23. Run 1's banner line was cut from the paste;
its identity is pinned by run 2's own datarun header, which staged the
SAME exe ('built 405 min ago', newest candidate unchanged) seconds after
run 1 completed -- recorded as a derivation, not a reconstruction. Both
runs carried the post-632c737a4 CDX INFO honesty note in MR-P1/P2 and
graded 8/8. Earlier greens (2026-09-22, incl. the 8bd/2b78-era builds)
are deliberately NOT listed: different builds are not soak.

| SQLMODE_SMOKE | dottalk++ beta 1.b, 648a7a3e  (Sep 23 2026 04:38:55) | PASS 2/2 oracle, 3/3 blocks, 4/4 cursors | 2026-09-23 |
| SQLMODE_SMOKE | dottalk++ beta 1.b, 648a7a3e  (Sep 23 2026 04:38:55) | PASS 2/2 oracle, 3/3 blocks, 4/4 cursors | 2026-09-23 |

SQLMODE_SMOKE's two banners were BOTH transcribed directly from the
operator's console of 2026-09-23 -- the two soak runs ran back-to-back
with nothing changed between them, on the exe built at 04:38:55 (the
post-back-out restore build of commit 648a7a3e; no rebuild happened at
any point in the block). The same session's earlier runs on this same
build are deliberately NOT counted as soak rows: the baseline green
preceded the mutation proof, and the three mutation FAILs sat between
it and these two greens with the script restored by git checkout each
time -- only the final two runs, on the tracked script with nothing
changed, are the soak.

| NULL_INDEX | dottalk++ beta 1.b, a5c14ecc  (Nov 30 2026 05:48:12) | PASS 31/31 markers | 2026-11-30 |
| NULL_INDEX | dottalk++ beta 1.b, a5c14ecc  (Nov 30 2026 05:48:12) | PASS 31/31 markers | 2026-11-30 |
| NULL_CONVERT | dottalk++ beta 1.b, a5c14ecc  (Nov 30 2026 05:48:12) | PASS 30/30 markers, 4/4 refusal fragments | 2026-11-30 |
| NULL_CONVERT | dottalk++ beta 1.b, a5c14ecc  (Nov 30 2026 05:48:12) | PASS 30/30 markers, 4/4 refusal fragments | 2026-11-30 |
| NULL_INX | dottalk++ beta 1.b, a5c14ecc  (Nov 30 2026 05:48:12) | PASS 19/19 markers, 3 INDEXSEEK, 2 refusals | 2026-11-30 |
| NULL_INX | dottalk++ beta 1.b, a5c14ecc  (Nov 30 2026 05:48:12) | PASS 19/19 markers, 3 INDEXSEEK, 2 refusals | 2026-11-30 |
| FORMULA_MARKERS | dottalk++ beta 1.b, a5c14ecc  (Nov 30 2026 05:48:12) | PASS 12/12 markers, refusal text | 2026-11-30 |
| FORMULA_MARKERS | dottalk++ beta 1.b, a5c14ecc  (Nov 30 2026 05:48:12) | PASS 12/12 markers, refusal text | 2026-11-30 |

The eight AIF-169 rows above were read out of the capture files
dottalkpp/data/tmp/s1_*.txt and s2_*.txt (datarun writes the banner into
the capture), not transcribed from memory. Build a5c14ecc9 was rebuilt
once at 05:48:12 local and nothing changed between run 1 and run 2; the
curated suite ran 34/34 on the same build between them, and the L3
isolation arm read 6/6 before and after every run. Earlier greens --
the b1/b2/b3 runs of 2026-11-29/30 on builds stamped 6cacc107 -- are
deliberately NOT listed: different builds are not soak. Owner chose
"Promote all four" on the decision card, 2026-11-30.

| X64NULLASSERT | dottalk++ beta 1.b, 0c098c84  (Nov 30 2026 06:03:08) | PASS 22/22 markers | 2026-11-30 |
| X64NULLASSERT | dottalk++ beta 1.b, 0c098c84  (Nov 30 2026 06:03:08) | PASS 22/22 markers | 2026-11-30 |

The two X64NULLASSERT rows were read out of dottalkpp/data/tmp/x1_nla.txt
and x2_nla.txt, run back to back on build 0c098c845 with nothing changed;
the curated suite had run 38/38 on the same build just before. The L3
isolation arm read 6/6 before and after both runs. Owner said "yes" to
the soak and promotion, 2026-11-30.

| DOTSCRIPT_ARRAY_ASSIGN | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 32 markers and 17 message blocks | 2026-12-30 |
| DOTSCRIPT_ARRAY_ASSIGN | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 32 markers and 17 message blocks | 2026-12-30 |
| DOTSCRIPT_FUNC | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 44 markers and 11 message blocks | 2026-12-30 |
| DOTSCRIPT_FUNC | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 44 markers and 11 message blocks | 2026-12-30 |
| DOTSCRIPT_NEST | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 24 markers and 3 message blocks | 2026-12-30 |
| DOTSCRIPT_NEST | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 24 markers and 3 message blocks | 2026-12-30 |
| DOTSCRIPT_ARRAY_CALLS | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 18 markers and 4 message blocks | 2026-12-30 |
| DOTSCRIPT_ARRAY_CALLS | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 18 markers and 4 message blocks | 2026-12-30 |
| DEFPROMO | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 29 markers and 18 message/list blocks | 2026-12-30 |
| DEFPROMO | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 29 markers and 18 message/list blocks | 2026-12-30 |
| DOTSCRIPT_UNCLOSED_BLOCKS | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 9 markers, 8 message blocks and the stop | 2026-12-30 |
| DOTSCRIPT_UNCLOSED_BLOCKS | dottalk++ beta 1.e, 00c18304  (Dec 30 2026 19:07:42) | PASS 9 markers, 8 message blocks and the stop | 2026-12-30 |

The twelve DotScript 1.0 rows above were read from the console captures of two explicit
REGRESSION RUN passes on Linux, each spec in its own process, with VERSION printed by the
same process first. The wsl-lean build of clean development 00c18304c2 did not change between
the runs. The L3 catalog isolation arm read 6/6 before and after every run. Owner approved
the promotion on 2026-12-30; merging still waits for the owner's Windows green runs of these
six specs. DOTSCRIPT_ERRPROBE stays explicit-run because its Phase 2 deliberately leaves
STOP_ON_ERROR on.
