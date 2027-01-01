# DotScript Functions Spec V1 -- functions, frames, LOCAL and RETURN

    status      : owner-approved pending peer review. Normative design (build
                  plan M1). The owner ruled FQ1-FQ7 as recommended and accepted
                  the two spec-decided items on 2026-12-29 (sec. 11, sec. 12).
                  M2 (core frames) is built in source and waits for the
                  maintainer's run (sec. 17). M3 (prove and promote) is in
                  source with F_T6 included and waits for that run too
                  (sec. 18). M4 (nesting) is built in source and waits for that
                  run (sec. 19). M5 and later are PLANNED.
    lane        : AIF-218 (dotscript-functions-procedures), pointing at AIF-109
    project     : project.x64base.dotscript, DotScript 1.0 release program
    owner       : member.derald
    author      : member.ai.grok.xai
    date        : 2026-12-29 PT
    version     : v0.7 (owner-approved pending peer review; M2 to M4 progress added)
    measured at : development b5e3914b87a1b6ae0a0a3964ededb3b9d311f6ee

## 0. Authority and how to read this

This is the separate functions spec that M1 of
`docs/maintenance/DOTSCRIPT_BUILD_PLAN_V1.md` (the "build plan") asks for,
written before code. AIF-218 is the numbered home of the
`functions_procedures` lane under AIF-109
(`docs/maintenance/DOTSCRIPT_1_0_RELEASE_PROGRAM_V1.md`, the "program doc").

Short names used below:

| Name | Document |
| --- | --- |
| sN | Section N of `docs/maintenance/DOTSCRIPT_ARRAYS_SPEC_V1.md` (build plan I1) |
| I2 | `docs/maintenance/DOTSCRIPT_FUNCTION_SURFACE_PRIOR_ART_V1.md` |
| D1-D5, C1-C6, G1-G6 | Build plan sec. 2 and sec. 3 |
| brief | `docs/maintenance/lanes/dotscript_language/DOTSCRIPT_LANGUAGE_DESIGN_BRIEF_V1.md` |
| R5 | Ruling R5 on NULL, `docs/maintenance/DESIGN_X64_NATIVE_NULL_V1.md` sec. 9 |

- Where this spec and a ruling or a cited authority disagree, the ruling or
  the authority wins. No ruling is reopened and no reversal is proposed.
- MUST, MUST NOT, SHOULD and MAY are normative, as in the arrays spec. They
  bind the implementation once the owner accepts this spec.
- Each rule is numbered and tagged: **[inherited: source]** for a rule taken
  from an authority, **[new]** for a rule this spec adds, **[open: FQn]** for
  a point the rulings leave open. An open point shows a recommendation only.
  It is an owner question under G6 (sec. 12), not a decision. On 2026-12-29
  the owner ruled FQ1-FQ7 as recommended, so those tags now read
  **[ruled: FQn]**.
- The authority chain is the arrays spec's: "Runtime proves. Source defines.
  HELP explains."
- The owner's word "build" of 2026-12-29 is recorded in the program doc. Code
  starts at M2, after this M1 spec passes its exit gate. The owner's scope
  ruling of the same day, "a but scope in and allow room for all in v2",
  approves E3, E7 and E8 for this lane, and E4a for AIF-219, for build after
  M1. E4b and the other engine items are planned v2, with room reserved in
  1.0 (see Room for v2, after sec. 10).
- AIF-217's language spec cites this document and does not reword it.

## 1. Rulings carried verbatim

Copied from build plan sec. 2. The full ruling text is I2 sec. 6.

| D | Ruling |
| --- | --- |
| D1 | Parameters on the FUNCTION signature line: `FUNCTION NAME($A, $B)`. Not a PARAMETERS body line |
| D2 | `LOCAL` is explicitly declared; scope is Pascal-style procedure nesting -- a local is visible to the declaring procedure AND its callees; an inner declaration of the same name shadows. (Close kin of classic xBase PRIVATE; pure lexical isolation was NOT chosen) |
| D3 | Function bodies live INLINE in the `.dts` file |
| D4 | Recursion cap: hard 1000 as a NAMED CONSTANT (one edit to change), matching LOOP's max-iterations precedent |

D5 (expose error state, keep STOP_ON_ERROR, defer TRY/CATCH) belongs to
AIF-219 and M5. This spec only keeps to it.

## 2. Provenance classification (s3)

Every public form here SHOULD carry provenance metadata, following s3.

### 2.1 xBase or Fox compatibility lane (s3.1)

`FUNCTION`, `ENDFUNC`, `RETURN` and `LOCAL` have xBase ancestry. They belong
primarily in `include/foxref.hpp` when implemented, labeled
`Origin: xBase`. The reference MUST NOT claim strict Visual FoxPro
compatibility, because the behavior departs from it on purpose:

