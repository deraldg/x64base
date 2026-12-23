# Agent objects -- scoping (v1)

Lane: **AIF-204**, lane `agent_objects` under `project.x64base.runtime`, claim `coordination/aif/AIF-204.claim`.
Status: **SCOPED; rulings A-a..A-j APPROVED 2026-12-15 9:24 AM PT, all as recommended.** A1 next,
on its own branch, merged after the comparison-test engine freeze lifts.
Date: 2026-12-15 (Pacific). Author: Claude (thread "Scope agent objects callable from code and scripts").
Owner: `member.derald`.

## 0. The owner's words

> "we need agent objects (new idea) --- places in code and in scripts where we can call an agent
> to perform a function or action, like clean up the temp files, or show me a mermaid graph of
> this table data (in the program itself)"
>
> "agent objects have two classes in-line and interactive?"

How I read it: a named, catalogued job that the program, a DotTalk script, the dot prompt, TALK
or the GUI can call by name, the way it calls a command or a function. It does one job and
reports what it did. Some jobs are plain code, some may use the local AI.

## 1. The short answer

Yes, and the two classes are the right first cut. I propose one more axis next to them, because
it decides the safety rules:

|                     | **PRODUCE** (reads, makes an output)            | **CHANGE** (alters files or tables)                         |
| ---                 | ---                                             | ---                                                         |
| **IN-LINE**         | `AGENT MERMAID STUDENTS TO students.mmd` in a script; returns a path or value; never stops to ask | runs only with an explicit `APPLY`; without it, a dry run that lists what it would do |
| **INTERACTIVE**     | opens at the dot prompt / GUI, asks what to show, shows it | shows the plan, waits for y/N, then acts; every change reversible |

And a third, quieter axis: **what does the work**. Not every agent needs a model.

- `CODE` -- plain engine code. Cleanup of temp files and a Mermaid ER diagram are both this.
- `LOCAL_AI` -- the **house Ollama server**, the default model engine for any agent that needs AI
  (AIF-187 rules: local-only, cloud off, everything still works when it is off). See section 4a.
- `HOSTED_AI` -- reserved; off by default, owner call per agent (egress).

The agent object is the **contract** (name, inputs, output, effect, permission). The engine
behind it is a detail that can change, so "AI is optional" still holds: every `CODE` agent works
with every AI switched off, and an AI agent that cannot reach its model says so and stops.

## 2. What already exists (measured 2026-12-15 on Grimwood, D:\code\ccode)

| Piece | Where | What it gives agent objects |
| --- | --- | --- |
| Agency model | `docs/ai-friendly/AGENCY_MODEL_V1.md` | "Capability is not agency." Four legs: identity, authority, authentication, accountability. An agent object has **no identity of its own**: it acts with the caller's agency, and the run row is the accountability |
| DotTalk AI RFC | `docs/maintenance/DOTTALK_AI_RFC_V1.md` (AIF-189) | capabilities C1-C9 are candidate agents; shape D-1 (service, no member row) is exactly what an agent object is. Rulings D-a..D-g still open |
| TALK + R3 | `src/cli/cmd_talk.cpp`, `docs/maintenance/TALK_SMARTER_SCOPING_V1.md` | R3 (TALK runs read-only allowlisted commands, shown first, y/N, logged to SYSTALKRUN) is scoped, rulings R3-a..d open. Agent objects are the natural allowlist: TALK may call any PRODUCE agent |
| Scheduled passes | `docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md`, `tools/passes/` | SYSPASS / SYSPASSRUN pattern (CSV source, derived x64 table, append-only run log, verdict words, claim file). A pass's ENTRY can name an agent |
| DESCRIBE | `src/cli/cmd_describe.cpp` (AIF-201) | self-describing objects: `DESCRIBE AGENT <name>` should report inputs, effect and permission the same way |
| MAINT | `src/cli/cmd_maint.cpp` | read-only reports only; no cleanup verbs |
| SETPATH TMP slot | `src/cli/cmd_setpath.cpp:91` | `TMP = <root>/tmp` -- the one place a cleanup agent may touch by default |
| Mermaid | `tools/fullstack_docs/render_manual_mermaid.py`; site pins mermaid-cli 11.16.0 | build-time rendering exists. **The engine itself emits no Mermaid** (no hit in `src/cli`) |
| Relations | `cmd_rel.cpp`, `cmd_relations.cpp`, DDL schema JSON | the facts an ER diagram needs |
| MCP server backlog | AIF-183 | later, the same catalog can be offered as MCP tools |

