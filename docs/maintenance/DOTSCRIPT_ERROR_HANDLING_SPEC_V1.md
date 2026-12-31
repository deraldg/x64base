# DotScript Error Handling Spec V1

    status      : written with the E15 build; waiting for owner review. The
                  owner ruled the behavior in U1-U3. The other rules are
                  implementation choices shown here for review.
    lane        : AIF-219 (dotscript-error-handling), pointing at AIF-109
    project     : project.x64base.dotscript, DotScript 1.0 release program
    owner       : member.derald
    author      : member.ai.grok.xai
    date        : 2026-12-29 PT
    version     : v0.1
    base        : development 8c7ad9e154

## 0. Authority and scope

This is the error-handling spec of AIF-219, the numbered home of the
`error_handling` lane under AIF-109
(`docs/maintenance/DOTSCRIPT_1_0_RELEASE_PROGRAM_V1.md`, the "program doc").
D1-D5, C1-C6 and G1-G6 are those of
`docs/maintenance/DOTSCRIPT_BUILD_PLAN_V1.md` sec. 2 and sec. 3. s29 is
section 29 of `docs/maintenance/DOTSCRIPT_ARRAYS_SPEC_V1.md`. The stop
threshold belongs to AIF-036
(`docs/maintenance/DOTSCRIPT_STOP_ON_ERROR_LANE_V1.md`).

Where this spec and a ruling or a cited authority disagree, the ruling or the
authority wins. Nothing here reopens D5.

Tags: **[ruled]** for what the owner decided, **[inherited: source]** for a
rule taken from an authority, **[new]** for an implementation choice.

## 1. Scope of this version

| Item | State |
| --- | --- |
| E15 Report an unclosed block | Specified in sec. 2 and built in source |
| E4a Error probe (build plan M5) | Not specified here. M5 waits until AIF-218 has completed M3 |
| E4b Wider error recording | Planned v2. Two owner-approved exceptions: E15, unclosed blocks only; and a refused LOCK or failed USE (2026-12-30, `DOTSCRIPT_STOP_ON_ERROR_LANE_V1.md`) |
| TRY/CATCH, ON ERROR | Deferred (D5) |

## 2. Unclosed blocks (E15)

### 2.1 Problem and rulings

