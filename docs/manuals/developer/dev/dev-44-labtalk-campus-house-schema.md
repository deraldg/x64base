# DEV-44 LabTalk: the Campus Layer and the House Schema

```yaml
page_id: DEV-44
title: "LabTalk: the Campus Layer and the House Schema"
status: DRAFT
review: PENDING
anchor: ANCHOR-LABTALK-CAMPUS
last_verified: 2026-12-13
evidence_classes: [SOURCE, MEASURED]
lane: AIF-200
related_lanes: [AIF-194, AIF-197, AIF-198, AIF-199, AIF-176, AIF-179]
future_home: LabTalk manual (owner 2026-12-13: "it will become its own manual later")
```

**Written to lift out.** The owner plans a separate LabTalk manual. This chapter is
self-contained so it can move there whole: it cites the tree by path, and its
references to developer-manual chapters (DEV-28, DEV-31, DEV-38, DEV-40, DEV-43)
are the only links that become cross-manual references when it moves.

What LabTalk is, where it stops and the engine begins, what runs on the campus
today, and the house student/teacher schema that the campus shares. This is the
first LabTalk chapter in the manual. Until now LabTalk lived in design drafts
(`labtalk/*_v0.md`), registries and lane READMEs, and on about twenty website
pages under `/docs/labtalk/`. This chapter gathers what those sources say and
marks which parts are built.

**Written from the tree, not from memory.** Every path below was read on
`development` at `aa6d682` or later on 2026-12-13 (Pacific). Counts were measured
the same day in a cloud Linux container. The house schema build was run there
too (section 5). Nothing in this chapter has been run on Grimwood (MSVC) yet.

## 0. Evidence key

The house tiers, as in DEV-43:

    [P]  planned           -- intended or declared, not built or not wired
    [S]  source-evidenced  -- read in the tree at the cited path, not run
    [R]  runtime-proven    -- measured on the named platform; transcript cited

LabTalk adds its own proof states for teaching material (`idea`,
`source_defined`, `runtime_observed`, `help_documented`, `validated`,
`case_registered`, `student_ready`, `simulated`, `historical_review_needed`),
defined in `labtalk/LABTALK_CAMPUS_ARCHITECTURE_v0.md`, "Proof States". A lab
or lesson carries one of those in its registry row. They say how far a
student-facing claim has been proven, which is a different question from the
tiers above.

## 1. What LabTalk is

The canonical statement is
`dottalkpp/docs/architecture/X64BASE_LABORATORY_CAMPUS_MISSION_VISION_V1.md`
(curated, 2026-07-12). Its mission: *build a configurable Laboratory Campus
where people learn data systems by using, inspecting, and helping to build the
same engine, language, documentation, and proof tools that operate the
campus.* Its thesis:

```text
Everything is data.
Everything can become a lesson.
Everything important should be inspectable.
```

with the qualifier that not everything is implemented or self-hosted yet. [S]

"Laboratory Campus" is the public name. "LabTalk" is the project mark and the
workspace name (`labtalk/README.md`). The campus is a set of buildings, and
DotTalk++ is one of them: the Runtime Systems Lab. The others are listed in
`LABTALK_CAMPUS_ARCHITECTURE_v0.md`, "Campus Buildings": the Campus Map,
Historical Data Systems Lab, Self-Documenting Systems Lab, Dataset Library,
Case Library, GUI Design Lab, AI-Assisted Development Lab and Proof Dashboard.
Most of them are still draft architecture. [S]

## 2. The boundary: LabTalk consumes, the engine is the authority

`labtalk/REPO_BOUNDARIES_LABTALK_CONSUMER_v1.md` is the rule. **LabTalk is a
consumer layer.** It may consume runtime behavior, transcripts, manuals, data
specimens, labs and registries. It must not silently become the authority for
engine behavior, cursor, relation, index or order truth, locking, or table
semantics. [S]

Where things live:

