# A house app in the browser

A Next.js page that draws an app's menu from its menu table and its designed screens from
their table, opens any table of its database, and runs a query you type, all read-only except a
visitor's own practice copy (AIF-201, DQ-0318; owner
2026-12-25 PT; the SQL page AIF-215, owner 2026-12-28 PT). It is a second renderer of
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
    UIDEF_WEB_THEMES=HOUSE_Themes UIDEF_WEB_THEME=GREENBAR \
    UIDEF_WEB_SCREENS=CASCADE_App_Screens UIDEF_WEB_FIRST=SALES npm start

## Several apps on one page

`UIDEF_WEB_APPS=<file>` instead of `UIDEF_WEB_TITLE` and the names after it: a JSON list of
rows of `HOUSE_Apps`, by column name, and for each its `Database` on the SQL server when that is
not its `App_ID` (`lib/apps.js`). The first app is at `/`, the others at `/<App_ID>`, such as
`/chinook/sql`. **Other databases**, at the top, goes from one to another. The logins are the
same for all: `data.sql.read` covers every database the server has.
`tools/sqld/public_page/bundle.sh` writes such a file with `house_app_check --row`.

## How it works

browser -> this Next.js server -> `bindings/js` (XWP) -> `x64base_sqld`

- The login is the Next.js server's. The token stays in that process.
- It listens on 127.0.0.1 and refuses a request that names another host, unless it has a
  public address ("For strangers" below). There is no login for the reader: whoever can
  use this computer can read what the member can read.
- For each database one connection serves all readers, and a second one the SQL page. Both are asked for as read-only, closed after five quiet
  minutes and made again when needed.
- Captions, formats, alignment and hidden fields come from the database's display
  catalog, as in the desktop app. `lib/picture.js` is a port of `include/cli/picture.hpp`,
  held to that header's own answers (`test/picture_cases.txt`).
- `lib/menu.js` follows the rules of `gui/uidef/uidef_menu_rules.cpp`. Items that edit
  are gray without a practice copy, and the status bar says why.
- `lib/screens.js` reads a table of designed screens (`dottalkpp/data/apps/README.md`,
  "Designed screens") by the rules of `gui/uidef/uidef_document.cpp`: tabs, lists,
  labels, and which list follows which row. A list that follows is read again when
  another row is selected. A report with a View runs its SELECT each time, unless
  `UIDEF_WEB_KEEP=1` says that nobody writes to the tables (`lib/kept.js`). A part this
  page cannot draw is left out and named in Help, About this menu.
- `/screens/<id>` opens a screen by its fixed id, such as `/screens/CU_SO`. `/` opens
  the app's first screen, and `/tables` lists the tables.
- A page reads 200 rows, then 1,000, then 5,000, the most the desktop grid reads too.
- **Grid lines**, at the top, draws lines around every row and column of every list. Off at
  first; the browser remembers it, as it does the text size.
- The stripes go on below the last row, to the bottom of the list, as on report paper.
- The row selector is the strip of holes at the edge of a list, one for each row; a click on
  a hole selects its row. The grid's `RowSelector` in the table of screens says left, right,
  both or none; left when it says nothing. **Row selector**, at the top, puts it on one side
  for every list, in this browser.
- **System default**, **Light** or **Dark**, beside it. System default follows the computer.
- The list of themes, beside that: any theme of the table, for this browser. It is a cookie,
  `x64base-web.theme`, because the server draws the page with the colors.
- **Edit, Preferences**, in an app whose menu asks for it, has these choices and the text size in one
  window. Its lines are the rows of `HOUSE_Prefs` (`UIDEF_WEB_PREFS` for a single app; `lib/prefs.js`;
  `dottalkpp/data/apps/README.md`, "Preferences").
- An app with a region (`UIDEF_WEB_REGION`, `UIDEF_WEB_REGIONS=HOUSE_Regions` for a single app) writes
  dates, numbers and counts of rows as that region does; `auto` is the first language the browser asks
  for. The reader's **Region** and **Date format** are the cookies `x64base-web.region` and
  `x64base-web.date-format` (`lib/region.js`; `dottalkpp/data/apps/README.md`, "Region").
- An app with a time zone (`UIDEF_WEB_TIME_ZONE` for a single app) shows a T field as the clocks there
  showed it, with the difference from UTC. With `auto` the page tells the server the browser's own zone once, in the
  cookie `x64base-web.browser-zone`. The reader's **Time zone** is the cookie `x64base-web.time-zone`
  (`lib/zone.js`; `dottalkpp/data/apps/README.md`, "Time zone"). `/api/sql` and the SQL page give UTC.
