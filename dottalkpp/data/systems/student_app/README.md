# Student app

A small app over the My Community College tables that has no program of its own:
the app, its menu and its captions are rows and descriptions (GUI app harness
step 3, owner "yes" 2026-12-24 PT).

| Part | Where |
| --- | --- |
| The app itself, one row | `dottalkpp/data/apps/HOUSE_Apps`, row `students` |
| Its menu, one row for each item | `menu/STUDENT_App_Menu`, built by `menu/student_app_menu.dts` |
| Its Preferences window (Edit, Preferences) | `dottalkpp/data/apps/HOUSE_Prefs`, one row for each line |
| How its dates and numbers look (Region `auto`) | `dottalkpp/data/apps/HOUSE_Regions`, one row for each region |
| The language of its buttons and messages (Language `auto`) | `dottalkpp/data/messaging/app_messages.csv`, one row for each text |
| Its own words in other languages: title, menu, captions, help | `words/STUDENT_App_Words`, built by `words/student_app_words.dts`, one row for each text and language |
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
- A class is also unique on term, course and section together, because its class
  ID is made of them. So those three are locked too.
- The lock is the app's, with and without `-Server`. A command such as `REPLACE`
  can still change a code.
- In `dbf/x64` some codes repeat (45 class IDs, 6 rooms five times each). The house
  schema's rows repaired that by written rules (rulings H-a to H-k, 2026-12-13), so
  the app uses those rows. `dbf/x64` is not changed.

A copy made from other table definitions, or from none, is moved aside to
`data.old-<date>/` at the next start, with your edits in it, and a new one is made.

## IDs that point to another table

Owner 2026-12-24 PT: IDs that point to another table are protected too. Each one
must exist in its own table, or the app refuses it, when a row is added and when it
is changed. Blank means "none". The links are the `relations` in `tables/*.schema.json`,
marked `"enforce": "HARD"`; the app reads them from the `.ddl.json` beside each table.

| Table | Set when the row is added, then locked | Can be changed to another one that exists |
| --- | --- | --- |
| ENROLL | student, class | |
| STUD_MAJ | student, major | |
| TASSIGN | class, teacher | |
| CLASSES | term, course | room, teacher |
| STUDENTS | | major |
| TEACHERS, COURSES, MAJORS | | department |
| ROOMS | | building |

This is the app's check. Since 2026-12-27 the engine checks a HARD relation too, for
every way in (`docs/maintenance/X64_FOREIGN_KEYS_SCOPING_V1.md`, section 8), but only when
the parent table and its key were there when the child was made. This app's script makes
its tables in alphabetical order, so 7 of its 15 HARD relations are kept by the engine.
`FKEY LIST` shows which; `tables.log` names the others with the commands that add them.

## Through the SQL server

    .\house_app.run.ps1 students -Server 127.0.0.1:8766/students

Owner 2026-12-25 PT, "all must sync ... processes and code": with `-Server` the app
follows the same rules and says the same words. The rules are written once, in
`gui/uidef/uidef_rules.hpp`; `uidef_same_rules_test` puts the same questions to both.
In both, Commit edits and Roll back take the changes of every open window, all or none.

To set it up once:

1. Run the line above. It makes the tables if there are none, and prints the line
   the server needs.
2. Put that line in `dottalkpp/data/sqld.json`, under `databases`, and restart the
   server: `.\start_sqld.ps1 restart`. A folder that is not there stops the server
   from starting, so do step 1 first.
3. The member who logs in (`-Member`, else `member.ai.cascadeapp`) needs
   `data.sql.read`, and `data.sql.write` to edit. The owner types, in the CLI:
   `USER GRANT data.sql.write TO member.ai.cascadeapp`, then `USER SAVE`.
4. Run the line again.

The server then opens the app's own copy, `data/`, so both ways show the same rows.
Use one way at a time: the app without `-Server` does not see the server's changes
until it reads the rows again. The server has to be built from the same source as the
app or newer (XWP 1.5); with an older one the app shows the rows and does not edit.

Try it: open File, Open table..., STUDENT_App_Menu, change a caption, press
Commit edits, and start the app again. `.\house_app.run.ps1 foxpro`
shows the same records in a form drawn in FoxPro. How to make another app:
`dottalkpp/data/apps/README.md`.
