# Dot language design brief

    status  : PEER REVIEWED by Codex and Grok, 2026-12-31. Design only; no
              engine code exists. Owner (member.derald), 2026-12-31, on the
              brief: "all looks great"; the two changes from Grok's review
              (decisions 11 and 12) approved the same day.
    date    : 2026-12-31 (Pacific)
    author  : Claude (member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm), thread
              "Design the Dot programming language"
    project : project.x64base.dotscript, AIF-109 umbrella
    before  : DOTSCRIPT_PARADIGM_RFC_V1.md (../dotscript_language/), DQ-0061
    note    : the owner's working copy is a Claude Doc; this file is the
              repository copy and follows it. "I" below is Claude.

## Peer review

Both reviews are in BBS thread 1490 on `board.worklog`, and both read commit
c12638dc28. Both keep the two languages.

| Reviewer | Posts | Main changes to this brief |
| --- | --- | --- |
| Codex | 2771, 2778 | Rules for unmarked `.prg` files, detached rows, `WALK` visits, opening and saving not inherited, `COMMAND` out of version 1 |
| Grok | 2822 | Temporary workspaces, one file lookup for `DO` and `RUN`, value conversion, nested transactions, call limits, own interfaces later |

Grok also wrote a longer review with 14 findings. This brief covers only the
points it posted on the BBS.

Dot is the object-oriented database language for `.prg` programs. Its first classes are the objects x64base already has: workspaces, tables, rows, queries, relations, trees, memos and minidbs. DotScript stays the small `.dts` script language and does not change. This is a design for review: no engine code has been written, and every Dot sample shows proposed syntax that does not run yet.

## Two languages, one engine

Dot is new. Everything under it in the picture exists today.

```mermaid
flowchart TD
    DS["DotScript 1.0, .dts<br/>Commands, one line at a time<br/>Minidb and embedded use"]
    DT["Dot, .prg<br/>Classes, queries, WALK<br/>Full programs"]
    OD["ODBC and SQL server<br/>Other programs, SQL only<br/>No script engine"]
    SH["Shared: values, arrays, call stack, error state"]
    EO["Engine objects that exist today:<br/>Workspace, Table, Row, Result, Cursor,<br/>Tree, Index, Memo, MiniDB, Agent"]
    ST["Tables, indexes, memos and the rules stored with them"]
    DS <-->|DO| DT
    DS --> SH
    DT --> SH
    SH --> EO
    EO --> ST
    OD --> ST
```

Both languages use the same values, call stack and engine objects, and each can call the other with `DO`. Outside programs come in through SQL and never pass through either language.

## The objects we already have

The engine is already object oriented in C++. Dot gives those objects names a programmer can use, so most of its class library is a wrapper over tested code.

| Dot class | Engine object today | Where | What it already does |
| --- | --- | --- | --- |
| `Table` | `DbArea` | `include/xbase.hpp` | Open, move, read, write, append, delete, report its fields and key |
| `Workspace` | `WorkspaceTable` and `Desk` | `include/xbase/workspace_membership.hpp`, `include/cli/cmd_workdesk.hpp` | Nest inside a parent, refuse loops, close children |
| `Row` | `TupleRow` | `include/sqlsel/tuple_types.hpp` | Hold typed values with their column names |
| `Result` | `QueryResult` | `include/sqlsel/query_result.hpp` | Hold a finished query: columns and rows in memory |
| `Cursor` | `TupleGraphCursor` | `include/tuple/tuple_graph_cursor.hpp` | Walk related tables one row at a time |
| `Index` | `IndexManager` and `IIndexBackend` | `include/xindex/` | One contract, several index types behind it |
| `Memo` | `MemoManager` and `MemoObject` | `include/memo/` | Store any content, with its type and what can be done with it |
| `Tree` | `HierarchyService` | `src/dewey/` | Keep a tree in a table: add, move, delete, list, check |
| `MiniDB` | The MINIDB container | `include/dottalk/minidb.hpp` | Seal a whole database, with its rules, in one memo field |
| `Agent` | The agent registry | `AGENT` command | A named job with inputs, an output and a permission |

