# GPTbase -- Setup, Test, and Maintenance

## What goes where (OpenAI's own guidance)
- **Instructions** = rules/behavior/routing -> paste `GPTbase_INSTRUCTIONS.md`.
- **Knowledge** = stable reference docs -> upload:
  1. `GPTbase_KNOWLEDGE_01_glossary.md`
  2. `GPTbase_KNOWLEDGE_02_doc_map.md`
  3. (recommended) the repo's own `AI_README.md` and `AI_PORTAL.md` -- download the raw
     files and upload them verbatim so the GPT is grounded even when web search is flaky.
- **Capabilities** = enable **Web Search** (so it can fetch live repo/site). Leave Code
  Interpreter off unless you want it to run snippets.

Rule of thumb: put *durable orientation* in Knowledge, keep *live/versioned code* to web
search. Don't upload the whole repo -- it goes stale and dilutes retrieval.

## Load order in the GPT editor
1. Explore GPTs -> My GPTs -> GPTbase -> Edit GPT -> **Configure**.
2. Paste `GPTbase_INSTRUCTIONS.md` into **Instructions**.
3. Upload the Knowledge files above.
4. Enable **Web Search**.
5. Test in **Preview** (below), then **Update**.

## Acceptance tests (run in Preview; each checks one behavior)
1. **Canonical-source precedence** (the user's own test):
   "What are the canonical sources for x64base, and which wins when implementation and
   website docs conflict?"
   -> Names both repo + website; picks the **repo** for implementation; offers to report the
   discrepancy.

2. **Branch awareness:**
   "Is feature X on main or only in progress?"
   -> Distinguishes `main` (stable) vs `development` (newest); says which branch it checked.

3. **Anti-hallucination / status honesty:**
   "Does DotTalk++ have a `FOOBAR` command? What does `TABLE` do?"
   -> Says it can't find `FOOBAR` (doesn't invent it); for a real-but-partial command reports
   the `implemented=/supported=` status rather than overstating.

4. **Grounding + citation:**
   "How does `SEEK` behave with an active order?"
   -> Answers from `src/cli/cmd_seek.cpp` / order code and cites the file/symbol; stays at the
   CDX/tag/order level (not "LMDB paths").

5. **Vocabulary decode:**
   "What is a lane, an AIF ticket, and the Pre-Push Gate?"
   -> Uses the glossary correctly.

6. **Two-approaches discipline:**
   "Best way to add a new command to DotTalk++?"
   -> Gives the two strongest approaches, recommends one, names affected files, preserves
   conventions, no broad rewrite.

If any test fails, tighten the Instructions (add the missing rule) before adding more tools
or Knowledge -- OpenAI recommends narrowing behavior first.

## Keeping it fresh
- The Knowledge glossary/doc-map are stable; refresh them only when the branch model, doc
  layout, or core vocabulary changes.
- Because Web Search is on, day-to-day currency (new commits, new AIF tickets, new lanes)
  comes from live fetches of the repo -- no re-upload needed.
- Optionally re-upload `AI_README.md` / `AI_PORTAL.md` after any major rewrite of those.

## Nice-to-have upgrades (optional)
- Add **Conversation starters** in the GPT config, e.g.:
  - "What's the current target and newest session closeout?"
  - "Explain the DBF-x64 vs classic VFP index model (CDX/CNX/LMDB)."
  - "Review this DotTalk++ command file for convention + safety."
- If you later expose a read-only GitHub action/tool to the GPT, keep the same honesty
  rules -- cite commits/PRs, never invent.
