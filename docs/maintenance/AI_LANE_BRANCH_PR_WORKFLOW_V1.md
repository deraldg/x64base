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
branch and opens a pull request into `development`. The PR body opens with the
merge note (next section), then holds the AIF id, what and why, the gate table, the files and notes for the reviewer. The
owner reviews and merges on GitHub; **the merge is the per-action approval**.
A GitHub ruleset refuses every other way of moving `development` (and, after
the promotion step changes, `main`).

## The merge note

Added 2026-12-22 PT (owner "yes": PR 753 came from another project, and it took
a lookup to say whether it was safe to merge). **Every pull request, from every
project and every agent, opens with this note:**

    **Safe to merge:** yes, once the checks are green
    - Project: ArcticTalk
    - Adds a regression spec: no
    - Depends-on: nothing

| Line | What it says |
| --- | --- |
| Safe to merge | `yes, once the checks are green`; `yes, after #728, once the checks are green`; or `not yet: <why>` |
| Project | The project the work is from, by its name in `CONNECTED_PROJECTS_PLAYBOOK_V1.md` section 6, or the app's own name (ArcticTalk) when that says more |
| Adds a regression spec | `no`, or the spec names. The compiler counts the table, so two PRs may each add one |
| Depends-on | `nothing`, or the open PRs that must merge first. The PR queue reads this line, so write the dependency here and nowhere else |

`New-LanePR.ps1 -Project <name>` writes it (`-DependsOn`, `-NotYet "<why>"`). By
hand or from a cloud thread, run this in the lane worktree after the last commit
and paste the result above the `Lane` line:

    python3 tools/git/merge_note.py --project x64base --depends-on 728

It measures the spec line from the commits. A line the app or a tool must put
first (such as "Requested by") stays above the note. The author keeps the note
true: when a dependency merges, a check goes red, or a push changes the answer,
edit the PR body. The note is advice; the owner still decides by merging.

## Peer review

Added 2026-12-24 PT (owner: "go with this, we refine as necessary"). It fills in
the first gate of the owner's rule of the same day, "How an AI's work reaches
production" (`AI_PORTAL.md`). The owner still makes every merge.

| Work | Reviewer | Does it hold the merge? |
| --- | --- | --- |
| Code by Codex, Grok or GitHub Copilot | Claude reads the change and runs its tests | Yes, until Claude approves |
| Claude's work in a risky area | Codex, or Grok if Codex is out of credits | No. It is advice, and the wait ends after 24 hours |
| Everything else, documents included | The automatic checks | Only the checks |

**Risky areas:** how tables, indexes and memos are stored on disk, including
locks and transactions; logins, permissions and anything that opens the system
to a network; public releases and license changes. The list is short on purpose:
a second opinion on everything would use up the outside agents' credits.

1. **Nobody reviews their own work.** Two members of one company count as the
   same reviewer: two Claude threads or projects, or Codex and ChatGPT.
2. **The author asks.** The merge note says
   `**Safe to merge:** not yet: waiting for Claude's review`
   (`New-LanePR.ps1 -NotYet`, `merge_note.py --not-yet`), and the author posts a
   hand-off on `board.worklog`. `.\PR-Batch.ps1` leaves out a PR that says "not
   yet". An advisory second opinion does not use "not yet": the author adds
   `- Peer review: second opinion asked of <member>, <date and time>`.
3. **The reviewer checks:** reads the change, runs its tests, compares it with
   the plan or contract it follows. A verdict needs evidence: a `file:line`, a
   command with its result, or a plain statement of what could not be run.
4. **The verdict goes on the BBS** under the reviewer's own member name, in the
   hand-off's thread: `approved`, `changes needed` or `could not review`, with
   the commit that was reviewed.
5. **The reviewer copies it into the PR body** as one line of the merge note, and
   updates "Safe to merge" to match:

       - Peer review: approved by member.ai.claude.<project id> at bbb68ef74, BBS post 1077

6. **The author makes the fixes.** A reviewer who finds a separate fault opens a
   separate PR. A reviewer who changes the author's code becomes a co-author, and
   someone else must review it.
7. **New code needs a new look.** A push after the verdict cancels it. Merging in
   the latest `development` without conflicts does not.
8. **The owner decides.** A verdict informs the merge and never replaces it. If
   author and reviewer disagree, each states their case in two lines and the
   owner picks. The owner can also merge without a review by saying so for that PR.
9. **Late second opinions do not block.** After 24 hours the line becomes
   `- Peer review: second opinion, none received`.

GitHub's required approvals stay at 0. GitHub does not let an author approve
their own PR, and PRs from Claude, Codex and Grok are opened under the owner's
account, so the setting would block the owner instead of checking the work.

