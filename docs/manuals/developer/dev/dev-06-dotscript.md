# DEV-06 DotScript

```yaml
page_id: DEV-06
title: DotScript
status: DRAFT
last_verified: 2026-12-30
```

Rewritten for DotScript 1.0 milestone M7 (documentation), lanes AIF-218
(functions and procedures) and AIF-219 (error handling), under the AIF-109
build plan `docs/maintenance/DOTSCRIPT_BUILD_PLAN_V1.md` sec. 4, M7. Every
behavior below is read from the merged source on `development` and from the
regression scripts named beside it. Nothing here was run on Windows for this
chapter; the proofs are the registered regressions.

## Identity

DotScript is the canonical automation path for DotTalk++ command sequences.
`DO`, `RUN` and `DOTSCRIPT` are entries into DotScript execution. A script runs one logical line at a
time through the shell command executor.

## Programs (.prg) and scripts (.dts) (AIF-220)

Owner ruling 2026-12-30, updated 8:36 PM PT: a program uses the extension
`.prg`, like FoxPro; `.dts` remains the script extension. `DO` and `RUN` stay
shortcuts for `DOTSCRIPT` (`{ "DO", "DOTSCRIPT" }` and `{ "RUN", "DOTSCRIPT" }`).
The runner learns which word was typed from a scoped typed-verb record filled
before shortcut expansion. `DO` and `RUN` prefer `.prg`. `DOTSCRIPT` stays
`.dts` only. OS commands stay on `!` (`BANG`). They share `TRACE`, `WHICH`,
`OUT`/`OUTPUT` and `@file`. A `.prg` file runs as DotScript. This is not a
FoxPro interpreter.

A bare name searches, in order, the calling script's folder (inside a script),
`SET PATH SCRIPTS`, the default `DATA/scripts`, then any configured per-user
script folders. It never searches the working directory or `tests/`.

| Command | Result |
| --- | --- |
| `DO name` | At each place, tries `name.prg`, then `name.dts`. The first place with either file wins. |
| `DO name`, when it falls back to `.dts` | Prints `DO_FALLBACK_TO_DTS`, then runs the `.dts`. |
| `DO name.prg`, `DO name.dts` | Runs exactly that file. An explicit `.dts` prints no fallback notice. |
| `DOTSCRIPT name` | Tries only `name.dts`. |
| `DOTSCRIPT name.prg` | Refused with `DOTSCRIPT_PRG_REFUSED`, which points to `DO`. |
| `RUN name`, `RUN name.prg`, `RUN WHICH name` | Same lookup as `DO`. `RUN WHICH` shows the `.prg` then `.dts` rungs. |
| `DO WHICH name`, `DOTSCRIPT WHICH name` | Shows that command's search and the file it would run. Executes nothing. |

A `.prg` whose first line is `DOT <version>`, for example `DOT 1.0`, is a program
in Dot, the language that comes after DotScript. `DO`, `RUN`, `TEST` and
`--script` never run it as DotScript, and a `.dts` of the same name does not run
in its place. The line must be the very first one and may carry a `&&` comment.
Every other `.prg` runs as DotScript.

Only a build of the DEVELOPMENT product includes Dot: the language, queries,
temporary workspaces, `DO`, classes, also over a workspace and over a table, trees
(`WALK`) and transactions. There the whole file is checked and then run. An error prints as `DOT: <file>:<line>: error <id>:
<message>` and sets the error state, so `STOP_ON_ERROR` in a calling script sees
it. Every other build refuses the file with `DOT_NOT_AVAILABLE` and runs nothing
in it. The code is in `src/dot`, the rules are in
`docs/maintenance/lanes/dot_language/DOT_LANGUAGE_REFERENCE_V1.md`. Proof: ctest
`dottalkpp_dot_first_line_cli_test` and `dottalkpp_dot_programs_cli_test`. To learn
the language, read [Learn Dot](../../user/dot.md); to look something up, the
[Dot quick reference](../../user/dot-quick-reference.md).

