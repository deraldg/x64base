# A house app in the browser

A Next.js page that draws an app's menu from its menu table and its designed screens from
their table, and opens any table of its database, read-only (AIF-201, DQ-0318; owner
2026-12-25 PT). It is a second renderer of
the rows the desktop apps read, beside the wx one in `gui/uidef`. It is not part of
x64base.com.

    .\cascade_app.run.ps1 -Web           Cascade, http://127.0.0.1:3020
    .\house_app.run.ps1 students -Web    any other app of HOUSE_Apps

The SQL server must be running (`.\start_sqld.ps1`) and must serve the app's database
with its menu table in it. The launcher logs in as `member.ai.cascadeapp`, or as
`-Member`; `data.sql.read` is enough. The first start installs and builds the page.

On Linux, or by hand:

    npm ci && npm run build
    UIDEF_SERVER=127.0.0.1:8766/cascade UIDEF_SERVER_MEMBER=member.ai.cascadeapp \
    UIDEF_SERVER_TOKEN_FILE=<that member's token file> \
    UIDEF_WEB_TITLE="Cascade Precision Mfg" UIDEF_WEB_MENU=CASCADE_App_Menu \
    UIDEF_WEB_SCREENS=CASCADE_App_Screens UIDEF_WEB_FIRST=SALES npm start

## How it works

browser -> this Next.js server -> `bindings/js` (XWP) -> `x64base_sqld`

- The login is the Next.js server's. The token stays in that process.
- It listens on 127.0.0.1 and refuses a request that names another host. There is no
  login for the reader: whoever can use this computer can read what the member can read.
- One connection serves all readers, asked for as read-only, closed after five quiet
  minutes and made again when needed.
- Captions, formats, alignment and hidden fields come from the database's display
  catalog, as in the desktop app. `lib/picture.js` is a port of `include/cli/picture.hpp`,
  held to that header's own answers (`test/picture_cases.txt`).
- `lib/menu.js` follows the rules of `gui/uidef/uidef_menu_rules.cpp`. Items that edit
  are gray, and the status bar says why.
- `lib/screens.js` reads a table of designed screens (`dottalkpp/data/apps/README.md`,
  "Designed screens") by the rules of `gui/uidef/uidef_document.cpp`: tabs, lists,
  labels, and which list follows which row. A list that follows is read again when
  another row is selected. A report with a View runs its SELECT each time. A part this
  page cannot draw is left out and named in Help, About this menu.
- `/screens/<id>` opens a screen by its fixed id, such as `/screens/CU_SO`. `/` opens
  the app's first screen, and `/tables` lists the tables.
- A page reads 200 rows, then 1,000, then 5,000, the most the desktop grid reads too.

## Not here yet

Editing, forms that show one record in boxes (the FoxPro form), a list with a Filter of
its own, and more than 5,000 rows.

Tests: `node --test`. With `SQLD_TEST_HOST` and `X64BASE_SQLD` naming those two built
programs, it also starts a server and the built page and reads every Cascade screen
and table.
On Windows: `tools/checks/pr/Check-WEBPAGE-Windows.ps1`.
