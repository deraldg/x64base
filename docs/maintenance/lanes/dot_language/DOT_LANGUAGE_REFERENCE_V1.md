# Dot language reference, version 1 (draft)

    status  : DRAFT FOR REVIEW. Owner (member.derald), 2027-01-01: "go" for
              this reference and its test programs (6:24 AM PT), and "yes" to
              the first working slice, build step 3 (10:06 AM PT). Section 15
              says which parts run in the engine. They run only in a build of
              the DEVELOPMENT product.
    date    : 2027-01-01 (Pacific)
    author  : Claude (member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm), thread
              "Design the Dot programming language"
    project : project.x64base.dotscript, AIF-109 umbrella
    brief   : DOT_LANGUAGE_DESIGN_BRIEF_V1.md (approved decisions)
    tests   : conformance/ (programs, expected results, and the model that
              checks them)
    base    : development 4ce3b746
    manual  : docs/manuals/user/dot.md (Learn Dot), dot-language-guide.md and
              dot-quick-reference.md. A change of the language changes them
              with it; ctest dottalkpp_dot_manual_cli_test runs their examples
              and fails when the guide does not name a rule of this file

This is step 2 of the brief's build order: the grammar, the value rules, the
error codes and the test programs, before any code. The brief says what Dot is
and why. This file says exactly what a Dot program may contain and what it must
do. Where the two differ, section 15 names the difference.

## 1. How to read this

Each rule has a number (DL1, DL2 and so on) and a tag:

| Tag | Meaning |
| --- | --- |
| [brief] | Stated in the approved design brief |
| [inherited] | Already true of DotScript 1.0 or of the engine, and kept |
| [ruled] | Decided by the owner on 2027-01-01, after the first draft |
| [new] | Chosen here because the brief left it open. The ones that matter most are in section 15 for the owner |

"Measured" means run on a Linux build of commit ffd3a77 (December 30, 2026).

### What already exists and is reused

| Piece | Where | What Dot takes |
| --- | --- | --- |
| Call frames, limits, error ids | `docs/maintenance/DOTSCRIPT_FUNCTIONS_SPEC_V1.md` | Exact argument count, 1,000 calls, the `FUNC_*` ids |
| Arrays | `docs/maintenance/DOTSCRIPT_ARRAYS_SPEC_V1.md` | Braces, one-based, shared reference, the `ARRAY_*` ids |
| Unclosed blocks | `docs/maintenance/DOTSCRIPT_ERROR_HANDLING_SPEC_V1.md` | The error names the line that opened the block |
| Exact numbers | DQ-0235, `src/cli/expr/rhs_eval.cpp` | Up to 38 digits for `+`, `-` and `*` |
| NULL | `docs/maintenance/DESIGN_X64_NATIVE_NULL_V1.md` | NULL is not blank, and prints as `.NULL.` |
| Typed results | `include/sqlsel/query_result.hpp`, `tuple_types.hpp` | What `QUERY` returns |
| File lookup | AIF-220, DEV-06 | How `DO` finds a `.prg` |
| Message catalog | `src/help/helpdata_messages.cpp` | All error text, in the seven house languages |

## 2. The file

- **DL1 [brief]** The first line of a Dot program is `DOT 1.0`. It may carry a
  `&&` comment. Nothing may come before it, not even a blank line, so a reader
  can decide from one line.
- **DL2 [brief]** A `.prg` without that line runs as DotScript, as today. It is
  never turned into Dot, with or without a message.
- **DL3 [brief]** Any other version is refused with `DOT_VERSION` before
  anything runs. A build without Dot refuses with `DOT_NOT_AVAILABLE`, and
  never runs a `.dts` of the same name instead.
- **DL4 [brief]** The whole file is checked before its first line runs. If the
  check finds an error, nothing has run and nothing has been printed by the
  program.
- **DL5 [new]** A syntax error stops the check at that line. Errors of meaning,
  such as an unknown name, are all reported together in line order.
- **DL6 [inherited]** One statement per line. A `;` at the end of a line
  continues it on the next.
- **DL7 [inherited]** `&&` starts a comment that runs to the end of the line,
  unless it is inside quotes. DotScript's `//` and `#` comments are not
  comments in Dot [new].
- **DL8 [inherited]** Words and names are not case-sensitive, and words are
  written in full. A name is a letter or `_`, then letters, digits or `_`.

## 3. Grammar

`conformance/dot_model.py` reads the block below and parses the test programs
with it, so this text is the grammar that was tested, not a copy of it.

Notation: `"WORD"` is a word or sign, `[ ]` is optional, `{ }` is zero or more,
`|` tries the left side first. `NAME` is a name that is not reserved, `WORD` is
any name, `NUMBER`, `TEXT` and `DATE` are literals, `NEWLINE` ends a line, and
`SQL` is statement text that is handed to the SQL engine.

```text
program      := "DOT" NUMBER NEWLINE [ parameters ] { require } { item }
parameters   := "PARAMETERS" names NEWLINE
require      := "REQUIRE" TEXT NEWLINE
item         := function | class | statement
names        := NAME { "," NAME }

function     := "FUNCTION" NAME "(" [ names ] ")" NEWLINE block "ENDFUNC" NEWLINE

class        := "CLASS" NAME [ "INHERITS" NAME ] [ "FOR" "TABLE" WORD ] NEWLINE
                { member } "ENDCLASS" NEWLINE
member       := tables | tree | data | property | method
tables       := "TABLES" WORD { "," WORD } NEWLINE
tree         := "TREE" "KEY" WORD ( link | "PARENT" WORD ) NEWLINE
link         := "LINK" WORD "PARENT" WORD "CHILD" WORD [ "QUANTITY" WORD ]
data         := "DATA" NAME [ "=" expr ] NEWLINE
property     := "PROPERTY" NAME "=" expr NEWLINE
method       := "METHOD" NAME "(" [ names ] ")" NEWLINE block "ENDMETHOD" NEWLINE

block        := { statement }
statement    := local | public | print | if | foreach | for | while | walk | using
              | open | try | transaction | return | exit | continue | throw
              | do | sql | assign | call
local        := "LOCAL" local_item { "," local_item } NEWLINE
public       := "PUBLIC" local_item { "," local_item } NEWLINE
local_item   := NAME [ "=" value ]
print        := "?" [ args ] NEWLINE
if           := "IF" expr NEWLINE block
                { "ELSEIF" expr NEWLINE block }
                [ "ELSE" NEWLINE block ] "ENDIF" NEWLINE
foreach      := "FOR" "EACH" NAME "IN" value NEWLINE block "ENDFOR" NEWLINE
for          := "FOR" NAME "=" expr "TO" expr [ "STEP" expr ] NEWLINE
                block "ENDFOR" NEWLINE
while        := "WHILE" expr NEWLINE block "ENDWHILE" NEWLINE
walk         := "WALK" NAME "FROM" expr [ "NOCYCLE" ] [ direction ] [ order ]
                NEWLINE block "ENDWALK" NEWLINE
direction    := "DEPTH" "FIRST" | "BREADTH" "FIRST"
order        := "ORDER" "BY" order_item { "," order_item }
order_item   := WORD [ "ASC" | "DESC" ]
using        := "USING" "WORKSPACE" NAME [ "=" expr | "UNDER" NAME ] NEWLINE
                block "ENDUSING" NEWLINE
open         := "OPEN" "TABLES" WORD { "," WORD } NEWLINE
try          := "TRY" NEWLINE block "CATCH" NAME NEWLINE block "ENDTRY" NEWLINE
transaction  := "TRANSACTION" NEWLINE block "ENDTRANSACTION" NEWLINE
return       := "RETURN" [ value ] NEWLINE
exit         := "EXIT" NEWLINE
continue     := "CONTINUE" NEWLINE
throw        := "THROW" expr [ "," expr ] NEWLINE
do           := "DO" ( TEXT | WORD [ "." WORD ] ) [ "WITH" args ] NEWLINE
sql          := SQL NEWLINE
assign       := postfix "=" value NEWLINE
call         := postfix NEWLINE

value        := query | expr
query        := "QUERY" NEWLINE SQL NEWLINE "ENDQUERY"
args         := expr { "," expr }
expr         := and_expr { "OR" and_expr }
and_expr     := not_expr { "AND" not_expr }
not_expr     := "NOT" not_expr | compare
compare      := sum [ "IS" [ "NOT" ] "NULL" | comparison sum ]
comparison   := "=" | "<>" | "!=" | "<=" | ">=" | "<" | ">"
sum          := product { ( "+" | "-" ) product }
product      := unary { ( "*" | "/" ) unary }
unary        := ( "-" | "+" ) unary | postfix
postfix      := primary { member_of | call_args | index }
member_of    := "." WORD
call_args    := "(" [ args ] ")"
index        := "[" args "]"
primary      := NUMBER | TEXT | DATE | "TRUE" | "FALSE" | "NULL" | "THIS"
              | "SUPER" | array | "(" expr ")" | NAME
array        := "{" [ args [ "," ] ] "}"
```