`DO pay WITH 2026, $dept` hands values to a Dot program, which names them on its
second line: `PARAMETERS year, dept`. `WITH` outside quotes ends the file name, so
a file with that word in its name needs quotes. Numbers, text, logicals, NIL and
arrays cross, and an array is copied. A DotScript file has no way to receive
values and is refused with `DOT_CROSSING`. A Dot program starts a script with
`DO` too, and can catch an error that the script records.

The fallback notice (PR #1238) is one informational line and does not change
`ERROR_STATUS`. In English it reads:

`DO: no <name>.prg; running <path> (use DOTSCRIPT for .dts scripts)`

`RUN` prints the same notice beginning with `RUN`. The notice applies to any
name given without an extension, including a qualified or absolute path.
`DOTSCRIPT` refuses an explicit `.prg` under `WHICH` and `TRACE` as well.

Since PR #1342, Dot's own `DO` uses the same lookup and prints the same notice
when it falls back to `.dts`.

For both `DO` and `RUN`, the word `WITH` outside single or double quotes ends the
file name. The word is matched without regard to case.

When other files with the same name exist, the shadowed files are reported.
`RUN` remains a shortcut for `DOTSCRIPT`, and uses the DO lookup.

Proof: `REGRESSION RUN DO_PRG_LOOKUP` (explicit-run) and ctest
`dottalkpp_do_prg_lookup_cli_test`.

## Important setup scripts

```text
do x32
do x64
do cmdhelp
do metadata
mcc / . mcc
```

Observed correction: `do meta` failed; `do metadata` worked.

## Practical rule

Scripts prepare state. Transcripts prove what happened. HELP/META stores record mined evidence. Manuals explain the verified result.

## Functions and procedures (AIF-218)

Normative spec: `docs/maintenance/DOTSCRIPT_FUNCTIONS_SPEC_V1.md` (rule
numbers F1-F56 below are its rules). Proof: `REGRESSION RUN DOTSCRIPT_FUNC`
(`dottalkpp/data/scripts/dotscript_functions_regression.dts`).

### Grammar

```text
FUNCTION <name>([$p1[, $p2 ...]])
    <body lines>
ENDFUNC

LOCAL $name[, $name ...]
RETURN [<expression>]

FUNCTION LIST
FUNCTION INFO <name>
FUNCTION USAGE
```

```text
FUNCTION ADDTAX($AMT, $RATE)
    LOCAL $TAX
    VAR TAX = $AMT * $RATE
    RETURN $AMT + $TAX
ENDFUNC

? ADDTAX(100, 0.05)        && 105
ADDTAX(100, 0.05)          && a call statement; the result is discarded
```

- Parameters are written only on the `FUNCTION` line, each with the `$`
  sigil. A function with no parameters is `FUNCTION NAME()` (D1, F2).
- `ENDFUNC` is required. The next definition does not close the previous
  one (spec sec. 2.1).
- Keywords and names are case-insensitive, and keywords are spelled in full
  (F1). A definition is recognized only when `(` follows the name (F7).
- A call gives exactly the declared number of arguments. Too few or too many
  is `FUNC_PARAM_COUNT`, and the body does not run (F15).
- A definition takes effect when its `ENDFUNC` runs. Definitions last for the
  session and are never written to disk; defining the same name again
  replaces it (F28, F29).
- A built-in function cannot be redefined (`FUNC_REDEFINE_BUILTIN`, F30).
- A definition is top-level only. Defining inside IF, a loop, or another
  function is refused (`FUNC_DEFINE_CONTEXT`, spec sec. 9).
- Calls work in `?`, CALC, VAR, IF, RETURN, as a statement `NAME(args)`, and
  in the index and value of `VAR a[i] = expr` and `$a[i] = expr`. They are
  refused in FOR, WHILE and UNTIL conditions, SET FILTER, REPLACE, SQLSEL,
  index keys, stored rules and triggers (`FUNC_CALL_CONTEXT`, spec sec. 9).
- There is no command-side `NAME args` call for a function (F10). The opt-in
  DEFCMD form below is the command-side path.

Where DotScript departs from classic xBase on purpose (spec sec. 2.1, the
go-for-gold note): parameters sit on the signature instead of a PARAMETERS
line (D1); `LOCAL` is visible to callees, like xBase PRIVATE (D2); `ENDFUNC`
is required; and the argument count is exact.

### Scope

- A local exists only by declaration: a parameter or a `LOCAL` statement.
  `LOCAL $x` creates `$x` with the value NIL when that line runs (F19).
- Scope is Pascal-style: a local is visible in the declaring function and in
  every function it calls, directly or indirectly. An inner declaration of
  the same name shadows the outer one until the inner call ends (D2, F18).
- `$name` searches the current frame, then each calling frame outward, then
  the global frame. It never names a field. A bare `name` never names a
  variable; it is a field or a literal, as before (F20).
- An assignment inside a function updates the nearest binding of that name,
  searching outward. If there is none, it creates a global (F21).
- Arguments are evaluated once each, left to right, in the caller's frame
  (F14). Scalars are copied; an array is passed by reference, so an element
  written through a parameter is seen by the caller, while rebinding the
  parameter changes only the local binding (C1, F11, F12). Proof of the
  array case: F_T6 in DOTSCRIPT_FUNC.
- `RETURN [expr]` ends the current function and resumes at the call site. It
  never ends the script. `RETURN` with no expression, and reaching `ENDFUNC`,
  return NIL (F24, F25). `RETURN` outside a function is refused
  (`RETURN_OUTSIDE_FRAME`, F27).
- Work areas, the record pointer, open transactions and settings are shared
  with the caller (F31).

### Recursion and limits

```text
FUNCTION FACT($N)
    IF $N <= 1
        RETURN 1
    ENDIF
    RETURN $N * FACT($N - 1)
ENDFUNC

? FACT(5)                  && 120
```

- AND and OR evaluate both sides, so a recursive call must be guarded by an
  `IF` statement (F42).
- At most `kDotScriptMaxCallDepth` calls may be active at once. The 1000th
  active frame is allowed and the 1001st is refused with `FUNC_DEPTH`
  (D4, F33). The depth is checked before the frame is allocated (F34).
- Loops (SCAN, LOOP, WHILE, UNTIL) may be used inside a function body and
  may nest, since M4. Each loop must be closed in the body, and block
  keywords are written in full. `RETURN` inside a loop ends the function and
  every loop it opened (spec sec. 9).

| Build vector (`config/build_vectors.cmake`) | Default | Counts | Refusal |
| --- | --- | --- | --- |
| `DOTTALK_DOTSCRIPT_MAX_CALL_DEPTH` | 1000 | active function frames, including opt-in DEFFN | `FUNC_DEPTH` |
| `DOTTALK_DOTSCRIPT_MAX_SCRIPT_DEPTH` | 16 | active DOTSCRIPT runs, the outermost included; function calls use none of it | `DOTSCRIPT: nesting limit reached (max 16 active scripts).` |
| `DOTTALK_DOTSCRIPT_MAX_DEFCMD_DEPTH` | 64 | active opt-in DEFCMD runs, direct or through a function | `FUNC_DEPTH` |
| `DOTTALK_DOT_MAX_TREE_DEPTH` | 1000 | levels below the start of a `WALK` in a Dot program | `TREE_DEPTH` |

The DotScript constants are declared in `include/cli/dotscript_frames.hpp`. `BUILDVECTORS`
reports all of them (`include/cli/build_vectors_report.hpp`). Before M4,
scripts could nest only a main script plus one subscript; M4 lifted that to
the script-depth cap, and a script that is already running still cannot call
itself (`src/cli/cmd_dotscript.cpp`). Proof: `REGRESSION RUN DOTSCRIPT_NEST`.
The owner confirmed the script-depth default of 16 as final on
2026-12-31 (functions spec sec. 19).

### DEFFN and DEFCMD (M6)

Source: `src/cli/cmd_deffn.cpp`, `src/cli/cmd_defcmd.cpp`,
`src/cli/dotscript_functions.cpp`. Proof: `REGRESSION RUN DEFPROMO`
(`dottalkpp/data/scripts/def_promo_regression.dts`). DEFFN and DEFCMD are
registered only when the EXTERNAL component is built
(`src/cli/shell_commands.cpp`).

```text
DEFFN DOUBLE($N) = $N * 2
? DOUBLE(21)               && 42

DEFCMD SAY($MSG) = ? $MSG
SAY "hello"                && hello
```

- The opt-in form is selected only when `(` follows the name directly (F45).
- Opt-in `DEFFN <NAME>([$p1[, ...]]) = <expression>` is a one-expression
  function that runs as `RETURN <expression>`, with the same frames,
  parameter binding, arity and depth rules as `FUNCTION` (F46).
- Opt-in `DEFCMD <NAME>([$p1[, ...]]) = <command line>` registers a session
  command. It is called as `NAME expr1, expr2`, with comma-separated
  expressions (F47).
- The legacy forms `<NAME> = <text>` and `<NAME> <text>` are unchanged: a
  legacy DEFFN returns its stored text, and a legacy DEFCMD prints its stored
  body and any trailing arguments (F44).
- An opt-in DEFCMD body is one command line, so a body that opens SCAN, LOOP,
  WHILE or UNTIL is refused at definition, with the same messages a FUNCTION
  body gives (review #2218).
- No DEFCMD form may take the name of a built-in shortcut, because the
  dispatcher expands shortcuts first (`src/cli/cmd_defcmd.cpp`, guard 3).
  Since AIF-222 the legacy forms `<NAME> = <text>` and `<NAME> <text>`
  make the same check as the opt-in form and print the same refusal.
- Nested opt-in DEFCMD runs stop at `DOTTALK_DOTSCRIPT_MAX_DEFCMD_DEPTH`
  (default 64) with `FUNC_DEPTH`.
- `UNDEFFN` removes legacy and opt-in DEFFN entries and never removes a
  `FUNCTION` definition. `UNDEFCMD` removes both DEFCMD kinds (F48).
- The `LP` shortcut for `LOOP` was removed in PR #1216. `LP` is now an
  unknown command unless a DEFCMD defines it.

## Error handling (AIF-219)

### The error probe (M5)

Source: `src/cli/expr/fn_error.cpp`, catalog text in
`src/cli/expr/function_catalog.cpp`. Proof: `REGRESSION RUN DOTSCRIPT_ERRPROBE`
(`dottalkpp/data/scripts/dotscript_errprobe_regression.dts`).

- `ERROR_STATE()` returns `"OK"`, `"WARNING"` or `"ERROR"`.
  `ERROR_STATE(<part>)` takes `SEVERITY`, `OK` (`.T.` or `.F.`), `CODE` or
  `HRESULT`, `FACILITY`, `NUMBER`, or `MESSAGE`. An unknown part returns an
  empty string and changes nothing.
- `ERROR_GEN()` returns a counter that rises by 1 each time a canonical error
  is recorded. `ERROR_CLEAR` resets `ERROR_STATE()` to `OK` but does not reset
  `ERROR_GEN()`.
- Only failures recorded through the canonical error path appear. E4a does
  not widen which failures are recorded. Since 2026-12-30 a LOCK that is not
  granted and a USE that opens nothing are recorded as errors, and a USE of a
  table that is open in another area as a warning.

The documented pattern, the scripted poor-man's TRY (build plan M5 item 2).
It needs STOP_ON_ERROR OFF, the default; otherwise the script stops before the
IF:

```text
ERROR_CLEAR
VAR g = ERROR_GEN()
STOP_ON_ERROR __BOGUS_SEVERITY__      && the operation that may fail
IF ERROR_GEN() > $g
    && handle the recorded error
ENDIF
```

TRY/CATCH stays deferred (D5).

### STOP_ON_ERROR and unclosed blocks (E15)

- `STOP_ON_ERROR OFF | WARNING | ERROR` sets the threshold at which a running
  script stops. OFF is the default. It stops scripts run with `--script` and
  DOTSCRIPT, never the prompt (`src/cli/cmd_stop_on_error.cpp`).
- Since E15, a script that reaches its end with an IF, SCAN, LOOP, WHILE or
  UNTIL block still open is reported. With STOP_ON_ERROR OFF it is a warning
  (`SCRIPT_UNCLOSED_BLOCK_WARNING`) and the script behaves as before. With
  STOP_ON_ERROR at WARNING or ERROR it is an error
  (`SCRIPT_UNCLOSED_BLOCK_ERROR`) and the script stops. The warning records no
  error state. Spec: `docs/maintenance/DOTSCRIPT_ERROR_HANDLING_SPEC_V1.md`
  sec. 2. Proof: `REGRESSION RUN DOTSCRIPT_UNCLOSED_BLOCKS`.

## Curated regression suite

Since 2026-12-30, `REGRESSION CURATED SUITE` runs six DotScript 1.0 specs
after `DEF_FAMILY` and before `SQLMODE_SMOKE`:
`DOTSCRIPT_ARRAY_ASSIGN`, `DOTSCRIPT_FUNC`, `DOTSCRIPT_NEST`,
`DOTSCRIPT_ARRAY_CALLS`, `DEFPROMO` and `DOTSCRIPT_UNCLOSED_BLOCKS` (`src/cli/cmd_regression.cpp`).
The curated suite runs 45 entries: 43 registered specs plus the `FIXTUREDET` and `GRPMINT` arms.
`DOTSCRIPT_ERRPROBE` remains explicit-run (`REGRESSION RUN DOTSCRIPT_ERRPROBE`), because its Phase 2
deliberately leaves `STOP_ON_ERROR` on.

FUNCTION definitions remain registered for the rest of the session (F29);
there is no command that removes a FUNCTION, and `UNDEFFN` does not remove one.
The promoted specs use distinct `DSF_`, `DSN_`, `DSC_` and `DP_` prefixes for them.
`DEFPROMO` checks its listing blocks for its own entries, and `DEF_FAMILY`, the
only other curated spec that grades a definition listing, lists DEFFN and DEFCMD
definitions rather than FUNCTION definitions. The graders compare English text:
REGRESSION runs every spec in English and restores the console's message language
afterwards (`RunLanguageGuard` in `src/cli/cmd_regression.cpp`).

## Message ids

The function messages are catalogued and localizable in
`src/help/helpdata_messages.cpp`: `FUNC_DEPTH`, `FUNC_PARAM_COUNT`,
`FUNC_UNDEFINED`, `FUNC_REDEFINE_BUILTIN`, `LOCAL_OUTSIDE_FRAME`,
`FUNC_SYNTAX`, `FUNC_NAME_CONFLICT`, `FUNC_DEFINE_CONTEXT`,
`FUNC_CALL_CONTEXT`, `FUNC_BLOCK_IN_BODY` (no longer raised since M4),
`LOCAL_REDECLARED`, `RETURN_OUTSIDE_FRAME`, and the `FUNC_LIST_*`,
`FUNC_INFO_SIGNATURE` and `FUNC_USAGE` texts. The unclosed-block messages are
`SCRIPT_UNCLOSED_BLOCK_WARNING` and `SCRIPT_UNCLOSED_BLOCK_ERROR`. Each has an
en-US text in the same file.

The DO/DOTSCRIPT lookup messages are `DO_FALLBACK_TO_DTS` and
`DOTSCRIPT_PRG_REFUSED`, with en-US, it, es, fr, de, pt-BR and nl texts.
`DOT_NOT_AVAILABLE` and the other `DOT_*` messages (AIF-224) have a text in all
seven languages.

Since AIF-222 the DEFCMD and DEFFN refusals are message ids too, each with
en-US, it, es, fr and de texts: `DEFCMD_PROTECTED_BUILTIN`,
`DEFCMD_EXISTS_NON_SCRATCH`, `DEFCMD_SHORTCUT_NAME`, `UNDEFCMD_NO_SCRATCH`,
`DEFFN_BUILTIN_FUNCTION`, `DEFFN_DEFINE_FAILED`, `UNDEFFN_BUILTIN_FUNCTION`,
`UNDEFFN_OTHER_ORIGIN` and `UNDEFFN_NO_CUSTOM`. The English texts are
unchanged, for example `DEFCMD: <name> is a built-in shortcut and cannot be
redefined.`