What is **not** there: no AGENT command or function, no agent catalog, no temp cleanup, no
Mermaid output from the program.

Evidence the cleanup agent is worth having: `dottalkpp/data/tmp` holds **1,615 files**
(mostly old AIF-177 `*.log` runs), and `dottalkpp/data` itself holds stray files that scripts made
by accident, e.g. files named `&& REM positive control`, `AS`, `docs        && REM target ...` and a
directory literally named `tmp\wscat_l3` (backslash in the name, made from Linux).

## 3. Industry prior art (standing on shoulders, credited)

- **Snowflake Cortex AI functions** (`AI_COMPLETE`, `AI_CLASSIFY`, ...): AI called in-line inside SQL,
  one value in, one value out. The in-line class.
- **Excel `COPILOT()` function**: a model called from a cell formula; Microsoft warns it is not for
  tasks needing accuracy or reproducibility. Lesson: in-line AI output is a draft, never a test gold.
- **Oracle Select AI Agent** (`DBMS_CLOUD_AI_AGENT`): named agents, tools and tasks defined in the
  database and run by conversation. The interactive class, catalogued in tables.
- **MCP tools** and function-calling: a tool = name + typed inputs + description. Same contract shape.
- **xBase itself**: `DO <program> WITH args` and user-defined functions -- the house way to call a
  named job from a script. An agent is "a function the house ships, with a safety contract".

## 4. The object

One catalog row per agent. Built-in agents are registered in C++ (the code is the truth, the way
commands are) and mirrored at startup into a derived x64 table, **SYSAGENT**, so they can be
listed, queried with SQLSEL, described and allowlisted. Dogfood: the same pattern as SYSCMD and
SYSPASS.

| Field | Example | Meaning |
| --- | --- | --- |
| AGENT_ID | `MERMAID` | the name you call |
| CLASSES | `INLINE,INTERACTIVE` | which classes it supports |
| EFFECT | `PRODUCE` / `CHANGE` | decides the safety rules |
| ENGINE | `CODE` / `LOCAL_AI` / `HOSTED_AI` | what does the work |
| PERM | `agent.produce` / `agent.change.tmp` | permission key, checked against the caller (SYSPERM) |
| INPUTS | `table, [BY field], [TO file]` | the argument shape, shown by `DESCRIBE AGENT` |
| OUTPUT | `file`, `value`, `table`, `report` | what it returns |
| SCOPE | `TMP` | for CHANGE agents: the only roots it may touch |
| STATUS | `active` / `proposed` | only active agents run |

Every run writes one row to **SYSAGENTRUN** (append-only, gitignored data folder, like SYSPASSRUN):
when, member, agent, class, args, APPLY or dry run, verdict (OK / REFUSED / FAILED / DRYRUN),
items touched, ms, output path, and for CHANGE agents the path of its undo list. If TALK R3 is
built, SYSTALKRUN folds into this table rather than being a second log.

## 4a. The house Ollama server as the LOCAL_AI engine

What is there today, and what an agent must not assume:

- Two in-program clients exist. **CHAT** (BBS daemon, `bbs_server.cpp`) posts to
  `127.0.0.1:11434 /api/generate`, hard-coded, no env override, default `qwen2.5-coder:7b`, and its
  `serve()` handles one connection at a time and blocks during a model call. **TALK**
  (`cmd_talk.cpp`) uses `/api/chat` with `DOTTALK_TALK_PORT` / `DOTTALK_TALK_MODEL` overrides,
  refuses cloud model names, and fails cleanly.
- Two Ollama installs (Windows and WSL) compete for port 11434 on Grimwood, so a good reply does
  not prove which server answered or that cloud is off there.

Proposal: LOCAL_AI agents reuse **TALK's client code** (moved into one shared `cli::house_ai` call),
never the BBS CHAT path, so an agent never queues behind the daemon. Each run records in
SYSAGENTRUN which server answered (`/api/version` and the model name) so the "which install?"
question has an answer in the log. When the server is down or slow past a timeout, the agent
returns REFUSED with a plain sentence and its CODE half (if it has one) still works.