| Form | Departure | Why |
| --- | --- | --- |
| `FUNCTION NAME($A)` | Parameters only on the signature; no PARAMETERS or LPARAMETERS line | D1 |
| `LOCAL` | Visible to callees, like xBase PRIVATE rather than xBase LOCAL | D2 |
| `ENDFUNC` | Required; the next definition does not close the previous one | The body is captured line by line (sec. 5) |
| Arity | Exact; no missing or extra arguments | Strict first (D4's doctrine); `FUNC_PARAM_COUNT` |

### 2.2 DotScript syntax lane (s3.2)

The `$name` convention in signatures and LOCAL lists, `VAR name = expr` as
the assignment statement, and the capture of bodies by the script reader are
native DotScript language.

### 2.3 Native DotTalk++ lane (s3.3)

`FUNCTION LIST` and `FUNCTION INFO` (sec. 8), the `FUNC_*` message family
(sec. 7) and the opt-in DEFFN/DEFCMD forms (sec. 6) belong in
`include/dotref.hpp` when implemented, and MUST appear in ordinary help,
SelfDoc, manuals, examples and tests.

## 3. Grammar (M1 item 1)

```text
definition  := "FUNCTION" ws name "(" [ param ("," param)* ] ")" NEWLINE
               body
               "ENDFUNC" NEWLINE
param       := "$" varname
return_stmt := "RETURN" [ ws expression ] NEWLINE
local_stmt  := "LOCAL" ws param ("," param)* NEWLINE
call_expr   := name "(" [ expression ("," expression)* ] ")"
call_stmt   := call_expr NEWLINE
diagnostic  := "FUNCTION" ws ( "LIST" | "INFO" ws name | "USAGE" ) NEWLINE
name        := (letter | "_") (letter | digit | "_")*
varname     := (letter | "_") (letter | digit | "_")*
```

`body` is a sequence of ordinary DotScript logical lines. `ws` is required
whitespace. Other whitespace between tokens is optional.

- **F1 [inherited: M1 item 1]** Keywords and names are case-insensitive.
  Keywords are spelled in full; there are no four-letter abbreviations.
- **F2 [inherited: D1]** Parameters appear only on the signature line. A
  function with no parameters is written `FUNCTION NAME()`.
- **F3 [inherited: C2, C3]** The grammar adds no token beyond `(` and `)` in
  the signature position. `{|` stays reserved for code blocks (s7). EXIT,
  LOOP and DO keep their meanings, and no break, continue or case keyword is
  introduced.
- **F4 [new]** One keyword: v1 has `FUNCTION` only and no
  `PROCEDURE`/`ENDPROC` twin. This is a spec-decided item shown to the owner
  (sec. 11).
- **F5 [inherited: s3.2; new for the signature]** Every parameter and LOCAL
  name carries the `$` sigil. `varname` follows the existing variable-name
  rules, including the reserved words (`src/cli/dotscript_var_name.cpp:105`).
  Assignment stays `VAR name = expr`, which takes the bare name today
  (`src/cli/cmd_var.cpp:110`). This spec adds no bare `$name = expr` form.
  Note, 2026-12-29: by owner ruling that day ("also allow bare $a[i] = expr"),
  AIF-038 also accepts the bare form `$a[i] = expr` (s9 implementation note).
  It is limited to indexed targets and runs as `VAR a[i] = expr`. It does not
  open bare `$name = expr`: assigning a whole variable still needs `VAR`.
- **F6 [new]** A function name MUST NOT be a reserved control or expression
  word (`src/cli/dotscript_var_name.cpp:22-39`), LIST, INFO, USAGE or HELP,
  or one of this spec's keywords. Duplicate parameter names are refused.
- **F7 [new]** A definition is recognized only when `(` follows the name.
  Without `(`, the line is a diagnostic or a usage error. So
  `FUNCTION LIST()` is a refused definition and `FUNCTION LIST` is the
  diagnostic.
- **F8 [new]** Comments and `;` continuation are those of the shared lexer
  and script reader (`src/cli/dotscript_lexing.cpp:42`,
  `src/cli/script_reader.cpp:112`, `src/cli/shell.cpp:256`).
- **F9 [new]** A call used as a statement, `NAME(args)`, runs the function
  and discards the result. This applies only when NAME is a defined user
  function and the call is the whole line. Every other line keeps today's
  expression fallback (`src/cli/shell_api.cpp:492`).
- **F10 [new]** v1 has no command-side `NAME args` call (M2 item 3 leaves
  this to the spec). User function names therefore stay out of the command
  namespace, where a later built-in command could collide with them. The
  opt-in DEFCMD form in sec. 6 is the only command-side path.

## 4. Semantics (M1 item 2)

### 4.1 Calls and parameters

- **F11 [inherited: C1, s19]** Quoted from s19: "Arrays pass as reference
  values; element mutation affects the caller's shared array. Rebinding a
  local parameter (`$VALUES = {}`) changes only the local binding unless
  explicit by-reference binding is later added (out of scope; design
  consistently for all DotScript types)."
- **F12 [inherited: s11, s19, M2 item 1]** Binding a parameter has the same
  effect as assigning the argument's value to a new local: scalars are
  copied and an array shares its reference. Any future composite type binds
  the way assignment binds it. There is no by-reference binding of the
  variable itself in v1.
- **F13 [inherited: s5, s11]** A returned value keeps its kind. Returning an
  array returns the shared reference, not a copy and not the `{array:N}`
  display text.
- **F14 [new]** Arguments are evaluated once each, left to right, in the
  caller's frame, before the callee's frame exists.
- **F15 [new]** Arity is exact. Too few or too many arguments is
  `FUNC_PARAM_COUNT` and the body does not run. v1 has no default, optional
  or named arguments.
- **F16 [new]** A parameter is a local of the callee's frame, with the same
  visibility as a LOCAL.
- **F17 [inherited: R5, s10]** NULL follows R5: inside a function it behaves
  as it does elsewhere in DotScript, and this spec adds no three-valued
  logic. NIL stays distinct from an empty string and an empty array.

### 4.2 Scope and name resolution

- **F18 [inherited: D2]** A local exists only by explicit declaration: a
  parameter or a `LOCAL` statement. It is visible in the declaring frame and
  in every frame called from it, directly or indirectly. An inner
  declaration of the same name shadows the outer one until the inner frame
  ends.
- **F19 [new]** `LOCAL $x` creates `$x` in the current frame with the value
  NIL when that line runs. It may stand anywhere in a body. Declaring a name
  that the same frame already holds, including a parameter, is refused.
- **F20 [new]** Resolution order. This is a spec-decided item shown to the
  owner (sec. 11). The `$` sigil keeps variables and fields apart, as it
  does today (`src/cli/expr/rhs_eval.cpp:990-996`):
  1. `$name` searches the current frame, then each calling frame outward,
     then the global frame. It never names a field.
  2. A bare `name` never names a variable. It resolves exactly as today: a
     field of the current work area, then the existing literal rules
     (`src/cli/expr/rhs_eval.cpp:967-1026`).
  3. `name(` is a function: built-ins first, then the user registry.
  4. `&name` is the separate SET VAR macro store
     (`src/cli/shell_var_utils.cpp:70`). Frames do not scope it.
- **F21 [inherited: M1 item 2]** An assignment inside a frame updates the
  nearest binding of that name, searching outward. If there is none, it
  creates a global variable. This differs from the unused code in
  `src/xexpr/var_store.cpp:62`, which M2 must change (sec. 13.2).
- **F22 [new]** Reading an unbound `$name` behaves as it does today. This
  spec does not change that.
- **F23 [inherited: s26]** A database rollback does not undo changes to
  variables or arrays made inside a frame.

### 4.3 RETURN

- **F24 [inherited: M2 item 5]** `RETURN [expr]` evaluates `expr` in the
  current frame, ends that frame and resumes at the call site. It never ends
  the script or the process.
- **F25 [new]** `RETURN` with no expression, and reaching `ENDFUNC`, both
  return NIL. A caller that uses the result in an expression gets the
  existing behavior for NIL.
- **F26 [new]** `RETURN` inside an IF closes every IF level that the frame
  opened and leaves the caller's IF levels untouched.
- **F27 [new]** `RETURN` outside a frame is refused with
  `RETURN_OUTSIDE_FRAME`. It does not stop the script. One tracked script
  has such a line (sec. 13.3); today that line is an unknown command.

### 4.4 Definition lifetime

- **F28 [new]** A definition takes effect when its `ENDFUNC` line runs. A
  call before that point fails. Recursion and mutual recursion work once
  both definitions have run.
- **F29 [ruled: FQ6]** Ruled as recommended: definitions last for the session and are
  never written to disk, like DEFFN's. Defining the same name again replaces
  it, so a script can be run twice. A call already running finishes on the
  body it started with.
- **F30 [inherited: M2 item 2; widened]** A definition MUST NOT take the
  name of any built-in function. "Built-in" here is wider than today's
  `is_builtin_fn`: it covers the three static tables, host functions, and
  the names the evaluators answer themselves
  (`src/cli/expr/function_signature.cpp:292-301`). The refusal is
  `FUNC_REDEFINE_BUILTIN`.
- **F31 [new]** Work areas, the record pointer, open transactions and
  settings are shared with the caller. v1 does not save or restore them
  around a call.

## 5. Frame model (M1 item 3)

- **F32 [inherited: M2 item 1]** The runtime keeps one call stack per
  session. Each frame holds the function, its locals and parameters, its
  return value, the call site, and the IF depth at entry. Locals live in the
  existing scoped store (`include/xexpr/var_store.hpp:55`), whose outward
  lookup already matches D2.
- **F33 [inherited: D4]** The depth cap is the named constant
  `kDotScriptMaxCallDepth = 1000`, declared once. It counts active frames.
  The 1000th active frame is allowed and the 1001st is refused with
  `FUNC_DEPTH`.
- **F34 [inherited: C5, s27]** Depth is checked BEFORE the frame is
  allocated. A refusal leaves the stack as it was.
- **F35 [new]** If M2 implements calls by recursing on the C++ stack, it
  MUST show that 1000 frames fit on every supported platform, or move to an
  explicit stack. A crash before the cap does not meet D4. The cap itself is
  not lowered without the owner.
- **F36 [inherited: M1 item 3]** Capture uses the buffer-and-replay gesture:
  `FUNCTION` starts capture and `ENDFUNC` validates the signature and files
  the body instead of running it. The filed entry holds name, parameters,
  body lines, source file and line, and origin.
- **F37 [new]** Capture MUST work in both readers that capture bodies today,
  DOTSCRIPT (`src/cli/cmd_dotscript.cpp:647`) and the shell loop used by
  `--script` (`src/cli/shell.cpp:651`, `:702`). A reader with no capture
  gate (`src/cli/cmd_test.cpp:329`, `src/cli/init_script_runner.cpp:106`)
  MUST refuse the definition. Body lines MUST NOT run as ordinary commands
  because capture was missed.
- **F38 [new]** A definition still open at the end of its script is
  discarded with an error, and capture state is cleared. `ENDFUNC` with no
  open definition is an error.
- **F39 [inherited: M2 item 2, C6]** There is one user-function namespace,
  the registry behind `fn_custom`. M2 adds a typed entry to it, because the
  current entry passes only strings (`include/cli/expr/fn_custom.hpp:34`).
  Existing string entries keep working.
- **F40 [new]** The typed call path is the array-preserving evaluator
  (`src/cli/expr/rhs_eval.cpp:1166`). A call expression runs its body
  exactly once. An expression that contains a user call MUST NOT be retried
  on a second evaluator after a failure, as
  `src/cli/expr/rhs_eval.cpp:1110-1113` and
  `include/cli/expr/dotscript_predicate_bridge.hpp:97-101` do today.
- **F41 [new]** An IF condition that calls a user function is evaluated on
  that same path, whether or not it contains a `$name`.
- **F42 [new]** AND and OR evaluate both operands in this evaluator
  (`src/cli/expr/rhs_eval.cpp:616-634`). v1 keeps that. A recursive call
  MUST be guarded by an IF statement, and the guide must say so.
- **F43 [new]** Every exit from a frame, normal or by error, pops the frame
  and restores the IF stack to its depth at entry.

## 6. DEFFN and DEFCMD (M1 item 4, for M6)

This section is the proposal the program doc requires before M6 (E8). It was
**[open: FQ1]**; on 2026-12-29 the owner ruled FQ1 as recommended, so this
section is the ruled design.

Today `DEFCMD PINGCMD = DEFCMD_BODY_OK` prints its body and
`DEFFN GREETFN = hello` returns stored text. Running or evaluating those
legacy bodies would turn printed text into executed commands and break
DEF_FAMILY.

- **F44** The legacy forms, `<NAME> = <text>` and `<NAME> <text>`, keep
  today's behavior exactly: same output, same limits, same guards.
- **F45** Real bodies are opt-in through the D1 signature form:

```text
DEFFN <NAME>([$p1[, ...]]) = <expression>
DEFCMD <NAME>([$p1[, ...]]) = <command line>
```

  The parentheses directly after the name are what select the new form. No
  word placed after the name could do that safely, because the legacy parser
  accepts any text there as a body (`src/cli/cmd_deffn.cpp:124-134`). Today
  such a line would store a key containing parentheses, which no expression
  can call. The DEF lane already sketched this form
  (`docs/maintenance/RUNTIME_DEF_FAMILY_LANE_V1.md` sec. 4).
- **F46** An opt-in DEFFN is a function whose body is one `RETURN expr`. It
  uses the same registry, frames, binding, arity and depth rules as
  `FUNCTION`. Multi-line bodies are written with `FUNCTION`, per D3.
- **F47** An opt-in DEFCMD registers a command that runs its one command
  line in a frame. Arguments at the call are comma-separated expressions:
  `NAME expr1, expr2`. It keeps DEFCMD's two guards against existing
  commands (`src/cli/cmd_defcmd.cpp:153`, `:161`).
- **F48** `UNDEFFN` and `UNDEFCMD` remove opt-in entries of their own kind.
  `UNDEFFN` does not remove a `FUNCTION` definition.
- **F49** `DEFFN LIST` and `DEFCMD LIST` keep listing only what DEFFN and
  DEFCMD defined. `FUNCTION` definitions appear under `FUNCTION LIST`.
  DEF_FAMILY checks the exact counts in those lists
  (`src/cli/cmd_regression.cpp:4248`, `:4258`).
- **F50** A name held by one kind cannot be taken by another. Redefining
  within a kind follows that kind's rule.
- **F51** Both legacy proofs stay unchanged: the DEFCMD arm (PINGCMD,
  `src/cli/cmd_regression.cpp:4243-4252`) and the DEFFN arm (GREETFN,
  `:4253-4262`). The opt-in forms get new proof arms, and the usage
  contracts change in the same commit (M6).
- **F52 [ruled: FQ2]** `FUNCTION` is ordinary language and is not behind
  the dev-tools permission gate. Opt-in DEFFN and DEFCMD stay behind it
  until the owner rules on the student-audience conflict.

## 7. Error contract (M1 item 5)

- **F53 [inherited: C5, s29]** Each condition is a catalogued, localizable,
  SelfDoc-usable message id with templated text, in the existing catalog
  (`src/help/helpdata_messages.hpp`). There is no parallel vocabulary.
  Messages SHOULD name the defining file and line and the call site.

| Id | Source | Template |
| --- | --- | --- |
| `FUNC_DEPTH` | M1 item 5 | `Call to {name} exceeds the maximum call depth of {limit}.` |
| `FUNC_PARAM_COUNT` | M1 item 5 | `{name} takes {expected} argument(s) but got {actual}.` |
| `FUNC_UNDEFINED` | M1 item 5 | `No function named {name} is defined.` |
| `FUNC_REDEFINE_BUILTIN` | M1 item 5 | `{name} is a built-in function and cannot be redefined.` |
| `LOCAL_OUTSIDE_FRAME` | M1 item 5 | `LOCAL is allowed only inside a function.` |
| `FUNC_SYNTAX` | new | `Invalid function definition: {reason}.` |
| `FUNC_NAME_CONFLICT` | new | `{name} is already defined by {origin}.` |
| `FUNC_DEFINE_CONTEXT` | new | `A function cannot be defined {context}.` |
| `FUNC_CALL_CONTEXT` | new | `User function {name} cannot be called in {context}.` |
| `FUNC_BLOCK_IN_BODY` | new | `{command} is not yet allowed inside a function body.` Not raised since M4; the id stays in the catalog |
| `LOCAL_REDECLARED` | new | `Variable {name} is already declared in this function.` |
| `RETURN_OUTSIDE_FRAME` | new | `RETURN is allowed only inside a function.` |

- **F54 [inherited: D5]** Each of these is recorded through the existing
  error path at error severity, so STOP_ON_ERROR sees it. This covers only
  the new conditions. It does not widen recording for existing failures,
  which is E4b.
- **F55 [new]** When a `FUNC_*` error ends a call, the expression that made
  the call fails. It does not yield a substitute value; CALC's quiet `.F.`
  (`src/cli/cmd_calc.cpp:266-268`) MUST NOT hide it. With STOP_ON_ERROR OFF
  the script goes on at the next line, as it does after other errors.
- **F56 [ruled: FQ5]** Ruled as recommended: `FUNC_UNDEFINED` is raised where a user
  function is asked for by name (`FUNCTION INFO`). An unknown `name(` in an
  expression keeps today's message, which DEF_FAMILY checks
  (`src/cli/cmd_regression.cpp:4262`).

## 8. Diagnostics (M1 item 6)

On the s17 pattern. Read-only.

- **F57 [new]** `FUNCTION LIST` prints one row per user function, sorted by
  name: name, arity, body line count, origin (FUNCTION or DEFFN) and where
  it was defined (file:line).
- **F58 [new]** `FUNCTION INFO <name>` prints the same for one function,
  plus its signature and its current number of active frames.
- **F59 [inherited: s40]** The commands get usage contracts and catalog
  rows. Individual user functions are session state and are not written to
  SYSFUNC.

## 9. Interactions (M1 item 7)

| With | Rule | Tag |
| --- | --- | --- |
| SCAN, LOOP, WHILE, UNTIL bodies | A function MAY be called inside the body | inherited: M1 item 7 |
| Defining inside SCAN, LOOP, WHILE, UNTIL | Refused in v1 (`FUNC_DEFINE_CONTEXT`) | inherited: M1 item 7 |
| Defining inside IF or inside another function | Refused in v1. Definitions are top-level only | new |
| IF inside a body | Allowed, with its own IF levels (F26, F43) | new |
| SCAN, LOOP, WHILE, UNTIL inside a body | Allowed since M4, nested to any depth the body writes. Each loop must be closed in the body, and an IF opened in a loop must close in it; otherwise `FUNC_SYNTAX` at definition. The keywords are written in full | ruled: FQ7; M4 |
| RETURN inside a loop in a body | Ends the frame and every loop it opened. SCAN restores its cursor. No summary is printed for the loops left early | M4 (F24, F43) |
| WHILE, UNTIL record advance | Kept. Frames sit below that policy, also when nested | inherited: C4; kept in M4 |
| `DO <script>` | A function call does not use subscript depth. A `DO` inside a body is an ordinary subscript. Since M4 the one-subscript limit is lifted: at most `kDotScriptMaxScriptDepth` DOTSCRIPT runs are active at once (sec. 19) | inherited: M1 item 7; lifted in M4 |
| A subscript run from a body | Sees the caller's locals, per D2, and its assignments follow F21 | new |
| STOP_ON_ERROR | A recorded error inside a frame obeys the same threshold, checked after each body line. On a trip every frame unwinds and the entry point's own stop handling runs | inherited: M1 item 7, D5 |
| `--script` stop | Abandons the open transaction (`src/cli/shell.cpp:742`) | inherited: program doc |
| DOTSCRIPT stop | Keeps a transaction the caller opened; abandons one the script opened (`src/cli/cmd_dotscript.cpp:582`, `:681`) | inherited: program doc |
| Interactive prompt | STOP_ON_ERROR does not stop the prompt (`src/cli/cmd_stop_on_error.cpp:40`). A `FUNC_*` error ends only that call | new |
| QUIT, EXIT in a body | Keep their meaning | inherited: C3 |
| `?`, CALC, VAR, IF, RETURN, call statements | Calls allowed | new |
| Indexed assignment, `VAR a[i] = expr` and `$a[i] = expr` | Calls allowed in each index and in the value (sec. 20) | ruled: owner 2026-12-29 |
| FOR, WHILE and UNTIL conditions, SET FILTER, REPLACE | Refused in v1 (`FUNC_CALL_CONTEXT`) | ruled: FQ3 |
| SQLSEL, index keys, stored rules and triggers | Refused in v1 (`FUNC_CALL_CONTEXT`) | ruled: FQ3 |
| SQL mode | Call statements follow the existing SQL-mode refusal (`src/cli/shell_api.cpp:400`) | new |
| Opt-in DEFFN and DEFCMD (sec. 6, M6) | Selected when `(` follows `<NAME>` directly; legacy forms unchanged (F44-F45). Opt-in DEFFN uses the same frames, arity, depth and FQ3 rules as FUNCTION (F46); opt-in DEFCMD runs its one command line in a frame with comma-separated expression arguments (F47) | M6 (F44-F52) |

M4 decisions on the nesting guards (build plan M4 item 2), added in v0.6:

| Guard before M4 | Decision | Why |
| --- | --- | --- |
| `g_dotscript_depth >= 2` in DOTSCRIPT | Lifted. Replaced by `kDotScriptMaxScriptDepth`, checked before the script is opened | It existed only for want of depth accounting |
| "nested subscripts are not allowed" in the script stack | Lifted | The same limit a second time |
| "self-call/recursive script call is not allowed" | Kept | A script has no parameters or locals of its own. Recursion belongs to functions, and refusing cycles keeps a mistaken include from running to the cap |
| "SCAN: nested SCAN not allowed during ENDSCAN." | Lifted | Each running SCAN already owned its body, filter and saved cursor, and the order iterator collects its records first. The inner SCAN restores the outer record |
| "SCAN: already buffering lines." | Kept | Only one body is being captured at a time. A nested SCAN is captured inside the outer body |
| "ENDSCAN: already executing." and "SCAN: cannot buffer lines during ENDSCAN." | Kept for a stray ENDSCAN or capture line while a SCAN runs and no inner SCAN is open | They guard against re-entering a run, not against nesting |
| Unmatched SCAN or ENDSCAN in a SCAN body, unmatched ENDLOOP in a LOOP body | Kept: ignored as before | Only a complete nested block is new behavior |
| One shared buffer for LOOP; the replay executor had no capture | Lifted. Each running loop owns its body and state, and a complete block in a body runs as a block | The missing capture and the shared buffer caused the silent wrong result of review #1886 |
| Separate private buffers of WHILE and UNTIL | Kept. Each running loop takes its own copy of body and condition, and stepping is shared at the executor seam (`src/cli/block_run.cpp`) | I2 sec. 5c records the isolation as intent and asks that frame work unify at the executor seam |
| WHILE, UNTIL advance one record per pass | Kept | C4 |
| A buffer persists after ENDLOOP, ENDWHILE, ENDUNTIL | Kept. When a loop ends, its command's buffer is as it was when that loop began | Documented behavior of the three commands |
| Loops inside a function body refused | Lifted | FQ7 |

## 10. Non-goals (M1 item 8)

AIF-218 ships functions and frames. The error probe is AIF-219's (M5). The
rest is deferred:

| Deferred | Blocker or trigger |
| --- | --- |
| CASE multi-branch | `DO` is taken (C3), and bare `CASE` is also taken (`src/cli/shell_commands.cpp:637`). Needs its own mini-spec |
| break / continue | `EXIT` and `LOOP` are taken (C3), and so is `CONTINUE` (`src/cli/shell_commands.cpp:385`). Naming is an owner call |
| Counted FOR | Covered by `LOOP n`; revisit with FOR EACH |
| FOR EACH | s18: MAY be added later; syntax not normative |
| TRY/CATCH | D5: only if the M5 probe pattern proves insufficient |
| Code blocks `{\|` and function values | Reserved by C2 and s7; `callable` is anticipated by s5. A fresh lane |
| Maps | No map kind exists; s25 expects them later |
| Tuple bridges | s21; wants functions returning structured values first |
| Default, optional and named arguments; explicit by-reference | s19 puts by-reference out of scope; the rest waits for need |
| `PROCEDURE`/`ENDPROC`, modules, imports | Left free for later (sec. 11; E11) |
| Array functions | AIF-038 M1b-3 |

## Room for v2

Added in v0.2 from the owner's scope ruling of 2026-12-29 PT, "a but scope
in and allow room for all in v2". For 1.0, "build" covers E3, E7 and E8 of
this lane and E4a of AIF-219. E4b and the other engine items are planned v2,
and the 1.0 design must leave room for them so v2 needs no rework. The
reservations below are the ones that touch functions. The program doc's v2
room subsection lists every planned v2 item. Nothing here adds syntax or
changes a ruling.

| Later item | What the 1.0 functions design keeps open |
| --- | --- |
| `PROCEDURE`/`ENDPROC` twin | v1 has `FUNCTION` only (F4, accepted). `PROCEDURE` and `ENDPROC` stay unused and unregistered, and a call statement `NAME(args)` (F9) does not take a form a twin would need, so a twin can be added without changing `FUNCTION` |
| Loops in bodies (M4, inside 1.0) | Enabled in M4 (FQ7, ruled) with no change to the grammar. Before M4 the refusal was the temporary guard `FUNC_BLOCK_IN_BODY` |
| Later control flow: general loop, multi-way branch, early exit, FOR EACH (E9) | No break, continue, case or FOR EACH keyword is introduced, and EXIT, LOOP, DO, CASE and CONTINUE keep their meanings (F3). RETURN stays the way to leave a body early, so later loop forms can be added inside bodies |
| User calls in FOR/SQLSEL and other evaluators | Refused in v1 (FQ3, ruled) with `FUNC_CALL_CONTEXT`, a context check and not a grammar limit. The call syntax `name(args)` is the same everywhere, and the typed call path evaluates a call once (F40), so allowing these contexts later needs no new syntax |
| Wider error recording (E4b) | The new `FUNC_*` conditions are recorded through the existing error path (F54) and do not widen recording for existing failures. The ids live in the existing message catalog, and the error state a script reads is AIF-219's E4a probe, so recording more failures later changes no id or probe |
| Default, optional and named arguments | Arity is exact in v1 (F15). The signature is a parenthesized list on the `FUNCTION` line (D1), which can take optional or named forms later without a new definition form |
| Modules and imports (E11) | No import or module keyword is used. There is one user-function namespace (F39), and definitions last for the session (F29, ruled), so a later load-once rule can sit on top |
| Debugger hooks (E13) | Each frame keeps the function, locals, parameters, return value and call site (F32), and each definition keeps its source file and line (F36) |

## 11. Spec-decided items shown to the owner

The M1 exit gate asks that the owner has seen these two. On 2026-12-29,
about 2:01 PM PT, the owner accepted both, answering "a" (all recommended,
design choices OK).

1. **No PROCEDURE twin (F4).** One keyword covers both uses: a function that
   returns nothing is called as a statement (F9). A twin would add two
   keywords and a second call convention, and the classic `DO proc` call
   collides with C3. The cost is that a reader cannot tell from the header
   whether a result is meant. `PROCEDURE` and `ENDPROC` stay unused, so a
   twin can be added later. Accepted: FUNCTION only in v1, with room for the
   PROCEDURE twin reserved for v2 (see Room for v2).
2. **Resolution order (F20).** The build plan sketched "locals -> enclosing
   frames -> globals -> fields?". The first three hold for `$name`. Fields
   are not a fourth step, because the sigil already separates them. This
   keeps every existing script's meaning. DOTSCRIPT_PARITY and SCAN_PARITY
   cover `$name` in predicates, but neither tests a variable and a field of
   the same name, so sec. 14 adds that case.

## 12. Owner rulings (G6)

These were the owner questions under G6. On 2026-12-29, about 2:01 PM PT,
the owner answered "a", picking "All recommended (yes to 1-7, design
choices OK)". Each question is kept below with the ruling.

