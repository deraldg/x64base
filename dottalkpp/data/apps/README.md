# House apps: one row, one app

`HOUSE_Apps` is a table with one row for each app (GUI app harness step 3, owner
"yes" 2026-12-24 PT). The row names the app, its database, its first screen and
its menu. The launcher reads the row, so starting an app is:

    .\house_app.run.ps1                 lists the apps
    .\house_app.run.ps1 students        starts one
    .\house_app.run.ps1 students -Check says what is wrong with its row and menu
    .\house_app.run.ps1 students -Server 127.0.0.1:8766/students    through the SQL server
    .\house_app.run.ps1 students -Web   its menu, designed screens and tables in the browser, read-only (`gui/web/README.md`)
    .\house_app.run.ps1 students -AsPublic   the same with the rules for strangers, still on this computer only
    dottalkpp/data/apps/start_house_app.sh students     the same on Linux (--check, --copy, --server)

Both ways follow the same rules (`gui/uidef/uidef_rules.hpp`). What the server needs
for the student app: `systems/student_app/README.md`.

`cascade2` is Cascade V2: the whole ERP as a map of modules, with a supply chain that plans, purchasing from the request to the payment, and stubs for the parts not built yet
(`systems/cascade_erp/v2/README.md`). It is `house_app` with screens from their table.

One row has the boat company in it (`boats`): input forms that take an order, build a
boat, send its invoice and take the payment, and reports. See "Input forms that do a
step" below and `systems/oregon_rain_forest/app/README.md`. Another has the yogurt creamery
(`creamery`), made with the same shared parts: `systems/long_tom_creamery/app/README.md`. `chinook` is the
Chinook sample store by Luis Rocha (MIT): designed screens over the tables of
`systems/chinook`, with nothing else of its own.

| Column | Cascade | Student app | Students (FoxPro form) |
| --- | --- | --- | --- |
| `App_ID` | cascade | students | foxpro |
| `Program` | `cascade_app`: its designed screens are compiled into it | `house_app`: every screen is made from a table's description | `house_app` |
| `Folder` | `systems/cascade_erp/app` | `systems/student_app` | the student app's, so both show the same records |
| `Tables` | `systems/cascade_erp/dbf` | the twelve in `Table_List`, built from `tables/` in its `Folder` | the same |
| `Screens` | `CASCADE_App_Screens`: the rows its program was made from; the web page draws them | empty | `STUDENTS_Form`: its screen, drawn from that table |
| `Menu` | `CASCADE_App_Menu` | `STUDENT_App_Menu` | the same |
| `First_Action`, `First_Target` | `open.screen` SALES | `open.table` STUDENTS | empty: it starts on its form |
| `Theme` | `GREENBAR`: its colors, see "Themes" | the same | the same |
| `Language`, `Region`, `Time_Zone` | empty, see "Language, region and time zone" | `auto`, `auto`, empty | empty |
| `Words` | empty | `STUDENT_App_Words`: its menu and captions in other languages | empty |

`Title`, `About`, `Keys`, `Indexes`, `Captions` and `Work` are the rest;
`gui/uidef/uidef_app.hpp` says what every column means.

An app works on its own copy of the tables, in `data/` inside its `Folder`. The
first start makes the copy, and `-Reset` moves it aside and makes a new one. Old copies
keep their tables; only the newest keeps its indexes too, which are nearly all of a copy's size. `BUILDLMDB`
makes such indexes again from the tables, and the launcher does it by itself for an old copy that is put back as
`data/`, unless the app's table definitions have changed since. If the
app's `Folder` has a script in `tables/`, the launcher builds the tables with it
(output in `data/tables.log`), and again when that folder changes, with the old copy moved aside; otherwise it copies the files in `Tables`.
If there is a `make.py` beside that script, it runs first, with the house Python: it makes the
rows the script loads, so a big set of rows need not be kept in the repository.

The pseudo-SAP ERP app (`sap`) is a fourth row: program `sap_app` with designed
screens like Cascade's, and tables built from `tables/` like the student app's. See
`dottalkpp/data/systems/s4style_erp/app/README.md`.

## Add an app without writing a program

The short way is a solution: one file with the tables, forms, rules, lists and cases, from which
one command makes everything below. See `systems/solutions/README.md`. By hand:

1. Make a folder for it, such as `systems/library_app`, with a menu table in
   `menu/`. Copy the student app's three menu files and change the rows. The
   actions a row can use are listed in `gui/uidef/uidef_menu_rules.cpp`.
2. Optional: captions and help for the fields, one `<TABLE>.display.json` for
   each table, as in `systems/student_app/display`.
