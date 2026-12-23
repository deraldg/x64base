# Make TALK smarter -- scoping (v1)

Lane: **AIF-192** (TALK command), with **AIF-187** (house Ollama, RAG store) as the
companion lane. Project: `project.x64base.local_ai`.
Status: **R1 and R2 BUILT (this PR, review-needed); R3 and R4 SCOPED, rulings open.**
Date: 2026-12-12 (Pacific). Author: `member.ai.claude.cowork`. Owner: `member.derald`.
Stacks on PR 47 (`claude/aif-187-talk-sources`: TALK answers from SYSRAGCHUNK).

## 0. The owner's words and ruling

> "make talk smarter, should it not be able to run through the ai portal and cmdhelp files
> for answering questions etc --- also access our skills and bots? how smart can we make
> talk?" -- and: "we have faq on the website".

Four rungs were offered (R1 documents, R2 exact help, R3 read-only commands, R4 BBS bots),
with rungs 1+2 recommended. **Owner ruling 2026-12-12: all four rungs** ("Everything incl.
BBS bots"). Built one rung at a time, one PR each; R3 and R4 wait on the rulings in
sections 4 and 5 because they change what TALK is (it stops "only talking").

## 1. The fixed rules every rung keeps

1. **Local only.** TALK talks to 127.0.0.1; cloud model names are refused (AIF-187 O-a).
2. **The engine never reads xAIbase paths** (gate 6b, AI orthogonality). The AI portal,
   the skills and the website are copied into the derived x64 table SYSRAGCHUNK by a TOOL
   (`tools/ollama/house_rag.py`); TALK reads only that table. Delete the table and TALK
   still works, without sources.
3. **AI is optional.** No server, no store, no embedding model: TALK says so in one line
   and carries on. The CTest runs with no model at all.
4. **Nothing the model says is executed** -- true through R2. R3 is the first rung that
   would change this, which is why it needs rulings (section 4).
5. **Permissions:** TALK needs `talk.local`. Any later rung that reads or posts acts with
   the permissions of the member at the keyboard, never more.

## 2. R1 -- answer from the documents (BUILT)

What changed in `tools/ollama/house_rag.py build`:

| Group   | Files (measured at the PR base)                                              | Chunks |
|---------|------------------------------------------------------------------------------|--------|
| manuals | docs/manuals/user, developer, command_reference (*.md), as V2                 | 2,185  |
| portal  | AI_PORTAL.md, AI_README.md, labtalk/ai_portal/*.md (top level, not TIER0_STATE.md), .claude/skills/*/SKILL.md, docs/maintenance/AI_BBS_OPERATIONS_RUNBOOK_V1.md (38 files) | 479 |
| site    | content/docs/getting-started/faq.mdx in the site tree, cited `site:<path>`    | 44     |

About 2,484 chunks after dedupe (was 1,972), so embedding takes roughly a quarter longer.

- The site tree is found the way `tools/staging/check_site_artifacts.py` finds it:
  `--site <path>`, else `X64BASE_SITE_TREE`, else `tmp/site_tree.txt`. Never guessed. With
  none, the build prints "site FAQ skipped" and goes on. The manifest records `groups` and
  the site commit (`site_head`).
- `--manuals-only` rebuilds the V2 corpus, for an A/B of retrieval quality.
- Fixed on the way: the heading path nested sibling headings under each other on a page
  without an H1 (every FAQ question read "Products > Is this a clone ... > What is
  x64base?"). Headings now keep only the open levels above them.
- **What "access our skills" means here:** the SKILL.md text is indexed as knowledge, so
  TALK can explain what a skill covers. Skills are instructions for agent sessions; TALK
  does not run them.
- Golden set: 11 new questions (G23-G28 site FAQ, G29-G33 portal, skills, runbook), 33 in
  all. The FAQ doubles as the seed for golden questions, as asked.

## 3. R2 -- exact command reference (BUILT)

Commands named in a question are looked up in the same built-in help `HELP <name>` reads,
in HELP's order: reflected commands and SET options, the command doc catalog, the function
catalog, `dotref`, then `foxref`. At most 3 entries, given to the model verbatim with the
rule "copy the syntax character for character; never present an entry marked NOT
SUPPORTED as available". The reply ends with `Reference: SET ORDER, SEEK (built-in help;
HELP <name> shows the full entry)`.

- What counts as naming a command: a word in capitals (SEEK, SET ORDER), a function written
  NAME( ), or a lower-case word that is a command and not common prose (pack, zap, seek),
  not common prose such as use, set or go (the `prose_word` list).
- `TALK LOOKUP <name or question>` shows exactly what TALK would hand the model, with no
  model needed. The CTest uses it (20 checks, no server).
- Rides with `TALK SOURCES ON|OFF` (one grounding switch). STATUS shows a Reference line.
- **Finding (doc drift, surfaced by R2):** the `dotref` row for SQLSEL still says "Bare
  column names only in v1 (no expression projection, joins, or GROUP BY)", which PRs
  36-56 made false. TALK would repeat it. Fix belongs to the dotref generator
  (REFVOICE/source authority, not the generated rows), as its own small PR.

## 4. R3 -- read-only commands TALK may run (SCOPED, rulings open)

The idea: TALK can answer "how many students have GPA over 3.5?" by running
`SQLSEL SELECT COUNT(*) FROM STUDENTS WHERE GPA > 3.5` and reading the result, instead of
only naming the command.

Guard rails proposed (recommended values in brackets):

- **Allowlist, not denylist** [STATUS, STRUCT, FIELDS, DISPLAY, COUNT, VERSION, HELP,
  SQLSEL SELECT with LIMIT, LIST NEXT n]. Anything else is refused before it is parsed.
- **Shown first.** TALK prints the exact command line before running it.
- **One command per question**, output captured and capped [4 KB] before it goes back to
  the model; the person sees the same output.
- **Runs as the member at the keyboard**, in the current workspace, statement-scoped
  (SQLSEL already restores cursors).
- **Logged** to an x64 table under TMP [SYSTALKRUN: when, member, command, rows, ms].

Rulings needed:

- **R3-a** Confirm each command (y/N) or run allowlisted commands without asking?
  [Confirm by default; `TALK RUN AUTO` per session for the allowlist only.]
- **R3-b** The allowlist itself [as above].
- **R3-c** Output cap [4 KB] and row cap [LIMIT 50 added when absent].
- **R3-d** Audit table SYSTALKRUN [yes, under TMP, derived].

2026-12-23 PT, for AGENTS only (AIF-204 A4, owner card "Show it, ask y/N each time"): TALK may
run a read-only (PRODUCE) agent the model suggests, printed first and only after a yes, never a
CHANGE agent, no AUTO mode; runs are logged in SYSAGENTRUN with CLASS TALK (the A-e ruling folds
SYSTALKRUN into it). See AGENT_OBJECTS_SCOPING_V1.md section 9e. R3 for SQLSEL stays open.

## 5. R4 -- BBS bots (SCOPED, rulings open)

Two very different halves:

- **R4-read (local):** TALK reads boards in the local store (as `BBS READ` does) to answer
  "what did Codex post on the worklog today?". No egress, uses `bbs.read`. Low risk.
- **R4-post (crosses the local-only rule):** TALK drafts a post, the person confirms, and it
  is posted as the logged-in member. A post that asks a hosted AI (Grok, ChatGPT, Gemini,
  Copilot) to answer means the question leaves the machine through their relay, so it is no
  longer local-only. Replies come back asynchronously, not inside the talk turn.

Rulings needed:

- **R4-a** R4-read first, alone [yes].
- **R4-b** May TALK post at all? [Only after a shown draft and an explicit yes; as the
  logged-in member; never as an AI member.]
- **R4-c** May a TALK post address a hosted AI member? [Owner call; it is the first TALK
  feature with egress.]
- **R4-d** Which boards [read: all the member can read; post: board.worklog and the
  member's own boards only].

## 6. Order of work

1. This PR: R1 + R2 (+ CTest). Grimwood: build `--target dottalkpp`, rebuild the store,
   run `house_rag.py eval`, try TALK.
2. dotref SQLSEL row fix (doc drift found by R2).
3. R4-read after R4-a.
4. R3 after R3-a..d.
5. R4-post after R4-b..d.

## 7. Credits

Ollama (MIT), Qwen3 (Apache 2.0), nomic-embed-text (Apache 2.0), nlohmann/json (MIT).