- **FQ1. Legacy DEF syntax and who builds M6.** Ruled as recommended: (a), opt-in `DEFFN`/`DEFCMD` `NAME($A) = ...` forms, legacy forms unchanged, and both legacy DEF_FAMILY proofs kept; AIF-218 builds M6 and AIF-155 records that. Options: (a) opt-in
  signature forms, legacy unchanged (sec. 6); (b) convert the legacy forms,
  which breaks DEF_FAMILY and needs a breaking-change ruling; (c) drop M6
  and point users to `FUNCTION`. Recommended: (a). The four DEF source files
  carry `lane: runtime-def-family`, and AIF-155 names the same formula body
  as its milestone (`docs/ai-friendly/AI_RUNTIME_DEF_FAMILY_STUDENT_FUNCTIONS_CHARTER_V1.md`
  sec. 4). Recommended: AIF-218 builds it at M6 and AIF-155 records that.
- **FQ2. Permission gate.** Ruled as recommended: `FUNCTION` is not behind the dev-tools gate; opt-in DEFFN and DEFCMD stay behind it until the owner rules on that conflict. DEFFN and DEFCMD call the dormant dev-tools gate
  (`src/cli/cmd_deffn.cpp:96`, `src/cli/cmd_defcmd.cpp:106`), an open
  conflict with the student audience (AIF-155 charter sec. 6). Recommended:
  `FUNCTION` is ordinary language and is not behind that gate; opt-in DEFFN
  and DEFCMD stay behind it until the owner rules on that conflict.
