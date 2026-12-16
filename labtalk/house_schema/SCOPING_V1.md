---
title: LabTalk house schema (a copy of My Community College) -- scoping V1
status: rulings H-a..H-k APPROVED as recommended by the owner 2026-12-13 PT (decision card, 11:50 AM PT)
date: 2026-12-13 (Pacific)
author: member.ai.claude (thread "Adopt MyCommunityCollege as LabTalk house schema")
lane: AIF-200 (claim coordination/aif/AIF-200.claim), lane house_schema under project.labtalk.campus
---

# LabTalk house schema: scoping V1

Owner idea (2026-12-13 PT): take a copy of the My Community College (MCC)
sample schema and adopt it into LabTalk and the BBS as the house
student/teacher schema.

Measured on `development` at aa6d682 (2026-12-13 PT), cloud Linux, read-only.

## 1. Where MCC lives today

| What | Where | Notes |
|---|---|---|
| The one original | `dottalkpp/data/dbf/MyCommunityCollege.zip` | Same bytes (md5 07effa84...) also at `dottalkpp/data/tests/` and `dottalkpp/help/`. dBase III, dated 2025-09-11. 12 tables + README. |
| Schema prose | `mcc/README.txt`, `mcc/community_college_schema.txt`, `dottalkpp/data/dbf/mcc_schema.txt` | Table list, FoxPro-era index list, the 15 relations. |
| Build chain | `dottalkpp/data/scripts/mcc/` (`mcc_build_x32/vfp/x64/x64_lmdb.dts`, `mcc_demo.dts`, README) and `dottalkpp/scripts/mcc/` (`build_mcc_demo_bases.ps1`, `extract_mcc_og.ps1`, `reset_mcc_fixtures.ps1`) | zip -> og -> x32 (CNX) -> vfp -> x64 (CDX + LMDB). README calls it "step 5 of user onboarding". |
| Workspaces | `dottalkpp/data/workspaces/mcc*.dtschema/.erz` (mcc, mcc_x64, mcc_x32, mcc_vfp, mcc_wsl, mcc_sandbox) | 12 areas, 15 relations (`SCHEMAS LOAD mcc`). |
| Regression | about 20 `MCC_*` .dts under `dottalkpp/data/scripts/`, canaries | These expect the data to be **virgin**. The x64 STUDENTS table already shows 205 rows, not 200, so some scripts write to it. |
| Field rules | `dottalkpp/data/schemas/tables/STUDENTS.rules`, `ENROLL.rules`, AIF-184 rules fixture | GPA, GENDER, MAJOR, EMAIL, ENROLL.STATUS A/I/S. |
| LabTalk | `labtalk/registries/labs.yaml`, `lessons.yaml`, `lessons.d/lesson.student.records_fields_tables.yaml` | `datasets: [dataset.students, dataset.teachers]`. Those ids are **not defined anywhere** (no `id: dataset.` row in the tree). |
| GUI | AIF-120 UIDEF fixtures | STUDENTS -> ENROLL grids. |
| Ecology | `labtalk/registries/database_ecology.yaml` rows `dbf.mcc_x64/x32/vfp/original` | |

**No DDL (schema_json_v1) file exists for MCC.** Every other house bundle
that was built recently (Chinook, TPC-E-derived, Moodle MDL*, Canvas CNV*)
has one. MCC is defined only by its DBF headers and prose.

### The data

| Table | Rows | Fields |
|---|---|---|
| STUDENTS | 200 | SID N(8), LNAME C(20), FNAME C(15), DOB D, GENDER C(1), MAJOR C(4), ENROLL_D D, GPA N(4,2), EMAIL C(40) |
| TEACHERS | 20 | TID N(6), LNAME, FNAME, DEPT_ID C(4), EMAIL C(40), HIRE_DATE D, TENURED L |
| COURSES | 100 | CID C(8), TITLE C(50), DEPT_ID, CREDITS N(2) |
| CLASSES | 200 | CLS_ID C(10), TERM C(6), CID, SEC N(2), ROOM C(8), DAYS C(7), TIME C(11), TID N(6), CAP N(3) |
| ENROLL | 686 | ENR_ID N(9), SID, CLS_ID, GRADE C(2), STATUS C(1), ENR_DATE D |
| DEPT 10, MAJORS 12, STUD_MAJ 200, TASSIGN 200, TERMS 3, BUILDING 8, ROOMS 30 | | |

