// @dottalk.file v1
// subsystem: include
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace edref {

// What an entry IS. Before 2026-08-15 every entry was implicitly a concept
// page, so 29 entries sat in one undifferentiated pile and the catalog could
// not tell a definition from a drill.
//
// LAB IS DELIBERATELY ABSENT (owner ruling 2026-08-15): labs stay in LabTalk.
// EDREF points at them via `lab_ref` and does not hold them. One home per
// artifact -- the same rule that keeps the theme control in one place.
enum class Kind {
    Concept,     // what a thing is. The 29 originals.
    Example,     // worked, and RUNNABLE -- pair with script_ref.
    Exercise,    // the student produces something.
    StudyGuide,  // review / end-of-chapter consolidation.
    Assessment,  // self-check with a knowable answer.
    Glossary,    // terminology lookup.
};

// Who the entry is pitched at. Owner 2026-08-15: college is the target, and
// high-school AP is a good target too. Both is the default because most
// concept text serves both, and marking the exceptions is cheaper than
// marking the rule.
enum class Level {
    Both,
    Ap,       // AP Computer Science scope.
    College,  // assumes more, e.g. complexity analysis.
};

struct Item {
    const char* topic;    // canonical upper-case topic name
    const char* syntax;   // short form / heading
    const char* summary;  // full teaching text
    bool supported;       // whether the topic reflects current DotTalk++ behavior

    // One sentence, <= 80 chars. THE COMPILED FALLBACK'S ENTIRE TEXT.
    //
    // Positioned here, immediately after `supported`, on purpose: C++20 forbids
    // mixing designated and positional initialisers in one braced list, so a
    // field the 29 existing positional entries must supply cannot sit after the
    // designated-only block below. It is the fifth positional slot.
    //
    // Why it exists (measured 2026-08-16). HELP_TOPIC.TITLE is C80 and, for all
    // 29 ED rows, merely echoes TOPIC -- helpdata_export_dbf.cpp:362 sets
    // `row.title = command.empty() ? key : command`. Meanwhile SUMMARY is C200
    // and every one of the 29 rows sits at 195-200 chars: it is the prose HARD
    // TRUNCATED, not a summary, so it reads as a sentence cut in half. So the
    // catalog had no one-line summary anywhere, in either the header or the DBF.
    // SYSTEM rows already use TITLE meaningfully (138 of 138), so filling it for
    // ED follows existing practice rather than bending the schema.
    //
    // 80 is a discipline, not a limit to fill: if it does not fit in a sentence
    // it is not a summary.
    const char* title = "";

    // --- added 2026-08-15, BEFORE population, deliberately -------------------
    // Every field below carries a default, so the 29 existing brace
    // initialisers still compile unchanged (C++20 permits aggregates with
    // default member initialisers). New entries should use designated
    // initialisers: { .topic = "...", .kind = Kind::Exercise, ... }.
    // CORRECTED (AIF-225): write them POSITIONALLY, every field in order, as
    // the EX_ entries do. Every tool that reads this file (edrefcheck_v1,
    // edref_csv_v1, refcheck_v1, the reference inventory) finds an entry by
    // its opening brace and name, and would silently skip a designated one.
    //
    // Doing this at 29 entries rather than 200 is the whole point. The shape
    // of a catalog is cheap to change while it is still mostly empty and
    // ruinous afterwards.

    Kind kind = Kind::Concept;
    Level level = Level::Both;

    // Reading order. 0 means unplaced -- a topic that exists but has not been
    // given a home in the syllabus yet. A vector has array order; a course
    // needs a stated one, and the difference should be visible.
    int sequence = 0;

    // Comma-separated topic names that must be understood first. This is the
    // syllabus DAG: INDEX needs TABLE_RECORD_FIELD, PROJECTION needs RELATION.
    // Checkable -- a prereq naming a topic that does not exist is a defect a
    // tool can find, which is more than most curricula can say.
    const char* prereq = "";

    // Path, repo-relative, to a .dts script that DEMONSTRATES this entry.
    //
    // This is the field that makes EDREF unlike a textbook. Point it at a
    // script under tests/ and the regression harness EXECUTES the teaching
    // material. An example that stops working breaks a test instead of
    // quietly misleading a student for a year. Every programming text ever
    // printed contains code that no longer runs; this one is structurally
    // incapable of it.
    //
    // Empty means "no script yet", which is honest. It does NOT mean "no
    // script needed" -- tools/fullstack_docs/edrefcheck_v1.py reports the
    // count of Example entries lacking one, because an unrunnable example is
    // the thing this field exists to prevent.
    const char* script_ref = "";

    // LabTalk lab this entry leads into, by id. EDREF does not hold labs.
    const char* lab_ref = "";
};

inline const char* kind_name(Kind k) {
    switch (k) {
        case Kind::Concept:    return "concept";
        case Kind::Example:    return "example";
        case Kind::Exercise:   return "exercise";
        case Kind::StudyGuide: return "study-guide";
        case Kind::Assessment: return "assessment";
        case Kind::Glossary:   return "glossary";
    }
    return "concept";
}

inline const char* level_name(Level l) {
    switch (l) {
        case Level::Both:    return "ap+college";
        case Level::Ap:      return "ap";
        case Level::College: return "college";
    }
    return "ap+college";
}

inline const std::vector<Item>& catalog() {
    static const std::vector<Item> k = {

        {
            "INTRO",
            "INTRO",
R"(DotTalk++ Educational Reference

Purpose
    EDREF is the instructional help catalog for learning DotTalk++ as a system.

What belongs here
    - programming concepts shown by DotScript and command flow
    - data concepts such as tables, records, fields, indexes, and relations
    - engine concepts such as metadata, tuple projection, ordering, buffering
    - practical examples written in the style of DotTalk++ commands

What does not belong here
    - FoxPro compatibility syntax reference itself
    - raw command catalog material already kept in foxref.hpp / dotref.hpp

Teaching approach
    This file explains the system in plain language.
    It is meant to answer:
        "What is this feature for?"
        "How do I think about it?"
        "What is the simplest example?"
        "How does it relate to the larger engine?" )",
            true,
            "What EDREF is, and what belongs in it."
        },

        {
            "MODEL",
            "SYSTEM MODEL",
R"(How to think about DotTalk++

DotTalk++ is best understood as four layers working together:

1. Command Layer
    The CLI accepts commands such as:
        USE
        SELECT
        LIST
        SET ORDER
        SET RELATION
        REL ENUM

2. Data Layer
    The engine works with:
        tables
        records
        fields
        indexes
        relations

3. Logic Layer
    DotScript and command execution provide:
        sequential flow
        decision flow
        looping flow
        expression evaluation

4. View / Projection Layer
    Results are shown through:
        LIST
        DISPLAY
        TUPLE
        SMARTLIST
        REL ENUM
        browser commands

A practical mental model
    Table       = stored rows
    Record      = one row
    Field       = one column value in a row
    Index       = alternate ordered path through rows
    Relation    = parent-child path between tables
    Tuple       = projected logical row, possibly across multiple tables )",
            true,
            "DotTalk++ understood as four layers working together."
        },

        {
            "SEQUENTIAL",
            "SEQUENTIAL EXECUTION",
R"(Programming Construct 1: Sequential Flow

Definition
    Sequential flow means commands run one after another in the order written.

Why it matters
    Most DotTalk++ scripts are fundamentally sequential.
    The result of one step prepares the next step.

Example
    WORKSPACE OPEN DBF
    SELECT STUDENTS
    SET INDEX TO students.cdx
    SET ORDER TO TAG LNAME
    LIST 5

What happens
    1. Open tables
    2. Select STUDENTS
    3. Attach the container
    4. Activate the LNAME order
    5. Print rows

Teaching point
    In sequential flow, state accumulates.
    Later commands depend on earlier commands.

Common mistake
    Forgetting that SELECT changes the active work area before the next command runs.)",
            true,
            "Commands run in order, one after another: the first control construct."
        },

        {
            "DECISION",
            "DECISION / IF",
R"(Programming Construct 2: Decision Flow

Definition
    Decision flow chooses between alternatives based on a condition.

Current DotTalk++ form
    IF <expr>
        ...
    ELSE
        ...
    ENDIF

Concept
    IF asks a yes/no question.
    If true, the IF branch runs.
    Otherwise, the ELSE branch runs, if present.

Example
    IF GPA > 3.5
        ECHO HONOR STUDENT
    ELSE
        ECHO REGULAR STUDENT
    ENDIF

Educational importance
    This is how a script becomes selective instead of merely linear.

Typical uses
    - react to a calculation
    - guard a destructive operation
    - separate normal and exceptional paths

Teaching point
    Decision logic is about controlling execution, not merely testing truth.)",
            true,
            "IF and ELSE choose between alternatives on a condition."
        },

        {
            "LOOPS",
            "LOOPS",
R"(Programming Construct 3: Iteration / Looping

Definition
    A loop repeats work.

DotTalk++ loop families
    LOOP ... ENDLOOP
    WHILE ... ENDWHILE
    UNTIL ... ENDUNTIL
    SCAN ... ENDSCAN

1. LOOP
    Repeats a fixed number of times.

    Example
        LOOP 3 TIMES
            ECHO HELLO
        ENDLOOP

2. WHILE
    Repeats over records while a condition stays true.
    Each turn moves to the next record. It stops at the end of the table.

    Example
        GO TOP
        WHILE GPA > 3.0
            DISPLAY
        ENDWHILE

3. UNTIL
    Repeats over records until a condition becomes true.
    It also moves one record each turn.

4. SCAN
    Record-oriented loop over table rows.

    Example
        SCAN
            TUPLE *
        ENDSCAN

Teaching point
    LOOP n is the loop for counting.
    WHILE, UNTIL and SCAN walk through the records of a table. With no table
    open, WHILE and UNTIL run once and stop, so WHILE counter < 10 does not
    count to 10.)",
            true,
            "LOOP, WHILE, UNTIL and SCAN: four ways to repeat work."
        },

        {
            "SCAN",
            "SCAN AS A DATA LOOP",
R"(SCAN deserves special emphasis.

What SCAN is
    SCAN is not just a general loop.
    It is a record-processing loop tied to the current work area.

What it does
    It iterates record by record through the active table context,
    respecting the current order and, where applicable, filtering behavior.

Example
    SELECT BUILDING
    SCAN
        TUPLE *
    ENDSCAN

What students should learn
    - SCAN is the database equivalent of "for each row"
    - SCAN makes table traversal explicit
    - SCAN is usually more educational than hiding iteration inside a command

Related idea
    LIST shows records.
    SCAN processes records.)",
            true,
            "The record-oriented loop: a loop that knows about rows."
        },

        {
            "STATE",
            "ENGINE STATE",
R"(State is one of the most important DotTalk++ concepts.

Definition
    State means the current internal condition of the session.

Examples of session state
    - current work area
    - current table
    - current record pointer
    - active order/tag
    - active filter
    - relation graph
    - buffering on/off
    - path settings

Why it matters
    Commands do not operate in a vacuum.
    They operate against the current state.

Example
    SELECT STUDENTS
    SET ORDER TO TAG LNAME
    SEEK TAYLOR

Here SEEK depends on:
    - STUDENTS being current
    - an order being active
    - the key format of that order

Teaching point
    Learning DotTalk++ means learning stateful programming.)",
            true,
            "What the engine remembers between one command and the next."
        },

        {
            "WORKAREA",
            "WORK AREAS",
R"(A work area is an active slot that can hold an open table.

Think of it as
    a numbered table handle
    or
    a live table workspace

Typical commands
    SELECT
    AREA
    DBAREA
    DBAREAS
    WORKSPACE OPEN DBF

Example
    SELECT STUDENTS
    SELECT ENROLL

Meaning
    SELECT switches the active work area to the named table.

Why work areas matter
    Relations, tuple projections, and cross-area logic all depend on multiple
    open tables existing at the same time.

Teaching point
    A work area is not merely a filename.
    It is a live operational context.)",
            true,
            "An active slot that can hold one open table."
        },

        {
            "TABLE_RECORD_FIELD",
            "TABLE / RECORD / FIELD",
R"(Core data hierarchy

Table
    A collection of records with a defined structure.

Record
    One row in a table.

Field
    One named value inside a record.

Example
    Table: STUDENTS
    Record: the current student row
    Fields:
        SID
        LNAME
        FNAME
        GPA

Typical commands
    STRUCT
    FIELDS
    DISPLAY
    TUPLE *
    REPLACE FNAME WITH "Derald"

Teaching point
    Most command behavior becomes clearer once this hierarchy is firm:
        table > record > field )",
            true,
            "The core hierarchy: tables hold records, records hold fields."
        },

        {
            "METADATA",
            "METADATA",
R"(Metadata = data about data.

Examples of metadata in DotTalk++
    - field names
    - field types
    - field lengths
    - decimal counts
    - record length
    - active order name
    - index file name
    - table path
    - logical table name

Commands that expose metadata
    STRUCT
    FIELDS
    AREA
    STATUS
    SHOW
    TUPTALK PUSH ROW / PUSH ALL

Why metadata matters
    Metadata is how the engine knows how to interpret bytes as meaningful values.

Educational use
    Metadata teaches students that a database row is not just raw text.
    It is structured according to schema rules.

Important distinction
    Data      = "Taylor"
    Metadata  = field FNAME, type C, len 15 )",
            true,
            "Data about data: what the engine knows about your tables."
        },

        {
            "SCHEMA",
            "SCHEMA / DDL",
R"(Schema means the structural definition of a table or dataset.

A schema answers questions like
    - what fields exist?
    - what types are they?
    - how wide are they?
    - what tables belong to this dataset?

Commands related to schema and live state
    DDL       - schema/definition work
    STRUCT    - current table structure
    FIELDS    - current table field list
    VALIDATE  - validation work
    WORKSPACE - live open-area/session layout, not schema definition

Compatibility notes
    SCHEMA is a deprecated alias for DDL.
    SCHEMAS is a deprecated compatibility shim for WORKSPACE.

Educational value
    Schema is the bridge between storage and meaning.

Example
    STUDENTS:
        SID       N(8,0)
        LNAME     C(20)
        FNAME     C(15)
        DOB       D
        GPA       N(4,2)

Teaching point
    Without schema, bytes are only bytes.
    With schema, bytes become records and fields.)",
            true,
            "The structural definition of a table or dataset."
        },

        {
            "INDEX",
            "INDEXES AND ORDERING",
R"(An index provides an alternate path through records.

Physical order
    The natural storage order in the table.

Indexed order
    An order defined by a tag or key expression.

Typical commands
    SET INDEX TO students.cdx
    SET ORDER TO TAG LNAME
    TOP
    SEEK TAYLOR
    FIND TAYLOR

Why indexes matter
    They change navigation behavior.
    They make seeks possible.
    They define logical ordering independent of physical storage order.

Teaching point
    An index does not usually change the record data itself.
    It changes how the engine reaches the records.)",
            true,
            "An alternate path through records, without moving them."
        },

        {
            "ORDER",
            "ORDER AND NAVIGATION",
R"(Order means the currently active navigation sequence.

Examples
    physical order
    LNAME order
    FNAME order

Commands
    SET ORDER TO TAG LNAME
    SET ORDER TO 0
    ASCEND
    DESCEND
    TOP
    BOTTOM
    SEEK
    FIND

Educational point
    TOP is not an abstract idea.
    TOP means "first row in the current order."

So:
    TOP in physical order may differ from
    TOP in indexed order.

This is one of the most important database-learning moments in DotTalk++.)",
            true,
            "The navigation sequence currently in force."
        },

        {
            "FILTER",
            "FILTERING",
R"(Filtering limits visible or processed rows according to a condition.

Common surfaces
    SET FILTER TO <expr>
    LOCATE FOR <expr>
    COUNT FOR <expr>
    SMARTLIST ... FOR <expr>
    SCAN FOR <expr>

Concept
    A filter is a logical gate placed in front of the row stream.

Example
    SMARTLIST 10 FOR GPA >= 3.5

Teaching point
    Filtering is not the same as ordering.
    Ordering rearranges rows.
    Filtering removes non-matching rows from consideration.)",
            true,
            "Limiting which rows are visible, by a condition."
        },

        {
            "PREDICATE",
            "PREDICATES AND BOOLEAN LOGIC",
R"(A predicate is a true/false expression.

Examples
    GPA > 3.5
    LNAME = "TAYLOR"
    GPA >= 2 AND GPA <= 4

Used by
    IF
    LOCATE
    COUNT
    WHERE
    SMARTLIST
    SET FILTER

Boolean logic words
    AND
    OR
    NOT

Teaching point
    Predicates are the language of selection.
    They control decisions, filters, and searches.)",
            true,
            "A true/false expression that decides what qualifies."
        },

        {
            "EXPRESSION",
            "EXPRESSIONS",
R"(An expression is something the engine evaluates to produce a value.

Kinds of expressions
    numeric
    character
    date
    logical

Examples
    1 + 2
    UPPER("abc")
    GPA + 0.01
    DATE() + 2
    LNAME = "TAYLOR"

Commands using expressions
    CALC
    EVAL
    REPLACE
    IF
    LOCATE
    SMARTLIST

Teaching point
    Expressions produce values.
    Predicates are expressions whose value is true or false.)",
            true,
            "Something the engine evaluates to produce a value."
        },

        {
            "TUPLE",
            "TUPLE / LOGICAL ROW",
R"(A tuple is a projected logical row.

Why tuple matters
    A tuple does not have to be identical to one physical DBF record.
    It can be:
        - all fields from one area
        - selected fields from one area
        - mixed fields from several areas

Examples
    TUPLE *
    TUPLE LNAME,FNAME
    TUPLE #11.*
    TUPLE #9.*,#11.LNAME

Educational meaning
    Tuple is your view of the data.
    It is the row as selected for output or processing.

This is a major bridge toward relational thinking.)",
            true,
            "A projected logical row, assembled across related areas."
        },

        {
            "RELATION",
            "RELATIONS",
R"(A relation connects a parent table to a child table.

Example
    STUDENTS -> ENROLL ON SID
    ENROLL   -> CLASSES ON CLS_ID

Meaning
    If the current STUDENTS row has SID = 50000020,
    the child ENROLL rows with that SID are related rows.

Public surfaces
    SET RELATION TO SID INTO ENROLL
    REL ADD STUDENTS ENROLL ON SID
    REL LIST
    REL LIST ALL
    REL REFRESH

Teaching point
    Relations are the backbone of multi-table thinking.
    They let a current parent row lead you into matching child rows.)",
            true,
            "A declared link from a parent table to a child table."
        },

        {
            "REL_ENUM",
            "REL ENUM",
R"(REL ENUM is the relation-walk projection engine.

What it does
    It walks a relation path and emits tuple rows.

Example
    REL ENUM LIMIT 10 ENROLL CLASSES TASSIGN TEACHERS TUPLE ;
        STUDENTS.SID,STUDENTS.LNAME,ENROLL.CLS_ID,CLASSES.CID,TEACHERS.LNAME

How to think about it
    Start at current parent row.
    Walk child by child.
    For each complete path, emit one logical row.

Educational value
    REL ENUM is the clearest current demonstration that DotTalk++
    is more than a single-table shell.
    It is a relation-aware projection engine.)",
            true,
            "The relation-walk projection engine."
        },

        {
            "ENUM",
            "ENUMERATION",
R"(Enumeration means generating a sequence of results one by one.

Examples in DotTalk++
    - SCAN enumerates records
    - LIST enumerates visible rows for display
    - REL ENUM enumerates relation paths
    - directory commands enumerate files

Why the concept matters
    Many engine features are fundamentally enumerators.

Teaching point
    Enumeration is how a system turns stored data into a visible stream of results.)",
            true,
            "Generating a sequence of results one at a time."
        },

        {
            "BUFFERING",
            "TABLE BUFFERING",
R"(Buffering means changes are staged before permanent commit.

Commands
    TABLE ON
    REPLACE ...
    COMMIT
    ROLLBACK   (planned/deferred in some contexts)

Observed model
    With TABLE ON:
        TUPLE may show buffered values immediately
        LIST may still show persisted/indexed values until COMMIT

Educational point
    Buffering separates:
        working state
        persisted state

This is a classic database concept and an important teaching tool.)",
            true,
            "Staging changes before they become permanent."
        },

        {
            "COMMIT",
            "COMMIT",
R"(COMMIT makes staged changes permanent.

What COMMIT means here
    - write buffered field changes to disk
    - clear stale/buffered state
    - possibly rebuild index state when needed

Why COMMIT matters educationally
    It teaches that editing is often a two-step process:
        1. stage
        2. persist

Contrast
    REPLACE without buffering may write directly.
    REPLACE with TABLE ON stages first, then COMMIT finalizes.)",
            true,
            "Making staged changes permanent."
        },

        {
            "PROJECTION",
            "PROJECTION",
R"(Projection means choosing which columns/fields to show.

Examples
    TUPLE LNAME,FNAME
    LIST FIELDS LNAME,FNAME
    REL ENUM ... TUPLE STUDENTS.SID,TEACHERS.LNAME

Educational point
    Projection is one of the three great data operations:
        selection   = which rows
        ordering    = in what sequence
        projection  = which columns )",
            true,
            "Choosing which fields to show."
        },

        {
            "NAVIGATION",
            "NAVIGATION",
R"(Navigation means moving the current record pointer.

Common navigation commands
    TOP
    BOTTOM
    SKIP
    GOTO
    SEEK
    FIND
    LOCATE

Important idea
    Many commands are pointer-sensitive.
    They use "current row" as their starting context.

Teaching point
    Navigation is to a database session what cursor movement is to an editor.)",
            true,
            "Moving the current record pointer."
        },

        {
            "SEARCH",
            "SEARCH AND MATCHING",
R"(DotTalk++ offers several search styles.

SEEK
    exact key search using current order/index

FIND
    search in current order/index context

LOCATE
    predicate-based search

SET FILTER / SMARTLIST
    visible subset driven by conditions

Educational point
    Not all searches are the same.
    Some are key-based.
    Some are predicate-based.
    Some are display-based.)",
            true,
            "SEEK, FIND and LOCATE: several search styles, different costs."
        },

        {
            "SCRIPT",
            "DOTSCRIPT",
R"(DotScript is the scripting surface of DotTalk++.

Purpose
    - automate repetitive commands
    - build regression tests
    - teach execution flow
    - preserve reproducible scenarios

Why it matters educationally
    DotScript turns interactive use into programming.

DotScript demonstrates
    sequential execution
    decision blocks
    loops
    command composition
    testing discipline )",
            true,
            "DotScript: the repeatable, scriptable surface of the shell."
        },

        {
            "TESTING",
            "REGRESSION AND TESTING",
R"(Testing is central to DotTalk++ development.

Observed style in this system
    - script-driven regression runs
    - canaries for known failures
    - safe / destructive separation
    - manual sections clearly marked

Educational value
    This teaches disciplined engineering:
        test what works
        document what fails
        preserve reproducible runs
        separate stable behavior from experiments )",
            true,
            "Why testing sits at the centre of DotTalk++ development."
        },

        {
            "EDUCATIONAL_USE",
            "HOW TO STUDY THIS SYSTEM",
R"(A practical study order

1. Open a table
    USE STUDENTS
    STRUCT
    FIELDS
    LIST 5

2. Learn navigation
    TOP
    SKIP 1
    BOTTOM
    RECNO

3. Learn ordering
    SET INDEX TO students.cdx
    SET ORDER TO TAG LNAME
    TOP
    LIST 5

4. Learn predicates
    LOCATE LNAME = Taylor
    SMARTLIST 5 FOR GPA >= 3.5

5. Learn tuple projection
    TUPLE *
    TUPLE LNAME,FNAME

6. Learn relations
    SET RELATION TO SID INTO ENROLL
    REL LIST

7. Learn relation traversal
    REL ENUM ...

8. Learn buffering
    TABLE ON
    REPLACE ...
    COMMIT

9. Learn scripting
    IF / ELSE / ENDIF
    LOOP / ENDLOOP
    SCAN / ENDSCAN

10. Run the CS101 examples, in this order
    HELP /ED EX_VALUES        values, types and text
    HELP /ED EX_DECISIONS     IF, ELSE, and one answer out of many
    HELP /ED EX_LOOPS         counting and adding up
    HELP /ED EX_BITS          binary, letters, true and false
    HELP /ED EX_FUNCTIONS     functions and recursion
    HELP /ED EX_SORTING       arrays, a sort, and counting its work
    HELP /ED EX_STACKS        a stack and a queue

Teaching principle
    Move from single table -> ordered navigation -> predicate logic ->
    projection -> relations -> scripting.)",
            true,
            "A practical study order through these topics."
        },

        {
            "GLOSSARY",
            "GLOSSARY",
R"(Quick glossary

Alias
    Name used to refer to a table/work area.

Buffer
    Temporary staged change area before persistence.

Child
    Related table reached from a parent.

Current area
    The active work area.

Current record
    The row at the current record pointer.

Enum / enumerate
    Emit results one by one.

Field
    A named value within a record.

Index
    Ordered access path.

Metadata
    Structural information about data.

Order
    Current sequence used for navigation.

Parent
    Table from which relation traversal begins.

Predicate
    True/false expression.

Projection
    Selection of fields/columns for output.

Record
    One row.

Relation
    Parent-child matching rule between tables.

Schema
    Structural definition of a table/dataset.

Sequential flow
    Execute one command after another.

State
    The live session condition.

Tuple
    Logical projected row.

Work area
    Active open-table slot.)",
            true,
            "Quick definitions for the vocabulary used throughout."
        },

        // --- CS101 examples (AIF-225) ---------------------------------------
        // Each runs the script named in script_ref. The lines under
        // "You should see" are compared with a real run, line by line, by
        // src/tests/test_cs101_examples_cli.py: change one and the other must
        // change too. Topic list: labtalk/CS101_TOPIC_MAP_v0.md.

        {
            "EX_VALUES",
            "EXAMPLE 1: VALUES, TYPES AND TEXT",
R"(CS101 example 1: variables, types, expressions and strings

Idea
    A variable is a name for a value. An expression works out a new value.
    A value has a type: number, text, true/false, date.

Before you run it
    Write down what you expect for 7 apples shared by 2 friends.
    What should "1" + "1" give?

You should see
    each friend gets: 3.5
    whole apples each: 3
    apples left over: 1
    total is still: 70
    upper case: LOVELACE
    how many letters: 8
    the first four: love
    joined: Ada lovelace
    2
    a11

What it means
    - VAR stores a value. Read it back with a $ in front: $apples.
    - total keeps 70 after apples changes. It stored the answer, not the sum.
    - "1" + "1" gives 2 here, not 11. Text that looks like a number is added
      as a number. "a1" + "1" is joined, because a1 is not a number.

Try it
    Change 7 and 2. When is nothing left over?)",
            true,
            "Name a value, work with it, and see how text and numbers differ.",
            Kind::Example, Level::Both, 1,
            "EXPRESSION",
            "dottalkpp/data/scripts/cs101/values.dts"
        },

        {
            "EX_DECISIONS",
            "EXAMPLE 2: DECISIONS",
R"(CS101 example 2: IF, ELSE, and choosing one of many

Idea
    IF asks a yes/no question. To choose among many answers, ask several
    questions in order and stop at the first yes. Other languages write this
    as CASE or SWITCH. DotScript has no such statement yet, but its SQL
    queries do: HELP /ED EX_CASE.

Before you run it
    Write down the grades for 95, 87, 70 and 12.

You should see
    pass
    95 gets: A
    87 gets: B
    70 gets: C
    12 gets: F
    95 with the order wrong: C

What it means
    - 95 is also over 80 and over 70. It gets an A because 90 is asked first.
    - Ask about 70 first and everyone who passes gets a C. Nothing crashes.
      The program is simply wrong.
    - 70 gets a C because the question is >= and not >. Always test the edge.

Try it
    Add a D for 60 to 69. Where does its question have to go?)",
            true,
            "IF and ELSE at work, and how to choose one answer out of many.",
            Kind::Example, Level::Both, 2,
            "DECISION, EX_VALUES",
            "dottalkpp/data/scripts/cs101/decisions.dts"
        },

        {
            "EX_LOOPS",
            "EXAMPLE 3: LOOPS",
R"(CS101 example 3: counting, adding up, and a loop inside a loop

Idea
    A loop repeats work. Most loops keep two variables: one that counts and
    one that collects the answer.

Before you run it
    Work out 1 + 2 + ... + 10 by hand. What will i be when the loop ends?

You should see
    1 + 2 + ... + 10: 55
    i ends at: 11
    3 rows of 4 seats: 12
    WHILE k < 3 left k at: 1

What it means
    - i ends at 11, not 10. It is raised once more after the last addition.
    - The inner loop runs completely for each turn of the outer loop: 3 * 4.
    - WHILE here is a loop over records. With no table open there is no next
      record, so it stops after one turn. To count, use LOOP n.

Try it
    Add up only the even numbers from 2 to 20.)",
            true,
            "Count, add up, and put a loop inside a loop.",
            Kind::Example, Level::Both, 3,
            "LOOPS, EX_VALUES",
            "dottalkpp/data/scripts/cs101/loops.dts"
        },

        {
            "EX_BITS",
            "EXAMPLE 4: BINARY, LETTERS AND LOGIC",
R"(CS101 example 4: binary numbers, character codes, and true/false logic

Idea
    A computer stores everything as 0 and 1. Numbers, letters and yes/no
    answers are different ways to read the same bits.

Before you run it
    Write 13 as a sum of 8, 4, 2 and 1, using each at most once.

You should see
    remainder: 1
    remainder: 0
    remainder: 1
    remainder: 1
    13 in binary: 1101
    back again: 13
    the code of A: 65
    the letter with code 66: B
    from A to a: 32
    AND: stay in
    OR: walk
    NOT: take a coat

What it means
    - Halve the number and keep each remainder. Read them from last to first.
    - ASC gives the number behind a letter. CHR goes the other way.
    - AND needs both. OR needs one. .NOT. turns the answer around.
    - Here 1101 is a decimal number made of ones and zeros, so this way only
      suits small numbers.

Try it
    Turn 10 into binary. Then make LOOP 4 into LOOP 5 and try 21.
    ASCII RANGE 65 90 prints the capital letters.)",
            true,
            "Turn 13 into binary, letters into numbers, and combine yes and no.",
            Kind::Example, Level::Both, 4,
            "PREDICATE, EX_DECISIONS, EX_LOOPS",
            "dottalkpp/data/scripts/cs101/bits.dts"
        },

        {
            "EX_FUNCTIONS",
            "EXAMPLE 5: FUNCTIONS AND RECURSION",
R"(CS101 example 5: functions, local names and recursion

Idea
    A function gives a piece of work a name. Values go in, one comes back.
    Recursion is a function that calls itself on a smaller problem. It needs
    a case where it stops.

Before you run it
    Work out 5 * 4 * 3 * 2 * 1. Guess how many calls FIB(10) takes.

You should see
    3 by 4: 12
    two areas added: 13
    inside, x is: 99
    outside, x is still: 1
    5 * 4 * 3 * 2 * 1: 120
    the 10th Fibonacci number: 55
    calls it took: 177

What it means
    - LOCAL gives the function an x of its own. The x outside is not touched.
    - FACT stops at 1. Without that line it would call itself until the
      engine refuses, at 1000 calls deep.
    - FIB works out the same small answers again and again: 177 calls for
      one number. Right is not the same as fast.

Try it
    Write a function that gives the larger of two numbers.
    How many calls does FIB(15) take?)",
            true,
            "Write a function, keep its names private, and let it call itself.",
            Kind::Example, Level::Both, 5,
            "SCRIPT, EX_DECISIONS",
            "dottalkpp/data/scripts/cs101/functions.dts"
        },

        {
            "EX_SORTING",
            "EXAMPLE 6: ARRAYS, SORTING AND COST",
R"(CS101 example 6: arrays, a sort, and counting its work

Idea
    An array holds many values under one name. The first place is number 1.
    Bubble sort compares neighbours and swaps them when they are the wrong
    way round, again and again, until all are in order.

Before you run it
    Sort 5 1 4 2 3 by hand, swapping neighbours only. Count your swaps.

You should see
    first: 5
    last: 3
    place 1: 1
    place 2: 2
    place 3: 3
    place 4: 4
    place 5: 5
    compares: 16
    swaps: 6
    compares for 5 items: 16
    compares for 50 items: 2401
    compares for 500 items: 249001

What it means
    - Ten times as many items is more than a hundred times as much work.
      That growth is what "time complexity" is about.
    - The last three lines come from a formula, (n - 1) * (n - 1). Only the
      five-item sort was really run.
    - An array here has a fixed size. It cannot grow. LEN counts the letters
      of its printed form, not its items.

Try it
    Start with the five numbers already in order. Which count changes?
    HELP /ED INDEX shows how a database avoids sorting every time.)",
            true,
            "Sort five numbers, count the work, and see how the work grows.",
            Kind::Example, Level::Both, 6,
            "EX_LOOPS, EX_FUNCTIONS",
            "dottalkpp/data/scripts/cs101/sorting.dts"
        },

        {
            "EX_STACKS",
            "EXAMPLE 7: A STACK AND A QUEUE",
R"(CS101 example 7: a stack and a queue, kept in a table

Idea
    A stack is a pile of plates: the last one in is the first one out.
    A queue is a line of people: the first one in is the first one out.
    Both are only rules about which end you take from.

Before you run it
    Red, green and blue go in, in that order. Which one does each give?

Careful
    This one closes your open tables and points DotTalk++ at the SANDBOX.
    It makes one small table there and erases it at the end. Start
    DotTalk++ again before you go on with other work.

You should see
    stack gives: blue
    queue gives: red
    still waiting: green
    1

What it means
    - The script also prints what APPEND, REPLACE and DELETE did.
    - DELETE marks a record. With SET DELETED ON it is no longer visited.
    - The last number is COUNT: one plate is left.

Try it
    Put in a fourth plate after the first take. What does the stack give?)",
            true,
            "Last in, first out; first in, first out: both with one small table.",
            Kind::Example, Level::Both, 7,
            "TABLE_RECORD_FIELD, NAVIGATION",
            "dottalkpp/data/scripts/cs101/stacks.dts"
        },

        {
            "EX_CASE",
            "EXAMPLE 8: CASE",
R"(CS101 example 8: CASE, asked of every row of a table

Idea
    CASE asks its questions in order and gives the answer of the first yes.
    ELSE is the answer when every question got a no. Here it is part of an
    SQL query, so it is asked once for each row.

Before you run it
    The scores are 95, 87, 70 and 12 again, as in EX_DECISIONS. Write down
    the three columns: the right order, the wrong order, and no ELSE.

Careful
    This one closes your open tables and points DotTalk++ at the SANDBOX.
    It makes one small table there and erases it at the end. Start
    DotTalk++ again before you go on with other work.

You should see
    SCORE | GRADE
    95 | A
    87 | B
    70 | C
    12 | F
    SCORE | WRONG
    95 | C
    87 | C
    70 | C
    12 | F
    SCORE | TOP
    95 | A
    87 | .NULL.
    70 | .NULL.
    12 | .NULL.

What it means
    - The grades are the ones IF gave in EX_DECISIONS. Same rule, same order.
    - In the wrong order nothing crashes. Two grades are simply wrong.
    - Without ELSE, a row that gets no yes gets .NULL., which means no answer.
    - CASE works in SQL queries (SQLSEL). In a script, ask with IF.

Try it
    Add a D for 60 to 69, and a row with the score 65 to test it.)",
            true,
            "CASE asks its questions in order, here once for each row of a query.",
            Kind::Example, Level::Both, 8,
            "DECISION, EX_DECISIONS, TABLE_RECORD_FIELD",
            "dottalkpp/data/scripts/cs101/sql_case.dts"
        }
    };

    return k;
}