- **FQ3. Where a user function may be called.** Ruled as recommended: v1 allows user calls only in the statement contexts in sec. 9. The other evaluators pass
  strings, may evaluate more than once, and SQLSEL shares one of them
  (`src/cli/sqlsel_statement.cpp:3471`, `src/cli/expr/eval.cpp:310`).
  Recommended: v1 allows the statement contexts in sec. 9 only. Calls inside
  a SCAN or LOOP body still work, which is what F_T10 asks. FOR clauses can
  follow once side effects and call counts there are specified.
- **FQ4. F_T6 needs array mutation.** Ruled as recommended: (a), AIF-038 delivers indexed assignment before M3. No script command or function can
  change an array element today (sec. 13.2). Options: (a) AIF-038 delivers
  indexed assignment (s9) or AADD before M3; (b) M3 proves the rebinding
  half in a script and the sharing half in a unit test, and adds the script
  half later. Recommended: (a), limited to indexed assignment.
  Progress 2026-12-29: the owner ruled "a: build indexed assignment in 1.0 under AIF-038 as its own PR".
  AIF-038 built `VAR name[i] = expr` in source on
  `grok/aif-038-indexed-assignment` (s9 implementation note). F_T6 can use
  it once that branch and the functions code are together. Both are on the
  M3 branch since v0.5, and F_T6 is in the proof script (sec. 18).
