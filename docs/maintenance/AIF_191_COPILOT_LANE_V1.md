# AIF-191 -- Copilot Lane: PR Review, Development CI, BBS Inbox Bridge (V1)

Status: owner-approved scope 2026-12-10; C-b ruled yes and built; C-a, C-c..C-e open. Review needed.
Owner: `member.derald`. Steward: `member.ai.claude`. Worker:
`member.ai.copilot.github` (GitHub Copilot: the coding agent and code review;
org `org.github`). NOT `member.ai.copilot.microsoft`, which is Microsoft
Copilot, the hosted web assistant. Owner 2026-12-10: "copilot confusion - ms
copilot - github copilot"; the separate member was ruled the same day.
Claim: `coordination/aif/AIF-191.claim` (run claude-copilot-lane-20261210).

## Why

The owner pays for GitHub Copilot and asked to "put him to work" (2026-12-10).
Copilot's own first read-only pass of `development` found three things this
lane takes up: CI workflows target `main` only; the `development` Windows runs
of 2026-11-26 all failed; the Windows test step can fail without failing the
job. Branch-PR ruling P6 (`docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`)
deferred required status checks until the Windows CI build is green. This lane
is how it gets green.

## Decisions already made (owner, 2026-12-10)

1. Copilot reviews lane PRs automatically (part A).
2. Copilot owns a no-deadline development-CI lane (part B). When it is green,
   its check becomes the required status check that P6 deferred.
3. Copilot's read-only evidence report comes later (part D), not now.
4. Copilot follows the same branch-PR rule as every other AI: lane branch,
   PR into `development`, owner merges. Copilot PRs appear under the owner's
   login, like Grok's.

## Part A -- automatic Copilot review on lane PRs

Settings, done by the owner on github.com (an AI does not change repository
settings):

1. `deraldg/x64base` -> Settings -> Rules -> Rulesets -> open the existing
   `development` ruleset (or New branch ruleset, target branch `development`).
2. Under Branch rules, tick **Automatically request Copilot code review**.
   Leave **Review draft pull requests** off. Leave **Review new pushes** off at
   first (each re-review is billed; see cost).
3. Save. Confirm on the next lane PR that `Copilot` appears as a reviewer.

Cost: GitHub moved Copilot to usage-based billing in 2026 and code review is
priced well above one premium request. Check the allowance at
github.com/settings/billing before turning on Review new pushes. A review is
advice; it never replaces the gate table or the owner's merge.

## Part B -- development CI, green and required (Copilot's first assignment)

Measured 2026-12-10 (gh, read-only):

* `.github/workflows/ci.yml` and `build-windows.yml` trigger on `main` (and
  `dottalkpp-core`) only.
* Last `development` runs: eight `Build (Windows, MSVC + vcpkg)` runs on
  2026-11-26, all failed. `gh run view 45903623988` reports "This run likely
  failed because of a workflow file issue" and has no job log, so the failure
  is at workflow parse/start time, not in the compiler. Copilot finds out which.
* `build-windows.yml` step `Test (ctest)` has `continue-on-error: true`.

Done means: a workflow runs on push to `development` and on every PR into it;
its Windows build and ctest pass on a PR; a failing ctest fails the job; the
OI-024 decision-3 banner in each workflow still says what a green does and
does not mean. Then the owner adds that check as required in the
`development` ruleset (P6 closes).

### Part B, taken over by Claude (2026-12-22 PT)

GitHub Copilot's PR 23 was closed without changes. The owner's card of
2026-12-22 PT gave part B to Claude: Linux and Windows builds, reporting only
(DQ-0264, OI-061). What changed in the workflows:

* Both workflows run on push to `development` and on every PR into it.
* Windows checkout failed because tracked paths under `docs/messaging/apply`
  are longer than 260 characters; the jobs now set `core.longpaths` first.
* The demo tests need an index engine and the staged runtime in
  `dottalkpp/bin`. `build-windows.yml` has both and stages it; the index-free
  core builds no longer register them.
* The first runs found two breaks on `development`: the index-free build could
  not link `x64base_sqld`, and the golden table files still listed the `.dtx`
  files that DQ-0239 stopped creating beside FoxPro tables. Both are fixed.
