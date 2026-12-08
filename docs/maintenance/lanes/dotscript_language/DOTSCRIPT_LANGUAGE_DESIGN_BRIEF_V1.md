# DotScript Language Design Brief V1 -- what the design must cover, and how it is judged

    status  : DRAFT, review-needed (owner: member.derald). Not yet sent to Codex.
    date    : 2026-12-07 (Pacific)
    author  : member.ai.claude (prepared for the owner; Claude manages the lane)
    audience: member.ai.codex (designer), member.derald (accepts), Claude (first reviewer)
    lane    : project.x64base.dotscript, under the AIF-109 umbrella. No new AIF is
              claimed by this draft; one is claimed when the owner charters it.
    rule    : DESIGN ONLY. No source, script, build or regression change is in
              scope until the owner accepts the finished design.

## 0. Why this exists

The owner wants DotScript extended from a command-sequence automation path into
a complete scripting language, designed by someone who cares about programming
language design, to sit beside the database work. The owner's instruction is
that the **complete design comes first, before a line of code**, and that
Codex is a candidate designer working as an independent lane.

This brief tells the designer what the design document must cover, what is
already decided, what limits the work runs under, and the criteria the owner
will judge the design by. It does not design the language.

Governing doctrine (owner, glossary): **go for gold unless the cost is
platinum.** "We are not a clone; that ship has sailed." When the better design
and the xBase-faithful design diverge, take the better one, unless it costs
far out of proportion to what it buys. Every place the design departs from
xBase/VFP must say so and say why.

**Headroom is a requirement** (owner, 2026-12-07): "It should be thought
through so that it covers a lot of what a full blown programming language
does if we ever wanted to extend the language. That's not planned, but
leaving room for new ideas is how we got this far." So the design covers the
territory of a general-purpose language even where nothing will be built
soon, and every choice it makes now must leave a door open rather than close
one. See sec. 2 item 17 and acceptance criterion 10.

## 1. Read this first: the language is not a blank page

DotScript has a registered project, a build plan, a normative arrays spec,
five owner rulings on functions and errors, and an owner ruling on NULL. The
design EXTENDS that body. It does not restart it.

| # | Artifact | What it gives the designer |
| --- | --- | --- |
| P1 | `docs/maintenance/DOTSCRIPT_BUILD_PLAN_V1.md` | Sec. 2 "Decisions already made": rulings D1-D5 and settled law C1-C6. Sec. 4 milestones M0-M8 for functions/frames and the error probe. Sec. 4 M8 the deferred ledger (CASE, break/continue, FOR EACH, TRY/CATCH, codeblocks, tuples) |
| P2 | `docs/maintenance/DOTSCRIPT_FUNCTION_SURFACE_PRIOR_ART_V1.md` | Measured seams (DEFFN/DEFCMD registries, buffer-and-replay block family, error generation counter), the three keyword collisions, and the owner's ruling text (sec. 6) |
| P3 | `docs/maintenance/DOTSCRIPT_ARRAYS_SPEC_V1.md` | Normative value model, grammar reservations (`{\|` reserved for code blocks), reference semantics, call-boundary rule (s19 binds ALL future types), limits pattern (s27), error contract (s29) |
| P4 | `docs/maintenance/DOTSCRIPT_ARRAYS_LANE_V1.md`, `DOTSCRIPT_STOP_ON_ERROR_LANE_V1.md` | How a language increment runs here; the STOP_ON_ERROR threshold |
| P5 | `docs/maintenance/DESIGN_X64_NATIVE_NULL_V1.md` sec. 9 | Ruling R5: SQLSEL uses standard SQL three-valued logic; native commands and DotScript stay VFP-style (`ISNULL()`, `.NULL.` carried through expressions); three-valued logic is NOT extended to `IF`/`ELSE` |
| P6 | `docs/maintenance/external_ai_intake/dotscript_control_flow_review_2026-08-12/MANIFEST.md`, `.../dotscript_gap_analysis_2026-08-11/MANIFEST.md` | Two external reviews: classic xBase control-flow inventory and the gap list, with the house assessment |
| P7 | `docs/maintenance/DOTTALKPP_LAUNCH_AND_DOTSCRIPT_OPTIONS_V1.md`, `docs/manuals/developer/dev/dev-06-dotscript.md`, `DOTTALKPP_DOTSCRIPT_AND_DEV_HANDOFF_V1.md` | Launch, `--script`, and the existing reader-facing description |
| P8 | `labtalk/registries/projects.yaml` -> `project.x64base.dotscript` | Lane registry and its doc list |
| P9 | Source of record (re-measure, never trust a summary including this one): `src/cli/cmd_dotscript.cpp`, `dotscript_lexing.*`, `dotscript_var_name.*`, `cmd_var.cpp`, `cmd_if.cpp`, `cmd_else.cpp`, `cmd_loop.cpp`, `cmd_while.cpp`, `cmd_until.cpp`, `cmd_scan.cpp`, `cmd_deffn.cpp`, `cmd_defcmd.cpp`, `cmd_stop_on_error.cpp`, `cmd_quit.cpp`, `src/xexpr/*` (`expr_eval`, `expr_value`, `function_registry`, `var_store`, `array_value`), `include/xexpr/*`, `include/value/value.hpp`, `include/xbase_error_context.hpp`, the function catalog, `src/cli/sqlsel_statement.cpp` |
| P10 | `src/cli/cmd_regression.cpp` `kRegressionSpecs`: `DOTSCRIPT_EXPR`, `DOTSCRIPT_PARITY`, `DOTSCRIPT_OUT`, `LEXING`, `SCAN_PARITY`, `ERRORSTOP`, `DEF_FAMILY`, `DEFCMD_BODY_OK` | The no-blowing-up baseline the design must keep green |
| P11 | The script corpus: every tracked `.dts`/`.DTS` (`git ls-files '*.dts' '*.DTS'`; measure the count, do not copy one from here) | What "compatibility" means in practice |

