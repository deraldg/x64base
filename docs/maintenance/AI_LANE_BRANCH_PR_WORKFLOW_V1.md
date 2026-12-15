# AI Lane Branch-and-PR Workflow v1

Status: owner-ruled 2026-12-10 (rulings P1-P8, all as recommended). Review needed.
Owner: `member.derald`. Lane: AIF-082 (repository role contract).
Origin: Grok's dottalkpp.com refresh (deraldg/dottalkpp PR #1, AIF-107 G6) --
a lane branch, a PR whose body carries the gate table, and a GitHub ruleset
that refuses direct pushes to `main`. The owner asked for the same pattern in
the engine tree.

## The rule in one paragraph

Every AI lane works on its own branch, `<agent>/<lane>`, in its own linked
worktree, cut from `origin/development`. When the lane is ready it pushes that
branch and opens a pull request into `development`. The PR body holds the AIF
id, what and why, the gate table, the files and notes for the reviewer. The
owner reviews and merges on GitHub; **the merge is the per-action approval**.
A GitHub ruleset refuses every other way of moving `development` (and, after
the promotion step changes, `main`).

## Rulings (owner, 2026-12-10)

| # | Ruling |
| --- | --- |
| P1 | Cloud threads push lane branches and open PRs themselves (gh); Grimwood agents push from their lane worktree. Scripts remain for Grimwood-only steps. |
| P2 | `deraldg/x64base` is public, so lane branches are public before review. Accepted; nothing private ever rides a branch. |
| P3 | No bypass on the `development` ruleset, not even for the owner. Every AI that uses the owner's token is the admin to GitHub, so an owner bypass would be theirs too. |
| P4 | Merge commits only (squash and rebase off). Docs and memory cite branch commit hashes; squash and rebase would rewrite them. |
| P5 | AIF-186 M-a reopened: a development-topic worktree may push its OWN lane branch (role guard). |
| P6 | No required status checks yet; the gate table in the body is the evidence. Revisit once the Windows CI build is green. |
| P7 | Lane branches are deleted automatically after merge. |
| P8 | Scope: x64base `development` and `main`. dottalkpp already has its ruleset. The site branch `codex/lean-sites-publish` joins at the next site review. |

## Branch names

`<agent>/<lane>`: one slash at least, lower case, the AIF id first when there
is one. Examples: `claude/aif-187-ollama-rulings`, `codex/mw-0-memo-write`,
`grok/g6-refresh-20261208`, `endian/dbf-header`. Reserved, refused by the
guard: `main`, `development`, `codex/work`, `promote/*`, `promotion/*`.
`is_lane_branch_name()` in `tools/staging/repository_role_guard.py` and
`Test-LaneBranchName` in `tools/git/Assert-GitReady.ps1` are the same rule.

## The flow on Grimwood