3. Optional: a designed screen, see below. With none, every table opens in the
   standard form.
4. Add a row to `HOUSE_Apps.csv` with `house_app` as its `Program`, and build the
   table from the data root: `DOTSCRIPT apps/house_apps.dts`.
5. `.\house_app.run.ps1 library -Check`, then the same line without `-Check`.
6. Add the folder's `data/`, `client/` and `data.old-*/` to `.gitignore`.

## A FoxPro form as an app

`.\house_app.run.ps1 foxpro` starts a form drawn in FoxPro,
`tools/vfp/fixtures/STUDENTS.SCX`, from a table made of it once (next section).
Each text box is connected to the field its FoxPro `ControlSource` names. FoxPro's
own row of buttons is in a class library that stays with FoxPro, so ours are in
its place.

## Designed screens

`Screens` names a table in `screens/` inside the app's `Folder`. The app reads it
when it starts and draws the screen it describes, with nothing to compile (GUI app
harness step 5, owner "good" 2026-12-25 PT). It holds one row for the document, one
for each font and one for each part of the screen. Try it from the data root, then
start the app `foxpro` again:

    USE systems/student_app/screens/STUDENTS_Form
    LOCATE FOR OBJID = "O004"
    DISPLAY
    REPLACE PROPS WITH "Caption = Family name"

| Column | What it says |
| --- | --- |
| `RECKIND` | `DOC`, `FONT` or `OBJ` |
| `OBJID`, `PARENT`, `ORDINAL` | the part's name, the part it is in, and its place there |
| `KIND` | `form`, `label`, `text`, `check`, `button`, `panel`, `page`, `pageset`, `grid`, `statusbar` |
| `FLOW` | how a part lays out what is in it: `row`, `column`, or `free`, each at its place in `ORIGIN` |
| `BINDING` | the data it shows: `table.field`, or a grid's table |
| `FONTREF` | its `FONT` row, counted from 1; 0 is the usual font |
| `PROPS`, `ORIGIN`, `SOURCE` | lines of `Name = value`: captions and the like; the place in pixels; on the `DOC` row, the tables and how they are related |

Every column in full: `docs/manuals/developer/dev/dev-22-uidef-gui-language.md`. A part
this cannot draw (a list box, a button with code of its own) is left out and named by `-Check`;
the rest of the screen is drawn.

A `button` has `Caption`, `Action` and `Target`, the same two a menu row has, so it can do what
a menu can and nothing else. A `grid` with `Fit = .T.` makes its columns as wide as what is in them.
A grid over a `View` can follow the list above it, by one field.

To make one from a FoxPro form: `gui/uidef/import_scx.py FORM.SCX FORM`, then
`gui/uidef/uidef_csv.py FORM.DBF FORM_Form.csv`, then a script like
`systems/student_app/screens/student_app_screens.dts` that builds the table. From then
on the CSV and its table are the screen. A change made in the table is lost when
the table is built from the CSV again, so make a change you keep in the CSV.

The screens of Cascade and pseudo-SAP are still compiled in the desktop app.
`uidef_screen_test` draws them both ways and compares every part, so they can move when
the owner wants it. Cascade's rows ship too, in
`systems/cascade_erp/app/screens/CASCADE_App_Screens`, for the web page. Both are made
from `gui/uidef/author_cascade.py`, so change that and make the table again
(`cascade_app_screens.dts` there says how); `-Check` says when the two differ.
Pseudo-SAP's are `systems/s4style_erp/app/screens/SAP_App_Screens`, from
`gui/uidef/author_sap.py`, in the same way.

## Themes

`HOUSE_Themes` is a table with one row for each color theme (owner "go" 2026-12-29 PT). An
app's row names one in `Theme`, the way a part of a screen names a font by its `FONT` row, so
a theme is written once and any app can use it. Four ship:

| `Theme_ID` | It looks like |
| --- | --- |
| `GREENBAR` | old green-bar printer paper: pale bands three rows wide, a highlighted row |
| `FOXPRO` | FoxPro for DOS: blue and gray; dark is the blue screen |
| `DBASE` | dBASE IV: cyan and blue |
| `CLIPPER` | a one-color amber screen |

The last three names come from `src/palette/foxtalk_palette.cpp`, which had names and no
colors. The colors are ours, in the manner of those programs; none is copied from them.

