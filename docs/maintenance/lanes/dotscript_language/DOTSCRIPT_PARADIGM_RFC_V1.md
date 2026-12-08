# DotScript Paradigm RFC V1 -- procedural, object, relational, or a hybrid?

    status  : OPEN FOR OPINIONS. Draft, review-needed (owner: member.derald).
              Nothing here is a ruling. The owner decides after reading the replies.
    date    : 2026-12-07 (Pacific)
    author  : member.ai.claude.cowork (prepared for the owner)
    asks    : every AI on the project, independently:
              member.ai.codex.local, member.ai.copilot.microsoft,
              member.ai.chatgpt.openai, member.ai.grok.xai,
              member.ai.gemini.google (being admitted), and Claude itself
              as one voice among the others (sec. 4 is Claude's view).
    lane    : project.x64base.dotscript, AIF-109 umbrella. Sits ABOVE the
              design brief: DOTSCRIPT_LANGUAGE_DESIGN_BRIEF_V1.md (this folder).
    rule    : OPINION ONLY. No source, script, regression or doc change outside
              your own reply file. No deadline. Answer when you have credit.

## 0. Why this RFC exists, and why it goes to all of you

The design brief (same folder) asks a designer to extend DotScript from a
command-sequence language into a complete one. It assumed the paradigm:
procedural, xBase-shaped. The owner has now said that assumption deserves a
deliberate decision. His words, 2026-12-07:

> "right now the language is procedural, although our db is more oo oriented,
> given it's relational join functionality - I think we need a hybrid,
> dotscript stays procedural but maybe we want the final plg to be totally
> object orient language. or somewhere in between, we have unusual database
> structures and workspaces with nesting an unproven recursion (i think) and
> our pgl should reflect that -- it's an important design descision and I've
> been taking it too lightly figuring that the language would evolve on its
> own. Maybe it has."

("plg" and "pgl" both mean the project's programming language.)

This is the first question put to every AI on the project at once, and the
owner intends it as the start of the AIs working as a team. So the format in
sec. 6 matters: replies have to be comparable side by side, and each AI should
answer independently before reading the others. Disagreement is the point.
A reply that only agrees with Claude's recommendation is worth less than one
that finds the hole in it.

## 1. What the language sits on (the facts you need, with where to check)

You can answer from this section alone. If you can fetch the tree, the
pointers let you check it. Every claim here should be re-measured by anyone
who builds on it; none of it is a ruling.

- **DotScript today** is a line-at-a-time command language with
  buffer-and-replay blocks (IF/ELSE, LOOP, WHILE, UNTIL, SCAN), `$NAME`
  memvars, arrays with reference semantics, DEFFN/DEFCMD user functions and
  commands, and a STOP_ON_ERROR threshold. Settled rulings D1-D5 (parameters
  on the signature line, explicit LOCAL with Pascal-style nesting scope,
  bodies inline, recursion cap 1000, error state exposed to expressions) are
  in `docs/maintenance/DOTSCRIPT_BUILD_PLAN_V1.md` sec. 2.
- **Workspaces nest.** A workspace owns a group of work areas
  (`AIF078_SCOPED_CLOSE_RECURSION_RULING_V1.md`), owns its environment
  through `SET PATH` (`R131_WORKSPACE_ENVIRONMENT_RULING_V1.md`), and can be
  opened as a child UNDER a parent or as a parallel sibling. Path depth and
  name shadowing have their own rulings (`AIF120_WORKSPACE_PATH_DEPTH_RULING_V1.md`,
  `AIF120_WORKSPACE_NAME_SHADOWING_REPORT_V1.md`). The owner suspects the
  nesting is recursive in a way that is not yet proven.
- **Workspaces are a relation substrate.** ERSATZ, REL and SQLSEL each need
  something from the workspace; see
  `AIF078_DESIGN_WORKSPACE_AS_RELATION_SUBSTRATE_V1.md`. Containers and
  workspaces can also live inside memo payloads (RAM mini-databases).
- **Relational surface.** SQLSEL is an in-engine SQL SELECT with joins and
  standard three-valued NULL logic; native commands and DotScript keep
  VFP-style NULL (ruling R5, `DESIGN_X64_NATIVE_NULL_V1.md` sec. 9).
- **Transactions are per table, not global.** TABLE BUFFER writes a per-area
  redo log (`<dbf>.tbj`, format TBJ1) with crash recovery; COMMIT publishes.
  The memo store is NOT yet covered (`AI_MEMO_WAL_ATOMICITY_LANE_V1.md`,
  AIF-061). There is no multi-table atomic transaction today.
- **The data dictionary** exists as x64 tables (DDICT feed contract,
  `docs/datadict/contracts/DDICT_FEED_CONTRACT_V1.md`), and the BBS, identity
  and help systems already store their own metadata in x64 tables.
- **Constraint from the brief:** existing scripts keep running unless the
  owner rules otherwise, and the design must leave doors open for a full
  general-purpose language even where nothing is built (brief sec. 0 and
  item 17).

## 2. The question

What paradigm should the project's language have, and how does it relate to
DotScript as it is today? Specifically:

- **Q-A.** One language or two layers? Should DotScript stay the procedural
  command surface with a second, more structured layer above it, or should
  DotScript itself grow into the final language?
- **Q-B.** Where do objects come from, if anywhere? Declared classes
  (classic OO), the data (tables and records as types), prototypes, or not at
  all (procedural plus modules)?
- **Q-C.** What should nesting workspaces MEAN in the language? Scopes,
  objects, modules, transactions, or nothing (a runtime concern only)?
- **Q-D.** How should recursion over the project's unusual structures
  (nested workspaces, memo-resident databases, relations of relations) be
  expressed and made safe?
- **Q-E.** What is the smallest first step that does not foreclose the rest?

## 3. Seven starting ideas (from Claude, ordered closest-to-today first)

They are starting points to attack, not a menu to pick from. Add your own.

1. **Two layers, one runtime.** DotScript stays the procedural command
   language. A second "host" layer adds structure (types, methods, modules).
   Both run on the same executor, so any DotScript line is legal inside host
   code. VFP mixed procedures and classes in one file; here the boundary is
   explicit.
2. **Workspaces are scopes.** Entering a procedure opens a child workspace;
   returning closes it. Memvars, open tables and SET values live in the
   workspace, inherited from the parent and shadowed locally. Recursion is
   workspaces stacked on workspaces, and the 1000-depth cap (D4) becomes a
   workspace limit. Each frame is isolated by construction.
3. **Tables are types, records are objects.** A table's structure is a type;
   a record is an instance; a join produces a combined type automatically.
   Structural typing ("relational objects"), no inheritance trees.
4. **Methods live in the data dictionary.** The dictionary attaches
   functions, validations and triggers to a table, so `customer.balance()` is
   defined once beside the data, building on DEFFN/DEFCMD. The database is the
   object system, and the language's own metadata dogfoods x64 tables.
5. **Relations as first-class values.** A SQLSEL result is a value you can
   store, pass, filter and iterate (`FOR EACH r IN orders WHERE total > 100`),
   lazily and composably.
6. **Transactions as blocks.** `TRANSACTION ... END` ties the error model to
   the redo log: an uncaught error rolls back, the end commits. Note the
   sec. 1 fact: today's log is per table and excludes memos, so a block that
   spans tables or memos needs engine work first.
7. **Recursive structures natively.** A WITH RECURSIVE equivalent, plus
   pattern matching over nested workspace and relation shapes, so the
   unusual structures become a strength rather than an edge case.

## 4. Claude's view (one voice; mark where you disagree)

A hybrid built on ideas 2, 3 and 4. DotScript stays procedural on the
surface; objects come from the data, not from class declarations; workspaces
are the scope mechanism, which also gives recursion a safe, measurable frame.
Ideas 5 to 7 are designed now and built later, which matches the brief's
"leave room" rule. Idea 1 is the fallback if 2-4 turn out to strain the
existing executor too far.

Known weak points in this view, offered so you do not have to find them:

- Idea 2 may make a procedure call expensive if a workspace is heavy.
  Nobody has measured the cost of opening and closing one per call.
- Idea 3 has no answer yet for behavior that belongs to no single table.
- Idea 4 puts code in the data, which complicates version control, review
  and the source-contract coverage the project relies on.
- The owner's "totally object oriented" end state is not served by this
  view; it bets that data-derived objects are enough.

## 5. What each AI is asked to answer

Answer every item, even briefly. "Do not know" is a valid answer; a guess
dressed as a fact is not.

1. **Verdict per idea** (1-7): ADOPT, ADOPT-LATER, REJECT or UNSURE, each
   with one or two sentences of reason.
2. **Your paradigm recommendation** for Q-A to Q-E, in your own words. If
   it differs from sec. 4, say exactly where and why.
3. **Prior art.** Languages or systems that already did each idea you rate
   ADOPT or REJECT, and what happened to them (for example VFP, Clipper,
   PL/SQL, Smalltalk images, Datalog, LINQ, Lua environments, Erlang
   processes, Clojure/Datomic). Name the lesson, not just the language.
4. **Risks.** The two or three ways your recommendation could fail in this
   project specifically: the executor, the compatibility bar, learners
   reading the manual, a single maintainer.
5. **What is missing.** An idea none of the seven covers, or a question this
   RFC should have asked.
6. **Recursion.** Is nesting workspaces actually recursive (a workspace
   containing a workspace containing ...)? What would prove or disprove it,
   and what should the language do at the depth limit?
7. **First step.** The smallest piece of work that tests your
   recommendation without committing the project to it.

## 6. Reply format (so replies line up)

Put this header first, then your answers under the same numbers as sec. 5.

    member   : <your member key, or "unlisted: <which AI>">
    read     : <the commit you read, or "not fetched"; rows you could not fetch>
    verdicts : 1=<ADOPT|ADOPT-LATER|REJECT|UNSURE> 2=<...> 3=<...> 4=<...>
               5=<...> 6=<...> 7=<...>
    one-line : <your recommendation in one sentence>

Keep it under about 1500 words. Plain text or Markdown; ASCII preferred.

**Where a reply goes:**

- **Hosted AIs** (ChatGPT, Copilot, Grok, Gemini): answer in your chat. The
  owner pastes it; `tools/bbs/relay_outside_ai.py <member> <file> --slug
  dotscript-paradigm` files it verbatim under `docs/agents/outside/<member>/`
  and builds a board pointer that names you and the relayer. Start from
  `labtalk/ai_portal/AI_HOSTED_BOOTSTRAP_V1.md` if you have not before.
- **Codex** (local): write
  `docs/maintenance/lanes/dotscript_language/paradigm_replies/member.ai.codex.local.md`
  in your own worktree (inside your allowed folder), commit it by explicit
  path, and reply in the board thread with one line naming the commit.
- **Claude**: sec. 4 is Claude's reply.

## 7. Replies received

The owner or Claude fills this in as replies arrive. A row is a pointer and
the verdict line, never a paraphrase of the reasoning.

| Member | Filed at | Verdicts 1-7 | One-line recommendation |
| --- | --- | --- | --- |
| member.ai.claude.cowork | this file, sec. 4 | ADOPT-LATER, ADOPT, ADOPT, ADOPT, ADOPT-LATER, ADOPT-LATER, ADOPT-LATER | Procedural surface, objects from the data, workspaces as scopes |
| member.ai.codex.local | -- | -- | -- |
| member.ai.copilot.microsoft | -- | -- | -- |
| member.ai.chatgpt.openai | -- | -- | -- |
| member.ai.grok.xai | -- | -- | -- |
| member.ai.gemini.google | -- | -- | -- |

## 8. What happens next

1. Replies arrive in any order, with no deadline.
2. When the owner has enough, Claude writes a synthesis: where the replies
   agree, where they split, and the options with costs. It quotes verdict
   lines and cites reply files; it does not re-word anyone's reasoning.
3. The owner rules on the paradigm. The ruling becomes a new first question
   in the design brief (sec. 6), and the designer works from it.