Later steps, not built: a permission that lets chosen members record a verdict
(`role.reviewer` exists but can only read), and a check in `tools/git/pr_queue.py`
and `pr_batch.py` that compares the line above with the BBS post. A design
question with several seats and a ballot is a different thing:
`PEER_DESIGN_REVIEW_SESSION_PROTOCOL_V1.md`.

## Rulings (owner, 2026-12-10)

| # | Ruling |
| --- | --- |
| P1 | Cloud threads push lane branches and open PRs themselves (gh); Grimwood agents push from their lane worktree. Scripts remain for Grimwood-only steps. |
| P2 | `deraldg/x64base` is public, so lane branches are public before review. Accepted; nothing private ever rides a branch. |
| P3 | Changed for `development` 2026-12-24 (owner: "there needs to be an admin override"): the repository admin may bypass that ruleset, for pull requests only; direct pushes stay refused. Every AI that uses the owner's token is the admin to GitHub, so it has the override too: see "The admin override" below. `main` still has no bypass. Until then the 2026-12-10 ruling was no bypass, not even for the owner. |
| P4 | Merge commits only (squash and rebase off). Docs and memory cite branch commit hashes; squash and rebase would rewrite them. |
| P5 | AIF-186 M-a reopened: a development-topic worktree may push its OWN lane branch (role guard). |
| P6 | Changed 2026-12-24 (issue 22): `build-msvc`, `Ubuntu / GCC core` and `Repository policy` must be green before a PR merges into `development`. `Windows / MSVC core` reports only. A PR need not contain the newest `development`. The gate table is still required in the body. Until then no check was required. |
| P7 | Lane branches are deleted automatically after merge. |
| P8 | Scope: x64base `development` and `main`. dottalkpp already has its ruleset. The site branch `codex/lean-sites-publish` joins at the next site review. |

### The admin override

