# Changelog

This project follows a lightweight form of Keep a Changelog.

## Unreleased

### Breaking change

- An index on a datetime (`T`) field now holds the date and the time. One built
  by an earlier build held only the date, and is refused until you rebuild it
  with `BUILDLMDB` (x64 tables) or `REINDEX` (`.inx` files). Tables with no
  datetime index need nothing. (DQ-0250.)

### Added

- `HELP /ED` has seven CS101 examples (`HELP /ED EX_VALUES` is the first). Each
  page says what you should see and how to run its script. Concept pages point to
  their examples, and the loops page no longer teaches `WHILE` for counting. (AIF-225.)
- `HELP /ED EX_CASE`: an eighth example. It grades four scores with CASE in an SQL
  query, in the right order, in the wrong order and with no ELSE. (AIF-226.)
- `GOOGLE` (experimental, DEVELOPMENT build): sign in to your Google account
  through your browser and copy a table's events to a calendar that `GOOGLE`
  makes itself (`GOOGLE PUT CAL`). It cannot see your other calendars. You make
  the client once at Google; no Python is needed. Manual page:
  `docs/manuals/user/google.md`. Tested against a stand-in server only. (AIF-223.)
- Apps from a solution file: the word `calendar` puts rows on a Google calendar
  from a button, by `GOOGLE PUT CAL`. Example: the case calendar, started with
  `-Google`. Without that it sends nothing. (AIF-120, AIF-223.)
- `M365 AUTH` signs in through your browser. The typed code is now
  `M365 AUTH DEVICE`, for a machine without a browser; Microsoft advises
  organizations to block that kind of sign-in. A registration of your own needs
  the address `http://localhost` under Mobile and desktop applications. New user
  manual page: `docs/manuals/user/m365.md`. (AIF-216.)
- Required and default values. A new row gets the DEFAULT of each field it leaves
  out, and is refused when a REQUIRED field has no value, on every way in: APPEND,
  INSERT, imports, SQLSEL and ODBC. Declare them with `RULE BIND ... DEFAULT v
  REQUIRED ON`, or with `"required"` and `"default"` in a table schema and
  `DDL CREATE DBF ... WITH RULES`. `REQUIRED ON` is refused while rows are blank
  (`NOCHECK` overrides), and `VALIDATE RULES` lists the rows that break a rule.
  Tables with no such rule behave as before. `COPY TO` and `SORT TO` refuse rows
  that are blank in a REQUIRED field their new table inherits; `WITHOUT RULES`
  copies the data alone. (AIF-184.)
- ArcticTalk (`ARCTICTALK`, `FOXTALK`, `TVISION`) shows its version, commit and
  build time in the Command window title and in Help > About ArcticTalk.
- ArcticTalk: step through the open windows with the back and front buttons in
  a window's upper corners, `F6 Next` on the bottom line, or `F6` / `Shift-F6`.
- ArcticTalk: move or resize a window with two taps. Tap its title or a bottom
  corner, then tap where it goes. Phone terminals send no drags. A swipe over
  the Output window scrolls it while the Command window stays active.
- Datetime (`T`) fields read and write milliseconds, shown as
  `20240115120000.250` and left off when zero. The table format is unchanged.
  `REPLACE`, `SEEK`, `IMPORT`, `IMPORTSQL`, `EXPORT` and SQLSEL all take them;
  finer digits round to the nearest millisecond, and an import reports how many
  it rounded. (DQ-0250.)
- `UNOW(3)` and SQLSEL `CURRENT_TIMESTAMP(3)` give the UTC time with
  milliseconds. `NOW()`, `UNOW()` and `CURRENT_TIMESTAMP` stay at whole
  seconds. (DQ-0250.)
- ODBC driver and SQL server: datetime columns read as timestamps with three
  decimals, in UTC. This needs driver 0.3.9 or later. (DQ-0250.)

### Fixed

- The download now holds the license of every outside library in it, unchanged,
  in `licenses/`, with a list in `THIRD_PARTY_NOTICES.txt`. Earlier downloads
  held only the x64base license.
- A date (`D`) field compared with text that holds a date and a time, such as
  `DUE <= '2024-12-31 23:59:59'`, now counts as midnight of its day. The two were
  compared as text, which could keep the wrong rows with no message.
- ArcticTalk: one drag on a window's title moves it, also when another window
  is active. The first drag used to only bring the window to the front.
- ArcticTalk: the Output window shows its scroll bars whenever the output is
  too long or too wide, and only then. They used to show only while that window
  was active, and stopped working after 32,767 lines.
- ArcticTalk: the Output window keeps its back and front buttons on a
  phone-sized screen, where its title shortens to `Output`.
- ArcticTalk: every menu and menu item is in reach on a small screen. What does
  not fit on the menu bar, or below it, moves into a last entry, `More`. A menu
  that is too wide leaves out its column of command names. Both used to run off
  the screen.
