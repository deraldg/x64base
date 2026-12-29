# DotScript 1.0 Release Program V1

Status: planning stage only, under peer review (review-needed). No engine
source is written for any lane here until the owner says to build. The program
home and the first three lane claims were approved by the owner on 2026-12-29
PT; the phases, targets, gates and engine changes below are proposals.
Owner: `member.derald`. Planned by `member.ai.grok.xai`.
Project: `project.x64base.dotscript`. Lifecycle: SDLC.
Lanes claimed: AIF-217, AIF-218, AIF-219 (run `AIFGEN-20261229-dotscript10`).
Written 2026-12-29 PT, against development `7ed0aedab`; the survey was made at
`8f58db0d5`. ASCII (`--`, `->`).

> **Owner ruling (2026-12-29 PT):** "this is more than a aif - it is not a aif
> style lane but a major lane like dotscript itself", then "Run it as the
> DotScript 1.0 release program of project.x64base.dotscript, with each piece
> as its own AIF lane". To recording the program and claiming the first lanes:
> "approved" (6:14 AM PT).

## Program home

- **Home.** The DotScript 1.0 release program belongs to the existing project
  `project.x64base.dotscript` in `labtalk/registries/projects.yaml`. It is not a new
  project and not one AIF lane. This follows the hierarchy in
  `docs/maintenance/AI_PORTAL_PROFESSIONAL_SYSTEM_MODEL_V1.md` sec. 2: a
  project is a durable program with its own lifecycle, and an AIF lane is one
  governed work track under it.
- **Governance.** The program is governed as SDLC, recorded as
  `owning_lifecycle: dottalkpp_sdlc` on the project.
- **Lanes.** Each piece of work gets its own AIF lane when the owner charters
  it. Numbers come only from `AIFgen.ps1` /
  `tools/coordination/session_coordinator.py claim-aif`.
- **AIF-109.** AIF-109 (dotscript-product-gaps) stays the product-gap list
  that feeds those lanes. It is not the home of the program. How AIF-217,
  AIF-218 and AIF-219 relate to it is set out under Relation to AIF-109.
- **R133.** R133 (`docs/ai-friendly/R_RULING_REGISTER_V1.md`) grandfathers a
  subset of an existing lane into that lane's number. These lanes are opened
  by the owner's explicit ruling of 2026-12-29 that each piece has its own AIF
  lane. R133 still applies inside each piece: a finding within a chartered
  piece amends that piece's lane. Work an existing lane already owns, such as
  arrays (AIF-038) or the stop threshold (AIF-036), stays there unless the
  owner rules otherwise.
- **Settled law.** Rulings D1-D5 and constraints C1-C6 in
  `docs/maintenance/DOTSCRIPT_BUILD_PLAN_V1.md` sec. 2 stand. Where this document and a
  cited authority disagree, the cited authority wins.

## Relation to AIF-109

AIF-109 already covers functions and procedures and error handling. It has a
build plan, `docs/maintenance/DOTSCRIPT_BUILD_PLAN_V1.md` (milestones M0-M8),
and the owner rulings of 2026-08-12 (D1-D5 in its sec. 2; resolved in
`docs/maintenance/DOTSCRIPT_FUNCTION_SURFACE_PRIOR_ART_V1.md` sec. 6). This
program reopens none of it.

- **AIF-218** points at AIF-109. It is the numbered home of the
  `functions_procedures` lane opened under AIF-109 on 2026-08-12, and it
  follows the AIF-109 build plan as written: M0 (re-measure and charter), M1
  (the separate normative `DOTSCRIPT_FUNCTIONS_SPEC_V1.md`), M2-M4 and M6,
  under rulings D1-D4 and constraints C1-C6.
- **AIF-219** points at AIF-109. It is the numbered home of the
  `error_handling` lane opened under AIF-109 on 2026-08-12, and it follows the
  build plan's M5 (error probe) under ruling D5. TRY/CATCH stays deferred per
  D5 and the M8 ledger. M5 is "parallel-safe after M3" (build plan sec. 4 and
  sec. 5), so building M5 waits until AIF-218 has completed M3.
- **M7 documentation (proposed).** The build plan keeps M7 inside the AIF-109
  plan and gives it to no other lane. Each slice carries its own M7 docs
  (guide, HELP, message ids, site): AIF-218 for functions and procedures,
  AIF-219 for the error probe. The build plan's order stands: M7 closeout
  requires all prior milestones and is one full-stack pass (sec. 5), so the
  shared registry and portal items (M7 item 4) are done once, in that
  closeout. This split of ownership is a proposal for the owner (build plan
  G6).
- **AIF-217** is the one new piece: the DotScript 1.0 language specification
  and conformance suite. It cites the M1 functions spec written under AIF-218
  and the D1-D5 rulings; it does not replace or reword them.
- **AIF-109** stays the product-gap umbrella that feeds these lanes. Where
  this document and the build plan or the rulings disagree, the build plan and
  the rulings win.
- **Stage.** All three lanes are at the planning stage only, under peer
  review. No engine source is written until the owner says to build.

## Lanes

### Chartered lanes