Reserved words. Every other word of the grammar, such as `KEY` or `DATA`, is an
ordinary name outside its own statement:

```reserved
AND CATCH CLASS CONTINUE DELETE DO DOT ELSE ELSEIF ENDCLASS ENDFOR ENDFUNC
ENDIF ENDMETHOD ENDQUERY ENDTRANSACTION ENDTRY ENDUSING ENDWALK ENDWHILE EXIT
FALSE FOR FUNCTION IF INSERT IS LOCAL METHOD NOT NULL OPEN OR PARAMETERS PUBLIC
QUERY REQUIRE RETURN SUPER THIS THROW TRANSACTION TRUE TRY UPDATE USING WALK WHILE
```

- **DL9 [new]** After a `.`, any word is allowed, reserved or not. A table with
  a field called `CLASS` or `ORDER` needs no special spelling.
- **DL10 [brief]** Every block is closed by its own word. A missing closer is
  `DOT_BLOCK`, and it names the line of the opener (the rule U10 of DotScript).
- **DL11 [new]** A line that starts with `INSERT`, `UPDATE` or `DELETE` is SQL
  to the end of the line. Between `QUERY` and `ENDQUERY` everything is SQL.
- **DL12 [new]** In SQL, `:name` hands over the value of a variable. It is never
  pasted into the text, so quotes in a value cannot change the statement. A
  `:name` inside SQL quotes is plain text. The name must be a variable, not an
  expression.
- **DL13 [new]** A `=` at the start of a statement assigns; inside an expression
  it compares. The left side of an assignment is a variable, a member or an
  array element, else `DOT_ASSIGN`. A call statement must end in a call.

## 4. Values

| Kind | Written as | `?` prints | Comes from |
| --- | --- | --- | --- |
| Number, exact | `12`, `3.50` | `12`, `3.5` | Literals, N, F, I and Y fields |
| Number, floating | -- | `0.3333333333` | `/`, B fields, functions such as `SQRT` |
| Text | `"a"` or `'a'` | `a` | C, V and memo text |
| Logical | `TRUE`, `FALSE`, `.T.`, `.F.` | `.T.`, `.F.` | L fields, comparisons |
| Date | `{^2027-01-31}` | `2027-01-31` | D fields, `TODAY()` |
| Date-time | `{^2027-01-31 14:30:00}` | `2027-01-31 14:30:00` | T fields |
| NULL | `NULL`, `.NULL.` | `.NULL.` | Nullable fields, unmatched joins, a `LOCAL` with no value |
| Array | `{1, 2}` | `{array:2}` | Literals |
| Object | -- | `{Student}` | Classes, results, rows |

- **DL14 [inherited]** `+`, `-` and `*` on exact numbers give an exact number of
  up to 38 digits. More than 38 is `DOT_NUMBER_RANGE`. `/` gives a floating
  number, and a floating operand makes the result floating. Measured: `0.1+0.2`
  is `0.3`.
- **DL15 [inherited]** Dividing by zero is an error, `DOT_DIVIDE_ZERO`.
- **DL16 [inherited]** Two exact numbers compare exactly. If either is floating,
  a difference under 0.000000001 counts as equal.
- **DL17 [ruled]** Dot does not convert silently. `"a" + 1` and `1 = "1"` are
  `DOT_TYPE`. In DotScript the first gives `a1` and the second gives `.T.`
  (measured). Use `STR()` and `VAL()`.
- **DL18 [new]** Text that looks like a date is text. In DotScript `"20261231" +
  1` gives `20270101` (measured); in Dot it is `DOT_TYPE`.
- **DL19 [inherited]** Text compares letter by letter, and case matters. The
  blanks that pad a C field are not part of its value.
- **DL20 [new]** A quote is written inside text by doubling it, or by using the
  other kind of quote.
- **DL21 [new]** A date plus or minus a number is a date, in days. A date minus
  a date is a number. A date literal that is not a real date is `DOT_SYNTAX`.
  A number with decimals, or a day outside the years 1 to 9999, is `DOT_RANGE`.
  Version 1 reads, compares and prints a date-time but does no arithmetic on it.
- **DL22 [new]** `?` prints its values with one blank between them. `?` alone
  prints an empty line.
- **DL105 [ruled]** How `?` prints a date is an option. The first of these that
  is set wins [new]: `SET DATE` in the session, the person's date format, the
  person's region, the app's region, the startup file, and the built-in
  `2027-01-31`. It never changes a stored date or a date literal. Tests use the
  built-in form. `SET DATE` (AIF-182) and regions are planned and not built, so
  Dot starts with the built-in form.

### NULL

- **DL23 [ruled]** NULL works as in SQL. Arithmetic or a comparison with NULL
  gives NULL. So `x = NULL` is never true; write `x IS NULL`.
- **DL24 [ruled]** `FALSE AND NULL` is false and `TRUE OR NULL` is true. Otherwise
  NULL in `AND`, `OR` and `NOT` gives NULL.
- **DL25 [ruled]** `IF`, `ELSEIF` and `WHILE` run only on true. NULL is not true.
  A condition that is neither logical nor NULL is `DOT_TYPE`.
