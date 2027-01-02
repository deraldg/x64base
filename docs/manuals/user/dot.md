# Learn Dot

```yaml
page_id: USER-DOT-01
title: Learn Dot
audience: can use the dot prompt; need not have programmed before
status: DRAFT
last_verified: 2027-01-01
runtime_scope: Linux build of development, DEVELOPMENT product
lane: AIF-224
related_chapters: [USER-DOT-02, USER-DOT-03, USER-SQLSEL-01, DEV-06]
```

Dot is the programming language of x64base. Its programs are `.prg` files. Dot
knows tables, rows, queries, trees and transactions as part of the language, and
it has classes and objects. This chapter teaches it from the first line.

Dot does not replace DotScript. A DotScript file (`.dts`) is a list of commands,
like the ones you type at the dot prompt, and it is still the easiest way to
automate a few of them. Choose Dot when you write a program: when you want
functions, objects, and mistakes that are found before anything runs.

Every example here was run, and the grey box under it shows what it printed.
When you want to look something up, use the
[Dot quick reference](dot-quick-reference.md). When you write real programs and want
to know exactly how a part behaves, read
[The Dot Language Guide](dot-language-guide.md).

## 1. Before you start

You need a build of the DEVELOPMENT product, which is what a build from source
gives you. Any other build answers `DOT_NOT_AVAILABLE` and runs nothing.

Save your programs in the `scripts` folder of your data folder
(`dottalkpp\data\scripts`) with the ending `.prg`. You start one with `DO` and
its name.

The examples use three small tables. To make them, save these lines as
`learn_dot.dts` in the same folder:

```dotscript
&& learn_dot.dts
CREATE X64 PUPILS (ID N(6,0), NAME C(20), MAJOR C(10) NULL, GPA N(4,2), BORN D NULL, NOTES M NULL)
SET UNIQUE FIELD ID PRIMARY
SQLSEL INSERT INTO PUPILS (NAME, MAJOR, GPA, BORN, NOTES) VALUES ('Ana Reyes', 'MATH', 3.8, '2005-02-28', 'Plays chess')
SQLSEL INSERT INTO PUPILS (NAME, MAJOR, GPA, BORN) VALUES ('Ben O''Hara', 'HIST', 2.9, '2004-11-03')
SQLSEL INSERT INTO PUPILS (NAME, GPA, BORN) VALUES ('Cara Lind', 3.5, '2006-07-19')
CREATE X64 MARKS (ID N(6,0), PUPIL_ID N(6,0), COURSE C(8), GRADE C(1) NULL)
SET UNIQUE FIELD ID PRIMARY
SQLSEL INSERT INTO MARKS (PUPIL_ID, COURSE, GRADE) VALUES (1, 'CS101', 'A'), (1, 'MA201', 'B'), (2, 'CS101', NULL)
CREATE X64 PCPARTS (ID N(6,0), PARENT_ID N(6,0) NULL, NAME C(20), COST N(8,2))
SET UNIQUE FIELD ID PRIMARY
SQLSEL INSERT INTO PCPARTS (PARENT_ID, NAME, COST) VALUES (NULL, 'Computer', 10), (1, 'Board', 25), (1, 'Case', 12), (2, 'Chip', 3)
CLOSE ALL
```

Then run it at the dot prompt:

```dotscript
DO learn_dot
```

You can do that again whenever you
want the tables as they were: it makes `PUPILS`, `MARKS` and `PCPARTS` new and
throws away what was in them. It also closes the tables you have open.

The line `SET UNIQUE FIELD ID PRIMARY` gives each table a primary key. The table
then numbers its rows itself: 1, 2, 3.

## 2. Your first program

Save this as `hello.prg`, then type `DO hello`:

```dot
DOT 1.0 && hello.prg
LOCAL name = "Ana"
? "Hello,", name
```

```text
Hello, Ana
```