| AIF | Claim slug | Registry lane | Scope | Phase | Engine items (not approved) |
| --- | --- | --- | --- | --- | --- |
| AIF-217 | `dotscript-1-0-spec` | `language_spec` (new) | The DotScript 1.0 language specification and conformance suite | 1 | E1 |
| AIF-218 | `dotscript-functions-procedures` | `functions_procedures` | Points at AIF-109. Functions and procedures under D1-D4: call frames, parameters, LOCAL, RETURN (AIF-109 build plan M0-M4, M6, and its own M7 docs) | 3 | E3, E7, E8 |
| AIF-219 | `dotscript-error-handling` | `error_handling` | Points at AIF-109. Error handling under D5: error state a script can read, keeping STOP_ON_ERROR (AIF-109 build plan M5, after AIF-218 completes M3, and its own M7 docs). Structured ON ERROR / TRY stays deferred per D5 | 3 | E4a; E4b (outside M5) |

Claims: `coordination/aif/AIF-217.claim`, `coordination/aif/AIF-218.claim`,
`coordination/aif/AIF-219.claim`.

- `functions_procedures` and `error_handling` were registered on 2026-08-12
  under the AIF-109 umbrella. AIF-218 and AIF-219 are now their numbered homes.
- D5 defers TRY/CATCH. The build plan's M8 ledger allows it only if the M5
  probe pattern is shown insufficient. Chartering AIF-219 does not lift that.
- E4 was split on 2026-12-29. E4a is the M5 probe over the existing error
  state, which is all that D5 and M5 cover. E4b, wider error recording, is
  outside D5 and M5 and needs its own decision by the owner. It is listed
  under AIF-219 as a proposal; the owner may place it in AIF-036 instead,
  whose lane doc records the 2026-12-25 widening
  (`docs/maintenance/DOTSCRIPT_STOP_ON_ERROR_LANE_V1.md`).
- The functions spec (build plan M1, `DOTSCRIPT_FUNCTIONS_SPEC_V1.md`) is
  written under AIF-218 as the build plan says. AIF-217's language spec cites
  it rather than absorbing it.
- The design brief (`docs/maintenance/lanes/dotscript_language/DOTSCRIPT_LANGUAGE_DESIGN_BRIEF_V1.md`)
  expected a claim when the owner chartered the design. AIF-217 is that claim.
  The brief itself is still a draft, and who designs and who builds is open
  (brief Q5, Q6).
- Chartering a lane approves no engine change and assigns no builder.

### Pieces not yet chartered

These have no number. Each gets one only when the owner charters it. The
grouping is a proposal.

| Piece | Phase | Engine items |
| --- | --- | --- |
| Catalog unification | 2 | E2 |
| Execution path, exit codes and script arguments | 3 | E5, E6 |
| Control flow | 4 | E9 |
| Standard library and core functions (array functions may stay in AIF-038) | 4 | E10 |
| Modules and packaging | 4 | E11 |
| Restricted execution profile | 4 | E12 |
| Developer tooling | 5 | E13 |
| Documentation and 1.0 release | 6 | E14 |

## Scope calibration

This block covers the chartering change only. Each later phase carries its
own class, shown in its heading.

```text
operating_mode: production
change_class: C0 (non-behavioral record update)
build_target: documentation_only (the program's subject is dottalkpp_runtime)
product_profile: not_applicable (which profile carries DotScript 1.0 is open)
index_profile: not_applicable
scope_reason: owner approved recording the program and claiming its first lanes
affected_authorities: labtalk/registries/projects.yaml; docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md; labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md; coordination/aif/
minimum_gate_set: AIF collision and claim checks; prepush gate; registry parse
optional_educational_gates: none
deferred_gates_and_residual_risk: no runtime run; local-only state on Grimwood, the BBS and unmerged branches not seen
```

## Summary

DotScript has a dependable base: a shared command executor, IF and four loop forms, typed `$name` variables with arrays, 89 catalogued functions, and 262 registered regressions. What keeps it from professional use is the lack of real user functions and local scope, no error state a script can read, one level of subscript nesting, and documentation that lags the source.

Much of this is already planned. `project.x64base.dotscript` and the AIF-109 umbrella exist, five owner rulings (D1-D5) were made on 2026-08-12, and a December design brief and paradigm RFC are waiting on decisions. This program builds on that record and adds the specification, conformance, catalog, tooling, compatibility and release work around it.

Behavior claims are source-evidenced: the engine was not built or run for this survey. All targets in the plan are proposals.

## Sources