- **FQ5. Reach of FUNC_UNDEFINED.** Ruled as recommended: `FUNC_UNDEFINED` only where a user function is asked for by name (F56). Recommended: F56. The alternative, using
  it for every unknown function, changes existing output and would record
  errors that are only printed today.
- **FQ6. Lifetime and redefinition.** Ruled as recommended: session lifetime, and defining the same name again replaces it (F29). Recommended: session lifetime with
  replacement (F29). The alternative is lifetime tied to the defining
  script, which is tidier but stops a subscript from supplying functions.
- **FQ7. Loops inside bodies before M4.** Ruled as recommended: refused in M2 and M3, enabled in M4. The loop executor has no capture
  gate and LOOP iterates its shared buffer in place (sec. 13.2).
  Recommended: refuse them in M2 and M3 and enable them in M4. The
  alternative moves that work into M2. Enabled in source at M4 (sec. 19).

## 13. M0 findings (re-measure and charter)

The build plan puts the M0 findings in this spec (M0 and M1 exit gates), so
there is no separate M0 document. Everything here is source-evidenced at
development `b5e3914b87a1b6ae0a0a3964ededb3b9d311f6ee`. The engine was not
built or run. M0 makes no runtime claim, and G4 leaves runs to the
maintainer.

### 13.1 The four required re-measurements

| M0 claim | Result | Source |
| --- | --- | --- |
| DEFFN registers through `fn_custom` and resolves in `?`, CALC and WHERE | Holds | `src/cli/cmd_deffn.cpp:151`; `?` and CALC reach `src/xexpr/expr_eval.cpp:55` and then `src/cli/expr/rhs_eval.cpp:959`; predicates reach `src/cli/expr/eval.cpp:310` and `src/cli/expr/value_eval.cpp:286` |
| Dispatch refuses at `g_dotscript_depth >= 2` | Holds | `src/cli/cmd_dotscript.cpp:533`; contract `nesting_limit` at `:76` |
| The block family buffers and replays through the named executor | Holds for SCAN, LOOP, WHILE, UNTIL | `src/cli/cmd_loop.cpp:312`, `:435`; `src/cli/cmd_while.cpp:255`; `src/cli/cmd_until.cpp:255`; `src/cli/cmd_scan.cpp:403`; wired at `src/cli/shell.cpp:543` |
| Typed last error and generation counter, no expression probe | Holds | `include/xbase_error_context.hpp:29`, `:34`, `:39-60`. No caller in `src/cli/expr/`, `src/xexpr/` or `src/ext/`, and no such name in SYSFUNC |

Secondary statements in I2 have aged. They are corrected in a dated addendum
appended to I2 in this same change, as M0 asks. The original text and the
rulings are untouched.

### 13.2 What else the source shows