| What | Where |
|---|---|
| Planning, registries, labs, lessons, proofs, campus overlays | `labtalk/` |
| LabTalk runtime code (Python) | `src/labtalk/` (gitignored by `.gitignore` `/src/labtalk/`, so a new file there needs `git add -f`) |
| Engine, GUI, TUI | `src/cli`, `src/xbase`, `src/xindex`, `src/gui`, `src/tv` |

Two owner rulings sharpen the line [S]:

- **2026-12-11, AIF-194:** the MOODLE command stays in the engine, and LTI
  lives above it at the LabTalk level. "DotTalk++ is not about grading": no
  launch, grade or LMS identity code goes into the engine
  (`labtalk/lti/README.md`).
- **AIF-200 ruling H-b:** the house schema's source lives in
  `labtalk/house_schema/`, and its built tables are derived output under the
  engine's data root (section 5).

The four-layer map (x64base, DotTalk++, LabTalk, xAIbase) and its
AI-orthogonality gate are in DEV-31 and DEV-40.

## 3. Registries: the campus is described as data

The campus is registry-first (`LABTALK_CAMPUS_ARCHITECTURE_v0.md`,
"Registry-First Model"). The registries are in `labtalk/registries/`. The ones
this chapter relies on, measured 2026-12-13 [R, cloud Linux, read with PyYAML]:

| Registry | Holds | Measured |
|---|---|---|
| `projects.yaml` | every project and its lanes; LabTalk is `project.labtalk.campus` and `project.labtalk.lms` | `house_schema` is a lane of `project.labtalk.campus` |
| `labs.yaml` | labs | 4 labs: database literacy starter (draft), comments to contracts to HELP (first_runnable), historical data systems trail (draft), ACID contract (design_ready) |
| `lessons.yaml` + `lessons.d/` | lessons | 16 lessons: 7 student, 9 career; 12 draft, 3 idea, 1 proof_linked |
| `campus_services.yaml` | long-running local services | Moodle sandbox `127.0.0.1:8000`, BBS daemon `127.0.0.1:8765`, house Ollama `127.0.0.1:11434`, site dev server `127.0.0.1:3000` |
| `lms.yaml` | LMS interfaces, contracts and tools | provider-neutral outbox, Moodle sandbox, probes, LTI tool, Canvas endpoints |
| `database_ecology.yaml` | the data sets the tree carries | includes `dbf.mcc_x64/x32/vfp/original` and `dbf.labtalk_house` |
| `datasets.yaml` | the datasets a lab, lesson or tool may name | `dataset.house.mcc`, one `dataset.house.<table>` row per table, the frozen `dataset.mcc.original` |

Until 2026-12-13 `labs.yaml` and the lessons named `dataset.students` and
`dataset.teachers`, ids no registry defined. AIF-200 slice S2 added
`datasets.yaml` (planned in the campus architecture draft) and pointed them at
`dataset.house.students` and `dataset.house.teachers`; a test now refuses any
`dataset.*` id a lab or lesson names that the registry does not define [S].

## 4. What runs on the campus today

**The campus spine** (`labtalk/campus/README.md`, AIF-194, PR 69) is the
service list plus one command, `.\campus.ps1 list | status | up <svc> |
stop <svc>`. It dispatches; each service keeps its own start script. Rows must
listen on loopback only and carry no credential values (both enforced by
`labtalk/campus/tests/test_campus_services.py`). [S]

**LMS and LTI**, all local and loopback:

| Piece | Layer | State |
|---|---|---|
| LMS outbox (`labtalk/lms`, `src/labtalk/lms`) | LabTalk | provider-neutral queue; queued JSON is intent, not delivery [S] |
| MOODLE command (`src/cli/cmd_moodle.cpp`, AIF-197) | engine | read-only Moodle Web Services into MDL* x64 tables; Linux-proven against the sandbox (MOODLERO spec) (section 4.1) |
| CANVAS command (`src/cli/cmd_canvas.cpp`, AIF-198) | engine | read-only Canvas REST into CNV* x64 tables; Linux-proven against the fixture server and the sandbox (CANVASRO spec) (section 4.2) |
| M365 command (`src/cli/cmd_m365.cpp`, AIF-199) | engine | Microsoft Graph: profile, calendar, Inbox headers, OneDrive folders, one plain-text SEND; proven live on Grimwood (section 4.3) |
| LTI 1.3 tool (`src/labtalk/lti`, AIF-194) | LabTalk | L1 launch, L2 Deep Linking, L3 grades, L4 class progress, and the S5 house-person map built (section 4.4) |
| Moodle sandbox (`labtalk/lti/sandbox`) | test platform | Moodle 5.3 in WSL Docker, fake course LTI101 and the house college (S4), fake users only [S] |

LTI(R) is a trademark of the 1EdTech(R) Consortium, Inc. (1edtech.org).

### 4.0 Common rules for the network commands

MOODLE, CANVAS and M365 share one shape. This is read from their usage
contracts (`src/cli/cmd_moodle.cpp`, `cmd_canvas.cpp`, `cmd_m365.cpp`, the
`@dottalk.usage v1` blocks), which is also where HELP gets them [S]:

- **Read-only by design.** MOODLE and CANVAS never change anything on the
  site. M365's one write is SEND, one mail from your own account.
- **Local verbs make no network request** and never print a token: USAGE and
  STATUS on all three, plus OUTBOX on MOODLE and CANVAS and ENDPOINTS on
  CANVAS. Those are the only verbs AI members may run.
- **Network verbs need** `DOTTALK_ALLOW_HOST_COMMANDS=1`,
  `DOTTALK_ALLOW_NETWORK=1` and the `host.shell` permission.
- **Tokens stay out of the tree.** On Windows they are DPAPI-encrypted for the
  current user under `%LOCALAPPDATA%\x64base\<command>`; elsewhere a mode-0600
  file. `TOKEN SET` reads with a no-echo prompt, and a token typed on the
  command line is refused.
- **https only**, except plain http to a loopback host (the local sandbox).
- **Tables are snapshots of your own data**, under `DATA/lms/<provider>/<site>/`
  or `DATA/m365/`, never committed or backed up.

[R, Grimwood, MSVC Release, development `1bb0560cf`, 2026-12-13 PT, no network]:
`MOODLE USAGE`, `MOODLE STATUS` and `CANVAS STATUS` answer with no request.

### 4.1 MOODLE (AIF-197)

Read your own Moodle courses, assignments, grades and calendar through Moodle
Web Services and land them as MDL* x64 tables.

    MOODLE SITE <url>
    MOODLE TOKEN SET
    MOODLE PROBE
    MOODLE PULL
    MOODLE COURSES | CONTENTS <courseid> | ASSIGNMENTS [<courseid>] | SUBMISSION <assignid>
    MOODLE GRADES [<courseid>] | CALENDAR [DAYS <n>]
    MOODLE CALL <wsfunction> [<name>=<value> ...] [TO <file>]

- SITE remembers one site; the token and tables are kept per site.
  `X64BASE_MOODLE_SITE` overrides it for one process and writes nothing.
- PULL runs PROBE, COURSES, ASSIGNMENTS, GRADES and CALENDAR. Each read verb
  replaces its MDL* table.
- CALL accepts only function names containing `_get_` or `_search_`, and
  refuses any `*_view_*` name, so it cannot be turned into a write.
- Get the token in Moodle under Preferences > Security keys. If the site has
  web services or the mobile service off, PROBE says so.

**Proof:** spec **MOODLERO** (opt-in; UNMEASURED unless
`DOTTALK_MOODLE_TEST_SITE` names the seeded sandbox). It proves three refusals
that send nothing, runs PROBE and PULL (5 of 5 steps), and reads the claims
back from the tables: MDLSITE as lti_student1, MDLCOURSE has LTI101,
MDLGRADE has 87 [R, Linux cloud, `labtalk/proofs/runs/20261212_moodlero_regression_cloud.txt`].