- `DOT 1.0` must be the very first line, with nothing above it, not even an
  empty line. Without it, the file runs as DotScript.
- `LOCAL` makes a variable. Every variable must be made before it is used.
- `?` prints its values with one blank between them.
- `&&` starts a comment that runs to the end of the line.

Dot reads the whole file before it runs the first line. Misspell a name and
nothing runs at all:

```dot
LOCAL name = "Ana"
? "This line is fine"
? "Hello,", nmae
```

```text
DOT: example.prg:4: error DOT_NAME_UNKNOWN: NMAE is not declared.
```

The message gives the file, the line and the name of the error. Here and from
now on the first line `DOT 1.0` is left out of the examples to save space. Put
it in your file, and count it: the mistake above is on line 4.

Large and small letters are the same in the words of Dot and in names. This
chapter writes the words of Dot in capitals.

## 3. Values

```dot
LOCAL price = 19.95, count = 3
? price * count
? "Total: " + STR(price * count, 8, 2)
? 0.1 + 0.2 = 0.3
? 10 / 4
LOCAL born = {^2005-02-28}
? born, born + 1, YEAR(born)
? 'She said "yes"'
```

```text
59.85
Total:    59.85
.T.
2.5
2005-02-28 2005-03-01 2005
She said "yes"
```

Numbers with decimals are exact, so money adds up. A date is written
`{^year-month-day}`, and you can add days to it. `.T.` means true and `.F.`
means false; in a program you may also write `TRUE` and `FALSE`.

Dot never turns a number into text, or text into a number, on its own:

```dot
? "Room " + 12
```

```text
DOT: example.prg:2: error DOT_TYPE: + does not work with text and number.
```

Use `STR()` to make text from a number and `VAL()` to make a number from text.

### Nothing is also a value

`NULL` means "not known". It works as in SQL: whatever you calculate or compare
with it is not known either. So ask with `IS NULL`, never with `= NULL`.

```dot
LOCAL grade
? grade
? grade = NULL
? grade IS NULL
? NVL(grade, "no grade yet")
```

```text
.NULL.
.NULL.
.T.
no grade yet
```

## 4. Decisions and loops

```dot
LOCAL gpa = 3.5
IF gpa >= 3.7
    ? "high honors"
ELSEIF gpa >= 3.5
    ? "honors"
ELSE
    ? "keep going"
ENDIF
```

```text
honors
```

There are three loops. `FOR` counts, `FOR EACH` goes through a list, and `WHILE`
repeats as long as something is true.

```dot
FOR i = 1 TO 3
    ? "lap", i
ENDFOR

FOR EACH color IN {"red", "green", "blue"}
    IF color = "green"
        CONTINUE
    ENDIF
    ? color
ENDFOR

LOCAL n = 1
WHILE n < 100
    n = n * 3
ENDWHILE
? n
```

```text
lap 1
lap 2
lap 3
red
blue
243
```

`CONTINUE` goes on with the next pass and `EXIT` leaves the loop. Every block has
its own closing word: `ENDIF`, `ENDFOR`, `ENDWHILE`.

A variable lives in the block where it is made. `color` above is gone after
`ENDFOR`.

## 5. Functions

```dot
? Area(3, 4)
? Factorial(20)

FUNCTION Area(width, height)
    RETURN width * height
ENDFUNC

FUNCTION Factorial(n)
    IF n <= 1
        RETURN 1
    ENDIF
    RETURN n * Factorial(n - 1)
ENDFUNC
```

```text
12
2432902008176640000
```

A function may stand below the line that uses it, and it may call itself. It
sees its own parameters and variables. It never sees the variables of the
function that called it.

There are two ways to share a variable. A `LOCAL` at the top of the file is seen
by every function in that file. A `PUBLIC` variable is seen by the whole
program, in all its files.

```dot
LOCAL tax = 0.25
PUBLIC sold = 0
Sell(100)
Sell(40)
? sold

FUNCTION Sell(price)
    sold = sold + price + price * tax
ENDFUNC
```