**Decided, do not re-litigate** (P1 sec. 2): D1 parameters on the signature
line `FUNCTION NAME($A, $B)`; D2 explicit `LOCAL` with Pascal-style nesting
scope (visible to callees, shadowable); D3 function bodies inline in the
`.dts`; D4 recursion cap 1000 as a named constant; D5 expose error state to
expressions, keep the STOP_ON_ERROR threshold, defer TRY/CATCH. C1-C6 are
settled law. R5 (P5) is settled for NULL. The design may RECOMMEND reopening
one of these, but only in a separate "Proposed reversals" section that states
the cost of the current ruling, the cost of the change, and what would prove
it right. It must not quietly design around them.

**Measured traps the designer should know** (from this brief's survey,
2026-12-07; re-measure in step D0):

- `CONTINUE` is LOCATE's continue (`cmd_continue.cpp`, category navigation),
  not a loop verb. `EXIT` is the shell-quit alias, `LOOP` opens a counted
  block, `DO` runs scripts. So break/continue/CASE cannot take their classic
  names without a collision ruling (C3).
- The arrays spec header still says "implementation not yet runtime-proven",
  while the project registry says arrays went RUNTIME-LIVE 2026-08 and
  `cmd_var.cpp` and `array_value.cpp` exist. One of them is stale. D0 settles
  which, with a transcript.
- `include/xexpr/var_store.hpp` already has `push_scope`/`pop_scope` and is
  callerless until procedures land.
- The script depth guard refuses at `g_dotscript_depth >= 2`
  (`cmd_dotscript.cpp`), so a script can call one subscript and no deeper.
- `cmd_loop.cpp` carries a record of its iteration cap disagreeing with its own
  header (1000 written, 100000000 coded). Caps are named constants now; the
  design must keep it so.
- DOTSCRIPT OUT was a partial tee; it became a full router tap in `c53e59e04`.
  It is no longer an open defect.
- Qualified relative paths resolve against DATA, and subscripts against their
  caller's directory. This is DOCUMENTED behavior (`cmd_dotscript.cpp` usage
  block), not a bug. Whether it is the right rule is a design question (D7).
- OI-053 (open): `SET ECHO ON` does not echo commands during a `--script` run.
  The design's execution-model step must say what echo and trace mean.

## 2. The deliverable

One normative specification, `DOTSCRIPT_LANGUAGE_SPEC_V1.md`, built from
section files in this folder
(`docs/maintenance/lanes/dotscript_language/`), one per step in sec. 4, plus
a short assembled index. A sibling of the arrays spec in style: every rule is
numbered, every inherited rule cites its source (P1-P5 section), every new
rule is marked NEW and carries its rationale.

