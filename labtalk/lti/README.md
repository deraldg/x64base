# x64base LabTalk LTI 1.3 tool (AIF-194)

Status: **candidate**, slices L1 (core launch), L2 (Deep Linking), L3 (grades) and L4 (class progress). Local only, bound to `127.0.0.1`.

Design and rulings: `docs/maintenance/X64BASE_LTI13_TOOL_SCOPING_V1.md`.
Code: `src/labtalk/lti/` (Python, LabTalk layer). Test platform: the local
Moodle sandbox in `labtalk/lti/sandbox/`.

Layer rule (owner, 2026-12-11): the MOODLE command stays in the engine and LTI
lives above it at the LabTalk level. DotTalk++ is not about grading, so no
launch, grade or LMS identity code goes into the engine.

## What L1 does

- OIDC third-party login (`/lti/login`), then the signed id_token launch
  (`/lti/launch`). The page says hello with the course, activity and role.
- Publishes the tool's public key at `/lti/jwks`.
- Checks the platform signature, issuer, client id, deployment id, state and
  nonce (PyLTI1p3). Each nonce is also retired on the server, so a replayed
  launch is refused (finding F5: PyLTI1p3 keeps nonces in the client-side
  Flask session and never retires them).
- Records each launch with opaque ids only: issuer, deployment, `sub`, roles,
  course and link ids and titles. No names, no email (ruling L-g).

## What L2 adds (Deep Linking)

- A teacher adding an activity in the LMS clicks "Select content". The LMS
  sends an `LtiDeepLinkingRequest` to `/lti/launch`; the tool shows a picker
  of LabTalk labs and student lessons, read straight from
  `labtalk/registries/labs.yaml` and `lessons.yaml` (no separate catalog), and
  `src/labtalk/lti/catalog.py` maps them.
- The choice goes to `/lti/deeplink`, which signs an `LtiDeepLinkingResponse`
  with the tool key and auto-posts it back to the LMS. The content item is an
  LTI resource link carrying one custom parameter, `labtalk_item=<registry id>`.
- When anyone opens that activity, the launch carries the custom claim and the
  tool shows the item's page (title, summary from its teaching document,
  status, document path) instead of the hello page.
- Only instructor roles get the picker. The picker page carries an opaque
  one-time token; the return URL and the platform's data stay on the server
  (`picks/`, 10 minutes, single use).
- `register-moodle` turns on content selection for the tool type. Re-run it
  once after updating from L1.

## What L3 adds (grades through the outbox)

- A deep-linked item now asks the LMS for a grade column worth 1 point
  (`lineItem` in the content item). `register-moodle` turns on Moodle's grade
  service for the tool type at the smallest level that can post scores
  ("grade sync only": lineitem.readonly, result.readonly, score). Re-run it
  once after updating from L2. Activities added before L3 stay ungraded.
- A learner opening a graded item sees one button, "I finished this". It
  records a completion score of 1 of 1. LabTalk has no auto-graded labs
  yet, so completion is the only honest score for now.
- Ruling L-d: the button only queues the score in the LMS outbox
  (`src/labtalk/lms/pipe.py`, under `<state>/outbox`), then runs one delivery
  pass. `src/labtalk/lti/ags.py` (`LtiAgsTransport`) gets an access token for
  the score scope and posts to the line item's `/scores`. An accepted score
  moves to `outbox/sent/` with its receipt; a network error or HTTP 5xx/429
  stays queued (retry count in `outbox/.attempts/`); an HTTP 4xx refusal, or
  the fifth failure, moves to `outbox/failed/` with the reason.
- Retry later with `python src/labtalk/lti/cli.py deliver`; `status` shows
  pending/sent/failed counts.