Python already uses the first one this way: `pydottalk` exposes `DbArea` as a class. `DESCRIBE` lets most of these objects report on themselves, so Dot gets reflection (a program asking an object what it is) from existing code.

The four ideas of object orientation are also in the data, not only in the C++. The December 17 note on object-oriented data (DQ-0061) lists most of them:

- **Encapsulation.** A minidb carries its tables, index, memos and rules as one unit. After it loads, its own rules are the only rules.
- **Inheritance.** Field rules flow down from an enclosing database to the ones inside it. Screen classes inherit their event handlers.
- **Composition.** A workspace holds workspaces. A table holds a memo that holds a database.
- **Polymorphism.** The index object is asked what it can do, never which type it is.

The same note names what is missing: tables have no methods, and nothing says that a record is an instance of a type. Those two gaps are what Dot fills.

## The workspace is an object

A workspace wraps a set of `DbArea` objects, and in Dot it is an object itself. Derald set this on December 31: the versions of workspaces and minidbs work like layers of complexity, and the language should treat them as encapsulation and inheritance.

Each layer already contains the one above it, so each becomes a class that inherits from it:

| Dot class | What it adds | Saved today as |
| --- | --- | --- |
| `Workspace` | Tables, relations, views and keys. Portable | `V2`, now `KIND DEFINITION` |
| `Session INHERITS Workspace` | Folders, current table and record positions. Tied to one machine | `V3`, now `KIND SESSION` |
| `MiniDB INHERITS Session` | The table data, active index, memos and rules, sealed as one unit | `MINIDB 1` |

A method written for a `Workspace` also accepts a `Session` or a `MiniDB`. That holds for describing and querying, not for opening and saving. Your own classes inherit the same way (proposed syntax):

```
CLASS Campus INHERITS Workspace
    TABLES STUDENTS, ENROLL

    METHOD Honors()
        RETURN QUERY
            SELECT SID, LNAME FROM STUDENTS WHERE GPA >= 3.5
        ENDQUERY
    ENDMETHOD
ENDCLASS

USING WORKSPACE c = Campus()
    ? c.Honors().Count
    LOCAL db = c.Seal("campus_2026")
ENDUSING
```

### Rules for the workspace object

- **Its tables are reached only through it.** A program writes `c.Tables("STUDENTS")` and never sees a work area number. When the workspace closes, a table object taken from it gives a named error.
- **Going up a layer is a method call.** `Seal()` makes a `MiniDB` from a workspace. `Definition()` goes back down and returns only the portable part.
- **Layer and format number are separate.** `c.Layer` says what the object holds. `c.Format` says which file format wrote it. The engine made the same split on December 13, when the word `KIND` took over the job of the numbers 2 and 3.
- **Nesting is not class inheritance.** A workspace inside another is a part of it, not a subclass. Today a new workspace copies its folder settings from the current one, and named rules flow down from an enclosing database. A sealed minidb takes neither: it brings its own rules.
- **Sealing keeps data, not methods.** A sealed `Campus` is a plain `MiniDB`, because minidbs carry no Dot code in version 1. `Campus.From(db)` puts the methods back on it.
- Opening and saving are not inherited. A definition taken from a minidb cannot bring its tables back, because their data has no home on disk. So Definition() only describes, Snapshot() saves something that can be restored, and a minidb needs its own Mount() and WriteBack() calls.

### What exists and what is missing

The engine has the layers, the nesting and a lasting id for each workspace. It has no C++ object for one workspace: a shared list, `WorkspaceTable`, records which work area numbers belong to which workspace, and the engine owns the areas. The Dot class would be a new wrapper over that list, and I expect it to need no change to the engine core.

### Memos are already objects