## 5. How it is called

| Surface | Form (proposed) | Class |
| --- | --- | --- |
| Dot prompt / script command | `AGENT <name> [args] [TO <file>] [APPLY]` | in-line |
| Expression / DotScript function | `x = AGENT("mermaid", "STUDENTS")` returns the output path or value; CHANGE agents refused here | in-line, PRODUCE only |
| Interactive | `AGENT <name>` with no args, or `AGENT <name> ASK` | interactive |
| Listing | `AGENT LIST`, `DESCRIBE AGENT <name>`, `SQLSEL SELECT * FROM SYSAGENT` | -- |
| C++ code | `cli::agents::run(name, args, ctx)` -- the one entry every surface goes through | either |
| TALK | TALK may call PRODUCE agents (shown first); CHANGE agents only with y/N | interactive |
| GUI / TUI | menu "Agents" built from SYSAGENT | either |
| Pass runner (AIF-193) | a pass ENTRY may be `AGENT <name> APPLY` | in-line |
| Later | pydottalk `run_agent()`, AIF-183 MCP tool list | either |

## 6. The first two agents

### 6.1 MERMAID (PRODUCE, CODE, in-line + interactive)

- `AGENT MERMAID <table>` -- ER diagram (`erDiagram`) of the table, its fields and its relations
  (from the relation graph and DDL schema JSON). `AGENT MERMAID DATABASE` for all tables.
- `AGENT MERMAID <table> BY <field>` -- a chart of the data: `pie` for counts by a category,
  `xychart-beta` bar/line for a numeric field by a category or date. The numbers come from a
  SQLSEL GROUP BY the agent shows you, so the chart is checkable.
- Output: always a `.mmd` text file (TMP slot by default, or `TO <file>`), and the text printed at
  the dot prompt. If mermaid-cli is installed, also an `.svg`; the wx GUI shows the SVG; the
  console says where it is and can open it in the browser. No mermaid-cli = text only, said plainly.
- Interactive: asks which table, which kind of chart, which field, then shows it.
- AI (later, optional): "show me something interesting about ENROLL" -> the local model proposes
  a chart spec; the CODE agent builds the Mermaid from real data. The model never writes the
  diagram text itself, so it cannot invent numbers.
- Credit: Mermaid (MIT, Knut Sveidqvist and contributors).

### 6.2 CLEANUP TEMP (CHANGE, CODE, in-line + interactive)

- Scope: the SETPATH `TMP` slot only. Other roots need a SCOPE ruling per agent.
- Rules: files older than N days (default 14), never a file another session holds open or locked,
  never a protected name list (SYSAGENTRUN, run logs a pass still points at).
- **Never touches test data.** Owner rule 2026-12-15: test databases and data made for a project are
  kept until the owner decides. So tables and their sidecars (`.dbf .dbt .fpt .cdx .cnx .inx`, LMDB
  folders) are never candidates, even inside TMP; the dry run lists them under "kept (data)" so you
  can see them. Logs, captured output and scratch text are the candidates.
- In-line without `APPLY` = dry run: lists what it would move and the total size.
- With `APPLY` (script) or after y/N (interactive): files are **moved to a dated trash folder**
  (`TMP/.trash/<date>/`) with an undo list; `AGENT CLEANUP UNDO <run>` puts them back. A later
  run empties trash older than 30 days. Nothing is deleted outright on the first pass.
- A second, separate agent (`STRAYS`, PRODUCE only) could report the stray files in the data root
  shown in section 2, for a person to decide; it never moves them.

## 7. Guard rails (all agents)

1. Acts **as the caller**, with the caller's permissions. No member row, no token of its own.
2. CHANGE needs `APPLY` in-line or y/N interactive. No silent writes from an expression.
3. CHANGE is reversible (trash + undo list) or it is not built.
4. Allowlisted scope per agent; anything outside is refused before it starts.
5. Every run logged in SYSAGENTRUN, refusals included.
6. AI-backed agents: local-only by default, output marked draft, never used as a regression gold,
   fail cleanly when the model is down.