- **DL26 [inherited]** NULL is not blank. A blank C field is `""`. The result of
  a `LEFT JOIN` with no match is NULL.

These are the SQL rules. Ruling R5 of the NULL design left the existing xBase
commands alone because changing them would be costly. Dot is new, so it can
start with one set of NULL rules in its expressions and its queries.

### Operators, tightest first

| Level | Operators |
| --- | --- |
| 1 | `.` member, `( )` call, `[ ]` index |
| 2 | `-` and `+` in front of a value |
| 3 | `*` `/` |
| 4 | `+` `-` |
| 5 | `=` `<>` `!=` `<` `<=` `>` `>=` `IS NULL` `IS NOT NULL` |
| 6 | `NOT` |
| 7 | `AND` |
| 8 | `OR` |

- **DL27 [brief]** `AND` and `OR` stop as soon as the answer is known. The right
  side then does not run at all.
- **DL28 [new]** `NOT a = b` means `NOT (a = b)`. In DotScript `NOT` binds to
  `a` first (`parse_unary` in `rhs_eval.cpp`).
- **DL29 [new]** Comparisons do not chain. `1 < x < 5` is `DOT_SYNTAX`.

### Arrays and objects

- **DL30 [inherited]** Arrays are one-based, hold any kinds, and are shared:
  after `b = a`, both names mean the same array. `a[2, 3]` is `a[2][3]`. An
  array may not contain itself (`ARRAY_CYCLE`). `a.Count` is how many elements
  it has, and cannot be set [new].
- **DL31 [inherited]** `=` on two arrays compares their contents.
- **DL32 [new]** Objects are shared like arrays. `=` on two objects asks whether
  they are the same object.

## 5. Variables and scope

- **DL33 [brief]** A variable exists only after `LOCAL` or `PUBLIC`, as a
  parameter, or as the name in `FOR`, `FOR EACH`, `WALK`, `USING` or `CATCH`.
  Any other use of the name is `DOT_NAME_UNKNOWN`, found by the check. A
  misspelled name therefore never makes a new variable, local or global.
- **DL34 [ruled]** Locals are strict, as in C and Pascal. A local is seen from
  its declaration to the end of the block it is in, and nowhere else. Inside one
  function, a name may not be declared again while it is still seen
  (`LOCAL_REDECLARED`) [new].
- **DL35 [ruled]** A function or script that is called never sees its caller's
  locals, as it would with xBase `PRIVATE` or DotScript `LOCAL`.
- **DL36 [ruled]** A `LOCAL` at the top of the file, outside any block, is a
  file-level variable, as in C and Pascal. Every function and method in that
  file may read it, and may change it [new]. The same goes for the names in
  `PARAMETERS`. It is NULL in a function that runs before its line does.
- **DL101 [ruled]** Globals are relaxed. `PUBLIC name` or `PUBLIC name = value`
  makes a variable that every function and method of the whole program may read
  and change, in all its files. The word `PUBLIC` is from xBase [new].
- **DL102 [new]** `PUBLIC` may stand in any block, and the global is seen in the
  whole program, also above that line and in files loaded with `REQUIRE`. It is
  NULL until a line gives it a value. The same global may be declared more than
  once: a value is assigned again, and no value changes nothing.
- **DL103 [new]** A local or a parameter of a function may have the name of a
  file-level variable or a global, and hides it while it is seen, as in C and
  Pascal. One name cannot be both file-level and `PUBLIC`
  (`LOCAL_REDECLARED`), and neither can a local that is seen.
- **DL104 [ruled]** A global lasts as long as its program. Another program started
  with `DO`, the dot prompt and DotScript do not see it, and Dot does not see
  DotScript's `$name` globals. Values cross between them only through `WITH`, as
  the brief says.
- **DL37 [new]** `LOCAL x` with no value starts as NULL, each time the line runs.
- **DL38 [brief]** A bare name is never a field. Fields are reached through an
  object, as `s.LNAME`.
- **DL100 [new]** A name directly followed by `(` is a function or a class, never
  a variable, so `major = Major(id)` is clear. A variable may not have the name
  of a class of the program (`FUNC_NAME_CONFLICT`), because `Student.Find(1)`
  would then have two meanings.

## 6. Functions and calls

- **DL39 [inherited]** The number of arguments is exact (`FUNC_PARAM_COUNT`).
  Arguments are evaluated once, left to right. Simple values are copied; arrays
  and objects are shared.
- **DL40 [new]** Functions and classes may be used above the line that defines
  them, because the whole file is read first. They exist only for that program
  and do not stay in the session as DotScript functions do.
- **DL41 [inherited]** `RETURN` ends the function. With no value, or at
  `ENDFUNC`, the result is NULL. At the top of the file `RETURN` ends the
  program and may not carry a value (`RETURN_OUTSIDE_FRAME`).
- **DL42 [inherited]** Built-in functions are those of DotScript. A program
  cannot redefine one (`FUNC_REDEFINE_BUILTIN`).
- **DL43 [new]** Built-ins that read the current work area or the error flag are
  refused with `DOT_CONTEXT`: `RECNO`, `EOF`, `BOF`, `FOUND`, `DELETED`,
  `RECCOUNT`, `ISNULL`, `ERROR_STATE` and `ERROR_GEN`. Dot has rows, `IS NULL`
  and `CATCH` instead.
- **DL106 [new]** A built-in gives NULL when a value given to it is NULL.
  `COALESCE`, `NVL`, `IFNULL` and `NULLIF` are the exceptions. The check counts
  the values (`FUNC_PARAM_COUNT`). A value of a kind that the function does not
  take is `DOT_TYPE`, and any other refusal by the function is `DOT_FUNCTION`.
- **DL44 [brief]** 1,000 calls, 16 nested files and 64 nested DEFCMD runs are
  the limits, and calls in both languages count together. Call 1,001 is
  `FUNC_DEPTH`. Both languages therefore use one call stack and one script
  count, those of DotScript (`include/cli/dotscript_frames.hpp`); Dot adds its
  own open calls to DotScript's [new].
- **DL107 [new]** Statements, brackets and signs may stand 64 deep inside each
  other, and so may the links of one chain such as `a[1].b(2)`. Deeper is
  `DOT_NESTING`, found by the check. A long sum or a long list is not deep.

## 7. Flow

- **DL45 [new]** `FOR` evaluates its start, end and step once. A step of
  zero is `DOT_RANGE`. The loop variable cannot be seen after `ENDFOR`.
- **DL46 [new]** `FOR EACH` goes through an array, a result or the value of
  `Children()`. Anything else, NULL included, is `DOT_TYPE`.
- **DL47 [new]** `WHILE` only repeats its block. It does not move a record, as
  DotScript's `WHILE` does.
- **DL48 [new]** `EXIT` leaves the nearest loop, and `CONTINUE` starts its next
  pass. `WALK` counts as a loop. Outside a loop they are `DOT_LOOP_WORD`.

## 8. Errors