```text
175
```

`Sell` has no `RETURN`. Dot has no separate word for such a function: call it on
a line of its own.

## 6. Arrays

```dot
LOCAL names = {"Ana", "Ben"}
? names[1], names.Count
names[2] = "Bea"
? names[2]

LOCAL grid = {{1, 2}, {3, 4}}
? grid[2, 1]

LOCAL same = names
same[1] = "Abe"
? names[1]
```

```text
Ana 2
Bea
3
Abe
```

The first element has number 1. `same = names` does not copy the array: both
names mean the same one. Objects work that way too.

An array keeps the size it was made with.

## 7. When something goes wrong

An error ends the program, unless the program is ready for it:

```dot
TRY
    ? 10 / 0
    ? "never printed"
CATCH err
    ? err.Code
    ? err.Message, "on line", err.Line
ENDTRY
? "still running"
```

```text
DOT_DIVIDE_ZERO
Division by zero. on line 3
still running
```

`THROW` raises an error of your own. Give it a code if you want to recognize it:

```dot
TRY
    Pay(-5)
CATCH err
    IF err.Code = "BAD_AMOUNT"
        ? "Refused:", err.Message
    ELSE
        THROW err
    ENDIF
ENDTRY

FUNCTION Pay(amount)
    IF amount <= 0
        THROW "An amount must be above zero.", "BAD_AMOUNT"
    ENDIF
    ? "Paid", amount
ENDFUNC
```

```text
Refused: An amount must be above zero.
```

`THROW err` passes on an error that you do not want to handle here. A `CATCH`
that is silent about errors it does not know hides mistakes.

## 8. Asking the tables

`QUERY` runs a SQL `SELECT` and gives you the result as a value.

```dot
FOR EACH r IN Honors(3.5)
    ? r.NAME, r.GPA
ENDFOR

FUNCTION Honors(least)
    USING WORKSPACE Term
        OPEN TABLES PUPILS
        RETURN QUERY
            SELECT NAME, GPA FROM PUPILS
            WHERE GPA >= :least
            ORDER BY NAME
        ENDQUERY
    ENDUSING
ENDFUNC
```

```text
Ana Reyes 3.8
Cara Lind 3.5
```

- `USING WORKSPACE` opens a temporary workspace, so the tables that you have
  open at the prompt are not touched. It closes at `ENDUSING`, however the block
  is left.
- `OPEN TABLES` opens tables of the DBF folder in it.
- `:least` hands a variable to the SQL. The value is never pasted into the text,
  so a quote inside it can do no harm.
- The result is a finished copy. It can be used after its workspace has closed,
  as this program does, and it cannot be changed.

A result has a `Count`, and you can ask for one row:

```dot
LOCAL q
USING WORKSPACE Term
    OPEN TABLES PUPILS, MARKS
    q = QUERY
        SELECT P.NAME, M.COURSE, M.GRADE
        FROM PUPILS P LEFT JOIN MARKS M ON M.PUPIL_ID = P.ID
        ORDER BY P.NAME, M.COURSE
    ENDQUERY
ENDUSING
? q.Count, q.First().NAME, q.Row(4).NAME
FOR EACH r IN q
    ? PADR(r.NAME, 12), NVL(r.COURSE, "-"), NVL(r.GRADE, "-")
ENDFOR
```

```text
4 Ana Reyes Cara Lind
Ana Reyes    CS101 A
Ana Reyes    MA201 B
Ben O'Hara   CS101 -
Cara Lind    - -
```

`First()` gives `NULL` when there is no row. The SQL itself is that of
[SQLsel](sqlsel.md).

## 9. A row as an object

A class over a table turns its rows into objects. The class takes the fields and
the key from the table, and you add what you want to ask a row.

