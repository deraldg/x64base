# SQL over the web -- plan, V1

- Status: step 1 approved by the owner 2026-12-28 PT with W-a..W-d as recommended, and
  built (`gui/web/README.md`, "The SQL page"). Step 2 has the owner's go
  (2026-12-29 PT, "build sql page fpr te web next step") and is built, see "Step 2, as
  built" below. Of step 3 the safety part
  has one (owner 2026-12-28 PT, "SURE", to "Shall I start on the safety work? You'd try it
  on Grimwood before paying for anything"); it is built, see "Step 3, the safety part"
  below. It is online since 2026-12-29 PT. The rest is the plan as approved.
- Lane: AIF-215 (`sql_web_server`, `project.x64base.gui`). Written 2026-12-28 PT by
  `member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm`, against development `2d7c5390f`.
- Owner, project chat 2026-12-28 PT: "how can we set up a sql webserver?", then
  "yes and an aif" to a written plan for step 1.

## What it is

A browser talks to a small web server, and the web server passes SQL to our own
SQL server, `x64base_sqld`. Three steps, each with its own go:

1. **SQL page on Grimwood.** A box for a `SELECT` and a results grid. Read-only.
2. **Address for programs.** Send SQL, get JSON back, one login for each program.
3. **Public version.** Sample data only, on a separate hosted machine.

This plan details step 1. Steps 2 and 3 are outlined so step 1 does not block them.

## What already exists

| Need | Already there |
| --- | --- |
| A web server and page | `gui/web` (Next.js, DQ-0318): menu, designed screens, any table, read-only, at `127.0.0.1:3020`. No box for SQL |
| A way from JavaScript to the SQL server | `bindings/js`: login, SELECT, catalog questions. It can encode CANCEL but has no call for it |
| Refusing writes | The page's connection is read-only, and the server refuses a write on it whatever the login may do (25006) |
| Staying inside the database | A table name is plain letters, digits and `_`, and must be a file in the served folder (`Session::table_path`) |
| Logins | Members and tokens of the identity catalog; `data.sql.read` and `data.sql.write`. Both cover every database the server serves, not one |
| A time limit | `limits.statement_timeout_s`, 300 s, one value for everybody; CANCEL stops a statement early (57014) |
| Keeping other web sites out | The page answers only to this computer's own name, so a web site cannot point its own name at it |
| A results grid | `components/Rows.jsx`: select, copy, 200 / 1,000 / 5,000 rows |
| Starting it | `cascade_app.run.ps1 -Web` |
| A test on a scratch server | `gui/web/test/live.test.js`, `Check-WEBPAGE-Windows.ps1` |

JDBC is not needed: the page already speaks the SQL server's own protocol.

Outside prior art (ideas only, no code taken):

- [Datasette](https://docs.datasette.io/en/latest/settings.html) puts a read-only SQL box
  on the web for SQLite. It stops a query after 1 second and returns at most 1,000 rows
  unless told otherwise. Step 1 has the same shape.
- [CloudBeaver](https://github.com/dbeaver/cloudbeaver) (Apache 2.0) is a full SQL tool in
  the browser with a Java server. It might reach us through our JDBC driver; not tried.
  A second program to install and keep up, for more than step 1 needs.
- [SQLPad](https://github.com/sqlpad/sqlpad) (MIT) was close to step 1, and is archived.

## Measured for this plan

2026-12-28 PT, Linux cloud container, server built from `2d7c5390f`, a scratch copy of
Cascade, asked through `bindings/js`. Not run on Windows.

| Asked | Answer |
| --- | --- |
| UPDATE; DROP; two statements; a path or an identity table as the table name | All refused, and the connection stayed usable |
| A join with 531,441 result rows, asking for only 200 of them | 200 rows in 1.6 s, but the server's memory peaked at 1.4 GB |
| A larger join, canceled after 3 s | Stopped after 7.7 s; memory had reached 6.5 GB |
| A five-table join with memory held to about 1 GB | Refused after 1.1 s (`HY000 std::bad_alloc`); the next query worked |
| `WITH ...`, or a comment before `SELECT` | Refused: "Only SELECT is accepted by this context" |

**The row limit does not protect the computer.** The server works out the whole answer
before it sends the first row. A time limit alone does not either: a forgotten join
condition used about 2 GB a second. Step 1 therefore needs a memory limit.

## What is missing

1. **Limits for one login.** Time is one value for the whole server, and memory has none.
   The desktop app and JDBC programs should keep what they have today.
2. **A Stop call** in the JavaScript client.
3. **The page itself.**

## Step 1

### In the SQL server

A new optional part of `sqld.json`:

    "member_limits": {
      "member.ai.sqlpage": { "statement_timeout_s": 10, "memory_mb": 1024 }
    }

- After login, a connection of that member takes its own limits. A member not listed
  works as today. A limit can only be lower than the server's.
- Memory is held by the operating system, for that connection's own process: `RLIMIT_DATA`
  on Linux (the 1.1 s refusal above), and a
  [job object's process memory limit](https://learn.microsoft.com/en-us/windows/win32/api/winnt/ns-winnt-jobobject_basic_limit_information)
  on Windows, where an allocation past the limit also fails. Windows has to be proved first.
- Running out answers in words, for example "This query needs more than 1,024 MB. Add a
  WHERE or a join condition.", with SQLSTATE 53200 (out of memory), not `std::bad_alloc`.

The server keeps the limits, so a mistake in the page cannot lift them, and steps 2 and 3
use the same setting for each program.

### On the page

- `/sql`, reached by a "SQL" link beside the app's name. It is not a menu row, because
  the desktop app reads the same menu table.
- A text box, **Run** (also Ctrl+Enter), **Stop**, and the grid below. The last query stays
  in the box after a reload, kept in that browser only.
- The tables are listed beside the box; opening one shows its fields and types. A click
  puts the name in the box.
- Under the grid: the number of rows, the time it took, and whether there are more.
  Columns carry their field names, not captions, because that is what a query must use.
- A database refusal is shown in the server's words, under the box, with the query kept.
- NULL is shown as a gray `NULL`. A blank date, number or logical shows the same way: the
  page asks for blanks as NULL, because otherwise the first blank date ends the query.
- It has its own connection and login, so a slow query does not hold up the Cascade
  screens. Queries from two browser tabs take turns.
- A query is sent only by POST, and only from this page itself; one sent by another web
  site is refused. The query text is in no address and no log.

### Pull requests

| | What | Size | Done when |
| --- | --- | --- | --- |
| 1 | `member_limits` in `x64base_sqld`; contract sections 6.1 and 9 | M | `sqld_smoke` shows a time and a memory refusal for a listed member, the next query working, and an unlisted member unchanged, **on Windows and Linux** |
| 2 | `cancel()` in `bindings/js` | S | a test stops a running query and uses the connection again |
| 3 | The page, its tests and README | M | the live test runs a SELECT, a refused UPDATE, a refused other-site request, Stop and both limits; `Check-WEBPAGE` passes on Grimwood; the owner has looked at it |

PR 1 changes how a server process is run, so it gets a second opinion from Codex or Grok
("Peer review", `docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md`). No step touches
engine core (`src/xbase`) or a file format.

Once, before PR 3 is used, the owner makes the login on Grimwood: `USER ADD`,
`USER GRANT data.sql.read TO member.ai.sqlpage HOURS 0` (0 = does not expire),
`USER TOKEN`, `USER SAVE`. The exact block comes with that PR.

## Choices for the owner

| | Choice | Recommended | Instead |
| --- | --- | --- | --- |
| W-a | Which data | **the database the page was started for**, Cascade's working copy to begin with | every database the server serves, with a list to pick from: useful later, more to test now |
| W-b | Limits | **200 rows, then 1,000 and 5,000 on request; 10 seconds; 1 GB** | higher, if the benchmark tables should be queried from the page |
| W-c | Login | **its own, `member.ai.sqlpage`, allowed to read only** | the Cascade app's login: nothing to set up, but its limits would then apply to the desktop app too, and it may also write |
| W-d | Where the page lives | **in `gui/web`**, which has the grid, the connection and the launcher | a program of its own: starts all of that again |

## Steps 2 and 3, in outline

**Step 2, for programs.** One POST address in the same web server: SQL in, JSON out. Each
program sends its own member's token, and the web server logs in as that member, so
permissions and `member_limits` already apply. To settle then: how large numbers, dates
and binary values are written in JSON, how a long answer is read in parts, how often a
program may ask, and whether writes are ever offered. It stays on this computer.

### Step 2, as built (2026-12-29 PT)

`POST /api/sql`; how to use it: `gui/web/README.md`, "SQL for programs". What was left open above:

| Question | Settled | Why |
| --- | --- | --- |
| Large numbers | JSON numbers with every digit; `"numbers": "text"` writes them as strings | exact in Python and most others; strings are there for JavaScript, which keeps about 15 digits. [Snowflake](https://docs.snowflake.com/en/developer-guide/sql-api/handling-responses) writes every value as a string |
| Dates, binary | `"2026-12-29"`, UTC times, base64 | |
| Shape | columns once, then rows as lists | two columns of a join can have one name |
| Long answers | up to 10,000 rows and 32 MB, `more`, and the next part by key | nothing is kept between questions. [Datasette](https://docs.datasette.io/en/stable/json_api.html) also stops at a row count and says so |
| How often | two at once for a member, four in all | the SQL server has 16 connections for everybody |
| Login | the program's own, Basic authentication, one connection a question | a revoked token counts at once; about 0.1 s a question on Linux |
| Writes | not offered | the owner's choice to make |
| Database | the one the page was started for | as W-a |

**Step 3, public.** Not before a security review: the SQL server is held to its own
computer until then (rulings J-f and J-h, `docs/contracts/X64BASE_SQLD_SERVER_V1.md`). It
needs a hosted machine with HTTPS, sample data only, a small limit on queries at once, and
a data licence check. Grimwood stays off the internet. The hosted lab proposal under
AIF-183 (2026-12-16) covers much of the same hosting, and should be decided with it.

### Step 3, the safety part (2026-12-28 PT)

By `member.ai.claude.chan_01E54hBVYg3FnjySv4ty66vo`.

- **The review** and what it changed in the SQL server: contract S, 9m.
- **The page for strangers:** one public name, limits for each visitor
  (`gui/web/README.md`, "For strangers").
- **The small server:** `tools/sqld/public_page`, with its own member list and login.
- **Trying it:** `.\cascade_app.run.ps1 -AsPublic` on Grimwood.
- **Data:** Cascade first. Its 330 records are made up (the seed package's README), so no
  licence is needed. Another database needs its own check. Chinook (MIT, Luis Rocha,
  credited on its pages) and the student app (made-up people) are ready for the page since
  2026-12-29 PT; they go online with the owner's say.

- **Online** since 2026-12-29 PT: <https://try.x64base.ai/sql> (the owner: "go for the
  6.00"). What was tested there is in `tools/sqld/public_page/README.md`.
- **The companies at work** (the owner, 2026-12-29 PT: "is it possible to move our
  animations for creamery and oregon rain forests to the ai site to complement the db"):
  their moving screens go into the bundle as files, under `/show/`, each linked with its
  database both ways. By `member.ai.claude.chan_01E54hBVYg3FnjySv4ty66vo`.

- **The home page** (the owner, 2026-12-30 PT: "x64base.ai needs a home page", "run it by
  labtalk"; to LabTalk, about it: "solves the visitor drop problemm", "alpha it is", "the page
  features the site not dottalk per se"): `tools/sqld/public_page/home`, for
  <https://x64base.ai>, on the same server. LabTalk's advice (board.worklog #2090 to #2109):
  a company at work first, then the query. The owner chose that order from pictures, and it is
  online since 2026-12-30. The same day: "when you are in the sql and other db areas there is no
  way back home". The link was there, named "About this site" among the buttons; now it is
  **Home**, first on every page, the moving screens too.
  Then: "faq": six short answers for visitors of this site, and a link to the program's own FAQ.
- **Practice copies of Cascade** (the owner, 2026-12-30 PT: "if the db is small can we allow
  editing and a refresh data button", then "go" to the plan). Built, not online: it goes there
  after the owner has seen pictures and said yes. Each visitor changes a copy of their own,
  because one shared copy would show everybody's typing and one refresh would undo
  everybody's work. `gui/web/README.md` and `tools/sqld/public_page/README.md`, "Practice copies".

Still open: a second pair of eyes on the review;
AIF-183's hosted lab, which covers some of the same hosting. Direct remote access to
`x64base_sqld` (J4) is another question, and this does not need it.

## Not in step 1

Changing data (since 2026-12-30 only in practice copies, by form), saving queries, charts, export files, `WITH` and comments before `SELECT`
(the server refuses both today; each would be its own small change).

## Risks

- **Windows memory limit.** The server's processes may already be inside another job
  object. PR 1 proves this first; if it cannot be done, the plan comes back to the owner.
- **One long engine call.** A time limit works at check points, so one huge sort can run
  past it (contract 9h). The memory limit is the backstop.
- **Anyone using this computer** can read what the page can read, as with the page today.

## NOT CLAIMED

No code changed, nothing run on Windows, the live `sqld.json` and grants on Grimwood not
read, CloudBeaver not tried.