- An app with a language (`UIDEF_WEB_LANGUAGE` for a single app) says the page's own words in it;
  `auto` is the first language the browser asks for that there are words in. The reader's **Language** is the
  cookie `x64base-web.language` (`lib/words.js`; `dottalkpp/data/apps/README.md`, "Language"). Its title, menu,
  captions and help come from the table that its row names in `Words` (`UIDEF_WEB_WORDS` for a single app).
- The colors are a theme: the row of `HOUSE_Themes` that the app's row names in `Theme`
  (`dottalkpp/data/apps/README.md`, "Themes"). Help, About this menu names it, and any color
  to fix. With no such table the page has the colors in `app/page.css`.

## Practice copies

An app whose row names a folder in `Practice` (`UIDEF_WEB_PRACTICE` for a single app) lets a
visitor edit (owner's go 2026-12-30 PT). **Try editing** gives them a copy of the tables that nobody else sees, named by a
random word in a cookie. In it they change, add and delete rows: with the buttons, a double
click, F2 or Enter, and Delete on the selected row. Every list, report and query of theirs reads the copy. **Refresh data** puts
the first data back, for them only. The next visitor may have the copy after 30 quiet minutes.
Nothing is kept: it is for practice.

- `lib/practice.js`: the folder holds `original/` and `1/live`, `2/live` and so on. The SQL server
  serves `1/live/dbf` as `<database>_try1`, `read_write`. This process must be able to write
  in those folders, and be alone on them.
- It needs a login of its own, with `data.sql.read` and `data.sql.write`:
  `UIDEF_WEB_EDIT_MEMBER` and `UIDEF_WEB_EDIT_TOKEN_FILE`. Without them there is no such
  button. The page writes only to a database named `_try<n>`, and what a visitor types on the
  SQL page still only reads.
- A change is a form with values; `lib/rules.js` and `lib/edit.js` make the statement, for one row by its
  primary key, and save it at once. An UPDATE names what the form showed, so a row changed in
  another tab is not overwritten.
- The rules are the desktop app's (`gui/uidef/uidef_rules.hpp`): required boxes, defaults,
  unique codes locked after they are added. One is stricter: a number that points to another table
  must be there, also where `meta/` calls the link SOFT, which the desktop app does not check.
- On a public page two statements run at once on all copies together: the edit login can have
  no memory limit (contract S, 9l), and eight visitors' reports at once need too much.

The launchers on Grimwood don't set this up; `tools/sqld/public_page` does.

## The SQL page

`/sql`, behind the **Write a SQL query** button beside the app's name. Type a `SELECT`, press Run or Ctrl+Enter; Stop ends
a query that is running. The list beside the box shows every table and, under its `+`, the
fields; a click puts the name in the box, at the cursor. In an empty box a table starts a
`SELECT`. Clear empties the box; Ctrl+Z takes back a click or a Clear.

- 200 rows, then 1,000 and 5,000 on request. Each step runs the query again.
- Columns carry field names, because a query has to use them. NULL shows as a gray
  `NULL`, and so does a blank date, number or logical.
- What the database refuses is shown in its own words, with the query kept.
- The page has its own connection, so a slow query does not hold up the screens. Two
  browser tabs take turns on it.
- A query is sent by POST, from this page only: another web site's is refused. The text is
  in no address and no log. The browser remembers the last one, on this computer.
- Nothing here inspects the query. The connection is read-only, the login holds
  `data.sql.read` only, and `member_limits` in the SQL server's `sqld.json` says how much
  time and memory one query may use (contract S, 9l).

It needs a login of its own, once. The owner, in the CLI:

    USER LOGIN member.derald
    USER ADD member.ai.sqlpage AI
    USER GRANT data.sql.read TO member.ai.sqlpage HOURS 0
    USER TOKEN member.ai.sqlpage
    USER SAVE

Then in `dottalkpp/data/sqld.json`, beside `"limits"`, and restart the SQL server:

    "member_limits": { "member.ai.sqlpage": { "statement_timeout_s": 10, "memory_mb": 1024 } },

The launcher finds the token file by itself. By hand, set `UIDEF_WEB_SQL_MEMBER` and
`UIDEF_WEB_SQL_TOKEN_FILE` as well. Without them there is no such button, and `/sql` says why.

## SQL for programs

`POST /api/sql` takes a `SELECT` from a program on this computer and answers in JSON. The
program sends its own member and token as Basic authentication, so it reads what that
member may read, within that member's `member_limits`. It is read-only for everybody.

    # PowerShell
    $member = 'member.ai.sqlpage'
    $token = (Get-Content "$env:LOCALAPPDATA\x64base\bbs\tokens\$member.token" -TotalCount 1).Trim()
    $login = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes("${member}:$token"))
    $body = @{ sql = 'SELECT Item_ID, SKU FROM CASCADE_Items'; maxRows = 5 } | ConvertTo-Json
    $answer = Invoke-RestMethod http://127.0.0.1:3020/api/sql -Method Post -ContentType application/json -Headers @{ Authorization = "Basic $login" } -Body $body
    $answer.rows | ForEach-Object { $_ -join '  ' }

    # Python
    import base64, json, urllib.request
    from decimal import Decimal
    login = base64.b64encode(f'{member}:{token}'.encode()).decode()
    request = urllib.request.Request('http://127.0.0.1:3020/api/sql',
        json.dumps({'sql': 'SELECT Item_ID, SKU FROM CASCADE_Items', 'maxRows': 5}).encode(),
        {'Content-Type': 'application/json', 'Authorization': 'Basic ' + login})
    with urllib.request.urlopen(request) as response:
        answer = json.load(response, parse_float=Decimal)

