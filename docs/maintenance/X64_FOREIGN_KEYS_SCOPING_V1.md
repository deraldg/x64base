# Foreign keys checked on every write -- plan for evaluation V1

Status: **approved 2026-12-23 PT** (section 7). FK0 and FK2 built, FK1 in part (section 8). Sections 0 to 4 are
the plan as approved and say what was true then. Owner `member.derald`;
author Claude (project thread "Find what x64base lacks versus popular databases"),
2026-12-23 PT. Read from `development` 6cc34d1; the engine was not run.
Lane: AIF-184 (its section 6 names foreign keys as out of scope). Ticket: asked for in this
pull request's dev-queue block. Builds on `X64_COMPOSITE_KEYS_SCOPING_V1.md` (DQ-0149,
rulings K-a..K-k approved 2026-12-22 PT). Sister plan: `X64_REQUIRED_DEFAULT_SCOPING_V1.md`.

## 0. In plain words

A foreign key says "the customer number on this order must be a real customer". x64base can
write that sentence down and show it to a client. It never checks it. An order can name a
customer who does not exist, and a customer can be deleted while orders still point to them.

**The approach.** Keep the declaration format we have. A relation marked `HARD` is checked
from both sides:

- **child side**: a new or changed order must name a live customer;
- **parent side**: deleting a customer, or changing a referenced key, looks for orders first,
  then refuses (the default), deletes them too, or clears their reference, as declared.

**Key assumptions.**

- Every existing relation is `SOFT` and stays unchecked. Nothing changes until a relation is
  turned `HARD`, one at a time.
- The check runs in the same place as the key check (keys plan K-f), after it.
- x64 tables only, and both tables in the same database.
- `SET RELATION` and REL stay navigation. They never become constraints by themselves.
- The write funnel is engine core: each building phase needs Derald's OK.

## 1. What already exists (prior art)

| Where | What it does today | What it means for this plan |
|---|---|---|
| Schema JSON `relations[]` (`src/cli/schema_json_v1.schema.json`) | `on[]` column pairs, `enforce` SOFT or HARD, `nullable_fk` ALLOW or DISALLOW, `cascade.delete` NONE, RESTRICT or CASCADE | **the declaration is already designed**, HARD included. No code acts on it |
| `src/cli/ddl_sidecar_relations.cpp` | reads relations from `<T>.ddl.json` for DESCRIBE DATABASE and the server | shared reader; keep it as the reporting path for SOFT |
| `x64base_sqld` META kind 7 | reports relations in the JDBC getImportedKeys shape | clients already see them |
| ODBC `SQLForeignKeys`, `bindings/odbc/src/driver.cpp` | always an empty answer | fill it (FK1) |
| `src/cli/ddl_schema_sqlite.cpp` | turns SQLite foreign keys into relations, always SOFT. NO ACTION, SET NULL and SET DEFAULT all become `NONE`, with the original word kept in x-opts | the word matters once HARD exists: see FK-c |
| Keys plan, sections 4 and 8 | key = name, kind, ordered fields; PRIMARY in the header, UNIQUE in SYSKEY/SYSKEYFLD; `check_keys()` at each commit point; 23000 | a foreign key names a parent key and lists child fields in its order |
| PRIMARY is never edited (AIF-156, K-c) | the engine refuses every write to it | ON UPDATE can only matter for a parent UNIQUE key |
| `commit_prepare_area` and `commit_group`, `src/cli/table_commit_core.cpp` | locks held, whole area can be refused before the journal marker; a group commits several tables as one | the place for the check, and what makes a cascade all-or-nothing |
| `try_lock_table_commit_fence` (`include/xbase_locks.hpp`, record locks lane) | a short table lock taken for the commit itself | closes the race in section 3 |
| `RULE` catalog and MINIDB members (AIF-184, R-b, R-n, R-o) | rules live per database and travel sealed inside a minidb | store enforced foreign keys the same way |
| REL hop seek, SQLSEL key probes | look a value up in a tag of another table | reuse for the probe; do not write a third one |

