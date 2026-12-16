# LabTalk house schema (My Community College, house copy)

Status: **candidate** (review needed). Lane AIF-200, `project.labtalk.campus`, lane `house_schema`.
Scoping and rulings H-a..H-k (approved 2026-12-13 PT): [SCOPING_V1.md](SCOPING_V1.md).

This is the student and teacher database that LabTalk, the BBS lessons, the LMS sandboxes and the
LTI tool share. It is a **forked copy** of the My Community College (MCC) sample. The original
(`dottalkpp/data/dbf/MyCommunityCollege.zip` and its x32/vfp/x64 builds) stays frozen as the
onboarding and regression fixture. This copy grows on its own.

**All people in this schema are fictional.** No real student or person data goes in this folder.

## Credits

- The **My Community College** dataset was invented by **ChatGPT (OpenAI)** for this project, about
  July 2025 (the files in the zip are dated 2025-09-11), as FoxPro 2.6a / dBase III tables.
- **OneRoster(R)** is a trademark of the 1EdTech(R) Consortium, Inc. (1edtech.org). The schema
  files only carry mapping notes to OneRoster 1.2; nothing here is a OneRoster implementation.
- E-mail addresses use the `.example` top-level domain, which RFC 2606 reserves for examples.

## What is here

| Path | What it is |
|---|---|
| `schemas/<TABLE>.schema.json` | The single source: DotTalk++ DDL (schema_json_v1) for all 12 tables. Fields, CDX index declarations, the 15 relations, the primary key and the OneRoster mapping note in `x-house`. |
| `feed/<TABLE>.psv` | The data, pipe-delimited with a header. Generated from the zip by the repair rules below, then committed. |
| `scripts/house_bundle.py` | `feed`, `build`, `check`, `all`, `sysorg` (stdlib Python only). |
| `tests/test_house_schema.py` | Checks that need no engine: feed vs DDL, widths, keys, relations, fictional e-mails, feed = zip + rules, ASCII. |
| `tests/test_sysorg_mirror.py` | Checks the S3 SYSORG mirror rows: campus root apart from `org.house`, the instance tree, key and name widths, parents before children, instance names. |
| `tests/test_moodle_seed.py` | Checks the S4 Moodle CSVs: counts against the feed, category and course idnumbers = SYSORG keys, enrolments only into known courses, no password column, a second instance stays distinct. |
| `tests/test_dataset_registry.py` | Checks `labtalk/registries/datasets.yaml` (S2): every `dataset.*` id a lab or lesson names is defined, each `dataset.house.<table>` row matches its DDL and feed, the frozen original's sha256 matches the zip. |

The built x64 tables are derived and never committed. They go to
`dottalkpp/data/systems/labtalk_house/` (`dbf/`, `indexes/`, `lmdb/`, plus the generated
`scripts/` and `proofs/`).

## Dogfood

| Step | DotTalk++ facility |
|---|---|
| Table definitions | `DDL VALIDATE <schema> USING src/cli/schema_json_v1.schema.json` |
| Create | `DDL CREATE DBF X64 <T>.dbf FROM <schema> OVERWRITE EMIT SIDECARS` |
| Load | `IMPORTSQL FILE feed/<T>.psv TO <T> DELIM PIPE` |
| Index | `CDX CREATE`, `CDX ADDTAG <field>` per declared index, `BUILDLMDB YES` |
| Load check | SQLSEL: row count per table, duplicate keys per primary key, orphan rows per relation, plus two controls with known non-zero answers (41 checks) |

## Run it

Windows (Grimwood), PowerShell 7:

```powershell
cd D:\code\ccode
$py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
& $py12 .\labtalk\house_schema\tests\test_house_schema.py
& $py12 .\labtalk\house_schema\scripts\house_bundle.py all --engine .\dottalkpp\bin\dottalkpp.exe
```

Linux / WSL:

```bash
python3 labtalk/house_schema/tests/test_house_schema.py
python3 labtalk/house_schema/scripts/house_bundle.py all --engine dottalkpp/bin/dottalkpp
```

`all` runs `feed --verify` (the committed feed must equal the zip plus the rules plus the
additions), `build` and `check`. It prints `FEED VERIFY OK`, `BUILD OK: 12 of 12 tables, 1721 rows` and
`CHECK OK: 41 of 41 pass`. Then, in the shell:

```text
DOTSCRIPT systems/labtalk_house/scripts/open.dts
```

## Repair rules

The original MCC has three broken keys. The copy repairs them by these written rules (owner
choice, 2026-12-13 PT). The original is not changed.