```dot
CLASS Pupil FOR TABLE PUPILS
    PROPERTY Label = THIS.NAME + " (" + NVL(THIS.MAJOR, "undecided") + ")"

    METHOD IsHonors()
        RETURN THIS.GPA >= 3.5
    ENDMETHOD
ENDCLASS

LOCAL p = Pupil.Find(1)
? p.Label, p.IsHonors()
? p.NOTES
FOR EACH x IN Pupil.All()
    ? x.Label
ENDFOR
? Pupil.Find(99) IS NULL
```

```text
Ana Reyes (MATH) .T.
Plays chess
Ana Reyes (MATH)
Ben O'Hara (HIST)
Cara Lind (undecided)
.T.
```

`THIS` is the object itself. `Find` looks a row up by its primary key and gives
`NULL` if there is none. `All` gives every row in key order. You need no
`OPEN TABLES` here: if the table is not open, Dot opens it and closes it again.

Changing a row takes two steps: change the object, then `Save()` it.

```dot
CLASS Pupil FOR TABLE PUPILS
ENDCLASS

LOCAL cara = Pupil.Find(3)
cara.MAJOR = "ART"
? "stored:", NVL(Pupil.Find(3).MAJOR, "nothing")
cara.Save()
? "stored:", Pupil.Find(3).MAJOR

LOCAL dan = Pupil.New()
dan.NAME = "Dan Cole"
dan.GPA = 3.1
dan.Save()
? "new number:", dan.ID

dan.Delete()
? Pupil.All().Count
```

```text
stored: nothing
stored: ART
new number: 4
3
```

`Save()` checks first whether someone else has changed the row since you read it.
If so it writes nothing and raises `DOT_ROW_CHANGED`. Read the row again and
decide what to do:

```dot
CLASS Pupil FOR TABLE PUPILS
ENDCLASS

LOCAL mine = Pupil.Find(2), theirs = Pupil.Find(2)
theirs.GPA = 3.0
theirs.Save()
mine.MAJOR = "LAW"
TRY
    mine.Save()
CATCH err
    ? err.Code
ENDTRY
? Pupil.Find(2).MAJOR, Pupil.Find(2).GPA
```

```text
DOT_ROW_CHANGED
HIST 3
```

## 10. Classes of your own

Not every object is a row. `DATA` is what an object stores, and `INIT` runs when
it is made:

```dot
CLASS Account
    DATA Owner
    DATA Balance = 0
    PROPERTY IsEmpty = THIS.Balance = 0

    METHOD INIT(owner)
        THIS.Owner = owner
    ENDMETHOD

    METHOD Deposit(amount)
        THIS.Balance = THIS.Balance + amount
    ENDMETHOD

    METHOD Monthly()
        RETURN 0
    ENDMETHOD
ENDCLASS

CLASS Savings INHERITS Account
    METHOD Deposit(amount)
        SUPER.Deposit(amount)
        ? THIS.Owner, "saved", amount
    ENDMETHOD

    METHOD Monthly()
        RETURN THIS.Balance * 0.01
    ENDMETHOD
ENDCLASS

LOCAL s = Savings("Ana")
? s.IsEmpty
s.Deposit(200)
? s.Balance, s.Monthly(), s.IsEmpty
TRY
    s.Balance = 1000000
CATCH err
    ? err.Code
ENDTRY
```

```text
.T.
Ana saved 200
200 2 .F.
DOT_READ_ONLY
```

- `Savings("Ana")` makes an object. There is no word `NEW` in front.
- `INHERITS` takes over everything of the parent class. A method of the same
  name replaces the parent's, and `SUPER.Deposit(amount)` still calls it.
- A `PROPERTY` is worked out each time it is read. `DATA` is stored.
- Anyone may read `DATA`. Only the object's own methods may change it. That is
  why the last line is refused: money gets in through `Deposit` and no other way.

## 11. All or nothing

When two changes belong together, put them in a transaction. It counts only when
the program reaches `ENDTRANSACTION`. An error or a `RETURN` before that undoes
everything in it.

