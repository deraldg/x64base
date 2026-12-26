# AI Roles in x64base -- Taxonomy V1

**Status:** source-defined. **Lane:** AIF-058 (continues run AIPR-20260725-001).
**Owning project:** `project.ai_friendly`. **Evidence class:** `source-defined`.

Purpose: name the kinds of AI in the system and what each can and cannot do, so nobody confuses an
**advisor** with an **agent**, or a **local model** with a **member**. This is the first entry in the
portal's capability inventory (bleeds ignorance -- see `AI_PORTAL_HARDENING_LANE_V1.md`).

There are three kinds. They are not interchangeable.

## Who runs the project -- the owner's roles and the Orchestrator

*Added 2026-12-25 on the owner's words: "Orchestrator = Assistant, Organizer, Orchestrator (you
currently, chatgpt prior). Architect Designer Owner Maintainer = me."*

| Role | Held by | What it covers |
|---|---|---|
| **Architect** | Derald Grimwood (`member.derald`) | Decides the structure: what the parts are and how they fit |
| **Designer** | Derald Grimwood | Shapes how it looks, reads and behaves for the people who use it |
| **Owner** | Derald Grimwood | Has the final say: approves, merges, publishes, sets direction |
| **Maintainer** | Derald Grimwood | Keeps it running and correct over time |
| **Orchestrator** | Claude (Anthropic) now; ChatGPT (OpenAI) before | Assistant, organizer and orchestrator, as below |

The motto of the whole system is the owner's: **"Casa mia, regole mie."** (Italian, the main
form, because Italian is the site's second language.) In Spanish: *"Mi casa, mis reglas."* In
English: "My house, my rules." (Owner, 2026-12-25.)

The Orchestrator does three things:

1. **Assistant** -- answers the owner, drafts, and does the work asked for.
2. **Organizer** -- keeps the queues, the board, the records and the project memory in order.
3. **Orchestrator** -- splits work into lanes, hands it to the right agent, and brings the results
   back together for the owner.

What the role is not:

- **Not authority.** It adds no permission. The Orchestrator proposes; the owner approves, merges
  and publishes (`AI_PORTAL.md`, "Ownership and Authorship").
- **Not a steward.** A steward drives one lane. The Orchestrator works across lanes, and may also
  be the steward of some.