| # | Finding | Source | Bearing |
| --- | --- | --- | --- |
| 1 | No command FUNCTION, ENDFUNC, PROCEDURE, ENDPROC, RETURN, LOCAL, PARAMETERS or CALL is registered | `src/cli/shell_commands.cpp`, `src/cli/shortcut_resolver.hpp`, SYSCMD | The keywords are free |
| 2 | RETURN is already a reserved variable name | `src/cli/dotscript_var_name.cpp:26` | F6 |
| 3 | DEFFN accepts 0-16 arguments and returns stored text. DEFCMD prints its body and trailing text | `src/cli/cmd_deffn.cpp:62`, `:151-155`; `src/cli/cmd_defcmd.cpp:173-183` | Sec. 6 |
| 4 | Both accept `<NAME> <text>` without `=` and do not validate the name | `src/cli/cmd_deffn.cpp:124-136`; `src/cli/cmd_defcmd.cpp:134-146` | F45 |
| 5 | Both call the dormant dev-tools gate | `src/cli/cmd_deffn.cpp:96`; `include/cli/ai_devtools_policy.hpp:46` | FQ2 |
| 6 | The custom seam is string in, string out, and a custom result is always a string | `include/cli/expr/fn_custom.hpp:34`; `src/cli/expr/rhs_eval.cpp:922`, `:960` | F39 |
| 7 | `is_builtin_fn` misses RECNO, EOF, ISNULL, COALESCE and others the evaluators answer | `src/cli/expr/fn_custom.cpp:114-134`; `src/cli/expr/function_signature.cpp:298` | F30 |
| 8 | Host functions share the seam and count as built-ins | `include/cli/expr/fn_custom.hpp:35`; `src/cli/agents.cpp:538` | F30 |
| 9 | An entry pointer is valid only until the entry is replaced or removed | `include/cli/expr/fn_custom.hpp:58` | F29: hold the body, not the pointer |
| 10 | `push_scope` and `pop_scope` exist and have no callers. Lookup runs outward | `src/xexpr/var_store.cpp:33-48` | F32 |
| 11 | `assign` creates an unknown name in the current frame, against M1 item 2 | `src/xexpr/var_store.cpp:62`; `include/xexpr/var_store.hpp:67` | F21: M2 changes it. No effect today, with one frame |
| 12 | `VAR $x = 1` is refused: the name check runs before the sigil is stripped | `src/cli/cmd_var.cpp:110`, `:145` | F5 |
| 13 | Stored values are NIL, logical, number, string or array. There is no date or NULL kind | `include/xexpr/array_value.hpp:49-54` | F17: same limits as VAR |
| 14 | No script-level array mutation. The only caller of the mutators builds literals | `src/cli/expr/rhs_eval.cpp:865`; `docs/maintenance/DOTSCRIPT_ARRAYS_LANE_V1.md:162` | FQ4 |
| 15 | A second nesting guard and a self-call refusal sit in the script stack | `src/cli/shell_api.cpp:334`, `:340` | M4 must handle both |
| 16 | Capture lives in the readers, in two different gates | `src/cli/shell_buffer_utils.cpp:23`; `src/cli/shell.cpp:403`, `:651` | F37 |
| 17 | The loop executor calls the dispatcher with no capture gate | `src/cli/shell.cpp:433-436` | FQ7 |
| 18 | LOOP clears its shared buffer on entry and iterates it in place. WHILE and UNTIL copy theirs | `src/cli/cmd_loop.cpp:333`, `:427`; `src/cli/cmd_while.cpp:242`; `src/cli/cmd_until.cpp:240` | FQ7 |
| 19 | Nested SCAN is refused | `src/cli/cmd_scan.cpp:536-537` | M4 |
| 20 | IF is a shared suppression stack, not a buffered body | `src/cli/shell_control_utils.hpp:25`; `src/cli/shell_api.cpp:397` | F26, F43 |
| 21 | All four loops stop at the failing line on STOP_ON_ERROR | `src/cli/cmd_loop.cpp:439`; `src/cli/cmd_while.cpp:264`; `src/cli/cmd_until.cpp:264`; `src/cli/cmd_scan.cpp:425` | Sec. 9 |
| 22 | A failed evaluation can be retried on another evaluator | `src/cli/expr/rhs_eval.cpp:1110-1113`; `include/cli/expr/dotscript_predicate_bridge.hpp:97-101` | F40 |
| 23 | AND and OR evaluate both sides | `src/cli/expr/rhs_eval.cpp:616-634` | F42 |
| 24 | FORMULA and VAR errors are printed and not recorded | `src/edu/edu_formula.cpp:200-207`; `src/cli/cmd_var.cpp:140` | F54, FQ5 |
| 25 | An arity mismatch on a custom function is a silent failure in two evaluators | `src/cli/expr/rhs_eval.cpp:563`; `src/cli/expr/value_eval.cpp:288` | F15 needs its own check |
| 26 | LOOP's cap is 10000 | `src/cli/cmd_loop.cpp:143` | D4 stays 1000 |

### 13.3 Grammar audit (M0 item 2)

- **`(` after a command token.** The dispatcher takes the whole
  whitespace-delimited first token and looks it up exactly
  (`src/cli/shell_api.cpp:423-428`, `src/cli/command_registry.cpp:148`).
  `FUNCTION NAME(...)` therefore reaches a registered FUNCTION with the
  signature as its argument text. Nothing rewrites that text on the way
  (`src/cli/shell_api_extras.cpp:75-111`). No conflict.
- **`(` attached to the first token.** `NAME(args)` as a whole line is not a
  command today. It goes to the expression fallback, which prints the value
  (`src/cli/shell_api.cpp:139`, `:492`). That fallback uses `eval_any`, not
  the typed path. F9 takes only lines naming a defined user function.
- **`$NAME` in an argument list.** The typed evaluator reads `$name` as one
  identifier and evaluates each argument as a full expression
  (`src/cli/expr/rhs_eval.cpp:282`, `:918-928`). The predicate bridge treats
  `$` after `(` or `,` as a variable, and `a $ b` stays the substring
  operator (`include/cli/expr/dotscript_predicate_bridge.hpp:56-60`,
  `src/cli/expr/lexer.cpp:166-170`). No conflict, provided calls run on the
  typed path (F40, F41).
- **Macros.** `&name` expands before dispatch (`src/cli/shell_api.cpp:416`).
  A signature is expanded like any other line.
- **Corpus.** Of 781 tracked `.dts` files at this SHA, one line begins with
  a proposed keyword: a bare `RETURN` at line 31 of
  `dottalkpp/data/scripts/MCC EXHAUSTIVE FULL X64 REGRESSION CANARIES.dts`,
  inside a failure branch. 15 lines, all in
  `dottalkpp/data/tests/date_shakedown.dts`, are bare built-in calls and are
  unaffected by F9. Four tracked lines define a DEFCMD or DEFFN, all in the
  legacy form.

### 13.4 Scope freeze (M0 item 3)

In scope for AIF-218: functions, frames, parameters, LOCAL, RETURN (M2, M3),
lifting the nesting limits (M4) and the DEF promotion (M6). The error probe
that M0 froze with them is AIF-219's. Out of scope: sec. 10.

### 13.5 Baseline proofs

Line numbers are in `src/cli/cmd_regression.cpp`. That table held 262 specs
at this SHA, 34 of them ungraded.

| Spec | Line | Suite | Validator | Why |
| --- | --- | --- | --- | --- |
| DOTSCRIPT_EXPR | 940 | default | RemainingDefaultV1 | I8 |
| DOTSCRIPT_PARITY | 948 | default | RemainingDefaultV1 | I8 |
| LEXING | 956 | default | RemainingDefaultV1 | I8 |
| ERRORSTOP | 970 | explicit | none: interim transcript check | I8 |
| SCAN_PARITY | 1002 | explicit | none: interim transcript check | I8 |
| DEF_FAMILY | 1008 | default | DefFamilyV1 | Legacy DEF proofs |
| DOTSCRIPT_OUT | 1755 | explicit | DotscriptOutV1 | Script runner (brief P10) |
| IF_SHARED_TEST | 2565 | explicit | IfSharedTestV1 | IF, WHILE, UNTIL conditions |
| IF_FIELD_COMPARE | 2574 | explicit | IfFieldCompareV1 | Field resolution |
| SCRIPT_LOOKUP | 2376 | explicit | ScriptLookupV1 | Subscripts (M4) |
| TXN_ABORT | 2817 | explicit | WorkspaceMarkersV1 | Transactions in scripts |
| COMMAND_REGISTRY | 2825 | explicit | CommandRegistryV1 | New commands; uses DEFCMD |
| AGENT_MERMAID | 1899 | explicit | AgentMermaidV1 | Host functions; uses DEFFN |

The first five are required by G3. The rest are proposed additions for this
lane. Ungraded is never green. The interim checks for ERRORSTOP and
SCAN_PARITY are in the program doc under "Baseline and proof rules".

No registered spec was found whose description covers the nesting limit or
nested SCAN. Two unregistered probes exist:
`dottalkpp/data/scripts/dotscript_control_flow_probe.dts` and
`dottalkpp/data/scripts/loop_while_until_buffer_probe.dts`. They have no
verdict.

### 13.6 Stale mechanics in the build plan

Recorded for whoever runs M3 and M4. The build plan is not edited here.

