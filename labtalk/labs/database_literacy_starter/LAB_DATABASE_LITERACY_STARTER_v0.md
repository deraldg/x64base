# Database Literacy Starter Lab v0

Status: runs on the house college tables; owner review needed
Lab ID: `lab.database_literacy.starter`
Audience: student, self-learner, instructor

## Purpose

This is the first runnable LabTalk lab. It starts with the words (table,
record, field, index), then shows each one in a real table, then asks the
system to describe the commands that were used.

## Learning Objectives

- Understand DotTalk++ as command layer, data layer, logic layer, and projection
  layer.
- Define table, record, and field, and point to each in `STUDENTS`.
- Show that an index changes access order without changing table data.
- Tell `SEEK` (go to one key) from `SCAN` (visit every matching record).
- Look up a command with `HELP` and `CMDHELP` instead of guessing.

## Data

The LabTalk house college, `dataset.house.mcc`: 200 students and 23 teachers,
all fictional. The tables are built from the tree and are not committed. If
`dottalkpp/data/systems/labtalk_house/dbf` is missing, build them once with the
steps in `labtalk/house_schema/README.md`, "Run it".

## Run it

From the clone root on Windows:

```powershell
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\labtalk\portal\labtalk_portal.py --run-item runtime.database_literacy_starter
```

The portal's **Run Database Literacy Starter** button does the same. The run
saves a transcript in `labtalk/proofs/runs/` and prints its path. You can also
type the lines of `database_literacy_starter_v0.dts` at the prompt, one at a time.

The lab only reads. No command in it changes a record.

## The parts

| Part | Commands | What it shows |
|---|---|---|
| A | `HELP /ED ...` | The words: model, table, record, field, index, scan |
| B | `SET PATH`, `SELECT`, `USE`, `FIELDS`, `STRUCT` | A table has a structure before you look at any record |
| C | `SET ORDER TO 0`, `TOP`, `LIST` | Records in the order they are stored |
| D | `SET ORDER TO TAG MAJOR`, `TOP`, `LIST` | The same table through an index |
| E | `SEEK`, `DISPLAY` | One key found, one key missing |
| F | `SCAN`, `ENDSCAN`, `COUNT` | Visit every match, then check the count |
| G | `SELECT 1`, `USE TEACHERS` | A second table open beside the first |
| H | `HELP <command>` | The short entry for each command and function used |
| I | `CMDHELP <command>` | The long entry for each command, from the HELP tables |

Expected results are in the lesson,
`labtalk/lessons/student/records_fields_tables_v0.md`.

## What the portal checks

The data is rebuilt from a committed feed, so the answers do not change. The
portal item (`labtalk/registries/portal.yaml`) fails the run if any of these is
missing: 200 students, 23 teachers, the MAJOR-order listing, `Found at 9.`, six
`SCAN` matches, and the end marker. A formula error or a missing CMDHELP topic
also fails it.

## Known limits

- `CMDHELP HELP` prints the usage of CMDHELP, not an entry for HELP. Part I
  leaves it out; part H covers HELP.
- `CMDHELP` has no entry for the functions `FOUND()` and `EOF()`. Part H covers
  the functions through `HELP`.
- Some CMDHELP NOTE lines print in the wrong order (OI-099).
- The EDREF text in part A shows examples with `SET ORDER TO TAG LNAME`. The
  house `STUDENTS` table has the tags SID and MAJOR only, so use those.

## Proof

- `proof.lab.database_literacy_starter.house_run` (2026-12-22, Windows):
  `labtalk/proofs/runs/20261222_085535_runtime_database_literacy_starter.txt`
- `proof.lab.database_literacy_starter.first_run` (2026-07-02): the first
  portal run, EDREF text only.

## Next gate

Owner review of the lab and the lesson, then one learner who did not write them
runs the lab from this page alone. It is not `student_ready` before both.