The people are clearly made up: 30 first names x 30 last names, DOB
1985-2007, GENDER M/F/X. **But the e-mail domains are real:** `mcc.edu`
and `student.mcc.edu` belong to a real community college (mcc.edu is a live
college web site). That has to change in the copy (ruling H-d).

Who made the data is not recorded anywhere in the tree (question Q1).

## 2. What LabTalk and the BBS use for people and roles today

| Subsystem | People / roles | Fit with the house schema |
|---|---|---|
| BBS identity (engine, `src/identity`) | SYSUSER (login), SYSMEMBER (KIND Human/AI/Service/External), SYSROLE (seed has `role.teacher` "Lesson author + DB mutate" and `role.student` "Read-mostly learner"), SYSORG (types include Department and **Class**), SYSMEMROLE, SYSGRANT | The roles and the org-unit types already exist. Members are real accounts; the house schema's people are fictional. Those are different things and should stay apart. |
| LabTalk LMS lane | `lms.yaml`, outbox (`src/labtalk/lms`) | Provider-neutral; no people of its own. |
| MOODLE command (AIF-197) | MDL* x64 tables pulled from the sandbox | The sandbox seed (`seed_lti_sandbox.php`) hand-writes course LTI101, `lti_teacher`, `lti_student1/2`. |
| LTI tool (AIF-194, L2 in PR 138) | Launch `sub` + LTI roles; Deep Linking picker reads `labs.yaml` + `lessons.yaml` | No mapping from a launch user to anyone in the house. Instructor-only picker. |
| CANVAS (AIF-198) | CNV* tables | Same shape as Moodle. |
| Campus spine | `campus_services.yaml` | Services only; no people. |
| Cascade ERP | CASCADE_Employees, CASCADE_Departments (manufacturing ERP) | Different business. No students or teachers. |

## 3. Options

**A. Alias.** Point LabTalk at the existing MCC x64 tables. Cheapest. But the
first column LabTalk needs (a link key, a fixed e-mail domain) changes the
regression fixture, and the onboarding chain overwrites the data from the zip.
Two owners on one set of tables.

**B. Fork a DDL-first copy (recommended).** A new bundle, built the way
Chinook and TPC-E-derived are built: schema_json_v1 files are the single
source, `DDL VALIDATE` / `DDL CREATE DBF X64`, `IMPORTSQL` from pipe feeds,
`CDX` + `BUILDLMDB`, then SQLSEL checks for every primary key and foreign key.
The original MCC stays frozen as the regression and onboarding fixture. The
house copy can grow on its own.

**C. Design a new schema from a standard (1EdTech OneRoster).** Cleanest for
interop, but it throws away the dataset every lab, lesson and canary already
knows, and it is a big redesign. This is the "platinum" choice.

**Gold standard, as recommended:** B, with OneRoster as a *mapping*, not a
rename. Each DDL file carries an `x-oneroster` note (STUDENTS and TEACHERS ->
users with role, COURSES -> courses, CLASSES -> classes, TERMS ->
academicSessions, ENROLL + TASSIGN -> enrollments, DEPT -> orgs). Students
keep the familiar MCC names; the mapping keeps the door open to OneRoster
CSV export later.

## 4. Rulings (approved 2026-12-13 PT, all as recommended)

