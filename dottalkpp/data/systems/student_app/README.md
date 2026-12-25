# Student app

A small app over the My Community College tables that has no program of its own:
the app, its menu and its captions are rows and descriptions (GUI app harness
step 3, owner "yes" 2026-12-24 PT).

| Part | Where |
| --- | --- |
| The app itself, one row | `dottalkpp/data/apps/HOUSE_Apps`, row `students` |
| Its menu, one row for each item | `menu/STUDENT_App_Menu`, built by `menu/student_app_menu.dts` |
| The words on its screens | `display/*.display.json`, stored in the copy with `DDL DISPLAY` |
| Its tables | defined in `tables/*.schema.json`, built into the copy by `tables/student_app_tables.dts` with the rows of `labtalk/house_schema/feed` |
| Your copy, with your edits | `data/` (gitignored) |

    .\house_app.run.ps1 students

## Keys

Owner "Add a number key" and "not allowing edits on unique keys", 2026-12-24 PT.

- Every table has a number as its primary key. The engine makes it when a row is
  saved, so nobody types it. STUDENTS, TEACHERS and ENROLL already had one (`SID`,
  `TID`, `ENR_ID`); the other nine got one, such as `CRS_NO` in COURSES.
- The code people know (`CID`, `TERM`, `MAJOR` and so on) is a unique key. You type
  it when you add a row, a repeat is refused, and once the row is saved it is
  locked. If a code was typed wrong, add the row again and delete the wrong one.
- ENROLL is unique on student and class together, STUD_MAJ on student and major,
  TASSIGN on class and teacher.
- The lock is the app's. A command such as `REPLACE` can still change a code, and
  so can the app with `-Server`: the server does not say yet which keys are unique.
- In `dbf/x64` some codes repeat (45 class IDs, 6 rooms five times each). The house
  schema's rows repaired that by written rules (rulings H-a to H-k, 2026-12-13), so
  the app uses those rows. `dbf/x64` is not changed.

A copy made before this has the old tables. The next start moves it aside to
`data.old-<date>/`, with your edits in it, and makes a new one.

Try it: open File, Open table..., STUDENT_App_Menu, change a caption, press
Commit edits, and start the app again. `.\house_app.run.ps1 foxpro`
shows the same records in a form drawn in FoxPro. How to make another app:
`dottalkpp/data/apps/README.md`.