| Item | Value |
| --- | --- |
| Repository | deraldg/x64base, branch `development` |
| Survey HEAD | `8f58db0d558d35a09c3d338880b8a4feb0e6c98e` (PR #1160, 2026-12-29 5:35 AM PT) |
| Onboarding | 2026-12-29T13:54:58Z (5:54 AM PT); seed_commit `b31f35ee45058c046469a1bcbf492b7f28f5de10` |
| Survey scope | production, C0 read-only investigation, documentation_only; product and index profile not_applicable |
| Line numbers | `file:line` citations were measured at the survey HEAD |
| Language record | `docs/maintenance/DOTSCRIPT_BUILD_PLAN_V1.md`, `docs/maintenance/DOTSCRIPT_FUNCTION_SURFACE_PRIOR_ART_V1.md`, `docs/maintenance/DOTSCRIPT_ARRAYS_SPEC_V1.md`, `docs/maintenance/DOTSCRIPT_ARRAYS_LANE_V1.md`, `docs/maintenance/DOTSCRIPT_STOP_ON_ERROR_LANE_V1.md`, `docs/maintenance/lanes/dotscript_language/DOTSCRIPT_LANGUAGE_DESIGN_BRIEF_V1.md`, `docs/maintenance/lanes/dotscript_language/DOTSCRIPT_PARADIGM_RFC_V1.md` |
| Catalogs | `dottalkpp/data/metadata/SYSCMD.dbf`, `SYSFUNC.dbf`, `dottalkpp/data/help/HELP_TOPIC.dbf`, `src/cli/expr/function_catalog.cpp` |
| Manuals | `docs/manuals/developer/`; https://x64base.com/downloads/current/developer-manual-latest.html (candidate build at 828c540ef, 2026-12-22 10:38 AM PT); https://x64base.com/docs/dottalk/dotscript-language-guide/ |
| Not seen | Local-only files in the shared tree on Grimwood, the BBS, and unmerged branches such as `claude/aif-181-script-headers-wave1` and `claude/dq-rl-lint` |

## Current state

### What already exists

- `labtalk/registries/projects.yaml` registers `project.x64base.dotscript` (active_beta). Before this program it had nine lanes, including functions_procedures and error_handling.
- AIF-109 (`coordination/aif/AIF-109.claim`, lane dotscript-product-gaps) was the umbrella and stays the product-gap list. Related lanes: AIF-036 stop on error, AIF-037 lexing and AIF-038 arrays (the project's `notes`), and AIF-155 runtime DEF family.
- Rulings in `DOTSCRIPT_BUILD_PLAN_V1.md` sec. 2: D1 parameters on the signature, `FUNCTION NAME($A, $B)`; D2 explicit `LOCAL`, visible to callees; D3 bodies inline in the `.dts`; D4 recursion cap 1000; D5 expose error state to expressions, keep `STOP_ON_ERROR`, defer TRY/CATCH. C1-C6 cover reference passing, reserved `{|`, keyword collisions, record loops, limits and message ids, and one source of truth.
- The build plan's milestones M0-M8 have not started in the tree: neither the planned `DOTSCRIPT_FUNCTIONS_SPEC_V1.md` nor `dotscript_functions_regression.dts` exists.
- The 2026-12-07 design brief (draft, not sent to Codex) asks for a complete `DOTSCRIPT_LANGUAGE_SPEC_V1.md` before code. The paradigm RFC above it records 1 of 6 replies.

### Top 5 gaps

1. No user functions or local scope: DEFFN ignores arguments and returns stored text (`src/cli/cmd_deffn.cpp:36`); DEFCMD prints its body (`src/cli/cmd_defcmd.cpp:37`); `push_scope`/`pop_scope` have no callers (`include/xexpr/var_store.hpp:60`).
2. Errors are mostly invisible to scripts: No catalogued function reads error state. `STOP_ON_ERROR` defaults OFF and trips only on recorded errors (`src/cli/cmd_stop_on_error.cpp:32`). `run_shell` returns 0 even after a stop (`src/cli/shell.cpp:738`, `:806`).
3. Composition stops at one subscript: `g_dotscript_depth >= 2` refuses deeper calls (`src/cli/cmd_dotscript.cpp:533`); no script arguments (`src/cli/main.cpp:198`); no include or module form.
4. No single specification, and docs disagree with source: The spec is unwritten. DEV-06 is a 2026-05-24 draft, and the readiness seed, AI_README and public guide carry stale or doubtful statements (see Drift).
5. Uneven execution paths and no authoring tools: Four script readers; `cmd_test.cpp:329` and `init_script_runner.cpp:106` call the executor without the body-buffer gate. No DotScript linter, formatter, debugger or editor grammar was found.

### Language features

| Feature | State | Evidence |
| --- | --- | --- |
| Script runner | Present | One logical line at a time through `shell_execute_line`; `;` continuation (`src/cli/cmd_dotscript.cpp:600`). |
| Comments | Present | Shared lexer (`src/cli/dotscript_lexing.cpp`); an unquoted `#` also starts an inline comment (`:57`, OI-052). |
| IF / ELSE / ENDIF | Partial | No ELSEIF (`src/cli/cmd_if.cpp:10`). |
| Loops | Partial | LOOP n, capped at 10000 (`cmd_loop.cpp:143`); WHILE and UNTIL advance one record per pass (`cmd_while.cpp:273`, `cmd_until.cpp:273`); SCAN, no nesting (`cmd_scan.cpp:537`). No general condition loop, FOR EACH, break or continue. |
| Multi-way branch | Missing | The command `CASE` is the education case-study command (`src/cli/shell_commands.cpp:636`). A CASE expression exists in `src/cli/expr/parser.cpp:142`. |
| Variables | Partial | `VAR` stores typed values read as `$name` (`cmd_var.cpp:10`). `SET VAR` is a separate text store read as `&name` (`shell_var_utils.cpp:207`). |
| Arrays | Partial | Literals and one-based subscripts work (`DOTSCRIPT_ARRAYS_LANE_V1.md`, M1b-2c). ALEN, AADD and the other M1b-3 functions are not exposed. |
| Macros and eval | Partial | `&name` expands outside quotes (`shell_api.cpp:416`). EVAL is an alias of EVALUATE, which prints .T. or .F. (`src/edu/edu_evaluate.cpp:19`). |
| Functions and scope | Missing | Registration seams only. The custom-function seam passes strings (`include/cli/expr/fn_custom.hpp:34`). |
| Error handling | Partial | Threshold stop, ERROR_CLEAR/ERROR_STATUS, and SET TXNABORT default ON (`cmd_set.cpp:1890`). No probe function, ON ERROR or TRY. |
| Modules | Missing | One subscript, with a defined search order and `DOTSCRIPT WHICH` (`cmd_dotscript.cpp:40-58`). |
| Trace and debug | Partial | TRACE prints file:line (`cmd_dotscript.cpp:608`); OUT captures output; SET TIMER times commands (`shell_api.cpp:461`). No breakpoints or stepping found. |
| Security | Partial | Host and network access are opt-in (`include/cli/external_process_policy.hpp:46-47`); the dev-tools gate is dormant by default. A script otherwise has the session's rights (`cmd_dotscript.cpp:66`). |

Bare `cmd_*.cpp` and other shell file names are under `src/cli/`.

### Developer manual

- The published manual calls itself a candidate build. 11 of the 54 DEV chapters in the repo are stubs that defer to the website, including DEV-27 errors, DEV-30 engine API and DEV-34 ecosystem comparison. 8 assembled parts are pending a generator, and DEV-53 is not in the published build.
- Extension points in source: `register_extension_command` (`include/cli/command_registry.hpp:136`), self-registering functions (`src/ext/fn/fn_student_text_autoreg.cpp:132`), host and custom functions (`include/cli/expr/fn_custom.hpp:41-50`). DEV-05 states the doctrine but does not walk through adding one. `DESCRIBE COMMAND|FUNCTION ... AS JSON` (`cmd_describe.cpp:34-35`) is a ready feed for tools.

### Drift

| Where | Disagreement |
| --- | --- |
| Readiness seed | `DOTTALKPP_DOTSCRIPT_READINESS_SEEDS_V1.md:49-59` describes a plain command sequence that continues past unknown commands. Source has IF, loops and VAR, and an unknown command now stops a script when STOP_ON_ERROR is set. |
| AI_README | `AI_README.md:699` says never capture with DOTSCRIPT OUT. Source says OUT captures everything (`cmd_dotscript.cpp:431`). |
| Rulings status | The AIF-109 status cell (`AI_INTERACTION_INTAKE_QUEUE_V1.md:178`) and OI-030 (`coordination/OPEN_ITEMS.md:59`) say the rulings are pending. They were resolved 2026-08-12 (`DOTSCRIPT_FUNCTION_SURFACE_PRIOR_ART_V1.md:319`). |
| Lane headers | `DOTSCRIPT_STOP_ON_ERROR_LANE_V1.md:3` says build and prove pending; `DOTSCRIPT_ARRAYS_SPEC_V1.md:7` says not runtime-proven. The project's `notes` in `projects.yaml` say both are proven or live. |
| Build plan | M8 (`:292`) offers bare `CASE...ENDCASE`; CASE is already registered. The comment at `cmd_dotscript.cpp:666` predates the in-loop bail-out. |
| Design brief | P10 (`:55`) lists DEFCMD_BODY_OK as a regression; it is a marker inside DEF_FAMILY (`cmd_regression.cpp:4245`). The path rule at `:88` predates the 2026-12-09 change. |
| Manual DOTSCRIPT page | Omits `DOTSCRIPT WHICH` and keeps the old path and OUT wording (`command_reference_v1/commands/dotscript.md:48,58`). The tracked HELP store already has WHICH. |
| Manual DEV-06 | 543 bytes, last verified 2026-05-24. Shows `. mcc` (`dev-06-dotscript.md:21`); AI_README says a leading period is rejected. |
| Manual DEV-05, DEV-11 | Call SYSCMD and SYSFUNC future metadata (`dev-05-command-system.md:151`, `dev-11-expression-engine.md:19`). Both are populated. DEV-05 cites 473 HELP topics; there are 695. |
| Public guide | Omits `VAR`/`$name` and arrays. Its LOOP example increments with plain `SET VAR`, which stores text (`shell_var_utils.cpp:207`; `SET VAR!` evaluates). Its WHILE and UNTIL examples add SKIP inside loops that already advance. Both are read from source, not run. |

## Maturity scorecard

Scale: 0 absent, 1 planned or minimal, 2 partial, 3 working, 4 professional. Scores are the planner's assessment of the cited evidence.

| Area | Now | Evidence | Target |
| --- | --- | --- | --- |
| Specification and grammar | 1 | Arrays spec and build plan only; language spec unwritten | 4: accepted spec with EBNF |
| Control flow | 2 | IF, LOOP, SCAN, record-bound WHILE/UNTIL | 4: general loop, branch, early exit |
| Functions and scope | 1 | D1-D4 ruled; inert DEFFN/DEFCMD | 4: functions, LOCAL, RETURN, recursion |
| Data structures | 2 | Arrays without library functions | 3: array library and data bridges |
| Error model | 2 | Threshold stop and TXNABORT; no probe | 4: probe and exit codes; wider recording only if the owner approves E4b |
| Modules and packaging | 1 | One subscript; defined search path | 3: imports, load-once, library layout |
| Standard library | 2 | 89 functions; no IIF or type test | 3: agreed core set, fully documented |
| Catalogs | 3 | normcheck passes; 22 status values | 4: one status vocabulary, full coverage |
| Tests | 3 | 262 specs, 234 graded; ERRORSTOP and SCAN_PARITY ungraded | 4: conformance suite tied to spec rules |
| Debugging and trace | 2 | TRACE, OUT, SET TIMER; OI-053 open | 3: step, breakpoints, inspect |
| Lint and formatter | 0 | None found for `.dts` | 3: linter in the gate, formatter |
| Editor support | 0 | No grammar or language server found | 3: highlighting and a basic LSP |
| Performance | 1 | SET TIMER and AIF-207 timing log; no DotScript benchmark found | 3: registered benchmarks |
| Compatibility and versioning | 1 | Engine version 1.4 (`CMakeLists.txt:24`); no language version or deprecation policy found | 4: policy, version marker, change log |
| Security | 2 | Opt-in host and network gates | 3: documented trust model, restricted profile |
| Documentation | 1 | Stale DEV-06 and guide | 4: generated reference, proven examples |

## Catalog metrics

| Measure | Count | How computed |
| --- | --- | --- |
| Registered command names | 267 | normcheck_v1 over all `registry().add` sites, across build profiles |
| SYSCMD commands | 261 | 229 command, 20 alias, 12 syntax-command; the other 6 are `!` and 5 two-word forms |
| Distinct handlers in SYSCMD | 249 | 12 handlers are shared by 24 names |
| Contract blocks | 258 | contract_inventory.py: 229 files; 247 blocks name 241 commands, 11 are unnamed tooling blocks |
| Commands with a contract | 239 / 261 | Exact name match; all 239 have usage. Of the 22 without, 20 are aliases, plus BUILD and SETPATH (contracted as SET PATH) |
| Commands with examples | 93 / 261 | At least one EXAMPLES line in a contract block |
| Supported commands | 179 / 261 | Any block with status supported |
| Other contract statuses | 60 | First block: 25 experimental, 9 developer, 6 supported-conditional, 1 candidate, 2 deprecated forms, 17 other |
| Distinct status values | 22 | Across named blocks. There is no stable tier; supported is the top |
| Commands in HELP_TOPIC | 252 / 261 | 234 marked supported; the 9 missing are SET* aliases. dotref covers 261 |
| Commands seen in regressions | 186 / 261 | Name starts a line in a registered script; called subscripts and C++ tests not counted |
| Commands with a manual page | 143 / 261 | 107 of the 179 supported. The 191 pages also hold 27 functions and 21 other topics |
| Status disagreements | 28 / 109 | check_contract_status_drift.py: manual says supported in all 28 |
| SYSFUNC functions | 89 | 87 FunctionDoc entries plus aliases TRIM and STRCAT; all implemented, core, active |
| Functions with syntax and examples | 87 / 87 | FunctionDoc entries in `function_catalog.cpp` |
| Functions callable from CALC | 82 / 89 | CALC_CALL; the 7 others are cursor functions and ISNULL |
| Functions in HELP_TOPIC | 35 / 89 | Name match only; HELP FUNCTION reads the function catalog directly |
| Functions seen in regressions | 69 / 89 | `NAME(` in a registered script |
| Functions in the manual | 85 / 87 | Name match only; HELP reads the function catalog directly (`cmd_help.cpp:196`) |
| Callable names outside SYSFUNC | 6 | COALESCE, NVL, IFNULL, NULLIF (`function_signature.cpp:287-288`); STU_UPPER, STU_REPEAT in `src/ext/fn` |
| Regression specs | 262 | `kRegressionSpecs`: 37 default, 234 graded, 28 not graded |
| Script corpus | 781 | Tracked `.dts` in any case; 553 under `dottalkpp/data/scripts` |

- normcheck_v1 passed with 0 findings in all 7 lanes. SYSCMD has no status column, and SYSFUNC's HANDLER and VER_AT are blank on all 89 rows.
- Six names have two contract blocks (DOTSCRIPT, ERP, HELP, IDX, LMDB, PSHELL). DOTSCRIPT's disagreement comes from its supplemental block. TRANSACTION has a contract but no implementation (`cmd_transaction.cpp:56`).
- Corpus use, in files: STOP_ON_ERROR or SET ERRORSTOP 311, DO/DOTSCRIPT 150, SQLSEL 137, SCAN 70, IF 60, VAR 51. 81 files carry a `Safety:` header and 9 an `@dottalk.file` banner.

## Phased plan

Engine items (E1-E14, with E4 split into E4a and E4b) are listed only under Engine changes for owner approval. Lane assignments per phase are proposed.

- Compatibility: existing scripts keep running by default. A breaking change needs an owner ruling, a migration note and a checker.
- Deprecation: announce in the contract and catalog, warn in the linter, keep for an agreed number of releases, then remove only in a major version.
- Versioning: decide whether DotScript follows the engine version or has its own. `CMakeLists.txt` stays the single engine authority.
- Each phase follows intake, design/RFC, spike, implementation with a proof gate, then docs and closeout. Behavior is claimed only after a runtime_observed proof and a registered regression. Entering the default suite needs two PASS runs on one build (`tools/staging/prepush_gate.py:1185`).

### Phase 0: Foundations and decisions (C0-C1)

Goal: Settle direction and fix the record before any design or code.

Outside the engine:

- Record the 1.0 release program in `labtalk/registries/projects.yaml` and charter the first per-piece AIF lanes (AIF-217, AIF-218, AIF-219). Done in the change that adds this document, subject to owner review.
- Owner answers on the paradigm RFC and design brief Q1-Q6. These bear on
  AIF-217. AIF-218 and AIF-219 follow the AIF-109 build plan and rulings and
  do not wait on them.
- Correct the stale status text in the AIF-109 row, OI-030, the readiness seed, AI_README and lane headers.
- Ground-truth report (brief D0, build plan M0) with runtime transcripts and a build stamp.
- Classify the 781-script corpus and record a baseline run of the DotScript regressions.

- Engine: None.
- Entry: Owner accepts this plan.
- Exit: Decisions recorded; every drift row in this report closed or assigned.
- Gate: 0 open contradictions between the intake row and the rulings; baseline transcripts committed.
- Risk: Waiting on the paradigm decision stalls AIF-217. Record cleanup, baseline work and the build plan's M0 and M1 can proceed meanwhile.

### Phase 1: Specification and conformance (C2)

Lane: AIF-217.
Goal: One authority for what DotScript means.

Outside the engine:

- `DOTSCRIPT_LANGUAGE_SPEC_V1.md` through the brief's D1-D13, citing the M1 functions spec written under AIF-218.
- EBNF for lexical structure, statements and expressions; reserved-word list checked against the 267 registered names.
- Conformance suite for current behavior: one or more graded cases per spec rule, mapped in a traceability table.
- Compatibility, deprecation and versioning policy; error-model chapter.

- Engine: E1 to register and grade conformance specs in `kRegressionSpecs`.
- Entry: Phase 0 exit.
- Exit: Spec meets the brief's 10 acceptance criteria and the owner accepts it.
- Gate: 100% of current-behavior rules have a graded case; 0 unresolved keyword collisions.
- Risk: The full design takes too long. Accept the core chapters first if the owner allows.

### Phase 2: Catalog unification (C2, parallel with Phase 1)

Lane: not yet chartered.
Goal: Every public command and function described once, consistently.

Outside the engine:

- Closed status vocabulary, reusing the lifecycle, completeness and audience axes already proposed in check_contract_status_drift.py.
- One generated catalog export for tools, built from the existing harvesters.
- Examples for supported commands; decide whether the 6 uncatalogued callable names join SYSFUNC.
- Ratchet FN_COVERAGE and status drift from warn to fail.

- Engine: E2 for contract edits in source and any new catalog columns.
- Entry: Phase 0 exit.
- Exit: Catalog targets met.
- Gate: 100% of non-alias commands contracted; 100% of supported commands with an example, a manual page or a recorded disposition, and a regression; 0 status disagreements; 0 uncatalogued callable builtins without a disposition.
- Risk: Mass contract edits collide with other lanes. Work in small batches.

### Phase 3: Core language (C3)

Lanes: AIF-218 (E3, E7, E8), AIF-219 (E4a; E4b outside M5); E5 and E6 not yet chartered.
Goal: Functions, scope, readable errors and dependable execution.

Outside the engine:

- A throwaway spike outside the tree, if approved, to measure call cost and the typed-value path.
- Regression scripts and transcripts for each slice.
- Each AIF-218 and AIF-219 slice carries its own M7 docs (guide, HELP, message ids, site), closed out in the build plan's M7 pass (proposed; see Relation to AIF-109).

- Engine: E3 functions and frames, E4a error probe over existing state, E4b wider error recording (separate owner decision), E5 exit codes and arguments, E6 one execution path (depends on open question 8), E7 deeper nesting, E8 DEFFN/DEFCMD promotion.
- Entry: The AIF-109 build plan order (M0, then the M1 functions spec, before M2); per-item owner approval; the owner's word to build.
- Order: AIF-219 (M5) waits on AIF-218 reaching M3. M5 is parallel-safe only after M3 (build plan sec. 4 M5 and sec. 5), so the M5 build starts once AIF-218 has passed the M3 exit gate; it may then interleave with M4 and M6. Planning notes for M5 need not wait.
- Exit: Each approved slice proven and registered.
- Gate: DOTSCRIPT_FUNC (F_T1-F_T10) and DOTSCRIPT_ERRPROBE green; baseline suite green on the same build; the same conformance cases pass under `--script` and DOTSCRIPT.
- Risk: Regressions in the shared executor; side effects from functions called inside WHERE or SQLSEL.

### Phase 4: Complete the language (C2-C3)

Lanes: not yet chartered.
Goal: Fill the remaining gaps that real scripts need.

Outside the engine:

- Standard-library modules written in DotScript, each with tests.
- Library layout and packaging convention using `@dottalk.file` banners.

- Engine: E9 control flow (depends on open questions 8 and 9), E10 array and core functions, E11 modules and imports, E12 restricted execution profile.
- Entry: Phase 3 functions and errors proven.
- Exit: A sample application runs on the new surface.
- Gate: Each new construct has a graded spec; 0 unclassified corpus scripts; no unapproved breakage.
- Risk: Scope creep toward a general-purpose language. Hold to the brief's headroom rule.

### Phase 5: Developer tooling (C1-C2)

Lane: not yet chartered.
Goal: Make DotScript comfortable to write and debug.

Outside the engine:

- Python 3 stdlib linter: unknown commands, unbalanced blocks, deprecated use, missing headers.
- Formatter with round-trip tests over the corpus.
- Editor syntax highlighting generated from the catalog, then a basic LSP for completion, hover and diagnostics.
- Benchmark recipes for dispatch, loops, calls and expressions in the AIF-207 recipe book.

- Engine: E13 debugger hooks and structured trace.
- Entry: Linter and highlighting can start after Phase 1; debugger after Phase 3.
- Exit: Tools run on Windows and Linux.
- Gate: Linter clean on new scripts; formatter idempotent on 100% of the corpus; benchmarks registered with an in-run baseline.
- Risk: An outside parser drifts from the engine. Share conformance fixtures.

### Phase 6: Documentation and 1.0 release (C4)

Lane: not yet chartered.
Goal: Ship a version users can rely on.

Outside the engine:

- Rewritten DEV-06, DEV-11 and DEV-27; a DotScript user guide with executed examples.
- Migration guide, change log, deprecation list.
- The M7 docs for functions and the error probe come from AIF-218 and AIF-219 (see Relation to AIF-109); this phase builds on them.
- Release through the existing promotion path; closeout per the definition of done.

- Engine: E14 language version marker, if chosen.
- Entry: Phases 1-5 exit, or an owner-approved subset.
- Exit: Owner approves the release.
- Gate: Full conformance suite green twice on one build per platform; runtime_observed proofs committed; 100% of documented examples executed; live readback after publishing.
- Risk: Publishing ahead of proof. Claims follow the evidence tiers.

## First 5 moves

1. Charter the 1.0 program and its first lanes: Record the program on project.x64base.dotscript by PR with AIF-217, AIF-218 and AIF-219 (this change), with AIF-218 and AIF-219 pointing at AIF-109's build plan and rulings, then answer the paradigm RFC and brief Q1-Q6 for AIF-217.
2. Correct the stale record: Update the AIF-109 status, OI-030, the readiness seed, AI_README:699 and the lane headers.
3. Record a runtime baseline: Run the DotScript regressions on a stamped build and confirm the doubtful guide examples and the TEST reader.
4. Start the specification (AIF-217) with the as-built grammar: Write D0 and D1 of the brief, plus the keyword collision check.
5. Propose the catalog status vocabulary and a report-only linter: Both are outside the engine and give early, measurable value.

## Engine changes for owner approval

None of these may start without the owner's (member.derald) approval. Chartering the program or a lane does not approve any of them.

| ID | Change | Rationale | Risk | Non-engine alternative |
| --- | --- | --- | --- | --- |
| E1 | Register and grade conformance specs | Puts the suite under REGRESSION and grades ERRORSTOP and SCAN_PARITY. | Low. Touches the large `cmd_regression.cpp`. | External Python runner with golden transcripts. |
| E2 | Normalize contract status and examples in source | One vocabulary and fuller docs. | Low to medium. Status drives publication (`metacollect.cpp:681`). | Mapping table in the harvester. |
| E3 | Functions, frames, LOCAL, RETURN | Implements D1-D4. Needs a typed call path. | High. Core executor and evaluator change. | External preprocessor that expands calls; no recursion. |
| E4a | Error probe functions over the existing error state (last error and generation counter) | Implements D5 and build plan M5, which only expose existing state. | Low to medium. Read-only over existing state; fn specs and SYSFUNC must reconcile in the same slice (M5). | Post-run transcript scanning. |
| E4b | Wider error recording: record failures that are not recorded today. Needs a separate decision by the owner (member.derald) | Not covered by D5 or M5. The probe and STOP_ON_ERROR see only recorded errors. | Medium. It can stop scripts that run today when STOP_ON_ERROR is set; the 2026-12-25 widening in the AIF-036 lane doc did so. | Leave recording as it is and document which failures are recorded. |
| E5 | Nonzero exit code on a stopped script; script arguments | Lets schedulers and CI trust a run. | Medium. Callers may rely on exit 0. | Wrapper that scans output; pass values through environment or files. |
| E6 | One execution path for all script readers | Removes differences between `--script`, DOTSCRIPT, TEST and init. Depends on open question 8 (brief Q3). | High. Shared reader behavior. | Document the differences and lint for them. |
| E7 | Lift the nesting limits | Allows real composition (M4). | Medium. Runaway recursion without a cap. | External bundler that inlines subscripts. |
| E8 | Real bodies for DEFFN and DEFCMD | Makes the student surface teachable (M6, OI-030). | Medium. Permission gate question. | Leave as is and document the limit. |
| E9 | General loop, multi-way branch, early exit, FOR EACH | Completes control flow. Depends on open questions 9 (brief Q4) and 8 (brief Q3). | Medium. Keyword collisions; C3 and C4 apply. | None practical beyond nested IF. |
| E10 | Array functions and agreed core functions | Finishes AIF-038 M1b-3 and fills library gaps. | Low to medium. Catalog and evaluator parity. | Write helpers in DotScript once E3 exists. |
| E11 | Module import with load-once | Reusable libraries. | Medium. Path and shadowing rules. | External bundler. |
| E12 | Restricted execution profile for scripts | Safer running of others' scripts. | Medium. Easy to leave holes. | OS-level sandbox and disposable data copies. |
| E13 | Debugger hooks: step, breakpoint, inspect | Interactive debugging. | Medium. Hooks in the hot path. | Richer offline analysis of TRACE output. |
| E14 | Language version marker and deprecation warnings | Enforces the compatibility policy. | Low to medium. | Linter-only checks against a header comment. |

## Risks

- Rebuilding what exists: reuse the AIF-109 gap list, the build plan, normcheck and the recipe book.
- Silent behavior change for 781 tracked scripts, plus any untracked local ones.
- Two variable systems and several expression evaluators make parity work larger than it looks.
- Regression validators live in C++, so every graded case is an engine edit unless an outside runner is accepted.
- Findings here were not run; the baseline in Phase 0 may correct some.

## Open questions for the owner

The question of where this work lives was settled on 2026-12-29 (see Program home).
The question of whether the function and error work may start before the
paradigm ruling and the full spec was dropped on 2026-12-29: the AIF-109 build
plan and its 2026-08-12 rulings already set that order (M0, then the M1
functions spec, then code), and the only remaining gate is the owner's word to
build, stated above. Questions that D1-D5 settle are not open.

Every question below is the owner's to decide. "Brief" means
`docs/maintenance/lanes/dotscript_language/DOTSCRIPT_LANGUAGE_DESIGN_BRIEF_V1.md`,
a draft whose sec. 6 recommendations are Claude's. Peer views come from the
coordinator's review (board.worklog #1845). Neither is a decision. Questions 8
and 9 were appended so that 1-7 keep the numbers used in review.

1. Who designs and who builds (brief Q5, Q6)? For AIF-218 and AIF-219, builds and runs stay maintainer-executed (build plan G4).
2. Is 1.0 limited to a database application language, with general-purpose features only designed? Brief sec. 6, Q1 recommends yes: limit the build plan to the database application language, with general-purpose items designed but deferred, because the database binding is where DotScript is unique. Owner decision.
3. Must every existing script keep running unchanged? Brief sec. 6, Q2 recommends: existing scripts run unchanged; new features additive; a version header only where a change cannot be additive. Owner decision.
4. Which product profile carries DotScript 1.0, and does it get its own version number?
5. May the AIF-217 conformance tests be graded by an external runner instead of `kRegressionSpecs`? (AIF-218 and AIF-219 proofs are promoted into `kRegressionSpecs` per build plan G2.) Peer view (coordinator review #1845, not a decision): yes, for spec cases only.
6. Are an LSP and an interactive debugger wanted, given the x64de ruling against a RAD IDE for now?
7. Should a stopped `--script` run return a nonzero exit code? Peer view (coordinator review #1845, not a decision): yes, with a dev-queue row and a check of callers that rely on exit 0.
8. May the designer propose replacing the line-at-a-time executor with a parse-then-run interpreter (brief sec. 6, Q3)? E6 depends on this, because the answer decides what the one execution path is; E9 depends on it too, because control flow interacts with the executor (brief sec. 2 items 5 and 9). The brief recommends yes, priced, as an open decision.
9. Who names break, continue and the multi-way branch (brief sec. 6, Q4): does the owner rule the names, or does the designer propose and the owner pick? E9 depends on this. EXIT, LOOP and DO are taken (C3), and the M8 ledger calls break/continue naming an owner call. The brief recommends that the designer proposes.

## Change log

| Date | Version | Change |
| --- | --- | --- |
| 2026-12-29 | v1 | First proposal by member.ai.grok.xai from development 8f58db0d5. Review-needed. |
| 2026-12-29 | v1.1 | Derald ruled the home: DotScript 1.0 release program of project.x64base.dotscript, with each piece as its own AIF lane. Lane-home question removed; Phase 0 and first moves updated. |
| 2026-12-29 | v1.2 | Recorded in the repository as the DotScript 1.0 release program; AIF-217, AIF-218 and AIF-219 claimed. Review-needed. |
| 2026-12-29 | v1.3 | Coordinator ruling (board.worklog #1830/#1836/#1838), confirmed by the owner: AIF-218 and AIF-219 point at AIF-109 and follow its build plan (M0-M8) and 2026-08-12 rulings; added Relation to AIF-109; the M1 functions spec stays separate under AIF-218; dropped the open question on starting before the paradigm ruling (the build plan settles it) and narrowed the external-runner question to AIF-217; planning stage only, under peer review, no engine source until the owner says to build. |
| 2026-12-29 | v1.4 | Coordinator peer review (board.worklog #1845/#1852): E4 split into E4a (probe over existing error state, D5/M5) and E4b (wider error recording, separate owner decision); each AIF-218 and AIF-219 slice carries its own M7 docs (proposed); AIF-219's M5 waits on AIF-218 completing M3; brief Q3 and Q4 added as open questions 8 and 9; brief sec. 6 recommendations cited on questions 2 and 3; peer views recorded on questions 5 and 7. No owner decision is made here. |
