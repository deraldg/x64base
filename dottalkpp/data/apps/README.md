# House apps: one row, one app

`HOUSE_Apps` is a table with one row for each app (GUI app harness step 3, owner
"yes" 2026-12-24 PT). The row names the app, its database, its first screen and
its menu. The launcher reads the row, so starting an app is:

    .\house_app.run.ps1                 lists the apps
    .\house_app.run.ps1 students        starts one
    .\house_app.run.ps1 students -Check says what is wrong with its row and menu
    dottalkpp/data/apps/start_house_app.sh students     the same on Linux

| Column | Cascade | Student app |
| --- | --- | --- |
| `App_ID` | cascade | students |
| `Program` | `cascade_app`: its designed screens are compiled into it | `house_app`: every screen is made from a table's description |
| `Folder` | `systems/cascade_erp/app` | `systems/student_app` |
| `Tables` | `systems/cascade_erp/dbf` | `dbf/x64`, only the twelve in `Table_List` |
| `Menu` | `CASCADE_App_Menu` | `STUDENT_App_Menu` |
| `First_Action`, `First_Target` | `open.screen` SALES | `open.table` STUDENTS |

`Title`, `About`, `Keys`, `Indexes` and `Captions` are the rest;
`gui/uidef/uidef_app.hpp` says what every column means.

An app works on its own copy of the tables, in `data/` inside its `Folder`. The
first start makes the copy, and `-Reset` moves it aside and makes a new one.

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

Limits today: a designed screen still has to be compiled into a program, so an
app made only of rows shows its tables one window each. A row can be added only
to a table whose key is a number, because the engine makes the next key.