7. The engine never reads xAIbase paths (AI orthogonality gate, pre-push 6b).
8. Every agent ships with a REGRESSION spec (dry-run and apply on a fixture) and a negative
   control, like every other command.

## 8. Phases

| Phase | What | Done when |
| --- | --- | --- |
| A0 | this doc, rulings | owner rules |
| A1 | `cli::agents` registry + `AGENT LIST/DESCRIBE` + SYSAGENT mirror + SYSAGENTRUN; MERMAID ER diagram (in-line) | spec AGENT_MERMAID green on Linux and Windows |
| A2 | MERMAID charts (`BY field`) + interactive mode + SVG when mermaid-cli is present + wx GUI view | a chart of STUDENTS by MAJOR shown in the GUI |
| A3 | CLEANUP TEMP with dry run, APPLY, trash, UNDO | spec proves dry-run, apply and undo restore byte-identical files |
| A4 | `AGENT()` function in expressions/DotScript; TALK calls PRODUCE agents (folds into R3) | -- |
| A5 | LOCAL_AI agents (first: the "interesting chart" proposer, built: 9f), pass runner and MCP hookups (MCP waits on AIF-183) | -- |

One PR per phase, small and stacked, no engine-core (`src/xbase`) edits.
Timing: the engine is frozen for the comparison tests (tag `comparison-baseline-2026-12-15`), so
A1 code starts after that freeze lifts, or on a branch that is not merged until then.

## 9. Rulings for Derald

- **A-a Name.** Keep "agent object" and the verb `AGENT`, defined in the glossary as "a named,
  catalogued job that acts with the caller's agency; it is not a member". [Recommend yes. It is the
  industry word; the definition keeps it consistent with the agency model.]
- **A-b Classes.** IN-LINE and INTERACTIVE, plus the effect axis PRODUCE / CHANGE. [Recommend yes.]
- **A-c Engines.** CODE, LOCAL_AI (= the house Ollama server, through TALK's client, not CHAT),
  HOSTED_AI (reserved, off). [Recommend yes; CODE agents first.]
- **A-d CHANGE safety.** `APPLY` or y/N, reversible via trash + undo, scope allowlist. [Recommend yes.]
- **A-e Catalog.** Built-ins registered in C++, mirrored to derived x64 table SYSAGENT; run log
  SYSAGENTRUN; SYSTALKRUN folds into it. [Recommend yes.]
- **A-f Surfaces.** Command, function (PRODUCE only), interactive, TALK, GUI menu, pass runner;
  pydottalk and MCP later. [Recommend yes, in the phase order of section 8.]
- **A-g First agents.** MERMAID and CLEANUP TEMP. [Recommend yes, MERMAID first because it only reads.]
- **A-h Mermaid display.** Always `.mmd`; SVG when mermaid-cli is present; GUI shows SVG; console
  prints text + path. [Recommend yes. mermaid-cli is Node, MIT, already pinned for the site.]
- **A-i User-defined agents.** Let a DotTalk script register itself as an agent (header block naming
  inputs, effect, permission)? [Recommend later, after A4; built-ins prove the contract first.]
- **A-j Lane and priority.** New AIF (next free number), project.x64base.runtime; background, behind
  the comparison-test readiness work. [Recommend yes.]

## 9a. Owner rulings

2026-12-15 9:24 AM PT, `member.derald`: "Approve all as recommended" -- A-a..A-j decided as
recommended in section 9. Also from the owner the same morning: the house Ollama server is the
default model engine for agents that need AI (section 4a), local-only, everything still works
when it is off.

2026-12-22 PT, `member.derald`: "Start it" on the card "Start the charts step for Mermaid in the
engine?" (queue item DQ-0036) -- phase A2 begins.

2026-12-23 1:31 AM PT, `member.derald`: "proceed" -- phases A4 and A5 begin. 1:32 AM PT, card
"How should TALK run agents the model suggests?": "Show it, ask y/N each time" -- TALK prints the
exact AGENT line, runs it only after a yes, runs PRODUCE agents only and never CHANGE agents, and
has no AUTO mode (this answers R3-a of TALK_SMARTER_SCOPING_V1.md for agents; SQLSEL from TALK
is still open).

### 9b. Phase A2 as built (step 1, engine; step 2 is the Workbench view)

- `AGENT MERMAID <alias> BY <field> [PIE|BAR|LINE] [COUNT|SUM|AVG|MIN|MAX <field>] [TOP <n>]
  [TEXT] [TO <file>]`. The numbers come from one `SELECT <field>, <measure> AS VALUE FROM <alias>
  GROUP BY <field> ORDER BY <field>` run through `sqlsel::execute_select` (the structured entry
  the ODBC driver uses) over the caller's open table; the statement and every row are printed
  before the chart.
- PIE takes COUNT or SUM only (parts of a whole), largest first, refused when a value is not above
  zero. BAR and LINE use `xychart-beta` in the field's own order; a BAR axis starts at 0 (a cut
  axis misleads), a LINE axis is Mermaid's choice.
