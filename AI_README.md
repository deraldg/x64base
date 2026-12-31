# AI README

Root start point for a new AI assistant working in this repo.

## Hosted AI with web access only (no clone, no mount)

If you reach this repo only through a browser or a fetch tool, GitHub's
rendered `blob/development/...` pages may not load for you. Fetch the RAW
files below instead. **`development` is the baseline.** `main` is a lagging
public snapshot: do not derive current state from it (AI_PORTAL.md, "Baseline
branch -- enumerate first"). Record which of these you actually fetched.

**Start with the 8 KB bootstrap** (who you are on the board, how your answer
comes back, the branch tip, and a fetch manifest with a rendered fallback for
every raw link): `https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/AI_HOSTED_BOOTSTRAP_V1.md`,
or, if raw fails for you, `https://github.com/deraldg/x64base/blob/development/labtalk/ai_portal/AI_HOSTED_BOOTSTRAP_V1.md`.

Core four, in this order:

```
https://raw.githubusercontent.com/deraldg/x64base/development/AI_README.md
https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/AI_TIER1_SEED_V1.md
https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/TIER0_STATE.md
https://raw.githubusercontent.com/deraldg/x64base/development/AI_PORTAL.md
```

The rest of the start order (step numbers match the table in "THIS FILE IS THE ONE FRONT DOOR" below):

```
0b https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/AI_AGENT_LAWS_SEED_V1.md
3  https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/DEVELOPMENT_FLOW_AUTHORITY_SEEDS_V1.md
5  https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/SDLC_FAST_START_SEED_V1.md
6  https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/SCOPE_CALIBRATION_SEED_V1.md
7  https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/AI_ENGINEERING_STANDARDS_SEED_V1.md
8  https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/SOURCE_MUTATION_CONTRACT_GATE_SEED_V1.md
9  https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/DOTTALKPP_DOTSCRIPT_READINESS_SEEDS_V1.md
   https://raw.githubusercontent.com/deraldg/x64base/development/labtalk/ai_portal/RECALL_FALLBACK_TABLE_V1.md
```

Step 4 (the local-access checklist) is for agents that write to the tree; a
hosted agent skips it. The **latest closeout** has no fixed name: `TIER0_STATE.md`
names it under "Latest dated closeout filename"; fetch it from
`https://raw.githubusercontent.com/deraldg/x64base/development/docs/maintenance/`
plus that filename. raw.githubusercontent caches, so append a query string such
as `?cb=1` and compare Tier 0's recorded HEAD with the development ref.

**What you deliver.** A hosted AI does not change the tree. It returns a
reviewable change package tied to the development commit it read (AI_PORTAL.md,
"Outside-AI Delivery Rule"), using:

```
https://raw.githubusercontent.com/deraldg/x64base/development/docs/maintenance/OUTSIDE_AI_DELIVERY_PACKAGE_TEMPLATE_V1.md
```

**If you can mount `D:\code\ccode`, do it BEFORE reading anything else** --
`CLAUDE.md` is injected on mount, carries the newest corrections with full
authority, and supersedes anything you read remotely (added 2026-09-23,
onboarding report B1: a re-entering session got the three corrections it
needed most only after a mid-task mount).

**Remote readers of `labtalk/ai_portal/TIER0_STATE.md`**: raw.githubusercontent
CACHES -- a 45-day-old Tier 0 was served with no warning (onboarding report
B4, 2026-09-23). Append a cache-busting query string and compare the
projection's recorded HEAD with the development ref. Treat an older
projection as a snapshot; a newly fetched copy can still be stale.

**Every AI, whichever company made it:** the rules are in one file, and
`AI_PORTAL.md`, "One rulebook, for every AI", has the short text to save in your
own instructions.

## STOP: Repository Roles Before Any Other Read

| Location | Branch | Role |
| --- | --- | --- |
| `D:\code\ccode` | `development` | Sole development and authoring workspace |
| `C:\x64base` | `main` | Sterilized publication staging for GitHub `main` |

Never work on original changes in `C:\x64base`. Never push or merge
`development` to `main`. A push from `D:\code\ccode` may target only
`development`; only the reviewed staging workflow in `C:\x64base` may update
`main`. See `docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md`.

## Purpose

Use this file when prior chat history, hosted memory, or model-specific context
is unavailable. It points to the repo-local AI portal, seed documents, and
runtime start points.

## THIS FILE IS THE ONE FRONT DOOR

There are several onboarding documents in this repo -- `AI_PORTAL.md`,
`AI_ASSIMILATION_PORTAL_V1.md`, `AI_ASSIMILATION_BOOK_V1.md`,
`AI_BABY_BOOTSTRAP_CARD.md`, `labtalk/ai_portal/README.md`. They overlap because
they grew at different times. **Do not try to read all of them first.** They are
depth-on-demand, not a queue.

Start here, in this order, and stop when you have enough for the task:

**Where this project is going**, in the owner's words (2026-12-24): "we are
building from the ground-up and the top-down until we bridge, in a co-development
sdlc that includes dev-doc-tst". That is a direction, not an assignment. Several
efforts run at once, so there is no single current target: work on what the owner
asked you to do, or on the lane you were assigned. With neither, ask.

Invariants first, then state: read Tier 1 and the Agent Laws before the resume.
There is no step 2: it was `CURRENT_TARGET.md`, retired 2026-12-27.

| Step | Read | Why |
| --- | --- | --- |
| 0 | **[Tier 1 seed](labtalk/ai_portal/AI_TIER1_SEED_V1.md) -- read first** | Repository roles, authorization, Git safety, house conventions, and the readiness self-check. |
| 0b | **[Agent Laws](labtalk/ai_portal/AI_AGENT_LAWS_SEED_V1.md) -- read second** | Rules for people and agents. These rules govern how to act on the state below. |
| 1 | **[Tier 0 state](labtalk/ai_portal/TIER0_STATE.md) and the assigned lane's handoff** | Verify state against the checkout. For a named lane, run `python labtalk/ai_portal/generate_tier0_state.py --lane AIF-NNN`. Without a lane assignment, continue with the owner's request and task scope. |
| 1b | If the BBS daemon is up: AUTH and `BBS READ board.worklog LAST 20` for your lane's live handoff; post one back on finishing (AIF-057, see `AI_BBS_OPERATIONS_RUNBOOK_V1.md` sec 11). | The live, identity-bound pickup/dropoff. Optional and simplex -- the closeout is authority; the board is the fast handoff. Skip if the daemon is down. |
| 2a | If the task creates, interprets, or publishes Portal projects, AIF lanes, R rulings, runs, tasks, proofs, reports, feeds, or schemas: `docs/maintenance/AI_PORTAL_PROFESSIONAL_SYSTEM_MODEL_V1.md`, then `labtalk/ai_portal/README.md`. | The normalized identifier and data-flow model. It prevents a fresh or resumed chat from treating every number as a ticket, confusing a run with an AI report, or treating a website projection as authority. |
| 3 | `labtalk/ai_portal/DEVELOPMENT_FLOW_AUTHORITY_SEEDS_V1.md` | Where the authoritative tree is; what you may and may not do. |
| 4 | If you can **write** to the repo: `labtalk/ai_portal/LOCAL_ACCESS_AGENT_CHECKLIST_V1.md` | The failure modes specific to an agent that acts, not just proposes. |
| 5 | `labtalk/ai_portal/SDLC_FAST_START_SEED_V1.md` | Which lifecycle owns the task; the gates. |
| 6 | For material work: `labtalk/ai_portal/SCOPE_CALIBRATION_SEED_V1.md` | Mode, change class, actual build target, product/index profile, and smallest sufficient gates. |
| 7 | Before touching source: `labtalk/ai_portal/AI_ENGINEERING_STANDARDS_SEED_V1.md` | The engineering standards + **definition of done**: usage contracts (`@dottalk.usage`), regression doctrine (self-asserting/sandboxed/registered + socket smoke), the lane close-out checklist, and house conventions. Read this so you apply the standards, not reverse-engineer them. |
| 8 | Before touching source: `labtalk/ai_portal/SOURCE_MUTATION_CONTRACT_GATE_SEED_V1.md` | The contract preflight. |
| 9 | Before writing DotScript: `labtalk/ai_portal/DOTTALKPP_DOTSCRIPT_READINESS_SEEDS_V1.md` | Learn the command surface from source + runtime, not memory. |

Everything else -- the assimilation book, the bootstrap card, the older portal
docs -- is context you pull *when the task needs it*, not a mandatory prefix.

Without Python, use the [Recall fallback](labtalk/ai_portal/RECALL_FALLBACK_TABLE_V1.md).
For an assigned lane, look up its durable claim in [coordination/aif](coordination/aif/)
and match that lane in [run records](labtalk/registries/runs.d/).
Use the recorded UTC from registered closeouts; if you cannot verify the
handoff or its visibility, say so before acting.

For a read-only local readiness check, run
`python labtalk/ai_portal/refresh_portal_state.py --check`. It shows stale
snapshots, blocking checks, and optional BBS transport separately.

**Looking for a prior report or a received external-AI package** (e.g. "the Grok
post about virtual databases")? Do **not** grep the tree. Look it up by
`report_id`, provider, or concept alias in
`labtalk/registries/ai_report_index.yaml`. Received external-AI packages land
under `docs/maintenance/external_ai_intake/`; the index is kept current by
`python labtalk/ai_portal/audit_trail.py --emit-index`.

**Retired 2026-07-31 (AIF-082, 6.5b):** an eleven-item "Start Here" list used to
sit here, marked superseded but still presented as a numbered reading order under
a "Start Here" heading. A numbered list under that heading is an instruction
regardless of the disclaimer above it, and a cold agent follows instructions. Git
holds it; `git log -- AI_README.md` recovers it. The table above is the only
entry sequence.

If a file named above is missing, record that as drift and continue with the next
available repo-local source.

## AI Portal

The canonical startup order is the table at the top of this file. For Portal
work, the maintained professional model and its executable identifier contract
are:

```text
docs/maintenance/AI_PORTAL_PROFESSIONAL_SYSTEM_MODEL_V1.md
labtalk/diagrams/ai_portal_professional_pfd_v1.mmd
labtalk/diagrams/ai_portal_schema_crosswalk_dfd_v1.mmd
labtalk/registries/portal_identifier_model.yaml
labtalk/ai_portal/validate_portal_identifiers.py
labtalk/reports/portal/portal_identifier_status_latest.md
```

Use the relationships in that model instead of inventing a hierarchy from the
spelling of old fields:

- `project_id` is the durable program identity.
- `AIF-NNN` is a governed lane or intake identity, not a generic ticket.
- PDLC and SDLC classify lifecycle scope; they do not allocate identities.
- `R<n>` is one global ruling/doctrine sequence, not a lane-local counter.
- execution `run_id` and durable `AIPR-*` `report_id` are different identities.
- `task.*` and `proof.*` records link to lanes; they do not replace lane identity.
- legacy `ticket` and report-shaped `run_id` values are classified and exposed as
  compatibility seams, not silently rewritten.

After a restart, context compaction, or handoff that touches these identities,
run the read-only freshness check before reasoning from the generated status:

```powershell
python .\labtalk\ai_portal\validate_portal_identifiers.py --check
```

### Portal consumer surfaces

| Surface | Purpose | Authority posture |
| --- | --- | --- |
| `http://localhost:3000/AI/` | Dynamic local AI Operations and maintenance gateway; current registry/report views | Local, generated, read-only by default; not engineering authority |
| `http://localhost:3000/portal/` | Local website workbench pages sourced from ignored `D:\dev\x64base-site\content\portal` files | Private design/review surface; never a publication dependency |
| `/docs/labtalk/ai-portal` and `/docs/labtalk/ai-portal-schemas` | Reviewed public overview, PFD/DFD, schema catalog, and identifier crosswalk | Public projection for agents without local-disk access; never upstream authority |

Start the local gateway from `D:\code\ccode` with `./start-ai`. If it refuses an
occupied port, identify the listener and its command line before stopping it;
the refusal is a safety control. The website upstream is separate on port 3002,
and a production build performed while `next dev` is running may require that
upstream to be restarted.

The older AI assimilation portal remains a depth-on-demand context source:

```text
docs/ai-friendly/AI_ASSIMILATION_PORTAL_V1.md
```

The seed book is:

```text
docs/ai-friendly/AI_ASSIMILATION_BOOK_V1.md
```

The local collection point is:

```text
src/AIPortal/
```

## Repository Info

Local workspace:

```text
D:\code\ccode
```

Public repository identity:

```text
origin: https://github.com/deraldg/x64base.git
public (stable) branch: main
development integration branch: development
```

The `development` branch on origin is the named integration branch (renamed on
GitHub from the earlier dated `homegrown-cnx-20251112-branch`). It carries
current workspace state and moves quickly. Always confirm the checked-out branch
locally before making Git decisions -- do not assume a branch name from this file.

Always re-check before making Git decisions:

```powershell
git remote -v
git branch --show-current
git status --short -uall
```

`-uall` is not decoration. This repository sets `status.showUntrackedFiles=no`,
so a bare `git status --short` reports NOTHING for a file you just created, and
a new document that is never staged looks identical to a clean tree. Measured
2026-08-17; tracked as OI-008.

### Remote / hosted agents -- MANDATORY branch enumeration

If you cannot read `D:\code\ccode` (you are a hosted/remote AI seeing GitHub, the
website, and possibly a maintainer-shared channel -- see below), you MUST
enumerate the published branches before choosing a baseline. Do NOT default to
`main`:

```
git ls-remote --heads https://github.com/deraldg/x64base.git
```

- `main` is a **lagging public snapshot**, not the authority for active work.
- `development` is **also published on GitHub** and is the **richer, current**
  integration branch -- the baseline for feature, source, and prior-art work.

Baseline on `development` and record its exact commit; use `main` only if the
maintainer names it for the task. "Confirm the branch; do not hard-code a
transient name" means **discover** the branch, not assume `main`. Skipping
enumeration and building against `main` is a hard onboarding failure (observed
2026-08). If you cannot reconcile against `development`, say so explicitly and
mark the work provisional -- never claim `main` == authority.

#### A third channel exists: maintainer-shared cloud + the BBS by mail

Measured 2026-08-12. A hosted ChatGPT session onboarded correctly with **no
GitHub involvement at all**, through Google Drive (a shared document) plus the
BBS delivered over Gmail. So "hosted means GitHub and the website" is
incomplete. If the maintainer has shared a channel with you, it is a legitimate
source -- with three standing conditions, all earned from that run's own
honesty:

- **A backup of the tree is not the tree.** That session found older `ccode`
  copies in Drive and correctly refused to treat them as authoritative. Do the
  same: a stale copy is prior art, never a baseline.
- **State arriving by mail is state as of the mail.** That run reported baseline
  `db04678b dirty` while `development` HEAD had already moved several commits
  on. Date every figure you take from the channel, and say the channel is where
  you got it.
- **Check whether you got canon or a summary, and SAY WHICH.** That session
  reported that the canonical files were not in the channel and that it
  reconstructed the contract from an older derived report -- **its own
  testimony, never verified against the channel.** Name the exact documents you
  actually read, by filename. "I onboarded" is not a claim anyone can check;
  "I read these four files" is. If you did not read `AI_TIER1_SEED_V1.md`
  itself, mark the onboarding provisional -- as it did.

**What is actually established, and what is not.** Owner-attested: the channel
worked, with no GitHub. Verified against the tree: the invariants that session
recited are correct, and the state figure it quoted was stale. NOT verified:
everything it said about WHAT it read -- that is an agent describing its own
inputs, the weakest tier in this project's authority order, and the first draft
of this section repeated it as fact before the maintainer caught it. Treat a
hosted agent's account of its own sourcing as testimony.

Evidence, tiered: `docs/maintenance/external_ai_intake/hosted_google_onboarding_2026-08-12/`
(AIF-090). **Open action, worth doing whether or not that testimony holds:** put
`AI_README.md`, `AI_PORTAL.md`, `AI_TIER1_SEED_V1.md` and `TIER0_STATE.md` into
the shared channel. A channel demonstrably carrying canon removes the question
instead of answering it.

Repository boundary pointers:

- `docs/governance/README.md`
- `docs/governance/REPO_BOUNDARIES_RUNTIME_GUI_LABTALK_v1.md`
- `docs/ai-friendly/AI_ASSIMILATION_BOOK_V1.md`

Current public repository identities documented in governance:

- `deraldg/x64base` owns runtime/source truth.
- `deraldg/dottalkpp` is currently a product/runtime identity, not a forced
  source split.
- `deraldg/labtalk` owns campus, portal, labs, proofs, and teaching overlays.

## Root Governance Documents

The repository root holds 47 `.md` files. These are the ones that govern how the
project is contributed to, built, licensed, released and promoted -- everything
else in root is a lane artifact or a working note that has a home elsewhere.

- `README.md` -- the human front door.
- `CONTRIBUTING.md` -- how a change is proposed and what is expected of it.
- `CODE_OF_CONDUCT.md` -- conduct expectations for participants.
- `BUILDING.md` -- how the runtime is built.
- `LICENSING.md` -- dual licence terms (GPLv3 or commercial).
- `SECURITY.md` -- how to report a vulnerability.
- `CREDITS.md` -- attribution, including non-git contributors.
- `CHANGELOG.md` -- what changed, by release.
- `RELEASE_NOTES.md` -- the current release statement.
- `PROMOTION_PROCESS.md` -- how work moves development -> staging -> public.
- `PROMOTION_CHECKLIST.md` -- the per-promotion checklist.
- `WORKFLOW_X64BASE.md` -- the day-to-day working loop.

Naming them here is not decoration. `check_mandatory_tracked.py` DERIVES the
mandatory set from the backticked `.md` paths in this file and `AI_PORTAL.md`,
so a document listed above is enforced-tracked and a document that is not listed
is invisible to that gate. Before 2026-08-13 exactly four root documents were
covered -- this file, `AI_PORTAL.md`, `CLAUDE.md` and `AGENTS.md` -- and the
other forty-three, including every file above, could have gone untracked without
anything noticing. The derivation is deliberate (a hand-kept second list would
drift from what the portal actually says), so the way to protect a document is
to point at it here rather than to add it to the checker.

Deliberately NOT listed: MANIFEST.md -- named here WITHOUT backticks, because
the derivation reads backticked paths and would otherwise declare the very file
this paragraph is excluding. That is not a quirk to work around; it is the
mechanism being literal about what "the portal points at this" means. Its name
promises a repository inventory
and its content is a one-off dev-drop note from 2026-05-21 about `C(4096)` field
support, telling the reader to copy files into the repo root. It should be
renamed to what it is or retired; declaring it mandatory would preserve the
wrong thing, and a misleading name in root is worse than an absent one because
the name alone gets cited as authority.

### Agent assets are tracked too (owner instruction, 2026-10-20)

THE SKILLS AND PLUGINS BUILT FOR DOTTALK++ BELONG IN GITHUB, exactly as the
governance documents above do. A skill is agent BEHAVIOUR: a clone that does not
get it runs an agent working from different instructions, and nothing in a
transcript makes that visible.

Where they live:

- `.claude/skills/<name>/SKILL.md` -- in-tree skills. This is the authoritative
  copy and the one a session working in this tree reads.
- `.claude/plugins/` -- reserved for plugins. Not present yet; the gate below
  says so out loud rather than reporting a green over an empty walk.

THE ACCOUNT COPY OF A SKILL IS A DIFFERENT ARTIFACT AND IS NOT IN GIT. It is
updated through the skill review card, it can drift from the in-tree copy, and
it is not what a clone gets. When the two disagree, the in-tree copy is the one
this repository stands behind -- so an improvement made in the account copy is
not landed until it is also committed here.

ENFORCEMENT DIFFERS FROM THE DOCUMENTS ABOVE, DELIBERATELY. Those are derived
from backticked paths in this file; agent assets are WALKED FROM DISK by
check_mandatory_tracked.py, for two reasons. A skill nobody thought to mention
in the portal is exactly the one that goes missing, and a path beginning with a
dot cannot be matched by the derivation at all -- its pattern's first character
class excludes a dot, so a backticked dotfile path is never seen rather than
seen and mangled. An asset git excludes on purpose is reported as a DECISION and
does not fail; an asset that is merely untracked fails the gate.

WHY THIS IS A RULE AND NOT A PREFERENCE. On 2026-10-20 commit 100a43170
committed a skill 41 lines staler than the version that had been written, with
every gate green, because a staging script wrote the file it was staging from a
second copy in tmp/. Restored in 0db4647fb. ONE FILE, ONE SOURCE OF TRUTH: edit
the in-tree copy, and never let a script write what it stages.

## Source Locations

Use the repo-local source map before searching broadly:

| Area | First locations |
| --- | --- |
| C++ runtime and command shell | `src/cli`, `src/xbase`, `src/xindex`, `src/memo`, `src/cnx`, `include` |
| Build and dependency metadata | `CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json`, `vcpkg-wsl.json`, `cmake` |
| Python bindings and bridge work | `bindings/pydottalk`, `src/bindings`, `python_misc`, `py`, `run-pydottalk.ps1` |
| GUI/TUI/workbench lanes | `src/gui`, `src/tv`, `docs/gui`, `run-wb.ps1`, `tk.run.ps1` |
| Runtime scripts and data | `dottalkpp/data`, `dottalkpp/data/scripts`, `dottalkpp/data/dbf` |
| Documentation, contracts, governance | `docs`, `docs/contracts`, `docs/governance`, `docs/maintenance` |
| AI Friendly and agent bootstrap | `docs/ai-friendly`, `docs/agents`, `AI_README.md` |
| LabTalk campus and portal | `labtalk`, `labtalk/portal`, `labtalk/registries`, `labtalk/labs`, `labtalk/proofs` |
| LabTalk above-runtime staging | `C:\labtalk` |
| Tools and maintenance scripts | `tools`, `scripts`, `dottalkpp/scripts/maintenance`, root launchers |
| Side projects and prototypes | `pycrud`, `Side Projects`, `sqlite-gui`, `dottalk-webui` |

Authority rule: source defines runtime behavior; runtime proof validates it;
HELP/manual/website text must not outrun source and proof.

## Website And Publication Locations

Public websites (the estate, two surfaces with distinct roles -- AIF-107):

```text
https://x64base.com/      ecosystem home / working archive: engine story, product
                          family, Laboratory Campus, schemas, selected evidence
https://dottalkpp.com/    lean public entry surface: static HTML, six nav items,
                          evidence-tiered status board, changelog instead of news
```

dottalkpp.com facts an agent must know before touching it:

- Source repo: `deraldg/dottalkpp`, working copy `D:\dev\dottalkpp-lean`
  (has `.git` + `CNAME`). `build_lean_site.py` is the SOURCE OF TRUTH; the
  emitted HTML is overwritten on every build -- never hand-edit it.
  `check_site.py` gates links, vocabulary, and metadata before deploy.
- Editorial rules (the site's charter, in its README): every claim carries an
  evidence tier; growth rates live ONLY on `/status/`; unstarted work is
  listed ("an absence you cannot see is a claim by omission"); no product
  storefronts; retired vocabulary stays retired (gate-enforced); six nav
  items -- adding a seventh means removing one.
- Same principle as the engine's lean release on `main`: simple, current,
  no glamour, never claims to be complete.
- Lane + provenance: `docs/maintenance/AIF_107_LOW_KEY_ENTRY_SURFACE_LANE_V1.md`
  and `SESSION_CLOSEOUT_LEAN_SITE_DEPLOY_2026-08-11.md` (open items G2:
  status board not yet reconciled against `development`).
- Stale-copy caution (measured 2026-08-11): `D:\dev\x64base-lean-site` is an
  older generator copy (no git, no CNAME, pre-license-settlement) -- do not
  work there; triage pending. Same caution class as `D:\x64base-site` vs the
  real `D:\dev\x64base-site`.

Public docs start points:

- `https://x64base.com/docs/`
- `https://x64base.com/docs/getting-started/overview/`
- `https://x64base.com/docs/engine/feature-crosswalk/`
- `https://x64base.com/docs/dottalk/dotscript-language-guide/`
- `https://x64base.com/docs/dev/selfdoc-website-publication/`
- `https://x64base.com/docs/dev/important-documents/`

Repo-local website/publication pointers:

- `README.md`
- `docs/contracts/WEBSITE_SELFDOC_PUBLICATION_CONTRACT_V1.md`
- `docs/maintenance/SELF_DOC_APPS_INDEX_v1.md`
- `docs/maintenance/SELF_DOC_SUBSYSTEM_MATRIX_v1.md`
- `labtalk/portal/README.md`
- `C:\labtalk\README.md`
- `C:\labtalk\STAGING_POLICY.md`
- `C:\labtalk\publication\labtalk-website-pipeline.md`

The website is a publication surface, not runtime proof. When website text and
source/runtime evidence disagree, follow the authority order in
`docs/ai-friendly/AI_ASSIMILATION_BOOK_V1.md`.

## Promotion And Staging Convention

**How an AI's work reaches production (owner rule 2026-12-24).** Owner's words:
"the ai works in a sandbox, when code is ready it goes for peer review or
approval then to dev and approval and then to prd".

```text
sandbox -> peer review or approval -> dev -> approval -> production
```

- **Sandbox:** the AI's own workspace, such as its cloud container or its lane
  worktree. Nothing there is dev yet.
- **Two gates.** The first is before dev, the second before production. Passing
  the first never counts as the second, and an author never approves their own
  work.
- **Existing approvals stay.** The owner still merges every pull request into
  `development` and `main`. A peer review informs that decision; it does not
  replace it.
- **Who reviews what:** `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`, "Peer
  review". Claude reviews code by other AIs before the owner is asked to merge.

| | Dev | Production |
| --- | --- | --- |
| Engine | `development` | `main`, by reviewed promotion through `C:\x64base` |
| x64base.com | `sandbox/site-streamline` in `D:\dev\x64base-site-sandbox` until it moves into `D:\dev\x64base-site`, then that folder | `.\Publish-Site.ps1`, from `D:\dev\x64base-site` only |
| dottalkpp.com | `D:\dev\dottalkpp-lean` | merge to `main` of `deraldg/dottalkpp` |

Use this as the default local authority map:

- primary implementation/source truth: `D:\code\ccode`
- DotTalk++ runtime tree: `D:\code\ccode\dottalkpp`
- Laboratory Campus / LabTalk tree: `D:\code\ccode\labtalk`
- sterilized publication staging: `C:\x64base`
- staged DotTalk++ projection: `C:\x64base\dottalkpp`
- website source tree (x64base.com): `D:\dev\x64base-site`; new web work goes to
  `D:\dev\x64base-site-sandbox` until the sandbox moves into that folder
- lean site source tree (dottalkpp.com): `D:\dev\dottalkpp-lean` (repo
  `deraldg/dottalkpp`; generator `build_lean_site.py` is the truth)

Normal source flow:

```text
D:\code\ccode (development authoring)
-> reviewed promotion
-> C:\x64base (sterilized main staging)
-> GitHub main
```

Website flow until the sandbox has moved (owner, 2026-12-30 PT):

```text
D:\dev\x64base-site-sandbox -> owner review on port 3010 -> current site retired, sandbox moves into D:\dev\x64base-site -> owner satisfied -> publish
```

Normal website flow, again after the move:

```text
D:\dev\x64base-site -> owner review on its local dev server -> build/public artifact -> GitHub Pages -> x64base.com
```

**New web work goes to the sandbox (owner, 2026-12-30 PT: "i want to make sure
all current web dev is going to the sandbox since it is going to be the new site
and not waste time posting to the current site").** Until the sandbox has moved
into `D:\dev\x64base-site` (AIF-214), base every change to x64base.com on the
branch `sandbox/site-streamline` (`D:\dev\x64base-site-sandbox`, preview
`npm run sandbox` on port 3010). The live site branch takes no new work unless
the owner asks for it.

The sandbox then takes the current site's place, and goes to production when the
owner is satisfied. The steps, his words and what is still undecided:
`AI_PORTAL.md`, "The sandbox takes the current site's place".

**Website dev -> prod (owner rule 2026-12-14: "dev->prod not the other way
around").** The dev folder is `D:\dev\x64base-site` on its site branch (see
`docs/contracts/REPOSITORY_ROLE_AND_PROMOTION_CONTRACT_V1.md`). Every change is
committed there or merged into that branch, pushed, and shown to the owner on
the local dev server run from that folder; the owner approves the final
content, and any change made after that approval needs a new review. Then stop
the dev server (a production build replaces `.next` under it) and publish from
that folder at the pushed commit with `.\Publish-Site.ps1` (it holds the site
conch and runs `npm run publish:github-pages`), which
refuses any other folder, branch, a dirty tree, or a commit that is not the
branch tip on origin. Nothing is copied from `gh-pages` or the live site back
into the source.

**dottalkpp.com dev -> prod (owner rule 2026-12-23: "from now on dev then
prod").** The dev folder is `D:\dev\dottalkpp-lean`, which rests on `main`
between changes. Work that has passed the first gate goes there on a branch,
never on `main`: build with `build_lean_site.py`, pass `check_site.py`, copy
the output to the root, then push the branch and open a pull request against
`main` of `deraldg/dottalkpp`. The owner previews it from that folder with
`python preview_site.py <pull request number>`, which shows the site as GitHub
Pages would. Merging is the second approval AND the publish: the site is live
about a minute later. An agent never merges, and `main` refuses a direct push.
After the merge, run `git switch main` and `git pull --ff-only` in that folder.
Steps and rollback: `DEPLOY.md` in that repository.

Normal documentation evidence flow:

```text
D:\code\ccode source/runtime
-> HELP / metadata / comments / contracts
-> SelfDoc / MDO / manualgen reports
-> reviewed manual sections
-> reviewed website summaries
```

Do not reverse the authority chain by copying website prose into manuals or
source docs as technical truth.

## LabTalk Portal

Launch the LabTalk portal from the repo root:

```powershell
python .\labtalk\portal\labtalk_portal.py
```

or:

```powershell
.\launch_portal.ps1
```

Portal docs:

```text
labtalk/portal/README.md
```

Headless checks:

```powershell
python .\labtalk\portal\labtalk_portal.py --audit-write
python .\labtalk\portal\labtalk_portal.py --run-item runtime.database_literacy_starter
```

Active **Alpha/Experimental** AI Portal hardening work:

```text
labtalk/ai_portal/README.md
labtalk/ai_portal/AI_PORTAL_HARDENING_LANE_V1.md
labtalk/registries/ai_portal.yaml
```

## Runtime Start Points

Main DotTalk++ runtime:

```powershell
# From the repository root:
& .\build\src\Release\dottalkpp.exe
```

### Proof runners that build.ps1 does not build

Two targets are configured but deliberately left out of the default build, and
`build.ps1` names both on every run so they stop being invisible:

- `dottalk_bbsd` -- a running daemon holds its own exe open.
- `memo_zoo` -- the AIF-070 memo zoo stress harness. Replay all four recorded
  seeds (20,500 generations, 104,044 operations, zero divergences) with
  `run-memo-zoo-soak.ps1`. It checks each seed's operation count against the
  recorded one, so a mismatch names the seed instead of passing quietly, and it
  removes its own 500-plus MB store when it finishes.

A PROOF YOU CANNOT RE-RUN FROM THE TREE IS A RESULT, NOT A PROOF. The zoo's four
green seeds sat in the tree from 2026-08-11 recorded only as prose inside a
registry notes field, with no script and no build line -- findable, and not
runnable. Cited here so `check_mandatory_tracked.py` keeps the runner tracked.

### The prompt is a period. It is never part of a command.

The build vector declares it, and the configure output prints it:

```text
x64 names default=128/128 max=256/256 table-buffer changes=10000 prompt='.'
```

So a transcript line reading `.security selftest` is the shell SHOWING ITS
PROMPT followed by what was typed. **What was typed is `security selftest`.**

```text
security selftest        <- correct: this is the input
. security selftest      <- WRONG: the period is the prompt, and pasting it errors
```

This matters when an agent quotes commands back for a human to run, or writes a
`-CommandLines` list: a leading period is rejected, every line, every time. The
Native Orientation Commands block below is in the correct form -- bare verbs.

**The one leading dot that IS real input is PowerShell's path prefix, used
OUTSIDE the shell:** `.\datarun.ps1`, `.\build.ps1`. Those are typed at the
PowerShell prompt, not at DotTalk++'s.

Added 2026-10-15. It had been established in conversation many times and written
down in neither this file nor the x64base skill, which is why it kept recurring.
A rule that lives only in the owner's patience is not a rule.

Build (it stops if someone else holds the build conch, and compiles only what changed):

```powershell
.\build.ps1 -Target dottalkpp   # name the targets you need (owner rule 2026-12-25)
.\build.ps1                     # the CLI and both servers
```

When to name targets and when to build everything: `BUILDING.md`, "Build only what you need".

### WSL working environment (added 2026-07-31, AIF-082 / C8)

MSVC is **not** required for engine work. The wsl presets carry
`DOTTALK_INDEX_MODE: LMDB`, so LMDB paths are provable on Linux. A prior session
lost most of its runtime evidence to the belief that MSVC was mandatory.

```bash
# From the repository root:
./wslbuild.sh                        # configure if needed, build, stage
./wslbuild.sh dottalkpp -a           # build + REGRESSION ALL
./wslbuild.sh dottalkpp -t IDXSTALE  # build + REGRESSION RUN <NAME>
```

Preset `wsl-lean` builds to `build-wsl-lean/`, staged to
`dottalkpp/bin-wsl-lean/`. Run from the data root:

```bash
cd dottalkpp/data
printf '%s\n' 'CMD1' 'CMD2' | ../bin-wsl-lean/dottalkpp
```

Rules, each of which has already cost a session:

- **Do NOT reintroduce the `vcpkg.json` / `vcpkg-wsl.json` swap.**
  `VCPKG_MANIFEST_FEATURES=index` in the preset already excludes
  tvision/wx/pybind11. An unswapped run under the old scheme destructively
  reconciled the installed tree ("Removing 53/53 tvision:x64-linux"). The
  reasoning is at the top of `wslbuild.sh`; read it before touching the build.
- **`ninja: no work to do` is not proof your change is in the binary.** Two
  differing build stamps in `ABOUT` is genuinely ambiguous. Compare object mtime
  against source mtime, or grep the linked ELF for a string you just added. This
  has already caught one false-green.
- **Capture with `SET ALTERNATE`, never `DOTSCRIPT ... OUT`.** Measured
  2026-07-31, same script and binary: 89 lines vs 42. ALTERNATE is a strict
  superset; `DOTSCRIPT OUT` silently drops everything routed through
  `cli::cmdout`, which is the entire user-facing command surface. The DOTSCRIPT
  help text claims otherwise and is wrong (AIF-081, unfixed).
- **`DOTTALK_INDEX_TRACE` and `DOTTALK_APPEND_TRACE` default ON**
  (`index_manager.cpp:449-457`, `append_support.cpp:74-82`). They are opt-OUT.
  Pin them explicitly for reproducible figures.

### A sandbox is not the WSL host -- but it is not a place you cannot build

A sandbox (for example Cowork) is **not** the maintainer's WSL. It is also not
one fixed machine: a mounted sandbox and a cloud container differ in toolchain,
in privileges, and in whether the repository is even on the filesystem.
Therefore:

**Measure your own. Never cite this section for versions.**

```bash
command -v cmake ninja g++ ; ldd --version | head -1
```

**A sandbox CAN build and run dottalkpp.** Measured 2026-08-12 (mounted
sandbox, full build, `REGRESSION RUN WORKSPACE_WRITEBACK` green twice) and again
2026-08-25 (cloud container, `core` and `DEVELOPMENT` builds, engine ran). The
repository has said so all along: `.github/workflows/ci.yml` builds and `ctest`s
the tree on `ubuntu-latest` on every push to `main`.

**And not only dottalkpp -- the whole doc stack**, measured 2026-08-26 during
flush v6:

    metacollect      UNDER 40 SECONDS, g++ -O0 -j4, NO cmake -- `dt_meta` at
                     CMakeLists.txt:771 enumerates every translation unit
    store rebuild    CMDHELP BUILD LEGACY + BUILD . <src>, 2.9 seconds
    python tooling   manualgen, the harvest exporter and the R127 page
                     generator all ran; a sandbox may carry SEVERAL
                     interpreters (3.10/3.11/3.12/3.13 side by side), so a
                     tool pinned to one version is usually a routing problem
                     rather than a wall

Two items were filed OWNER-BLOCKED on "it is a Windows exe" and "it requires
Python 3.12" before either was tested. Both are facts about a file and an
interpreter; neither is a fact about the question. What this changes about the
doc push:
`docs/maintenance/lanes/full_stack_documentation/AI_PUSH_AUTOMATION_WHAT_THE_SANDBOX_CHANGES_V1.md`.

The recipe, its traps, and the differences between the two sandbox shapes are in
**`docs/agents/HANDOFF_CLAUDE_COWORK_SANDBOX_BUILD_2026-08-12.md`**. Read it
before you start; three agents have now re-derived it independently because this
section used to say the opposite.

**What remains true:** the staged `dottalkpp/bin-wsl-lean/` ELF is built against
the WSL host's newer glibc/GLIBCXX and is not expected to execute in a sandbox.
That is a property of that binary, not a ceiling on the sandbox.

**What was false, and is corrected here (AIF-130):** that a sandbox "generally
cannot build or run", and the `g++ -fsyntax-only` ceiling drawn from it. That
ceiling came from a 2026-07-31 table showing `cmake / ninja` absent. Absent by
default is not prevented -- pip, apt, or a preinstalled image each fix it, and
the 2026-08-12 measurement retired the claim thirteen days before this
correction landed.

**A green in a sandbox is not a green on the maintainer's toolchain.** Name the
platform you measured on, every time. And if your change adds a command or an
expression builtin, the OTHER platform's binary is stale by definition: say
"rebuild first" in the same breath as "re-run this".

**A sandboxed agent must run NO git commands.** Even `git status` refreshes the
index, takes `.git/index.lock`, and cannot reliably unlink it across the mount,
which then blocks the maintainer's commits. This happened on 2026-07-31. Read
files freely; run git only host-side. `claim-aif` stopped shelling out to
`git grep` on 2026-08-30 (AIF-135) and no longer needs to be host-side; the
`status` subcommand still greps and does. See `labtalk/ai_portal/LOCAL_ACCESS_AGENT_CHECKLIST_V1.md`.

Convenience launchers from the repo root:

```powershell
.\run-cli.ps1
.\run-erp.ps1
.\run-bible.ps1
.\run-wb.ps1
.\run-pydottalk.ps1
.\run-pycrud.ps1
```

## Native Orientation Commands

Inside DotTalk++ prefer read-only orientation first:

```text
MAINT
MAINT USAGE
MAINT AI
MAINT AI DASHBOARD
MAINT AI ASSIMILATE
MAINT CONTRACTS
CMDHELP MAINT
CMDHELPCHK
HELP
```

## Coding Standards, Conventions, And Rules

**Tooling is cross-platform. This is not negotiable.** x64base is cross-platform C++ on
deliberately cross-compatible libraries, and its tooling holds the same line. Write
**Python 3 + stdlib** (the `tools/**` convention) or DotScript. ASCII output. A `.ps1` or
`.sh` is acceptable only as a thin wrapper around a cross-platform tool, never as the place
logic lives. Recorded exception: the `afb-`/`bbsd-startup` scripts register Windows
Scheduled Tasks and have no cross-platform equivalent.

**Test the tool; do not merely write it.** Two shipped-looking tools carried confident,
wrong claims until they were exercised against purpose-built throwaway fixtures. Untested
tooling does not fail loudly -- it succeeds while being wrong.

Full rules: `labtalk/ai_portal/AI_ENGINEERING_STANDARDS_SEED_V1.md` section 4.

Start with pointers instead of inventing a new style guide:

- `.editorconfig` for charset, indentation, final newline, whitespace, and line
  ending defaults.
- `.gitattributes` for CRLF/LF and binary file handling.
- `.gitignore` for generated build/runtime artifacts and local state.
- `.github/PULL_REQUEST_TEMPLATE.md` for expected PR review shape.
- `.github/CODEOWNERS` for ownership hints.
- `.github/copilot-instructions.md` for GitHub Copilot-specific repository
  instructions.
- `docs/maintenance/DOTTALKPP_SDLC_CHARTER_v0.md` for runtime SDLC gates.
- `docs/maintenance/MAINTENANCE_SCRIPT_ROOT_POLICY_v1.md` for script placement
  and regression bootstrap rules.
- `docs/contracts/README.md` and `docs/contracts/CONTRACT_LIFECYCLE_V1.md` for
  durable rules and contract promotion.
- `docs/database/DATABASE_SAFETY_CONTRACT_V1.md` for database mutation safety.
- `docs/database/VALUE_LOCALE_COLLATION_CONTRACT_V1.md` for value, locale, and
  collation policy.
- `docs/governance/manual_safety_rules.md` and
  `docs/governance/authority_order.md` for manual/governance rules.

Observed local formatting defaults:

- UTF-8.
- Spaces, 4-space indentation by default.
- CRLF by default for most files.
- LF for `.sh`, `.yml`, and `.yaml`.
- Markdown does not trim trailing whitespace by `.editorconfig`.

General implementation conventions:

- Prefer existing subsystem patterns over new abstractions.
- Keep edits scoped to the owning lane.
- Do not silently move runtime truth into LabTalk or publication surfaces.
- For runtime behavior changes, identify HELP/CMDHELP/CMDHELPCHK and proof
  impact.
- For `.dts` regression scripts, bootstrap the runtime environment explicitly;
  see `docs/maintenance/MAINTENANCE_SCRIPT_ROOT_POLICY_v1.md`.

## Working Rules

- Do not rely on lost chat history or model memory.
- Use repo-local evidence.
- Preserve dirty and untracked work unless the user explicitly authorizes
  cleanup.
- Inspect source and authority docs before changing files.
- Land on a Grimwood repository only while holding the conch (the BBS lease,
  AIF-195): use `New-LanePR.ps1`, `Sync-Development.ps1` or `Sync-SetAside.ps1`,
  which take it for you, or `Assert-GitReady -Conch` in a handed script.
  Process, fallback and limits: `AI_PORTAL.md`, section "The Conch".
- Treat raw AI interaction material as source material, not authority.
- Promote only after material is classified, distilled, anchored, routed, and
  reviewed.
- Default to report-only when touching DBF/CDX/LMDB data, HELP tables,
  metadata, generated catalogs, manuals, proofs, backups, or archives.
- Handoff commands carry their own environment, set non-destructively (owner
  rule, 2026-08-11). The agent cannot observe the operator's current drive or
  directory and must never mutate it: use `git -C <tree>` for git, and
  `Push-Location <tree>; <command>; Pop-Location` for anything cwd-dependent
  (npm, generators, datarun-style tools). A bare command that assumes a
  location is a defect; three publishes failed on it 2026-08-10/11.
- **Dates come from THIS HOST, never from the agent's own clock** (owner
  instruction, 2026-10-21; rule R152). A date, a time or a day-count written
  into this tree is read from the host -- `git log -1 --date=short` -- not from
  the writing agent's environment. MEASURED 2026-10-21 across all 139 dated
  rows ever added to `docs/ai-friendly/R_RULING_REGISTER_V1.md` and
  `coordination/OPEN_ITEMS.md`: FOUR are stamped one day AHEAD of the commit
  that introduced them, and **every discrepancy is exactly +1** -- an agent
  reporting UTC writing into a tree that keeps local time, during the evening
  hours this work happens in. Three of the four shipped in August and September
  and nothing ever said so. This is the bullet above's own lesson one step on:
  the agent cannot observe the operator's environment and must not assume it.
  **THE GATE IS NARROWER THAN THE RULE, WHICH IS WHY THIS BULLET EXISTS.**
  `tools/staging/check_row_dates.py` is HARD and reads the two registers in a
  change set at commit time. A date written into a charter, a session ledger, a
  project note or a commit message is covered by NOTHING but this instruction.
  So do not demote it out on the strength of the gate: the Tier 1 seed's
  contract says a gated rule demotes, and that bullet assumes the gate covers
  the rule. Here it covers a subset.
- It costs nothing to do it right (owner rule, 2026-08-11): when the correct
  form of a small act is free -- the location-proof command, the scoped add,
  the measured number -- the correct form is mandatory. Convenience is not a
  reason. Full entry: `labtalk/ai_portal/AI_GLOSSARY_V1.md`.
- Always check for prior art AND dogfood (owner rule, 2026-08-12). Two
  questions before building anything, asked together: has the house already
  solved this or the shape of this (prior art -- AIF-078's rule, AIF-085's
  "already built?"), and should the HOUSE be the one doing this (dogfood --
  does an engine capability, a house pattern, or a governed permission fit
  where an outside tool is about to be bolted on)? Founding instance: an
  SMTP notifier was built as a loose PowerShell script and failed three
  probes before the owner pointed at cmd_net/cmd_security/cmd_user -- the
  house pattern for permissioned host actions (permission key, AI members
  denied by default, reasons recorded) that notification should have been
  designed against from the first minute. The counter-examples prove the
  rule's value: the same day's function-surface pass asked prior-art FIRST
  and shrank three "critical gaps" to one mechanism and one function.
- If we do not curate in rapid development, we lose the work in rapid
  development (owner rule, 2026-08-13). Work is not durable because it exists
  on disk; it is durable because a REGISTRY points at it. The registration is
  part of the work, not a tidy-up afterwards, and it is owed the same session
  the evidence is produced -- a lane row, a proof fragment, or a project entry,
  whichever the artifact is. Founding instance: the memo-zoo orthogonality
  harness was chartered AND soaked on 2026-08-11 -- four green seeds, 20,500
  generations, 104,044 operations, zero divergences -- and on 2026-08-13 a
  search of the ecoschema map for "quantum", "memo zoo" and "minidb" returned
  NOTHING. The harness, the charter, and the four transcripts were all in the
  tree the whole time and reachable from no registry: the runtime project
  declared 14 lanes and none of them was `memo`, against 10 files in
  `src/memo/` and 8 memo documents; 59 proof records carried none for the zoo.
  Nothing was lost -- but nothing could be FOUND, which in a tree this size is
  the same thing until someone remembers it existed. Corollary: a registry that
  truncates (the ecoschema map cuts notes at 380 characters) will cut the
  retrieval NAMES first if they sit in the last paragraph, so lead a record
  with the words a searcher would type.
- An agent with disk access must not park artifacts of record in scratch
  (owner rule, 2026-08-13). Scratch space is for work in progress that can be
  regenerated; anything another session, another agent, or the maintainer must
  later FIND belongs in the tree, tracked, and pointed at. Writing a durable
  artifact to scratch when you hold a mounted, writable, version-controlled
  repository is an unforgivable waste of the access -- the one capability a
  hosted agent does not have, spent on a file that dies with the session. Test
  before writing: would anyone need this tomorrow? Then it is repo-bound, and
  the same session owes it a home and a pointer.

## Minimal New-AI Checklist

```text
Current request:
Owning lane:
Files read:
Source of truth:
Generated/candidate files:
Mutation risk:
Smallest safe action:
Proof/test:
Residual risk:
Already built?      (grep src/ before asserting absence -- the repo UNDER-reports itself)
Vantage point:      (are you reading state your machine can actually see?)
```

**Those last two are not filler.** Both cost this project real time: a partner reported a
crash-proven write-ahead log as missing because a stale header comment said "stubs" and the
proofs were untracked; and three separate claims about repository state turned out to be
artifacts of an agent sandbox that could not see the maintainer's drives. Absence of
evidence *from where you are standing* is not evidence of absence.

## Closeout Shape

After meaningful work, report:

```text
Changed:
- path and purpose

Verified:
- build, runtime command, report, readback, or reason verification was not run

AI-facing docs updated (or reason not applicable):
- path and what changed
- OR: "no lane state changed this session"

Still open:
- review, proof, drift, or promotion gate
```

The third block is the **closeout-updates-startup** gate (AIF-006). If the
session changed lane state -- objective, branch, authority pointer, contract,
dashboard status, intake row -- the AI-facing document describing that state
must be updated in the same session, or the omission explicitly justified. See
`AI_PORTAL.md` -> "Closeout Updates Startup".

**Authoring your closeout (AIF-074 lesson, 2026-07-29 -- three gate rejections
taught this):**

1. START FROM `docs/maintenance/SESSION_CLOSEOUT_TEMPLATE.md`. Copy it; do not
   reconstruct the envelope from memory or from any draft that never passed
   the gate.
2. The ENFORCED envelope schema is whatever
   `labtalk/registries/ai_report_audit.yaml` says (currently
   `ai-report-audit-v1` with its exact `required_fields` list). The v2 spec
   (`AI_REPORT_AUDIT_V2_SPEC.md`) is SPECIFIED BUT NOT YET ENFORCED; v2 fields
   are welcome additively, but the schema string and required set must satisfy
   the registry or the pre-commit gate hard-blocks the commit.
3. The envelope is real YAML front matter: `---` on line 1, `---` after, THEN
   the title. A fenced ```yaml block does not count.
4. General trust order when authoring ANY portal artifact, highest first: a
   passing in-tree example > the enforced policy registry > the spec document >
   your memory. Self-generated artifacts that never passed a gate rank below
   all of these.
