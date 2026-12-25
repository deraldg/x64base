# Student app

A small app over the My Community College tables that has no program of its own:
the app, its menu and its captions are rows and descriptions (GUI app harness
step 3, owner "yes" 2026-12-24 PT).

| Part | Where |
| --- | --- |
| The app itself, one row | `dottalkpp/data/apps/HOUSE_Apps`, row `students` |
| Its menu, one row for each item | `menu/STUDENT_App_Menu`, built by `menu/student_app_menu.dts` |
| The words on its screens | `display/*.display.json`, stored in the copy with `DDL DISPLAY` |
| Its tables | copied from `dottalkpp/data/dbf/x64`, which the app never writes |
| Your copy, with your edits | `data/` (gitignored) |

    .\house_app.run.ps1 students

Try it: open File, Open table..., STUDENT_App_Menu, change a caption, press
Commit edits, and start the app again. `.\house_app.run.ps1 foxpro`
shows the same records in a form drawn in FoxPro. How to make another app:
`dottalkpp/data/apps/README.md`.