Derald pointed this out on December 31, and the source agrees. `MemoObject` in `include/memo/memo_object.hpp` has an identity, a content type, a size and one of nine classes, such as text, document, image or encrypted. `MemoCapabilities` lists what each kind can do: show as text, page, search, or open in another program. One storage contract, `IMemoBackend`, sits in front of the store.

Dot keeps that model:

- **`Memo` is the base class, and the nine kinds inherit from it.** `TextMemo` adds `Find()` and `Lines()`. `ImageMemo` adds `Open()`.
- **The content type picks the class.** Reading `row.NOTES` gives a `TextMemo` with no cast.
- **A minidb is carried by a memo; it is not a kind of memo.** `MiniDB` inherits from `Session`, and `row.SNAPSHOT.AsDatabase()` opens the one inside the field.

Two gaps: no code calls the function that works out a memo's capabilities yet, and none of the nine classes stands for a minidb. No tenth class is needed, because the memo only carries the minidb. AsDatabase() checks the container and the memory budget before it opens anything, and a container with no END line is refused.

## The language in five samples

Dot reads like the FoxPro family: words, not braces, with each block closed by its own `END` word. All five samples are proposed syntax.

### 1. A row with methods

```
CLASS Student FOR TABLE STUDENTS
    PROPERTY FullName = TRIM(THIS.FNAME) + " " + TRIM(THIS.LNAME)

    METHOD IsHonors()
        RETURN THIS.GPA >= 3.5
    ENDMETHOD
ENDCLASS

LOCAL s = Student.Find(id)
? s.FullName, s.IsHonors()
```

`FOR TABLE` takes the fields, types, key, defaults and rules from the table, so the program never repeats them. If the table changes, the class changes with it. The table is not the class: `STUDENTS` is a `Table` object, and `Student` is the type of its rows.

### 2. A plain class with inheritance

```
CLASS Report
    METHOD Title()
        RETURN "Report"
    ENDMETHOD
    METHOD Run(rows)
        ? THIS.Title(), rows.Count
    ENDMETHOD
ENDCLASS

CLASS Roster INHERITS Report
    METHOD Title()
        RETURN "Class roster"
    ENDMETHOD
ENDCLASS
```

A class has one parent. An interface is a list of methods that a class promises to answer. Version 1 has one, the built-in Nested. Writing your own comes later.

### 3. A query is a value

```
FUNCTION Grades()
    USING WORKSPACE Term
        OPEN TABLES STUDENTS, ENROLL
        RETURN QUERY
            SELECT S.LNAME, E.CLS_ID, E.GRADE
            FROM STUDENTS S JOIN ENROLL E ON E.SID = S.SID
        ENDQUERY
    ENDUSING
ENDFUNC

FOR EACH r IN Grades()
    ? r.LNAME, r.CLS_ID, r.GRADE
ENDFOR
```

The result is read-only and held in memory, so it outlives the workspace it came from. All four outside AI reviews of the December 7 paradigm paper picked this idea to build first.

A row that has left its workspace keeps its qualified column names, and it keeps NULL apart from blank. A memo in it is either copied or gives a named error once its workspace has closed. An old row never points at a table that was opened later in the same work area.

### 4. A workspace is a block

`USING WORKSPACE` in the sample above opens a child workspace and always closes it, even after an error. Tables opened inside it cannot collide with the caller's tables.

The block needs a temporary workspace, which the engine does not have yet. Today `WORKSPACE NEW` writes the workspace to the catalog at once, and its name stays taken until the program ends. Calling `Grades()` twice must work, so a temporary one is never written to the catalog and its name is free again when the block ends. Derald approved this on December 31.

### 5. Transactions and errors

```
TRY
    TRANSACTION
        UPDATE ENROLL SET STATUS = 'I' WHERE SID = :id
        UPDATE STUDENTS SET MAJOR = :major WHERE SID = :id
    ENDTRANSACTION
CATCH err
    ? err.Code, err.Message, err.Line
ENDTRY
```

