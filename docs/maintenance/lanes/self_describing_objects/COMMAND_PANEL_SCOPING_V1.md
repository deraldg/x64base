# A command panel that builds itself, TupTalk first -- scope, V1

- Status: APPROVED 2026-12-22 PT, choices P-a..P-h as recommended (owner card:
  "Approve and start step 1"). All four steps are built.
- Item: DQ-0069. Lane: self_describing_objects (AIF-201), GUI side AIF-120.
- Owner, 2026-12-17 PT: "make a ticket to make a self-describing gui for
  tuptalk". 2026-12-22 PT: "Scope it now".

## What it is

A tab in the house Workbench that reads a command's own usage lines and turns
each one into a small form. You pick a form, fill in the blanks, see the exact
command line, and press Run. TUPTALK is the first command. When TUPTALK gains a
verb, the verb shows up in the tab with no GUI change.

    Forms                  TUPTALK ADD <type> <len> <dec> <raw>     Buffer
    ADD <type> ...    ->   type [N v]  len [10]  dec [2]            #  type len dec raw       norm    state
    PUSH <field>           raw  [1,234.50          ]                0  N    10  2   1,234.50  1234.5  ok
    PUSH ALL               TUPTALK ADD N 10 2 1,234.50              1  N    5   0   12ABC             invalid
    NORMALIZE              [Copy]  [Run]

## What already exists (read or counted 2026-12-22 PT, development 419c92b)

| Need | Already there |
| --- | --- |
| The usage lines, readable at run time | HELP_ARTIFACTS holds them as rows: TUPTALK has 33, of which 17 are its usage forms, in order |
| A way to ask the engine about an object | DESCRIBE covers tables, databases, agents, functions, expressions and queries, as text or JSON. It does not cover commands |
| A shape for "arguments" in that answer | DESCRIBE FUNCTION (DQ-0012, PR 734): ordinal, name, required, repeats |
| A stored list of command arguments | SYSARGS, 7 rows for TUPTALK. It guesses each value's kind from the argument's name, so type, len and dec are all just "value", and it does not say which form an argument belongs to |
| Running a command from the GUI | the Workbench's Command action, the same path as its command box |
| A generated page shell | author_workbench.py; the Metadata page (DQ-0093) was built this way |
| TUPTALK in a GUI today | one menu line that types "TUPTALK " into the command box, in the frozen wx GUI and in the TV menu. The house Workbench has nothing |
| A test for TUPTALK | REGRESSION RUN TUPTALK, ten exact blocks |

How far the idea reaches: the tree has 240 usage contracts with 1,566 usage
lines. A quick word-by-word count reads 1,385 of them (88 percent) as plain
words, blanks, options and choices. All lines of TUPTALK (17), TUPEXPORT (5) and
TUPVALIDATE (7) read cleanly. The rest are mostly SQL and expression syntax.

Outside prior art (ideas only, no code taken):

- [PowerShell Show-Command](https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.utility/show-command)
  is the closest: a window made from a cmdlet's own parameters, one tab per way
  of calling it, with Copy and Run.