- **DL49 [brief]** An error inside `TRY` jumps to `CATCH`. `err.Code` is the
  message id as text, `err.Message` the text in the user's language and
  `err.Line` the line that failed. `err.File` names its file [new].
- **DL50 [brief]** Blocks left by an error are closed first, innermost first: a
  transaction rolls back and a workspace closes.
- **DL51 [new]** `THROW "text"` raises `DOT_THROWN`. `THROW "text", "MY_CODE"`
  gives it a code of your own. `THROW err` passes a caught error on unchanged.
- **DL52 [new]** An error that nobody catches ends the program, prints one line
  in the form below, and sets the session's error state at error severity, so
  `STOP_ON_ERROR` in a calling script sees it.

```text
DOT: <file>:<line>: error <id>: <message>
```

- **DL53 [new]** Errors from the engine and from SQL keep the id they already
  have. Dot adds no second name for them. For SQL that is the SQLSTATE: a table
  that is not open gives `err.Code` = `SQL_42S02`.

## 9. Classes

- **DL54 [brief]** A class has at most one parent. A loop of parents or an
  unknown parent is `DOT_CLASS_PARENT`.
- **DL55 [new]** `Name(args)` makes an object and then runs its method `INIT`
  with those arguments. Without an `INIT`, no arguments are allowed.
- **DL56 [ruled]** `DATA` is what an object stores. Its starting value is worked
  out for each new object. Anyone may read it; only the object's own methods,
  through `THIS`, may change it (`DOT_READ_ONLY`).
- **DL57 [brief]** `PROPERTY` is worked out each time it is read, and cannot be
  assigned.
- **DL58 [brief]** A method may replace its parent's method of the same name.
  The argument count must match (`DOT_OVERRIDE`), except for `INIT` [new].
  `SUPER.Name(args)` calls the parent's version [new].
- **DL59 [new]** `THIS` and `SUPER` outside a class are `DOT_CONTEXT`.
- **DL60 [new]** A missing member is `DOT_MEMBER`. Any member of NULL is
  `DOT_NULL_OBJECT`.
- **DL110 [new]** In a class and its parents, one name is one kind of member.
  Two members of one name in a class, or a method named like a parent's `DATA`,
  are `FUNC_NAME_CONFLICT`. A class may give a parent's `DATA` another starting
  value, and replace its `PROPERTY`. The starting values are worked out parents
  first. `SUPER` stands only before a method call: alone it is `DOT_SYNTAX`.
- **DL111 [new]** An object that a program got from another program runs the code
  of the program that defines its class, also after that program has ended. Its
  globals are NULL by then (DL104). An object is freed when no program can reach
  it, also when objects point at each other in a circle.

### Row classes: FOR TABLE

- **DL61 [brief]** The class takes its fields, types, key, defaults and rules
  from the table. A `DATA`, `PROPERTY` or `METHOD` with the name of a field is
  `DOT_FIELD_CLASH`, found when the class first meets the table [new]. The key is
  the declared primary key; a table without one is `DOT_TABLE_NO_KEY` [new]. Such a
  class has no `INIT` (`DOT_CONTEXT`) and no `INHERITS Workspace`
  (`DOT_CLASS_PARENT`), and `Student()` is `DOT_CONTEXT`: rows come from DL62 [new].
- **DL62 [new]** The class itself answers `Find(key)`, which gives a row or
  NULL, `All()`, which gives a result in key order, and `New()`, which gives an
  empty row with its defaults. A key of several fields is given in their order,
  `Find(2026, "A")`, and a value of another kind than the field is `DOT_TYPE`. Text
  keys are compared as `=` compares them in Dot, so `"a"` does not find `"A"`.
- **DL63 [new]** A row object is a copy. Assigning to a field changes the copy,
  and `Save()` writes it. `Save()` and `Delete()` meet the same rules as every
  other program. If someone changed the row since it was read, `Save()` refuses
  with `DOT_ROW_CHANGED`. The row is locked first, then compared with what was read,
  then written, so no change by another program is lost in between, and a refused
  `Save()` has written nothing. After `Save()` the object shows what is stored, with
  the number the table gave a new row. What was written is never reported as an error:
  if it cannot be read back for two seconds, the object keeps its values and the next
  `Save()` is `DOT_ROW_CHANGED`. `Save()` writes the fields that changed and no others. A row that another program is using at that moment is `SQL_HYT00` or
  `SQL_40001`: try again. `Delete()` before the first `Save()` is `DOT_CONTEXT`, and a
  deleted row can be neither saved nor deleted again (`DOT_ROW_CHANGED`). A `Save` or
  `Delete` method of the class calls the built-in one with `SUPER.Save()`.
- **DL64 [new]** The table is the one of that name in the current workspace. If
  it is not open there, Dot opens it and closes it when that block or program
  ends.

## 10. Queries and results

- **DL65 [brief]** `QUERY` runs one `SELECT` and returns a finished, read-only
  result held in memory. It outlives its workspace. Changing a row of it is
  `DOT_READ_ONLY`.
- **DL66 [new]** A result has `Count`, `Columns` (an array of names), `Row(n)`,
  `First()` (a row or NULL) and can be used in `FOR EACH`.
- **DL67 [brief]** A row keeps its qualified column names. `r.LNAME` works when
  one column has that name; if two do, it is `DOT_MEMBER_AMBIGUOUS`, and
  `r.Value("E.SID")` or an `AS` name in the query picks one [new].
- **DL68 [brief]** A memo in a result is copied up to the memory budget. Past
  it, reading the memo after the workspace has closed is `DOT_CLOSED`. An old
  row never points at a table opened later in the same work area.
- **DL69 [new]** SQL finds its tables as SQLSEL does, in the current workspace.
- **DL108 [new]** A value from a row has the kind of its column: `N`, `F`, `I`
  and `Y` are exact, `B` is a double, a blank date is NULL, and text comes
  without the blanks that fill up its field (DL19). A worked-out number that the
  SQL engine calculated as a double stays a double unless it is whole.

### Memos

- **DL113 [brief]** A memo field gives its bytes as a text, so `r.NOTES + "!"` works
  as before. `r.Memo("NOTES")` gives the same bytes as an object, on a row of a result
  and on a row object. A field that is NULL gives NULL, and a field that is no memo is
  `DOT_NOT_MEMO`. The object is a copy: a later change of the row does not change it.
  A `Memo` method of the class takes the place of the built-in one.
- **DL114 [new]** Every memo object has `Kind`, `Type` and `Size` (in bytes). `Type` is
  a content type such as `image/png`. The store does not keep it, so it is read from the
  first bytes: text, HTML, XML, JSON, PNG, JPEG, GIF, BMP, TIFF, WebP, PDF, ZIP, GZIP,
  OGG, FLAC, MP3, WAV, AVI, MP4 and a minidb are known. All else is `text/plain`, or
  `application/octet-stream` when a zero byte is inside. `Kind` is one of the nine kinds
  of `include/memo/memo_object.hpp`: `TextMemo`, `StructuredTextMemo`, `DocumentMemo`,
  `ImageMemo`, `AudioMemo`, `VideoMemo`, `CompressedMemo`, `EncryptedMemo` or
  `BinaryMemo`. No type that is detected gives an `EncryptedMemo` today.