Only reaching `ENDTRANSACTION` commits. An error, or leaving the block early, rolls back both tables. `:id` hands a Dot variable to the SQL as a value, never as text pasted into the statement.

A transaction inside another one is an error in version 1, because the engine allows one SQL transaction at a time. A method that saves data joins the transaction its caller has open.

### Rules that differ from DotScript

| Rule | DotScript 1.0 | Dot |
| --- | --- | --- |
| Variables | `$name` | `name`; fields are reached through an object, as `s.LNAME` |
| `LOCAL` | Also seen by the functions you call | Seen only where it is declared |
| `AND` and `OR` | Evaluate both sides | Stop as soon as the answer is known |
| Errors | Checked with `ERROR_STATE()` | `TRY` and `CATCH` |
| Checking | One line at a time as it runs | The whole file is checked before the first line runs |

## Recursion and hierarchies

Hierarchy is a core skill of Dot, because x64base data is already nested: workspaces hold workspaces, memos hold databases, and tables hold trees. One statement, `WALK`, moves through all of them.

```
CLASS Part FOR TABLE PARTS
    TREE KEY PART_ID PARENT PARENT_ID

    METHOD TotalCost()
        LOCAL total = THIS.COST
        FOR EACH p IN THIS.Children()
            total = total + p.TotalCost()
        ENDFOR
        RETURN total
    ENDMETHOD
ENDCLASS

LOCAL bike = Part.Find("BIKE")
? bike.TotalCost()

WALK p FROM bike
    ? SPACE(p.Depth * 2) + p.NAME
ENDWALK
```

Every nested thing answers the same five calls: `Children()`, `Parent()`, `Depth`, `Path` and `Root()`. That makes one interface, `Nested`, for all of these:

| What nests | How it nests today | What `WALK` visits |
| --- | --- | --- |
| Rows in a table | A parent column in the same table | Rows |
| Parts used in many assemblies | A link table, such as a bill of materials | Rows, once per use, with the quantity |
| Workspaces | A parent workspace, up to 32 deep | Workspaces |
| Minidbs | A database in a memo in a database | Databases |
| Relations | A parent table related to child tables, up to 24 deep | Tables, or the related rows |
| Menus and screens | Parent rows in the design tables | Items |

A part used in two places has no single parent or path. So `WALK` returns a visit: the row, plus the parent, path, depth and quantity for that one use. `Parent()` and `Path` belong to the visit, and a part used twice is visited twice.

### Four rules

1. **Recursive methods work like any other call.** Calls sit on the engine's own stack, as in DotScript 1.0, so deep recursion gives a named error and not a crash. The limits are the build settings DotScript already has: 1,000 calls, 16 nested files and 64 nested DEFCMD runs. Calls in both languages count together.
2. **A loop in the data is an error, unless the program says otherwise.** `WALK p FROM bike NOCYCLE` skips a row that is its own ancestor and marks it. The words come from Oracle.
3. **A limit is always announced.** If a walk stops early, the program is told. This is already the house rule for relations.
4. **Order is chosen, not guessed.** `DEPTH FIRST` is the default, `BREADTH FIRST` is the other choice, and `ORDER BY` sorts the children of each parent.

### What the engine does today

I built the engine from development commit `ffd3a77` in a Linux cloud copy on December 30 and tried each piece with a six-part bicycle.

| Piece | Result |
| --- | --- |
| `HIER`, the tree command | **It hangs.** The scan never notices the last row. `HIER VALIDATE` hangs on our own sample table `HIERNODE` too |
| `HIER`, with that scan fixed in my scratch copy only | Add, subtree, children, move and validate all worked. It refused to move a part under its own child |
| Recursive functions in DotScript 1.0 | They work. The DOTSCRIPT\_NEST test, which goes 1,000 calls deep, passed |
| Adding up a tree with a DotScript function | My simple versions gave wrong totals (20 and 70, not 60). All calls share one record pointer, `WHILE` moves a record on each pass, and `GO` and `SKIP` do not take a variable |
| A table joined to itself in SQL | Works: one level of the tree per join |
| A whole subtree by path key in SQL | Works: `WHERE PATH_KEY LIKE '0010.0020%'` |
| `WITH RECURSIVE` in SQL | Refused with a clear message |