### 4.2 CANVAS (AIF-198)

The same shape for Canvas LMS, through the Canvas REST API, into CNV* tables.
Every call is a GET.

    CANVAS SITE <url>
    CANVAS TOKEN SET
    CANVAS STATUS | ENDPOINTS | OUTBOX
    CANVAS PROBE | PULL
    CANVAS COURSES | CONTENTS <courseid> | ASSIGNMENTS [<courseid>] | SUBMISSION <courseid> <assignid>
    CANVAS GRADES [<courseid>] | CALENDAR [DAYS <n>]
    CANVAS CALL <path> [<name>=<value> ...] [TO <file>]

- Make the token in Canvas under Account > Settings > New access token. Canvas
  tokens expire (90 days at most), so TOKEN SET also asks for the expiry;
  STATUS warns 7 days before it, and after it the read verbs refuse.
- The token goes only in an Authorization header, never in a URL. A next-page
  link or redirect to any other host is refused, so the token reaches only the
  SITE.
- Lists follow the Link header (100 rows a page, at most 100 pages a call).
  On throttling (429, or 403 "Rate Limit Exceeded") CANVAS waits and retries up
  to 4 times.
- Every call shows in your Canvas page views. canvas-lms is open source
  (AGPL-3.0); hosted Canvas is Instructure's service, and x64base is not
  affiliated with Instructure.

**Proof:** spec **CANVASRO** (opt-in; `DOTTALK_CANVAS_TEST_SITE`). Three
refusals that send nothing, PROBE and PULL (6 of 6 steps), then the tables:
CNVSITE as Casey Student (fake), CNVCOURSE has CNV101 at 87.50, CNVGRADE has
Lab 1 at 87.5. Either the offline fixture server
(`labtalk/canvas/fixtures/canvas_fixture_server.py`) or the seeded canvas-lms
sandbox may be the test site [R, Linux cloud,
`labtalk/proofs/runs/20261213_canvas_c3_canvasro_cloud.txt`]. Only the merged
token slices are taught here; the OAuth2 sign-in slice (C4) is not.

### 4.3 M365 (AIF-199)

Read your Microsoft 365 or personal Microsoft account through Microsoft Graph,
and send a plain-text mail from it. An optional connector.

    M365 AUTH [DEVICE] [FOR <CAL|MAIL|FILES|SEND> ...] [TENANT <common|organizations|consumers|tenant-id>]
    M365 ME
    M365 LIST CAL [DAYS <n>] [INTO [<table>]]
    M365 LIST MAIL [TOP <n>] [INTO [<table>]]
    M365 LIST FILES [INTO [<table>]] [PATH <folder>]
    M365 SEND FROM <body-file> [TO <address>] SUBJECT <text to end of line>
    M365 LOGOUT

- AUTH opens the browser of this machine and waits up to 5 minutes; the answer
  comes back to `http://localhost` only (authorization code with PKCE, AIF-216).
  AUTH DEVICE prints an address and a code instead (valid 15 minutes), for a
  machine without a browser. It was the only way until 2026-12-28; Microsoft
  advises organizations to block it, because a stranger can talk somebody into
  typing a code. Each verb asks only for its own permission: `AUTH FOR CAL` (Calendars.Read), `MAIL` (Mail.Read), `FILES`
  (Files.Read), `SEND` (Mail.Send, the only write permission).
- LIST MAIL shows headers only; bodies are never fetched. LIST CAL shows now
  through DAYS (default 7, 1 to 31) in local time.
- INTO saves the list as an x64 table (M365CAL, M365MAIL, M365FILES or your
  name) under `DATA/m365/`, times in UTC. It replaces only a table M365 wrote.
