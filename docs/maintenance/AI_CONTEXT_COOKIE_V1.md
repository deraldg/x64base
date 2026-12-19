# AI context cookie: owner-side context for outside web AIs (V1)

Date: 2026-12-18 PT. Owner: member.derald. Author: member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm
(Claude, project thread "Scope an owner-side context cookie for web AIs").
Lane: AIF-057 (hosted-AI front door). Dev-queue item: DQ-0109.
Status: BUILT (step 1). Owner rulings: K-b = option B (decision card,
2026-12-18 4:54 PM PT); K-a and K-c..K-l "go as recommended" (4:55 PM PT).

## 0. How to use it (owner)

    python labtalk/ai_portal/generate_ai_cookie.py seed
    python labtalk/ai_portal/generate_ai_cookie.py checklist --member member.ai.copilot.microsoft
    python labtalk/ai_portal/generate_ai_cookie.py render --member member.ai.copilot.microsoft --tier pocket
    python labtalk/ai_portal/generate_ai_cookie.py render --all --tier both
    python labtalk/ai_portal/generate_ai_cookie.py check

1. `seed` rebuilds the x64 table SYSAICOOKIE (owner folder, outside the tree)
   from `labtalk/ai_portal/ai_cookie/facts.csv` (public, committed) plus the
   optional `owner_facts.csv` in the owner folder (never committed).
2. `checklist` prints how to turn that AI's own memory off.
3. `render` prints a cookie; paste it as the first message. `--include-owner`
   adds owner rows. `render --all` writes every cookie to `<owner folder>/cookies/`.
4. File the AI's answer with `tools/bbs/relay_outside_ai.py ... --cookie <id>`
   so the record shows which cookie it saw.
5. `check` exits 3 when the table or a written cookie is stale (facts or the
   dev queue changed); then run `seed` and `render --all` again.

Owner folder: `%LOCALAPPDATA%\x64base\ai_cookie` on Windows (override with
`--owner-dir` or `X64BASE_AI_COOKIE_DIR`). Every row, owner rows too, is
refused if it carries an e-mail address, a secret word, a long token, a
user-profile path, a phone number or non-ASCII text.

Credits (K-k): the design follows the owner's Frontal_Mem thesis (memory is
human-side; `labtalk/ai_portal/FRONTAL_MEM_POINTER_V1.md`); the name borrows
the web's HTTP cookie (Lou Montulli, Netscape, 1994), turned around: here the
person keeps the cookie, not the site.

---

## 1. The ask, in plain words

Microsoft Copilot (and the other web AIs) want to collect and keep facts about
Derald so they can personalize. Derald would rather keep that information on
his own side. A "context cookie" is a small text block, owned and stored by
Derald, that he pastes or attaches at the start of a chat. The AI learns what
is in it for that one chat only, with its own memory turned off. Derald then
asked that it be "part of our current system", so the lead option below makes
it an x64base thing: facts kept in an x64 table, a generator built with our own
tools, a staleness check, and replies coming back through the existing relay.

Key assumptions:

- A1. The cookie holds public project facts by default. Personal, family,
  health, money, credentials, tokens and email addresses never go in it.
- A2. "Owner side" means Grimwood under Derald's control. Nothing is sent to
  an AI unless Derald pastes it himself.
- A3. Turning off an AI's memory stops it from *remembering* across chats. It
  does not stop the vendor from *keeping logs* of the chat (see section 5).
  The cookie limits what the AI learns; it is not a privacy guarantee.
- A4. Scope only. No tree edits until Derald rules.

## 2. Prior art (rule: check first)

In our tree:

| What exists | Where | How the cookie reuses it |
| --- | --- | --- |
| Hosted-AI bootstrap, a generated, size-limited onboarding block for URL-only AIs, with a `--check` staleness gate (exit 3 when stale) | `labtalk/ai_portal/AI_HOSTED_BOOTSTRAP_V1.md`, `labtalk/ai_portal/generate_hosted_bootstrap.py` | The cookie is its short, paste-sized sibling. Same generator pattern, same `--write/--check`, same "GENERATED FILE" banner. The cookie can end with the bootstrap URL for AIs that can fetch. |
| Frontal_Mem thesis: "the model is stateless; long-term memory lives human-side in the owner-controlled store" | `labtalk/ai_portal/FRONTAL_MEM_POINTER_V1.md` (body human-side) | The cookie is this thesis applied to vendor AIs: memory stays with Derald, the AI gets a briefing per chat. Cite it as the design basis. |
| GPTbase bundle with a manifest (sources, sha256, bytes, `sensitivity: public`, as-of date) | `docs/ai-friendly/gptbase_bundle_v1/bundle_manifest.json` | Reuse the manifest shape for the cookie's provenance stamp (as-of, sha, sources, sensitivity). |
| Outside-AI member keys (chatgpt, copilot.microsoft, grok, gemini) | bootstrap section 2, identity catalog | Each cookie is rendered per member key, so it can say "you are member.ai.copilot.microsoft". |
| Reply filing: `relay_outside_ai.py` files the AI's answer verbatim under `docs/agents/outside/<member>/` and prints the board pointer | `tools/bbs/relay_outside_ai.py` | The return path already exists. Add one field: which cookie id the AI was given. |
| Dogfood rule: DDL schema_json_v1 + DDL SEED, x64 tables, pydottalk for Python that touches x64 tables | project memory, cmd_ddl.cpp | The fact store is an x64 table made by DDL; the generator reads it through pydottalk. |
| SYSAIASSET / SYSAISHARE proposal (who can share what, where) | `docs/ai-friendly/AI_MEMBER_ASSETS_SURVEY_V1.md` (proposed, not built) | A cookie row is a kind of "share": owner to AI, per chat. Keep the column names compatible so they can merge later. |
| Hosted lab / MCP server (AIF-183) | project memory `hosted-lab` | Later rung: ChatGPT, Gemini and Grok accept custom MCP and could fetch the cookie on request. Consumer Copilot does not (checked 2026-12-16). |
| Pass Runner (AIF-193) scheduled passes | project memory `passes-schedule` | Optional weekly `--check` pass so a stale cookie is reported. |

Outside prior art: ChatGPT custom instructions, Copilot and Gemini "saved
info", and Claude projects all solve the same problem but store the facts on
the vendor side, which is what Derald wants to avoid. Paste-a-system-prompt
"persona cards" are common practice. Nothing found that keeps the facts
owner-side with provenance, which is the gap.

Gap list (build only these): G1 a fact store with a sensitivity column; G2 a
per-AI renderer with a size budget; G3 a provenance stamp in the text; G4 an
owner checklist of each AI's memory settings; G5 a cookie-id field in the
relay.

## 3. Options

