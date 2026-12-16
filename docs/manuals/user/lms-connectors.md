---
page_id: USER-LMS-01
title: Reading your courses from Moodle and Canvas (MOODLE, CANVAS)
audience: DotTalk++ users who want their own course data from a campus LMS as x64 tables
status: DEVELOPMENT-RUNTIME-VERIFIED
maturity: M4
last_verified: 2026-12-13
runtime_scope: "Linux cloud container (g++ 13, libcurl), DEVELOPMENT build of development dc3d7aba + AIF-198 C3; CANVAS against the offline fixture server, MOODLE against the moodle-docker sandbox; fake data only. Not yet re-run on Windows (MSVC, WinHTTP)."
proofs:
  - proofs/user_lms_connectors_v1.dts
  - proofs/user_lms_connectors_v1.console.txt
  - proofs/user_lms_connectors_v1_netoff_RED.console.txt
---

# Reading your courses from Moodle and Canvas (MOODLE, CANVAS)

Every step on this page was run (`proofs/user_lms_connectors_v1.console.txt`),
and so was the refusal with the network switches off
(`proofs/user_lms_connectors_v1_netoff_RED.console.txt`). Both runs were
against local test sites holding fake data only.

`MOODLE` and `CANVAS` copy **your own** course data out of a learning
management system (LMS) into ordinary x64 tables. That data is your courses,
the course contents, your assignments, your submissions, your grades and your
calendar. Then you can query it with `SQLSEL`, `LIST` or anything else in
DotTalk++. Both commands are **read-only**. They never change anything in the
LMS, and they read only what the LMS lets your own account see.

- **Moodle** is open-source software (GPL-3.0), run by Moodle HQ and by many
  schools themselves.
- **Canvas** is Instructure's LMS. canvas-lms is open-source software
  (AGPL-3.0), and hosted Canvas is Instructure's own service. CANVAS talks only
  to its documented REST API; nothing of canvas-lms is copied into DotTalk++.

Both are **experimental** and exist only in DEVELOPMENT builds. They share
one core (`src/cli/lms/lms_core`), so they behave the same way. The
differences are noted below.

## 1. Before you start

**Purpose:** these commands reach the network with your token, so three
switches must all be on.

1. **Log in as yourself** at the dot prompt (`USER LOGIN <member>`, then the
   password at the `Password:` prompt). AI members never may use the network
   verbs: they may run `USAGE`, `STATUS`, `OUTBOX` and, for CANVAS,
   `ENDPOINTS`.
2. **Turn on both network switches** in the shell that starts DotTalk++:

   ```powershell
   $env:DOTTALK_ALLOW_HOST_COMMANDS = '1'
   $env:DOTTALK_ALLOW_NETWORK = '1'
   ```

   The switches belong to that one window. Set them again in every new window.
3. **Have a token from the LMS.** In Moodle it is under Preferences > Security
   keys. In Canvas it is under Account > Settings > New access token. Your
   school may not allow students to make tokens. If so, these commands cannot
   reach that school's site; ask the school, and do not try to get around it.

With a switch off, every network verb refuses and sends nothing:

```text
CANVAS PROBE: network is off -- set DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1
MOODLE PULL: network is off -- set DOTTALK_ALLOW_HOST_COMMANDS=1 and DOTTALK_ALLOW_NETWORK=1
```

## 2. Point it at your site and store the token

```text
CANVAS SITE https://canvas.example.edu
CANVAS TOKEN SET
```

- `SITE` takes **https** only. Plain http is allowed only for `localhost`,
  `127.0.0.1` and `::1`, which is what the test sites use:

  ```text
  CANVAS SITE: only https sites are accepted (plain http only for localhost, 127.0.0.1 or ::1)
  ```

- `TOKEN SET` asks for the token **at a prompt that does not echo**. CANVAS
  then asks for the expiry date Canvas showed you (Enter skips). A token
  typed on the command line is refused, because it would stay in scrollback
  and transcripts:

  ```text
  CANVAS TOKEN SET: refused -- a token typed on the command line lands in scrollback and transcripts; run CANVAS TOKEN SET and paste it at the prompt
  ```

