# Repository Role and Promotion Contract v1

Status: source-defined, mechanically guarded.
Declared by: x64base maintainer.
Effective: 2026-07-27.
Owner: `member.derald`.
Amended 2026-12-06 (dev-39, owner ruling "fix them in the dev-39 commit"):
rules 7-8 now describe the single overlay lane that has carried engine source
since 2026-09-12; Tag Convention rules 2 and 4 and a note under rule 10 record
the measured release-tag practice (cut on `main` in `C:\x64base`). Review
needed.

## Purpose

Prevent development work, sterilized publication staging, and the public
snapshot from being mistaken for interchangeable Git worktrees or branches.

## Canonical Roles

| Location | Required branch | Role | Permitted remote branch |
| --- | --- | --- | --- |
| `D:\code\ccode` | `development` | Sole development and authoring authority | `development` only |
| `C:\x64base` | `main` | Sterilized publication staging | `main` only |
| `D:\dev\x64base-site` | `claude/project-thread-s6mew5` | Website source tree (the dev folder); the current site is to be retired and the sandbox moves in here (owner, 2026-12-30) | `claude/project-thread-s6mew5`; site lane branches by pull request |
| `D:\dev\x64base-site-sandbox` | `sandbox/site-streamline` | Website redesign (AIF-214): all new web work until it moves into `D:\dev\x64base-site` (owner, 2026-12-30); never published from here | `sandbox/site-streamline`; lane branches by pull request |
| `github.com/deraldg/x64base` | `main` | Public snapshot | not an authoring authority |

`D:\code\ccode` defines active development truth. `C:\x64base` is a controlled
publication worktree built from a reviewed public baseline plus explicitly
selected development material. GitHub `main` is the public result, not a source
from which active development is reconstructed wholesale.

## Codex local worktree exception (owner ruling 2026-12-08)

`D:\code\ccode_codex` on `codex/work` is authorized for Codex local work
and commits. It must be a linked worktree of `D:\code\ccode` and share
history with local `development`. Other roots or branches gain no authority.
The guard refuses ALL pushes from this role, including tags and deletions.
It does not authorize merges into development or publication. Codex must not
stage, restore, commit, or otherwise alter the shared development index.
Derald/Claude review the resulting commits and handle integration and any
restoration of the shared-tree originals. Existing staging/main protections
remain unchanged. The WSL spelling of the same path is equivalent.

## Development topic worktree role (owner ruling 2026-12-09)

AIF-186 ruling M-a runs engine work as one short-lived branch per change, each
in its own linked worktree (for example `D:\code\ccode.worktrees\<name>` on
`endian/dbf-header`), so it never collides with concurrent sessions in the
shared tree. The owner chose option A: the guard recognises such a worktree as
role `development-topic` (`detect_development_topic_role`). It may COMMIT and
may push NOTHING -- no branch, tag or deletion, the same refusal as Codex.
Conditions, all required: a linked worktree whose parent is the development
root (or a declared development clone); not the reserved Codex root; a branch
other than `main`, `development` or `codex/work`; and a merge-base with local
`development` that is not main history, so a branch cut from main is never
this role. Integration is unchanged: the branch is merged into `development`
in `D:\code\ccode` and pushed from there under the development role. Tests:
`DevelopmentTopicWorktreeTests` in `tools/staging/test_repository_role_guard.py`.

**Amended 2026-12-10 (owner ruling, branch-and-PR workflow P5).** The role may
now push ITS OWN lane branch, so every AI lane opens a pull request into
`development` and the owner merges it on GitHub. It still may push no other
branch, no tag and no deletion. Two conditions were added: the branch must be a
lane name `<agent>/<lane>` (one slash at least, not under `promote/` or
`promotion/`), and EVERY pushed commit must carry development-only history
(`carries_development_only_history`), so an explicit refspec cannot send main
history toward development. Integration is now the pull request, not a merge in
`D:\code\ccode`. Workflow: `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`.