**Option A. Plain file, hand-kept.** A markdown file Derald edits and pastes.
- Pro: zero build, ready today.
- Con: drifts silently, no sensitivity check, not part of the system (against
  Derald's "part of our current system" and the dogfood rule).

**Option B (recommended). x64 fact table + generator, like the bootstrap.**
- `SYSAICOOKIE` x64 table, made by a DDL schema_json_v1 file and seeded by
  DDL SEED. One row per fact: FACT_ID, TOPIC, TEXT, SENSITIVITY
  (public/owner), AUDIENCE (all or a member key), PRIORITY (what to drop
  first when over budget), SOURCE (a checkable anchor: path, URL, commit),
  AS_OF.
- Generator `labtalk/ai_portal/generate_ai_cookie.py`, a twin of
  `generate_hosted_bootstrap.py`: reads the table through pydottalk, renders
  one cookie per member key, fills by priority up to the size budget, stamps
  it, and supports `--write` and `--check`.
- Public rows and the schema are committed. Owner rows live in an untracked
  owner store (same pattern as the BBS tokens in `%LOCALAPPDATA%\x64base\`).
- Pro: dogfoods DDL, x64 tables and pydottalk; staleness is caught; every fact
  has an anchor (same rule as the News ledger); sensitivity is enforced by the
  generator, not by memory.
- Con: about a day of work; one more table.

**Option C. Engine command (for example `AI COOKIE MAKE <member>`).**
- Pro: most "in the system"; students could run it.
- Con: puts xAIbase-layer content into the engine, which the AI-orthogonality
  gate (prepush 6b) exists to prevent. Recommend not, or only as a later thin
  wrapper that calls the tool.

**Option D (later rung). Serve the cookie over the MCP server (AIF-183).**
- Pro: ChatGPT, Gemini and Grok could pull it themselves, still from Grimwood.
- Con: needs the AIF-183 security review; Copilot can't use it, so paste stays.

## 4. What goes in the cookie (draft for the public layer)

1. Stamp: `x64base context cookie <id> for <member key>, as of <PT date>,
   sha <12 hex>. Use for this chat only; please do not save it to memory.`
2. What x64base is, in three lines: origin (1993), the four layers
   (x64base / DotTalk++ / LabTalk / xAIbase), what is current.
3. Where the truth is: x64base.com, repo branch `development`, bootstrap URL.
4. Your role: read, review, propose; you change nothing; how replies come back.
5. What we are working on now (top 3 to 5 lanes, from a table row, not prose).
6. House rules that matter to an outside AI: gold standard, cite sources,
   never invent file contents, ASCII in anything filed.
7. Optional, owner layer only, and only rows Derald marks: working preferences
   such as "plain words, show the plan first".

Never in it: names of family members, health, school details beyond what is
already public, money, any email address or token, Grimwood paths that are
not already public.

Size budgets (proposed; Derald can test the first one):

| Tier | Budget | For |
| --- | --- | --- |
| Pocket | 3,500 characters | Consumer Copilot. A third-party guide (fast.io, reviewed 2026-09-25) says signed-in Copilot takes about 4,000 characters per message. Not confirmed by Microsoft. |
| Standard | 12 KB, sent as an attached .md | ChatGPT, Gemini, Grok, and Copilot as an attachment. |
| Full | the hosted bootstrap URL | AIs that can fetch URLs. |

## 5. Turning off each AI's own memory (checked 2026-12-18)

These are what the vendors and guides say today; menus move, so the generator
should print this checklist with its as-of date.

- **Microsoft Copilot:** Settings, then Personalization: turn off *Saved
  memories* (this also disables *Chat history* personalization). Turning it
  off does not delete old memories: use *Delete all memories*. For one-off
  chats, *Start a new temporary chat*, which does not read or store
  personalized info. Source: Microsoft Support, "Manage Copilot Memory" and
  "Personalize what Microsoft Copilot remembers" (updated 2026-11-19). The
  articles mix consumer and work-account wording, so check the screen.
- **ChatGPT:** Settings, Personalization, Memory: turn off *Reference saved
  memories* (also turns off *Reference chat history*). Or use *Temporary
  Chat*, choosing "Unpersonalized" before starting; it does not create or
  update memories. Separately, Data controls, *Improve the model for
  everyone* off stops training use. Source: OpenAI Help, "Memory in ChatGPT"
  and "What is a temporary chat".
- **Gemini:** Settings, Personal context: turn off *Your past chats with
  Gemini*. Since November 2026, Gemini History is split in two: *History*
  (how long chats are kept; off still keeps about 2 months) and *Help train
  generative AI models with: chat content* (on by default; turn off).
  *Temporary Chat* keeps a chat up to 72 hours and does not personalize or
  train. Sources: Google blog "Temporary Chats" (2025-08-13), 9to5Google
  2026-11-24.
- **Grok:** Settings, Data Controls: turn off *Personalize with memories*
  ("Personalize Grok with your conversation history" on web). The ghost icon
  starts a *Private Chat* that is not saved or used for personalization.
  Source: allthings.how guide (third party; xAI page not found).

Limit to state plainly: none of these stop the vendor keeping a log for a
while. The cookie's own line "please do not save this to memory" is a request,
not a control. The real protection is that only public facts go in.

## 6. Rulings (all approved 2026-12-18 PT as recommended)

| ID | Question | Recommendation |
| --- | --- | --- |
| K-a | Name | "AI context cookie" in prose; table SYSAICOOKIE; no engine command name taken. |
| K-b | Shape | Option B (x64 table + generator). D later. Not C. |
| K-c | Content scope | Public layer by default; owner layer allowed only for rows Derald marks; generator refuses e-mail/token patterns. |
| K-d | Where it lives | Schema + public rows committed; owner rows and rendered cookies in an untracked owner folder. |
| K-e | Size tiers | Pocket 3,500 chars / Standard 12 KB / Full = bootstrap URL. |
| K-f | Refresh | On demand + `--check`; optional weekly pass in the Pass Runner. |
| K-g | Provenance | Stamp with id, member key, PT date, sha; relay_outside_ai.py gets `--cookie <id>`. |
| K-h | Per-AI renders | One cookie per member key (role line and size differ). |
| K-i | Memory checklist | Printed by the generator with its as-of date (section 5). |
| K-j | Merge with SYSAISHARE | Keep columns compatible; merge if SYSAISHARE is built. |
| K-k | Credits | Credit Frontal_Mem thesis and the HTTP-cookie metaphor in the manual page. |
| K-l | First step | Build B with 15 to 20 public rows, render the Copilot pocket cookie, and Derald test-pastes it once. |