inline const Item* find(std::string_view name) {
    auto upper = [](std::string_view s) {
        std::string out;
        out.reserve(s.size());
        for (char ch : s) {
            if (ch >= 'a' && ch <= 'z') out.push_back(static_cast<char>(ch - 32));
            else out.push_back(ch);
        }
        return out;
    };

    const std::string key = upper(name);

    for (const auto& item : catalog()) {
        if (upper(item.topic) == key) return &item;
    }
    return nullptr;
}

inline std::vector<const Item*> search(std::string_view token) {
    auto upper = [](std::string_view s) {
        std::string out;
        out.reserve(s.size());
        for (char ch : s) {
            if (ch >= 'a' && ch <= 'z') out.push_back(static_cast<char>(ch - 32));
            else out.push_back(ch);
        }
        return out;
    };

    const std::string key = upper(token);
    std::vector<const Item*> out;

    for (const auto& item : catalog()) {
        const std::string t = upper(item.topic ? item.topic : "");
        const std::string s = upper(item.syntax ? item.syntax : "");
        const std::string d = upper(item.summary ? item.summary : "");

        if (t.find(key) != std::string::npos ||
            s.find(key) != std::string::npos ||
            d.find(key) != std::string::npos) {
            out.push_back(&item);
        }
    }
    return out;
}

} // namespace edref