- On Windows the token is encrypted for your Windows account (DPAPI) under
  `%LOCALAPPDATA%\x64base\canvas\` (or `\moodle\`). On Linux it is a file
  under `~/.local/share/x64base/...` that only you can read (mode 0600).
  An unencrypted token file is accepted only for a loopback test site.
- `TOKEN CLEAR` deletes the stored token.

## 3. Check the setup

```text
CANVAS STATUS
```

```text
  site        : http://127.0.0.1:8790  (127-0-0-1-8790)
  token       : present (plain file; local sandbox)
  expires     : 2027-02-11 (60 day(s) left)
  tables      : <data>/lms/canvas/127-0-0-1-8790
  network     : on
  identity    : member.derald -- may use network verbs
  http client : libcurl
```

`STATUS` sends nothing and never prints the token. The name in brackets is the
site's **slug**, which is the folder its tables go in. Canvas tokens expire. Inside 7 days of the
date, STATUS and the read verbs warn you, and after it they refuse until you
run `TOKEN SET` again.

## 4. Read your data

```text
CANVAS PROBE
CANVAS PULL
```

```text
CANVAS PROBE: signed in as Casey Student (fake) (user id 4001) on http://127.0.0.1:8790
CANVAS PULL: 2 module(s) -> CNVMODULE, 3 item(s) -> CNVITEM
CANVAS PULL: 2 assignment(s) in 2 course(s) -> CNVASSIGN
CANVAS PULL: 2 course total(s) and 2 assignment score(s) -> CNVGRADE
CANVAS PULL: 2 event(s) in the next 30 day(s) -> CNVEVENT
CANVAS PULL: 6 of 6 step(s) done; tables in <data>/lms/canvas/127-0-0-1-8790
```

- `PROBE` checks the token and shows who you are signed in as.
- `PULL` runs every read in turn. Its first two steps are PROBE and COURSES,
  which print their own lines. Then come CONTENTS, ASSIGNMENTS, GRADES and
  CALENDAR.
- Each read verb also runs alone: `COURSES`, `CONTENTS <courseid>`,
  `ASSIGNMENTS [<courseid>]`, `GRADES [<courseid>]`, `CALENDAR [DAYS <n>]`,
  and `SUBMISSION <courseid> <assignid>` (MOODLE: `SUBMISSION <assignid>`).
- When one course refuses one part, for example because a teacher hid the
  grades, that course is **skipped with a note** and the rest still lands:

  ```text
  CANVAS PULL: course 102 skipped (HTTP 404: The specified resource does not exist. -- not found: check the id (CANVAS COURSES lists your course ids))
  ```

- MOODLE's PULL has 5 steps (PROBE, COURSES, ASSIGNMENTS, GRADES, CALENDAR):

  ```text
  MOODLE PROBE: x64base LTI sandbox (Moodle 5.3.2+ (Build: 20261208)) as lti_student1, user id 4, 7 function(s) allowed
  MOODLE PULL: 5 of 5 step(s) done; tables in <data>/lms/moodle/localhost-8000
  ```

**How CANVAS is careful with your token.** The token goes only in the
`Authorization` header, never in a URL. Canvas sends long lists in pages, and
CANVAS follows the next-page link only on the same site. A link or redirect
to any other host is refused, so the token never leaves your site. When
Canvas asks it to slow down (HTTP 429, or 403 "Rate Limit Exceeded"), it
waits and tries again, up to 4 times. `CANVAS ENDPOINTS` lists every call the
read verbs make.

## 5. Query the tables

Each read verb **replaces** its table with a fresh snapshot. Every row starts
with `SITE` and `PULLED_AT`, the time of the pull in UTC.

| CANVAS | MOODLE | What it holds |
| --- | --- | --- |
| CNVSITE | MDLSITE | who you are on the site |
| CNVCOURSE | MDLCOURSE | your courses (CANVAS: with your current score) |
| CNVMODULE, CNVITEM | MDLSECTION, MDLMODULE | course contents |
| CNVASSIGN | MDLASSIGN | assignments, due dates, points |
| CNVSUBMIT | MDLSUBMIT | your submission for one assignment |
| CNVGRADE | MDLGRADE | course totals and per-assignment scores |
| CNVEVENT | MDLEVENT | calendar events |

They live under `DATA/lms/canvas/<slug>/` and `DATA/lms/moodle/<slug>/`.
Open one by its path from the data folder:

```text
USE lms/canvas/127-0-0-1-8790/CNVGRADE
SQLSEL NAME, SCORE FROM CNVGRADE WHERE KIND = 'ASSIGN' AND SCORE > 0
```

```text
NAME | SCORE
Lab 1 -- Database literacy | 87.50
1 row(s) selected.
```

```text
USE lms/moodle/localhost-8000/MDLGRADE
SQLSEL ITEMNAME, GRADE, GRADEMAX FROM MDLGRADE WHERE ITEMMOD = 'assign'
```

```text
ITEMNAME | GRADE | GRADEMAX
Lab 1 -- Database literacy (sandbox) | 87.0000 | 100.0000
1 row(s) selected.
```

## 6. Anything else: CALL

`CALL` reads any other GET endpoint and prints the JSON, or writes it with
`TO <file>`. It reads every page.

```text
CANVAS CALL /api/v1/courses/101/assignments per_page=5 TO tmp/assign.json
MOODLE CALL core_webservice_get_site_info
```

CANVAS takes only paths under `/api/v1/`, and refuses `access_token=`
because the token must stay in the header:

```text
CANVAS CALL: refused 'access_token' -- the token is sent only as an Authorization header
```

MOODLE takes only functions on its read-only list (`MOODLE STATUS` shows
it) and refuses anything that would change the site.

## 7. Practice without a school: the test sites

You do not need a school account to try any of this. Two kinds of local test
site come with the tree. Both hold fake data only and listen on this machine
only:

- **The CANVAS fixture server**, offline, Python standard library only:

  ```text
  python labtalk/canvas/fixtures/canvas_fixture_server.py --write-token
  python labtalk/canvas/fixtures/canvas_fixture_server.py
  ```

  The first line writes its fake token (only this server accepts it) where
  CANVAS reads it. The second starts it on `http://127.0.0.1:8790`.