- **DL115 [new]** `TextMemo` and `StructuredTextMemo` add `Text()`, `Lines()`, an array
  of the lines without their ends, and `Find(text)`, the number of the first line that
  contains the text, or 0. `Find` compares as `=` does, so upper and lower case differ.
  The other kinds do not have these three (`DOT_MEMBER`).

### Agents

- **DL116 [brief]** `Agent("MERMAID")` gives the agent of that name from the registry of
  the `AGENT` command, or `DOT_AGENT_MISSING`. It has `Name`, `Summary`, `Inputs`,
  `Effect` (`PRODUCE` or `CHANGE`), `Engine` and `Status`. In DotScript `AGENT()` runs
  the agent and gives a text; here it gives the object.
- **DL117 [new]** `Run()` or `Run(text)` runs it in the current work area, with the
  words of `text` as its arguments. It prints nothing, and it is written to the agents'
  log as the command is. The answer has `Verdict` (`OK` or `DRYRUN`), `Items`, `Output`
  (the path of what it made) and `Message`. An agent that refuses or fails is the error
  `DOT_AGENT`, with its reason.
- **DL118 [new]** An agent that changes things changes them only when the word `APPLY`
  is in the text, as at the prompt. Inside a transaction `Run` is `DOT_CONTEXT`, because
  a rollback could not undo what an agent did.

## 11. Workspaces

- **DL70 [brief]** `USING WORKSPACE Term` opens a temporary child of the current
  workspace, and `UNDER Campus` picks another open one as its parent. It is not
  written to the catalog, and its name is free again after `ENDUSING`. It closes
  however the block is left.
- **DL71 [brief]** `USING WORKSPACE c = Campus()` does the same with a workspace
  class and opens its `TABLES`. Inside the block `c`, or `Term` above, is the
  workspace object. `TABLES` of a parent class are opened first, and then the
  starting values are worked out and `INIT` runs, in the new workspace [new].
  `TABLES` in a class that does not inherit from `Workspace` is `DOT_CONTEXT`, and
  a program cannot define a class `Workspace` itself [new].
- **DL72 [new]** A workspace class can be made only in a `USING` line
  (`DOT_CONTEXT`), so none can be left open by accident.
- **DL73 [brief]** Tables are reached by name, `c.Tables("STUDENTS")`, never by
  a work area number. One that is not open there is `DOT_TABLE_NOT_OPEN` [new].
  `c.Name` is the name of the workspace, and it and `Tables` are also there for
  `Term`, unless a class has members of its own with these names [new]. After the workspace closes, the workspace object and its
  table objects give `DOT_CLOSED`.
- **DL74 [new]** A method of a workspace class runs in its own workspace.
  So do its properties. The caller is back in its own workspace, folders and work
  area afterwards, also after an error.
- **DL75 [new]** `OPEN TABLES` is allowed only inside `USING` (`DOT_CONTEXT`).
- **DL76 [brief]** Workspaces nest up to 32 deep, the engine's limit. One more is
  `DOT_WORKSPACE_LIMIT`.
- **DL109 [new]** `OPEN TABLES` opens tables of the DBF folder. A table that is
  open in another workspace is opened a second time, in record order, as `USE
  ... AGAIN` does. One with memo fields cannot be (`DOT_TABLE_MEMO_TWICE`).

### Minidbs

A minidb is a whole workspace as one value: its tables, indexes, memos and rules, in
the container `MINIDB 1` that `WORKSPACE SAVE name MEMO MINIDB` writes.

- **DL119 [brief]** `c.Seal()` packs the tables that are open in the workspace `c` and
  gives a `MiniDB`. `c.Seal("campus_2026")` also saves it in the workspace catalog, as
  the command does: a second one of that name takes the place of the first, which stays
  in the catalog as its earlier version. `MiniDB("campus_2026")` reads it from there.
  Nothing changes a `MiniDB` afterwards.
- **DL120 [new]** A `MiniDB` has `Name` (empty when it was not read or saved by name),
  `Size` in bytes, `Format` (`MINIDB 1`), `Tables`, an array of names, and
  `Definition()`, the text that describes its tables and how they belong together.
- **DL121 [brief]** `USING WORKSPACE m = db` opens a minidb as a temporary workspace,
  and `USING WORKSPACE c = Campus.From(db)` opens it with the methods of a workspace
  class. `INIT` runs without arguments, and a table of the class that the minidb does not
  have is `DOT_TABLE_MISSING`. Its tables live in memory. They can be read and changed
  like others, and nothing reaches the disk or `db` itself: at the end the changes are
  gone, unless the program sealed the workspace again or wrote it back.
- **DL122 [new]** Inside that block the folders of the workspace are in the same memory,
  so `OPEN TABLES` finds the tables of the minidb and no others. Its rules come with it
  and hold there. The memory budget of `WORKSPACE LOAD name MEMO RAM` holds here too.
- **DL123 [new]** `c.WriteBack("folder")` writes the tables, memos and rules of a
  workspace to a folder and gives its full path. A plain name is a folder inside the DBF
  folder of the data. It never replaces a file: if one of them is there already,
  nothing is written and the error is `DOT_FILE_EXISTS`. Indexes are not written, because
  each can be made again from its table.
- **DL124 [new]** A field of type `W` (BLOB) of a row object can hold a minidb:
  `s.SNAP = db`, then `s.Save()`. `r.Memo("SNAP").AsDatabase()` gives it back. The bytes
  of any other text can be stored there too. SQL does not replace a minidb that is
  already in a field (`SQL_0A000`): delete the row, or add another.
- **DL125 [new]** `Seal` and `WriteBack` are `DOT_CONTEXT` inside a transaction,
  because what it changed is not in the tables yet. Bytes that are no minidb, a name that
  is not in the catalog, or a container that cannot be opened are `DOT_MINIDB`, with the
  reason. Dot code inside a minidb is never run.

## 12. Trees and WALK

- **DL77 [brief]** `TREE KEY PART_ID PARENT PARENT_ID` says that each row names
  its parent. A row whose parent is NULL, blank or zero is a root [new]. `TREE`
  belongs in a class over a table, once, and its subclasses inherit it. The key
  may be any column, and need not be the primary key. Key and parent columns hold
  the same kind of value, else `DOT_TYPE`; a column that is not there is
  `DOT_MEMBER`. Keys compare as in DL19, so `a` and `A` are two keys.
- **DL78 [new]** `TREE KEY PART_ID LINK BOM PARENT PARENT_ID CHILD CHILD_ID
  QUANTITY QTY` says that the parent and child pairs are rows of the table
  `BOM`. The brief asks for shared parts but gives no way to write them.
- **DL79 [brief]** `WALK p FROM x` visits `x` and everything below it. A visit
  has the row's own fields and methods plus:

| Member | Meaning |
| --- | --- |
| `p.Depth` | 0 for `x`, 1 for its children |
| `p.Parent()` | The visit above this one, or NULL |
| `p.Path` | The keys from `x` to here, joined by `/` |
| `p.Root()` | The visit of `x` |
| `p.Children()` | The visits directly below |
| `p.Quantity` | How many of this row its parent uses; 1 without a link table |
| `p.PathQuantity` | All quantities on the path multiplied |
| `p.LoopSkipped` | True when `NOCYCLE` skipped a child of this row |
| `p.Row` | The plain row, for a field whose name is in this list |

- **DL80 [brief]** A row used twice is visited twice, each time with its own
  parent, path and quantity. In one walk it is one object, so a change made at
  the first visit is there at the second [new].
- **DL81 [brief]** A row that is its own ancestor is `TREE_LOOP`. With `NOCYCLE`
  it is not visited again, and the row above it has `LoopSkipped` set.
- **DL82 [brief]** `DEPTH FIRST` is the default. `ORDER BY` sorts the children
  of each parent, by columns of the table, NULL first, and equal ones in key
  order. Without it, children come in key order [new]. `WALK` reads the rows below
  `x` when it starts, so a row that is moved or added during the walk does not
  change its course, and saving a visit whose row someone changed since is
  `DOT_ROW_CHANGED` [new].
- **DL83 [brief]** A walk that would go deeper than the limit stops with
  `TREE_DEPTH`. The limit is the build vector `DOTTALK_DOT_MAX_TREE_DEPTH`, 1,000
  by default [new].
  Workspaces keep their own limit of 32 and relations of 24.
- **DL84 [new]** `Children()` of a row gives visits too, so a recursive method
  can read `p.Quantity`. A loop in the data then ends in `FUNC_DEPTH`. Each call
  reads the table, so on a large table give the parent column an index, or use
  `WALK`, which needs at most a few reads. A class with `TREE` has no other member
  named `Children`.

## 13. Transactions

- **DL85 [brief]** Only reaching `ENDTRANSACTION` commits. An error, `RETURN`,
  `EXIT` or `CONTINUE` that leaves the block rolls everything back.
- **DL86 [brief]** A transaction inside another is `DOT_TXN_NESTED`, also when
  the inner one is in a function that was called. The outer one then rolls back
  like after any error, unless a `TRY` inside it catches it.
  One that someone began at the prompt with `BEGIN` counts as well.
- **DL87 [brief]** `Save()` and `Delete()` inside a transaction belong to it. A new
  row can be saved again and deleted inside it, and has no number until the commit;
  afterwards the object shows it. After a rollback a row object keeps the values the
  program gave it and is otherwise as it was before, so `Save()` can be tried again
  [new].
- **DL88 [new]** An `INSERT`, `UPDATE` or `DELETE` line outside a transaction
  commits by itself. Inside one, a statement that is refused undoes itself and
  nothing else, so a program that catches the error can go on. A commit that is
  refused, for example because another program uses a table, rolls everything back,
  and `ENDTRANSACTION` throws the error.
- **DL89 [new]** A `DO` that runs a `.dts` inside a transaction is refused with
  `DOT_CONTEXT`. A script may contain `COMMIT`, which would break DL85. This is
  the reason the brief left `COMMAND` out.
- **DL90 [inherited]** A `SELECT` inside a transaction sees its unsaved changes, and
  no other program does. The brief called the opposite an engine gap; measured
  2027-01-01, SQLSEL has closed it.
- **DL112 [new]** A table is changed through one work area in a transaction. A
  workspace that was opened inside it and whose tables it changes cannot close before
  it ends (`DOT_TXN_WORKSPACE`), so such a `USING` goes around the transaction. If an
  error leaves such a workspace and a `TRY` inside the transaction catches it, the
  transaction is rolled back at once: every later statement that changes data, and
  `ENDTRANSACTION`, throw `DOT_TXN_WORKSPACE`.

## 14. DO, REQUIRE and crossing between the languages

- **DL91 [inherited]** `DO` finds the file as DotScript does (AIF-220). An
  ending other than `.prg` or `.dts`, or a path, needs quotes. In Dot a file that
  is not there is `DOT_FILE_MISSING`, one that is running already is
  `DOT_FILE_RUNNING`, and a 17th file inside 16 others is `DOT_FILE_LIMIT`.
- **DL92 [new]** A Dot program names what it accepts on its second line:
  `PARAMETERS year, dept`. The count is exact, as for a function. A `.prg` has
  no signature line to put them on.
- **DL93 [brief]** In DotScript, `WITH` outside quotes ends the file name of `DO`
  and `RUN`. Before Dot the whole rest of the line was the file name, so a name
  with ` WITH ` in it now needs quotes. `OUT` may follow the values. A call of a
  user function among the values is refused, as in other commands: store it with
  `VAR` first.
- **DL94 [brief]** Values that cross from DotScript are numbers, text, logicals,
  NULL and arrays of these. NIL arrives as NULL. Arrays are copied. Numbers of
  DotScript are doubles: a whole one arrives as an exact number, any other stays a
  double [new].
- **DL95 [new]** DotScript has no date value; it holds dates as eight digits of
  text. So a date arrives in Dot as text, and the program converts it with
  `CTOD()`. Dot does not guess, because eight digits can be an order number.
- **DL96 [new]** `DO ... WITH` is refused with `DOT_CROSSING` when the file it
  finds is DotScript: a `.dts`, or a `.prg` without the first line `DOT 1.0`. The
  language of the file decides, not its ending, and the script does not start.
  DotScript 1.0 has no way for a script to receive values, and Dot does not
  change DotScript.
- **DL97 [new]** Between two Dot programs every kind of value may be passed, and
  arrays and objects are shared as in a function call. An error that the called
  program does not catch goes on to the caller, with the file and line where it
  happened. If the check refuses the called file, that is its first error.
- **DL98 [brief]** An error in a called `.dts` is found by comparing
  `ERROR_GEN()` before and after. It arrives as an error with the id the script
  recorded, which is `ERROR_STATE("CODE")`, such as `0xC0050001`, when its last
  recorded error is not a mere warning. An error that Dot catches does not stop a
  calling script under `STOP_ON_ERROR`. This finds only errors that DotScript records. Measured: an unknown
  command and a failed `USE` are recorded, but a division by zero in `?`, a
  failed `VAR`, `GO` with no table and `DO` of a missing script are not. Dot
  cannot catch those until DotScript records them, which is item E4b of
  `DOTSCRIPT_ERROR_HANDLING_SPEC_V1.md`, planned for its version 2.
- **DL99 [new]** `REQUIRE "campus.prg"` loads the functions and classes of
  another Dot file. That file may contain definitions only (`DOT_CONTEXT`). Each
  file is loaded once, and two definitions of one name are `FUNC_NAME_CONFLICT`.
  It is found as `DO` finds one, from the folder of the file that requires it. It
  sees the globals of the program, but not the variables at the top of another
  file. Its errors carry its own name and line.

### From a menu or a button

- **DL126 [new]** An app of rows (a house app) runs a Dot function with the action
  `dot.run`, in a row of its menu table or on a button of a designed screen. The target
  is `<program>.<function>`, such as `students.honor_roll`. The program is
  `dot/students.prg` in the app's own folder, always: a row cannot name a file somewhere
  else. It holds functions and classes only, as for `REQUIRE` (DL99).
