# Interface Workbench Starter Lab v0

Status: draft; the steps ran once, driven by a script (2026-12-22, Windows)
Lab ID: `lab.interface.workbench_starter`
Audience: student, self-learner, instructor
Time: not measured yet

## Purpose

See the same table through two interfaces: the ArcticTalk Workbench window and
the DotTalk++ dot prompt. Both use the same engine, so both must give the same
records in the same order. The lab holds one exercise on purpose.

## What you need

- The Workbench and the CLI from the same build. `.\build.ps1` stages both in
  `dottalkpp\bin`. The Workbench title bar shows its commit; `VERSION` at the
  prompt shows the CLI's.
- The house college tables (`dataset.house.mcc`). If
  `dottalkpp\data\systems\labtalk_house\dbf` is missing, build them once with
  the steps in `labtalk/house_schema/README.md`, "Run it". All people in them
  are fictional.

## Safety

The exercise only reads. The Table page also has buttons that change data
(**Edit value**, **Append blank**, **Delete**, **Recall**, **Set NULL**, **Commit table**).
Do not press them here: a typed `USE` opens the real table, not a copy.

## Exercise: one table, two interfaces

1. From the clone root, start the Workbench:

   ```powershell
   .\arctictalk_workbench.run.ps1
   ```

   The Portal's **ArcticTalk Workbench GUI** launcher does the same.

2. Open the **Live session** tab. Type each line in the command box and press
   Enter:

   ```text
   SET PATH DBF systems/labtalk_house/dbf
   SET PATH INDEXES systems/labtalk_house/indexes
   SET PATH LMDB systems/labtalk_house/lmdb
   USE STUDENTS
   SET ORDER TO TAG MAJOR
   GO TOP
   BROWSE
   ```

3. The **Table** page opens. Write down the first five numbers in the
   **Record** column.

4. Leave the Workbench open. In a second window start the prompt with
   `.\datarun.ps1`, type the same lines up to `GO TOP`, then:

   ```text
   LIST NEXT 5 SID, LNAME, FNAME, MAJOR, GPA
   ```

5. Compare the first column of `LIST` with the numbers you wrote down.

6. In the Workbench, type `SET ORDER TO 0`, then `BROWSE`. Scroll the grid to
   its first row. What changed, and what did not?

## Expected observations

From the 2026-12-22 run:

| Where | What you should see |
|---|---|
| Table page header | `STUDENTS`, `200 records`, `MAJOR ASC` |
| Grid, step 3 | Records 14, 45, 58, 68, 73 |
| Prompt, step 4 | The same five: 14 Smith, 45 Clark, 58 Garcia, 68 Martinez, 73 Lewis, all ACCT |
| Header, step 6 | `NATURAL ASC` in place of `MAJOR ASC` |
| Grid, step 6 | Records count up 1, 2, 3 ...; record 14 is still marked **Current**, so the grid opens scrolled down to it |

## Questions

1. The two windows are separate programs. Why do they agree?
2. Record 14 came first in step 3. In step 6 it is the fourteenth row. Did the
   record move in the table?
3. Name one thing the Workbench shows that `LIST` does not, and one thing the
   prompt makes easier.

Answers for the instructor: (1) both run the same engine on the same files;
the window has no sorting of its own. (2) No. The index changed the path
through the records, not the records. (3) Open; examples are the field list in
the record view, and a typed line you can save in a script and repeat.

## Evidence

- Transcript: `labtalk/proofs/runs/20261222_085800_interface_workbench_starter.txt`
- Screens: the two `20261222_085800_interface_workbench_starter_*.png` files
  beside it
- Workbench guide: `gui/uidef/WORKBENCH.md`; browse design and tests:
  `docs/maintenance/AIF120_WORKBENCH_BROWSE_V1.md`

A script typed the commands. That proves the steps work. It does not prove a
learner can follow them. Only Windows was run.

## Next gate

One person who did not write the lab does it from this page alone; note where
they stop, and how long it takes. Then owner review.