The LabTalk peer review (board.worklog thread 1351, #1886) measured that a
script missing an ENDIF or ENDSCAN swallows the rest of the script with no
message, and that when a called script does it the caller's next lines vanish
too.

- 2026-12-29, about 4:35 PM PT: asked whether E15 belongs in 1.0 or v2, the
  owner answered "1.0".
- About 4:36 PM PT the owner required backward compatibility: "our dotscript
  is very basic there should no reason that it is not backward compatible
  when it speaks like tarzan". The proposal put back was a warning that
  points to the open line and keeps today's behavior, and a hard error only
  when STOP_ON_ERROR is on. The owner answered "good".

### 2.2 Blocks covered

| Opener | Closer | Where the open state lives |
| --- | --- | --- |
| IF | ENDIF | `dottalk::g_if_stack` (`src/cli/shell_control_utils.cpp`) |
| SCAN | ENDSCAN | `scanblock::state()` (`src/cli/scan_state.hpp`) |
| LOOP | ENDLOOP | `loopblock::state()` (`src/cli/loop_state.hpp`) |
| WHILE | ENDWHILE | private state in `src/cli/cmd_while.cpp` |
| UNTIL | ENDUNTIL | private state in `src/cli/cmd_until.cpp` |

Not covered, because the readers have no such block:

- ENDDO. `src/cli/shell.cpp` still holds a DO/ENDDO capture, but DO is
  rewritten to DOTSCRIPT before that capture is asked
  (`src/cli/shortcut_resolver.hpp`), so it cannot open.
- ENDCASE and ENDFOR. There is no CASE or FOR block; the words are only
  reserved variable names and entries of the FoxPro reference catalog.
- ENDFUNC. Functions are not in the base of this change.

### 2.3 Rules

- **U1 [ruled]** When a script reaches its end with a block still open, the
  reader prints a warning that names the file and the line of the opener.
- **U2 [ruled]** With STOP_ON_ERROR OFF, execution is unchanged. The same
  lines run and the same lines are skipped. The open block is neither closed
  nor discarded, so a block left open by a called script still carries into
  its caller.
- **U3 [ruled]** With STOP_ON_ERROR on, the report is a hard error.
- **U4 [new]** "On" means any threshold other than OFF, whether set by
  STOP_ON_ERROR, SET ERRORSTOP or DOTTALK_ERRORSTOP. The threshold in force
  at the end of the script decides.
- **U5 [new]** The warning records no error state. ERROR_STATUS and the
  generation counter stay as they were.
- **U6 [inherited: D5]** The hard error is recorded through `emit_error` at
  error severity (`e_cli_parse_error`), so both WARNING and ERROR trip. The
  reader then takes its usual stop path: the "stopped (STOP_ON_ERROR ...)"
  line, the same transaction handling, and the same propagation to a caller.
  The block state is left as it is here too. Exit codes are unchanged (E5).
- **U7 [new]** The check applies to the two readers that capture block
  bodies: `--script` (`src/cli/shell.cpp`) and DOTSCRIPT, with its DO and RUN
  aliases and REGRESSION (`src/cli/cmd_dotscript.cpp`). The interactive
  prompt and piped stdin are not checked. TEST, the init and shutdown readers
  and `src/cli/init_script_runner.cpp` do not capture bodies and are not
  checked; one execution path is E6.
- **U8 [new]** A block counts only if the engine really opened it. USAGE
  forms and a refused opener open nothing. Shortcuts and macros count.
- **U9 [new]** Each open block is reported once, in line order. A block
  belongs to the script that opened it; a caller does not repeat the report
  of a script it called.
- **U10 [new]** The line is the first physical line of the opening command,
  counted as DOTSCRIPT TRACE counts. The file is the path given to
  `--script`, or the resolved path DOTSCRIPT prints.
- **U11 [new]** Buffered body lines keep no line numbers. A block opened
  while a body is replayed, such as an IF without ENDIF inside a LOOP, is
  reported at the line that ran the body (the ENDLOOP line).
- **U12 [new]** The check runs only when the reader reaches the end of the
  file. A run that already stopped on an error, or a `--script` run ended by
  QUIT or EXIT, gets no report.
- **U13 [new]** Under `--script`, a WHILE or UNTIL abandoned with CANCEL or
  ABORT is not reported, because that reader no longer captures for it.

### 2.4 Messages

**U14 [inherited: C5, s29]** Both messages are in the existing catalog
(`src/help/helpdata_messages.hpp`), owner `RUNTIME:SCRIPT`, beside
`SCRIPT_LINE_ERROR_TEXT`. Only en-US text is supplied; other locales fall
back to it.

| Id | Severity | Template |
| --- | --- | --- |
| `SCRIPT_UNCLOSED_BLOCK_WARNING` | WARNING | `SCRIPT: {file}:{line}: warning: {opener} block is not closed; {closer} is missing before the end of the script.` |
| `SCRIPT_UNCLOSED_BLOCK_ERROR` | ERROR | `SCRIPT: {file}:{line}: error: {opener} block is not closed; {closer} is missing before the end of the script.` |

The stop line that follows an error is the reader's existing one:
`DOTSCRIPT: <file>:<line>: stopped (STOP_ON_ERROR <level>)` or
`SCRIPT: stopped (STOP_ON_ERROR <level>) at: end of script`.

### 2.5 Implementation and proof

- `src/cli/unclosed_blocks.cpp` remembers where each block opened. It never
  changes block state.
- Spec `DOTSCRIPT_UNCLOSED_BLOCKS` (explicit run),
  `dottalkpp/data/scripts/unclosed_blocks/`: closed blocks, the warning and
  unchanged behavior for all five blocks, and the stop under ERROR. Because
  that stop also ends the proof script, REGRESSION restores the threshold and
  the IF stack afterwards.
- `src/tests/test_unclosed_blocks_cli.py` (ctest
  `dottalkpp_unclosed_blocks_cli_test`) runs the cases under `--script` and
  DOTSCRIPT, including both thresholds, the environment default and a
  transaction read back after the stop.
- A static scan of the 782 tracked `.dts` files at the base found no script
  with an unbalanced block. Its one hit,
  `dottalkpp/data/tests/smart_browser_test.dts`, is prose that begins "If".

## 3. Room for v2

- E4b: later widening of recording can use the same catalog and the same
  error path. E15 adds no second mechanism.
- E5: no exit code changes, and the proof does not grade exit codes.
- E6: both capturing readers share one implementation, which a unified
  reader can call.
- E9: a new block kind needs one more entry in the table of
  `src/cli/unclosed_blocks.cpp`.

## Change log

| Date | Version | Change |
| --- | --- | --- |
| 2026-12-29 | v0.1 | First version: unclosed blocks (E15). |