The design must cover, at minimum:

1. **Lexical structure and grammar.** A complete grammar (EBNF or equivalent)
   for statements and expressions: keywords, identifiers, the `$NAME` memvar
   convention, literals (including dates, datetimes, NULL), comments (`*`,
   `&&`, and how free-text commands such as BBS POST are exempt), line
   continuation, case rules. Which words are reserved, and how a new keyword
   avoids breaking a command or a field of the same name. Statement vs
   expression boundary: what is a command, what is an expression, and where
   the shared expression layer is entered.
2. **Values and types.** The value kinds (today `ValueKind{None, Bool, Number,
   String, Date, Error}` plus arrays), datetime with the T-field UTC ruling,
   NULL per R5, numeric precision, conversion and coercion rules, equality and
   comparison (including the SET EXACT family), truthiness, and whether any
   static or optional typing is offered. The reference/copy rule for every
   composite (C1, s19).
3. **Names, scope and storage.** Memvars, `LOCAL` (D2), any global/public
   tier, how a name resolves when a memvar, a field, an alias-qualified field
   and a function share it (the resolution order is a NEW rule and must be
   pinned against the PARITY regressions), lifetime across `DO` and across a
   session, and macro substitution if any. What an undeclared assignment
   inside a frame does.
4. **Procedures and functions.** Built on D1-D4 and the P1 M1 outline:
   signatures, arity, defaults if any, RETURN, frames, recursion cap, the
   DEFFN/DEFCMD promotion path, whether a user function is callable inside
   SQLSEL and FOR clauses, and how user functions appear in the function
   catalog and HELP.
5. **Control flow, complete.** IF/ELSEIF/ELSE, a multi-way branch, the loops
   (LOOP, WHILE, UNTIL, SCAN, counted FOR, FOR EACH), break and continue under
   names that clear C3, and the interaction of every construct with the
   buffer-and-replay executor and with record loops (C4: WHILE/UNTIL advance a
   record per iteration). Nested SCAN.
6. **Error model.** D5 first: the error-state probe and the generation
   counter, the STOP_ON_ERROR threshold, the s29 message-id contract, what a
   recorded error inside a frame does. Then the case for or against TRY/CATCH
   as a demonstrated negation: list the real scripts the probe cannot handle,
   or show there are none.
7. **Modules and includes.** `DO`, subscripts, `SET PATH SCRIPTS`, the
   relative-path rule, a library/import form for function libraries,
   namespacing, load-once, and what is shared or private between a caller and
   an included file.
8. **Binding to data.** Work areas and aliases, the record pointer, field
   reads and writes, the buffered-write model (TABLE ON / COMMIT), SQLSEL from
   a script: host variables in, result sets out (into a cursor, an array, a
   memvar), and where SQL NULL logic (R5) meets the procedural side. Locks
   (`xbase::locks`) and what a script may assume under concurrency.
9. **Execution model and tooling.** Interpreted line-at-a-time with
   buffer-and-replay as today, or a parse-then-run form; what that costs and
   what it buys (error positions, forward references, function definitions
   after use). `--script` mode, echo and trace (OI-053), DOTSCRIPT OUT and
   TRACE, diagnostics in the s17 ARRAY-diagnostic style (`FUNCTION LIST` and
   kin), a debugger or step mode if proposed, limits (all as named constants,
   checked before allocation, C5).
10. **I/O and the environment.** Console output, input (ACCEPT/ASK), file I/O
    if any, environment and command-line arguments to a script, exit codes for
    `--script` runs. What a script may touch outside DATA, stated as a safety
    rule.
11. **Compatibility and migration.** Every tracked script classified: runs
    unchanged, runs with a warning, needs a mechanical rewrite, or breaks.
    Whether the new surface is the same dialect or a versioned one (a script
    header or pragma), and the design for a checker that does the
    classification mechanically. The default assumption, unless the owner
    rules otherwise: existing scripts keep running.
12. **Proof plan.** For every section, the REGRESSION specs that would prove
    it, in the house style (`? "F_Tn_...:"` markers, one transcript, build
    stamp); the acceptance scripts; which existing specs must stay green.
    Every construct in the spec carries at least one example that could be
    turned into a falsifiable test.