- **DL127 [new]** A parameter is named like a field, and gets that field of the row that
  is selected in the app, with the field's kind of value. An empty number or date is NULL.
  With no row selected, or no such field in the list, the function is not called.
- **DL128 [new]** The function runs in a DotTalk++ program of its own, over the app's data
  copy. The app lets go of its tables meanwhile, and reads its lists again after it. What
  the function prints, and a value it returns, are shown in a window. So is an error that
  it does not catch: a text that it threw is shown as it is, any other error with its file,
  line and id.
- **DL129 [new]** It is refused where the app does not hold the tables itself: with
  `-Server`, and on a web page. The app's `-Check` names a target that is not there.

## 15. For the owner

### Where this differs from the brief

| Brief | Here | Why |
| --- | --- | --- |
| Values cross from Dot to DotScript | Refused in version 1 (DL96) | A `.dts` has no way to receive them |
| An error in a called script arrives as a Dot error | Only an error that DotScript records (DL98) | Measured: four of six failures tried were not recorded |
| Nothing about scripts inside a transaction | Refused (DL89) | A script can run `COMMIT` |
| Shared parts, no syntax | `TREE ... LINK` (DL78) | The quantity has to come from somewhere |
| `PROPERTY` only | `PROPERTY` and `DATA` (DL56) | One is worked out, the other is stored. One word for both would leave the reader guessing. `DATA` is Harbour's word |

### Choices

| # | Question | State |
| --- | --- | --- |
| 1 | May Dot convert text and numbers silently? | Ruled: no, `"a" + 1` is an error (DL17) |
| 2 | NULL in a program | Ruled: the same as SQL (DL23 to DL25) |
| 3 | Scope of variables | Ruled: "strict variable scoping like in c or pascal", "with a loosy goosy global policy" (DL33 to DL36, DL101 to DL104). "yes" to functions reading a variable declared at the top of the file. Globals are not shared with DotScript or the dot prompt (DL104). The word `PUBLIC` is a proposal |
| 4 | Who changes an object's `DATA` | Ruled: only its own methods (DL56) |
| 5 | How `?` prints a date | Ruled: an option, by preference (DL105). The order is a proposal |
| 6 | How a program asks for the length of an array | Proposal, built: `a.Count`, as a result has (DL30) |

### The first engine change is the first line (AIF-224)

Approved 2027-01-01. An engine without this check prints `Unknown command: DOT`
for a marked file and then runs every following line as DotScript, and a line
that is also a DotScript command acts. With the check, `DO`, `RUN`, `TEST` and
`--script` refuse the file with `DOT_NOT_AVAILABLE` and run nothing in it. Only
a `.prg` is checked.

### What runs in the engine today (AIF-224)

| Part | State |
| --- | --- |
| The language by itself: variables, functions, loops, arrays, dates, NULL, `TRY`, built-ins, globals | Runs |
| `QUERY`, `FOR EACH` over a result, `USING WORKSPACE`, `OPEN TABLES` | Runs |
| `DO ... WITH`, `PARAMETERS`, and errors that cross to and from DotScript | Runs |
| Classes with one parent, `DATA`, `PROPERTY`, methods, `SUPER`, and `REQUIRE` | Runs |
| Workspace classes: `INHERITS Workspace`, `TABLES`, `USING WORKSPACE c = Campus()`, `c.Tables(...)` | Runs |
| Row classes: `FOR TABLE`, with `Find`, `All`, `New`, `Save` and `Delete` | Runs |
| Trees: `TREE`, `WALK`, `Children()` | Runs |
| `TRANSACTION`, and `INSERT`, `UPDATE` and `DELETE` lines | Runs |
| Memo objects, `r.Memo("NOTES")`, and `Agent("MERMAID").Run(...)` | Runs |
| Minidb objects: `Seal`, `MiniDB("name")`, `USING WORKSPACE m = db`, `WriteBack` | Runs |
| Menus and buttons of the house apps that run a Dot function: `dot.run` | Runs in the desktop apps |

Only a build of the DEVELOPMENT product includes Dot; every other build refuses
a Dot program with `DOT_NOT_AVAILABLE`.
`?` prints a date in the built-in form of DL105, because the options above it
are not in the engine yet. Two limits of queries today: every memo is copied,
without the budget of DL68, and SQLSEL itself drops blanks at the
start of a text that the select list works out, as in `SELECT UPPER(:name)`.
Two limits of row classes today: `Find` and `Save` read the whole table unless its
key has an index, and a build that traces indexes (`DOTTALK_INDEX_TRACE`, on unless
it is set to 0) prints a line for every row saved to an indexed table.
Two limits of transactions today: at most 10,000 changed rows of one table
(`DOTTALK_TABLE_BUFFER_MAX_CHANGES`), and a program that has a table open does not see
rows that another running engine adds to it until it opens the table again or adds a
row itself. The second holds for every `SELECT` in the engine.
A limit of memos today: a `SELECT` that joins tables gives the number of a memo and not
its text, here as at the prompt. Read the memo from one table.
The code is in `src/dot`; the engine core is not changed.

## 16. Error ids

Ids already in the catalog are reused as they are: `FUNC_DEPTH`,
`FUNC_PARAM_COUNT`, `FUNC_UNDEFINED`, `FUNC_REDEFINE_BUILTIN`,
`FUNC_NAME_CONFLICT`, `LOCAL_REDECLARED`,
`RETURN_OUTSIDE_FRAME`, `ARRAY_EXPECTED`, `ARRAY_INDEX_TYPE`,
`ARRAY_INDEX_RANGE`, `ARRAY_INTERMEDIATE_TYPE` and `ARRAY_CYCLE`.

New ids. They go into the same catalog, in all seven languages, when the step
that raises them is built:

| Id | Found | Template |
| --- | --- | --- |
| `DOT_VERSION` | check | `This engine runs DOT 1.0, not DOT {version}.` |
| `DOT_NOT_AVAILABLE` | check | `{file} is a Dot program, and this build does not include Dot.` |
| `DOT_SYNTAX` | check | `Not understood: {text}.` |
| `DOT_BLOCK` | check | `{opener} on line {line} is not closed; {closer} is missing.` |
| `DOT_NAME_UNKNOWN` | check | `{name} is not declared.` |
| `DOT_ASSIGN` | check | `The left side of = cannot be assigned.` |
| `DOT_LOOP_WORD` | check | `{word} is allowed only inside a loop.` |
| `DOT_CONTEXT` | both | `{word} is not allowed {context}.` |
| `DOT_CLASS_PARENT` | check | `{name} cannot inherit from {parent}.` |
| `DOT_OVERRIDE` | check | `{name} takes {actual} argument(s), but the method it replaces takes {expected}.` |
| `DOT_FIELD_CLASH` | run | `{name} is already a field of table {table}.` |
| `DOT_TYPE` | run | `{operation} does not work with {kinds}.` |
| `DOT_RANGE` | run | `{value} is out of range for {operation}.` |
| `DOT_NUMBER_RANGE` | run | `The exact result needs more than 38 digits.` |
| `DOT_DIVIDE_ZERO` | run | `Division by zero.` |
| `DOT_MEMBER` | run | `{kind} has no member named {name}.` |
| `DOT_MEMBER_AMBIGUOUS` | run | `More than one column is named {name}.` |
| `DOT_NULL_OBJECT` | run | `{name} was asked of NULL.` |
| `DOT_READ_ONLY` | run | `{name} cannot be changed.` |
| `DOT_ROW_CHANGED` | run | `This row of {table} was changed or deleted since it was read. Nothing was written.` |
| `DOT_CLOSED` | run | `{name} belongs to a workspace that is closed.` |
| `DOT_TXN_NESTED` | both | `A transaction is already open.` |
| `DOT_TXN_WORKSPACE` | run | `Workspace {name} cannot be closed: a transaction that is still open writes to its tables.` |
| `DOT_CROSSING` | run | `{what} cannot be passed between Dot and DotScript.` |
| `DOT_THROWN` | run | `{text}` |
| `DOT_FUNCTION` | run | `{name} failed: {reason}.` |
| `DOT_NESTING` | check | `More than {limit} levels are nested inside each other.` |
| `DOT_TABLE_MISSING` | run | `There is no table {table} in {folder}.` |
| `DOT_TABLE_MEMO_TWICE` | run | `{table} has memo fields and is open in another workspace, so it cannot be opened again. Close it there first.` |
| `DOT_OPEN_FAILED` | run | `{table} could not be opened: {reason}` |
| `DOT_WORKSPACE_LIMIT` | run | `No room for another workspace: at most {limit} may be nested, and one free work area is needed.` |
| `DOT_FILE_MISSING` | run | `There is no program or script {file}.` |
| `DOT_FILE_RUNNING` | run | `{file} is running already and cannot start itself again.` |
| `DOT_FILE_LIMIT` | run | `{file} cannot start: {limit} programs and scripts are running inside each other already.` |
| `DOT_NOT_MEMO` | run | `{name} is not a memo field.` |
| `DOT_AGENT_MISSING` | run | `There is no agent {name}.` |
| `DOT_AGENT` | run | `Agent {name} did not run: {reason}` |
| `DOT_MINIDB` | run | `Minidb {name}: {reason}` |
| `DOT_FILE_EXISTS` | run | `{file} is there already. Nothing was written.` |
| `DOT_TABLE_NOT_OPEN` | run | `{table} is not open in workspace {name}.` |
| `DOT_TABLE_NO_KEY` | run | `{table} has no primary key, and a class over a table needs one.` |
| `TREE_LOOP` | run | `The tree contains a loop: {path}.` |
| `TREE_DEPTH` | run | `The tree is deeper than the limit of {limit}.` |

"check" means found before the program runs.

## 17. Not in version 1

`COMMAND`, user-written interfaces, Dot code in a minidb, code blocks (`{|` stays
reserved), default or optional arguments, private methods, `FINALLY` (the blocks
close themselves), date-time arithmetic, and writing through a query result.
Also opening a memo in another program, and saving a session.

## 18. Tests

`conformance/CONFORMANCE.csv` lists every program with the build step it
belongs to, its expected result and the rules it covers.

| Kind | What must happen |
| --- | --- |
| run | The output equals `expected/<id>.out`, line for line |
| refuse | The check refuses the file with the listed ids and lines, and the program prints nothing |
| engine | Needs the real engine, such as two languages or a build without Dot. The steps are in the row |

`dot_model.py` is a small model of this reference in Python, with SQLite standing
in for the SQL engine. It is a check on this document, not a version of Dot: it
proves that the grammar parses the programs and that the rules give the expected
results. It proves nothing about x64base. ctest
`dottalkpp_dot_programs_cli_test` runs the same programs in the engine.

```text
python3 docs/maintenance/lanes/dot_language/conformance/dot_model.py
```

The programs stay out of `dottalkpp/data/scripts`, because `DO` would run them
as DotScript today.

## 19. Credits

The brief lists the sources of the ideas. New here: `DATA` for stored members
comes from Harbour and Clipper's class systems; `{^2027-01-31}` and `THROW` from
Visual FoxPro (Microsoft); the three-valued logic from SQL; and marking, not
returning, the row that closes a loop from Oracle's `NOCYCLE`. The array and
function rules are from DotScript, written by Derald; Grok (xAI) built them for
its version 1.0. No outside code is
copied.

## Change log

- 2027-01-01 PT: first draft for review.
- 2027-01-01 PT: owner answers on NULL, scope, globals, `DATA` and dates.
- 2027-01-01 PT: Grok (xAI) reviewed commit c65d0e64 (BBS thread 1566, posts
  3002 and 3008). It agreed with the rules it was asked about and found four
  gaps, now closed in DL44, DL96, DL98 and DL104.
- 2027-01-01 PT: owner accepted DL17 and DL104 ("agree and accept al").
- 2027-01-01 PT: changes found while building the first slice. DL43 uses
  `DOT_CONTEXT`, because the text of `FUNC_CALL_CONTEXT` speaks of a user
  function, and names `ISNULL`. DL21 says what a date plus 0.5 is. DL106 and
  DL107 are new, with `DOT_FUNCTION`, `DOT_NESTING` and `DOT_NOT_BUILT`.
- 2027-01-01 PT: added while building queries and workspaces: DL108, DL109, the
  code of an SQL error in DL53, and four error ids.
- 2027-01-01 PT: added while building `DO`: three error ids, and the details in
  DL91, DL93, DL94, DL97 and DL98.
- 2027-01-01 PT: added while building plain classes: DL110 and DL111, and how
  `REQUIRE` finds a file in DL99.
- 2027-01-01 PT: added while building workspace classes: `DOT_TABLE_NOT_OPEN`, and
  details in DL71, DL73 and DL74.
- 2027-01-01 PT: added while building row classes: `DOT_TABLE_NO_KEY`, the text of
  `DOT_ROW_CHANGED`, and details in DL61, DL62 and DL63.
- 2027-01-01 PT: added while building trees: details in DL77, DL80, DL82, DL83 and
  DL84, and `Count` of an array in DL30.
- 2027-01-01 PT: added while building transactions: DL112 with `DOT_TXN_WORKSPACE`, and
  details in DL86, DL87 and DL88. DL90 now says what the engine does. Nothing is refused
  as not built any more, so `DOT_NOT_BUILT` is gone.
- 2027-01-01 PT: added while building memo and agent objects (step 7): DL113 to DL118
  and three error ids. The brief let `r.NOTES` itself be the object; it stays a text, so
  that text works as in every other field.
- 2027-01-01 PT: DL63 now says what `Save()` does when the row cannot be read back. It
  reported an error for a row that was written, so a program that tried again wrote twice.
- 2027-01-01 PT: added while building minidb objects (step 7): DL119 to DL125 and two
  error ids.
- 2027-01-01 PT: added while building menu items and buttons (step 7): DL126 to DL129.
