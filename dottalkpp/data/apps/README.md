# House apps: one row, one app

`HOUSE_Apps` is a table with one row for each app (GUI app harness step 3, owner
"yes" 2026-12-24 PT). The row names the app, its database, its first screen and
its menu. The launcher reads the row, so starting an app is:

    .\house_app.run.ps1                 lists the apps
    .\house_app.run.ps1 students        starts one
    .\house_app.run.ps1 students -Check says what is wrong with its row and menu
    .\house_app.run.ps1 students -Server 127.0.0.1:8766/students    through the SQL server
    dottalkpp/data/apps/start_house_app.sh students     the same on Linux (--check, --server)

Both ways follow the same rules (`gui/uidef/uidef_rules.hpp`). What the server needs
for the student app: `systems/student_app/README.md`.

| Column | Cascade | Student app | Students (FoxPro form) |
| --- | --- | --- | --- |
| `App_ID` | cascade | students | foxpro |
| `Program` | `cascade_app`: its designed screens are compiled into it | `house_app`: every screen is made from a table's description | `foxpro_app`: the form `STUDENTS.SCX`, imported and compiled into it |
| `Folder` | `systems/cascade_erp/app` | `systems/student_app` | the student app's, so both show the same records |
| `Tables` | `systems/cascade_erp/dbf` | the twelve in `Table_List`, built from `tables/` in its `Folder` | the same |
| `Menu` | `CASCADE_App_Menu` | `STUDENT_App_Menu` | the same |
| `First_Action`, `First_Target` | `open.screen` SALES | `open.table` STUDENTS | empty: it starts on its form |

`Title`, `About`, `Keys`, `Indexes` and `Captions` are the rest;
`gui/uidef/uidef_app.hpp` says what every column means.

An app works on its own copy of the tables, in `data/` inside its `Folder`. The
first start makes the copy, and `-Reset` moves it aside and makes a new one. If the
app's `Folder` has a script in `tables/`, the launcher builds the tables with it
(output in `data/tables.log`), and again when that folder changes, with the old copy moved aside; otherwise it copies the files in `Tables`.

The pseudo-SAP ERP app (`sap`) is a fourth row: program `sap_app` with designed
screens like Cascade's, and tables built from `tables/` like the student app's. See
`dottalkpp/data/systems/s4style_erp/app/README.md`.

## Add an app without writing a program

1. Make a folder for it, such as `systems/library_app`, with a menu table in
   `menu/`. Copy the student app's three menu files and change the rows. The
   actions a row can use are listed in `gui/uidef/uidef_menu_rules.cpp`.
2. Optional: captions and help for the fields, one `<TABLE>.display.json` for
   each table, as in `systems/student_app/display`.
3. Add a row to `HOUSE_Apps.csv` with `house_app` as its `Program`, and build the
   table from the data root: `DOTSCRIPT apps/house_apps.dts`.
4. `.\house_app.run.ps1 library -Check`, then the same line without `-Check`.
5. Add the folder's `data/`, `client/` and `data.old-*/` to `.gitignore`.

## A FoxPro form as an app

`.\house_app.run.ps1 foxpro` starts a form drawn in FoxPro. The build imports
`tools/vfp/fixtures/STUDENTS.SCX` (`gui/uidef/import_scx.py`), and
`gui/uidef/uidef_wx.py --stream --edit` writes the program. Each text box is
connected to the field its FoxPro `ControlSource` names. FoxPro's own row of
buttons is in a class library that stays with FoxPro, so ours are in its place.

Limits today: a designed screen still has to be compiled into a program, so an
app made only of rows shows its tables one window each. A row can be added only
to a table whose key is a number, because the engine makes the next key.