| Column | What it says |
| --- | --- |
| `Theme_ID`, `Title`, `About` | its name in an app's row, its name for people, and a line about it |
| `Stripe_Rows` | how many rows wide a stripe in a list is: 1, 2 or 3; 0 for no stripes |
| `Paper`, `Header`, `Background` | what is under a list, the strip with the menu, and everything around |
| `Stripe`, `Selected`, `Grid_Line` | in a list: the stripes, the selected row, the lines when they are on |
| `Tab`, `Border`, `Button` | the open tab, the edges of things, and buttons and links |
| `Text`, `Soft_Text`, `Selected_Text`, `Button_Text` | the words, the quieter words, and the words on those two |

Every color is two columns, `_Light` and `_Dark`, each `#` and six digits, such as `#1d5c3a`.
Which of the two shows is the reader's choice, not the theme's.

The web page and the desktop apps `house_app`, `cascade_app` and `sap_app` read their colors
here. In a desktop app, light or dark follows the desktop, and the system still draws the title
bar, the menu bar, the headings of a list, the tabs and the selected row (which is also bold), so
`Header`, `Tab`, `Selected`, `Border` and `Grid_Line` show on the web page only. A desktop app
uses a theme only when every color in it is right; else it keeps the system's colors and its log
says why. It uses none when Windows is set to high contrast. The Workbench has no theme.

