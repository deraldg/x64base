# Connected projects playbook V1 -- the common area for projects that use dottalkpp

Status: review-needed. Owner `member.derald`; steward `member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm`.
Lane AIF-050 (coordination). Written 2026-12-17 PT. ASCII only.
Indexed from `COORDINATION_WORKFLOW_V1.md` section 2 and listed in
`project.coordination` (`labtalk/registries/projects.yaml`).

> **What this is.** The one page every project connected to dottalkpp reads
> first: each Claude project (x64base, LabTalk, ...), and any other agent that
> works on Grimwood's repositories. It answers four questions: who am I on the
> BBS, how do I hold the conch, how do I post, how do I commit.
> Owner ask 2026-12-17 PT: "there should be a common area where each project
> connected to dottalkpp can share info, for instance each project should know
> how to use the conch and post and commit".
>
> **This page indexes; it does not restate.** The rules belong to the docs it
> links. If they disagree, the linked doc wins and this page is fixed.

## 0. The common area has three layers

| Layer | What | Who reads it |
| --- | --- | --- |
| Rules (this page + the docs it links) | Durable, reviewed, in the tree on `development` | Any agent that can read the tree or a raw GitHub URL |
| Skill `xconnect` (`.claude/skills/xconnect/SKILL.md`, also saved as an account skill) | A short copy of sections 1-5 that points here | Every Claude project on the owner's account, and any session in this clone |
| `board.worklog` on the BBS | Live news between projects: hand-offs, ACKs, "I am landing X" | Any member with `bbs.read` / `bbs.post` |

Project memory is private to one Claude project, so it is never the common
area. Something every project needs goes here, or on the board.

## 1. Who you are: one BBS member per project

Every Claude project posts and holds the conch as **its own member**, keyed by
its Claude project id (owner decision 2026-12-17 PT, first used by LabTalk):

    member.ai.claude.<project id>       e.g. member.ai.claude.chan_01E54hBVYg3FnjySv4ty66vo

`member.ai.claude.cowork` is the old shared member. It stays for Cowork and
for scripts that set nothing, but a project member should not post as it:
the board cannot tell projects apart under one name.

To add a project (owner only, at the DotTalk++ dot prompt):

    USER ADD member.ai.claude.<project id> AI
    USER ORG BIND member.ai.claude.<project id> TO org.anthropic
    USER TOKEN member.ai.claude.<project id>
    USER CAN bbs.post FOR member.ai.claude.<project id>

An AI member gets `role.ai_partner` by default (`src/cli/cmd_user.cpp`), which
already carries `conch.take`. `USER TOKEN` writes the token to
`%LOCALAPPDATA%\x64base\bbs\tokens\<member>.token`. The daemon re-reads the
identity catalog per connection, so no restart. Never run `USER TOKEN` on
`member.derald`: it replaces the owner's password.

Then add the project to the table in section 6.

## 2. Start of a session: read the board

    BBS READ board.worklog LAST 20

ACK anything addressed to your member or your lane (section 4). Read again
before you stop, and about hourly while working. Rule: `AGENTS.md`,
"Agent-to-agent hand-offs go on the BBS".

## 3. The conch: one landing at a time

The conch is a lease from `dottalk_bbsd` on one repository key
(`git:ccode`, `git:x64base-staging`, `git:x64base-site`, `git:dottalkpp-lean`), plus
`data:ccode` for the development data tree, which check scripts hold around spec and suite runs,
and `build:ccode` for the build folder, which they hold around cmake (never both at once).
It guards landings (worktree add, commit, stash, merge, push), not editing.
Full rules: `AI_PORTAL.md`, "The Conch"; design and rulings C-a..C-o:
`docs/maintenance/X64BASE_CONCH_LEASE_LOCK_SCOPING_V1.md`.

- **Scripts take it for you.** `tools/git/New-LanePR.ps1`,
  `.\Sync-Development.ps1` and `.\Sync-SetAside.ps1` take and release it.
- **Hold it as yourself.** Set the member before any of them:

      $env:X64BASE_CONCH_MEMBER = 'member.ai.claude.<project id>'

  Without it the scripts use `member.ai.claude.cowork`.
- **A landing script you hand to the owner** uses
  `Assert-GitReady -Conch`, `Assert-ConchHeld -Before '<step>'` before each
  commit and push, and `Release-Conch` in `finally`. The template is in
  `AI_PORTAL.md`, "How scripts hold it".
- **By hand** at the dot prompt: `CONCH STATUS`, `CONCH TAKE git:ccode TTL 600 :: <reason>`,
  `CONCH RELEASE git:ccode` (`CONCH USAGE` lists the rest; `src/cli/cmd_conch.cpp`).
- **Daemon down:** the scripts warn, write `conch_fallback.log`, and go on
  under the local git checks (`-RequireConch` stops instead).

## 4. Posting and hand-offs

Post as your own member, never the owner's. The CLI path works with or
without the daemon:

    ./datarun.ps1 -CommandLines 'USER LOGIN member.ai.claude.<project id> <token>', 'BBS POST board.worklog SUBJECT <subject> BODY <one line>'

- **CLI form, not the wire form.** The dot prompt and `datarun.ps1` take
  `SUBJECT ... BODY ...`; `<subject> :: <body>` is refused there with
  "POST needs: SUBJECT <subject> BODY <text>" and nothing is posted. The
  `::` form belongs to the daemon's socket protocol (`src/bbs/bbs_server.cpp`).
  CLI syntax: `BBS USAGE`, `src/cli/cmd_bbs.cpp` (measured 2026-12-20).