Outside practice:

- **PostgreSQL**: the referenced columns must be a primary or unique key. If any child column
  is NULL no parent is needed (MATCH SIMPLE, the default). NO ACTION is the default action.
  The check runs after each statement unless declared deferrable. A constraint can be
  `NOT ENFORCED`, which is our SOFT.
- **SQLite**: same rules; checking is **off** unless a connection turns it on, for old
  programs' sake. An index on the child fields is not required but "almost always
  beneficial", because without one each parent delete scans the child table.
- **Visual FoxPro**: its Referential Integrity Builder generated triggers and stored
  procedures. The rule lived in code, so a client could not ask what it was. We should
  store a declaration instead.

## 2. What was measured (2026-12-23 PT, files read in Python)

| Database | Relations | Child fields | Refer to the parent's primary key | Child rows | Blank references | Orphans |
|---|---|---|---|---|---|---|
| Cascade ERP | 58 | one each | 58 of 58 | 602 | 19 | **0** |
| Chinook | 11 | one each | 11 of 11 | 33,245 | 1 | **0** |
| Northwind | 13 | one each | not checked | 7,114 | 1 | **0** |

"Child rows" counts a row once for each relation it is in. The primary-key column was read
from the SQLite originals. TPC-E's schemas declare 49 relations, one with two fields.

What follows from that:

- Turning these relations HARD would refuse no row that is there today.
- Real multi-field foreign keys are rare here, so the first building phase can be
  single-field without giving up anything the samples need.
- Blank must mean "no reference": the 19 blanks in Cascade are its NULLs, stored as blanks.
- Only 6 of Cascade's 58 child fields lead an index declared in its sidecars, and 0 of
  Chinook's 11. Tags built another way were not looked at. FK0 measures the real cost of a
  parent delete before any index is made automatically.
- Four relations point to their own table (2 Cascade, 1 Chinook, 1 Northwind), so a cascade
  must cope with a chain and with a loop.

## 3. Design

**Storage.** `SYSFKEY` (name, child table, parent table, parent key name, on delete, on
update, active) and `SYSFKEYFLD` (one row per field, KEY_SEQ), in the database's `schemas/`
folder beside `SYSKEY` and `SYSRULEBIND`. History works as for rules: a change adds a row and
retires the old one. A minidb carries both tables. `DDL CREATE` writes them for `HARD`
relations; SOFT ones stay in the sidecar only.

**Child check.** After defaults, numbers, calculated fields, REQUIRED and keys:

1. If any child field is blank or NULL, stop: no reference, nothing to check. Whether blank is
   allowed at all is REQUIRED's job, not this one's.
2. Look the values up in the parent key's index. A deleted parent row counts as missing.
3. Rows staged in the same transaction count, so a customer and their first order can commit
   together.
4. Missing: refuse with SQLSTATE 23000, naming the foreign key, the values and the parent.

**Parent check.** Runs on DELETE, on a change to a referenced UNIQUE key, and on ZAP. ERASE and
`DDL CREATE ... OVERWRITE` of a parent table are refused while live children exist. PACK
needs no check, because its rows were already deleted. RECALL of a child row is a child check.