- More than TOP values (default 12, 1..50): COUNT and SUM fold the rest into "Other (k values)",
  a true total; AVG, MIN and MAX cannot be folded honestly, so the rest are left out and the
  title says how many.
- Drawing (ruling A-h): `.mmd` always; `.svg` and `.png` when mermaid-cli is found
  (`DOTTALK_MERMAID_CLI`, used as the start of the command line, else `mmdc` on PATH) AND the
  session allows outside programs (`DOTTALK_ALLOW_HOST_COMMANDS=1`, the gate every outside
  program goes through; guard rail 1). Otherwise one plain line says why it is text only. `TEXT`
  skips drawing (the regression spec uses it so its transcript does not depend on the machine).
  The PNG is what the Workbench shows: the SVG reader in wxWidgets (NanoSVG) draws no text.
- Interactive class: `AGENT MERMAID` with no arguments asks table, kind, field and measure
  through `cli::ask` (the prompt helper USE, QUIT and REBUILD use), prints "Same as: AGENT
  MERMAID ..." and runs that in-line command; the run log keeps class INTERACTIVE and the
  arguments asked for. With no console (a script, prompts suppressed) nothing is read and the
  run is refused by name with the in-line form.
- Spec `REGRESSION RUN AGENT_MERMAID` grows AGM-T9..T12 (fixture AGMSALE).
- Step 2 (PR 739): the Workbench menu Agents holds Chart table data..., Diagram open tables and
  List agents. The chart dialog takes the table from the current workspace's open areas, then
  kind, field and measure, and runs the in-line command in the session; a window shows the PNG,
  the transcript and buttons for the SVG, the .mmd and the folder. `--chart-smoke` is part of
  `verify_workbench.py`.
- Found by the Windows check (2026-12-22 PT): `cli::ask::console_available()` tested only
  isatty, which Windows answers yes for the NUL stdin of a tool-launched run (and which a
  `--script` run from a terminal also passes). It now uses `cli::console::can_prompt_for_secret()`
  (PR 751). Grimwood MSVC check after it: AGENT_MERMAID, DESCRIBE, DESCRIBE_STORED and the
  Workbench chart smoke (text and drawn) PASS. Phase A2 is done.

### 9c. Phase A3 as built (CLEANUP, the first CHANGE agent)

Owner "yes" 2026-12-22 PT. Queue item DQ-0268. Spec `REGRESSION RUN AGENT_CLEANUP`.

- `AGENT CLEANUP TEMP [DAYS <n>] [APPLY]` scans the SETPATH TMP slot. Without APPLY it is a dry
  run. It prints the candidates (files older than n days, default 14) and, each in its own
  section: kept (data), kept (in use), links and junctions (never followed), the wscat_run_*
  folders left to the regression runner's own sweep, and the count of newer files.
- "Data" reuses the engine's own list: `dottalk::tablefiles::same_stem_companions` (what
  OVERWRITE and ERASE use) for every table in a folder, plus table, index, LMDB and database
  extensions even without their table. "In use" is lock files and every file of a table open
  in this session.
- APPLY moves the candidates to `TMP/.trash/<UTC stamp>/files/` and writes `MANIFEST.tsv`
  (path, size, sha256) one line per file as it goes, so a run stopped half way can still be
  put back. A file that cannot be moved (held open on Windows) is reported, not forced.
