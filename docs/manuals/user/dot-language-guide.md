# The Dot Language Guide

```yaml
page_id: USER-DOT-03
title: The Dot Language Guide
audience: writes real programs in Dot and wants to know exactly how each part behaves
status: DRAFT
last_verified: 2027-01-02
runtime_scope: Linux build of development, DEVELOPMENT product
lane: AIF-224
related_chapters: [USER-DOT-01, USER-DOT-02, USER-SQLSEL-01, DEV-06]
```

This guide explains all of Dot version 1: what each part does, what happens at its
edges, which errors it raises, and when to use it. It shows only what the engine
does today. What is not built is listed in [chapter 21](#21-what-dot-does-not-have).

There are four documents on Dot, and each has one job:

| Document | Read it |
| --- | --- |
| [Learn Dot](dot.md) | First. It teaches the language from the first line |
| This guide | To understand a part fully, before you rely on it |
| [Quick reference](dot-quick-reference.md) | To look something up. It holds the full lists of functions, limits and errors |
| [Language reference](../../maintenance/lanes/dot_language/DOT_LANGUAGE_REFERENCE_V1.md) | When you build or test Dot itself. It holds the numbered rules, DL1 and up |

Each chapter here ends with the numbers of the rules it explains. If this guide and
a rule ever disagree, the rule is right and the guide has a mistake.

Every example was run, and the box under it shows what it printed. The examples use
the three tables that the script `learn_dot.dts` makes; it is in
[Learn Dot, section 1](dot.md#1-before-you-start). Each chapter starts with those
tables as new, and its examples build on each other. The first line `DOT 1.0` is
left out of the examples, and it counts in the line numbers of the messages.

## Contents

1. [A program](#1-a-program)
2. [Values](#2-values)
3. [Expressions](#3-expressions)
4. [Variables](#4-variables)
5. [Arrays](#5-arrays)
6. [Decisions and loops](#6-decisions-and-loops)
7. [Functions](#7-functions)
8. [Errors](#8-errors)
9. [Classes and objects](#9-classes-and-objects)
10. [Queries](#10-queries)
11. [Rows as objects](#11-rows-as-objects)
12. [Memos](#12-memos)
13. [Changing tables and transactions](#13-changing-tables-and-transactions)
14. [Workspaces](#14-workspaces)
15. [Minidbs](#15-minidbs)
16. [Trees](#16-trees)
17. [Programs of several files](#17-programs-of-several-files)
18. [Agents](#18-agents)
19. [Dot in an app](#19-dot-in-an-app)
20. [A complete program](#20-a-complete-program)
21. [What Dot does not have](#21-what-dot-does-not-have)

## 1. A program

A Dot program is a text file whose name ends in `.prg` and whose very first line is
`DOT 1.0`. Nothing may stand above that line, not even an empty one. It may carry a
comment. The line decides everything: a `.prg` without it is a DotScript file and
runs as one. Dot never guesses.

A file has up to four parts, in this order:

```dot
DOT 1.0 && order.prg
PARAMETERS who
? Greet(who)

FUNCTION Greet(name)
    RETURN "Good day, " + name + "."
ENDFUNC
```

1. The first line.
2. `PARAMETERS`, if the program accepts values ([chapter 17](#17-programs-of-several-files)).
3. `REQUIRE`, for each file with shared definitions (also chapter 17).
4. Statements, functions and classes, in any order you like.

The statements run from top to bottom. Functions and classes do nothing by
themselves, wherever they stand.

```dotscript
DO order WITH "Ana"
```

```text
Good day, Ana.
```

### Checked first, then run

Dot reads the whole file before it runs the first line. It finds unclosed blocks,
names that do not exist, calls with the wrong number of values, and words in places
where they do not belong. If there is one such mistake, nothing runs and nothing is
changed. Several mistakes are listed together:

```dot
? "this would work"
LOCAL total = 5
? totl
? Average(total)
EXIT
```

```text
DOT: example.prg:4: error DOT_NAME_UNKNOWN: TOTL is not declared.
DOT: example.prg:5: error FUNC_UNDEFINED: No function named AVERAGE is defined.
DOT: example.prg:6: error DOT_LOOP_WORD: EXIT is allowed only inside a loop.
```

A line that Dot cannot read at all (`DOT_SYNTAX`) ends the check there, so you see
that one mistake and nothing after it.

The check does not know the kinds of your values or the fields of your tables. Those
mistakes show when the line runs.

### Lines, comments and names

- One statement stands on one line. A `;` at the end of a line continues it on the
  next.
- `&&` starts a comment, anywhere outside quotes. The comment signs `//` and `#` of
  DotScript are not comments in Dot.
- Large and small letters are the same, in the words of Dot and in your names.
- Words are written in full. xBase shortcuts such as `REPL` for `REPLACE` do not
  exist.
- A name starts with a letter or `_` and goes on with letters, digits and `_`.

Some words are reserved: you cannot use them as names of your own. The
[quick reference](dot-quick-reference.md#1-file-and-lines) lists them. `OPEN`, `EXIT`
and `QUERY` are the ones people meet by accident. After a dot every word is allowed,
so a field called `CLASS` is simply `r.CLASS`.

A line that starts with `INSERT`, `UPDATE` or `DELETE` is SQL to its end, and so is
everything between `QUERY` and `ENDQUERY`.

Blocks are closed by their own word: `IF` by `ENDIF`, `FOR` by `ENDFOR`. When one is
missing, the message names the line where the block was opened, not the end of the
file:

```dot
LOCAL n = 1
IF n = 1
    ? "one"
```

```text
DOT: example.prg:3: error DOT_BLOCK: IF on line 3 is not closed; ENDIF is missing.
```

### Which engine runs it

Dot is part of the DEVELOPMENT product. Another build refuses the file with
`DOT_NOT_AVAILABLE`, and a first line with another version, such as `DOT 2.0`, gives
`DOT_VERSION`. Both happen before anything runs.

Rules: DL1 to DL11, DL13.

## 2. Values

### Numbers

A number is exact or floating. What you write in a program is exact, and so are the
values of fields of type `N`, `F`, `I` and `Y`. `+`, `-` and `*` on exact numbers
give an exact result of up to 38 digits. That is why money adds up:

```dot
? 0.1 + 0.2 = 0.3
? 19.99 * 3
? 12345678901234567890 * 1000000001
TRY
    ? 99999999999999999999999999999999999999 + 1
CATCH err
    ? err.Code
ENDTRY
```

```text
.T.
59.97
12345678913580246791234567890
DOT_NUMBER_RANGE
```

Division gives a floating number, and so do functions such as `SQRT` and fields of
type `B`. A floating number in a calculation makes its result floating. Two floating
numbers count as equal when they differ by less than 0.000000001. To get back to
exact cents, use `ROUND`:

```dot
LOCAL third = 10 / 3
? third, ROUND(third, 2), ROUND(third, 2) * 3
TRY
    ? 1 / 0
CATCH err
    ? err.Code
ENDTRY
```

```text
3.3333333333 3.33 9.99
DOT_DIVIDE_ZERO
```

`?` prints a number without zeros at its end, so `3.50` prints as `3.5`. For a fixed
form use `STR(n, width, decimals)` or `TRANSFORM`:

```dot
? 3.50, LTRIM(STR(3.5, 10, 2)), TRANSFORM(1234567.5, "9,999,999.99")
```

```text
3.5 3.50 1,234,567.50
```

### Text

Text stands between double or single quotes. Write a quote inside text by doubling
it, or use the other kind outside. Text has no fixed length. `+` joins two texts.

Text compares letter by letter, and large and small letters differ. The blanks that
fill up a `C` field are not part of its value, so there is no need for `TRIM` after
reading one.

```dot
? "He said ""no""", 'it is "no"'
? "abc" = "ABC", UPPER("abc") = "ABC", "Ana" < "Ben"
```

```text
He said "no" it is "no"
.F. .T. .T.
```

`?` prints its values with one blank between them, and `?` alone prints an empty line.

### True and false

A logical value is written `TRUE` or `FALSE`, or `.T.` and `.F.` as in xBase. It
prints as `.T.` or `.F.`. Every comparison gives one.

### Dates

A date is written `{^2027-01-31}`. A date plus or minus a whole number is a date; one
date minus another is a number of days.

```dot
LOCAL due = {^2027-01-31} + 30
? due, due - {^2027-01-31}, CDOW(due)
? GOMONTH({^2027-01-31}, 1), {^2027-02-01} > {^2027-01-31}
TRY
    ? {^2027-01-31} + 0.5
CATCH err
    ? err.Code
ENDTRY
```

```text
2027-03-02 30 Tuesday
2027-02-28 .T.
DOT_RANGE
```

A date that does not exist, such as `{^2027-02-30}`, is refused by the check. Dates
run from year 1 to year 9999. `?` prints a date as `2027-01-31`; settings for another
form do not reach Dot yet.

A date with a time is written `{^2027-01-31 14:30:00}`. You can store it, compare it
and print it. Version 1 does no arithmetic with it.

### Text stays text

Dot does not convert one kind into another behind your back. In DotScript `"a" + 1`
gives `a1`; in Dot it is an error, and so is comparing a text with a number. Text
that looks like a date is still text.

```dot
TRY
    ? "Invoice " + 17
CATCH err
    ? err.Message
ENDTRY
? "Invoice " + LTRIM(STR(17))
? VAL("12.50") + 1, CTOD("2027-01-31") + 1, DTOC({^2027-01-31}, 1) + "!"
```

```text
+ does not work with text and number.
Invoice 17
13.5 2027-02-01 2027-01-31!
```

| From | To | Use |
| --- | --- | --- |
| Number | Text | `STR`, `TRANSFORM` |
| Text | Number | `VAL`. Text that is no number gives 0 |
| Date | Text | `DTOC(d, 1)` for `2027-01-31`, `DTOC(d)` or `DTOS(d)` for `20270131` |
| Text | Date | `CTOD`, from either form |

### NULL

`NULL` means that a value is not known. It is not zero, not blank and not false. A
variable without a value holds it, and so does a field without a value or a column of
an outer join that found no match.

Dot treats it as SQL does. A calculation or a comparison with `NULL` gives `NULL`.
That has one consequence to remember: `x = NULL` is never true. Ask `x IS NULL` or
`x IS NOT NULL`.

```dot
LOCAL grade
? grade + 1, grade = NULL, grade <> "A", grade IS NULL
IF grade <> "A"
    ? "not an A"
ELSE
    ? "not known to be something else"
ENDIF
```

```text
.NULL. .NULL. .NULL. .T.
not known to be something else
```

`AND` and `OR` can still answer when one side is unknown: `FALSE AND NULL` is false
whatever the unknown side is, and `TRUE OR NULL` is true. In all other cases the
answer is `NULL`. `IF`, `ELSEIF` and `WHILE` run only on true, so an unknown
condition goes to `ELSE`.

Most built-in functions give `NULL` when they are handed `NULL`. To put something in
its place, use `NVL(value, other)` or `COALESCE(a, b, c, ...)`.

A blank text is a known value. `"" IS NULL` is false.

Rules: DL14 to DL26, DL105.

## 3. Expressions

The signs bind in this order, the tightest first: member, call and index; the sign of
a number; `*` and `/`; `+` and `-`; comparisons; `NOT`; `AND`; `OR`. Parentheses
change it. The table is in the
[quick reference](dot-quick-reference.md#3-operators).

Three things differ from other languages:

- **`NOT` is weak.** `NOT a = b` means `NOT (a = b)`.
- **Comparisons do not chain.** `1 < x < 5` is refused. Write `1 < x AND x < 5`, or
  `BETWEEN(x, 1, 5)`, which includes both ends and takes numbers only.
- **`=` is two things.** At the start of a statement it assigns; inside an expression
  it compares. So `a = b = c` stores in `a` whether `b` equals `c`.

```dot
LOCAL a = 5, same
same = a = 5
? same, NOT a = 5, BETWEEN(a, 1, 5)
```

```text
.T. .F. .T.
```

`AND` and `OR` stop as soon as the answer is known, from left to right. The rest does
not run. That makes this a safe test, because the division never happens when `n` is
zero:

```dot
LOCAL n = 0
IF n <> 0 AND 100 / n > 5
    ? "large"
ELSE
    ? "small, or nothing to divide"
ENDIF
? TRUE OR Loud()

FUNCTION Loud()
    ? "this runs only when it is needed"
    RETURN TRUE
ENDFUNC
```

```text
small, or nothing to divide
.T.
```

What stands on the left of an assignment is a variable, a member of an object or an
element of an array. Anything else is `DOT_ASSIGN`.

Rules: DL13, DL24, DL27 to DL29.

## 4. Variables

A variable exists only after you declare it. Any other use of the name is
`DOT_NAME_UNKNOWN`, found before the program runs, so a typing mistake can never make
a second variable.

### LOCAL

`LOCAL` declares a variable from that line to the end of the block it is in. Blocks
are the bodies of functions, loops, `IF`, `TRY` and so on.

```dot
LOCAL total = 0
FOR i = 1 TO 3
    LOCAL square = i * i
    total = total + square
ENDFOR
? total
? square
```

```text
DOT: example.prg:8: error DOT_NAME_UNKNOWN: SQUARE is not declared.
```

The total was not printed, because the check finds the mistake in the last line before
anything runs. `square` is gone after `ENDFOR`.

Each time the line `LOCAL x` runs, `x` starts as `NULL` again. Inside one function, a
name cannot be declared a second time while the first is still seen
(`LOCAL_REDECLARED`).

A variable holds any kind of value, and may hold another kind later.

### File level

A `LOCAL` at the top of the file, outside every block, can be read and changed by all
functions and methods of that file. It starts to have its value when its line runs; a
function that runs earlier finds `NULL`.

A function may use the same name for a parameter or a local of its own. That hides
the one of the file, inside the function only.

```dot
LOCAL rate = 0.2
? Tax(100), Hidden(0.5), rate
rate = 0.25
? Tax(100)

FUNCTION Tax(amount)
    RETURN amount * rate
ENDFUNC

FUNCTION Hidden(rate)
    rate = rate + 1
    RETURN rate
ENDFUNC
```

```text
20 1.5 0.2
25
```

### PUBLIC

`PUBLIC` declares a global: one variable for the whole program, in all its files,
also above the line where it stands. It is `NULL` until a line gives it a value. The
same global may be declared more than once.

One name cannot be both a file-level `LOCAL` and a `PUBLIC`.

Use a global for what really belongs to the whole program, such as the person who is
signed in. Hand everything else to functions as a value. A function that depends only
on its values is easier to test and to use again.

### What stays outside

A program sees no variable of whoever started it: not those of the dot prompt, not a
DotScript `$name`, not those of another Dot program. Its own variables end with it.
Values go in and out only through `WITH` ([chapter 17](#17-programs-of-several-files)).

A bare name is never a field of a table either. Fields are always asked of an object,
as in `p.NAME`. A new column in a table can therefore never change what an old
program means.

Rules: DL33 to DL38, DL100 to DL104.

## 5. Arrays

An array is a list of values, written in braces. The first element has number 1. The
elements may be of any kind, also arrays.

```dot
LOCAL week = {"Mon", "Tue", "Wed"}
? week.Count, week[1], week[week.Count]
week[2] = "Tuesday"
LOCAL grid = {{1, 2, 3}, {4, 5, 6}}
? week[2], grid[2, 3], grid[2][3], grid[1].Count
TRY
    week[4] = "Thu"
CATCH err
    ? err.Code, err.Message
ENDTRY
```

```text
3 Mon Wed
Tuesday 6 6 3
ARRAY_INDEX_RANGE Array index 4 is outside the valid range 1..3.
```

`grid[2, 3]` and `grid[2][3]` mean the same. An array keeps the size it was made with;
version 1 cannot add an element. When you do not know the number of items beforehand,
use a small list class, such as the one in [chapter 9](#a-list-that-grows), or a table.

### Shared, not copied

After `b = a`, both names mean the same array. A function that gets an array can
change it for its caller. To keep the old values, copy the elements yourself.

`=` between two arrays compares what is in them, element by element:

```dot
LOCAL a = {1, 2}, b = a, c = {1, 2}
b[1] = 9
? a[1], a = c
c[1] = 9
? a = c
TRY
    a[1] = a
CATCH err
    ? err.Code
ENDTRY
```

```text
9 .F.
.T.
ARRAY_CYCLE
```

An array cannot contain itself, directly or through another one (`ARRAY_CYCLE`).

Rules: DL30, DL31.

## 6. Decisions and loops

### IF

`IF` takes a condition that is true, false or `NULL`. A number or a text is not a
condition: `IF 1` is `DOT_TYPE`. There may be any number of `ELSEIF` parts, and the
first true one runs. There is no `CASE`.

### FOR

`FOR i = 1 TO 10` counts with both ends included. `STEP` sets another step, which
may be negative or have decimals. The start, the end and the step are worked out once, before
the first pass. A loop whose start is already past its end does not run at all.

```dot
FOR x = 1 TO 2 STEP 0.5
    ? x
ENDFOR
FOR i = 5 TO 1
    ? "never"
ENDFOR
TRY
    FOR i = 1 TO 3 STEP 0
    ENDFOR
CATCH err
    ? err.Code
ENDTRY
```

```text
1
1.5
2
DOT_RANGE
```

### FOR EACH

`FOR EACH x IN list` goes through an array, a query result or the children of a row.
An empty list means no pass. `NULL` is not an empty list; it is `DOT_TYPE`, so a
mistake does not look like "nothing found".

### WHILE

`WHILE` repeats as long as its condition is true. It does nothing else. DotScript's
`WHILE` also moves to the next record on each pass; Dot's does not, because Dot has no
current record.

### EXIT and CONTINUE

`EXIT` leaves the nearest loop, and `CONTINUE` starts its next pass. `WALK`
([chapter 16](#16-trees)) counts as a loop. Outside one, both words are
`DOT_LOOP_WORD`. To leave two loops at once, put them in a function and use `RETURN`:

```dot
LOCAL p = FirstPair(12)
? p[1], p[2], FirstPair(13) IS NULL

FUNCTION FirstPair(product)
    FOR a = 2 TO 9
        FOR b = 2 TO 9
            IF a * b = product
                RETURN {a, b}
            ENDIF
        ENDFOR
    ENDFOR
ENDFUNC
```

```text
2 6 .T.
```

Rules: DL10, DL25, DL45 to DL48.

## 7. Functions

`FUNCTION Name(a, b)` up to `ENDFUNC`. It may stand anywhere in the file outside
another block, also below the lines that use it.

- **The number of values is exact.** A call with one too few or too many is
  `FUNC_PARAM_COUNT`, found by the check. There are no optional values. Hand over
  `NULL` and test for it.
- **Values are worked out once, from left to right.**
- **Simple values are copied.** Changing a parameter does not change the caller's
  variable. Arrays and objects are shared, as in [chapter 5](#5-arrays).
- **`RETURN` ends the function** and gives its value. Without a value, or at
  `ENDFUNC`, the result is `NULL`.
- **A function may call itself.** 1,000 calls may be open at once, those of DotScript
  counted in. One more is `FUNC_DEPTH`, which the program can catch.

```dot
LOCAL n = 1, list = {1}
Change(n, list)
? n, list[1]
? Factorial(20)
TRY
    Forever(1)
CATCH err
    ? err.Code
ENDTRY

FUNCTION Change(x, a)
    x = 99
    a[1] = 99
ENDFUNC

FUNCTION Factorial(k)
    IF k <= 1
        RETURN 1
    ENDIF
    RETURN k * Factorial(k - 1)
ENDFUNC

FUNCTION Forever(x)
    RETURN Forever(x + 1)
ENDFUNC
```

```text
1 99
2432902008176640000
FUNC_DEPTH
```

`RETURN` at the top of the file ends the program. It cannot carry a value there
(`RETURN_OUTSIDE_FRAME`).

A name directly followed by `(` is always a function or a class. So a variable and a
function may have the same name. A variable and a class may not
(`FUNC_NAME_CONFLICT`), because `Pupil.Find(1)` would then have two meanings.

```dot
LOCAL area = Area(3)
? area

FUNCTION Area(side)
    RETURN side * side
ENDFUNC
```

```text
9
```

Functions of a program exist only while it runs. They do not stay behind in the
session, as functions of DotScript do.

### Built-in functions

The [quick reference](dot-quick-reference.md#18-built-in-functions) lists all of them
with examples. You cannot define one of your own with the same name
(`FUNC_REDEFINE_BUILTIN`).

When a built-in gets a value of a kind it does not take, the error is `DOT_TYPE`.
When it refuses a value for another reason, it is `DOT_FUNCTION`. With a few
exceptions, which exist to handle it, a built-in that is handed `NULL` gives `NULL`.

The functions that ask about a current record, such as `RECNO()` and `EOF()`, are
refused with `DOT_CONTEXT`.

### How deep a program may go

Blocks, brackets and signs may stand 64 deep inside each other, and so may the links
of one chain such as `a[1].b(2)`. Beyond that the check says `DOT_NESTING`. A long
sum or a long list is not deep.

Rules: DL39 to DL44, DL106, DL107.

## 8. Errors

When something goes wrong, Dot stops what it is doing and looks for the nearest `TRY`
around it, also in the functions that called this one. Its `CATCH` block runs, and the
program goes on after `ENDTRY`. If there is none, the program ends with one line:

```dot
? "before"
Divide(1, 0)
? "after"

FUNCTION Divide(a, b)
    RETURN a / b
ENDFUNC
```

```text
before
DOT: example.prg:7: error DOT_DIVIDE_ZERO: Division by zero.
```

The line names the file, the line where it happened, the code and the message. A
DotScript file that started the program then sees the error too, so its
`STOP_ON_ERROR` works.

### The caught error

`CATCH err` gives you an object. `err.Code` is the same in every language; compare
with that. `err.Message` is for people, in the language of the session. `err.File` and
`err.Line` say where.

### Errors of your own

`THROW "text"` raises an error with the code `DOT_THROWN`. `THROW "text", "CODE"`
gives it a code of its own. `THROW err` sends a caught error on, with its first code,
file and line.

The habit to form: catch what you can handle, and send the rest on.

```dot
? Price("apple")
? Price("car")
? Price(3)

FUNCTION Price(what)
    TRY
        RETURN Look(what)
    CATCH err
        IF err.Code = "NO_PRICE"
            RETURN "ask at the desk"
        ENDIF
        THROW err
    ENDTRY
ENDFUNC

FUNCTION Look(what)
    IF what + "" = "apple"
        RETURN 0.5
    ENDIF
    THROW "No price for " + what, "NO_PRICE"
ENDFUNC
```

```text
0.5
ask at the desk
DOT: example.prg:18: error DOT_TYPE: + does not work with number and text.
```

The third call is a mistake in the program, not a missing price. Because `Price` sends
it on, the message shows the true line.

### What is cleaned up

An error closes the blocks it leaves, the innermost first. A transaction is undone,
and a temporary workspace is closed. `RETURN`, `EXIT` and `CONTINUE` do the same. That
is why Dot has no `FINALLY`.

### Codes from the engine and from SQL

Errors that the engine already had keep their code. An error of SQL is `SQL_` and the
five characters of its SQLSTATE, such as `SQL_42S02` for a table that is not open or
`SQL_23000` for a rule of the table that was broken. All codes of Dot are in the
[quick reference](dot-quick-reference.md#20-all-errors).

Rules: DL49 to DL53.

## 9. Classes and objects

A class describes a kind of object: what it stores and what it can do.

```dot
CLASS Counter
    DATA Count = 0
    DATA Step
    PROPERTY Next = THIS.Count + THIS.Step

    METHOD INIT(step)
        THIS.Step = step
    ENDMETHOD

    METHOD Click()
        THIS.Count = THIS.Next
        RETURN THIS.Count
    ENDMETHOD
ENDCLASS

LOCAL c = Counter(5)
c.Click()
? c.Click(), c.Count, c.Next
? c
TRY
    c.Count = 0
CATCH err
    ? err.Code, err.Message
ENDTRY
TRY
    ? c.Speed
CATCH err
    ? err.Code, err.Message
ENDTRY
```

```text
10 10 15
{Counter}
DOT_READ_ONLY COUNT cannot be changed.
DOT_MEMBER Counter has no member named SPEED.
```

### Members

- **`DATA`** is stored in each object. Its starting value is worked out anew for every
  object, so two objects never share an array by accident. Without one it is `NULL`.
  Everybody may read it. Only the object's own methods may change it, through `THIS`.
  Anyone else gets `DOT_READ_ONLY`.
- **`PROPERTY`** is worked out each time it is read and cannot be assigned. Use it for
  what follows from other values, so that it can never be out of date.
- **`METHOD`** is a function of the object. Inside it, `THIS` is the object. A member
  is always written with `THIS.` in front.

`THIS` outside a class is `DOT_CONTEXT`. One name is one member: a method cannot have
the name of a `DATA`.

### Making one

`Counter(5)` makes an object and then runs its method `INIT` with those values. A
class without `INIT` takes no values. There is no word for destroying an object: it is
freed when nothing uses it any more, also when objects point at each other.

Objects are shared like arrays. After `d = c` both names mean the same object, and
`d = c` inside a condition asks exactly that.

### Inheriting

`CLASS B INHERITS A` takes over every member of `A`. A class has one parent at most.
`B` may then

- add members,
- give a `DATA` of the parent another starting value,
- replace a `PROPERTY`,
- replace a `METHOD`. It must take the same number of values (`DOT_OVERRIDE`), so that
  whoever calls it need not know which class the object has. `INIT` is the exception.

`SUPER.Name(...)` calls the parent's version. A replaced method is used everywhere,
also by the parent's own methods:

```dot
CLASS Report
    DATA Lines = 0
    METHOD Title()
        RETURN "Report"
    ENDMETHOD
    METHOD Print(rows)
        ? "== " + THIS.Title() + " =="
        FOR EACH r IN rows
            ? THIS.Line(r)
            THIS.Lines = THIS.Lines + 1
        ENDFOR
    ENDMETHOD
    METHOD Line(r)
        RETURN r
    ENDMETHOD
ENDCLASS

CLASS Shouted INHERITS Report
    METHOD Title()
        RETURN UPPER(SUPER.Title())
    ENDMETHOD
    METHOD Line(r)
        RETURN UPPER(r) + "!"
    ENDMETHOD
ENDCLASS

LOCAL r = Shouted()
r.Print({"one", "two"})
? r.Lines
```

```text
== REPORT ==
ONE!
TWO!
2
```

`Print` is written once, and the smaller class changes only what differs. That is the
main use of inheritance. If a class only needs the help of another one, keep an object
of it in a `DATA` instead.

A loop of parents, or a parent that does not exist, is `DOT_CLASS_PARENT`.

### A list that grows

Arrays keep their size, but objects can hold on to each other. This list has no limit,
and two small classes are all it takes:

```dot
CLASS List
    DATA Count = 0
    DATA First
    DATA Last
    METHOD Add(value)
        LOCAL new = Link(value)
        IF THIS.Count = 0
            THIS.First = new
        ELSE
            THIS.Last.Follow(new)
        ENDIF
        THIS.Last = new
        THIS.Count = THIS.Count + 1
    ENDMETHOD
ENDCLASS

CLASS Link
    DATA Value
    DATA Next
    METHOD INIT(value)
        THIS.Value = value
    ENDMETHOD
    METHOD Follow(other)
        THIS.Next = other
    ENDMETHOD
ENDCLASS

LOCAL found = List()
FOR i = 1 TO 20
    IF INT(SQRT(i)) * INT(SQRT(i)) = i
        found.Add(i)
    ENDIF
ENDFOR
? found.Count, "square numbers"
LOCAL at = found.First
WHILE at IS NOT NULL
    ? at.Value
    at = at.Next
ENDWHILE
```

```text
4 square numbers
1
4
9
16
```

`Follow` is there because only an object itself may change its `DATA`: the list asks the
link to do it.

### NULL is not an object

Asking a member of `NULL` is `DOT_NULL_OBJECT`. It is the most common error around
`Find`, because a row that is not there is `NULL`. Test with `IS NULL` first.

Two classes have a special parent or table: a class over a table
([chapter 11](#11-rows-as-objects)) and a workspace class
([chapter 14](#14-workspaces)). All the rules above hold for them too.

Rules: DL32, DL54 to DL60, DL110, DL111.

## 10. Queries

`QUERY` runs one `SELECT` and gives its result as a value. What the SQL itself can do
is in [SQLsel](sqlsel.md).

```dot
LOCAL marks
USING WORKSPACE Term
    OPEN TABLES PUPILS, MARKS
    marks = QUERY
        SELECT P.NAME, COUNT(M.ID) AS HOW_MANY
        FROM PUPILS P LEFT JOIN MARKS M ON M.PUPIL_ID = P.ID
        GROUP BY P.NAME
        ORDER BY P.NAME
    ENDQUERY
ENDUSING
? marks.Count, marks.Columns[1], marks.Columns[2]
FOR EACH m IN marks
    ? m.NAME, m.HOW_MANY
ENDFOR
```

```text
3 NAME HOW_MANY
Ana Reyes 2
Ben O'Hara 1
Cara Lind 0
```

### A finished copy

The result is complete when the line has run, and it is held in memory. Nothing that
happens to the tables afterwards changes it, and it outlives the workspace it came
from. It cannot be changed (`DOT_READ_ONLY`). To change a row, use an object of
[chapter 11](#11-rows-as-objects) or SQL.

Because the whole result is in memory, let SQL do the choosing and adding up. Ask for
the rows you need, not for the table.

| Ask | Gives |
| --- | --- |
| `q.Count` | The number of rows |
| `q.Columns` | An array of the column names |
| `q.Row(3)` | One row; `ARRAY_INDEX_RANGE` if there is no such row |
| `q.First()` | The first row, or `NULL` |
| `FOR EACH r IN q` | Every row, in the order of the query |

### Where the tables come from

`SELECT` sees the tables that are open in the current workspace. If you run a program
at the prompt with `PUPILS` open, a query finds it. A program that should work for
anyone opens its own tables in `USING WORKSPACE`, as above. A table that is not open is
`SQL_42S02`.

### Values in the SQL

`:name` hands over the value of a variable. The value is never pasted into the text of
the statement, so a quote in it cannot break or change the SQL. It works only for a
variable, not for an expression such as `:p.NAME`; put that in a `LOCAL` first. Inside
quotes, `':name'` is plain text.

```dot
? Older({^2005-01-01}).Count, Named("x' OR 'a' = 'a").Count

FUNCTION Older(than)
    USING WORKSPACE Term
        OPEN TABLES PUPILS
        RETURN QUERY
            SELECT NAME FROM PUPILS WHERE BORN < :than
        ENDQUERY
    ENDUSING
ENDFUNC

FUNCTION Named(name)
    USING WORKSPACE Term
        OPEN TABLES PUPILS
        RETURN QUERY
            SELECT NAME FROM PUPILS WHERE NAME = :name
        ENDQUERY
    ENDUSING
ENDFUNC
```

```text
1 0
```

### Columns

`r.NAME` reads a column. If two columns of the result have that name, Dot does not
pick one: it is `DOT_MEMBER_AMBIGUOUS`. Ask `r.Value("M.ID")` with the full name, or
give the column a name of its own with `AS` in the query.

A value has the kind of its column. `N`, `F`, `I` and `Y` are exact, `B` is floating, a
blank date is `NULL`, and text comes without the blanks at its end. A number that SQL
worked out as floating stays floating unless it is whole.

SQL and Dot compare text differently: SQL ignores large and small letters, and `=` in
Dot does not.

Two limits of today: a `SELECT` that joins tables gives the number of a memo and not
its text, and a text that the select list works out loses the blanks at its start.

Rules: DL12, DL53, DL65 to DL69, DL108.

## 11. Rows as objects

`CLASS Pupil FOR TABLE PUPILS` makes every row of the table an object. The class gets
its fields, their kinds, the key, the defaults and the rules from the table itself. You
write only what is new.

The table needs a declared primary key; without one it is `DOT_TABLE_NO_KEY`. It is the
table of that name in the current workspace. If it is not open there, Dot opens it in
the DBF folder and closes it again when the block or the program ends.

```dot
CLASS Pupil FOR TABLE PUPILS
    PROPERTY Age = INT(({^2027-01-01} - THIS.BORN) / 365.25)
    METHOD Praise()
        RETURN THIS.NAME + " has a GPA of " + LTRIM(STR(THIS.GPA, 5, 2))
    ENDMETHOD
ENDCLASS

LOCAL ana = Pupil.Find(1)
? ana.NAME, ana.Age
? ana.Praise()
? Pupil.All().Count, Pupil.Find(7) IS NULL
```

```text
Ana Reyes 21
Ana Reyes has a GPA of 3.80
3 .T.
```

### Finding rows

- `Pupil.Find(key)` gives one row or `NULL`. For a key of several fields, give the
  values in the order of the key: `Line.Find(2026, "A")`. A value of another kind than
  the field is `DOT_TYPE`. A text key is compared as `=` compares in Dot, so `"a"` does
  not find `"A"`.
- `Pupil.All()` gives every row in key order.
- For any other choice, ask SQL for the keys and then `Find` the rows you want to work
  with:

```dot
CLASS Pupil FOR TABLE PUPILS
ENDCLASS

LOCAL keys
USING WORKSPACE Term
    OPEN TABLES PUPILS
    keys = QUERY
        SELECT ID FROM PUPILS WHERE GPA >= 3.5 ORDER BY NAME
    ENDQUERY
ENDUSING
FOR EACH k IN keys
    LOCAL p = Pupil.Find(k.ID)
    p.NOTES = "Honors " + NVL(p.NOTES, "")
    p.Save()
ENDFOR
? Pupil.Find(1).NOTES
? Pupil.Find(2).NOTES
```

```text
Honors Plays chess
.NULL.
```

`Find` and `Save` read the whole table unless its key has an index. On a large table,
make one.

### Changing and saving

A row object is a copy. Assigning to a field changes the copy. `Save()` writes it, and
only the fields that you changed. Saving and deleting pass the same rules of the table
as every other program: a required field, a unique value, a check. A broken rule is an
error from SQL, and nothing is written.

```dot
CLASS Pupil FOR TABLE PUPILS
ENDCLASS

LOCAL p = Pupil.New()
? p.ID
TRY
    p.NAME = NULL
    p.Save()
CATCH err
    ? err.Code, err.Message
ENDTRY
TRY
    p.NAME = "A name that is longer than its field"
    p.Save()
CATCH err
    ? err.Code, err.Message
ENDTRY
p.NAME = "Dan Cole"
p.GPA = 3.1
p.Save()
? p.ID
p.Delete()
TRY
    p.Save()
CATCH err
    ? err.Code
ENDTRY
```

```text
.NULL.
SQL_23000 INSERT refused -- NAME: NULL cannot be stored in a field not declared NULL.
SQL_22001 INSERT refused -- value for 'NAME' exceeds its declared width 20.
4
DOT_ROW_CHANGED
```

`New()` gives an empty row with the defaults of the table. Be careful with fields that you
never give a value: `Save()` does not mention them, and the table then stores its default
or a blank, also in a field that may not be `NULL`. If a name must be there, check for it
in a `Save` of your own (below). The table gives it a number
at the first `Save()`, and the object then shows it. A deleted row can be neither saved
nor deleted again (`DOT_ROW_CHANGED`). `Delete()` before the first `Save()` is `DOT_CONTEXT`.

### When someone else was faster

Two people read the same row, and both change it. The second `Save()` would wipe out the
first change without anyone noticing. Dot prevents it: `Save()` locks the row, compares
it with what this object read, and writes only if nothing has changed. Otherwise it
writes nothing and raises `DOT_ROW_CHANGED`.

What to do then is your decision. Often it is to read the row again and repeat the
change:

```dot
CLASS Pupil FOR TABLE PUPILS
ENDCLASS

LOCAL old = Pupil.Find(2), other = Pupil.Find(2)
other.MAJOR = "LAW"
other.Save()
AddNote(old, "Called home")
? Pupil.Find(2).MAJOR, Pupil.Find(2).NOTES

FUNCTION AddNote(p, text)
    FOR tries = 1 TO 3
        TRY
            p.NOTES = text
            p.Save()
            RETURN
        CATCH err
            IF err.Code <> "DOT_ROW_CHANGED"
                THROW err
            ENDIF
            ? "changed by someone else, reading it again"
            p = Pupil.Find(p.ID)
        ENDTRY
    ENDFOR
    THROW "The row keeps changing."
ENDFUNC
```

```text
changed by someone else, reading it again
LAW Called home
```

If another program holds the row at that moment, the code is `SQL_HYT00` or
`SQL_40001`. Wait a little and try again.

### Your own members

A `DATA`, `PROPERTY` or `METHOD` cannot have the name of a field
(`DOT_FIELD_CLASH`). Such a class has no `INIT`, and `Pupil()` is refused: rows come
from `Find`, `All` and `New`.

You may write a `Save` or a `Delete` of your own, for a check that must always happen,
and call the built-in one with `SUPER.Save()`. Remember that SQL and other programs do
not pass through it. A rule that must hold for everyone belongs in the table.

Rules: DL61 to DL64.

## 12. Memos

A memo field holds text of any length, or any bytes: a picture, a PDF, a sound.
`p.NOTES` gives it as a text, which is all you need for notes.

`p.Memo("NOTES")` gives the same bytes as an object that knows what it is. It works on a
row object and on a row of a query result. A memo without a value gives `NULL`. A field
that is no memo is `DOT_NOT_MEMO`.

```dot
CLASS Pupil FOR TABLE PUPILS
ENDCLASS

LOCAL p = Pupil.Find(1)
p.NOTES = "Plays chess" + CHR(10) + "Sings alto" + CHR(10) + "Lives near the school"
p.Save()
LOCAL m = p.Memo("NOTES")
? m.Kind, m.Type, m.Size
? m.Lines().Count, m.Lines()[2], m.Find("school"), m.Find("SCHOOL")
p.NOTES = '{"chess": true}'
? p.Memo("NOTES").Kind, p.Memo("NOTES").Type
? Pupil.Find(2).Memo("NOTES") IS NULL
? m.Size
```

```text
TextMemo text/plain 44
3 Sings alto 3 0
StructuredTextMemo application/json
.T.
44
```

`Type` is read from the first bytes, because the table does not store it. `Kind` is a
coarser word for it. The [quick reference](dot-quick-reference.md#13-memos) lists the
kinds. `Text()`, `Lines()` and `Find()` exist for text only; on a picture they are
`DOT_MEMBER`. `Find` gives the number of the first line that contains the text, or 0.

The object is a copy. The last line above shows it: a later change of the row does not
change a memo that you hold.

To put a file into a memo, use `FILETOBLOB(path)`. To write a memo to a file, use
`BLOBTOFILE(value, path)`.

Rules: DL113 to DL115.

## 13. Changing tables and transactions

There are two ways to change a table: row objects, and SQL.

| Use | When |
| --- | --- |
| A row object | You work with one row, and care whether someone else changed it |
| `INSERT`, `UPDATE`, `DELETE` | You change many rows in one step |

The three SQL statements stand on a line of their own and take variables as `:name`.
Like a query, they need the table to be open. Outside a transaction each one counts as
soon as it has run.

### All or nothing

Between `TRANSACTION` and `ENDTRANSACTION` nothing counts until the end is reached. The
changes are then written together. If the block is left in any other way, by an error,
`RETURN`, `EXIT` or `CONTINUE`, all of it is undone. So there is no `COMMIT` and no
`ROLLBACK` in Dot, and none can be forgotten.

```dot
CLASS Pupil FOR TABLE PUPILS
ENDCLASS
CLASS Mark FOR TABLE MARKS
ENDCLASS

? Move(1, 3, FALSE), Mark.Find(1).PUPIL_ID
? Move(1, 3, TRUE), Mark.Find(1).PUPIL_ID, Pupil.Find(3).NOTES

FUNCTION Move(markid, pupilid, sure)
    TRANSACTION
        LOCAL m = Mark.Find(markid), p = Pupil.Find(pupilid)
        m.PUPIL_ID = pupilid
        m.Save()
        p.NOTES = "Got a mark that was filed wrong"
        p.Save()
        IF NOT sure
            RETURN "undone"
        ENDIF
    ENDTRANSACTION
    RETURN "done"
ENDFUNC
```

```text
undone 1
done 3 Got a mark that was filed wrong
```

### What it means for your objects

Inside the block your own queries and `Find` see the changes. No other program does.

A row object keeps the values you gave it when the transaction is undone, and it is
otherwise as it was before. You can call `Save()` again later.

A new row has no number until the transaction ends. Its key is `NULL` after `Save()`, so
rows that need that number cannot be saved in the same transaction. Save the first row
before it, and delete that row if the rest fails. [Learn Dot, section
11](dot.md#11-all-or-nothing) has an example.

### When a statement in it fails

A statement that is refused undoes only itself. If you catch that error inside the
block, the transaction goes on:

```dot
CLASS Mark FOR TABLE MARKS
ENDCLASS

TRANSACTION
    LOCAL m = Mark.Find(2)
    m.GRADE = "A"
    m.Save()
    TRY
        m = Mark.New()
        m.PUPIL_ID = NULL
        m.Save()
    CATCH err
        ? "refused:", err.Code
    ENDTRY
ENDTRANSACTION
? Mark.Find(2).GRADE, Mark.All().Count
```

```text
refused: SQL_23000
A 3
```

If the writing at the end is refused, for example because another program uses a table,
everything is undone and `ENDTRANSACTION` raises the error.

### What is not allowed inside

- Another transaction (`DOT_TXN_NESTED`), also in a function you call, and also when
  someone typed `BEGIN` at the prompt before.
- A DotScript file, `Seal`, `WriteBack` and an agent's `Run` (`DOT_CONTEXT`). They could
  do something that cannot be undone.
- Closing a workspace whose tables you changed in it (`DOT_TXN_WORKSPACE`). Put `USING`
  around the transaction, not inside it. If an error closes such a workspace, the
  transaction is undone at once, even when you catch that error inside it.
- Changing one table through two work areas.

Keep a transaction short. The rows it changes are locked for everyone else until it
ends. It may change at most 10,000 rows of one table.

Rules: DL85 to DL90, DL112.

## 14. Workspaces

A workspace is a set of open tables. At the prompt you have one. A program should not
depend on it or disturb it, so it opens one of its own.

```dot
USING WORKSPACE Term
    OPEN TABLES PUPILS, MARKS
    ? Term.Name, Term.Tables("MARKS").Name
    TRY
        Term.Tables("PCPARTS")
    CATCH err
        ? err.Code
    ENDTRY
ENDUSING
```

```text
TERM MARKS
DOT_TABLE_NOT_OPEN
```

The workspace is temporary. It is a child of the current one, it is not written to the
catalog, and it closes at `ENDUSING` however the block is left. You are then back where
you were, with the same tables and folders. `USING WORKSPACE Term UNDER Campus` takes
another open workspace as its parent. They nest up to 32 deep.

`OPEN TABLES` opens tables of the DBF folder and is allowed only inside `USING`. A table
that is already open in another workspace is opened a second time, which is fine, with
one exception: a table with memo fields cannot be (`DOT_TABLE_MEMO_TWICE`). Close it at
the prompt first.

### A workspace class

When the same tables and questions belong together, make them a class:

```dot
CLASS School INHERITS Workspace
    TABLES PUPILS, MARKS
    DATA Least

    METHOD INIT(least)
        THIS.Least = least
    ENDMETHOD

    METHOD Good()
        LOCAL least = THIS.Least
        RETURN QUERY
            SELECT NAME, GPA FROM PUPILS WHERE GPA >= :least ORDER BY GPA DESC
        ENDQUERY
    ENDMETHOD
ENDCLASS

CLASS MathSchool INHERITS School
    METHOD Good()
        RETURN QUERY
            SELECT NAME, GPA FROM PUPILS WHERE MAJOR = 'MATH'
        ENDQUERY
    ENDMETHOD
ENDCLASS

LOCAL kept, good
USING WORKSPACE s = School(3.5)
    good = s.Good()
    kept = s
ENDUSING
? good.Count, good.First().NAME
USING WORKSPACE s = MathSchool(0)
    ? s.Good().Count
ENDUSING
TRY
    kept.Good()
CATCH err
    ? err.Code
ENDTRY
TRY
    kept = School(3)
CATCH err
    ? err.Code
ENDTRY
```

```text
2 Ana Reyes
1
DOT_CLOSED
DOT_CONTEXT
```

- `TABLES` names what is opened, the parent's tables first. Then the starting values
  are worked out and `INIT` runs, all in the new workspace.
- A method of it always runs in its own workspace, even when it is called from inside
  another one. Afterwards the caller is back in its own.
- Such an object can be made only in a `USING` line. None can be left open by
  accident.
- After `ENDUSING` the object and its tables answer `DOT_CLOSED`. Results that you took
  out of it live on.

Inside a class, `Tables` and `Name` are there unless you define members with those
names.

Rules: DL70 to DL76, DL109.

## 15. Minidbs

A minidb is a whole workspace as one value: its tables, indexes, memos and rules. You
can keep it in a variable, store it in a field, save it by name, and open it again.

```dot
CLASS Pupil FOR TABLE PUPILS
ENDCLASS
CLASS School INHERITS Workspace
    TABLES PUPILS, MARKS
    METHOD Size()
        RETURN Pupil.All().Count
    ENDMETHOD
ENDCLASS

LOCAL db, smaller
USING WORKSPACE s = School()
    db = s.Seal()
ENDUSING
? db, db.Format, db.Tables.Count, db.Name = ""

USING WORKSPACE s = School.From(db)
    Pupil.Find(3).Delete()
    smaller = s.Seal()
    ? "inside:", s.Size()
ENDUSING
? "on disk:", Pupil.All().Count
USING WORKSPACE m = smaller
    ? "in the new one:", Pupil.All().Count
ENDUSING
```

```text
{MiniDB} MINIDB 1 2 .T.
inside: 2
on disk: 3
in the new one: 2
```

- **Packing.** `s.Seal()` packs the tables that are open in the workspace. A minidb
  never changes afterwards.
- **Opening.** `USING WORKSPACE m = db` opens it in memory. `School.From(db)` does the
  same and adds the methods of a class. `INIT` then runs without values.
- **Changing.** You can read and change the tables as usual. Nothing reaches the disk or
  the minidb: at `ENDUSING` the changes are gone, unless you sealed again or wrote them
  back.

That makes a minidb good for trying something out on real data, for a snapshot before a
risky change, and for handing a small database to someone.

### Keeping one

| Where | Write | Read |
| --- | --- | --- |
| In the workspace catalog | `s.Seal("campus_2027")` | `MiniDB("campus_2027")` |
| In a folder, as tables | `s.WriteBack("folder")` | As any tables |
| In a field of type `W` | `row.SNAP = db`, then `row.Save()` | `row.Memo("SNAP").AsDatabase()` |

A second `Seal` under the same name takes the place of the first, which stays in the
catalog as its earlier version. `WriteBack` writes tables, memos and rules, and not
indexes, which can be made again. A plain name is a folder in the DBF folder. It never
replaces a file: if one is there already, nothing is written (`DOT_FILE_EXISTS`).

```dotscript
CREATE X64 SNAPSHOTS (ID N(6,0), TITLE C(20), SNAP W NULL)
SET UNIQUE FIELD ID PRIMARY
CLOSE ALL
```

```dot
CLASS Snapshot FOR TABLE SNAPSHOTS
ENDCLASS
CLASS Pupil FOR TABLE PUPILS
ENDCLASS

LOCAL s = Snapshot.New()
USING WORKSPACE Term
    OPEN TABLES PUPILS
    s.SNAP = Term.Seal("pupils_january")
    Term.WriteBack("january")
    TRY
        Term.WriteBack("january")
    CATCH err
        ? err.Code
    ENDTRY
ENDUSING
s.TITLE = "Pupils, January"
s.Save()

USING WORKSPACE m = Snapshot.Find(1).Memo("SNAP").AsDatabase()
    ? Pupil.Find(1).NAME
ENDUSING
? MiniDB("pupils_january").Tables[1]
TRY
    MiniDB("nowhere")
CATCH err
    ? err.Code
ENDTRY
```

```text
DOT_FILE_EXISTS
Ana Reyes
PUPILS
DOT_MINIDB
```

Only a row object stores a minidb in a field, and SQL does not replace one that is
there. Add another row, or delete the old one.

Inside the block, `OPEN TABLES` finds the tables of the minidb and no others. Its tables
count against the memory budget of `WORKSPACE LOAD ... RAM`. `Seal` and `WriteBack` are
refused inside a transaction. Dot code that someone put inside a minidb is never run.

Rules: DL119 to DL125.

## 16. Trees

Folders in folders, parts of parts, an account under an account, a manager over a
manager: such data is a tree. SQL is awkward at it. Dot has it in the language.

### Each row names its parent

```dot
CLASS Part FOR TABLE PCPARTS
    TREE KEY ID PARENT PARENT_ID
ENDCLASS

WALK p FROM Part.Find(1)
    ? SPACE(p.Depth * 2) + p.NAME, p.Path
ENDWALK
WALK p FROM Part.Find(2)
    ? p.Depth, p.NAME, p.Parent() IS NULL
ENDWALK
```

```text
Computer 1
  Board 1/2
    Chip 1/2/4
  Case 1/3
0 Board .T.
1 Chip .F.
```

`TREE KEY ID PARENT PARENT_ID` says which column is the key and which names the parent.
A row whose parent is `NULL`, blank or zero is a root. The two columns must hold the same
kind of value. Subclasses inherit the line.

`WALK` visits the row you give it and everything below. Above that row nothing exists for
this walk, which is why `Board` has depth 0 in the second one.

### The order

`DEPTH FIRST`, the default, goes down a branch before it takes the next one: an
indented list. `BREADTH FIRST` takes level after level. `ORDER BY` sorts the children of
each parent by columns of the table, `NULL` first. Without it they come in key order.

### A visit

`p` in the loop is a visit: the row, together with its place in this walk. It has the
fields and methods of the row, and `Depth`, `Path`, `Parent()`, `Root()` and
`Children()`. Parents are visits too, so you can climb:

```dot
CLASS Part FOR TABLE PCPARTS
    TREE KEY ID PARENT PARENT_ID
ENDCLASS

WALK p FROM Part.Find(1)
    LOCAL names = p.NAME, up = p.Parent()
    WHILE up IS NOT NULL
        names = up.NAME + " > " + names
        up = up.Parent()
    ENDWHILE
    ? names
ENDWALK
```

```text
Computer
Computer > Board
Computer > Board > Chip
Computer > Case
```

If a field of the table is called `Depth` or `Path`, read it as `p.Row.Depth`.

The rows are read when the walk starts. Moving or adding a row during the walk does not
change its course.

### A part used twice

Often the same thing stands in several places: one kind of screw in many parts. Then the
pairs are in a table of their own, with a quantity:

```dotscript
CREATE X64 PCUSES (ID N(6,0), UP N(6,0), DOWN N(6,0), QTY N(4,0))
SET UNIQUE FIELD ID PRIMARY
SQLSEL INSERT INTO PCUSES (UP, DOWN, QTY) VALUES (1, 2, 1), (1, 3, 2), (2, 4, 4), (3, 4, 1)
CLOSE ALL
```

```dot
CLASS Part FOR TABLE PCPARTS
    TREE KEY ID LINK PCUSES PARENT UP CHILD DOWN QUANTITY QTY

    METHOD Total()
        LOCAL sum = THIS.COST
        FOR EACH c IN THIS.Children()
            sum = sum + c.Quantity * c.Total()
        ENDFOR
        RETURN sum
    ENDMETHOD
ENDCLASS

LOCAL total = 0
WALK p FROM Part.Find(1)
    ? p.Path, p.NAME, p.Quantity, p.PathQuantity
    total = total + p.PathQuantity * p.COST
ENDWALK
? total, Part.Find(1).Total()
```

```text
1 Computer 1 1
1/2 Board 1 1
1/2/4 Chip 4 4
1/3 Case 2 2
1/3/4 Chip 1 2
77 77
```

The chip is visited twice, each time with its own path and quantity. `Quantity` is how
many the parent uses. `PathQuantity` multiplies all quantities on the way down, so it says
how many a whole computer needs. In one walk both visits are the same object: a change
made at the first is there at the second.

### WALK or a method that calls itself

`WALK` is the better choice for lists and sums. It reads the tables a few times,
whatever the size of the tree, and it notices loops. A method with `Children()`, such as
`Total` above, fits when each answer needs the finished answers from below. Every call
reads the table, so give the parent column an index.

### Loops in the data

A row can be its own ancestor by mistake. `WALK` then stops with `TREE_LOOP` and shows the
way around. `NOCYCLE` goes on instead: it skips the row that would close the loop and sets
`LoopSkipped` on the one above it.

```dotscript
USE PCUSES
SQLSEL UPDATE PCUSES SET DOWN = 1 WHERE ID = 4
CLOSE ALL
```

```dot
CLASS Part FOR TABLE PCPARTS
    TREE KEY ID LINK PCUSES PARENT UP CHILD DOWN QUANTITY QTY
ENDCLASS

TRY
    WALK p FROM Part.Find(1)
    ENDWALK
CATCH err
    ? err.Code, err.Message
ENDTRY
WALK p FROM Part.Find(1) NOCYCLE
    ? p.Path, p.LoopSkipped
ENDWALK
```

```text
TREE_LOOP The tree contains a loop: 1/3/1.
1 .F.
1/2 .F.
1/2/4 .F.
1/3 .T.
```

A method that calls itself does not notice a loop. It ends in `FUNC_DEPTH`. A walk deeper
than 1,000 levels is `TREE_DEPTH`.

Rules: DL77 to DL84.

## 17. Programs of several files

### DO

`DO pay` runs another program and then goes on. Dot looks for `pay.prg` first and for
`pay.dts` second, in the folder of the running program and in the scripts folder. A path,
or another ending, needs quotes: `DO "month/pay.prg"`.

A Dot program names the values it accepts on its second line, and `WITH` hands them over.
The number is exact.

```dot
DOT 1.0 && addup.prg
PARAMETERS numbers, answer
FOR EACH n IN numbers
    answer[1] = answer[1] + n
ENDFOR
```

```dot
LOCAL answer = {0}
DO addup WITH {1, 2, 3}, answer
? answer[1]
TRY
    DO addup WITH {1, 2, 3}
CATCH err
    ? err.Code
ENDTRY
TRY
    DO addup WITH {1, "two"}, answer
CATCH err
    ? err.Code, err.File, err.Line
ENDTRY
TRY
    DO nowhere
CATCH err
    ? err.Code
ENDTRY
```

```text
6
FUNC_PARAM_COUNT
DOT_TYPE addup.prg 4
DOT_FILE_MISSING
```

A program gives nothing back. To get an answer out of it, hand it an array or an object,
which both sides share, as above. If you find yourself doing that, a function in a shared
file is usually better.

An error that the called program does not catch goes on to the caller, with the file and
line where it happened. A program cannot start itself again while it runs
(`DOT_FILE_RUNNING`). At most 16 programs and scripts run inside each other.

### REQUIRE

`REQUIRE "school.prg"` loads the functions and classes of another file, as if they stood
in yours. That file holds definitions only. Each file is loaded once, however often it is
asked for, and two definitions of one name are `FUNC_NAME_CONFLICT`. It shares the globals
of your program, and does not see the variables at the top of another file.

```dot
DOT 1.0 && money.prg
FUNCTION Cents(amount)
    RETURN ROUND(amount, 2)
ENDFUNC

FUNCTION Share(amount, ways)
    PUBLIC shares
    shares = NVL(shares, 0) + 1
    RETURN Cents(amount / ways)
ENDFUNC
```

```dot
REQUIRE "money.prg"
PUBLIC shares
? Share(100, 3), Share(50, 4), shares
```

```text
33.33 12.5 2
```

Dot looks for it from the folder of the file that requires it.

### DotScript and Dot

The two languages can start each other.

From DotScript, or at the prompt, `DO pay WITH 2027, $dept` runs a Dot program. Numbers,
text, true and false, `NULL` and arrays of these cross over. Arrays are copied. DotScript
has no date value: a date arrives as a text of eight digits, so use `CTOD()`. Numbers of
DotScript are floating; a whole one arrives exact.

From Dot, `DO tidy` runs `tidy.dts`. You cannot hand it values (`DOT_CROSSING`), because a
DotScript file has no way to receive them. This is also how a Dot program uses a command
of the prompt: put the command in a small `.dts`.

```dotscript
&& broken.dts
USE NO_SUCH_TABLE
```

```dot
TRY
    DO broken WITH 1
CATCH err
    ? err.Code
ENDTRY
TRANSACTION
    TRY
        DO broken
    CATCH err
        ? err.Code
    ENDTRY
ENDTRANSACTION
```

```text
DOT_CROSSING
DOT_CONTEXT
```

The script prints its own messages, and its error arrives in `CATCH` with the number that
DotScript gave it, such as `0xC005000D` for a failed `USE`. But an error in a script
reaches Dot only if DotScript records it. A failed `USE` and an
unknown command are recorded. A division by zero in `?`, a failed `VAR` and a `DO` of a
missing script are not, so Dot cannot catch those. Check the result of a script instead of
trusting its silence.

Rules: DL91 to DL99, and DL44 for the limits.

## 18. Agents

An agent is a piece of work that the `AGENT` command of the engine knows by name, such as
drawing a diagram of the open tables. `Agent("NAME")` gives it as an object.

```dot
LOCAL a = Agent("mermaid")
? a.Name, a.Effect
TRY
    Agent("NOBODY")
CATCH err
    ? err.Code, err.Message
ENDTRY
```

```text
MERMAID PRODUCE
DOT_AGENT_MISSING There is no agent NOBODY.
```

`a.Inputs` says what it needs and `a.Effect` whether it makes something new (`PRODUCE`) or
changes something (`CHANGE`). `a.Run()` or `a.Run("words")` runs it in the current work
area and prints nothing. The answer has `Verdict`, `Items`, `Output` and `Message`. An
agent that refuses or fails is the error `DOT_AGENT`, with its reason.

An agent that changes things only shows what it would do, with the verdict `DRYRUN`,
unless the word `APPLY` is among the words. Inside a transaction `Run` is refused, because
what an agent did cannot be undone.

Rules: DL116 to DL118.

## 19. Dot in an app

The house apps are made of rows: menus, screens and buttons are records in tables. A menu
row or a button whose action is `dot.run` runs a function of yours.

- The target is `program.function`, for example `students.honor_roll`. The program is
  `dot/students.prg` in the app's own folder, always.
- That file holds functions and classes only, as for `REQUIRE`.
- A parameter named like a field gets that field of the selected row. An empty number or
  date arrives as `NULL`. With no row selected, the function is not called.
- What it prints, and the value it returns, appear in a window. A text that it throws is
  shown as it is. Use that to speak to the person: `THROW "Choose a pupil first."`
- It works on the app's copy of the data, and the app reads its lists again afterwards.

It runs in the desktop apps only, not on a web page and not with `-Server`. How to add such
a row is in [the guide to the sample apps](../../../dottalkpp/data/apps/README.md), "Dot
programs".

Rules: DL126 to DL129.

## 20. A complete program

This one puts the parts together. It gives a grade to every mark that has none, in one
step or not at all, and prints a report.

```dot
DOT 1.0 && grading.prg
PARAMETERS grade
LOCAL done
TRY
    done = GradeAll(grade)
    ? done, "mark(s) graded"
CATCH err
    ? "Nothing was changed:", err.Message
ENDTRY
Report()

CLASS Mark FOR TABLE MARKS
    METHOD Save()
        IF THIS.GRADE < "A" OR THIS.GRADE > "F"
            THROW "A grade is a letter from A to F.", "BAD_GRADE"
        ENDIF
        SUPER.Save()
    ENDMETHOD
ENDCLASS

CLASS School INHERITS Workspace
    TABLES PUPILS, MARKS
    METHOD Ungraded()
        RETURN QUERY
            SELECT ID FROM MARKS WHERE GRADE IS NULL
        ENDQUERY
    ENDMETHOD
    METHOD Overview()
        RETURN QUERY
            SELECT P.NAME, M.COURSE, M.GRADE
            FROM PUPILS P JOIN MARKS M ON M.PUPIL_ID = P.ID
            ORDER BY P.NAME, M.COURSE
        ENDQUERY
    ENDMETHOD
ENDCLASS

FUNCTION GradeAll(grade)
    LOCAL count = 0
    USING WORKSPACE s = School()
        TRANSACTION
            FOR EACH u IN s.Ungraded()
                LOCAL m = Mark.Find(u.ID)
                m.GRADE = grade
                m.Save()
                count = count + 1
            ENDFOR
        ENDTRANSACTION
    ENDUSING
    RETURN count
ENDFUNC

FUNCTION Report()
    LOCAL rows, last = ""
    USING WORKSPACE s = School()
        rows = s.Overview()
    ENDUSING
    FOR EACH r IN rows
        IF r.NAME <> last
            ? r.NAME
            last = r.NAME
        ENDIF
        ? "   " + PADR(r.COURSE, 8) + NVL(r.GRADE, "-")
    ENDFOR
ENDFUNC
```

```dotscript
DO grading WITH "X"
DO grading WITH "B"
```

```text
Nothing was changed: A grade is a letter from A to F.
Ana Reyes
   CS101   A
   MA201   B
Ben O'Hara
   CS101   -
1 mark(s) graded
Ana Reyes
   CS101   A
   MA201   B
Ben O'Hara
   CS101   B
```

Look at where each part stands. `USING` is around the transaction. The check is in the
class, so no part of the program can forget it. The report takes its rows out of the
workspace and prints them after it has closed.

## 21. What Dot does not have

Left out of version 1 on purpose, or not built yet:

- Optional values of a function, and code blocks (`{|`).
- Arrays that grow, and lists looked up by name.
- Asking the person at the keyboard for input.
- Interfaces, and private methods.
- `FINALLY`, `CASE`, `COMMIT` and `ROLLBACK`. Chapters 6, 8 and 13 say what to use.
- Arithmetic with a date and a time together.
- Commands of the prompt inside a program. Start a `.dts` with `DO`.
- Saving a session, and opening a memo in another program.
- Changing rows through a query result.

Limits that you may meet are in the
[quick reference](dot-quick-reference.md#19-limits).

## Credits

Dot was built for x64base on Derald's ideas and rulings, by Claude (Anthropic), with
reviews by Grok (xAI) and Codex (OpenAI). It stands on DotScript, which Derald wrote;
Grok built what its version 1.0 added. `DATA` comes from Harbour and Clipper, the date
literal and `THROW` from Visual FoxPro, the rules of `NULL` from SQL, and `NOCYCLE` from
Oracle.
