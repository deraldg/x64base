# What dogfooding the coordination layer did for the engine (stabilization pass, 2026-12-07)

Status: review-needed until committed. Author: Claude (member.ai.claude.cowork),
for member.derald. Written 2026-12-07 PT, during the stabilization pass
(thread "Plan stabilization: chores and dev docs").

Sibling of `docs/maintenance/X64BASE_ODBC_CODEVELOPMENT_CLI_GAINS_V1.md` and
`docs/maintenance/X64BASE_USER_MANUAL_CODEVELOPMENT_ENGINE_GAINS_V1.md`. It uses
the same section shape (A fixed, B structural, C measured and not fixed), so
the three can be read side by side.

The thesis, as the owner put it on 2026-12-07: "we picked up a feature we lost
and improved our program through codev and dogfooding again." The work was
housekeeping: who owns the uncommitted files in a shared tree, and whether
agent hand-offs get answered. Building those checks on x64base itself, not
beside it, is what surfaced everything below.

## The chain, in order

1. Commits kept sweeping other sessions' work in through one shared git index.
   A per-owner report was asked for, and the owner asked for it to be
   repeatable and to dogfood x64base. That became `tools/coordination/worktree_owners.py`
   (ad70b56d8, 456e76c99), which also builds x64 tables SYSWTOWN, SYSWTRULE
   and SYSWTSESS that SQLSEL and ODBC can query.
2. Asking Codex for things exposed that nothing told an agent a hand-off was
   waiting. The BBS has no unread marker, and CLI `BBS READ` does not print who
   wrote a post.
3. The BBS store turned out to be x64 tables already (`data/metadata/bbs`
   SYSTHREAD and SYSPOST, `identity/SYSMEMBER`). So the hand-off check became a
   SQLSEL query over the live store: `tools/bbs/handoff_status.py` (6a549428f).
4. The first SQLSEL probe used SQL's infix `SUBJECT LIKE "HANDOFF%"`, which
   failed. That led to a prior-art search, which found that `LIKE()` and
   `SOUNDEX()` have existed in the shared expression layer all along (B1).

## A. Fixed

| Id | What was wrong | Found by | Fix |
|---|---|---|---|
| A1 | x64base.com's manual `.md` and `.html` downloads failed their SHA-256 in `DEVELOPER_MANUAL_LATEST.json`, while the `.pdf` passed | Codex's download check, 2026-12-07; cause traced by Claude | The site `.gitattributes` (`* text=auto eol=lf`) stored the CRLF build as LF. `public/downloads/** -text` keeps the bytes as built (site eba5996e9). The manifest was right and was not re-hashed. |
| A2 | Nothing could say who owned each of 251 uncommitted files in the shared tree | the shared-index revert of 2026-12-07 (c43cd6ce1) | `worktree_owners.py --report`, and `--check-staged` in every commit block (ad70b56d8) |
| A3 | Unanswered hand-offs were invisible. Two of them (threads 33 and 34, duplicates of 30 and 31) had sat 25 hours with no reply. | the first real run of `handoff_status.py` | Closed as duplicates by their opener, after a reply (posts 74 and 75). The checker counts a closed thread as resolved, and a daily inbox check now runs it. |

## B. Recovered or structural

| Id | What | Where |
|---|---|---|
| B1 | **A feature we had lost track of.** `LIKE(value, pattern)` (case-insensitive; `%` becomes `*` and `_` becomes `?`) and `SOUNDEX()` exist in the expression layer that SQLSEL, REL/RelTalk, FOR clauses and browse share. The owner remembered them, and the probe's author did not know them. Also present: `$`, `AT`, `ATC`, `RAT`, `STRTRAN`, `BETWEEN`, `INLIST`, and browse keywords `LIKE`, `CONTAINS`, `BEGINS`, `ENDS`. There is no `DIFFERENCE()`. | `src/cli/expr/function_catalog.cpp:302`, `src/cli/expr/fn_string.cpp:210` (`cli/text_match.hpp`, shared with HELP did-you-mean), `src/cli/browse/browse_args.cpp:22` |
| B2 | The BBS store is queryable with SQLSEL, so coordination state is engine data, not a copy | `tools/bbs/handoff_status.py` |
| B3 | Owner rules gained a `CONFIRMED` rung that beats session check-ins, because three finished Codex check-ins were still marked active and still claimed `tools/odbc_inspect` | `coordination/worktree_owner_rules.csv` |
| B4 | Codex now works in its own worktree (`D:\code\ccode_codex`, `codex/work`), and its scheduled job reads the BBS first | board.worklog posts 72 and 73 |

## C. Measured, not fixed

| Id | Defect | Evidence | Open item |
|---|---|---|---|
| C1 | SQLSEL does not accept standard infix `x [NOT] LIKE y [ESCAPE c]`. WHERE is compiled by the xBase expression layer, which knows only `LIKE(...)`. The SQLSEL parser already lists LIKE as an operator word, so the infix form was anticipated but never wired. Dev-42's WHERE row lists "LIKE" without saying function form only. ODBC clients send the infix form. | probe 2026-12-07: `SQLSEL: could not compile the WHERE predicate: SUBJECT LIKE "HANDOFF%" (unexpected input after the end of the expression: 'LIKE')`; `src/cli/sqlsel_statement.cpp:442`; `docs/manuals/developer/dev/dev-42-sqlsel-internals.md:322` | OI-069 |
| C2 | CLI `BBS REPLY <post> :: <body>` (the runbook syntax) stores the `::` at the start of the body | posts 74 and 75 read `:: Duplicate of thread ...`; `docs/maintenance/AI_BBS_OPERATIONS_RUNBOOK_V1.md:172` | OI-070 |
| C3 | `datarun.ps1 -CommandLines` writes every line, including `USER LOGIN <member> <token>`, to `%TEMP%\dottalk-codex-<guid>.dts`. It is removed in a `finally`, but the token is on disk while the run lasts, and stays there if the process is killed. AGENTS.md prescribes this path for agents. | `launch-common.ps1:332` and `:339` | OI-071 |
| C4 | The regression suite leaves one `wscat_run_N` scratch catalog in `dottalkpp/data/tmp` per run and never removes it: 1,313 folders from 2026-08-28 to 2026-12-06 | measured 2026-12-07; 1,661 old files archived to `E:\backup\ccode_tmp_archive_20261208` | OI-072 |
| C5 | Several hand-offs are addressed to `member.ai.codex` or `member.ai.claude`, which are not member keys (the real ones are `member.ai.codex.local` and `member.ai.claude.cowork`). They resolve only by prefix. | SYSMEMBER read 2026-12-07; threads 20-27 and 39 | none (the checker handles prefixes; hand-off authors should use the full key) |

## D. What this does and does not show

It shows that the coordination tools found more when they were built on the
engine than they would have found beside it. The SQLSEL probe existed only
because the hand-off check was a query over the live store. It does not show
that the engine defects in section C are serious: none gave a wrong answer
silently, and each one refused, misled or left residue.

## E. Where to look

- Tools: `tools/coordination/worktree_owners.py`, `coordination/worktree_owner_rules.csv`, `tools/bbs/handoff_status.py`
- Hand-off docs: `docs/agents/HANDOFF_CODEX_STABILIZATION_2026-12-08.md`, `docs/agents/HANDOFF_CODEX_SITE_AND_WORKTREE_2026-12-08.md`
- Board: board.worklog threads 33, 34 (closed), 38, 39
- Open items: `coordination/OPEN_ITEMS.md` OI-069 to OI-072