- Idempotency: one score per learner, activity and item (a hash of the
  three is the message's correlation id), and its timestamp is fixed when it
  is queued, so a retry sends exactly the same score. The button's ticket is
  single use (`picks/`, 4 hours, kind `complete`).
- Every score event goes to `scores.jsonl` (audit). Access tokens are only in
  memory and never written; HTTP calls time out after 15 s
  (`X64BASE_LTI_HTTP_TIMEOUT`).

## What L4 adds (class progress over the roster)

- A teacher (or the Moodle site admin) opening a graded item sees
  "Class progress". It shows every course member's opaque LMS id, role and
  whether they finished the item (in gradebook, queued, refused, not yet).
- Ruling L-g: the roster is requested only for this page (owner approval
  2026-12-13). `register-moodle` turns on Moodle's membership service for the
  tool type; re-run it once after updating from L3. Names and email stay off
  in Moodle, and `src/labtalk/lti/nrps.py` keeps only id, roles and status
  even if a platform sends more. The roster is fetched live for each view and
  never written; the audit line holds counts only.
- The button carries a one-time ticket (kind `roster`); a learner's ticket
  cannot open the page. The token asks for the membership read scope only.
- Developer access: open the activity as the Moodle site admin (the admin's
  launch carries Administrator + Instructor), or run
  `python src/labtalk/lti/cli.py progress [--item <registry id>]` on the
  machine that runs the tool. It reuses the newest teacher/admin launch of
  that item and prints the same table. No developer web route.
- Your own teacher account in the sandbox: `moodle_sandbox.sh seed` creates
  `lti_owner` ("Owner Teacher", teacher in LTI101) with a random password in
  `~/.x64base/moodle-sandbox/owner.pass` (in WSL; never in the tree). Sign in
  at `http://localhost:8000` with it to test as a real teacher. A real school
  adds you as a teacher in its own LMS instead.

## House people (AIF-200 S5)

- A launch from a house college user (seeded by `moodle_sandbox.sh
  house-seed`) shows "House person" and "House class": the house key that
  Moodle sends as the LIS person and course sourcedid (the user and course
  idnumber). `src/labtalk/lti/house.py` accepts it only when it matches the
  house feed (`dataset.house.mcc`, `labtalk/house_schema/feed`); the frozen
  original MCC (`dataset.mcc.original`) is never used. Class progress gains a "House person" column.
- The map (`house_people.json`, `house_classes.json`, 0600) holds the LMS
  issuer + opaque id -> house key, role, first/last seen and a count. No
  names, usernames or e-mails. `python src/labtalk/lti/cli.py people` lists
  it, `people --forget` deletes it.
- Deep-linked items now carry no `url`, so Moodle binds them to the tool type;
  a course whose only LabTalk items were deep-linked otherwise got no roster.

Not yet:
dynamic registration (L5), x64 tables in place of the interim JSON files, and
DPAPI protection for the private key (ruling L-h).

## State folder

`%LOCALAPPDATA%\x64base\lti` on Windows, `~/.x64base/lti` elsewhere, or
`X64BASE_LTI_HOME`. It holds the tool key pair (private key 0600), the Flask
session secret, `platforms.json`, `launches.jsonl`, `scores.jsonl`, `nonces/`, `picks/` and
`outbox/` (grades: learner data), and the house map `house_people.json` /
`house_classes.json` (AIF-200 S5). Nothing in
it goes into git.

## Use

Python 3.12 or later. Install the pinned packages first (one time):

```powershell
cd D:\code\ccode
.\.venv312\Scripts\python.exe -m pip install -r .\src\labtalk\lti\requirements.txt
```

Then, with the Moodle sandbox up and seeded (keep one WSL shell open so WSL
does not idle-stop Docker):

```powershell
cd D:\code\ccode
.\.venv312\Scripts\python.exe .\src\labtalk\lti\cli.py keys
.\.venv312\Scripts\python.exe .\src\labtalk\lti\cli.py register-moodle
.\.venv312\Scripts\python.exe .\src\labtalk\lti\cli.py serve
```

Open `http://localhost:8000`, sign in as `lti_student1` (or log in as admin
and use "Log in as"), open course LTI101 and the activity
"LabTalk hello (LTI L1)". A new window shows the hello page.
`cli.py status` lists the platform and the launch count.

Deep Linking (L2), as a teacher (admin, or "Log in as" lti_teacher): in course
LTI101 turn editing on, Add an activity > "x64base LabTalk (LTI 1.3)" (or
External tool and pick that tool), click "Select content", choose an item,
"Add to course", then Save. Opening the new activity shows the item page.

Grades (L3): sign in as `lti_student1` and open that new activity; press
"I finished this". The page says the completion was sent, and the teacher's
gradebook for LTI101 shows 1.00 for that activity. If Moodle was not
reachable the page says the score is queued; run `cli.py deliver` later.

## Tests

```bash
python labtalk/lti/tests/test_lti_state.py -v      # offline, no Moodle
python labtalk/lti/tests/test_lti_deep_link.py -v  # offline, no Moodle (L2)
python labtalk/lti/tests/e2e_moodle_launch.py      # needs the sandbox up and seeded
python labtalk/lti/tests/e2e_moodle_deep_link.py   # needs the sandbox up and seeded (L2)
python labtalk/lti/tests/test_lti_ags.py -v        # offline, no Moodle (L3)
python labtalk/lms/tests/test_lms_pipe.py -v       # offline: outbox delivery, receipts, retry (L3)
python labtalk/lti/tests/e2e_moodle_grades.py      # needs the sandbox up and seeded, and docker (L3)
python labtalk/lti/tests/test_lti_nrps.py -v       # offline, no Moodle (L4)
python labtalk/lti/tests/e2e_moodle_roster.py      # needs the sandbox up and seeded (L4)
python labtalk/lti/tests/test_lti_house.py -v      # offline, no Moodle (AIF-200 S5)
python labtalk/lti/tests/e2e_moodle_house.py       # needs house-seed too (AIF-200 S5)
```

Run the unit test by file path, not with `python -m unittest labtalk/...`:
the repo-root `labtalk/` folder would shadow `src/labtalk`. The end-to-end
test runs the tool on 127.0.0.1:5001 with a temporary state folder and checks
student launch, teacher launch, replay refused, tampered signature refused,
privacy-safe records and the JWKS key. Proof:
`labtalk/proofs/runs/20261213_092346_lti_l1_core_launch_cloud.txt`. The
Deep Linking test follows the teacher's "Select content" flow, has Moodle
verify the signed response (and refuse a tampered one), saves the activity
from Moodle's returned configuration (`moodle_sandbox.sh lti-add-activity`,
the form's Save step), and opens it as a student. Proof:
`labtalk/proofs/runs/20261213_114354_lti_l2_deep_linking_cloud.txt`. The
grades test deep-links a graded item, presses the button as a student, reads
Moodle's own gradebook back (`moodle_sandbox.sh lti-grades <cmid>`), checks
the ticket is single use and nothing is sent twice, then pauses the Moodle
container to show a score stays queued and is delivered by `cli.py deliver`
once Moodle is back. Proof:
`labtalk/proofs/runs/20261213_132507_lti_l3_ags_grades_cloud.txt`. The
roster test has a student finish an item, then opens Class progress as the
teacher, the site admin and through `cli.py progress`, and checks no names
appear and the roster is stored nowhere. Proof:
`labtalk/proofs/runs/20261213_142517_lti_l4_nrps_roster_cloud.txt`. The
house test deep-links an item into house course MCC-W26HIST150-03, launches
as a house student and teacher and as LTI101's lti_student1, checks Class
progress, `cli.py people`, that no name or e-mail reaches state or pages, and
`people --forget`. Proof:
`labtalk/proofs/runs/20261214_aif200_house_schema_s5_lti_cloud.txt`.

## Credits

PyLTI1p3 (MIT, Dmitry Viskov and contributors), Flask (BSD-3-Clause, Pallets),
PyJWT (MIT), jwcrypto (LGPL-3.0, Latchset), cryptography (Apache-2.0/BSD),
requests (Apache-2.0). Moodle and moodle-docker by Moodle HQ (GPL-3.0).

LTI(R) is a trademark of the 1EdTech(R) Consortium, Inc. (1edtech.org).
x64base is not 1EdTech certified.
