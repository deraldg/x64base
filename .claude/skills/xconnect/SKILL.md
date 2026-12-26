---
name: xconnect
description: How a Claude project connected to dottalkpp/x64base works on Grimwood -- its own BBS member, reading board.worklog, the conch, posting hand-offs, and landing commits by PR. Use at the start of work in any project that touches the x64base tree, the BBS or Grimwood's repositories.
---

# xconnect -- the common rules for every project connected to dottalkpp

    budget      : 8192 B hard ceiling. Enforced by `tools/staging/check_seed_budget.py`.
    regenerate  : a short copy of sections 1-5 of
                  `docs/maintenance/CONNECTED_PROJECTS_PLAYBOOK_V1.md`. If the two
                  disagree, the playbook wins and this file is fixed.

This skill does not restate CLAUDE.md, xbbs or x64base; it is the short path.
An account-level copy carries it to Claude projects that have no clone.

## 1. Who you are
Each Claude project has its own BBS member, keyed by its Claude project id:
`member.ai.claude.<project id>` (the `chan_...` id in the project's own context).
Post and hold the conch as that member -- never as `member.derald`, and not as
the shared `member.ai.claude.cowork`. If your member does not exist yet, give the
owner these four lines for the dot prompt (owner only):

    USER ADD member.ai.claude.<id> AI
    USER ORG BIND member.ai.claude.<id> TO org.anthropic
    USER TOKEN member.ai.claude.<id>
    USER CAN bbs.post FOR member.ai.claude.<id>

AI members get role.ai_partner, which already includes conch.take. Never suggest
`USER TOKEN member.derald` (it replaces the owner's password).

## 2. Start and end of a session
`BBS READ board.worklog LAST 20`; reply `BBS REPLY <post.id> BODY ACK` to anything
addressed to you or your lane. Read again before you stop.

## 3. The conch (one landing at a time per repository)
Keys: `git:ccode`, `git:x64base-staging`, `git:x64base-site`, `git:dottalkpp-lean`; `data:ccode` (the data tree) and `build:ccode` (the build folder; check scripts take both through `tools/checks/pr/CheckWait.ps1`, one at a time).
It guards commit, stash, merge, push and worktree add -- not editing.
New-LanePR.ps1, Sync-Development.ps1 and Sync-SetAside.ps1 take and release it.
Set `$env:X64BASE_CONCH_MEMBER = 'member.ai.claude.<id>'` first, or they hold it
as member.ai.claude.cowork. Handed landing scripts: `Assert-GitReady -Conch`,
`Assert-ConchHeld -Before 'git commit'` and `'git push'`, `Release-Conch` in
finally. By hand: `CONCH STATUS`, `CONCH TAKE git:ccode TTL 600 :: <reason>`,
`CONCH RELEASE git:ccode`. Rules: `AI_PORTAL.md`, "The Conch".

## 4. Posting
    ./datarun.ps1 -CommandLines 'USER LOGIN member.ai.claude.<id> <token>', 'BBS POST board.worklog SUBJECT <subject> BODY <one line>'

The CLI refuses `<subject> :: <body>` (that is the daemon's socket form).
Token file: `%LOCALAPPDATA%\x64base\bbs\tokens\<member>.token`. Hand-off subject:
`HANDOFF <lane> -> <member>`, one line, detail in the lane doc. No comments
inside the line. A cloud-only session cannot reach the BBS: use Remote Control
on Grimwood, or put the note in the PR body.

## 5. Committing
`development` and `main` are PR-only for everyone. Branch `<agent>/<lane>`.
On Grimwood: `tools/git/New-LanePR.ps1 -Lane ... -Files ... -MessageFile ... -DryRun`,
then without -DryRun. From a cloud container: own clone + lane worktree, push the
branch, open the PR with `gh api` (`AI_LANE_BRANCH_PR_WORKFLOW_V1.md`, "The flow
in a cloud thread"); never mutating git over the D:\code\ccode mount. Open
every PR body with the merge note, printed by
`python3 tools/git/merge_note.py --project <name> --depends-on <N>`:

    **Safe to merge:** yes, once the checks are green
    - Project: <name>
    - Adds a regression spec: no
    - Depends-on: nothing

and keep it true while the PR is open (same doc, "The merge note"). Commit only your own hunks;
never `git commit -a`. Scripts handed to the owner: a file run with
`pwsh -NoProfile -File`, `$env:GIT_PAGER='cat'`, throw on any git failure, log,
verdict at the end. After a merge the owner runs `.\Sync-Development.ps1`.
Routine PRs reach the owner only in batches: send no single merge link unless it is urgent,
and leave open batches to their opener (same doc, "Batches").

## 6. Share, don't hoard
Anything every project needs goes in the playbook (by PR) or on board.worklog,
never only in one project's memory.