| # | Question | Recommendation | Alternative |
|---|---|---|---|
| H-a | Copy or alias? | Fork a copy (option B). Original MCC frozen, untouched. | Alias (A) |
| H-b | Where does it live? | Source (DDL, feeds, scripts, proofs, README) in `labtalk/house_schema/`; LabTalk owns it, per the layer rule. Built x64 tables are derived and not committed, built into `dottalkpp/data/systems/labtalk_house/` by one script. | Everything under `dottalkpp/data/systems/labtalk_house/` like Chinook |
| H-c | Names | Bundle id `house.mcc`, workspace `labtalk_house`, tables keep MCC names (STUDENTS, TEACHERS, ...). Its own folder keeps them apart from the fixture. | Prefix every table (HSTUDENTS ...) |
| H-d | Data hygiene | Feed comes from the original zip (not the drifted x64 copy). E-mails rewritten to the reserved `.example` domain (`@student.mcc.example`, `@mcc.example`, RFC 2606). README and every DDL say "all people are fictional". A test refuses any non-`.example` e-mail and any feed row not generated by the bundle. Real people never go in the tree. | Keep data as-is |
| H-e | Standards | `x-oneroster` mapping notes in the DDL, no renames. OneRoster export is a later slice. Credit line: OneRoster(R) is a trademark of 1EdTech(R). | No standard mapping |
| H-f | BBS identity | Fictional people never become BBS members. An explicit owner-run script may mirror DEPT -> SYSORG Department and CLASSES -> SYSORG Class (both types exist). Real members (beta testers etc.) link to a house person only through a local, untracked map. | Auto-create a member per person |
| H-g | Moodle / Canvas sandboxes | A later slice generates the sandbox seed (courses, classes, fictional users, enrolments) from the house schema. LTI101 and its users stay for the existing LTI tests. | Keep the hand seed only |
| H-h | LTI | Define `dataset.house.*` ids and retarget `labs.yaml` / `lessons.yaml` `datasets:` to them (today's ids point at nothing). Launch-user -> house-person map lives in LTI state outside the tree. Done **after PR 138 merges**, to avoid conflicts in the same registries. | Leave registries alone |
| H-i | Cascade ERP | No merge. Separate system. | Model the college business office in Cascade |
| H-j | Proof | DDL VALIDATE + CREATE, IMPORTSQL, CDX + BUILDLMDB, SQLSEL key checks, row counts against the feed, copy-fidelity check against the original zip, optional pydottalk check (SKIPPED when not built). Registered as an explicit-run regression spec. | Build script only |
| H-l | Broken keys found in the original (ROOMS, CLASSES, TASSIGN; README "Repair rules") | Repair in the house copy by written, deterministic rules; original untouched. APPROVED 2026-12-13 PT (second decision card). | Copy as-is and document |
| H-k | Lane | AIF-200, lane `house_schema` under `project.labtalk.campus`, PR-only into `development`. | -- |
| H-n | Named test accounts (amends H-f) | Owner 2026-12-16 PT: "integrate 13 teachers and students from it into accounts with the bbs and ai portal for testing". Only the people listed in `accounts/<inst>.psv` become members, by an owner-run generated script (`house_bundle.py accounts`), keys `member.labtalk.<inst>.t<TID>` / `.s<SID>`, bound to their department org; no credentials, invites or e-mail; a generated remove script deletes them. The rest of H-f stands. | Members for the whole roster |
| H-m | Where the mirrored orgs sit, and can they go away? | Campus root `org.labtalk` (apart from `org.house`), one instance `org.labtalk.<inst>` per college or copy, departments and classes under it; `USER ORG RETIRE <key> [TREE]` retires, never deletes. APPROVED 2026-12-13 PT (decision card). | Flat `org.mcc` beside `org.house`; no retire |

## 5. Slices (after rulings)

- **S0** Scoping doc + AIF claim + intake row + projects.yaml lane. Design PR.
- **S1** The bundle: 12 DDL files, feed generator from the zip (with the e-mail rewrite), build .dts, proof .dts, README with credits. Linux proof in the cloud; Grimwood check script for MSVC.
- **S2** Registry wiring: `dataset.house.*` ids, `database_ecology.yaml` rows, labs/lessons retarget (after PR 138).
- **S3** SYSORG mirror script (owner-run), per ruling H-m: engine `USER ORG ADD ... TYPE ... PARENT` and `USER ORG RETIRE`.
- **S4** Moodle sandbox seed generator from the house schema: `house_bundle.py moodle` + `moodle_sandbox.sh house-seed` (Moodle's tool_uploadcourse / tool_uploaduser).
- **S5** LTI launch-user map (built 2026-12-14, `src/labtalk/lti/house.py`); manual and site page (site waits for owner review).

## 6. Questions for the owner (answered 2026-12-13 PT)

- **Q1** Who made the MCC data? Owner: ChatGPT invented it, about July 2025 (zip files dated 2025-09-11).
- **Q2** Keep the college name "My Community College"? Yes (rulings approved as recommended).