- ArcticTalk: the Output window's horizontal slider starts a few columns in, so
  tapping its left arrow on a phone does not open the terminal's side panel.
- SQLSEL and `COUNT FOR` compare long numbers digit by digit. Two numbers of
  more than 15 digits that differed only at the end used to count as equal, so
  a query over such numbers can now return more groups or fewer matches.
  (DQ-0250.)

## 1.4.0-beta (beta 1.e) -- 2026-12-13

Highlights (detail in `RELEASE_NOTES.md`, "Changes since beta 1.d"): remote
BBS for beta testers (`USER INVITE ... HOST`, `BBS REMOTE`, daemon `SETUP`,
`BOARDS` and per-connection identity reload; AIF-191), `TALK`, `CONCH`
(AIF-195), SQLSEL coverage and index-aware speed, TPC-derived benchmark
bundles, `SET INDEXTXN` ON by default, and the entries below.

### Breaking change

- `WEB GET`, `WEB HEAD` and `WEB FETCH` now refuse to run unless both
  `DOTTALK_ALLOW_HOST_COMMANDS=1` and `DOTTALK_ALLOW_NETWORK=1` are set, like
  every other command that reaches the network. The refusal says
  `network is off`. `WEB OPEN`, `LAUNCH`, `DEFAULT` and `RETRO` are unchanged.
  (AIF-197 S0; M365 ruling M-k.)

### Added

- `M365` (experimental, DEVELOPMENT build): sign in to a Microsoft 365 or
  personal Microsoft account with a device code and read your profile through
  Microsoft Graph. Verbs `USAGE`, `STATUS`, `AUTH`, `LOGOUT`, `ME`. Sign-in is
  done by `tools/m365/m365_token.py` with Microsoft's MSAL for Python
  (`pip install msal msal-extensions`); the sign-in is kept encrypted under
  `%LOCALAPPDATA%\x64base\m365` and the access token stays in memory. Needs
  the network switches and the `host.shell` permission. (AIF-199 S1.)
- `M365 LIST CAL [DAYS n]` (experimental): list your calendar for the next
  1 to 31 days (default 7) in local time, read-only, through Graph
  `calendarView`. It needs the Calendars.Read permission, which you grant once
  with `M365 AUTH FOR CAL` (incremental consent; `M365 AUTH` still asks only
  for User.Read). A school account may need its admin's approval for this
  permission. If the connection drops while `M365 AUTH` waits for the sign-in
  code, the helper keeps waiting with the same code (up to 3 retries).
  (AIF-199 S2.)
- `M365 LIST MAIL [TOP n]` and `M365 LIST FILES [PATH folder]`
  (experimental, read-only): the newest Inbox messages (headers only, 10 by
  default, up to 50; bodies are never fetched) and one OneDrive folder
  (folders first, up to 500 items). Grant each permission once with
  `M365 AUTH FOR MAIL` (Mail.Read) or `M365 AUTH FOR FILES` (Files.Read);
  `FOR` takes several words, e.g. `M365 AUTH FOR CAL MAIL FILES`. A folder's
  item count shows after its name as `(n items)`. (AIF-199 S3.)
- `M365 SEND FROM <body-file> [TO <address>] SUBJECT <text>` (experimental):
  send one plain-text mail from the signed-in Microsoft account through Graph
  `sendMail`, saved to Sent Items. `TO` is one address and defaults to your own;
  `SUBJECT` is last and reads to end of line; the body file is at most 128 KB
  (UTF-8, or the Windows code page on Windows). Needs Mail.Send, granted once
  with `M365 AUTH FOR SEND`, the only write permission M365 asks for. No
  fallback to SMTP: a failed send says so and names `SMTP SEND`. (AIF-199 S4.)
- `M365 LIST CAL|MAIL|FILES ... INTO [<table>]` (experimental): save the list
  as an x64 table instead of printing it (M365CAL, M365MAIL, M365FILES, or a
  name you give) under `DATA/m365/`, which git ignores because the rows are
  your own data. The shapes are DDL schema_json_v1 files in
  `SCHEMAS/m365/`; times are UTC. INTO replaces only a table M365 wrote, and
  refuses one that is open, has an index beside it, or has other fields.
  (AIF-199 S5.)
- `CANVAS` (experimental, DEVELOPMENT build; slice C1): the local verbs of a
  read-only Canvas LMS connector. `USAGE`, `STATUS`, `SITE`, `TOKEN SET/CLEAR`
  (no-echo prompt, then the token's expiry date), `ENDPOINTS` (the GET calls
  the read verbs will make) and `OUTBOX` work now. The read verbs (`PROBE`,
  `COURSES`, `CONTENTS`, `ASSIGNMENTS`, `SUBMISSION`, `GRADES`, `CALENDAR`,
  `PULL`, `CALL`) check the gates and their arguments, refuse an expired token,
  and say they arrive in slice C2; nothing is sent. Shares `src/cli/lms/lms_core`
  with `MOODLE`. (AIF-198 C1.)