13. **Build plan.** The implementation, sliced so each slice compiles, is
    proven, and fits one Codex credit window (sec. 3). Dependency graph, risk
    register, and where the P1 milestones M0-M8 fold in.
14. **Teaching surface.** DotScript is read by learners (AIF-037
    teaching-grade standard). Each construct gets a short worked example a
    student could run, and the spec names the manual chapters it would feed.
15. **Non-goals and the deferred ledger.** What is deliberately left out, each
    with its blocker or trigger, on the P1 M8 pattern.
16. **Open decisions.** Every choice the designer could not make alone, with
    options, a recommendation, and the cost of each (gold vs platinum).
17. **Extension headroom.** A survey of what a full general-purpose language
    offers that DotScript will not build now, and for each one the door the
    design leaves open: at least maps/records, user-defined types,
    first-class functions and closures (the reserved `{|` code-block
    grammar), iterators and generators, string and collection libraries,
    file and process I/O, modules with namespaces, concurrency, and
    optional static typing. For each: which grammar space, value kind or
    reserved word it would use, which current rule would have to change, and
    a check that nothing in this design forecloses it. Nothing here is
    built; the point is that a later lane can add any of them additively.

## 3. Working limits (Codex)

- **Credit.** Codex's credit resets every 5 hours and runs out fast. Every
  step in sec. 4 is sized to finish inside one window and to leave a
  committed, readable artifact when it ends. A step that runs out mid-way
  commits what it has with a `PARTIAL` line naming what is left; the next
  window resumes from that line, not from memory.
- **Nothing time-sensitive.** No step has a deadline. Nothing else in the
  project waits on this lane.
- **Own worktree.** Codex works in `D:\code\ccode_codex` on branch
  `codex/work`. It never edits `D:\code\ccode` directly. Commits are scoped by
  explicit path, never `git add -A`. Every commit block first runs
  `python tools/coordination/worktree_owners.py --check-staged --owner member.ai.codex`
  and `git diff --cached --name-status`, and stops on an unexpected path.
- **Files.** Only `docs/maintenance/lanes/dotscript_language/**` is written.
  Reading anything is fine. ASCII only (`--`, `->`; no em-dashes).
- **Hand-offs on the board.** At the end of each step Codex posts on
  `board.worklog`, subject `HANDOFF dotscript_language D<n> -> member.ai.claude`,
  one line of body naming the commit and the section file. Claude replies
  `ACK` in that thread, reviews, and either posts review notes or forwards the
  step to the owner. Codex reads `board.worklog` at the start of each window
  for review notes before starting the next step.
- **No code.** No change to `src/`, `include/`, `tools/`, scripts or
  regression specs. Measurement runs (`./datarun.ps1`, REGRESSION) to
  re-measure behavior are allowed and encouraged; their transcripts go into
  the section file.

## 4. The steps (one window each)

Each step produces one section file and one board hand-off. Order is strict
unless marked.

| Step | Section file | Covers (sec. 2 items) | Done when |
| --- | --- | --- | --- |
| D0 | `00_ground_truth.md` | Re-measure P9: the current command and expression surface as a table with file:line; the traps in sec. 1 confirmed or corrected; arrays live-or-not settled with a transcript; corpus count and a first rough classification sample | Every claim has file:line or a transcript; contradictions with P1-P5 listed for correction |
| D1 | `01_lexical_grammar.md` | 1 | A grammar a parser could be written from; every reserved word checked against command names and the collision list |
| D2 | `02_values_types.md` | 2 | Every kind, conversion and comparison has a rule and an example; R5 honored |
| D3 | `03_names_scope.md` | 3 | Resolution order stated and checked against the PARITY regressions |
| D4 | `04_procedures.md` | 4 | Supersedes or adopts the P1 M1 outline explicitly, section by section |
| D5 | `05_control_flow.md` | 5 | Every construct; C3 collisions resolved by proposal (names go to open decisions) |
| D6 | `06_errors.md` | 6 | Probe design plus the TRY/CATCH demonstrated-negation evidence |
| D7 | `07_modules.md` | 7 | Include/import form, path rule, sharing rule |
| D8 | `08_data_binding.md` | 8 | Table, buffer, SQLSEL and lock interplay, each with an example |
| D9 | `09_execution_tooling.md` | 9, 10 | Execution model chosen with cost; echo/trace defined (OI-053) |
| D10 | `10_compatibility.md` | 11 | Corpus classified (by the checker design, applied by hand to a stated sample if the full run does not fit a window) |
| D11 | `11_proof_and_build_plan.md` | 12, 13 | Regression list per section; slices sized to a window; dependency graph; risks |
| D12 | `12_headroom.md` | 17 | Every listed extension has its open door named, or a stated reason it is closed |
| D13 | `DOTSCRIPT_LANGUAGE_SPEC_V1.md` | 14, 15, 16, assembly | Index, teaching examples, deferred ledger, open decisions; the review packet for the owner |