The answer: `{"columns": [{"name", "type", "length", "decimals"}], "rows": [[...]], "more": false, "ms": 3}`.

| Send | |
| --- | --- |
| `sql` | one `SELECT` |
| `maxRows` | 1 to 10,000; 1,000 when left out. An answer is at most 32 MB |
| `numbers` | `"number"` (default) or `"text"` |

- **Values.** NULL, and a blank date, number or logical, is `null`. A date is
  `"2026-12-29"`, a date with time is UTC, binary is base64. A number has all its digits.
  JavaScript, and any program that reads JSON numbers as floating point, loses digits past
  about 15: ask for `"numbers": "text"` there, which writes BIGINT and DECIMAL as strings.
- **A long list, in parts.** When `more` is true, ask again for the keys after the last one:
  `SELECT ... WHERE Item_ID > 1000 ORDER BY Item_ID`.
- **Refusals** are `{"error", "state"}`; go by the HTTP status and the SQLSTATE, not the text.
  400 is the question (`42S02` no such table, `25006` a write, `57014` too long, `53200` or
  `54000` too big), 401 the login, 429 or 503 try again, after `Retry-After` when it is there.
- **How often.** Each question logs in by itself, so a revoked token counts at once. That
  is about 0.1 s a question (Linux): ask for many rows, not many times. One member runs two
  at once, all programs together four.
- **Wrong tokens.** After three refused logins in a minute, new ones wait. The SQL server
  would otherwise turn away this whole computer, and the page and the desktop app with it.
- A web page can't use it: a request a browser sends for a web site is refused. A public
  page (below) does not have the address.

Give each program a member of its own, as for the SQL page above, **and an entry in
`member_limits`**. Without one it has the server's own limits: 300 seconds, and no limit
on memory.

## For strangers

`UIDEF_WEB_PUBLIC=https://<name>` gives the page one public address. It still listens on
127.0.0.1: a web server on the same computer holds the certificate and passes requests on
(`tools/sqld/public_page`, which also says what a visitor can and can't do). Then:

- only that name is answered, and a query is taken only from that address;
- each visitor has a pace and at most two queries at once (`lib/public.js` has the numbers);
- a query is at most 4,000 bytes and shows at most 1,000 rows;
- three queries run at once, whatever their databases, and the next ones wait;
- when something is wrong with the server, a visitor reads "The database is not answering
  right now", and the reason is in the page's log.

`UIDEF_WEB_HOME=https://<name>` puts **Home** first at the top of every page, a link to the
site's home page. A link can bring a query to the SQL page, `/sql#ask=<the query, encoded>`: it
goes into the box and waits for Run.

To try it here: `.\cascade_app.run.ps1 -AsPublic`, http://127.0.0.1:3021. It is online at
<https://try.x64base.ai/sql>.

## Not here yet

Editing, forms that show one record in boxes (the FoxPro form), a list with a Filter of
its own, and more than 5,000 rows. On the SQL page: saved queries, charts, export, `WITH`,
and a comment before `SELECT` (the server refuses the last two).

Tests: `node --test` (`api.test.js` is SQL for programs); what they share is in `testing/`. With `SQLD_TEST_HOST` and `X64BASE_SQLD` naming those two built
programs, and `DOTTALKPP` the CLI for the rules of the practice copies, it also starts a server and the built page reads every Cascade screen
and table, and runs, refuses, stops and limits queries on the SQL page.
On Windows: `tools/checks/pr/Check-WEBPAGE-Windows.ps1`.