| # | Problem in the original | Rule in the house copy |
|---|---|---|
| 1 | E-mails use `mcc.edu` and `student.mcc.edu`, a real college's domain | Rewritten to `mcc.example` and `student.mcc.example` |
| 2 | `ROOMS.ROOM` is C(8), so "BLDG01-101" was cut to "BLDG01-1": 30 rooms, 6 key values | `ROOM` widened to C(10); rooms numbered within each building in file order from 101 (`BLDG01-101`) |
| 3 | `CLASSES.ROOM` kept only the building | The smallest room in that building whose `CAP` holds the class `CAP` (ties: lowest ROOM); if none holds it, the largest room |
| 4 | `CLASSES.CLS_ID` is C(10), so TERM+CID filled it and the section was lost: 200 sections, 146 key values; 8 rows also repeat TERM+CID+SEC | `CLS_ID` widened to C(13) = TERM + CID + "-" + two-digit SEC (`F25PSYC120-05`). A repeated TERM+CID+SEC takes the next free section number of that course in that term |
| 5 | 320 of 686 `ENROLL` rows name a CLS_ID shared by several sections | Each goes to the section with the fewest enrolments so far, in ENR_ID order (ties: lowest SEC) |
| 6 | `TASSIGN` has one row per section but repeats CLS_ID | Matched to its section by old CLS_ID + TID; a teacher with several sections of a course takes them in SEC order |
| 7 | The copy grows (owner 2026-12-16 PT: "add cs courses to the database") | Rows in `additions/<TABLE>.psv` (feed form, same header) are appended after the repaired rows. An addition is a new row: its key may not already be in the original. Same tests as every other row (widths, keys, relations, `.example` e-mails) |

Not checked yet (later slices): room double-booking at the same time, and enrolment above `CAP`.

### Additions so far (rule 7)

The original had 7 thinly named CSCI courses and no CS faculty. Added 2026-12-16 PT:

| Table | Rows | What |
|---|---|---|
| TERMS | 1 | `W27` (2027-01-04 to 2027-03-19), so the new sections are current for testing |
| TEACHERS | 3 | CS faculty 100020 Priya Nair, 100021 Marcus Bell, 100022 Elena Ortiz (fictional) |
| COURSES | 12 | A CS curriculum: CSCI101 Introduction to Programming through CSCI295 AI Tools for Software Development, including CSCI230 Database Design with xBase |
| CLASSES, TASSIGN | 6 each | One W27 section each of CSCI101, 115, 210, 230, 240, 295 in BLDG03-103, two per new teacher |
| ENROLL | 24 | Ten CSCI majors (SIDs 50000000, 01, 08, 41, 43, 54, 56, 59, 63, 69), two or three W27 sections each |

## What comes next

S2 (done 2026-12-13): `labtalk/registries/datasets.yaml` defines `dataset.house.mcc`, one
`dataset.house.<table>` row per table and the frozen `dataset.mcc.original`; `labs.yaml` and
`lessons.yaml` now name `dataset.house.students` / `dataset.house.teachers`; `database_ecology.yaml`
has a `dbf.labtalk_house` family.

## SYSORG mirror (S3, owner-run)

Ruling H-m (owner 2026-12-13 PT): the BBS identity org tree gets a **LabTalk campus root** kept apart
from `org.house` and the partners, with one **instance** per teaching college or copy under it:

    org.labtalk                                  ORGANIZATION  LabTalk Campus
      org.labtalk.mcc                            ORGANIZATION  My Community College (mcc)
        org.labtalk.mcc.dept.math                DEPARTMENT    Mathematics
          org.labtalk.mcc.class.f25math160-01    CLASS         F25MATH160-01 Calculus I

