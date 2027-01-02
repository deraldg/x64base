# Dot Quick Reference

```yaml
page_id: USER-DOT-02
title: Dot quick reference
audience: writes Dot programs and wants to look something up
status: DRAFT
last_verified: 2027-01-01
runtime_scope: Linux build of development, DEVELOPMENT product
lane: AIF-224
related_chapters: [USER-DOT-01, USER-SQLSEL-01, DEV-06]
```

All of Dot version 1 as the engine runs it today. To learn the language, start
with [Learn Dot](dot.md). [The Dot Language Guide](dot-language-guide.md) explains each
part in full. The exact rules, with their numbers, are in the
[language reference](../../maintenance/lanes/dot_language/DOT_LANGUAGE_REFERENCE_V1.md).

The examples were run with the tables of `learn_dot.dts`
([Learn Dot, section 1](dot.md#1-before-you-start)). Each one starts with those
tables as new, and the box under it shows what it printed. The first line
`DOT 1.0` is left out of the examples, and it counts in the line numbers. In the
syntax tables, `[ ]` marks a part you may leave out.

## 1. File and lines

| Write | Meaning |
| --- | --- |
| `DOT 1.0` | Must be the very first line of the file. A `.prg` without it runs as DotScript |
| `PARAMETERS a, b` | What the program accepts. Straight after the first line |
| `REQUIRE "file.prg"` | Loads the functions and classes of another file. After `PARAMETERS`, before all else |
| `&& text` | Comment to the end of the line |
| `;` at the end of a line | The statement goes on in the next line |

One statement per line. Large and small letters are the same in words and names.
A name is a letter or `_`, then letters, digits or `_`. The whole file is checked
before the first line runs.

These words cannot be names of your own:

```text
AND CATCH CLASS CONTINUE DELETE DO DOT ELSE ELSEIF ENDCLASS ENDFOR ENDFUNC
ENDIF ENDMETHOD ENDQUERY ENDTRANSACTION ENDTRY ENDUSING ENDWALK ENDWHILE EXIT
FALSE FOR FUNCTION IF INSERT IS LOCAL METHOD NOT NULL OPEN OR PARAMETERS PUBLIC
QUERY REQUIRE RETURN SUPER THIS THROW TRANSACTION TRUE TRY UPDATE USING WALK WHILE
```

After a `.` any word is allowed, so a field called `CLASS` is `r.CLASS`.

## 2. Values

| Kind | Written | Notes |
| --- | --- | --- |
| Number, exact | `12`, `3.50` | Up to 38 digits. `+`, `-` and `*` stay exact |
| Number, floating | -- | From `/`, fields of type `B`, and functions such as `SQRT` |
| Text | `"a"`, `'a'` | Double a quote to write it inside, or use the other kind |
| Logical | `TRUE`, `FALSE`, `.T.`, `.F.` | |
| Date | `{^2027-01-31}` | |
| Date and time | `{^2027-01-31 14:30:00}` | Compare and print only, no arithmetic |
| Not known | `NULL`, `.NULL.` | |
| Array | `{1, "two", {3}}` | |
| Object | -- | From a class, a query, a row, a workspace |

| Example | Prints |
| --- | --- |
| `3.50, 1 / 3` | `3.5 0.3333333333` |
| `"it's", 'say "hi"', "a ""b"""` | `it's say "hi" a "b"` |
| `1 < 2, .F.` | `.T. .F.` |
| `{^2027-01-31} + 1` | `2027-02-01` |
| `{^2027-03-01} - {^2027-02-01}` | `28` |
| `{^2027-01-31 14:30:00}` | `2027-01-31 14:30:00` |
| `NULL` | `.NULL.` |
| `{1, 2}` | `{array:2}` |

Kinds are never converted silently. Use `STR`, `VAL`, `DTOC` and `CTOD`.

## 3. Operators

The tightest first:

| Operators | Meaning |
| --- | --- |
| `.` `( )` `[ ]` | Member, call, element |
| `-` `+` in front | Sign |
| `*` `/` | |
| `+` `-` | Numbers; `+` joins two texts; a date plus or minus days |
| `=` `<>` `!=` `<` `<=` `>` `>=` | Compare. They do not chain: write `1 < x AND x < 5` |
| `IS NULL`, `IS NOT NULL` | The only test for NULL |
| `NOT` | |
| `AND` | Stops when the answer is known |
| `OR` | Stops when the answer is known |

| Example | Prints |
| --- | --- |
| `2 + 3 * 4, (2 + 3) * 4` | `14 20` |
| `"Dot" + "Talk"` | `DotTalk` |
| `"a" = "A", "a" < "b"` | `.F. .T.` |
| `NOT 1 = 2` | `.T.` |
| `{1, 2} = {1, 2}` | `.T.` |
| `1 + NULL, NULL = NULL, NULL IS NULL` | `.NULL. .NULL. .T.` |
| `FALSE AND NULL, TRUE OR NULL, NOT NULL` | `.F. .T. .NULL.` |

`IF`, `ELSEIF` and `WHILE` run only on true; NULL is not true. Objects are equal
when they are the same object.

## 4. Variables

| Write | Seen |
| --- | --- |
| `LOCAL a, b = 1` in a block | From here to the end of the block |
| `LOCAL a = 1` at the top of the file | In every function and method of this file |
| `PUBLIC a = 1` | In the whole program, in all its files |
| A parameter | In its function |
| The name in `FOR`, `FOR EACH`, `WALK`, `USING`, `CATCH` | In that block |

A variable without a value is `NULL`. A program does not see the variables of the
dot prompt, of a DotScript file or of another program.

```dot
LOCAL file = "file"
PUBLIC all = "all"
Show("mine")

FUNCTION Show(file)
    ? file, all
    all = "changed"
ENDFUNC
```

```text
mine all
```

## 5. Statements

| Statement | What it does |
| --- | --- |
| `? [value, value ...]` | Prints with one blank between; `?` alone prints an empty line |
| `name = value`, `a[1] = value`, `p.NAME = value` | Assigns |
| `Name(values)`, `p.Name(values)` | Calls |
| `IF test ... [ELSEIF test ...] [ELSE ...] ENDIF` | Decides |
| `FOR i = 1 TO 10 [STEP 2] ... ENDFOR` | Counts |
| `FOR EACH x IN list ... ENDFOR` | Goes through an array, a result or `Children()` |
| `WHILE test ... ENDWHILE` | Repeats |
| `WALK p FROM row ... ENDWALK` | Visits a tree, section 14 |
| `CONTINUE`, `EXIT` | Next pass of the nearest loop; leaves it |
| `RETURN [value]` | Ends the function; at the top of the file, the program |
| `TRY ... CATCH err ... ENDTRY` | Handles an error, section 7 |
| `THROW text [, code]`, `THROW err` | Raises an error, or passes one on |
| `USING WORKSPACE ... ENDUSING` | Temporary workspace, section 12 |
| `OPEN TABLES A, B` | Opens tables of the DBF folder. Only inside `USING` |
| `TRANSACTION ... ENDTRANSACTION` | All or nothing, section 11 |
| `INSERT ...`, `UPDATE ...`, `DELETE ...` | SQL to the end of the line |
| `DO name [WITH values]` | Runs another program or script, section 15 |

```dot
FOR i = 10 TO 1 STEP -4
    ? i
ENDFOR
LOCAL long = 1 + ;
    2
? long
```

```text
10
6
2
3
```

## 6. Functions and arrays

| Write | Notes |
| --- | --- |
| `FUNCTION Name(a, b) ... ENDFUNC` | Anywhere in the file, outside other blocks. The number of values is exact |
| `RETURN value` | Without it the function gives `NULL` |
| `a[1]`, `a[2, 3]` | The first element is 1. `a[2, 3]` is `a[2][3]` |
| `a.Count` | How many elements. An array keeps its size |
| `b = a` | Both names mean the same array or object |

Simple values are copied in a call; arrays and objects are shared.

```dot
LOCAL a = {1, {2, 3}}
Change(a)
? a[1], a[2, 2], a.Count

FUNCTION Change(list)
    list[1] = "new"
ENDFUNC
```

```text
new 3 2
```

## 7. Errors

| Member of the caught error | Meaning |
| --- | --- |
| `err.Code` | The id, such as `DOT_TYPE`. Section 20 lists them |
| `err.Message` | The text in the user's language |
| `err.File`, `err.Line` | Where it happened |

```dot
TRY
    THROW "No more paper", "PAPER"
CATCH err
    ? err.Code, err.Message, err.File, err.Line
ENDTRY
THROW "Nobody catches this"
```

```text
PAPER No more paper example.prg 3
DOT: example.prg:7: error DOT_THROWN: Nobody catches this
```

An error in SQL has the code `SQL_` and its SQLSTATE, for example `SQL_42S02` for
a table that is not open. Blocks that an error leaves are closed: a transaction
is undone and a workspace closes.

## 8. Classes

| Write | Meaning |
| --- | --- |
| `CLASS Name [INHERITS Parent] ... ENDCLASS` | One parent at most |
| `DATA Name [= value]` | Stored. Anyone reads it, only the object's own methods change it |
| `PROPERTY Name = value` | Worked out at each read |
| `METHOD Name(a) ... ENDMETHOD` | Replaces the parent's method of that name; same number of values |
| `METHOD INIT(a) ... ENDMETHOD` | Runs when the object is made |
| `Name(values)` | Makes an object |
| `THIS.Name`, `SUPER.Name(values)` | The object itself; the parent's method |
| `CLASS Name FOR TABLE T` | Rows of a table, section 10 |
| `CLASS Name INHERITS Workspace` | A set of tables, section 12 |

```dot
CLASS Animal
    DATA Name
    PROPERTY Line = THIS.Name + " says " + THIS.Sound()
    METHOD INIT(name)
        THIS.Name = name
    ENDMETHOD
    METHOD Sound()
        RETURN "nothing"
    ENDMETHOD
ENDCLASS
CLASS Dog INHERITS Animal
    METHOD Sound()
        RETURN "woof"
    ENDMETHOD
ENDCLASS
LOCAL d = Dog("Rex")
? d.Line, d
```

```text
Rex says woof {Dog}
```

## 9. Queries

| Write | Meaning |
| --- | --- |
| `q = QUERY`, a `SELECT`, `ENDQUERY` | Runs it and gives a finished, read-only result |
| `:name` in the SQL | The value of a variable, never pasted into the text |
| `q.Count`, `q.Columns` | Number of rows; array of column names |
| `q.Row(n)`, `q.First()` | One row; the first, or `NULL` |
| `FOR EACH r IN q` | Every row |
| `r.NAME` | A column |
| `r.Value("M.ID")` | A column by its full name, when two have the same one |
| `r.Memo("NOTES")` | A memo as an object, section 13 |

`SELECT` finds the tables that are open in the current workspace. What the SQL
can do is in [SQLsel](sqlsel.md).

```dot
LOCAL who = "Ben O'Hara", q
USING WORKSPACE Term
    OPEN TABLES PUPILS, MARKS
    q = QUERY
        SELECT P.ID, M.ID, M.COURSE FROM PUPILS P
        JOIN MARKS M ON M.PUPIL_ID = P.ID WHERE P.NAME = :who
    ENDQUERY
ENDUSING
? q.Count, q.Columns.Count
? q.First().COURSE, q.First().Value("P.ID"), q.First().Value("M.ID")
```

```text
1 3
CS101 2 3
```

Text compares differently on the two sides: SQL ignores large and small letters,
`=` in Dot does not.

```dot
CLASS School INHERITS Workspace
    TABLES PUPILS
    METHOD Named(name)
        RETURN QUERY
            SELECT NAME FROM PUPILS WHERE NAME = :name
        ENDQUERY
    ENDMETHOD
ENDCLASS
USING WORKSPACE s = School()
    ? s.Named("ana reyes").Count, s.Named("ana reyes").First().NAME = "ana reyes"
ENDUSING
```

```text
1 .F.
```

## 10. Rows of a table

`CLASS Pupil FOR TABLE PUPILS`. The table needs a primary key. If it is not open,
Dot opens it and closes it again.

| Write | Meaning |
| --- | --- |
| `Pupil.Find(key)` | The row, or `NULL`. Several key fields: `Find(2026, "A")` |
| `Pupil.All()` | Every row in key order, as a result |
| `Pupil.New()` | An empty row with its defaults |
| `p.NAME`, `p.NAME = value` | Reads and changes the object, not the table |
| `p.Save()` | Writes the changed fields. `DOT_ROW_CHANGED` if someone else changed the row |
| `p.Delete()` | Deletes the row |
| `p.Memo("NOTES")` | A memo as an object, section 13 |
| `METHOD Save() ... SUPER.Save()` | Adds something of your own to `Save` or `Delete` |

```dot
CLASS Pupil FOR TABLE PUPILS
    METHOD Save()
        IF THIS.GPA > 4
            THROW "A GPA is 4 at most.", "GPA"
        ENDIF
        SUPER.Save()
    ENDMETHOD
ENDCLASS
LOCAL p = Pupil.New()
p.NAME = "Dan Cole"
p.GPA = 5
TRY
    p.Save()
CATCH err
    ? err.Message
ENDTRY
p.GPA = 3
p.Save()
? p.ID, Pupil.All().Count
p.Delete()
? Pupil.Find(4) IS NULL
```

```text
A GPA is 4 at most.
4 4
.T.
```

## 11. Changing tables, and transactions

| Write | Meaning |
| --- | --- |
| `INSERT INTO T (A, B) VALUES (:a, :b)` | One line of SQL; `;` continues it |
| `UPDATE T SET A = :a WHERE ID = :id` | |
| `DELETE FROM T WHERE ID = :id` | |
| `TRANSACTION ... ENDTRANSACTION` | Counts only when `ENDTRANSACTION` is reached |

Outside a transaction each line counts at once. An error, `RETURN`, `EXIT` or
`CONTINUE` that leaves a transaction undoes all of it, `Save()` and `Delete()`
included. Not allowed inside: another transaction, a `.dts` started with `DO`,
`Seal`, `WriteBack`, and an agent's `Run`. Close no workspace inside whose tables
you changed there: put `USING` around the transaction. A new row has no number
before the transaction ends: its key is `NULL` after `Save()`.

```dot
USING WORKSPACE Term
    OPEN TABLES MARKS
    LOCAL id = 3, grade = "B"
    TRY
        TRANSACTION
            UPDATE MARKS SET GRADE = :grade WHERE ID = :id
            DELETE FROM MARKS WHERE ID = 1
            THROW "stop"
        ENDTRANSACTION
    CATCH err
        ? err.Message
    ENDTRY
    UPDATE MARKS SET GRADE = :grade WHERE ID = :id
    FOR EACH m IN QUERY
        SELECT ID, GRADE FROM MARKS ORDER BY ID
    ENDQUERY
        ? m.ID, m.GRADE
    ENDFOR
ENDUSING
```

```text
stop
1 A
2 B
3 B
```

## 12. Workspaces and minidbs

| Write | Meaning |
| --- | --- |
| `USING WORKSPACE Term ... ENDUSING` | A temporary workspace, closed however the block is left |
| `USING WORKSPACE Term UNDER Campus` | The same, as a child of another open one |
| `USING WORKSPACE s = School()` | A workspace class; opens its `TABLES` |
| `TABLES A, B` in the class | The tables it opens |
| `s.Name`, `s.Tables("A")` | The name; an open table, with its `Name` |
| `s.Seal()`, `s.Seal("name")` | Packs its tables into one value, a minidb; with a name, also saves it in the workspace catalog |
| `MiniDB("name")` | Reads a saved one |
| `db.Name`, `db.Size`, `db.Format`, `db.Tables`, `db.Definition()` | About a minidb |
| `USING WORKSPACE m = db` | Opens it in memory. Changes are gone at the end |
| `USING WORKSPACE s = School.From(db)` | The same, with the methods of a class |
| `s.WriteBack("folder")` | Writes the tables to a folder. Never replaces a file |
| `row.SNAP = db`, `row.Memo("SNAP").AsDatabase()` | Keeps a minidb in a field of type `W`, and gets it back |

A workspace class is made only in a `USING` line. After `ENDUSING` its object and
its tables answer `DOT_CLOSED`; results and minidbs live on.

```dot
CLASS School INHERITS Workspace
    TABLES PUPILS, MARKS
    METHOD Size()
        RETURN Pupil.All().Count
    ENDMETHOD
ENDCLASS
CLASS Pupil FOR TABLE PUPILS
ENDCLASS
LOCAL db
USING WORKSPACE s = School()
    db = s.Seal()
ENDUSING
? db.Format, db.Tables.Count, db.Tables[1]
USING WORKSPACE s = School.From(db)
    Pupil.Find(3).Delete()
    ? "in the minidb:", s.Size()
ENDUSING
? "on disk:", Pupil.All().Count
```

```text
MINIDB 1 2 PUPILS
in the minidb: 2
on disk: 3
```

## 13. Memos

`r.NOTES` gives a memo as text. `r.Memo("NOTES")` gives the same bytes as an
object:

| Member | Meaning |
| --- | --- |
| `Kind` | `TextMemo`, `StructuredTextMemo`, `DocumentMemo`, `ImageMemo`, `AudioMemo`, `VideoMemo`, `CompressedMemo`, `EncryptedMemo` or `BinaryMemo` |
| `Type`, `Size` | The content type, such as `image/png`, read from the first bytes; the size in bytes |
| `Text()`, `Lines()`, `Find(text)` | For text only: the text, an array of its lines, the first line that contains a text or 0 |
| `AsDatabase()` | The minidb in it |

```dot
CLASS Pupil FOR TABLE PUPILS
ENDCLASS
LOCAL p = Pupil.Find(1)
p.NOTES = "Plays chess" + CHR(10) + "Sings"
LOCAL m = p.Memo("NOTES")
? m.Kind, m.Type, m.Size
? m.Lines().Count, m.Lines()[2], m.Find("chess")
```

```text
TextMemo text/plain 17
2 Sings 1
```

## 14. Trees

| Write | Meaning |
| --- | --- |
| `TREE KEY ID PARENT PARENT_ID` | In a class `FOR TABLE`: each row names its parent |
| `TREE KEY ID LINK BOM PARENT P CHILD C [QUANTITY Q]` | The pairs are rows of the table `BOM`, so a part can be used twice |
| `WALK p FROM row [NOCYCLE] [DEPTH FIRST or BREADTH FIRST] [ORDER BY A, B DESC] ... ENDWALK` | Visits the row and all below it. `DEPTH FIRST` if you say nothing |
| `row.Children()` | The visits directly below, for `FOR EACH` |

A visit has the fields and methods of its row, and:

| Member | Meaning |
| --- | --- |
| `p.Depth`, `p.Path` | 0 at the start; the keys from the start to here, joined by `/` |
| `p.Parent()`, `p.Root()`, `p.Children()` | Other visits |
| `p.Quantity`, `p.PathQuantity` | How many its parent uses; all quantities on the path multiplied |
| `p.LoopSkipped` | `NOCYCLE` left out a child of this row that is its own ancestor |
| `p.Row` | The plain row, for a field that has one of these names |

```dot
CLASS Part FOR TABLE PCPARTS
    TREE KEY ID PARENT PARENT_ID
ENDCLASS
WALK p FROM Part.Find(1) BREADTH FIRST ORDER BY COST DESC
    ? p.Depth, p.NAME, p.Path
ENDWALK
```

```text
0 Computer 1
1 Board 1/2
1 Case 1/3
2 Chip 1/2/4
```

## 15. Several files

| Write | Meaning |
| --- | --- |
| `DO pay` | Finds `pay.prg`, then `pay.dts`, in the folder of the running program and the scripts folder |
| `DO "folder/pay.prg"` | A path, or another ending, needs quotes |
| `DO pay WITH 2026, dept` | Hands over values, to a Dot program only. Its `PARAMETERS` line names them, and the number is exact |
| `REQUIRE "school.prg"` | Loads definitions. That file holds functions and classes only |

From the dot prompt or a script, the same `DO pay WITH 2026, $dept` works.
Numbers, text, logicals, NULL and arrays cross; a date arrives as text, so use
`CTOD()`. An error that a Dot program does not catch goes on to the Dot program
that started it, or is printed and sets the error state for DotScript.

```dot
DOT 1.0 && twice.prg
PARAMETERS n
? n * 2
```

```dot
DO twice WITH 21
TRY
    DO twice WITH 1, 2
CATCH err
    ? err.Code
ENDTRY
```

```text
42
FUNC_PARAM_COUNT
```

## 16. Agents

`Agent("MERMAID")` gives an agent of the `AGENT` command as an object.

| Member | Meaning |
| --- | --- |
| `Name`, `Summary`, `Inputs`, `Effect`, `Engine`, `Status` | About it. `Effect` is `PRODUCE` or `CHANGE` |
| `Run()`, `Run("words")` | Runs it in the current work area. It changes things only with the word `APPLY` |
| Of the answer: `Verdict`, `Items`, `Output`, `Message` | `OK` or `DRYRUN`; how many; the path of what it made; its text |

```dot
LOCAL a = Agent("MERMAID")
? a.Name, a.Effect
```

```text
MERMAID PRODUCE
```

## 17. From a menu or a button

In an app made of rows, a menu row or a button with the action `dot.run` and the
target `students.honor_roll` runs the function `honor_roll` of the file
`dot/students.prg` in the app's folder. A parameter named like a field gets that
field of the selected row. Desktop apps only. How to set it up is in
[the guide to the sample apps](../../../dottalkpp/data/apps/README.md), "Dot programs".

## 18. Built-in functions

A built-in gives NULL when a value given to it is NULL, except `COALESCE`, `NVL`,
`IFNULL` and `NULLIF`. `[ ]` marks a value you may leave out.

### Text

| Function | Gives |
| --- | --- |
| `LEN(t)`, `LENGTH(t)` | Number of characters |
| `OCTET_LENGTH(t)` | Number of bytes |
| `UPPER(t)`, `LOWER(t)`, `PROPER(t)` | Large letters, small letters, each word with a large one |
| `TRIM(t)`, `RTRIM(t)`, `LTRIM(t)`, `ALLTRIM(t)` | Without blanks: at the end, at the end, at the start, at both |
| `LEFT(t, n)`, `RIGHT(t, n)`, `SUBSTR(t, start [, n])` | A part |
| `AT(find, t)`, `RAT(find, t)` | Place of the first one, of the last one, or 0 |
| `STRTRAN(t, old, new)`, `CHRTRAN(t, old, new)` | Replaces a text; replaces letter by letter |
| `STUFF(t, start, n, new)` | Takes out n characters and puts a text there |
| `PADL(t, n [, c])`, `PADR(t, n [, c])`, `PADC(t, n [, c])` | Fills up to n characters: left, right, both sides |
| `SPACE(n)`, `REPLICATE(t, n)` | Blanks; a text n times |
| `CONCAT(t, ...)`, `STRCAT(t, ...)` | Joins up to 32 texts |
| `CHR(n)`, `ASC(t)` | Character of a number; number of a character |
| `SOUNDEX(t)`, `SHA256(t)` | Code of how it sounds; checksum |

| Example | Prints |
| --- | --- |
| `LEN("abc"), LENGTH("abc"), OCTET_LENGTH("abc")` | `3 3 3` |
| `UPPER("ab"), LOWER("AB"), PROPER("ana reyes")` | `AB ab Ana Reyes` |
| `"[" + TRIM(" a ") + RTRIM(" b ") + LTRIM(" c ") + ALLTRIM(" d ") + "]"` | `[ a bc d]` |
| `LEFT("abcd", 2), RIGHT("abcd", 2), SUBSTR("abcd", 2, 2), SUBSTR("abcd", 3)` | `ab cd bc cd` |
| `AT("b", "abcb"), RAT("b", "abcb"), AT("x", "abc")` | `2 4 0` |
| `STRTRAN("a-b-c", "-", "+"), CHRTRAN("abc", "ab", "xy"), STUFF("abcd", 2, 2, "X")` | `a+b+c xyc aXd` |
| `PADL("7", 3, "0"), PADR("a", 3, "."), PADC("a", 3, "*")` | `007 a.. *a*` |
| `"[" + SPACE(2) + "]", REPLICATE("ab", 2)` | `[  ] abab` |
| `CONCAT("a", "b", "c"), STRCAT("a", "b")` | `abc ab` |
| `CHR(65), ASC("A"), SOUNDEX("Robert")` | `A 65 R163` |
| `LEFT(SHA256("a"), 8)` | `ca978112` |

### Numbers

| Function | Gives |
| --- | --- |
| `ABS(n)`, `INT(n)`, `ROUND(n [, places])` | Without sign; without decimals; rounded, half away from zero |
| `FLOOR(n)`, `CEILING(n)`, `MOD(n, m)` | Next whole number down, up; the remainder |
| `MIN(a, b, ...)`, `MAX(a, b, ...)` | Of 2 to 32 numbers |
| `SQRT(n)`, `EXP(n)`, `LOG(n)`, `LOG10(n)` | `LOG` is the natural one |
| `SIN(n)`, `COS(n)`, `TAN(n)`, `ASIN(n)`, `ACOS(n)`, `ATAN(n)` | Angles in radians |
| `RAND()` | A random number from 0 up to 1 |
| `STR(n [, width [, decimals]])` | Text. Without the rest: 10 wide, no decimals |
| `VAL(t)` | The number in a text, or 0 |
| `TRANSFORM(v [, picture])` | Text in the form of a picture |

| Example | Prints |
| --- | --- |
| `ABS(-5.25), INT(-3.7), ROUND(2.345, 2), ROUND(-2.5)` | `5.25 -3 2.35 -3` |
| `FLOOR(-1.2), CEILING(1.2), MOD(10, 3), MOD(-7, 3)` | `-2 2 1 2` |
| `MIN(3, 1.5, 2), MAX(3, 1.5, 2)` | `1.5 3` |
| `SQRT(2), EXP(0), LOG(1), LOG10(1000)` | `1.4142135624 1 0 3` |
| `SIN(0), COS(0), TAN(0), ASIN(0), ACOS(1), ATAN(0)` | `0 1 0 0 0 0` |
| `RAND() < 1` | `.T.` |
| `"[" + STR(3.456) + "]", "[" + STR(3.456, 6, 2) + "]"` | `[         3] [  3.46]` |
| `VAL("12.50"), VAL("abc")` | `12.5 0` |
| `TRANSFORM(1234.5, "9,999.99"), TRANSFORM(12)` | `1,234.50 12` |

### Dates

| Function | Gives |
| --- | --- |
| `TODAY()`, `DATE()` | Today |
| `NOW()`, `DATETIME()`, `TIME()` | Date and time; `TIME()` is a text such as `143000` |
| `UDATE()`, `UNOW()`, `UDATETIME()`, `UTIME()` | The same in UTC |
| `SECONDS()` | Seconds since midnight |
| `YEAR(d)`, `MONTH(d)`, `DAY(d)`, `DOW(d)` | Parts; `DOW` is 1 for Sunday |
| `CDOW(d)`, `CMONTH(d)` | Names |
| `DATEADD(d, n)`, `GOMONTH(d, n)` | n days later; n months later |
| `DATEDIFF(a, b)` | Days from a to b. `b - a` is the same |
| `CTOD(t)`, `DTOC(d [, 1])`, `DTOS(d)` | Date from text; text from a date |

| Example | Prints |
| --- | --- |
| `TODAY() = DATE(), NOW() >= {^2027-01-01 00:00:00}, DATETIME() >= {^2027-01-01 00:00:00}` | `.T. .T. .T.` |
| `UDATE() - TODAY() < 2, UNOW() IS NULL, UDATETIME() IS NULL` | `.T. .F. .F.` |
| `LEN(TIME()), LEN(UTIME()), SECONDS() < 86400` | `6 6 .T.` |
| `YEAR({^2027-01-31}), MONTH({^2027-01-31}), DAY({^2027-01-31}), DOW({^2027-01-31})` | `2027 1 31 1` |
| `CDOW({^2027-01-31}), CMONTH({^2027-01-31})` | `Sunday January` |
| `DATEADD({^2027-01-31}, 1), GOMONTH({^2027-01-31}, 1)` | `2027-02-01 2027-02-28` |
| `DATEDIFF({^2027-01-01}, {^2027-01-31})` | `30` |
| `CTOD("2027-01-31") + 1, CTOD("20270131") + 1` | `2027-02-01 2027-02-01` |
| `DTOC({^2027-01-31}), DTOC({^2027-01-31}, 1), DTOS({^2027-01-31})` | `20270131 2027-01-31 20270131` |

### Tests, NULL and files

| Function | Gives |
| --- | --- |
| `BETWEEN(v, low, high)`, `EMPTY(v)` | Whether v lies between two values, both included; whether it is blank |
| `NVL(v, other)`, `IFNULL(v, other)`, `COALESCE(v, ...)` | The first one that is not NULL |
| `NULLIF(a, b)` | NULL if both are equal, else a |
| `FILE(path)` | Whether the file is there |
| `FILETOBLOB(path)` | The bytes of a file as text |
| `BLOBTOFILE(v, path [, TRUE])` | Writes them to a file and gives their number; `TRUE` allows it to replace a file |
| `Agent(name)`, `MiniDB(name)` | Objects, sections 16 and 12 |

| Example | Prints |
| --- | --- |
| `BETWEEN(2, 1, 3), EMPTY(""), EMPTY("a")` | `.T. .T. .F.` |
| `NVL(NULL, "x"), IFNULL(NULL, 1), COALESCE(NULL, NULL, 3)` | `x 1 3` |
| `NULLIF(1, 1), NULLIF(1, 2)` | `.NULL. 1` |
| `FILE("no_such_file.txt")` | `.F.` |
| `BLOBTOFILE("abc", "dot_example.txt", TRUE), FILETOBLOB("dot_example.txt")` | `3 abc` |

These functions of DotScript are refused, because Dot has no current record and
no error flag: `RECNO`, `EOF`, `BOF`, `FOUND`, `DELETED`, `RECCOUNT`, `ISNULL`,
`ERROR_STATE` and `ERROR_GEN`.

`HELP` also lists `ATC`, `LIKE` and `AGENTMSG`. Dot does not have them
(`FUNC_UNDEFINED`). In a query, SQL has its own `LIKE`.

## 19. Limits

| What | Limit | Error |
| --- | --- | --- |
| Digits of an exact number | 38 | `DOT_NUMBER_RANGE` |
| Calls inside each other | 1,000 | `FUNC_DEPTH` |
| Programs and scripts inside each other | 16 | `DOT_FILE_LIMIT` |
| Blocks or brackets inside each other | 64 | `DOT_NESTING` |
| Workspaces inside each other | 32 | `DOT_WORKSPACE_LIMIT` |
| Levels of a `WALK` | 1,000 | `TREE_DEPTH` |
| Changed rows of one table in a transaction | 10,000 | an `SQL_` error |

Known today: `Find` and `Save` read the whole table unless its key has an index. A
`SELECT` that joins tables gives the number of a memo and not its text, so read
the memo from one table. A table that is open does not show rows that another
running engine adds until it is opened again. `?` always prints a date as
`2027-01-31`.

## 20. All errors

Found by the check, before anything runs:

| Code | Meaning |
| --- | --- |
| `DOT_VERSION` | The first line asks for another version |
| `DOT_NOT_AVAILABLE` | This build does not include Dot |
| `DOT_SYNTAX` | Not understood |
| `DOT_BLOCK` | A block is not closed |
| `DOT_NESTING` | Nested too deep |
| `DOT_NAME_UNKNOWN` | The name is not declared |
| `LOCAL_REDECLARED` | The name is declared already |
| `DOT_ASSIGN` | The left side of `=` cannot be assigned |
| `DOT_LOOP_WORD` | `EXIT` or `CONTINUE` outside a loop |
| `DOT_CONTEXT` | Not allowed here. Some are found only while running |
| `DOT_CLASS_PARENT` | The class cannot inherit from that one |
| `DOT_OVERRIDE` | The method takes another number of values than the one it replaces |
| `FUNC_UNDEFINED` | No such function or class |
| `FUNC_PARAM_COUNT` | Wrong number of values |
| `FUNC_REDEFINE_BUILTIN` | The name belongs to a built-in function |
| `FUNC_NAME_CONFLICT` | Two things have the same name |
| `RETURN_OUTSIDE_FRAME` | `RETURN` with a value at the top of the file |

Found while running:

| Code | Meaning |
| --- | --- |
| `DOT_THROWN` | Raised by `THROW` without a code of its own |
| `DOT_TYPE` | These kinds do not go together |
| `DOT_RANGE` | The value is out of range |
| `DOT_NUMBER_RANGE` | More than 38 digits |
| `DOT_DIVIDE_ZERO` | Division by zero |
| `DOT_FUNCTION` | A built-in function refused its values |
| `FUNC_DEPTH` | Too many calls inside each other |
| `ARRAY_EXPECTED` | `[ ]` after something that is no array |
| `ARRAY_INDEX_TYPE` | The index is not a whole number |
| `ARRAY_INDEX_RANGE` | There is no such element |
| `ARRAY_CYCLE` | An array would contain itself |
| `DOT_MEMBER` | No such member, field or column |
| `DOT_MEMBER_AMBIGUOUS` | Two columns have this name. Use `Value("T.NAME")` |
| `DOT_NULL_OBJECT` | Something was asked of `NULL` |
| `DOT_READ_ONLY` | It cannot be changed from here |
| `DOT_ROW_CHANGED` | The row was changed or deleted since it was read |
| `DOT_FIELD_CLASH` | A member of the class has the name of a field |
| `DOT_TABLE_NO_KEY` | The table has no primary key |
| `DOT_TABLE_MISSING` | There is no such table in the folder |
| `DOT_TABLE_NOT_OPEN` | The table is not open in that workspace |
| `DOT_TABLE_MEMO_TWICE` | A table with memos is open already in another workspace |
| `DOT_OPEN_FAILED` | The table could not be opened |
| `DOT_CLOSED` | Its workspace is closed |
| `DOT_WORKSPACE_LIMIT` | No room for another workspace |
| `DOT_TXN_NESTED` | A transaction is open already |
| `DOT_TXN_WORKSPACE` | The workspace cannot close: an open transaction writes to its tables |
| `TREE_LOOP` | A row is its own ancestor |
| `TREE_DEPTH` | The tree is too deep |
| `DOT_NOT_MEMO` | The field is not a memo |
| `DOT_MINIDB` | The minidb is missing or cannot be opened |
| `DOT_FILE_EXISTS` | The file is there already. Nothing was written |
| `DOT_FILE_MISSING` | There is no such program or script |
| `DOT_FILE_RUNNING` | That program is running already |
| `DOT_FILE_LIMIT` | Too many programs inside each other |
| `DOT_CROSSING` | This cannot be passed between Dot and DotScript |
| `DOT_AGENT_MISSING` | There is no such agent |
| `DOT_AGENT` | The agent refused or failed |
| `SQL_` and five characters | An error of the SQL engine, by its SQLSTATE |

## 21. Not in version 1

Optional arguments, code blocks (`{|`), interfaces, private methods, `FINALLY`,
arithmetic with date and time, commands of the prompt inside a program, and
saving a session.