- `AGENT CLEANUP UNDO <run>|LAST [APPLY]` puts a run back, refuses a file whose name is taken
  again, and checks each restored file against the manifest's sha256.
- `AGENT CLEANUP TRASH` lists the runs. `AGENT CLEANUP EMPTY [DAYS <n>] [APPLY]` deletes trash
  runs older than n days (default 30). It is the only path that deletes, and it is explicit:
  the automatic purge of section 6.2 was replaced by this step (plan posted 2026-12-22 PT).
- `AGENT CLEANUP` with no arguments at a console shows the dry run and asks y/N.
- DAYS is capped at 36500: the file clock counts nanoseconds from an epoch that is not 1970
  (libstdc++ counts from 2174), so a cutoff much further back wrapped to the future (measured:
  DAYS 99999 listed files written a second earlier).
- Not built: a permission key of its own (`agent.change.tmp`); the agent acts as the caller
  and touches only TMP.

### 9d. Phase A4 step 1 as built (the AGENT() function)

- `AGENT(<agent> [, <arguments>])` runs an agent in the in-line class from any expression
  (`?`, STORE, REPLACE ... WITH, a FOR clause) and returns the path of what it wrote, or an empty
  string. `AGENTMSG()` returns the last call's verdict and sentence ("OK: ...", "REFUSED: ...").
- PRODUCE agents only (ruling A-f): a CHANGE agent is refused by name, and so is APPLY. Nothing in
  an expression can answer y/N, and an expression may be evaluated once per record.
- It prints nothing: the output router gained a mute count (`push_mute` / `pop_mute`) that drops
  the console, the regression capture, taps and print files while the agent runs; plain
  std::cout is pointed at a null buffer as well.
- The run log row has CLASS FUNCTION. An agent that calls AGENT() again is refused.
- Registered through the expression function registry DEFFN already uses (fn_custom.cpp), as a
  HOST function: the static builtin tables are shared with the SQL core and cannot reach the
  work areas, so the program registers AGENT and AGENTMSG at start. A host function is a builtin
  to `is_builtin_fn`, so DEFFN cannot redefine it and UNDEFFN cannot remove it, and DEFFN's list
  of custom functions leaves it out.
- SYSFUNC gained the two rows (metacollect --sysfunc-import-out, then SYSFUNC_SEED_v1.dts); the
  ctest dottalkpp_function_signature_test compares them.
- Spec: AGENT_MERMAID blocks AGM-T13 (the function) and AGM-T14 (the run log). Negative control:
  without the mute, AGM-T13 printed 27 lines instead of 12 and the spec failed.

### 9e. Phase A4 step 2 as built (TALK runs agents)

- When tables are open, TALK adds one system block to each question: the rule (end the answer
  with at most one AGENT line, only from the lists), the active PRODUCE agents with their inputs,
  and the open tables with their fields and types (at most 10 tables, 30 fields each).
- After the reply is printed, the last line of it that is an AGENT command (backticks and quotes
  removed) is offered: TALK prints `TALK suggests: AGENT ...` and asks `Run it? (y/N)`, default No.
  Yes runs it through `cli::agents::run` with CLASS TALK; the agent prints as it does at the dot
  prompt.
- Refused before anything is asked: a CHANGE agent, APPLY, an unknown or proposed agent, an agent
  name without arguments. In a script, or with prompts suppressed, the line is printed and not
  run. `run()` refuses a CHANGE agent for CLASS TALK as well, so no other path can slip one in.
- `TALK SUGGEST <line>` hands a line in as if the model had written it: the same checks and the
  same y/N, with no model server. The spec uses it (AGM-T15).
- Not built: the agent's result is not handed back to the model; SQLSEL from TALK (rest of R3)
  stays open.
- Checked live in tmux against a stand-in model server on another port (DOTTALK_TALK_PORT): y ran
  the pie and printed it, n and Enter printed "TALK: not run.", and the request carried the agent
  block with the open table's fields.

### 9f. Phase A5 step 1 as built (CHARTS, the first LOCAL_AI agent)

Plan posted in the thread 2026-12-23 PT, under the owner's "proceed" of the same day.