## ONE REMOTE, FOUR UNRELATED HISTORIES

**Every tree above pushes to the SAME repository, `github.com/deraldg/x64base`.
They are not forks or copies of one another: they are ORPHAN BRANCHES with NO
COMMON ANCESTOR.** Proven by root commit, `git rev-list --max-parents=0 <ref>`:

| Root commit | Project | Local tree | Branches |
| --- | --- | --- | --- |
| `7c56022a1` | Public C++ engine | `C:\x64base` (STAGING) | `main`, and the `ai-portal-*`, `ci/*`, `copilot/*` topics |
| `ee49498b1` | Development tree | `D:\code\ccode` | `development` |
| `6ee42f04c` | Website | `D:\dev\x64base-site` | `claude/project-thread-s6mew5` (the site branch since 2026-12; `codex/lean-sites-publish` is its ancestor, last moved 2026-12-05) and site lane branches |
| `572f33cd5` | Built site output | publisher worktree | `gh-pages` |

**Read the first row carefully: `C:\x64base` IS the staging worktree, and the
history it carries IS the public engine's.** Staging is a ROLE, not a separate
project -- the sterilization rules exist precisely because that tree writes
directly onto the published history. The other two roots never touch it.

`git merge-base origin/main origin/codex/lean-sites-publish` returns nothing.

**CONSEQUENCES, each of which has already cost someone time:**

1. **A BRANCH NAME IDENTIFIES NOTHING HERE. Compare ROOT COMMITS before
   comparing anything else.** `git log A..B` and `git diff` both run happily
   across unrelated histories and produce confident, meaningless numbers.
2. **`main` IS THE ENGINE'S BRANCH, NOT THE WEBSITE'S.** `origin/HEAD` resolves
   to it because it is the public repository's front page. **Do not repoint
   `origin/HEAD`** to make some other tree's branch the default.
3. **THE SAME NAME CAN MEAN TWO DIFFERENT PROJECTS IN ONE WORKING DIRECTORY.**
   In `D:\dev\x64base-site`, local `main` is an abandoned SITE branch (never
   pushed, no upstream) while `origin/main` is the ENGINE. A comparison against
   one, described using the other's name, is the failure this section exists to
   prevent -- it happened on 2026-09-02.
4. The `codex/` prefix on the website branch is an AUTHORSHIP artifact: Codex
   scaffolded the site and named the branch. It encodes no workflow meaning.
   The same holds for `claude/project-thread-s6mew5`, the site branch since
   2026-12 (recorded 2026-12-14 after the docs were found naming the old one):
   the name is history, not policy, and the owner may rename it. The publish
   script names the branch in one place (`SITE_BRANCH`).

## Non-Negotiable Rules

1. Original work is authored in `D:\code\ccode` or the narrowly authorized
   Codex linked worktree described below.
2. `C:\x64base` is not a development workspace, backup, or peer authority.
3. A push made from `D:\code\ccode` may update only
   `refs/heads/development`. Once the GitHub ruleset on `development` is
   active (branch-and-PR workflow, 2026-12-10), GitHub refuses that push too:
   `development` moves only by a merged pull request from a lane branch.
4. A push that updates `refs/heads/main` may originate only from the sterilized
   staging workflow rooted at `C:\x64base`.
5. Never push `development` to `main`, including an explicit refspec such as
   `development:main`.