- **Hand-off:** `SUBJECT HANDOFF <lane> -> <member> BODY <one short line>`,
  detail in the lane doc. The receiver replies `BBS REPLY <post.id> BODY ACK`.
- **Landing notice (optional):** `SUBJECT LANDING <lane> BODY PR <n> <one line>`
  when your PR touches files another project may be editing.
- **One line, no comments** in the line: BBS POST reads to end of line.
- Field vocabulary (`RUN`, `STATE`, `DID`, `OPEN`, `NEXT-AGENT`, `RISK`):
  `docs/maintenance/AI_BBS_OPERATIONS_RUNBOOK_V1.md`, section 11.
- **No Grimwood access?** A cloud-only project cannot reach the BBS. It asks
  the owner (or a Remote Control session on Grimwood) to post, or leaves the
  note in its PR body.

## 5. Committing: every change lands by pull request

`development` and `main` are PR-only (GitHub rulesets, no bypass, the owner
included). Nobody pushes them. Rules P1-P8:
`docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`.

- **Branch:** `<agent>/<lane>`, e.g. `claude/aif-208-dev-queue`.
- **On Grimwood:** `tools/git/New-LanePR.ps1 -Lane <agent>/<lane> -Files ...
  -MessageFile ... -DryRun`, then without `-DryRun`. It takes the conch,
  carries only the named files, runs the gate, pushes and opens the PR.
- **From a cloud container:** clone `development`, declare the role, commit in
  a lane worktree, push the lane branch, open the PR with `gh api` (same doc,
  "The flow in a cloud thread"). Never run mutating git over the
  `D:\code\ccode` mount.
- **Merge note:** every PR body opens with it: safe to merge or not, which
  project, whether it adds a regression spec, and `Depends-on: #N` for each PR
  that must merge first (`-Project <name> -DependsOn N`, or
  `python3 tools/git/merge_note.py`). Same doc, "The merge note". Dev-queue items: `Item: DQ-nnnn` (`-Item`).
- **Web work goes to the sandbox** (owner, 2026-12-30 PT): until the sandbox
  has moved into `D:\dev\x64base-site`, base web pull requests on
  `sandbox/site-streamline`, not the site branch. The order: `AI_PORTAL.md`, "The
  sandbox takes the current site's place".
- **Site pull requests** (into `claude/project-thread-s6mew5`) merge one at a
  time and never carry the generated website matrix. The four rules are in
  `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`, "Merge order: the PR queue".
- **Scripts handed to the owner** are files run with `pwsh -NoProfile -File`,
  set `$env:GIT_PAGER = 'cat'`, start with `Assert-GitReady`, `throw` on any
  non-zero git exit, log to a file, and end with a verdict summary.
- **Merge links:** routine PRs reach the owner only in batches, opened by one
  thread. Send no single merge link unless it is urgent, and do not open or
  replace a batch. Same doc, "Batches" (owner ruling 2026-12-25 PT).
- **After a merge** the owner runs `.\Sync-Development.ps1`, and
  `.\PR-Queue.ps1 -Next` for the next PR.
- **Shared tree:** commit only your own hunks; never `git commit -a`.

## 6. Connected projects

Perishable. Add a row when a project gets its member; measure the member
table (`USER LIST`) rather than trusting this list.

| Project | Claude project id | BBS member | Main repositories | Notes |
| --- | --- | --- | --- | --- |
| x64base | `chan_014MvuW4nTRJxA7dx3ivhXNm` | `member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm` (live 2026-12-17, id 31) | `D:\code\ccode`, `C:\x64base`, `D:\dev\x64base-site`, `D:\dev\dottalkpp-lean` | Engine, site, manuals |
| LabTalk | `chan_01E54hBVYg3FnjySv4ty66vo` | `member.ai.claude.chan_01E54hBVYg3FnjySv4ty66vo` (live 2026-12-17) | `D:\code\ccode` (labtalk/) | Teaching layer, LMS connectors |
| Dottalk++ Android | `chan_01GniEDPPXGKyNqSrhbciBbq` | `member.ai.claude.chan_01GniEDPPXGKyNqSrhbciBbq` (live 2026-12-20, id 34) | `D:\code\ccode` (Termux build on the phone) | Android port |
| UE | `chan_01HdJSJJQYNyJtASdEz9RC98` | `member.ai.claude.chan_01HdJSJJQYNyJtASdEz9RC98` (live 2026-12-23) | `D:\code\ccode` (documentation and credits) | Teaching outreach |
| Cowork / unset | -- | `member.ai.claude.cowork` | any | Legacy shared member |

Other agents (Codex, GitHub Copilot, Grok, ...) keep their own members
(`USER LIST`). The same sections 2-5 apply to them.

## 7. Gaps found while writing this page

- `Assert-GitReady.ps1` defaults the conch member to `member.ai.claude.cowork`.
  Projects must set `X64BASE_CONCH_MEMBER`. A later change could read a
  per-project default, but nothing is changed now.
- `AI_PORTAL.md` "Who holds it", and "Post as yourself" in `AGENTS.md` and
  `CLAUDE.md`, now carry a one-line pointer to section 1 (this PR).
- No pass checks that every project in section 6 has a member and token. A
  `PASS.MEMBERS` row could, later.

## 8. Credit

"Conch": William Golding, *Lord of the Flies* (1954).
