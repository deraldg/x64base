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
related_lanes: [AIF-194, AIF-197, AIF-198, AIF-176, AIF-179]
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
| MOODLE command (`src/cli/cmd_moodle.cpp`, AIF-197) | engine | read-only Moodle Web Services into MDL* x64 tables; Linux-proven against the sandbox (MOODLERO spec) [S] |
| CANVAS command (`src/cli/cmd_canvas.cpp`, AIF-198) | engine | local verbs and fixture server built; read verbs are slice C2 [S] |
| LTI 1.3 tool (`src/labtalk/lti`, AIF-194) | LabTalk | L1 launch built; L2 Deep Linking (a teacher picks a LabTalk lab or lesson in Moodle) is PR 138, open on 2026-12-13 [S] |
| Moodle sandbox (`labtalk/lti/sandbox`) | test platform | Moodle 5.3 in WSL Docker, fake course LTI101, fake users only [S] |

LTI(R) is a trademark of the 1EdTech(R) Consortium, Inc. (1edtech.org).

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

Two rules hold across all slices (rulings H-d, H-f): fictional people never
become BBS members automatically, and a real member (a beta tester, say) links
to a house person only through a local, untracked map. Real student or person
data never enters the tree.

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