- G2's "array count" no longer applies: `kRegressionSpecs[]` is sized by the
  compiler (`src/cli/cmd_regression.cpp:524`).
- M4's `REGRESSION ALL` is retired and runs nothing (`:22900-22903`). Its
  replacement is `REGRESSION CURATED SUITE`.
- M5's 74 functions and M7's 34 regressions are old counts. SYSFUNC has 89
  rows and SYSCMD 262 at this SHA.

### 13.7 Runs for the maintainer

Not needed for the M0 exit gate. They give M2 a recorded baseline. On
Grimwood, from one stamped build of the SHA under test:

1. `.\datarun.ps1 -CommandLines 'REGRESSION RUN <SPEC>'` for each spec in
   sec. 13.5, one process each, output kept in a file. ERRORSTOP must have
   its own fresh process.
2. `.\datarun.ps1 -CommandLines 'REGRESSION CURATED SUITE'`.
3. `python src/tests/test_half_saved_transaction_cli.py <dottalkpp program>`.
4. `CMDHELP REGISTRY AS JSON`, to confirm the keyword check against the live
   registry.

## 14. Proof plan

F_T1 to F_T10 of M3 prove this spec and are promoted as DOTSCRIPT_FUNC (G2).
Proposed additions in the same spec:

| Case | Proves |
| --- | --- |
| F_T11 | A variable and a field of the same name stay apart (F20) |
| F_T12 | An undeclared assignment creates a global (F21) |
| F_T13 | RETURN inside nested IFs leaves the caller's IF intact (F26) |
| F_T14 | A call with a side effect runs once, also when the expression then fails (F40) |
| F_T15 | An array returned from a function can be subscripted (F13) |
| F_T16 | The same definition works under `--script` and DOTSCRIPT (F37) |
| F_T17 | Defining inside a loop body is refused (sec. 9) |

- A case that changes data or transaction state runs through both entry
  points and is graded against that entry point's expected effects, with
  the data read back in a new process. The model is
  `src/tests/test_half_saved_transaction_cli.py`.
- Counts and the collision set used by any gate are generated at the proof
  SHA.
- Evidence is a transcript with a build stamp (G1).

## 15. Example

```text
FUNCTION ADDTAX($AMT, $RATE)
    LOCAL $TAX
    VAR TAX = $AMT * $RATE
    RETURN $AMT + $TAX
ENDFUNC

FUNCTION FACT($N)
    IF $N <= 1
        RETURN 1
    ENDIF
    RETURN $N * FACT($N - 1)
ENDFUNC

? ADDTAX(100, 0.05)
? FACT(5)
FUNCTION LIST
```

Expected once built: 105, 120, then the two functions listed.

## 16. M1 exit gate

| Condition | State |
| --- | --- |
| Spec exists at the named path | Met by this file |
| ASCII-clean | Checked by `tools/staging/check_house_style.py` |
| Cites I1 sections at inherited rules | Met in the rule tags |
| Contains the M0 findings | Sec. 13 |
| Provenance section follows s3 | Sec. 2 |
| Owner has seen the two spec-decided items | Met: the owner accepted both on 2026-12-29 (sec. 11), and ruled FQ1-FQ7 as recommended (sec. 12) |

## 17. M2 progress

Added in v0.3. The source for build plan M2 (E3) is written on branch
`grok/aif-218-m2-core-frames`, from development `1a629fb27`. The M2 exit
gate is not met until the maintainer builds it on the primary toolchain and
runs the hand script there (G1, G4). No rule above is changed.

- **Where.** Frames: `include/cli/dotscript_frames.hpp`,
  `src/cli/dotscript_frames.cpp`. Capture and execution:
  `src/cli/dotscript_functions.cpp`. Commands: `src/cli/cmd_function.cpp`.
  Typed registry entries: `include/cli/expr/fn_custom.hpp`.
- **F21.** `assign` in `src/xexpr/var_store.cpp` now creates an unbound name
  in the global frame.
- **F35.** Calls run on an explicit stack. When a `?`, CALC, VAR, IF, RETURN
  or call statement in a body reaches a user call, the evaluator stops, the
  executor runs the callee, and the statement resumes with the result.
  Operands already evaluated are kept, so each runs once (F14, F40). A call
  made from a subscript that a body runs still nests on the C++ stack; the
  subscript limit bounds that until M4, which must revisit it.
- **F40.** An expression that holds a user call is evaluated only on the
  typed path. Syntax that only the fallback evaluator reads, such as a
  qualified field name, therefore fails there.
- **F55.** A RETURN whose expression fails ends the call without a value. An
  ordinary evaluation failure is passed to the caller and is not recorded,
  as for VAR (F54).
- **RETURN in a subscript** run from a body ends the frame that ran it, and
  the rest of that subscript is skipped. The spec did not cover this case;
  it is shown for review.
- **Sec. 9.** User calls are refused by default. Only the allowed statements
  open them. WHILE and UNTIL refuse a user call in their condition before
  the body runs.
- **Proof.** `dottalkpp/data/scripts/dotscript/functions_m2_hand_check.dts`
  is the hand script. `src/tests/test_dotscript_functions_cli.py` grades it
  and the refusals under `--script` and DOTSCRIPT, and
  `src/tests/test_dotscript_frames.cpp` checks the call stack. No regression
  spec is promoted (M3).
- **Not in M2.** E7 (M4), E8 (M6), E4a (M5) and every v2 item. Legacy DEFFN
  and DEFCMD are unchanged, except that DEFFN refuses a name a FUNCTION
  holds (F50).

## 18. M3 progress

Added in v0.4. The proof for build plan M3 is written on branch
`grok/aif-218-m3-prove-and-promote`, stacked on the M2 branch at `1bc1bdc051`.
The F_T6 condition of the M3 exit gate is met in source since v0.5. The gate
itself still waits for the maintainer's Windows run (G1, G4). No rule above
is changed and M3 adds no engine behavior.

- **Proof.** `dottalkpp/data/scripts/dotscript_functions_regression.dts` is
  promoted as spec `DOTSCRIPT_FUNC` in `kRegressionSpecs`, explicit run
  until soaked. The compiler sizes that table, so G2's count needs no edit
  (sec. 13.6). Its validator `DotscriptFuncV1` requires 40 markers, each
  once, in order and true, and 10 blocks that hold the expected messages.
- **Cases.** F_T1 to F_T15 and F_T17. F_T16 is the same script
  run under `--script` and DOTSCRIPT by
  `src/tests/test_dotscript_functions_cli.py`. No case changes data through
  a function or opens a transaction; the one table is a throwaway fixture
  that the cases only read.