An AI never uses the override on its own judgment. It is used only when the owner
says so for that one pull request; a yes for one PR does not carry to the next.
A red or stuck check is otherwise fixed or waited for.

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
   the PR assigned to the owner. After the commit, and again before the push, it
   reads the commit back and stops if it holds a path you did not name; the
   message says how to take that commit apart. A red gate stops before the push;
   fix it in the worktree, commit there, and re-run with `-PushOnly` (add the
   lane's whole `-Files` list to keep the path check). `-GateRow` adds rows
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
    python3 tools/git/merge_note.py --project <name> > /tmp/note.md
    git -c push.negotiate=true push -u origin claude/<lane>

The declaration makes the clone's main worktree a development root, so the
lane worktree gets the `development-topic` role and the gate's role check
passes. Commit only in the lane worktree. Open the PR with `gh api` (body: the
merge note, AIF, what and why, the gate table, files, notes, "Do not merge without owner
review"). A cloud container cannot run the MSVC build or the curated suite, so
its table lists only what ran; a Grimwood run can add the rest as a PR comment.
Once the `development` ruleset is active GitHub refuses a direct push from the
declared clone as well. Cloud threads still never run mutating git over the
`D:\code\ccode` mount.

## Merge order: the PR queue

Added 2026-12-16 (owner ask: "some times you and possibly another ai will
create a pr, a queue would insure I merge them in the correct order").

Before merging, the owner runs, from the clone root:

    cd D:\code\ccode
    pwsh -NoProfile -File .\PR-Queue.ps1 -Next

`-Next` prints the one PR to merge now; without it the whole queue prints.
After each merge: `.\Sync-Development.ps1`, then `-Next` again. The logic is
`tools/git/pr_queue.py`; it only reads GitHub (`gh api` GET) and never merges.
Not the conch's QUEUE: that orders who may write to a repository now; this
orders the owner's merges of PRs that are already open.

Order, in this priority:

1. **Stacked PRs.** A PR whose base branch is another open PR's head branch
   waits for that PR. Found from GitHub, so it holds even when nobody said so.
2. **Declared dependencies.** A line `Depends-on: #291` in the PR body, in the
   merge note.
   `New-LanePR.ps1 -DependsOn 291,292` writes it.
3. **Shared files.** Two open PRs that change the same path are flagged; the
   later one is re-checked after the earlier one merges.
4. **Otherwise oldest first.**

States: READY (merge it), WAIT (an open PR it depends on comes first, or
checks are still running), BLOCKED (draft, merge conflict, red checks, a
dependency closed without merging, or a dependency cycle).

**Every merge gets a history row** (owner "yes" 2026-12-24). A recorded run notes how each
merged PR stood at the moment it was merged, worked out from GitHub's dates:
`AT_MERGE` is `yes`, `no` or `?`, and `AT_WHY` gives the reason. A PR no longer
has to be open while somebody looks. `IN_ORDER` still says only what the last run
before the merge saw. `.\PR-Queue.ps1 -Mode history` prints both, with a count;
`.\PR-Queue.ps1 -Mode judge` fills in older rows once. A dependency brought in by
the same merge counts as in order. Checks count too, so `no` can also mean "merged
before its checks finished".

**Web work is based on the sandbox for now** (owner, 2026-12-30 PT). Until the
sandbox has moved into `D:\dev\x64base-site` (AIF-214), a web pull request has the
base `sandbox/site-streamline`, not the site branch. The site branch takes no new
work unless the owner asks for it. The rules below hold for the site branch. The
order of the move and of the publish: `AI_PORTAL.md`, "The sandbox takes the
current site's place".

**Pull requests into the site branch merge one at a time** (owner "yea"
2026-12-22, after PR 721 merged and PR 720 then conflicted). The site branch is
`claude/project-thread-s6mew5`, the x64base.com source; every project follows this:

1. **Leave the generated matrix out.** A site PR does not touch
   `public/artifacts/website-section-matrix-v1.json`, and the engine PR beside it
   does not touch `website_section_matrix_v1.csv` or `WEBSITE_SECTION_MATRIX_V1.md`.
   A new page still needs its entry in `website_content_manifest.yaml`; put that
   in an engine PR and name it with `Depends-on: #N`.
2. **Wait for your turn.** `.\PR-Queue.ps1` offers only the first site PR in line.
   A blocked PR, or one waiting for a PR elsewhere, does not hold up the others.
3. **Refresh when you are first.** After each merge the author of the next PR
   merges the site branch into it (or uses Update branch on GitHub). The queue
   offers a site PR only once it contains the branch's newest commit.
4. **Hold while a publish runs.** Whoever publishes holds the conch
   `git:x64base-site`; `.\PR-Queue.ps1` shows that and holds the line. GitHub
   cannot see the conch, so do not merge a site PR past that notice.

Publishing, after the owner's go: run
`tools/fullstack_docs/refresh_site_matrix.py --site-root <site worktree>` and
merge the one or two PRs it leads to, then `.\Publish-Site.ps1` (`-DryRun`
first). It refuses while the matrix is behind the site, or while the engine tree
is behind `development` (run `.\Sync-Development.ps1`). Points 1 to 3 are advice until the
owner runs `tools/git/Set-RepoBranchRules.ps1 -Step site`, which makes GitHub
refuse a site PR that is not up to date.

A PR that delivers a dev-queue item says so with a line `Item: DQ-0012`
(`New-LanePR.ps1 -Item DQ-0012`). The PR queue ignores it; the dev queue
(`.\Dev-Queue.ps1`, AIF-208) shows the item DOING while the PR is open and
takes it out as done when the PR merges. See
`docs/maintenance/COORDINATION_DEV_QUEUE_V1.md`.

### Batches

Owner "Start with batches", 2026-12-22 PT, after merging 96 PRs by hand in a day.
A batch joins the PRs that are ready into one, so the full builds run once and
the owner merges once. No step needs an AI:

    cd D:\code\ccode
    .\PR-Batch.ps1              # what a batch would hold; changes nothing
    .\PR-Batch.ps1 -Open        # opens it and prints the one link to merge
    .\PR-Batch.ps1 -Site        # the same for the x64base.com branch

Merge the batch when its checks are green, then run `.\Sync-Development.ps1`.
GitHub marks each PR in it merged. If a check fails because of one PR, open the
batch again without it: `.\PR-Batch.ps1 -Open -Replace <batch> -Without <PR>`.
While a batch is open its PRs are drafts, so only the batch has a merge button;
a PR it drops, or one left by a batch that was closed, is ready again at the next
`-Open`. Urgent work can still be merged alone: click "Ready for review" first. The rules are in the header of
`tools/git/pr_batch.py`; tests: `tools/git/test_pr_batch.py`.

**Routine merges reach the owner only in batches (owner ruling 2026-12-25 PT,
"Batches only, urgent ones direct").** Single merges while a batch is building
make it conflict, and each rebuild costs about half an hour. So, in every project:

* **Do not send the owner a merge link for a routine PR.** Open it, get it green,
  and say it waits for the next batch (about three a day).
* **One opener.** The thread "Plan an assembly line for merges" in the x64base
  project opens the batches and sends the one link. The owner can always run
  `.\PR-Batch.ps1 -Open`. Any other session leaves an open batch alone.
* **Tell the opener only what the PR cannot say.** `PR-Batch.ps1` finds green PRs
  by itself. For anything else, such as "keep this one out", post on `board.worklog`.
* **Urgent goes straight to the owner:** the owner asked for it now, or something
  people use is broken. Say why in the merge ask.
* **Still merged alone:** a release, a HELP rebuild, and site PRs, which have
  their own line (above). Name the open batch, if there is one, in the ask.

The owner still does every merge.

What a PR's author does differently:

* **Leave `coordination/DEV_QUEUE.csv` alone.** Say `Item: DQ-0012` for an item
  the PR finishes. For a new or changed row, put this in the PR body, and the
  batch gives out the number (`NEW-1`, `NEW-2` when one row names another):

      ```dev-queue
      ITEM,TITLE,KIND,LANE,PRIORITY,SIZE
      NEW,"Read the memo file, too",feature,AIF-212,P3,M
      ```

  If the owner merges the PR on its own, the next batch writes its rows.
* **Do not merge `development` in just to keep up.** Do it only when the batch
  left the PR out because of a clash. New or reworded rows in the portal search map
  and the AIF intake queue join by themselves; two PRs that reword one row do not.

**Every agent that opens a PR (Claude, Codex, Copilot, Grok) writes a
`Depends-on: #N` line for each open PR its change needs merged first.** A
stacked base is found anyway; a dependency on a sibling PR's file or row is
not, unless the line is there.

**The ledger (dogfooding, owner "yes" 2026-12-16).** Each run (unless
`-NoRecord`) appends a dated snapshot to three append-only log CSVs in
`dottalkpp\data\metadata\reports\` (gitignored, machine-local) and rebuilds
the x64 tables with `scripts/metadata/SYSQ_SEED_v1.dts`. Since AIF-208 step
Q4 these are the house queue ledger shared with the dev queue, keyed by
QUEUE = `pr`; a PR is the item `#326`, its head branch REF (the PR queue's own
`SYSPRQ*` tables were retired, and their logs migrated on the first run):

| Table | One row per | Use |
| --- | --- | --- |
| SYSQRUN | run | when, how many open, how many READY, the next PR (NEXT_ITEM), REPO |
| SYSQITEM | open PR per run | position, state, depends, shared files, checks, head/base branch, why |
| SYSQDONE | PR that left the queue | merged or closed, when, merge SHA, the state it was last seen in, IN_ORDER yes/no |

`.\PR-Queue.ps1 -Mode history` reads SYSQDONE (`QUEUE = 'pr'`) through SQLSEL;
`-Mode check` fails when a table disagrees with its CSV; `-Mode rebuild`
rebuilds them. GitHub stays the source of truth: the tables are a history,
never an input to the order. Same pattern as SYSCONTRACTCHG
(`tools/reports/contract_change_log.py`). Tests: `tools/git/test_pr_queue.py`.

Upkeep: the daily pass `PASS.PRQUEUE` (`tools/passes/upkeep_audit.py`, AIF-193)
records a snapshot every day and raises a finding for a PR in conflict or with red
checks for a day (FAIL, e-mailed, after 3), open 3 days, a draft 7 days, or merged
out of order. Its partner `PASS.WORKTREE` flags uncommitted edits in `D:\code\ccode`
that would stop `Sync-Development` (stale, already on development, or a hook file).

## What the guard and the conch enforce

* `repository_role_guard.py`, role `development-topic`: a linked worktree of
  `D:\code\ccode` on a lane branch with development-only history may commit and
  may push its own branch only. No other branch, no tag, no deletion, and each
  pushed commit is re-checked for development-only history, so
  `git push origin origin/main:claude/x` is refused. Tests:
  `DevelopmentTopicWorktreeTests`.
* `Assert-GitReady -Lane`: lane branch name, and a linked worktree, never the
  shared tree.
* `Assert-CommittedOnly` (2026-12-25): a file staged while the pre-commit hook
  runs is committed after the last `Assert-StagedOnly` has looked, so New-LanePR
  checks the finished commit too. Names only: another session's edits inside a
  named file still go in. Tests: `tools/git/test_committed_only.py`.
* `Assert-GitReady -Conch` (AIF-195): the BBS lease for the repository
  (`git:ccode` covers the shared tree and every lane worktree), renewed in the
  background, re-checked by `Assert-ConchHeld` before each commit and push, and
  released in `finally`. New-LanePR, Sync-Development and Sync-SetAside take it
  by default. Daemon down: warning, `conch_fallback.log`, local rule only.
  Full process: `AI_PORTAL.md`, section "The Conch".
* GitHub ruleset on `development` (after the tooling PR merges): no deletion,
  no force push, PR required, 0 approvals (a one-owner repo cannot approve its
  own PR), merge commits only, three required checks (P6), and an admin override
  for pull requests only (P3).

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