- SEND has no SMTP fallback: if Graph cannot send, it says so and names SMTP
  SEND. The body file is plain text, at most 128 KB.
- Sign-in runs in `tools/m365/m365_token.py` with Microsoft's MSAL library.
  The cache is DPAPI-encrypted; the access token lives only in memory. A
  school account may need an administrator's approval first.
- ODBC stays the path for Excel, Access and DBeaver; M365 is for the Microsoft
  365 data itself.

**Proof:** there is no M365 spec, because every graded verb needs a real
account. Owner-run live proofs on Grimwood cover S1 (AUTH, ME), S2 (LIST CAL),
S3 (LIST MAIL, LIST FILES) and S4 (SEND) [R, Grimwood,
`labtalk/proofs/runs/20261212_m365_s1_windows.txt` and
`20261213_m365_s2|s3|s4_windows.txt`]. INTO (S5) is proven only against the
fake Graph server on Linux [R, Linux cloud, `20261213_m365_s5_cloud.txt`]; it
has no Windows proof yet. The browser sign-in is proven on Linux with
Microsoft's library against a pretend sign-in server; it has not run against
Microsoft yet. User page: `docs/manuals/user/m365.md`.

### 4.4 The LTI 1.3 tool (AIF-194)

LTI lives above the engine (section 2). It is Python in `src/labtalk/lti/`,
bound to `127.0.0.1`, tested against the local Moodle sandbox. Reader's guide:
`labtalk/lti/README.md`; design and rulings:
`docs/maintenance/X64BASE_LTI13_TOOL_SCOPING_V1.md`.

| Slice | What it does | Proof |
|---|---|---|
| L1 core launch | OIDC login, signed id_token launch, a hello page with course, activity and role; JWKS published; each nonce retired on the server, so a replayed launch is refused | [R, Grimwood, `20261213_103937_lti_l1_grimwood_launch.txt`] |
| L2 Deep Linking | a teacher's "Select content" shows a picker of LabTalk labs and lessons read from `labs.yaml` and `lessons.yaml`; the signed response carries `labtalk_item=<registry id>` | [R, Linux cloud, `20261213_114354_lti_l2_deep_linking_cloud.txt`] |
| L3 grades | "I finished this" queues a 1-of-1 completion score in the LMS outbox and posts it through AGS; idempotent per learner, activity and item | [R, Linux cloud, `20261213_132507_lti_l3_ags_grades_cloud.txt`] |
| L4 class progress | a teacher sees each member's opaque id, role and finished state; the roster is fetched live and never written | [R, Linux cloud, `20261213_142517_lti_l4_nrps_roster_cloud.txt`] |
| S5 house map | a launch from a house user shows "House person" and "House class" (section 5.1) | [R, Linux cloud, `20261214_aif200_house_schema_s5_lti_cloud.txt`] |

The state folder is `%LOCALAPPDATA%\x64base\lti` on Windows (or
`X64BASE_LTI_HOME`), outside the tree; it holds the tool key pair, launches,
scores, the outbox and the house map. Names and e-mails are never requested or
stored (ruling L-g). Not built: dynamic registration (L5), x64 tables in place
of the interim JSON files, and DPAPI protection for the private key (L-h).