1. Edit as usual (the shared tree is fine for editing).
2. Land with `tools/git/New-LanePR.ps1`, dry run first:

       cd D:\code\ccode
       pwsh -NoProfile -File .\tools\git\New-LanePR.ps1 -Lane claude/aif-187-ollama-rulings -Aif AIF-187 -Files docs/maintenance/X.md,labtalk/registries/projects.yaml -MessageFile $env:TEMP\aif187_msg.txt -DryRun

   Then the same line without `-DryRun`. It takes the conch, creates the lane
   worktree under `D:\code\ccode.worktrees\` from `origin/development`, copies
   ONLY the named files, commits (the managed hooks run the role guard and
   `prepush_gate.py`), builds the gate table, pushes the lane branch and opens
   the PR assigned to the owner. A red gate stops before the push; fix it in
   the worktree, commit there, and re-run with `-PushOnly`. `-GateRow` adds rows
   the gate cannot produce (MSVC build, REGRESSION CURATED SUITE, WSL build),
   and they appear only when the lane really ran them.
3. The owner reviews and merges (merge commit).
4. Sync the shared tree:

       cd D:\code\ccode
       pwsh -NoProfile -File .\Sync-Development.ps1 -RemoveLane claude/aif-187-ollama-rulings -DryRun

   then without `-DryRun`. It clears only the local copies that are
   byte-identical to what arrived, fast-forwards, and removes the merged lane
   worktree. Anything that differs is listed and nothing changes.
   When the differing paths are another lane's uncommitted edits (unlanded
   intake rows, held engine edits), run instead:

       pwsh -NoProfile -File .\Sync-SetAside.ps1 -DryRun

   then without `-DryRun`. Both sync scripts sit in the clone root beside
   `datarun.ps1` as thin wrappers; the logic and its notes live in
   `tools/git/`. It test-merges each such file first (stops with
   nothing changed if any would conflict), backs them up to `%TEMP%`, stashes
   only them, runs Sync-Development, and re-applies them on top. The edits
   stay uncommitted for their own lanes to land.

Engine lanes that build in their own worktree are welcome to; the gate rows
must then say which tree was built.

## The flow in a cloud thread

Measured 2026-12-10 on this very change: the full `prepush_gate.py` runs green
in a cloud container when the lane is a linked worktree of a declared clone.

    git clone --depth 1 --single-branch --branch development https://github.com/deraldg/x64base ~/x64base
    git -C ~/x64base config --local x64base.role development
    git -C ~/x64base worktree add -b claude/<lane> ~/lane-wt origin/development
    cd ~/lane-wt                      # edit, then commit here
    python3 tools/git/pr_gate_table.py --base origin/development > /tmp/gate.md
    git -c push.negotiate=true push -u origin claude/<lane>

The declaration makes the clone's main worktree a development root, so the
lane worktree gets the `development-topic` role and the gate's role check
passes. Commit only in the lane worktree. Open the PR with `gh api` (body: AIF,
what and why, the gate table, files, notes, "Do not merge without owner
review"). A cloud container cannot run the MSVC build or the curated suite, so
its table lists only what ran; a Grimwood run can add the rest as a PR comment.
Once the `development` ruleset is active GitHub refuses a direct push from the
declared clone as well. Cloud threads still never run mutating git over the
`D:\code\ccode` mount.

## What the guard and the conch enforce

* `repository_role_guard.py`, role `development-topic`: a linked worktree of
  `D:\code\ccode` on a lane branch with development-only history may commit and
  may push its own branch only. No other branch, no tag, no deletion, and each
  pushed commit is re-checked for development-only history, so
  `git push origin origin/main:claude/x` is refused. Tests:
  `DevelopmentTopicWorktreeTests`.
* `Assert-GitReady -Lane`: lane branch name, and a linked worktree, never the
  shared tree.
* `Assert-GitReady -Conch` (AIF-195): the BBS lease for the repository
  (`git:ccode` covers the shared tree and every lane worktree), renewed in the
  background, re-checked by `Assert-ConchHeld` before each commit and push, and
  released in `finally`. New-LanePR, Sync-Development and Sync-SetAside take it
  by default. Daemon down: warning, `conch_fallback.log`, local rule only.
  Full process: `AI_PORTAL.md`, section "The Conch".
* GitHub ruleset on `development` (after the tooling PR merges): no deletion,
  no force push, PR required, 0 approvals (a one-owner repo cannot approve its
  own PR), merge commits only, no bypass.

## Promotion to main

`main` and `development` are unrelated histories, so no PR from `development`
into `main` can exist. Promotion keeps the staging overlay
(`PROMOTION_PROCESS.md` section 5); its push becomes a `promotion/YYYY-MM-DD`
branch in `C:\x64base` and a PR into `main` with the staging gates as the
body. The role guard's `staging-promotion` role permits exactly that branch
(`staging_promotion_role`). The `main` ruleset is added once that section is
merged.

## Codex

Codex works only in its own worktrees on `codex/*` lane branches and opens PRs.
It never stages in the shared `D:\code\ccode` index. `D:\code\ccode_codex` on
`codex/work` stays local-only as ruled on 2026-12-08.

## Credit

The pattern is Grok's (member.ai.grok.xai), from deraldg/dottalkpp PR #1,
2026-12-10. Pull requests, rulesets and `gh` are GitHub's.