The wrong totals are the best argument for Dot. A Dot row is a value of its own, so a recursive call cannot move the caller's place in the table.

The path key is what makes trees fast. It stores each row's full address, such as `100.020.010`, so one read in key order returns a whole subtree already sorted. `HIER` keeps these keys now, but it reads the whole table for every lookup and saves a move one row at a time. Dot's `Tree` needs an index on the path key and one transaction per move.

## Features that make Dot unlike other languages

Each of these already works in the engine through commands. Dot turns it into something a program can hold, pass and return.

| Engine feature | What it is | In Dot |
| --- | --- | --- |
| Nested workspaces | A workspace opens inside another, with its own paths, views and relations | `USING WORKSPACE Term UNDER Campus` |
| Minidb | A whole database sealed in one memo field | `LOCAL db = row.SNAPSHOT.AsDatabase()`, then `db.Tables`, `db.Query(...)` |
| Relations beside SQL | Linked tables you walk, and joins you query, over the same data | `s.Enrollments` follows a declared relation; `QUERY` runs SQL |
| Rules in the database | Required, default and value rules, and foreign keys, live with the tables | `s.Save()` meets the same rules as every other program; `s.Validate()` lists them |
| Self-description | `DESCRIBE` reports tables, queries, functions and agents as data | `Student.Describe()`, and tools that build screens from it |
| Agents | Named jobs with declared inputs, effect and permission | `Agent("MERMAID").Run(...)`, with the permission check unchanged |
| Screens as tables | Forms and menus stored as rows, with inherited handlers | A handler names a Dot method; the screen never holds code |

Rules stay as declared data and never become Dot methods. The ODBC driver and the SQL server have no script engine, so a rule written in Dot would be skipped by every program that comes in through them.

## How Dot and DotScript work together

The two languages call each other through `DO`, and nothing in Dot changes how a `.dts` file runs.

| From | To | How | What crosses |
| --- | --- | --- | --- |
| DotScript or the dot prompt | Dot | `DO payroll.prg WITH 2026, $dept` | Numbers, text, true/false, NULL and arrays of these. DotScript variables have no date type, so the language reference must say how a date crosses |
| Dot | DotScript | `DO nightly.dts` | Same values, and an error in the script arrives as a Dot error |
| Dot | One engine command | `COMMAND "REINDEX ALL"` | Not in version 1. Free text such as COMMIT could break a transaction's promise, so typed calls come first |

Objects stay inside Dot. DotScript receives a row or a result as an array, so the small language needs no new types.

Only values passed on purpose cross the line. A script called from Dot cannot see Dot's `LOCAL` variables, and an array is copied when it crosses.

A `LOCAL` at the top of a `.prg` file belongs to that file. DotScript refuses `LOCAL` outside a function, so this rule is new. To notice an error in a script it called, Dot compares `ERROR_GEN()` before and after the call.

**Minidb and embedded use stay with DotScript.** Dot is an optional build component, so a lean or embedded build has no Dot code in it.

### What `.prg` means

Pull request 1238 (AIF-220) makes `DO` look for a `.prg` file first and then a `.dts` file. In that change a `.prg` still runs as DotScript. If people write DotScript in `.prg` files now, those files would change meaning when Dot arrives.

The fix is a first line. A Dot program starts with `DOT 1.0`, and a `.prg` without that line keeps running as DotScript. That does not change later: an unmarked file is never turned into Dot silently. Old FoxPro `.prg` files are also in the tree, for example in `tools/vfp`, and the first line keeps those from being mistaken for Dot.