**The BBS** is engine-side (DEV-38). LabTalk uses it as the campus message
board, and its identity store (DEV-28) already seeds the campus roles
`role.teacher` ("Lesson author + DB mutate") and `role.student` ("Read-mostly
learner") in `src/identity/identity_bootstrap.cpp`, and org-unit types that
include `Department` and `Class` (`include/identity/identity_entities.hpp`). [S]

## 5. The house schema (AIF-200)

The campus needs one student/teacher database that labs, lessons, the LMS
sandboxes and the LTI tool all use. On 2026-12-13 the owner chose a **forked
copy of My Community College (MCC)**. Scoping and rulings H-a..H-l:
`labtalk/house_schema/SCOPING_V1.md`. Use and repair rules:
`labtalk/house_schema/README.md`.

**Credits.** The My Community College dataset was invented by ChatGPT (OpenAI)
for this project, about July 2025 (the zip's files are dated 2025-09-11).
OneRoster(R) is a trademark of the 1EdTech(R) Consortium, Inc.; the schema
files only carry mapping notes to it. **All people in the schema are
fictional**, and their e-mail addresses use the reserved `.example` domain
(RFC 2606).

**Fork, not alias.** The original `dottalkpp/data/dbf/MyCommunityCollege.zip`
and its x32/vfp/x64 builds stay frozen: they are onboarding step 5 and the
fixture for about twenty MCC regression scripts. The house copy evolves on its
own. [S]

**Dogfooded.** The 12 schema_json_v1 DDL files in
`labtalk/house_schema/schemas/` are the single source: fields, CDX index
declarations, the 15 relations, the primary keys, and OneRoster notes in
`x-house`. `house_bundle.py build` runs `DDL VALIDATE`, `DDL CREATE DBF X64`,
`IMPORTSQL`, `CDX CREATE` / `CDX ADDTAG` and `BUILDLMDB` into
`dottalkpp/data/systems/labtalk_house/` (gitignored). `house_bundle.py check`
runs 41 SQLSEL statements: a row count per table, duplicate keys per primary
key, orphan rows per relation, and two controls with known non-zero answers, so
an instrument that answered 0 to everything could not pass.

Measured 2026-12-13, cloud Linux, engine built from `development` aa6d682
[R, `labtalk/proofs/runs/20261213_aif200_house_schema_s1_cloud.txt`]: engine-free
tests 12/12, `FEED VERIFY OK`, `BUILD OK: 12 of 12 tables, 1669 rows`,
`CHECK OK: 41 of 41 pass`.

**What the copy found in the original.** Three keys in MCC were broken by
truncation, and the copy repairs them by written, deterministic rules (owner
choice, 2026-12-13; the original is not changed) [R, same transcript]:

| Table | In the original | In the house copy |
|---|---|---|
| ROOMS | ROOM is C(8): 30 rooms, 6 distinct keys ("BLDG01-101" cut to "BLDG01-1") | C(10), numbered per building from 101 |
| CLASSES | CLS_ID is C(10): 200 sections, 146 distinct keys (the section number did not fit) | C(13) = TERM + CID + "-" + SEC |
| ENROLL | 320 of 686 rows name a CLS_ID shared by several sections | each row goes to one section, by a stated rule |
| TASSIGN | one row per section, CLS_ID repeated | matched to its section |

That is a co-development example in the house sense: building the
documentation-grade copy (declaring keys in DDL and checking them with SQLSEL)
found defects that the MCC regression scripts over the original had never
looked for.

**Figure.** `DIAG-HOUSESCHEMA-057` (`labtalk/diagrams/labtalk_house_bbs_schema_v1.mmd`)
shows the house schema, the BBS identity, board and conch tables, and the
MOODLE tables. Solid edges are built; dashed edges are planned. For the BBS and
MOODLE tables the edges are the keys the code joins on (`src/identity`,
`src/bbs`, the MDL* DDL); only the house schema's 15 edges are declared as DDL
relations.

**How it connects, and what is not built yet** [P, AIF-200 slices]:

| Link | Slice |
|---|---|
| `dataset.house.*` registry ids; labs and lessons retargeted (done 2026-12-13) | S2 |
| DEPT and CLASSES mirrored into SYSORG as Department and Class org units under the campus root `org.labtalk` and the instance `org.labtalk.mcc`, by an owner-run script; `USER ORG RETIRE ... TREE` retires an instance (built 2026-12-13, owner run pending) | S3 |
| The Moodle sandbox seed (one course per section, fictional users, enrolments) generated from the house schema and loaded by Moodle's own upload tools (`moodle_sandbox.sh house-seed`, built 2026-12-13); LTI101 kept for the existing LTI tests | S4 |
| A launch user mapped to a house person by the house key Moodle sends as the LIS person and course sourcedid; the map (`house_people.json`, `house_classes.json`) lives in LTI state outside the tree, `cli.py people [--forget]` lists or deletes it (built 2026-12-14) | S5 |

**Where S3 to S5 stand** (2026-12-13 PT):

| Slice | PR | State | Proof |
|---|---|---|---|
| S3 SYSORG mirror | 147 | built. `house_bundle.py sysorg [--instance mcc]` writes `sysorg_mirror_mcc.dts` (212 rows: campus, instance, 10 departments, 200 classes) and `sysorg_retire_mcc.dts` and runs neither. The owner runs the mirror as `member.derald`; that run is pending. Org rows only: no members, role bindings or permissions (H-f). | [R, Linux cloud, `labtalk/proofs/runs/20261213_aif200_house_schema_s3_sysorg_cloud.txt`] |
| S4 Moodle house-seed | 158 | built. `house_bundle.py moodle` writes Moodle's own upload CSVs; `moodle_sandbox.sh house-seed [mcc] [--check]` loads them with tool_uploadcourse and tool_uploaduser and compares counts with `expect.json`. A second run creates nothing. | [R, Linux cloud, `20261213_aif200_house_schema_s4_moodle_cloud.txt`] |
| S5 LTI house map | 184 | built and merged. `src/labtalk/lti/house.py` accepts a value only when it has the house key shape and the SID, TID or CLS_ID is in the house feed. | [R, Linux cloud, `20261214_aif200_house_schema_s5_lti_cloud.txt`] |

Two rules hold across all slices (rulings H-d, H-f): fictional people never
become BBS members automatically, and a real member (a beta tester, say) links
to a house person only through a local, untracked map. Real student or person
data never enters the tree.

### 5.1 Two college workspaces, distinct but linked

The tree now carries **two** My Community College data sets. They are kept
apart on purpose and linked on purpose (owner, 2026-12-13: "we have two college
workplaces now, the house test version and the incorporated labtalk version
embedded as our working teachers/students workspace schema", and "they remain
linked"). Both are rows in `labtalk/registries/datasets.yaml` [S]:

| | `dataset.mcc.original` | `dataset.house.mcc` |
|---|---|---|
| Title | My Community College, original sample (frozen fixture) | My Community College, LabTalk house copy |
| What it is | the engine's test fixture: onboarding step 5 and about twenty MCC regression scripts | the working teachers/students schema that labs, lessons, the Moodle sandbox and the LTI tool use |
| Source | `dottalkpp/data/dbf/MyCommunityCollege.zip` (sha256 recorded in the registry) and its x32/vfp/x64 builds | `labtalk/house_schema/schemas` (12 DDL files) and `labtalk/house_schema/feed` (12 .psv files) |
| Mutability | frozen: never edited | rebuild only: change the DDL or the generator, then rebuild |
| Keys | known broken (ROOMS, CLASSES, TASSIGN) and left so | repaired by six written rules (section 5) |
| Who may name it | regression and onboarding | labs and lessons (`dataset.house.*`); the LTI map refuses anything else |

**The word "house" names the copy only.** "The house schema", "a house
person" and "the house feed" always mean `dataset.house.mcc`. The original is
"the original MCC" or "the frozen fixture", never "house".

**The link is one-way.** The house feed is derived from the original zip by the
repair rules and then committed. `house_bundle.py feed --verify` (the registry's
`integrity` command, and the first step of `house_bundle.py all`) rebuilds the
feed from the zip plus the rules and requires it to equal the committed feed
byte for byte. So the original can always reproduce the copy, the copy never
writes back, and any change to the original would fail the check until the
rules or the feed were updated on purpose [S, `labtalk/house_schema/README.md`].

**What the two share, and where they differ:**

- **The same people, by number.** The repair rules touch e-mail domains, ROOM,
  CLS_ID and the ENROLL/TASSIGN section assignment, never SID or TID. A
  student or teacher has the same SID or TID in both, so a finding in one can
  be traced to the other.
- **CLS_ID is widened.** The original's C(10) CLS_ID lost the section number
  (200 sections, 146 distinct keys). The copy's CLS_ID is C(13) = TERM + CID +
  "-" + SEC, for example `F25PSYC120-05`. That widened key is what the SYSORG
  class units (S3), the Moodle course idnumbers (S4) and the LTI house map (S5)
  carry, so those three only ever point at the house copy.
- **E-mail.** The original uses a real college's domain; the copy rewrites it
  to the reserved `.example` domain (RFC 2606).

**Credit.** My Community College was invented by ChatGPT (OpenAI) for this
project, about July 2025 (registry `credit:` field on both rows).

## 6. Labs, lessons and cases

Labs and lessons are registry rows (section 3) with teaching documents under
`labtalk/labs/` and `labtalk/lessons/`. Engineering and historical cases are in
`docs/cases/` (27 files on 2026-12-13); the anchor map reserves
`ANCHOR-LABTALK-CASES` for a LabTalk Case Catalog chapter that has not been
written [P]. The LTI Deep Linking picker (PR 138) offers the labs and the
student-lane lessons to a Moodle teacher as LabTalk content. It reports three
registry entries with no teaching document on disk:
`lesson.student.cursor_versus_set`, `lesson.student.properties_of_valid_data`
and `lab.history.data_systems_trail` [S, PR 138 description].

### 6.1 Concept pages

A concept page explains one idea and points at something that runs. The website has
three, in the sandbox until cutover: Decisions (`/docs/labtalk/concepts/decisions`),
Loops (`/docs/labtalk/concepts/loops`) and
Data flow diagrams (`/docs/labtalk/concepts/data-flow-diagrams`). Each has the same
parts: what it is, run it, make your own, what backs the page. Their examples are in
`HELP /ED` (`EX_DECISIONS`, `EX_CASE`, `EX_LOOPS`, `EX_STACKS`), and `test_cs101_examples_cli.py`
compares each example with its page. `labtalk/CS101_TOPIC_MAP_v0.md` lists the topics
that could be next [S].

## 7. Where to read next

| For | Read |
|---|---|
| Mission and vision | `dottalkpp/docs/architecture/X64BASE_LABORATORY_CAMPUS_MISSION_VISION_V1.md` |
| Campus design (draft) | `labtalk/LABTALK_CAMPUS_ARCHITECTURE_v0.md`, `LABTALK_EDUCATION_MAP_v0.md`, `LABTALK_PORTAL_CONCEPT_v0.md`, `LABTALK_SDLC_FRAMEWORK_v0.md` |
| The boundary | `labtalk/REPO_BOUNDARIES_LABTALK_CONSUMER_v1.md` |
| Services | `labtalk/campus/README.md` |
| LMS, MOODLE, Canvas, LTI | `labtalk/lms/README.md`, `docs/maintenance/MOODLE_COMMAND_SCOPING_V1.md`, `docs/maintenance/CANVAS_COMMAND_SCOPING_V1.md`, `labtalk/lti/README.md` |
| House schema | `labtalk/house_schema/README.md`, `labtalk/house_schema/SCOPING_V1.md` |
| BBS and identity | DEV-38, DEV-28 |
| AI Portal (the machine-facing LabTalk sublane) | DEV-31 |

## 8. Known gaps

- The v0 campus drafts are July 2026 design text. This chapter cites them for
  intent, not for current state; where a draft and a registry disagree, the
  registry and the code win.
- No LabTalk page of the website was read for this chapter (the site tree was
  not reachable from the cloud). The website section matrix lists about twenty
  `/docs/labtalk/` pages; aligning them with this chapter is a site-review item.
- Nothing here has been run on Grimwood (MSVC) yet.