- **Not a fourth kind of AI.** It is a seat held by one of the doers in section 1, and it can pass
  from one AI to another, as it already has. The work must still run with the seat empty (see "the
  rule that keeps AI optional" below).
- **Not the software word.** Several older documents call a script that runs other scripts an
  "orchestrator". That is a different sense.

## 1. Doers -- agent partners (members)

Grok (`member.ai.grok.xai`), Claude/Cowork (`member.ai.claude.cowork`), Codex (`member.ai.codex.local`).

Agentic. They **authenticate** with owner-issued tokens, read the seeds, propose and deliver **source
changes** (as change packages, Outside-AI Delivery Rule), and leave **worklog handoffs**. Bounded by
RBAC: `role.ai_partner` never gets `source.mutate` or `host.network.egress`. **These are the ones that
do the work.** They have member rows and identities.

## 2. Local brain -- Ollama (AFB isolated)

*Credit: **Nathaniel A. Strickland** -- the Ollama local model. See `CREDITS.md`.*

**Not a member; no identity row** (that is correct, not an omission). It is the CHAT backend:
`BBS CHAT` -> `127.0.0.1:11434`, gated by `chat.invoke`, and -- the whole point of the AFB air-gap --
it answers **while egress is Blocked** (loopback exempt).

Role: the **isolated local inference engine.** Today: conversation behind `CHAT`. Natural next:
local **summarize / triage / draft** over board and portal content -- with nothing leaving the
machine. Its value is exactly that privacy: inference you can run over sensitive project data
egress-blocked.

Not autonomous. To become a posting member (`member.ai.ollama.local`) it needs an **agent harness** (a
loop that reads boards, prompts the model, posts back) -- which does not exist, and which pairs with
the M4.1 concurrency / duplex work. The raw model is a service, not an agent.

## 3. Hosted advisor -- GPTbase (OpenAI Custom GPT)

*Credit: **Nathaniel A. Strickland** -- GPTbase. See `CREDITS.md`.*

**Not a member; cannot touch the repo.** A hosted GPT loaded with a curated x64base knowledge bundle
(~20 files). Role: the **"ask the project expert" front-end** -- orientation, explain a subsystem,
draft, rubber-duck -- for a human or an agent.

Advisory, not authority. Two caveats that must stay visible:

- **Cloud-hosted, so NOT egress-isolated.** Do not feed it anything that must stay local -- that is
  Ollama's job. GPTbase is for public/shareable project knowledge.
- **Its knowledge is a SNAPSHOT** of the bundle at load time. It goes stale ("ether") unless the
  bundle is refreshed. Treat its answers as informed suggestions to verify against source, never as
  the source of truth.

## Boundaries to keep (ignorance-bleeding)

- An **advisor (GPTbase) is not an agent**: it cannot authenticate, act, or deliver a change package.
  Route its output through a real agent-member + the change-package contract.
- A **local model (Ollama) is not a member**: it needs a harness before it can post or act.
- Only the **agent-members** deliver change under the Outside-AI Delivery Rule.

## Where each fits the workflow

| Need | Use |
|---|---|
| Orientation / explain a subsystem | GPTbase (hosted, knows the bundle) or the portal seeds (authoritative, in-repo) |
| Private inference over board / lane content | Ollama (egress-blocked, local) |
| Actually change source / leave handoffs | the agent-members (Grok, Cowork, Codex) |

## Capture-while-hot

GPTbase's knowledge bundle is a snapshot; **refresh it when the project moves or it goes ether.** Same
discipline that produced this taxonomy -- write it down while it is fresh, or the boundary is lost and
the next person makes a local model a member, or trusts a stale hosted advisor as truth.

## The four layers, and the rule that keeps AI optional

*Added 2026-12-03 on an owner request. The roles above say which AI does what; this section says
where AI sits in the tree, and what must not depend on it.*

| Layer | What it is | Where it lives |
|---|---|---|
| **x64base** | The engine: storage, indexes, memo, expressions, SQLSEL, the product binaries | `src/`, `include/`, CMake |
| **DotTalk++** | The command surface people use, and the test bed that proves it (regression specs, DotScript) | `src/cli/`, `dottalkpp/`, `tests/` |
| **LabTalk** | Tooling and process: build and promotion scripts, gates, lanes and their claims, runs, proofs, rulings | `tools/`, `labtalk/` (except `ai_portal/`), `coordination/` |
| **xAIbase** | The AI context layer: front doors, seeds, recall, memory, skills, AI-portal registries, AI handoffs | see below |

**The rule: AI is optional and orthogonal.** Everything AI-side is plain text and scripts in git.
Human-only development (build, test, claim a lane, commit, promote, publish) must keep working if
every AI tool disappears. Optional AI features in the product are allowed when they fail cleanly
without the AI: `BBS CHAT` reports an error when the local Ollama is not running, and nothing else
needs it.

**What counts as xAIbase.** AI-only material: `CLAUDE.md`, `AGENTS.md`, `AI_README.md`,
`AI_PORTAL.md`, `.claude/`, `labtalk/ai_portal/`, `docs/ai-friendly/`, `docs/agents/`,
`tools/ai_plugins/`, `tools/memory/`, `src/AIPortal/`, the AI-portal registries in
`labtalk/registries/` (`ai_*`, `portal_*`, `agent_assignment_*`, `aif136_*`) and the Copilot agent
files under `.github/`. The authoritative list is the `AI_ROOTS` table in
`tools/staging/check_ai_orthogonality.py`; this paragraph restates it for reading and the script
wins where they differ.

**What does not count, by owner ruling 2026-12-03.** Lane claims (`coordination/aif/`), run and
proof records, lessons, and `tools/coordination/` are LabTalk process. People use them too
(`AIFgen.ps1` defaults to `member.derald`), so "AI disappears" must not take the lane history
with it.

**The two directions, enforced by the pre-push gate (check 6b):**

- *Forward:* no CMake file, product source (`src/`, `include/`, `bindings/`, `gui/`), packaging
  script or build entry script references an xAIbase path in code. Comments are stripped first;
  citing a ruling in a comment is documentation, not a dependency.
- *Reverse:* the build scripts, `AIFgen.ps1`, the lane allocator, the pre-push gate and its role
  guard, and every CMake file never invoke an AI CLI, call a hosted AI endpoint, or read an AI
  provider API key.
- *Structure:* `src/AIPortal/` holds `.cpp` drafts with native names inside the product source
  tree, and a single exclusion in `src/CMakeLists.txt` keeps them out of `dottalkpp`. While a
  compilable file lives there, that exclusion must exist.

Known exceptions sit in `tools/staging/ai_orthogonality_allowlist.txt`, one line per (file, layer
root), each with a reason. A new root named from an allowlisted file still blocks, and a line that
stops matching is reported as FIXED so the list cannot only grow.

**Measured 2026-12-03, when the gate was wired:** 0 new forward references, 0 reverse, structure
ok. Three soft spots were found and left as they are:

1. `MAINT AI` (`src/cli/cmd_maint.cpp:209-255`) prints 18 xAIbase paths as display text. The engine
   never opens them (allowlisted). It spells `docs/AI-Friendly`, which is wrong on Linux, and its
   reading order predates the `AI_README.md` front door.
2. `src/AIPortal/` (71 tracked files of AI session material) is xAIbase living inside the product
   tree. Moving it out would retire the structure check.
3. Six of the pre-push gate's checkers live in `labtalk/ai_portal/`. They are plain Python, and the
   gate skips a missing checker with a notice, so this is not a dependency on an AI tool.

## Provenance

AIF-058, 2026-07-25, continues run AIPR-20260725-001. Companion lanes: AFB/Ollama isolated runtime
(`app.labtalk.afb`), GPTbase hosted GPT, AI-BBS worklog/handoff (AIF-057). First artifact of the
portal capability inventory called for in `AI_PORTAL_HARDENING_LANE_V1.md`.

Layer map and the AI-orthogonality rule added 2026-12-03 (owner request, project thread "Document
xAIbase layer and enforce AI orthogonality"); gate `tools/staging/check_ai_orthogonality.py`.