6. Never merge the `development` branch into `main`.
7. **Engine source travels in the same overlay as everything else** (amended
   2026-12-06 to match `PROMOTION_PROCESS.md` section 2, amended 2026-09-12).
   `PROMOTE.manifest` carries `src/**`, `include/**` and `bindings/**`
   (`PROMOTE.manifest:181-183`) and the build configuration, and
   `tools/staging/rebuild-staging.ps1` copies their tracked FILES, never
   development history, so the overlay cannot inherit the `development` branch.
   The gating staging build (`PROMOTION_PROCESS.md` section 5 step 3) is the
   cold-clone certification. The separate main-based source-promotion branch
   this rule used to describe is retired; it had not run since 2026-08-09. The
   managed hook still fails closed on non-`main` staging branches unless the
   operator sets `X64BASE_ALLOW_STAGING_BRANCH=1` for an authorized
   `promotion/*` branch. Since 2026-12-10 that branch is how promotion
   reaches `main`: staging pushes `promotion/YYYY-MM-DD` (role
   `staging-promotion`: own branch only, every commit descends from
   `origin/main` and carries no development history) and the owner merges a
   pull request into `main` (`PROMOTION_PROCESS.md` section 5 steps 5-6).
8. Publication remains selective: source, data and documentation all follow
   `PROMOTE.manifest`, an allow-list intersected with `git ls-files` in
   development. Nothing authorizes a blanket copy or a development-to-main
   merge.
9. Branch creation, commit, push, merge, reset, cleaning, or publication still
   requires explicit maintainer authorization for the current task.
10. **A TAG MAY BE PUSHED FROM `D:\\code\\ccode` ONLY UNDER FOUR CONDITIONS,
    AND `repository_role_guard.py` CHECKS ALL FOUR.** It must be an ANNOTATED
    tag; its target must ALREADY BE PUBLISHED on `refs/remotes/origin/development`;
    the remote must not already carry that tag name; and the role must not be a
    branch-cut. Deletion of any ref stays refused. Cutting a GitHub RELEASE is
    outside this rule -- a release is a publication act and goes through the
    staging workflow.

    **Measured practice, recorded 2026-12-06 (dev-39).** Release tags are not
    pushed from `D:\code\ccode`. `v1.1.0-beta`, `v1.2.0-beta` and `v1.3.0-beta`
    were cut in `C:\x64base` on `main` and pushed from there; the guard's tag
    arm (`repository_role_guard.py:497-562`) checks the same four conditions
    against `origin/<declared branch>`, which in staging is `origin/main`. But
    `C:\x64base\.git\hooks` held only sample files on 2026-12-06, so in staging
    the conditions are not currently enforced -- and `v1.1.0-beta` is a
    LIGHTWEIGHT tag. The release procedure is `PROMOTION_PROCESS.md` section 10.

    The safety property is the second condition: **a tag can never be the thing
    that publishes a commit.** It may only name history that is already on the
    declared branch's remote, so it adds a name and no content.

    **THIS RULE WAS WRONG TWICE IN ONE HOUR AND BOTH ARE RECORDED, because the
    failure mode is the subject.** The first draft said a tag from here is a
    harmless marker; `git push origin v0.6.0` was then BLOCKED, because the
    guard refused every ref outside `refs/heads/*` and had done so all along --
    the policy lived in the tool and this document had filled its own silence
    with the opposite. The second draft said no tag may ever be pushed, and the
    owner ruled the guard should be narrowed instead. **A CONTRACT THAT
    CONTRADICTS ITS OWN ENFORCEMENT IS THE DEFECT THIS PROJECT KEEPS FINDING**
    -- a usage contract describing behaviour the code stopped having. Which is
    why the narrowing and this rule shipped in ONE commit, with tests.

## Tag Convention

**Added 2026-08-30, because the contract's silence was being read as an answer.**
Rules 3 and 4 govern `refs/heads/*` and this document said NOTHING about
`refs/tags/*`. That silence is not permission and it is not prohibition; it was
a gap, and a gap in a contract gets filled by whoever guesses next.

**MEASURED BEFORE WRITING THIS.** Ten tags exist in FOUR naming styles --
`alpha-v3`, `alpha-5.0`, `v4.2-alpha`, `v0.5.0` -- with no document naming a
rule. That is the same defect the R-number register was created to end: a
sequence several people numbered independently while nothing declared the
convention. The newest tag is `homegrown-cnx-20251112`; the newest
version-series tag is `v0.5.0`, dated 2025-09-06.