```dot
CLASS Mark FOR TABLE MARKS
ENDCLASS
CLASS Pupil FOR TABLE PUPILS
ENDCLASS

TRY
    TRANSACTION
        LOCAL m = Mark.Find(3)
        m.GRADE = "C"
        m.Save()
        LOCAL p = Pupil.Find(2)
        p.NOTES = "Passed CS101"
        p.Save()
        THROW "The teacher was not sure."
    ENDTRANSACTION
CATCH err
    ? err.Message
ENDTRY
? Mark.Find(3).GRADE, Pupil.Find(2).NOTES

TRANSACTION
    UPDATE MARKS SET GRADE = 'C' WHERE ID = 3
    UPDATE PUPILS SET NOTES = 'Passed CS101' WHERE ID = 2
ENDTRANSACTION
? Mark.Find(3).GRADE, Pupil.Find(2).NOTES
```

```text
The teacher was not sure.
.NULL. .NULL.
C Passed CS101
```

The second half shows that `INSERT`, `UPDATE` and `DELETE` are statements of Dot
too. Outside a transaction each one counts at once.

A new row gets its number only when the transaction ends, so rows that need that
number cannot be saved in the same one. Save the first row before the
transaction, and take it back if the rest fails:

```dot
CLASS Pupil FOR TABLE PUPILS
ENDCLASS
CLASS Mark FOR TABLE MARKS
ENDCLASS

LOCAL eve = Pupil.New()
eve.NAME = "Eve Stone"
eve.GPA = 3.3
eve.Save()
TRY
    TRANSACTION
        FOR EACH course IN {"CS101", "MA201"}
            LOCAL m = Mark.New()
            m.PUPIL_ID = eve.ID
            m.COURSE = course
            m.Save()
            ? "inside:", m.ID
        ENDFOR
        THROW "The course is full."
    ENDTRANSACTION
CATCH err
    eve.Delete()
    ? err.Message
ENDTRY
? Pupil.All().Count, Mark.All().Count
```

```text
inside: .NULL.
inside: .NULL.
The course is full.
3 3
```

## 12. Trees

In `PCPARTS` each part names the part it belongs to. One line, `TREE`, tells
the class so. `WALK` then visits a part and everything below it.

```dot
CLASS Part FOR TABLE PCPARTS
    TREE KEY ID PARENT PARENT_ID

    METHOD Total()
        LOCAL sum = THIS.COST
        FOR EACH child IN THIS.Children()
            sum = sum + child.Total()
        ENDFOR
        RETURN sum
    ENDMETHOD
ENDCLASS

LOCAL pc = Part.Find(1)
WALK p FROM pc ORDER BY NAME
    ? SPACE(p.Depth * 2) + p.NAME, p.COST
ENDWALK
? "All together:", pc.Total()
```

```text
Computer 10
  Board 25
    Chip 3
  Case 12
All together: 50
```

`p.Depth` says how far below the start you are. `Total` shows the other way to
work with a tree: a method that calls itself for each child. If a part were its
own ancestor by mistake, `WALK` would stop with `TREE_LOOP` and not run forever.

## 13. A workspace as an object

A class that inherits from `Workspace` is a set of tables together with the
questions you ask them:

```dot
CLASS School INHERITS Workspace
    TABLES PUPILS, MARKS

    METHOD GradesIn(course)
        RETURN QUERY
            SELECT P.NAME, M.GRADE
            FROM PUPILS P JOIN MARKS M ON M.PUPIL_ID = P.ID
            WHERE M.COURSE = :course
            ORDER BY P.NAME
        ENDQUERY
    ENDMETHOD
ENDCLASS

LOCAL grades
USING WORKSPACE s = School()
    grades = s.GradesIn("CS101")
ENDUSING
FOR EACH g IN grades
    ? g.NAME, g.GRADE
ENDFOR
```