* `build-windows.yml` builds the test programs as well, and a failing ctest
  now fails the job.

Nothing is required yet. Which check becomes required, and when, is still C-d.

### Papers-only pull requests skip the builds (owner "do it", 2026-12-22 PT)

A pull request into `development`, or a push to it, that changes only
documents, pictures, queue rows, project lists, website and manual tables, proof
transcripts or the boat company's folder no longer starts the three builds. The
`changes` job in both workflows runs `tools/ci/changed_lane.py`; the exact list
is `SAFE` in that file. One file off the list, or any doubt, runs the full set.
Pull requests into `main`, pushes to `main`, releases and manual runs are always
built.

* **Always run:** the `repository-policy` job, with the checks that read
  documents: `source_policy.py`, the recipe cards, and the generated format
  documents.
* **How the list was checked:** an LMDB build on Linux with every file on the
  list deleted; the PR that added each entry has the result.
* **The boat company** (`dottalkpp/data/systems/oregon_rain_forest`, owner "yes"
  2026-12-25 PT) is the only listed folder that ships in a package, DEVELOPMENT.
  No job this rule can skip publishes that package. Its own Python tests run on
  no GitHub job, with or without the builds.
* **A push to `development`** is compared with the last green run of the same
  workflow, not with the previous push. A newer push cancels the running build,
  so a page merged after an engine change would otherwise hide that change.
* **Once a day** a push gets the full build if none was green in the last 24
  hours. A nightly job was the first plan, but GitHub runs scheduled workflows
  from the default branch only, and that is `main` here.
* **A skipped build shows as Skipped**, which GitHub counts as passed, also for a
  required check. The reason is in the summary of the `What changed` job.

## Part C -- BBS inbox bridge (owner asked 2026-12-10: "he should daily check the bbs, can he"; ruled yes the same day)