- `CANVAS` read verbs (slice C2): `PROBE`, `COURSES`, `CONTENTS`,
  `ASSIGNMENTS`, `SUBMISSION`, `GRADES`, `CALENDAR`, `PULL` and `CALL` now read
  your own Canvas data over the REST API (GET only, token in the Authorization
  header) into the eight `CNV*` tables under `DATA/lms/canvas/<site>/`. Lists
  follow the Link header (100 rows a page, at most 100 pages); a next-page
  link or redirect to another host is refused, so the token only reaches the
  configured site. When Canvas throttles (429, or 403 "Rate Limit Exceeded")
  it waits (Retry-After, else 1-2-4-8 s) and retries up to 4 times. Over
  several courses, one that refuses a part (401/403/404) is skipped with a
  note. (AIF-198 C2a.)
- Canvas test site for developers: `labtalk/canvas/sandbox/canvas_sandbox.sh`
  runs Instructure's canvas-lms image (2019 build, pinned) on 127.0.0.1:8791
  with fake courses and users, and writes a fake student's token outside the
  repo. Registered on the campus spine as `canvas_sandbox`. (AIF-198 C2b.)
- `REGRESSION RUN CANVASRO`: the graded CANVAS read-only check (opt-in with
  `DOTTALK_CANVAS_TEST_SITE`; UNMEASURED otherwise). Runs against the offline
  fixture server or the canvas-lms sandbox and reads the answers back from the
  CNV* tables. `canvas_fixture_server.py --write-token` stores its fake token
  where CANVAS reads it. New user-manual page
  `docs/manuals/user/lms-connectors.md` for MOODLE and CANVAS. (AIF-198 C3.)
- `labtalk/canvas/sandbox/canvas_current.sh`: a second Canvas test site built
  from a pinned current canvas-lms release with canvas-lms's own Docker
  development setup, on 127.0.0.1:8792 beside the 2019 site. For Grimwood WSL
  (the build needs network hosts the cloud container cannot reach). (AIF-198.)

### Removed

- The unregistered `MS365` OneDrive-folder exchange code (`src/ms365/`, its
  header and two unbuilt tests). It was compiled into DEVELOPMENT builds but no
  command ever reached it. `M365` replaces the idea. (AIF-199, ruling M-a.)

### Fixed

- `CANVAS TOKEN SET` refused tokens without a `<digits>~` prefix, which
  older Canvas sites (and the sandbox image) issue. The prefix is now
  optional. (AIF-198 C2b.)
- `MOODLE TOKEN SET` (and now `CANVAS TOKEN SET`) inside a `--script` run on a
  real console read the NEXT SCRIPT LINE as the token, because `--script`
  swaps `std::cin` for the script file while fd 0 stays a terminal. The shared
  no-echo prompt now refuses there, as `USER LOGIN` already did (OI-050).
  (Found by AIF-198 C1.)

### Changed

- `WEB` uses the shared HTTP client (`src/cli/net/http_client.*`). An HTTP
  error now shows the server's error body, `WEB HEAD` prints the response
  headers, `WEB FETCH` writes nothing on an HTTP error, query strings are kept,
  and Linux builds with libcurl can run `WEB GET/HEAD/FETCH`.

## 1.3.0-beta (beta 1.d) -- 2026-12-06

Fix release. `CONTINUE` after `LOCATE`, `LOCATE` under an order,
`LIST NEXT`/`REST`, `DOTSCRIPT OUT`, `INDEX ON` on x64 tables (into the CDX),
numeric LMDB key order (rebuild LMDB once after upgrading), host-aware lock
recovery, FoxPro `.fpt` memo reads, and SQL date and transaction rules. See
`RELEASE_NOTES.md`.

## 1.2.0-beta (beta 1.c) -- 2026-12-04

Native NULL for x64 tables, NULL through conversion and SQLSEL, and identity
hardening. See the "Changes in beta 1.c" section of `RELEASE_NOTES.md`.

## 1.1.0-beta (beta 1.b) -- 2026-11-27

First public beta. See `RELEASE_NOTES.md`.

### Added

- Dual license: GPL-3.0-only, or a commercial license (`LICENSING.md`, decided
  2026-08-08; an earlier tentative MIT designation is withdrawn), and public
  contribution/security policies.
- Cross-platform C++ build and test workflow for the public `main` branch.
- Portable core build presets and optional dependency features.
- Explicit public project status and release-readiness documentation.
- `CONTRIBUTING.md` now states how to choose a baseline branch: enumerate
  published branches, read from `development`, open pull requests against
  `main`.

### Changed

- Public `main` is defined as the canonical collaboration and release branch.
- Risky external processes use the shared security authorization policy.
- `COMMIT` no longer reports success or clears remaining retry state after a
  memo flush failure.

### Security

- Network and external-process commands are disabled unless explicitly
  authorized by environment policy.