`python3 labtalk/house_schema/scripts/house_bundle.py sysorg [--instance mcc]` writes two scripts
into the derived `scripts/` folder and runs neither: `sysorg_mirror_<inst>.dts` (218 rows for `mcc`:
campus, instance, 10 departments, 206 classes, each class under its course's department) and
`sysorg_retire_<inst>.dts`. Read them first, then in the REPL as the owner:

    USER LOGIN member.derald
    DOTSCRIPT systems/labtalk_house/scripts/sysorg_mirror_mcc.dts

They write org rows only: no members, no role bindings, no permissions (ruling H-f). A second run
adds nothing ("already present, unchanged"). Rows are never deleted: `USER ORG RETIRE <key> TREE`
marks the instance and everything under it Retired (STATUS + VTHRU), and refuses while any
member, role binding or override still points into it. `org.house` and partner orgs cannot be
retired this way. Proof: `labtalk/proofs/runs/20261213_aif200_house_schema_s3_sysorg_cloud.txt`.

## Moodle sandbox seed (S4)

Ruling H-g: the sandbox gets the house college beside LTI101, which stays as it is for the LTI
tests. Moodle's own bulk tools do the loading; nothing writes Moodle tables directly.

    python3 labtalk/house_schema/scripts/house_bundle.py moodle [--instance mcc]
    bash labtalk/lti/sandbox/moodle_sandbox.sh house-seed [mcc] [--check]

| House | Moodle | Key |
|---|---|---|
| campus, instance, DEPT | course category tree LabTalk Campus > My Community College (mcc) > department | category idnumber = the S3 SYSORG key |
| CLASSES (one row per section) | one course, start and end from TERMS | shortname `MCC-<CLS_ID>`, idnumber = the SYSORG class key |
| STUDENTS, TEACHERS | users (auth manual) | username `mcc_s<SID>` / `mcc_t<TID>`, idnumber `house.mcc.student.<SID>` / `house.mcc.teacher.<TID>` |
| ENROLL, TASSIGN | manual enrolments as student / editingteacher | -- |

`house_bundle.py moodle` writes `categories.csv`, `courses.csv` (tool_uploadcourse format),
`users.csv` (tool_uploaduser format, with `courseN`/`roleN` enrolment columns) and
`expect.json` into the derived `moodle/<inst>/` folder. `house-seed` creates the categories
(tool_uploadcourse resolves categories but never creates them), adds a random password per
user to a temporary copy inside the container (never printed, deleted right after the upload),
runs `uploadcourse --mode=createorupdate` and `uploaduser --uutype=2`, then compares Moodle's
counts with `expect.json`. A second run creates nothing. Another instance (`--instance demo2`)
gets its own categories, `DEMO2-` courses, `demo2_` users and plus-addressed `.example` e-mails
under the same campus root. `status` also prints the house check. Proof:
`labtalk/proofs/runs/20261213_aif200_house_schema_s4_moodle_cloud.txt`.

## Test accounts (ruling H-n, owner-run)

Owner 2026-12-16 PT: "integrate 13 teachers and students from it into accounts with the bbs and ai
portal for testing". This is a named exception to H-f: only the people listed in
`accounts/<inst>.psv` become members, never the whole roster. The 13 for `mcc` are the three new CS
teachers and the ten CS students enrolled in the W27 sections. One identity catalog serves both the
BBS and the engine (`USER ...`), so one member each is the account for both.

    python3 labtalk/house_schema/scripts/house_bundle.py accounts [--instance mcc]

writes, and runs neither:

| Script | What it does |
|---|---|
| `accounts_admit_<inst>.dts` | `USER ADD member.labtalk.<inst>.t<TID> HUMAN role.teacher` / `.s<SID> HUMAN role.student`, then `USER ORG BIND` to the person's department org (a student's is the department of the major) |
| `accounts_remove_<inst>.dts` | `USER DELETE` each of them (members, roles, overrides, grants) |

No password, token, invite or e-mail is created or sent. A member cannot log in until the owner
runs `USER PASSWD <member>` (or `USER TOKEN`) for it. The department orgs come from the S3 mirror, so
run that first. In the REPL, as the owner:

    USER LOGIN member.derald
    DOTSCRIPT systems/labtalk_house/scripts/sysorg_mirror_mcc.dts
    DOTSCRIPT systems/labtalk_house/scripts/accounts_admit_mcc.dts

Tests: `tests/test_accounts.py` (13 people, roles match kind, keys fit SYSMEMBER.MKEY C(64), every
org is in the mirror, everyone teaches or takes an added CS section, no credential commands).

## LTI launch-user map (S5)

Ruling H-h: an LTI launch user is matched to a house person, and the map lives in the LTI tool's
state folder, never in the tree. It maps to the LabTalk house copy only (`dataset.house.mcc`, the
feed in `labtalk/house_schema/feed`), never to the frozen original MCC
(`dataset.mcc.original`, `dottalkpp/data/dbf/MyCommunityCollege.zip` and its `mcc*` workspaces). S4 gave every house user and course a Moodle idnumber that is the
house key, and Moodle sends it in the LTI 1.3 LIS claim (`person_sourcedid`,
`course_section_sourcedid`) and in the roster (`lis_person_sourcedid`). `src/labtalk/lti/house.py`
accepts a value only when it has the house key shape AND the SID, TID or CLS_ID is in the house
feed; anything else is "not a house person" and is not recorded.

| Where | What it shows |
|---|---|
| launch pages | "House person" and "House class" rows |
| Class progress (teachers) | a "House person" column; "-" for non-house members |
| `house_people.json`, `house_classes.json` in the LTI state folder (0600) | `"<iss> <sub>"` -> house key, role, first and last seen, launch count; the same for courses |
| `python src/labtalk/lti/cli.py people [--forget]` | lists the map, or deletes both files |

Names, usernames and e-mails are never requested or stored (ruling L-g); the map holds only opaque
LMS ids and house keys. LTI101 users have no house idnumber and stay unmapped (ruling H-g). Tests:
`labtalk/lti/tests/test_lti_house.py` (offline) and `labtalk/lti/tests/e2e_moodle_house.py`
(needs `house-seed`). Proof: `labtalk/proofs/runs/20261214_aif200_house_schema_s5_lti_cloud.txt`.

Finding: Moodle offers the course roster only in a course that holds an activity bound to the tool
type. A deep-linked item that carried a `url` was saved as a url-matched activity (typeid 0), so a
house course whose only LabTalk items were deep-linked had no Class progress page. The tool now
sends no `url` (the LTI Deep Linking default is the tool's launch URL), and Moodle binds the item
to the tool type.

## What comes next

The manual and site pages (the site page waits for owner review).