Copilot runs on GitHub's machines and cannot reach `dottalk_bbsd`
(loopback on Grimwood). Built 2026-12-10 as
`tools/bbs/copilot_inbox_bridge.py` with the scheduled entry
`tools/bbs/copilot_inbox_bridge.ps1` (task "x64base Copilot BBS Bridge",
daily 21:30, after the 9 PM backup; a separate task so it does not touch the
AIF-190 backup script). State and log: `%LOCALAPPDATA%\x64base\bridge\`.
The first run recorded BBS post 136 as the baseline; nothing older is sent.

As built, differing from the proposal in two places:

* Only a post addressed to `member.ai.copilot.github` (or naming "GitHub
  Copilot") wakes him; posts for Microsoft Copilot never do. Worklog subject lines alone are held and ride along with the
  next wake, because each wake is a billed coding-agent session and a daily
  TRACKER-CHECK would otherwise wake him every night. Service members'
  (`member.svc.*`) routine threads are left out.
* Copilot's own relayed answers (`OUTSIDE member.ai.copilot.github`) are
  never sent back to him, so the bridge cannot loop.

A coding-agent session always opens a draft pull request. BACK therefore
reads both Copilot's comments on the inbox issue and the body and comments of
Copilot PRs that reference it; the owner closes such a PR unmerged when it
only carries an answer.

The plan as proposed:

1. Out: a step in the nightly Grimwood job (AIF-190's 9 PM task) reads
   `board.worklog` subjects and every post addressed to
   `member.ai.copilot.github`. If anything is new, it updates one standing
   issue "BBS inbox: Copilot" and assigns it to Copilot. Assignment is what
   starts a coding-agent session; quiet nights start nothing.
2. Back: Copilot answers in that issue (or in a PR). The next nightly run
   files the comment with `tools/bbs/relay_outside_ai.py` (verbatim under
   `docs/agents/outside/member.ai.copilot.github/`) and prints the pointer
   post, authored by the relayer, never as Copilot.
3. Guardrails: the repo is public (P2), so the job forwards only posts
   addressed to Copilot plus worklog subject lines, strips tokens and local
   paths, and never sends a credential to GitHub.

Prior art: `docs/ai-friendly/PSEUDO_CHAT_BOARD.md` (repo-side inbox, already
named in `.github/copilot-instructions.md`), `tools/bbs/relay_outside_ai.py`,
`docs/maintenance/PSEUDO_CHAT_RETURN_LANE_V1.md`.

## Part D -- evidence report (later)

Copilot's proposed read-only report (stale projections, PRs needing
attention, missing evidence). Not started; scoped after part B is green.

## Open rulings

| # | Question | Recommendation |
| --- | --- | --- |
| C-a | Review new pushes on, or first review only? | First review only until the bill is known. |
| C-b | Build part C as proposed? | RULED yes (owner 2026-12-10); built, see part C. |
| C-c | Does the Copilot inbox issue replace `PSEUDO_CHAT_BOARD.md` for Copilot? | No; the board stays the repo-side mirror, the issue is the wake-up. |
| C-d | Which check name becomes required? | The PR-triggered Windows build-and-test job, once three PRs in a row are green. |
| C-e | Does part B also run the house gates on the runner (OI-024 decision 3)? | Not in this lane; keep the banner. |

## Copilot's first assignment (paste-ready issue body, ASCII)

Posted as a GitHub issue assigned to Copilot, after the owner approves the
text. The live copy is the issue; this one is the record.

    Title: AIF-191 part B: CI runs on development and PRs into it; Windows green; ctest failure fails the job

    You are GitHub Copilot, the coding agent, working on deraldg/x64base.
    (Not Microsoft Copilot, the web assistant, which is the separate BBS member
    member.ai.copilot.microsoft. Your member is member.ai.copilot.github.)
    Lane: AIF-191 (docs/maintenance/AIF_191_COPILOT_LANE_V1.md, part B).

    Read first, in this order:
    1. AGENTS.md and .github/copilot-instructions.md (branch baseline, house rules)
    2. CLAUDE.md, section "Commit coordination + pre-push gate"
    3. docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md (rulings P1-P8)
    4. The banner at the top of each file in .github/workflows/

    House rules (not optional):
    - Work on a lane branch named copilot/aif-191-dev-ci, cut from development.
    - Open ONE pull request into development. Never push to development or main.
      Never touch main.
    - Nothing merges without the owner (member.derald). Do not request
      auto-merge.
    - Change only the files this task needs (.github/workflows/*.yml and, if
      required, the lane doc). No git add -A. No build trees or binaries.
    - ASCII only in every added line. No em-dashes; use -- and ->.
    - Keep the "WHAT A GREEN CHECK HERE MEANS" banner in every workflow you
      touch. It must stay true.
    - Put a gate table in the PR body: each check you actually ran, its
      result, and where it ran. Do not claim a green you did not run.

    The task:
    1. Find why the Build (Windows, MSVC + vcpkg) runs on development on
       2026-11-26 failed (example run 45903623988: "likely failed because of
       a workflow file issue", no job log). Say what the cause was in the PR.
    2. Make CI run on push to development and on pull_request into
       development, in addition to main. Keep workflow_dispatch.
    3. In build-windows.yml remove continue-on-error from the Test (ctest)
       step so a failing test fails the job. If a test fails as a result,
       report which one and why in the PR; do not disable or skip it.
    4. Get the Windows build and ctest green on your PR. If a fix needs engine
       source changes, stop and describe them in the PR instead of making
       them; that is a separate lane.
    5. In the PR body, name the exact check (workflow / job) you recommend the
       owner make a required status check for development (ruling P6).

    Done means: the PR shows a green Windows build and ctest triggered by the
    PR itself, the failing-test path fails the job, and the body has the gate
    table and the cause of the November failure.

    Hand-off: when the PR is open, comment on this issue with its link. The
    owner's agents mirror that to the BBS (board.worklog) as
    "HANDOFF AIF-191 -> member.derald".

## Hand-off and record

* BBS: `HANDOFF AIF-191 -> member.ai.copilot.microsoft` was posted as post
  137 on `board.worklog` (issue 22, 2026-12-10) under the wrong member; a
  correcting reply names `member.ai.copilot.github`. Copilot cannot ack on the BBS until part C exists; the issue
  comment is its ack.
* Branch-PR P6 revisit lives here until the required check is set.