A person can pick another look. In a desktop app **View, Colors** has the themes, "No theme",
System default, Light, Dark, Grid lines, and Row selector (the holes beside a list, one for each row: left,
right, both or none; without a choice, as the grid's `RowSelector` says, else left); the choice holds for every house app that person
starts, and is kept with their text size (`docs/contracts/X64BASE_UI_TEXT_SETTINGS_V1.md`). The
program adds that menu itself, so it is in no menu table. On the web page the same choices are at
the top, and the browser keeps them.

To give an app another theme for everybody, change `Theme` in `HOUSE_Apps.csv`, build that table again
(`DOTSCRIPT apps/house_apps.dts` from the data root) and start the app or the page again. To add or change
a theme, do the same with `HOUSE_Themes.csv` and `apps/house_themes.dts`. An app's data copy
keeps the themes it has, like its menu: to try a color, change the copy with `REPLACE` and
reload the page or start the app again; to get the shipped ones, delete `HOUSE_Themes.dbf` from the copy's `dbf`
folder and start the app or the page. `-Check` says when an app names a theme that is not there.

## Preferences

**Edit, Preferences** is one window with a person's choices (owner "we need a prefs menu object
anyway" 2027-01-01 PT). `HOUSE_Prefs` has a row for each line of it, and the desktop window and the web
page draw the same rows. An app has the window when its menu table has a row with the action
`edit.preferences`. Today that is the student app's menu, which `foxpro` uses too.

The window is another way to the same settings, not a second set of them: **View, Colors**, the text
size keys and the choices at the top of the web page change what it shows, and the other way round. A change shows at once. On the
desktop it is kept in `text_size.json` (`docs/contracts/X64BASE_UI_TEXT_SETTINGS_V1.md`) and holds for every
house app the person starts; on the web page the browser keeps it.

| Column | What it says |
| --- | --- |
| `Pref_ID` | the setting: `TEXT_SIZE`, `THEME`, `LIGHT`, `GRID_LINES`, `ROW_SELECTOR`, `LANGUAGE`, `REGION` or `DATE_FORMAT` |
| `Ordinal`, `Caption`, `Message` | its place in the window, its words, and a line of help |
| `Unset` | the words for "nothing picked", such as "Same as the app"; picking them puts the line back |
| `Choices` | the other choices, as `value=words` with a semicolon between two: `light=Light; dark=Dark` |
| `Piece` | the optional piece (next section) the line belongs to; an app without the piece has no such line. Empty: always there |

The program has the sizes itself, in points on the desktop and in percent in a browser, and takes the
colors from `HOUSE_Themes` and the regions from `HOUSE_Regions`. Rows can leave a line or a choice out, change the words and the order. A new setting also needs code
(`gui/uidef/uidef_look.cpp`, `gui/web/lib/prefs.js`). To change a row, edit `HOUSE_Prefs.csv` and run `DOTSCRIPT apps/house_prefs.dts`.
`-Check` names a row that is wrong, and the app leaves that line out.

A data copy keeps the menu it was made with. To give an older copy the window, copy the shipped menu table
over the one in its `dbf` folder, or start the app once with `-Reset`; the launcher then adds `HOUSE_Prefs` by itself.

## Language, region and time zone

Three optional pieces an app can have, each on its own (owner "agree and accept al" 2027-01-01 PT).
The app's row names the ones it has, as it names a theme. Empty means that the app has not got the
piece, and looks as it always did. The student app has a language and a region.
Cascade V2 has all three, because its step log says when each step was written.

| Column | What it can be |
| --- | --- |
| `Language` | `auto`, or a language that `SET LANGUAGE` has texts for: `en-US`, `es`, `fr`, `de`, `it`, `pt-BR` or `nl` |
| `Region` | `auto`, or a language and a country, such as `de-DE`: how dates and numbers look |
| `Time_Zone` | `auto`, `UTC`, or a zone's IANA name, such as `America/Los_Angeles` |

`auto` takes it from the person's computer or browser. `-Check` says when a value is none of these.
For a region it looks only at how the code is written, and for a zone it asks the system's own list
of zones. A solution's own `HOUSE_Apps.dbf` made before these columns still works.

### Language: the shared words

An app with a `Language` says the words every app shares in that language: the buttons, messages, hints,
the status line and the Preferences window, on the desktop and on the web page. Its Preferences window has
one line more, **Language**. The web page changes at once, a desktop app when it starts again. The first of
these that says something counts: the person's pick, the language of the app's row (`auto` is the
computer's or the browser's own), English.

What stays English: the app's own menus and field names, unless it has `Words` (next section), what the
database engine and the SQL server answer, and the notes for the person who makes an app (`-Check`, and the lists of rows to fix).
Windows' own file and print windows follow Windows.

The words are the rows of `dottalkpp/data/messaging/app_messages.csv`, one for each text, with the English
text as its key. So a text with no row shows in English. `{name}` is a place where the app puts a value.
`source` says where the translation is from: `machine` was translated by Claude and **no native speaker has
checked it**, which the Preferences window says too; `cldr` is a region's name from Unicode CLDR. After a
change run

```
python tools/gui/generate_gui_messages.py
python tools/gui/check_app_words.py
```

The first writes `gui/uidef/generated_app_words.hpp` and `gui/web/lib/generated_words.js`. The second lists
any text that is said but has no row, any row that nothing says, and any sentence, button or hint that is
still fixed in the code. Code says a text with `tr()` or `trw()` (`gui/uidef/uidef_words.hpp`) on the
desktop and with `t()` (`gui/web/lib/words.js`) on the web page.

### Language: the app's own words

`Words` in the app's row names a table in `words/` inside its `Folder` (owner "yess" 2027-01-01 PT). It
translates what only this app says: its `Title` and `About`, its menu with the hints, and its fields'
captions and help, its designed screens with their buttons and hints, and its input forms. The student
app, its FoxPro form, Chinook, Oregon Rain Forest, Long Tom Creamery,
pseudo-SAP and both Cascades have one: every app that ships. Left empty, those words stay English. Apps with the same
`Folder` can share a table: the FoxPro form uses the student app's.

| Column | What it holds |
| --- | --- |
| `English` | the text exactly as the menu, the caption or the row of the app has it, with its `&` |
| `Language` | `es`, `fr`, `de`, `it`, `pt-BR` or `nl` |
| `Translation` | the text in that language; a menu's `&` goes before the letter to underline |
| `Source` | `machine`: translated by Claude, and no native speaker has checked it |

The English text is the key, so the menu and the captions stay as they are, and a text that is changed
shows in English until its rows are changed too. So a new screen can come before its translations:
`-Check` names every text that has no row in some language as a note. It also names every row that is
wrong, each row that nothing says, and two items of a translated menu that share
an underlined letter. Change the CSV, then make the table from the data root:
`DOTSCRIPT systems/student_app/words/student_app_words.dts`. Like the menu, the app reads its own copy in
`data/dbf`; a copy without the table gets it at the next start, and so does one whose table is older than
the one that ships. The older table is kept as `data/<Words>.before.dbf`.

Table names, such as STUDENTS, and the data are not translated, and neither is what an input form
answers when it has done its work. A date keeps the look of its field's `format` or its text, whatever the
region: Chinook's are written 2009-01-01. In an app with a language, a menu row must name a designed screen by its id, not by
its captions; `-Check` says so.

### Time zone: a date with a time

x64base keeps a date with a time in a field of type T, and a T field holds UTC (owner 2026-12-04 PT). An
app with a `Time_Zone` shows it as the clocks of a place showed it, and says how far that is from UTC:
`12/31/2026 13:45:05 UTC-8`. The date is written as the region says. Its Preferences window has one line
more, **Time zone**. The first of these that says something counts: the person's pick, the zone of the
app's row (`auto` is the computer's or the browser's own), UTC.

- **Only what is shown changes.** What is stored, what a query or a program gets, and what you type in a
  form stay in UTC.
- **A day never moves.** A field of type D is a day. So is a T field whose `format` has room for no more than a day,
  such as Chinook's `InvoiceDate` with `9999-99-99`.
- **When the clocks go back**, the same hour comes twice. The difference tells the two apart: 01:30:00 UTC-7
  is an hour before 01:30:00 UTC-8.
- **To write a moment, ask x64base for it**: `UNOW()`, or `CURRENT_TIMESTAMP` in SQL. `TIME()` and a
  program's own clock are local time.

The zones and their clock changes are the system's own list (IANA): Windows 10 1903 and later, Linux, and
every present browser have it. On a system with no list, times read as UTC and the program says so when it starts.
The rules are in `gui/uidef/uidef_zone.cpp` and `gui/web/lib/zone.js`, and
`gui/web/test/zone_cases.txt` is run against both.

### Region: how dates and numbers look

An app with a `Region` writes the dates and numbers of its lists and forms as that region does, and its
Preferences window has two lines more, **Region** and **Date format**. Each choice shows an example,
such as 31.12.2026. The first of these that says something counts:

1. the person's date format (dates only)
2. the person's region
3. the region of the app's row; `auto` is the computer's or the browser's own
4. none: 2026-12-31 and 1,234.56, as in an app without the piece

`HOUSE_Regions` has a row for each region, and the desktop apps and the web page read the same rows:

| Column | What it says |
| --- | --- |
| `Region_ID`, `Title` | the code, such as `de-DE`, and the words in the window |
| `Ordinal` | the order that counts: for a code with no row of its own, the first row with its country is used, else the first with its language |
| `Date_Order`, `Date_Mark` | `DMY`, `MDY` or `YMD`, and `/`, `.` or `-` between them |
| `Decimal_Mark`, `Thousands_Mark` | a point or a comma; a point, a comma, `'` or the word `space` |

The rows come from Unicode's locale data (CLDR; `CREDITS.md`): `node house_regions.mjs` writes
`HOUSE_Regions.csv`, and `DOTSCRIPT apps/house_regions.dts` makes the table. A day and a month always have
two digits and a year four. Thailand, Iran and Egypt are left out, because their everyday calendar or
digits are others.

- **Only the look changes.** What is stored, sent by ODBC or JDBC, or typed stays as it was: a box
  shows 2026-12-31 and a decimal point while you type in it.
- **A thousands mark is shown only where the field's picture has one** (`999,999.99`), so a student
  number stays 50000001. The marks of a picture are always written `.` and `,`, as in FoxPro.
- **A date with no picture follows the region.** Text that holds a date does when its picture is `@D`,
  FoxPro's code for a date in the current format. Any other picture, such as `@R 9999-99-99`, stays as written.
- A date's format uses the names of `SET DATE`. The engine has no `SET DATE` yet (AIF-182), so `@D` in
  `TRANSFORM()` gives 2026-12-31.

Both programs are tested with one list of cases, `gui/web/test/region_cases.txt`.

## Input forms that do a step

Taking an order or sending an invoice changes several tables at once, by rules. `Work`
names a table of such forms in `work/` inside the app's `Folder`: a row for each form and
one for each box in it, with what can be chosen, what it starts with, and its help. Its
columns: `gui/uidef/uidef_work.hpp`. A menu row or a button opens one with the action
`work.form` and the form's name as its target.

The form's button runs `work/work.py`, always that name, and shows what it answers. The
rules are that program's, so the app and the command line follow the same ones. "Try it"
asks what would happen, and writes nothing. The app closes its tables while the step runs
and reads its lists again after it.

These forms work on the app's own copy. They are refused with `-Server`, because the tables
are the server's then.

## Dot programs

A menu row or a button can also run a function of a Dot program, with no form: the action
`dot.run` and a target such as `students.honor_roll`. The program is `dot/students.prg` in
the app's `Folder`, and holds functions and classes only. A parameter named like a field gets
that field of the selected row. What the function prints or returns is shown in a window.

```text
DOT 1.0
FUNCTION greet(SID, LNAME)
RETURN "Hello " + LNAME + ", student " + STR(SID)
ENDFUNC
```

It needs a dottalkpp of the DEVELOPMENT product, the only one with Dot in it, and it runs over
the app's own copy, so it is refused with `-Server` and on a web page. `-Check` says when the
program or the function is not there. No shipped menu has such a row yet. The rules: DL126 to
DL129 in `docs/maintenance/lanes/dot_language/DOT_LANGUAGE_REFERENCE_V1.md`.

## Limits

Limits today: an app has one table of screens, and a form shows one record of one
table. A row can be added only to a table whose key is a number, because the engine
makes the next key.
