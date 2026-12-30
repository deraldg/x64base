# AIF-156 finding: rows were numbered because a field was named SID

Status: review-needed. Recorded 2026-12-25 PT at the owner's request.
Lane: AIF-156 keys (DQ-0149). Plan that replaces the rule: "Number rows by
field type, not by the name SID (plan)",
https://claude.ai/artifact/DmaybkMeAQzg1u6gc5NW4M

## What the owner says happened

Derald, 2026-12-25: SID, the student ID in STUDENTS, was only the unique id
he was testing autoincrement with. An AI read it as the one key in the world
that needed the feature and built numbering for that one name. Numbering by
name was never the design; his ruling is "that should be a type not a name".

## What the tree shows

- The rule is in the oldest commit in this repository's history: the
  2026-07-14 checkpoint fecc3951 has `field_index_by_name_ci(A, "SID")` in
  src/cli/append_support.cpp. History before that checkpoint is not in the
  tree, so the tree cannot say who wrote it or when. Every commit here is
  authored under the owner's git name, including AI work, so the author line
  does not answer that either.
- It moved to src/cli/row_key_plan.cpp (plan_sid_if_needed) in 5c8b3c5f
  (2026-12-05), got a once-per-table notice in DQ-0261 (PR 743, 2026-12-22),
  and survived K3 part 3 (eaa1d220) as the one mint besides the primary key.
- Read at development 09ad88da, not run: any table with a field named SID,
  blank on APPEND, gets max+1. That includes ENROLL.SID and STUD_MAJ.SID,
  which are references to STUDENTS.SID, so the rule can invent a student.

## Why it is a finding

A test fixture's field name became engine behaviour, and later sessions
built around it (a notice, then the exception K-h kept)
without asking where it came from. The industry form is a declared property
of an integer column (SQL IDENTITY, VFP AUTOINC, dBASE 7 "+"), never a name.

## Progress

- A1 (PR 950, 2026-12-25 PT): an x64 table's one-field primary key draws from the header counter.
- A2 (2026-12-30 PT): a VFP table numbers a field declared AUTOINC from the
  counter in its own field descriptor (`src/xbase/vfp_autoinc.cpp`), byte for
  byte as Visual FoxPro 9 writes it. Visual FoxPro added rows to our table and
  we went on after it. IMPORT and legacy INSERT now number the field too, also
  the x64 primary key, which both left blank.
- A3 (2026-12-30 PT): a dBASE or FoxPro 2.6 table does the same, with the
  counter in spare bytes 24 to 30 of the field's descriptor
  (`src/xbase/vfp_autoinc.cpp`: mark, step, next, check). The plan had said
  "the file has no room" and put it in the key catalog; Derald asked about the
  header slot, and the bytes were free in all 89 classic tables of the data
  tree. They survive APPEND and PACK in older builds and INSERT and UPDATE by
  Microsoft's FoxPro driver. Not tested: FoxPro 2.6 and dBASE themselves. A
  program that rebuilds the file may drop the mark; the field is then an
  ordinary one until it is declared again. Owner choice after a comparison and
  a review by Grok (BBS #2193, #2230, #2237):
  `labtalk/labs/where_the_counter_lives/README.md`.
- Fixed with A3, for VFP and classic tables: rows another program added in any
  order are all read once per open (`DbArea::highestAutoInc`), so 5 and then 2
  no longer give 5 a second time. For x64 too: a row is refused when its
  counter cannot be written (`counter_ready`).
- Found with A3: a number too long for its field was cut to fit, so an N(1) key
  held 1 again after 9, on x64 primary keys as well. New rows are now refused
  (22003) when the numbers no longer fit.
- A4 (2026-12-30 PT): the name rule is gone, and with it the notice (DQ-0261).
  A field named SID is a field like any other: declare it (x64 SET UNIQUE FIELD
  SID PRIMARY; a dBASE, FoxPro 2.6 or VFP table SET AUTOINC FIELD SID, for VFP on
  an integer field) or give the number yourself. ENROLL.SID and STUD_MAJ.SID,
  references to a student, now stay blank until somebody fills them.
  STUDENTS.SID is declared in the house tables of x64 (primary key) and x32
  (AUTOINC, next 50000200); the VFP one stays undeclared, because its SID is N(8)
  and a VFP counter needs an integer field.
- Found with A4, not changed: a UNIQUE or PRIMARY declaration kept only in the
  session is found by the table's name (`src/cli/unique_registry.cpp`). After
  SET UNIQUE FIELD SID PRIMARY on one STUDENTS, another STUDENTS in another folder
  was numbered in the same session.

## Lesson

When a behaviour keys on one literal name, ask whether the name is the design
or only the field it was first tested on, before building around it.
