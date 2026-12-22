# Records, Fields, and Tables v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.records_fields_tables

## Purpose

Teach the beginner database vocabulary behind LabTalk and DotTalk++:

- table
- record
- field
- field type
- current work area
- current record state

## Campus Path

```text
concept.database.table
-> app.dottalkpp.runtime
-> dataset.house.students
-> USE / FIELDS / STRUCT / LIST
-> proof.lab.database_literacy_starter.house_run
-> lesson.student.records_fields_tables
```

## Before You Start

- The lab reads the LabTalk house college. All its people are fictional.
- Setup and the run command are in
  `labtalk/labs/database_literacy_starter/LAB_DATABASE_LITERACY_STARTER_v0.md`.
- The lab only reads. You cannot damage the tables with the commands below.

## Student Path

1. Run the database literacy starter lab, or type its lines at the prompt.
2. Identify the table being used (part B).
3. List the fields and field types (part B).
4. Read five records in stored order, then five through the MAJOR index
   (parts C and D).
5. Find one student by key, then look for a key that is not there (part E).
6. Look up one command you used, with `HELP` and then `CMDHELP` (parts H and I).
7. Explain the difference between the table structure and the current record.

## Expected Observations

These come from the run of 2026-12-22 on Windows,
`labtalk/proofs/runs/20261222_085535_runtime_database_literacy_starter.txt`.
The data is rebuilt from a fixed feed, so your answers should match.

| Part | You run | You should see |
|---|---|---|
| B | `USE STUDENTS` | `Opened STUDENTS (v64) : Record count 200` |
| B | `FIELDS` | 9 fields. `SID` is N 8, `LNAME` is C 20, `DOB` is D 8, `GPA` is N 4 with 2 decimals |
| B | `STRUCT` | The same 9 fields, plus the index tags: `SID, MAJOR` |
| C | `LIST NEXT 5 ...` with order 0 | Records 1 to 5: Taylor, Martin, Ramirez, Davis, Rodriguez |
| D | `LIST NEXT 5 ...` with order MAJOR | Records 14, 45, 58, 68, 73, all with major ACCT |
| E | `SEEK 50000008` | `Found at 9.`; `DISPLAY` shows Ethan Lopez, CSCI, GPA 3.77 |
| E | `SEEK 99999999` | `Not found.`; `FOUND()` is `.F.` and `EOF()` is `.T.` |
| F | `SCAN FOR MAJOR = "CSCI" .AND. GPA >= 3.5` | Six names; `COUNT` with the same condition says 6 |
| G | `USE TEACHERS` in area 1 | 23 records, 7 fields; `STUDENTS` stays open in area 0 |

What they mean:

- A table has a structure before any one record is inspected: `FIELDS` and
  `STRUCT` answered without showing a single student.
- A record is one row inside the table. Its record number (the first column of
  `LIST`) stays with it: Isabella Smith is record 14 in either order.
- A field is one named piece of data inside each record. Every record has a
  `GPA` field; the values differ.
- An index changes the path through the records, not the records.
- Runtime output should be treated as evidence, not just as a screen display.

## HELP and CMDHELP Readback

`HELP LIST` gives a short entry: what the command does and its forms.
`CMDHELP LIST` gives a longer one, read from the HELP tables, with usage, notes
and related commands. Parts H and I of the transcript hold both for every
command in the lab. Known limits are listed in the lab document.

## Questions

1. Which command would you cite as evidence for the type and length of `GPA`?
2. In part D the first record number is 14. Did record 1 leave the table?
3. `SCAN` and `COUNT` both say 6. Why is it worth running both?

Answers: (1) `FIELDS` or `STRUCT`. (2) No; the MAJOR index only visits it later,
because ACCT sorts before CSCI. (3) They reach the answer in different ways, so
agreement is a check on the condition and on the loop.

## Proof Links

- `proof.lab.database_literacy_starter.house_run` (this lesson's observations)
- `proof.lab.database_literacy_starter.first_run` (2026-07-02, vocabulary only)
- `labtalk/labs/database_literacy_starter/LAB_DATABASE_LITERACY_STARTER_v0.md`

## Next Gate

Owner and instructor review of the observations and questions, then a first run
by a learner who did not write them, before calling this `student_ready`.