1. **`vMAJOR.MINOR.PATCH` is the canonical series.** The other three styles are
   history and stay where they are; nothing is renamed, because a tag someone
   may have cloned against is an identity and renaming it is worse than an
   inconsistent set.
2. **The version comes from the version authority, not from a person.**
   `CMakeLists.txt`'s `project(... VERSION ...)` is the single declaration that
   `check-version-coherence` already enforces on every commit. A tag whose
   number disagrees with it is a second answer to a settled question.
   **Measured form (2026-12-06):** `project()` declares `X.Y` only
   (`CMakeLists.txt:24`, `VERSION 1.3`), and the release tag adds a patch
   number and the maturity word from `DOTTALKPP_MATURITY`
   (`CMakeLists.txt:88`): `v1.3.0-beta`. The `X.Y` must equal the authority;
   the `.Z` and `-<maturity>` are supplied by the person cutting the tag. No
   gate compares the tag name to either value today.
3. **Tags are ANNOTATED, never lightweight.** A snapshot with no message is a
   date and a hash, which is what the log already gives you. The message says
   what the tree could do at that commit and what was still open.
4. **A tag is cut from a CLEAN tree that is level with its clone's declared
   branch on origin** -- `origin/development` in `D:\code\ccode`, and for a
   RELEASE tag `origin/main` in `C:\x64base`, which is where every v1 release
   tag was measured to be cut (2026-12-06; see rule 10's note).
   A tag on unpushed or dirty state names a commit nobody else can fetch.
   RULE 10 ENFORCES THIS MECHANICALLY: the guard requires the tag's target to
   be reachable from `origin/<declared branch>`, so a tag on unpushed work is
   refused rather than merely discouraged.
5. **A tag is never moved once pushed.** If it named the wrong commit, cut a new
   one and say why in its message. The same rule the AIF and R sequences carry:
   an identity that changes meaning is worse than a gap. RULE 10 ENFORCES THIS
   TOO: a push whose remote already carries the tag name is refused. Re-cutting
   a tag that was never pushed is untouched by this and is how `v0.6.0` was
   moved off the commit carrying rule 10's first, wrong draft.

## Required Preflight

Before any commit or push, record and verify:

```text
resolved repository root:
current branch:
intended remote:
intended remote ref:
promotion lane:
maintainer authorization:
```

Run:

```powershell
python tools\staging\repository_role_guard.py
python tools\staging\prepush_gate.py
```

Install the repository-managed commit and push hooks with:

```powershell
python tools\staging\repository_role_guard.py --install-hooks
```

The push hook evaluates the actual ref updates supplied by Git. It rejects
`development -> main`, rejects a `main` push from the development worktree, and
rejects a `development` push from staging. A hook is a guardrail, not
authorization; Git's `--no-verify` can bypass local hooks and must not be used
to evade this contract.

## Evidence and Limits

- The human-readable rule is carried by `AGENTS.md`, `AI_README.md`,
  `AI_PORTAL.md`, and the development authority seed.
- `tools/staging/repository_role_guard.py` provides path, branch, and push-ref
  enforcement.
- `tools/staging/prepush_gate.py` provides change-set enforcement and installs
  both managed hooks through the repository-role guard.
- The guard can prevent wrong-root and wrong-ref operations. It cannot determine
  whether content was genuinely reviewed, so the manifest, drift audit,
  staging proof, and maintainer review remain required.

## Supersession

This contract supersedes repository-role statements that describe
`C:\x64base` as a backup, ordinary mirror, disposable worktree, or development
source. Historical reports remain evidence of what was believed at their date,
not current operating instructions.

When another document conflicts with this contract, stop and follow this
contract plus `AI_README.md`. Report the conflicting document as drift.