- **F_T6.** Added in v0.5 by owner ruling 2026-12-29 ("add F_T6 to #1189
  now and say so"). The AIF-038 branch `grok/aif-038-indexed-assignment`
  (PR #1190, `4e17fe3073`) is merged into the M3 branch for it. Five markers
  show that an element written through a parameter is seen by the callee and
  by the caller, also two calls down, and that rebinding the parameter does
  not rebind the caller (C1, F11). The CLI test adds one case of the bare
  `$a[i] = expr` form inside a frame. A user function called inside the
  index or value of an indexed assignment is still refused
  (`FUNC_CALL_CONTEXT`) in both forms at M3. Allowed since v0.7 (sec. 20).
- **F_T12.** No command releases a variable, so only the first run in a
  session proves that the global was created.
- **Not in M3.** E7 (M4), E8 (M6), E4a (M5) and every v2 item. ERRORSTOP and
  SCAN_PARITY keep their interim checks (E1), and DEF_FAMILY is unchanged.

## 19. M4 progress

Added in v0.6. The source for build plan M4 (E7) is written on branch
`grok/aif-218-m4-lift-nesting`, stacked on the M3 branch at `665a85309f`.
The exit gate waits for the maintainer's Windows run (G1, G4). The decisions
are in sec. 9.

- **Script depth.** `kDotScriptMaxScriptDepth` is declared once, beside
  `kDotScriptMaxCallDepth` in `include/cli/dotscript_frames.hpp`. It counts
  active DOTSCRIPT runs, the outermost included, as the old counter did. A
  file given to `--script` is not counted. Function frames are counted
  apart, so calls use no script depth. The refusal keeps the words
  "DOTSCRIPT: nesting limit reached", which LabTalk matches. The
  `nesting_limit:` contract line changed in the same commit.
- **The value 16 (G6).** Open for the owner when M4 was written; the owner
  confirmed 16 as final on 2026-12-31. The build plan asks for the same
  named-constant discipline and gives no number. Subscripts still nest on the
  C++ stack, and so does a call made from a subscript that a body runs. On a
  Linux build without optimization, 16 levels that each passed through a loop
  and two calls fit in a 512 KB stack and overflowed a 384 KB one. Windows
  was not measured.
- **F35 and loops.** A loop in a function body is stepped by the executor on
  its explicit stack, so recursion through a loop reaches frame 1000. The
  same stepping code (`src/cli/block_run.cpp`) runs loops outside functions.
  Each command keeps its own policy.
- **What counts as a nested block.** An opener and its closer of the same
  kind in one body. Both readers now count openers of the same kind while
  capturing. A nested block in a false IF branch is skipped. If the opener of
  a complete nested block refuses, as SCAN does with no table, its body is
  not run.
- **Details chosen in M4, shown for review.** In a body, loops must balance
  and use the full keywords, and an IF may not cross a loop boundary. An
  error inside a loop in a body names the loop's closing line. On
  STOP_ON_ERROR each open loop reports where it stopped.
- **Compatibility.** None of the tracked `.dts` files holds a nested loop
  block. A scan of the `DO` lines found five tracked scripts that lead to a chain
  three scripts deep (`docs/system_messages.dts`, two message-catalog scripts
  and two files in `dottalkpp/data/tests`). None is a registered spec. Run
  with `--script` the top file was never counted; run through DOTSCRIPT the
  third level was refused and now runs.
- **Doctrine.** No registered spec stated the old limits. The DOTSCRIPT_FUNC
  text now points to DOTSCRIPT_NEST for loops in bodies.
- **Proof.** `dottalkpp/data/scripts/dotscript_nesting_regression.dts` with
  helpers in `scripts/dotscript_nesting/`, promoted as `DOTSCRIPT_NEST`
  (explicit run, 24 markers, 3 message blocks). N_T2 is the 2 x 3 nested LOOP
  of review #1886. `src/tests/test_dotscript_functions_cli.py` runs it both
  ways and adds the depth cap and STOP_ON_ERROR.
- **Left for M7.** Generated manuals, HELP tables and the feature crosswalk
  still describe one-level nesting. Dated reports and other lanes' records
  are not edited.
- **Not in M4.** E8 (M6), E4a (M5), E15 and every v2 item.

## 20. User calls in indexed assignment

Added in v0.7. Asked whether user-function calls inside indexed assignment
should be allowed, the owner answered "allow" on 2026-12-29, about 4:35 PM
PT. This adds one statement context to those FQ3 allowed. The other FQ3
refusals stand.

- Calls work in the value and in each index, in `VAR a[i] = expr` and in
  `$a[i] = expr`. The s9 implementation note gives the order and its effects.
- F35 and F40 hold. Inside a frame the statement is resumed like the others,
  and the resume journal also keeps the target, the finished indexes and the
  resolved element, so nothing before the pending call is evaluated again.
- Proof: `dottalkpp/data/scripts/dotscript_array_calls_regression.dts`,
  promoted as `DOTSCRIPT_ARRAY_CALLS` (explicit run, 16 markers, 4 message
  blocks). The functions CLI test runs it under both entry points.

## 21. M6 -- DEFFN and DEFCMD promotion (built in source)

Built on the M4 branch per sec. 6 (F44-F52) and build plan M6:

- **Opt-in detection (F45).** `is_optin_def_syntax` in `src/cli/dotscript_functions.cpp` selects the opt-in form only when `(` appears directly after `<NAME>` with no whitespace. Legacy `<NAME> = <text>` and `<NAME> <text>` (including `<NAME> (text)` with a space before `(`) stay on the legacy paths unchanged (F44).
- **Opt-in DEFFN (F46, F48-F50, F52).** `DEFFN <NAME>([$p1[, ...]]) = <expression>` defines a `FunctionDef` with `FunctionOrigin::DefFn` and a one-line body `RETURN <expression>`, registered in `fn_custom` as a typed `UserFnEntry` with `origin = "DEFFN"`. It shares frames, parameter binding (arrays by reference, C1), arity (`FUNC_PARAM_COUNT`), depth (`FUNC_DEPTH`, 1000), FQ3 context refusals and `STOP_ON_ERROR` handling with `FUNCTION`. `DEFFN LIST` lists legacy and opt-in DEFFN entries only; `FUNCTION LIST` and `FUNCTION INFO` include opt-in DEFFN with `origin=DEFFN`. `UNDEFFN` removes legacy and opt-in DEFFN entries and refuses to remove `FUNCTION` definitions. Builtin and `FUNCTION` name conflicts are refused (`FUNC_REDEFINE_BUILTIN`, `FUNC_NAME_CONFLICT`); redefining within `DEFFN` (including legacy <-> opt-in) is allowed.
- **Opt-in DEFCMD (F47-F50, F52).** `DEFCMD <NAME>([$p1[, ...]]) = <command line>` registers a session scratch command in `CommandRegistry` (preserving both built-in and non-scratch guards) backed by a `FunctionDef` with `FunctionOrigin::DefCmd`. Invoking `NAME expr1, expr2` splits top-level comma-separated expressions, checks arity and depth before evaluating arguments or allocating a frame, evaluates arguments via `eval_rhs_avalue` (arrays by reference, C1), and runs the body line in a `CallStack` frame (D2 local visibility). `DEFCMD LIST` prints legacy entries as `NAME = body` and opt-in entries as `NAME($P1, ...) = command`; `UNDEFCMD` removes both.
- **Usage contracts and proof (F51).** `@dottalk.usage v1` headers and `USAGE` text in `src/cli/cmd_deffn.cpp` and `src/cli/cmd_defcmd.cpp` updated in the same slice. Proof: `dottalkpp/data/scripts/def_promo_regression.dts`, promoted as `DEFPROMO` (explicit-run, 19 markers and 12 message/list blocks). Legacy `DEF_FAMILY` stays unchanged.

## Change log

| Date | Version | Change |
| --- | --- | --- |
| 2026-12-29 | v0.1 | First draft by member.ai.grok.xai: M0 findings at b5e3914b87 and the M1 spec. Review-needed. |
| 2026-12-29 | v0.2 | Owner scope ruling, "a but scope in and allow room for all in v2": E3, E7 and E8 approved for build after M1; added Room for v2. Owner answered "a" on FQ1-FQ7 (all recommended) and accepted both spec-decided items; sec. 12 is now Owner rulings. Status: owner-approved pending peer review. |
| 2026-12-29 | v0.3 | M2 core frames built in source, waiting for the maintainer's run. Added sec. 17. No rule changed. |
| 2026-12-29 | v0.4 | M3 proof script promoted as DOTSCRIPT_FUNC, waiting for the maintainer's run; F_T6 blocked on AIF-038. Added sec. 18. No rule changed. |
| 2026-12-29 | v0.5 | F_T6 added to DOTSCRIPT_FUNC (40 markers) after AIF-038 indexed assignment was merged into the M3 branch; sec. 18 updated. The F5 note on the bare indexed form comes from AIF-038 (owner ruling 2026-12-29). No function rule changed. |
| 2026-12-29 | v0.6 | M4 built in source, waiting for the maintainer's run. Sec. 9 records each guard lifted or kept; loops in bodies enabled (FQ7); added sec. 19. |
| 2026-12-29 | v0.7 | Owner ruling 2026-12-29: user calls allowed in indexed assignment. Added a sec. 9 row and sec. 20. |
| 2026-12-29 | v0.8 | M6 built in source: opt-in DEFFN/DEFCMD promotion (F44-F52), usage contracts updated, DEFPROMO proof promoted. Added sec. 9 row and sec. 21. |