- [IBM i command definitions](https://www.ibm.com/docs/en/ssw_ibm_i_73/cl/parm.htm)
  drive the F4 prompt: type, length, allowed values and prompt text for each
  parameter.
- [docopt](https://github.com/docopt/docopt) (MIT) treats the usage text itself
  as the grammar: `<blank>`, `[optional]`, `a|b`, `...`. Our contracts already
  use the same marks.
- [Trogon](https://github.com/Textualize/trogon) (MIT) builds a terminal UI from
  a Click program's own description.

## What is missing

1. **No DESCRIBE for commands.** Nothing turns the usage lines into forms and
   blanks a program can use.
2. **TUPTALK's contract says less than its help.** It says `<type>`, while the
   help says C, N, D or L, and that decimals belong to N only. Written as
   `TUPTALK ADD N <len> <dec> <raw>` and `TUPTALK ADD <C|D|L> <len> <raw>`, both
   facts are in the usage line and a drop-down needs no special code.
3. **The HELP store drops the contract's `effect` and `mutates` lines**, so a
   panel cannot say "this one writes a file".
4. **The buffer has no machine-readable report.** LIST and DUMP print text.
5. **A pushed entry forgets its field.** After PUSH LASTNAME the buffer keeps the
   type and value, not the name, so a grid could not say what a row is.
6. **EXPORT takes its path up to the first space** and opens it relative to the
   program's working folder. That is harmless in a script and wrong for a file
   picker. (Read in the code, not run.)

A correction to the queue row: `include/tuptalk_buffer.hpp` is not TUPTALK's
buffer. No file included it; step 2 removed it. The live buffer is inside
`cmd_tuptalk.cpp`.

## Choices (approved 2026-12-22 PT as recommended)

The first three are the ones the ticket asked for.

| | Choice | Recommended | Instead |
| --- | --- | --- | --- |
| P-a | TupTalk only, or general | **general underneath, TupTalk first.** The reader works for any command; the tab offers only commands on a short list, and that list starts with TUPTALK | TupTalk only: saves little, because the reader is needed either way, and the next command would start over |
| P-b | Where it lives | **a tab in the Workbench's Live session, beside Table.** PUSH reads the current record, and the buffer lives inside the running engine | its own app: starts with an empty buffer and no open table, and has to rebuild opening and moving through tables |
| P-c | TUPVALIDATE and TUPEXPORT | **join as the last step.** They need no new panel code. They do not use the TupTalk buffer (they read open tables), so they appear as their own commands, not as buffer buttons | leave out: nothing breaks |
| P-d | Where the forms come from | **the HELP store, at run time.** A new verb shows after the next CMDHELP BUILD | read at build time: needs a Workbench rebuild for each change |
| P-e | How the engine reports it | **DESCRIBE COMMAND name [AS JSON]**, with DESCRIBE FUNCTION's argument shape plus allowed values | a new command |
| P-f | The buffer report | **TUPTALK LIST AS JSON**: number, source field, type, len, dec, raw, norm, state (new, ok, invalid). Plain LIST stays byte for byte the same | a separate describe verb |
| P-g | How the panel knows about the buffer | **one new contract line**, `state-report: TUPTALK LIST AS JSON`. A command without it shows only its engine response | TupTalk code in the panel |
| P-h | Safety | **nothing runs until Run is pressed**, the exact line is always shown, and a command that writes files or data says so. A usage line the reader cannot parse is shown as text for the command box, never guessed at | run on change |

## Steps

Each is one pull request and needs its own go.

| Step | What | Size | Done when |
| --- | --- | --- | --- |
| 1 | DESCRIBE COMMAND; `effect` and `mutates` carried into the HELP store; TUPTALK's contract made exact | M | spec DESCRIBE_COMMAND pins TUPTALK's forms, an unreadable line and an unknown command |
| 2 | TUPTALK LIST AS JSON; the source field kept; EXPORT accepts a quoted path; the unused header removed | S | TUPTALK spec stays green, new JSON blocks added |
| 3 | The Workbench tab: forms, blanks, command line, Copy, Run, buffer grid | M | **a test verb added only to the contract appears in the tab with no GUI edit**; Workbench smoke and a screenshot |
| 4 | TUPVALIDATE and TUPEXPORT join | S | each has a regression spec first; today neither has one |

Step 1 was built 2026-12-22 PT. What it settled for step 3:

- The JSON gives each form twice over: `parts`, the line as words, blanks and
  options in order (enough to build the command line again), and `arguments`,
  the blanks with DESCRIBE FUNCTION's keys plus `choices`. A contract does not
  declare types, so `type` is null.
- A choice such as `A|B` is read only between single words, and last inside
  `[ ]`. `[ALL|NEXT <n>]` can mean two things, so it is refused.
- Over all 1,571 usage lines in `src`, 1,294 (82 percent) read as forms. The
  first count, 88 percent, took lower-case prose lines for forms. TUPTALK,
  TUPEXPORT and TUPVALIDATE still read completely.
- The published HELP store has to be rebuilt on Windows before it carries
  TUPTALK's new ADD lines and any command's `effect` and `mutates`. Until then
  DESCRIBE COMMAND shows the older lines and warns that it does not know what
  the command changes.

Step 2 was built 2026-12-22 PT (owner "yes" to one house format, in DESCRIBE's
words). What it settled for step 3:

- The buffer is a list, not a table: its entries can come from different tables
  and records, or from ADD. So each entry carries its own field facts, and there
  is no shared column list with rows.
- An entry has `index` (the number LIST prints), then DESCRIBE's keys `name`,
  `source` (`TABLE.FIELD`, `TABLE.*` for PUSH ROW, null for ADD), `type`,
  `length`, `decimals`, then `raw`, `norm`, `state`. P-f's `len` and `dec` became
  `length` and `decimals`, as DESCRIBE says them.
- Values are text. A NULL is `null` and a blank is `""`. `state` repeats what
  NORMALIZE said, so a NULL or blank number or date is `invalid`, as in DUMP.
- Text is converted to UTF-8 from the table's code page. A memo field shows its
  stored pointer, as LIST does.
- The `state-report:` contract line (P-g) comes with step 3, its first reader.

Step 3 was built 2026-12-22 PT (owner "go"). What it settled:

- The page is **Live session / TupTalk**: the forms on the left, the blanks, and
  a Buffer and a Response tab; the command line with Run, Copy and To command
  box sits above them, so a small window or large text clips a list, never Run.
- `state-report:` is read into the HELP store and shown by DESCRIBE COMMAND as
  `state_report` (null when a contract has none). The page runs it by itself,
  when it opens and after each Run, so it has to be one of the command's own
  usage lines with nothing to fill in. Any other line is refused and named.
- The page asks the engine inside the Workbench (the same function DESCRIBE
  COMMAND calls) and leaves the report out of the Engine response and out of a
  SET ALTERNATE file.
- The page refuses a line the engine would not read as shown: an empty blank, a
  value not on the list, more than one line, `&&` or `//` outside quotes.
- `uidef_command_panel_test` is the "no GUI edit" proof: it adds two usage lines
  to a copy of TUPTALK's contract, rebuilds a private HELP store and finds both
  as forms. `--panel-smoke` shows one of them in the real window.
- The published HELP store needs one more rebuild on Windows: before it, the
  page shows the older ADD lines and says the command reports no state.
- Adding a command is one name in `panel_commands()`, plus reading how its lines
  come out (P-a).

Step 4 was built 2026-12-23 PT (owner "yes"). What it settled:

- TUPVALIDATE and TUPEXPORT are on the page's list. They needed no panel code,
  as P-c expected. Their contracts now say the whole line once, for example
  `TUPVALIDATE [<tuple-spec>] [FOR <expr>] [MAX <n>] [TRACE]`, so one form
  covers what took several half-complete ones.
- Writing their first specs (TUPVALIDATE, TUPEXPORT) found answers that were
  wrong without saying so. TUPVALIDATE called a misspelled field valid. A FOR on
  a field outside the tuple spec matched no row, so a check reported 0 issues
  and an export wrote an empty file. TUPEXPORT wrote a blank column for a
  misspelled field, emptied an older file before it refused, and dropped the
  backslashes of a quoted path. The names are refused now, before any file is
  opened, and a quoted path is taken as written, as TUPTALK EXPORT does.
- FOR still sees only the columns of the tuple spec. Reading other fields would
  be a new feature; the refusal says to add the column.
- An export with no matching row leaves an empty file with no header line.

Steps 1 and 2 are useful without the GUI: scripts, agents and the web tools could
ask what a command accepts. No step touches engine core (`src/xbase`).

## Not in this plan

- The default form for a table with no layout (DESCRIBE step D5). That builds
  forms from a table's fields; this builds them from a command's words.
- Running the panel over x64base_sqld. The buffer exists only inside the
  Workbench's own engine.
- Offering all 240 commands. Each one added to the list is a small, separate
  choice, after someone has read how its usage lines come out.

## Risks

- **Pull request overlap.** PR 739 (Agents menu) changes the same Workbench
  files. Step 3 starts after it merges.
- **A stale HELP store shows old forms.** The tab shows the date the store was
  built.
- **Contract wording becomes interface.** A careless edit to a usage line would
  change a form. The spec in step 1 catches it for the listed commands.