- `cli::house_ai` (include/cli/house_ai.hpp) is the one loopback client for the house model
  server: port (DOTTALK_TALK_PORT, default 11434), endpoint, cloud-model check, default model
  (DOTTALK_TALK_MODEL, default qwen3:8b), one HTTP call, the server's error text, and
  `/api/version`. TALK's socket code moved into it unchanged; TALK keeps its own wrappers. BBS
  CHAT is untouched (section 4a: it uses /api/generate and its own serial loop).
- `AGENT CHARTS <alias> [NOAI] [ASK]`, PRODUCE, LOCAL_AI, in-line and interactive.
  1. Measures the table with one SQLSEL statement, printed: `COUNT(*)` and
     `COUNT(DISTINCT f)` of every C and L field (memo and numeric fields are not counted).
  2. Rule candidates: a field with 2 to 12 values gives `AGENT MERMAID <A> BY <F>` (a pie of
     counts) and, when the table has a numeric field, `... BAR SUM <first numeric field>`; at
     most 6.
  3. Unless NOAI, the house model gets the field list, the counts and the candidates and is
     asked for at most 3, copied exactly, with one reason each, as JSON (`format: json`,
     `think: false`, retried without `think` on a 400 that names it, 120 s). A pick that is not a
     candidate is left out and counted, so the model cannot name a field that does not exist.
     No server, a cloud model name, an error or no valid pick: the rule picks stand, and the
     report says why.
  4. Writes TMP/agents/<ALIAS>_charts.dts: a comment line with the reason, then the AGENT line,
     for each pick. DOTSCRIPT draws them all. The run log's MESSAGE names the model, the
     endpoint and the server version (two installs can share the port, section 4a).
  5. ASK offers each pick y/N at a console (default No) and draws it with MERMAID; in a script
     it says it drew nothing. With no arguments (interactive) it asks for the table, or takes
     the only open one, and runs with ASK.
- Spec: AGENT_MERMAID AGM-T16 (NOAI, so no server is needed), and AGM-T1/T6/T7 count three
  agents. No spec count bump.
- Checked live against a stand-in model server on another port: its picks were used, a made-up
  field it named was left out and counted, a lower-case copy of a candidate matched, the request
  carried the profile and candidates; with nothing on the port the rule picks stood; ASK at a
  console drew the first pick on y and skipped the second on n; DOTSCRIPT of the written file
  drew both. Not checked against a real model here (the cloud container has none).

### 9g. Phase A5 step 2 as built (a weekly CLEANUP dry run)

- New pass PASS.TEMP in tools/passes/passes.csv, CHECK tier, weekly on Mondays, run by the
  existing pass runner (no new task). It runs `AGENT CLEANUP TEMP DAYS 14` and
  `AGENT CLEANUP TRASH` through the runner's engine helper and grades the printed lines.
- Reported only: the pass never passes APPLY (`temp_body` asserts it), so nothing moves. Moving
  stays a person's step at the dot prompt or in the y/N dialog.
- REVIEW at 200 old files, 100 MB, or 5 kept trash runs (`name=N` words in the ENTRY, as for
  the other passes); each finding names the command that would act. FAIL only when the agent's
  lines are missing (a refusal, or its output changed). The agent's own run log row lands in
  TMP/agents/SYSAGENTRUN as usual, CLASS INLINE.
- Tests: tools/passes/tests/test_run_passes.py class TempPass. Checked on cloud Linux with two
  files dated 40 days back: the dry run counted them and left them in place.
- Lands on its own PR (branch claude/aif-204-a5-pass), independent of step 1: CLEANUP is
  already merged.

**A5 step 3, the MCP hookup, waits on AIF-183.** There is no MCP server in the tree yet (the
backlog row only). When AIF-183 builds one, the agent catalog (SYSAGENT, or `AGENT LIST AS
TABLE`) is the tool list: id, summary, inputs, effect. Only PRODUCE agents would be offered at
first, the same rule TALK follows.

## 10. Credits

Mermaid (MIT, Knut Sveidqvist and contributors) and mermaid-cli (MIT, the Mermaid team) for
drawing SVG and PNG; Snowflake Cortex AI functions, Microsoft Excel COPILOT function and Oracle Select AI
Agent as prior art for in-line and catalogued agents; Model Context Protocol for the tool contract
shape; Ollama (MIT) for local AI, already credited under AIF-187.