D1-D3 may be reordered by the designer if the grammar depends on a type
decision. D6, D7 and D8 are independent of each other once D4 is done.

## 5. How the owner judges the design (acceptance criteria)

The design is accepted when all of these hold. Claude checks them first and
reports the result with the review packet; the owner decides.

1. **Complete.** Every item in sec. 2 is covered or explicitly deferred with a
   reason.
2. **Grounded.** Every statement about current behavior has file:line or a
   transcript. Nothing is asserted from memory.
3. **Respects the record.** D1-D5, C1-C6 and R5 are honored, or reopened only
   in the "Proposed reversals" section with costs on both sides.
4. **Gold, priced.** Each departure from xBase/VFP says what it gains and what
   it costs; nothing is chosen only because VFP did it, and nothing gold is
   rejected without a platinum argument.
5. **Compatible.** Every tracked script has a classification, and the
   default is that existing scripts keep running.
6. **Testable.** Every construct has an example that becomes a regression;
   the existing baseline specs stay green under the plan.
7. **Buildable in slices.** The build plan is sliced to compile and prove one
   slice per Codex window, with no slice that leaves the tree broken.
8. **Teachable.** A student can read each chapter and run its examples.
9. **Decisions surfaced.** Every choice that belongs to the owner is in the
   open-decisions list with a recommendation, not buried in prose.
10. **Leaves room to grow.** Item 17 is filled in, and no rule in the design
    forecloses a listed extension without saying so and the owner agreeing.

## 6. Questions only the owner can answer before Codex starts

These change the design's direction, so they should be settled (or
explicitly left to the designer) before D1. Recommendations are Claude's.

- **Q1. What kind of "full" language?** PARTLY ANSWERED 2026-12-07: design
  for the territory of a full programming language, with room to extend,
  though extending is not planned (sec. 0, item 17). Still open: is the
  BUILD plan limited to the database application language (procedures,
  modules, errors, data binding), with general-purpose items designed but
  deferred? Recommend yes, because the database binding is where DotScript
  is unique.
- **Q2. Compatibility bar.** Must every existing script run unchanged, or may
  the new language be a versioned dialect behind a header line, with a
  migration checker for the old ones? Recommend: existing scripts run
  unchanged; new features additive; a version header only where a change
  cannot be additive.
- **Q3. May the designer propose replacing the line-at-a-time executor** with
  a parse-then-run interpreter? It buys real error positions and functions
  defined after use, and costs the largest single slice of the build.
  Recommend: yes, the designer may propose it, priced, as an open decision.
- **Q4. Keyword collisions.** Do you want to rule the names for break,
  continue and multi-way branch yourself (EXIT, LOOP and DO are taken), or
  have the designer propose and you pick? Recommend: designer proposes.
- **Q5. Who builds it after acceptance?** Codex, under the same window limits
  and board hand-offs, with Claude reviewing each slice? Or the design goes
  to whoever is free? This changes how D11 slices the build.
- **Q6. Is Codex the designer?** Your message also floated taking it on
  yourself or finding a human with a programming-languages interest. This
  brief works for any of them; only sec. 3 is Codex-specific.

## 7. What happens next

1. The owner reviews this brief and answers sec. 6 (or leaves some to the
   designer).
2. Claude updates the brief, the owner accepts it, and it is committed.
3. Claude posts the hand-off to Codex on `board.worklog` pointing at the
   committed brief, and the lane gets its AIF claim and intake row.
4. Codex runs D0. Claude reviews each step's hand-off before the owner sees
   it.