```text
Ana Reyes A
Ben O'Hara C
```

The tables open at `USING` and close at `ENDUSING`. The quick reference shows how
to pack such a workspace into one value, a minidb, and open it again.

## 14. More than one file

Put classes and functions that several programs need in a file of their own. It
holds definitions only:

```dot
DOT 1.0 && school.prg
CLASS Pupil FOR TABLE PUPILS
    PROPERTY Short = LEFT(THIS.NAME, AT(" ", THIS.NAME) - 1)
ENDCLASS
```

`REQUIRE` loads it. `PARAMETERS` names what the program accepts:

```dot
DOT 1.0 && greet.prg
PARAMETERS id
REQUIRE "school.prg"
LOCAL p = Pupil.Find(id)
IF p IS NULL
    ? "There is no pupil", id
    RETURN
ENDIF
? "Good morning,", p.Short
```

`WITH` hands over the values, at the dot prompt, in a script, or in another Dot
program:

```dotscript
DO greet WITH 1
DO greet WITH 77
```

```text
Good morning, Ana
There is no pupil 77
```

A Dot program can start a DotScript file with `DO` as well, but cannot hand it
values.

## 15. If you come from DotScript or FoxPro

| There | In Dot |
| --- | --- |
| A variable appears when you assign it | `LOCAL` or `PUBLIC` first |
| DotScript: `VAR total = 1`, then `$total` | `LOCAL total = 1`, then `total` |
| `"a" + 1` is allowed in DotScript | An error. Use `STR()` |
| A bare field name reads the current record | Only through an object: `p.NAME` |
| `SKIP`, `SEEK`, `EOF()`, `RECNO()` | `FOR EACH`, `Find(key)`, `IS NULL`. There is no current record |
| `SCAN ... ENDSCAN` | `FOR EACH p IN Pupil.All()`, or a `QUERY` |
| DotScript: `WHILE` moves one record on each pass | `WHILE` only repeats |
| `PROCEDURE` | `FUNCTION`; the value is optional |
| `REPLACE MAJOR WITH "ART"` | `p.MAJOR = "ART"`, then `p.Save()` |
| `{\|x\| ...}`, optional arguments | Not in version 1 |
| A command of the prompt, such as `LIST` | Not in a Dot program. Put it in a `.dts` and start that with `DO` |

## 16. Messages you will meet

| Message | What it usually means |
| --- | --- |
| `Unknown command: DOT` | The engine is older than Dot. Build a newer one |
| `DOT_NOT_AVAILABLE` | This build does not include Dot |
| `DOT_NAME_UNKNOWN` | A misspelled name, a missing `LOCAL`, or a variable used outside its block |
| `DOT_SYNTAX` | Dot does not know this line. Often a command of the prompt, or a word of another language |
| `DOT_BLOCK` | A closing word is missing. The message names the line where the block began |
| `DOT_TYPE` | Two kinds of value that do not go together, often text and a number |
| `DOT_NULL_OBJECT` | You asked something of `NULL`. Often `Find` found no row |
| `SQL_42S02` | The table is not open. `QUERY` needs `OPEN TABLES`, or a table that is open at the prompt |
| `DOT_TABLE_NO_KEY` | A class `FOR TABLE` needs a table with a primary key |
| `DOT_ROW_CHANGED` | Someone changed the row after you read it. Read it again |
| `DOT_TABLE_MEMO_TWICE` | The table has memo fields and is already open at the prompt. Close it there |

The quick reference lists them all.

## Credits

Dot was built for x64base in December 2026 and January 2027 on Derald's ideas and
rulings, by Claude (Anthropic), with reviews by Grok (xAI) and Codex (OpenAI). It
stands on DotScript, which Derald wrote. Grok built what version 1.0 added to it:
functions, arrays and error checks. Its ancestors are the xBase languages: dBASE,
Clipper, FoxPro and Harbour.