| Declared action | Effect |
|---|---|
| NONE (from SQL's NO ACTION), or RESTRICT | refuse, and say how many child rows and in which table |
| CASCADE | delete the children in the same group commit, following their own foreign keys |
| SET NULL (new word) | clear the child fields; refused at declaration if one of them is REQUIRED |

**When.** At the end of each SQL statement, as PostgreSQL and SQLite do by default, so the
error names the statement that caused it. Then once more at COMMIT with the locks held, since
another session may have moved in between. Native writes under TABLE ON are checked at COMMIT.

**The race.** Session A adds an order for customer 7 while session B deletes customer 7. Each
looks before the other writes, and both pass. So a commit that touches a HARD relation takes
the short commit fence on the other table too, for the check and the apply only. Tables are
always fenced in sorted path order, so two commits cannot wait for each other in a circle.
This costs concurrency on busy parent tables; FK0 sets up the measurement and FK2 reports it.

**A table that is not open.** The check needs the other table even when the session has not
opened it. The engine opens it itself, by its path in the same database, and leaves the
user's work areas alone. If it cannot be opened, the write is refused: "could not check"
must never pass as "is fine".

**Turning it on.** `RELATION`-style words are taken by navigation, so the verb is proposed as
`FKEY LIST | ADD | ENFORCE | RELAX | DROP | VALIDATE`. `ENFORCE` first counts the orphans; with
any it refuses and lists them. `VALIDATE` lists orphans and changes nothing.

**Bulk writes.** IMPORT, IMPORTSQL, SEED, COPY and SORT check the whole set before writing and
refuse all of it, as they do for numbers. For many rows the parent keys are read once in
blocks instead of probed one by one; the row count where that wins is measured, not guessed.

**Multi-field keys in native REPLACE.** Changing two fields of a reference one at a time passes
through a combination that may not exist. Use one REPLACE naming both fields, or TABLE ON.

## 4. Phases

| Phase | What | Touches | OK needed |
|---|---|---|---|
| FK0 | Spec first: FOREIGN_KEYS with red arms for each case in section 3, including two sessions; baseline timings for a parent delete with and without a child index | specs only | plan go |
| FK1 | Declare and report: SYSFKEY/SYSFKEYFLD, `FKEY` verb without ENFORCE, orphan report, DESCRIBE, ODBC `SQLForeignKeys`, server META from the same reader; converter keeps NO ACTION and SET NULL | catalog, `cmd_ddl`, driver, `src/sqld` | plan go |
| FK2 | Enforce, refusing only: child check, parent check, the fence, bulk verbs | commit core, delete paths, SQLSEL (**core**) | core |
| FK3 | Actions: CASCADE and SET NULL, with chains and loops | commit core (**core**) | core |
| FK4 | Data and docs: Cascade, Chinook and Northwind turned HARD; manual, site page (dev review first), credits | data, docs | data go |

Rough size: FK0 S, FK1 M, FK2 L, FK3 M, FK4 S.

**What waits for the keys work.** FK0 waits for nothing. FK1 follows K1, because it names keys
the way K1 stores them. FK2 follows K3, so that keys and foreign keys share one hook in the
commit core. Technically a single-field reference to a PRIMARY key could be checked sooner,
since minted numbers are already unique; waiting avoids opening the core twice.

## 5. Rulings for Derald

| # | Question | Recommendation |
|---|---|---|
| FK-a | Reuse `relations[]` with SOFT and HARD, or a new declaration? | Reuse it. SOFT stays the default |
| FK-b | Where do enforced foreign keys live? | SYSFKEY/SYSFKEYFLD in the database's `schemas/`, sealed into minidbs |
| FK-c | What does `HARD` with `NONE` do on delete? | Refuse. NONE is what SQL's NO ACTION was converted to, and NO ACTION refuses |
| FK-d | What may a foreign key point to? | A PRIMARY or UNIQUE key in the same database, nothing else |
| FK-e | Blank or NULL child value? | Means "no reference" and is allowed, unless REQUIRED says otherwise. With several fields, one blank is enough (MATCH SIMPLE) |
| FK-f | When is it checked? | After each statement, and again at COMMIT under locks. No deferred option in the first version |
| FK-g | Which actions, and when? | Refuse in FK2; CASCADE and SET NULL in FK3; SET DEFAULT not planned |
| FK-h | Lock the other table for the commit? | Yes, the short commit fence, in sorted path order |
| FK-i | Child fields with no index? | Allowed, with a warning at ENFORCE that names the index to build. Never build one silently |
| FK-j | Turning HARD on with orphans present? | Refuse and list them. No NOCHECK here: a half-true foreign key misleads |
| FK-k | COPY or SORT to another database? | The relation is carried as SOFT, and the output says so |
| FK-l | Name of the verb? | `FKEY` |
| FK-m | pydottalk's raw writes? | Leave raw, document it; `FKEY VALIDATE` finds what they broke |

## 6. Credits

SQL standard referential constraints; PostgreSQL and SQLite documentation (match rules,
actions, timing, index advice); Microsoft Visual FoxPro (Referential Integrity Builder); Luis
Rocha's Chinook database (MIT); Microsoft's Northwind sample for the measurements.

Sources: postgresql.org/docs/current/sql-createtable.html; sqlite.org/foreignkeys.html;
learn.microsoft.com/previous-versions/ak7e2c9f(v=vs.90) (VFP, Enforcing Business Rules).

## 7. Progress

- 2026-12-23 PT: owner card "Approve both, start tests": FK-a..FK-m approved as recommended,
  and FK0 started. FK2 and FK3 (core) still need the owner's OK, one at a time.
- FK0 = spec FOREIGN_KEYS (`dottalkpp/data/scripts/foreign_keys_regression.dts`, fixture
  `systems/fkey_fixture`, grader ForeignKeysV1): 14 guards green, 0 of 20 arms green on the
  cloud build (Linux), as `kFkeyAcceptanceExpected = 0` records.
- 2026-12-23 PT: two arms and a guard added for a parent and a child open in different
  workspaces (T21 orphan insert, T22 parent delete, G15): 15 guards green, 0 of 22 arms green.
- The race of section 3 is real today: `tools/checks/fkey_two_sessions.py` runs two processes,
  one adding a child and one deleting its parent. Both commits succeed and an orphan is left.
- What an index on the child field is worth (cloud Linux, 100,000 child rows, 1,001 parents,
  30 lookups, run twice; one machine, not a benchmark):

  | Step | Time each |
  |---|---|
  | SQL DELETE of one parent, unchecked | 2.9 ms |
  | Looking for its children, no index | 65 to 71 ms |
  | Looking for its children, CDX tag on the child field | 0.6 to 0.7 ms |

  So with an index the check adds about a quarter to the delete, and without one it takes over
  twenty times as long as the delete. That supports FK-i: allow it, and warn at ENFORCE.
- Key names (agreed with the keys work): the PRIMARY key's name is derived, `PK_<TABLE>`, so it
  changes when a table is renamed. SYSFKEY therefore stores the word PRIMARY for it. A UNIQUE
  key is named by its KEY_NAME in SYSKEY. The check follows `check_keys()` at each commit point.
- The in-tree schema validator accepts `"delete": "SET NULL"` although the schema file does not
  list it. FK1 adds the word and checks the list.

## 8. FK2 as built (2026-12-27)

Owner, 2026-12-27: "build foreing key checks". That is the OK for FK2, and for the part of FK1 it needs. FK3
(CASCADE, SET NULL) still needs its own OK. Built by Claude (Anthropic, project thread "Map the storyboard super
project"); the lesson The Rules Move In raised it again by showing an unknown soldier getting in.

**What is refused, with 23000, before anything is written**

| Side | Writes |
|---|---|
| child: the value names no live parent record | SQLSEL INSERT and UPDATE, legacy INSERT and UPDATE, REPLACE, MULTIREP, RECALL, IMPORT, IMPORTSQL, DDL CREATE with a seed, COMMIT; the same through the SQL server and ODBC |
| parent: a live child still names the record | DELETE (SQL and native), SQLERASE, the simple browser's DEL, a change of a referenced UNIQUE key, ZAP, ERASE, DDL CREATE OVERWRITE |

A blank or NULL reference is allowed (FK-e). A parent and its first child can commit together, and so can the delete of
both. A relation declared with CASCADE or SET NULL refuses the delete and says the action is not built. When the check
itself cannot be made, the write is refused: "could not check" never passes as "is fine".

**Where it is**

| File | What |
|---|---|
| `include/cli/foreign_keys.hpp`, `src/cli/foreign_keys.cpp` | the check and the catalog reader; in the SQL core, so the server and the ODBC driver have it |
| `src/cli/fkey_catalog.cpp` | writes `SYSFKEY` and `SYSFKEYFLD`; every change adds a row, a drop too |
| `src/cli/cmd_fkey.cpp` | `FKEY LIST, ADD, ENFORCE, RELAX, DROP, VALIDATE` |
| `src/cli/table_commit_core.cpp` `commit_foreign_keys` | the call at COMMIT, for one table and for a group |
| `src/cli/cmd_ddl.cpp` `ddl_foreign_keys` | DDL CREATE records and enforces a HARD relation |

**Where it differs from the plan**

- **The lock (FK-h).** Only the parent table is fenced, on both sides of the check. A child's writer and a parent's
  deleter meet there, so the child table needs no second lock. It is held from before the look until the rows are in.
- **The look-up.** A parent's PRIMARY key is found by record number or by halving, and only a "found" is believed;
  otherwise the parent is read once per statement. Children are found by reading the child table once per statement. No
  index is used, because a tag that some writer did not keep up could answer "no children" when there are some.
- **FK-i.** For that reason ENFORCE does not name an index to build. It says how many records a delete now reads.
- **`TABLE_DIR`** is a column the plan did not have: the tables' folder, seen from the `schemas` folder. Two folders of one
  database may hold tables of the same name.
- **DDL CREATE in any order.** A HARD relation whose parent is not there yet, or whose parent fields are not a key, is not
  recorded. The CREATE goes on and prints the `FKEY ADD` and `FKEY ENFORCE` lines that turn it on later.
- **When (FK-f).** Inside an explicit SQL transaction the check runs at COMMIT for all of it, as the key check does, and
  not after each statement as well. OPEN: the plan's first of the two checks.

**What was measured** (cloud Linux, one machine, not a benchmark)

- `REGRESSION RUN FOREIGN_KEYS`: 18 guards, 26 of 27 arms green. The red one is CASCADE (FK3). With
  `DOTTALK_FKEY_CHECK=0`, the off switch, 2 arms stay green.
- `tools/checks/fkey_two_sessions.py --rounds 400`: two processes start on each parent together, one adding a child and one
  deleting it, 400 times in SQL and 400 times in native commands. No orphan. With the check off, 100 of 100 are orphans.
- 100,000 parents and 100,000 children: an INSERT of a child costs no more than before (2 ms). A DELETE of one parent went
  from 120 to 388 ms, the time to read the children once. A statement that deletes many parents reads them once too.
- The four app companies (`student_app`, `s4style_erp`, `long_tom_creamery`, `oregon_rain_forest`) were built with the check
  on: the same rows as with it off, 172 foreign keys enforced, no orphans. Their app tests pass.

**Still open**

- FK3: CASCADE and SET NULL (arm T12), and a word for SET NULL in the schema file.
- FK1's reports: ODBC `SQLForeignKeys` and the server's META still answer from the sidecars, not from SYSFKEY.
- FK-k: COPY and SORT carry no foreign key at all, and do not say so. COPY over an existing parent file is not checked.
- FK-b: a saved mini database carries its rules, but neither its UNIQUE keys nor its foreign keys.
- FK4: Cascade ERP, Chinook and Northwind turned HARD.
- A `student_app` copy enforces 7 of its 15 HARD relations: its tables are made in alphabetical order, so some parents
  come after their children, and STUDENTS and TEACHERS get their key from the launcher later.
- Raw writes through pydottalk are not checked (FK-m); `FKEY VALIDATE` finds what they left.
- Not run on Windows yet.