- `DO` finds the file first, by today's rules, and only then reads its first line.
- A build without Dot that finds a Dot file says that Dot is not available. It never runs a `.dts` file of the same name instead.
- An unknown version, such as `DOT 9.0`, is refused before anything runs.
- `WITH` is new on `DO`, which today treats the rest of the line as the file name. Quoted file names that contain the word WITH must keep working.
- RUN looks files up the same way as DO, so both follow these rules. DOTSCRIPT stays for .dts files only.

## The name

Dot works as a name, with care about the word standing alone. A light search found no mainstream programming language called Dot.

**DotTalking** is the phrase for programming in Dot, and **DotScripting** is the phrase for writing DotScript. The languages keep their short names, Dot and DotScript. Derald chose both words on December 31.

| Clash | How serious | What to do |
| --- | --- | --- |
| [Graphviz DOT](<https://en.wikipedia.org/wiki/DOT_(graph_description_language)>), a language for drawing graphs | The real one. It has a `dot` program and the `.dot` and `.gv` file types | Never ship a program called `dot`, and never use `.dot` files. We use `.prg` |
| `.dot`, the old Microsoft Word template type | Small | Same rule |
| DOT, short for Dependent Object Types, the theory under Scala 3 | Small, known mostly to language researchers | Nothing |
| Echo Dot, the Polkadot DOT coin, DNS over TLS | They crowd web searches | Say "the Dot language" or "Dot for x64base" in titles |
| Our own dot prompt, and `DOT` as a help catalog name | Confusing in our manual | Say "dot prompt" for the prompt and "Dot" with a capital for the language |

This was not a trademark search. One is worth doing before the name goes on a product page.

## Prior art and credits

Dot borrows ideas only. No outside code is copied.

### Outside x64base

| Source | What Dot takes | What Dot does differently |
| --- | --- | --- |
| [Visual FoxPro `DEFINE CLASS`](<https://learn.microsoft.com/en-us/previous-versions/cazbcf4h(v=vs.90)>) (Microsoft) | Classes written in `.prg` files, with one parent | Row classes take their fields from the table |
| [Clipper](<https://en.wikipedia.org/wiki/Clipper_(programming_language)>) and [Harbour](https://harbour.github.io/doc/harbour.html) | A compiled xBase, code blocks, `CREATE CLASS` | The file is checked whole, then run by the engine |
| [PL/SQL `%ROWTYPE`](https://docs.oracle.com/en/database/oracle/oracle-database/19/lnpls/record-variables.html) (Oracle) | A variable typed from a table | Defaults and rules come too. Oracle leaves them out |
| [OpenEdge ABL](https://docs.progress.com/bundle/openedge-develop-abl-applications/page/Transactions-in-ABL.html) (Progress) | A transaction that follows a block | Only a written `TRANSACTION` block starts one. In ABL many blocks start one without saying so |
| [Ballerina](https://ballerina.io/why-ballerina/data-oriented/) (WSO2) | Queries as part of the language | Plain SQL text inside `QUERY`, so there is one SQL to learn |
| [The Third Manifesto](https://www.dcs.warwick.ac.uk/%7ehugh/TTM/DTATRM.pdf) (Date and Darwen) | The warning that a table has a type but is not a type | The reason `Student` is the row type and `STUDENTS` is an object |
| [Oracle hierarchical queries](https://docs.oracle.com/en/database/oracle/oracle-database/19/sqlrf/Hierarchical-Queries.html) | Level, path, sibling order, and an error on a loop | One walk for tables, workspaces and minidbs alike |
| [PostgreSQL `WITH RECURSIVE`](https://www.postgresql.org/docs/18/queries-with.html) | The standard recursive query, with depth-first or breadth-first order and cycle marking | Same meaning, so ODBC users gain it too |
| [Datalog](https://en.wikipedia.org/wiki/Datalog) | Working only on the rows found in the last round | Used inside the engine, not shown as syntax |
| [MUMPS](https://en.wikipedia.org/wiki/MUMPS) | Hierarchical stored data as a natural part of a language | Trees sit in ordinary tables with rules and indexes |

### Inside x64base

- **Derald** set the direction: a hybrid of procedural and object-oriented, "totally object orient language. or somewhere in between", with workspaces and nesting reflected in the language.
- **Derald** wrote DotScript. **Grok (xAI)** built what version 1.0 added to it: functions, arrays, nesting and error checks. Dot reuses its values, arrays and call frames.
- **ChatGPT (OpenAI)** asked what happens to a result when its workspace closes. That question became the first test in the build order.
- **Copilot (Microsoft)** asked for modules before classes.
- **Gemini (Google)** was first to put the query result ahead of every other idea. Grok, Copilot and ChatGPT agreed.
- **Claude (Anthropic)** wrote the paradigm paper and this brief.
- Codex (OpenAI) reviewed this brief on December 31. It corrected the rules for .prg files, detached rows, shared parts, and opening and saving a minidb, and it advised leaving COMMAND out of version 1.
- Grok (xAI) reviewed this brief on December 31. It found that USING blocks need a temporary workspace, and that value conversion, nested transactions and the call limits were not defined.

## Gaps in the engine

The first slice of Dot needs no change to the engine core (`src/xbase` and the index builders). The gaps below are listed so that none of them is a surprise later.

| Gap | Why Dot cares | Touches the core? |
| --- | --- | --- |
| `HIER` hangs on every tree, and does not use an index | It is the base for `Tree` | No, it lives in `src/dewey` |
| SQL has no `WITH RECURSIVE` | A program needs a whole tree in one query | No, but it changes the SQL layer that ODBC uses |
| A path key has a length limit | At four characters a level, a 60-character key holds 15 levels | No, the design must set the width |
| `SELECT` cannot store its result in a variable | `QUERY` needs it. The typed result object exists already | No |
| Two kinds of value | Expressions know number, text, date, true/false and array. A second, richer list has exact decimals and date-times | No, but it affects every expression |
| `FKEY` records `CASCADE` but does not carry it out | Deleting a branch of a tree must delete or refuse its children | Yes, when it is built |
| Native `COMMIT ALL` saves table by table, not all or nothing | `TRANSACTION` must use the SQL group commit | No, if Dot uses the SQL path |
| A `SELECT` inside a transaction does not see its own unsaved changes | A program that writes and then reads would be surprised | Yes, probably |
| `IMPORT` and `EXPORT` are already data commands | Dot needs another word for loading a module, such as `REQUIRE` | No |

## Build order

Each step ends with a test that must pass before the next one starts. No step is approved yet. Each one moves from sandbox to review, then development, then Derald's approval, then production.

1. **Repair `HIER`.** This waits on the repair queue and must be done before step 5. Steps 2 to 4 do not need it. Fix the scan, use an index, and add a regression test.
2. **Write the language reference and the test programs.** Grammar, value rules and error codes come first, as they did for DotScript 1.0.
3. **First working slice.** Functions, private locals, temporary workspaces, basic TRY and CATCH, `QUERY`, `FOR EACH`, `USING WORKSPACE`, and the check of the whole file before it runs. Test: join `STUDENTS` and `ENROLL` in a child workspace, close it, and still print the rows, including a student with no matching ENROLL row.
4. **Files as modules, then classes.** Row classes, workspace classes, methods, one parent, recursion. Test: a class over a flat table, with no tree, adds up correctly.
5. **Hierarchies.** `WALK`, the `Nested` interface, trees on an indexed path key, and `WITH RECURSIVE` in SQL. Tests: the six-part bicycle costs 60, a part used twice counts twice with its quantities, a loop in the data gives an error, and a tree deeper than the limit says so.
6. **Transactions and errors.** `TRANSACTION`, `TRY` and `CATCH` across two tables.
7. **The rest of the objects.** Minidbs, agents, and screen handlers that call Dot methods.

### Where Grok can help

The brief is open to every project AI for peer review. Grok fits best in three places; the second and third still need Derald's yes:

- Review this brief against DotScript 1.0, which it built, and look for rules that clash.
- Review the grammar in step 2 before any code.
- Build steps 3 and 4 on the call stack and arrays it already wrote, with Claude as the reviewer.

## Decisions for Derald

These are yours. Change the text, or leave a comment on a row.

| # | Question | Recommendation | Why |
| --- | --- | --- | --- |
| 1 | How is a Dot program told apart from DotScript in a `.prg` file? | A first line, `DOT 1.0` | Nothing written today changes meaning |
| 2 | How object oriented is Dot? | Classes with one parent. Plain functions are allowed too. Writing your own interfaces comes later (row 12) | A ten-line program should not need a class |
| 3 | Where do methods live? | In `.prg` files, under git | They can be reviewed and compared. Rules stay in the database |
| 4 | Is a `LOCAL` private? | Yes, in Dot only | A recursive call must not see or change its caller's variables |
| 5 | What happens when a tree contains a loop? | An error, with `NOCYCLE` to allow it | Bad data should be found, not hidden |
| 6 | Can a minidb carry Dot code? | Not in version 1 | Minidb stays simple, as you asked. The sealed format can take it later |
| 7 | Should `WITH RECURSIVE` be its own SQL ticket? | Yes, before step 5 | DotScript, ODBC and Dot all gain from it |
| 8 | Repair `HIER` now? | Decided December 30: not now. It goes on the repair queue | Derald: nobody uses it yet, and it needs more development |
| 9 | May Grok review this brief? | Decided December 31: yes, and the other AIs too, as peer review on the BBS | It built the 1.0 additions to DotScript and knows where the two would clash |
| 10 | Is a workspace an object, with its versions as layers? | Decided December 31: yes, by encapsulation and inheritance | Derald: it should work that way. The class names are still proposals |
| 11 | May a USING block open a temporary workspace? | Decided December 31: yes, for USING blocks only. WORKSPACE NEW stays durable | Found by Grok. The ruling of August 23 says a workspace is durable from birth, so this is a narrow exception |
| 12 | Should programmers write their own interfaces in version 1? | Decided December 31: no, later. The built-in Nested interface stays | Grok would remove this one first. It can be added later without changing programs |

## Sources

Engine facts come from the x64base development tree at commit `ffd3a77` (December 30, 2026). The main files are:

- `docs/maintenance/lanes/dotscript_language/DOTSCRIPT_PARADIGM_RFC_V1.md`, the paradigm paper of December 7
- `docs/maintenance/OBJECT_ORIENTED_DATA_PLACEHOLDER_V1.md`, the note on object-oriented data (DQ-0061)
- `docs/maintenance/DOTSCRIPT_FUNCTIONS_SPEC_V1.md` and `docs/manuals/developer/dev/dev-06-dotscript.md`, DotScript 1.0
- `docs/maintenance/INDEX_OBJECT_DESIGN_NOTE_V1.md`, the index object
- `docs/maintenance/AIF120_MINIDB_BROWSER_PLAN_V1.md`, a plan for walking databases inside databases
- `src/dewey/hierarchy_service.cpp`, the tree service behind `HIER`
- docs/manuals/user/workspaces-and-minidbs.md, include/xbase/workspace\_membership.hpp and FIELD\_RULES\_PER\_DATABASE\_SCOPING\_V1.md, the workspace layers and rule inheritance (read at commit 7dee51ba, December 31)

The views of the outside AIs come from the project's own notes of their replies, not from the full replies.

Outside pages opened for this brief are linked where they are used, in the name check and the prior art table. Dependent Object Types and the web-search clashes come from search results only.