- **The real systems in Docker** (WSL on Windows): Moodle with
  `labtalk/lti/sandbox/moodle_sandbox.sh up`, `seed`, `ws-token` on
  `http://localhost:8000`, and canvas-lms with
  `labtalk/canvas/sandbox/canvas_sandbox.sh up`, `token` on
  `http://localhost:8791`. The first `up` downloads the images, so it needs
  WSL egress (`NET EGRESS OPEN`).

The graded checks `REGRESSION RUN MOODLERO` and `REGRESSION RUN CANVASRO`
run the same steps and read the answers back from the tables. They only run
when you point them at a test site (`DOTTALK_MOODLE_TEST_SITE`,
`DOTTALK_CANVAS_TEST_SITE`). Otherwise they report UNMEASURED and send
nothing.

## Caveats

- **Read-only, your own data.** No verb writes to the LMS. Grading,
  launching tools from a course, and sending grades back to a course belong
  to the LTI tool at the LabTalk level (`labtalk/lti/README.md`), not to
  these commands.
- **One person, one token.** A personal token is fine for your own data.
  Canvas's API policy requires OAuth2 for an app that many people use, and
  that is a later slice.
- **Snapshots.** A table shows the LMS at `PULLED_AT`. Run PULL again for
  fresh data.
- **Not yet proven on Windows.** The proofs on this page ran on Linux with
  libcurl. The Windows build uses WinHTTP and DPAPI and still needs its own
  run.

## Credits

Moodle (GPL-3.0, Moodle HQ and contributors) and moodle-docker; canvas-lms
(AGPL-3.0, Instructure, Inc. and contributors). Canvas is a trademark of
Instructure, Inc., and Moodle is a trademark of Moodle Pty Ltd. DotTalk++ is
not affiliated with either. See `CREDITS.md`.
