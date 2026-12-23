# Required and default values on every new row -- plan for evaluation V1

Status: **approved 2026-12-23 PT** (section 8); RD0 to RD3 and the copy check built (sections 8 to 11), Cascade marked (section 12). Owner `member.derald`;
author Claude (project thread "Find what x64base lacks versus popular databases"),
2026-12-23 PT. Read from `development` 6cc34d1; the engine was not run.
Lane: AIF-184 (field rules per database), which named this work and left it out of scope
(`FIELD_RULES_PER_DATABASE_SCOPING_V1.md`, section 6). Ticket: asked for in this pull
request's dev-queue block. Sister plan: `X64_FOREIGN_KEYS_SCOPING_V1.md`.

## 0. In plain words

`RULE DEFINE ... REQUIRED ON DEFAULT v` already exists. Two things are missing:

1. **REQUIRED has a hole.** It is asked only about a field that is being written. A new row
   that never mentions the field gets in with the field blank.
2. **DEFAULT does nothing.** It is stored, shown by `RULE SHOW`, and never applied.

**The approach.** Every new row passes through one step, `complete_new_row()`, just before
it is stored. The step fills in defaults, lets the number generator and calculated fields do
their work, and then asks whether every REQUIRED field has a value. If not, the row is
refused and nothing is written.

**Key assumptions.**

- A table with no REQUIRED or DEFAULT rule behaves exactly as today, byte for byte.
- No tracked rule in the tree uses REQUIRED or DEFAULT today (section 2), so nothing starts
  refusing until someone declares it.
- Only new rows and changed fields are checked. An old row with a blank in it can still be
  edited in its other fields.
- Write paths are engine core here: each building phase needs Derald's OK.

## 1. What already exists (prior art)

| Where | What it does today | What it means for this plan |
|---|---|---|
| `src/cli/field_constraints.cpp` `validate_field_constraint_for_store` | refuses a blank written into a REQUIRED field, then checks list, range and pattern | keep; it is the per-field half |
| `validate_current_record_constraints`, same file | checks a whole record; its header says "intended for APPEND finalization"; **no caller** | the hook was designed and never wired. Start from it |
| `RULE DEFINE` in `src/cli/cmd_rule.cpp`; `SYSRULE.DEF_VAL` | DEFAULT is a property of a named rule | `RULE BIND` cannot set or override it: `Overrides` in `rule_catalog.hpp` and `SYSRULEBIND` have no default column. Gap |
| `execute_insert_statement`, `src/cli/sqlsel_statement.cpp` | evaluates only the columns named; an unnamed NULLABLE column becomes NULL (ruling R2, 2026-11-28); any other stays blank | the SQL half of the hole. ODBC and `x64base_sqld` share this path |
| `src/cli/append_support.cpp` `finalize_appended_record`; `row_key_plan.cpp` `plan_new_row_keys` | the native APPEND paths mint keys here, then write | the native place for the step. The bulk APPEND n branch copies the plan forward and needs the same values |
| `src/cli/table_commit_core.cpp` `commit_prepare_area` | before the journal marker, with the locks held, a BEFORE trigger can refuse the whole area | the commit place for the step. A refusal here writes nothing and keeps the buffer |
| `src/cli/cmd_importsql.cpp` | gates every row before the first append and refuses the whole file, naming the line | the model for bulk refusals |
| Schema JSON: `fields[].required` | written by `DDL SCHEMA FROM SQLITE` from NOT NULL; **DDL CREATE does not read it** | the declaration already travels; nothing uses it |
| `src/cli/ddl_schema_sqlite.cpp` | reads name, type, notnull and pk from `pragma_table_info`; **drops `dflt_value`** | a converted table loses its defaults silently |
| Field header NULLABLE flag (AIF-152, AIF-169) | says whether NULL may be stored | separate from REQUIRED: see RD-b |

Outside practice:

- **PostgreSQL, SQL standard**: DEFAULT is used when an INSERT does not give the column a
  value. It is a variable-free expression: no other columns, no subqueries. An explicit NULL
  stays NULL, so it does not trigger the default.
- **Visual FoxPro**: `APPEND BLANK` fires field validation at once, by design. Microsoft's
  advice (KB Q129537) is to give validated fields a default, or to turn buffering on so the
  check waits. Our TABLE ON is the same second answer.
- **SQL Server**: a constraint can be added `WITH NOCHECK`, which skips rows already there.

## 2. What was measured (2026-12-23 PT, data files read in Python)

| Source | NOT NULL fields that are not the key | x64 copies of them holding any blank | Defaults declared in the original |
|---|---|---|---|
| Cascade ERP | 105 | 0 | 45, all plain values (`0`, `0.00`, `1`, `'NET30'`, `'EA'` ...) |
| Chinook | 18 | 0 | 0 |

So NOT NULL in these sources can become REQUIRED with no row in breach, and the first version
needs only plain values as defaults, plus today's date and time. The tracked rule files
(`dottalkpp/data/schemas`, `systems/rules_fixture`) use neither property. Untracked rule
catalogs on Grimwood were not looked at; that check is still owed (section 8).

## 3. Design

**One order for every new row** (agreed with the keys plan and the calculated-fields plan):

1. DEFAULT: fill each field the writer did not give a value.
2. IDENTITY: mint the next number (today's `plan_new_row_keys`).
3. Calculated fields.
4. REQUIRED, then the other value rules, on the finished row.
5. Keys (`check_keys()`, keys plan K3).
6. Foreign keys (sister plan).

Steps 1 to 4 need only the row itself. Steps 5 and 6 read other rows.

**"Did not give a value"** depends on the route. In SQL it is a column the INSERT does not
name, or the word `DEFAULT` in VALUES. In native APPEND it is every field. In a buffered
insert it is a field with no staged change. An explicit NULL or an explicit empty text is a
value, so the default is not used.

**Native APPEND BLANK on a table with REQUIRED fields** is the case that needs a choice,
because its whole purpose is to create a blank row and fill it afterwards:

| Option | For | Against |
|---|---|---|
| A. Refuse, unless defaults fill every REQUIRED field. The message names the fields and points to TABLE ON or `SQLSEL INSERT` (recommended) | what VFP does; no half-made row ever reaches the file | an old APPEND BLANK + REPLACE script must add `TABLE ON` ... `COMMIT` once the table has REQUIRED |
| B. Allow it and check when leaving the row | keeps old scripts working | the blank row is already in the file; a crash or another reader sees it |
| C. Allow it with a warning | nothing breaks | REQUIRED keeps its hole on the oldest path |

Under TABLE ON the check waits for COMMIT, so APPEND BLANK followed by REPLACE works as it does
now. RD0 must first prove how a native APPEND behaves with TABLE ON, because
`append_support.cpp` shows no buffered branch. If APPEND writes through, RD2 has to buffer it.

**Changing an existing row.** Only the fields being changed are checked, as today.

**Declaring on a table that has blanks.** `RULE BIND ... REQUIRED ON` counts the rows in
breach. If there are any it refuses and lists the first few; `NOCHECK` binds anyway.
`VALIDATE` gains a report of every row that breaks a rule.

## 4. Phases

| Phase | What | Touches | OK needed |
|---|---|---|---|
| RD0 | Spec first: REQUIRED_DEFAULT with red arms for every route in section 5; APPEND under TABLE ON; survey of Grimwood's rule catalogs | specs only | plan go |
| RD1 | `complete_new_row()` in `commit_prepare_area` and SQLSEL INSERT, including `VALUES (DEFAULT)`; ODBC and the server follow | `table_commit_core`, `sqlsel_statement` | core |
| RD2 | Native APPEND, APPEND n, INSERT, IMPORT, IMPORTSQL, `DDL ... SEED`; COPY and SORT check, never fill | `append_support`, bulk verbs | core |
| RD3 | Declaring: `RULE BIND ... DEFAULT`, `NOCHECK`, the breach report; DDL reads `required` and a new `default`; the SQLite converter keeps defaults; DESCRIBE and ODBC `COLUMN_DEF` report them | rules catalog, `cmd_ddl`, converter, driver | plan go |
| RD4 | Data and docs: Cascade's 45 defaults and 105 REQUIRED marks, Chinook's 18; manual pages; site page (dev review first) | data, docs | data go |

Rough size: RD0 S, RD1 M, RD2 M, RD3 M, RD4 S. RD0 to RD3 do not wait for the keys work; if
K3 lands first, RD1 joins its hook instead of adding a second one.

## 5. Every route a new row can take

| Route | Today | After |
|---|---|---|
| `SQLSEL INSERT`, ODBC, `x64base_sqld`, the Cascade app | unnamed REQUIRED field gets in blank | filled or refused, SQLSTATE 23000 |
| Native `APPEND`, `APPEND n`, `APPEND BLANK` | blank row | RD-d |
| TABLE ON + COMMIT, COMMIT ALL | not asked | asked before the journal marker; the whole commit is refused |
| `IMPORT`, `IMPORTSQL`, `DDL ... SEED` | each given value is checked; a missing column is not (to confirm in RD0) | whole file refused, naming the line |
| `COPY TO`, `SORT TO` | copies rows; rules carried per R-o | REQUIRED checked; DEFAULT never applied, a copy must not invent values |
| Crash replay | re-applies decided rows | no re-check: the row passed before it was decided |
| pydottalk `append_blank` / `set` / `write_current` | raw engine calls, no rules at all | unchanged in this plan; documented, and found by the breach report |

## 6. Rulings for Derald

| # | Question | Recommendation |
|---|---|---|
| RD-a | One step for every new row, in the order of section 3? | Yes |
| RD-b | What does REQUIRED mean? | Not NULL and not blank, as the per-field check already says. NOT NULL from another database becomes REQUIRED |
| RD-c | When is DEFAULT used? | Only when no value was given. An explicit NULL or empty text is kept, and REQUIRED may then refuse it |
| RD-d | APPEND BLANK when a REQUIRED field has no default? | Option A: refuse, naming the fields; under TABLE ON the check waits for COMMIT |
| RD-e | What may a default be? | A plain value, today's date, or the current date and time. Other functions later |
| RD-f | Where is a default stored? | On the named rule as now, plus an override on the binding |
| RD-g | Declaring REQUIRED where blanks exist? | Refuse and list them; `NOCHECK` binds anyway |
| RD-h | COPY and SORT? | Check, never fill |
| RD-i | pydottalk's raw writes? | Leave raw, document it, let the breach report find them |

**Not in this plan:** rules that compare two fields (`END_DT >= START_DT`) and SQL CHECK.
Cascade's schema has 24 CHECKs; those that are plain lists already fit a rule's ENUM.

## 7. Credits

PostgreSQL documentation (DEFAULT, NOT NULL); Microsoft Knowledge Base Q129537 on Visual
FoxPro (APPEND BLANK, defaults and buffering); Microsoft SQL Server (WITH NOCHECK); Luis
Rocha's Chinook database (MIT) for the measurements.

Sources: postgresql.org/docs/current/sql-createtable.html;
techshelps.github.io/MSDN/KB/Source/foxpro/q129537.htm (an archive copy of the KB article).
The SQL Server line is from general knowledge and was not looked up for this plan.

## 8. Progress

- 2026-12-23 PT: owner card "Approve both, start tests": RD-a..RD-i approved as recommended,
  and RD0 started. RD1 and RD2 (core) still need the owner's OK, one at a time.
- RD0 = spec REQUIRED_DEFAULT (`dottalkpp/data/scripts/required_default_regression.dts`,
  fixture `systems/reqdef_fixture`, grader RequiredDefaultV1): 11 guards green, 0 of 15 arms
  green on the cloud build (Linux), as `kReqdefAcceptanceExpected = 0` records.
- **Measured: APPEND BLANK under TABLE ON is not buffered.** The row is in the file at once,
  and ROLLBACK leaves the blank row behind (arm T11). RD-d says the check waits for COMMIT, so
  RD2 must buffer the append first. That makes RD2 larger than the M in section 4.
- **Measured: IMPORTSQL maps CSV columns by position and does not compare the header with the
  field names.** A file that lacks a column in the middle shifts every later value one field to
  the left. A missing column can only be seen as missing at the end of the row (arms T6, T7).
  RD2 should match a header by name before it decides that a column is missing.
- 2026-12-23 PT: owner card "Start this step": RD1 approved and built. `src/cli/new_row.cpp`
  (`dottalk::newrow::Rules`) is the one step. SQLSEL INSERT calls it per row before staging, so
  a refusal is that statement's own (23000) and an open transaction goes on; `VALUES (DEFAULT)`
  works. COMMIT calls it for every staged insert before the BEFORE triggers and the journal
  marker; the defaults it fills are journaled, so crash replay writes the same row. The marked
  place for `check_keys()` and the foreign key check follows it in `commit_prepare_area`.
  REQUIRED_DEFAULT: 13 guards and 11 of 23 arms green.
- RD1 choices: a field the file numbers itself (PRIMARY, UNIQUE, SID) is not asked for by
  REQUIRED, since its number comes later; a DEFAULT on a PRIMARY key is ignored; a DEFAULT on a
  memo field refuses the row with a message until memo defaults are built; `DATE()`, `TODAY()` and
  `CURRENT_DATE` mean today in a D field, `DATETIME()`, `NOW()` and `CURRENT_TIMESTAMP` mean now
  in a T field.
- **Found, not fixed (RD2):** `SQLSEL UPDATE ... SET f = NULL` puts a NULL into a REQUIRED field
  that is declared NULL. RD-b says REQUIRED means not NULL. RD1 covers new rows only.
- 2026-12-23 PT: RD1 merged (PR 806).
- **How RD2 should check an import.** One commit holds at most 10,000 rows
  (`DOTTALK_TABLE_BUFFER_MAX_CHANGES`), found by the trigger tests (AIF-087). Raising it was
  measured with a build that allows 1,000,000 (cloud Linux, one run each, peak memory of the
  whole process, about 14 MB when idle):

  | Step through one commit | Rows | Time | Memory |
  |---|---|---|---|
  | `REPLACE ALL`, one field | 10,000 | 0.68 s | 21 MB |
  | `REPLACE ALL`, one field | 100,000 | 7.08 s | 70 MB |
  | `REPLACE ALL`, one field | 1,000,000 | 71.80 s | 565 MB |
  | `SQLSEL UPDATE`, one field | 100,000 | 0.90 s | 115 MB |
  | `SQLSEL UPDATE`, one field | 1,000,000 | 15.63 s | 1,049 MB |
  | `SQLSEL UPDATE`, 20 fields | 100,000 | 29.17 s | 1,335 MB |

  A row costs memory for every field staged, so an import of wide rows is the worst case.
  Proposal: an import keeps its present shape, a first pass that checks every row and a second
  that writes. RD2 adds the new-row step to the first pass. Then no import meets the limit and
  the limit stays. Single APPENDs go through the buffer. `REPLACE` changes only existing rows,
  which RD-a does not ask about.
- Rule catalogs on Grimwood (2026-12-23 PT, `D:\code\ccode\dottalkpp\data` only): no SYSRULE or
  SYSRULEBIND table, and no rule text file uses REQUIRED or DEFAULT.

## 9. RD2 (2026-12-23 PT, owner card "Start this step")

Built and measured on cloud Linux; the Windows run is
`tools/checks/pr/Check-RD2-Windows.ps1`.

- **Every native new row now goes through the step of RD1**: APPEND in all its forms, the native
  INSERT, IMPORT, IMPORTSQL and `DDL CREATE ... SEED`. REQUIRED_DEFAULT: 14 guards and 31 of 35
  arms green. T12 to T15 wait for RD3.
- **APPEND under TABLE ON waits for COMMIT.** The new row has a number past the end of the file.
  REPLACE, DISPLAY and GOTO work on it, ROLLBACK removes it, and the cursor follows it into the
  file at COMMIT. LIST, COUNT and RECCOUNT() do not see it before that. A process killed after the
  commit marker got all its rows back at the next USE.
- **An import checks every row in its first pass.** One bad row refuses the file. A column that is
  in the file counts as given even when a cell is empty, so its default is not used. The marked
  place for the key, foreign key and trigger checks is in that pass, in both importers. An import
  does not wait for COMMIT under TABLE ON (unchanged), and a process killed in the second pass can
  leave part of a file (unchanged).
- **`SQLSEL UPDATE ... SET f = NULL` into a REQUIRED field is refused.** The gap found in RD1 is
  closed.
- **Left out: COPY TO and SORT TO** (RD-h). Copying an old table that holds blanks would start to
  fail, which the owner's card did not mention. Asked with RD3.
- **One recorded test changed:** `REGRESSION TRIGGERVETO COVERAGE` is 8 of 23, because a buffered
  APPEND now reaches both triggers.
- All other specs print the same verdict with the build before and after the change.

## 10. RD3 (2026-12-23 PT, owner "yes, and ok")

Built and measured on cloud Linux; the Windows run is
`tools/checks/pr/Check-RD3-Windows.ps1`. REQUIRED_DEFAULT: 15 guards and 48 of 48 arms green.

- **A default per table (RD-f).** `RULE BIND t.f ... DEFAULT v` sets it, `DEFAULT -` clears it. It is
  in a new last column of SYSRULEBIND, `DEF_VAL`, and in the text form as `DEFAULT=v`
  (`DEFAULT="NET 30"` with a space). A catalog made earlier gets the column when its first
  per-table default is bound: every row, history included, is copied to a new file that takes the
  old one's place. If another process adds a row meanwhile, the old file goes back.
- **A default must fit its field**, or RULE BIND, RULE DEFINE and DDL CREATE refuse it. Before, a
  default that did not fit was stored and then refused every new row. At most 40 characters.
- **REQUIRED over blank rows is refused (RD-g)** with the count and the first ten record numbers;
  `NOCHECK` binds it anyway. RULE DEFINE asks the same about every binding of its own database that
  uses the rule. Databases nested inside it are not looked at. A table that is not found is bound
  with a note.
- **`VALIDATE RULES [<field>|ALL] [FOR <condition>]`** is the breach report (RD-i). It reads every
  live row whatever SET FILTER says, checks all the field rules and not only REQUIRED, and changes
  nothing.
- **DDL CREATE reads `required` and `default`** and stores them as rules before the SEED, so the
  loaded rows obey them. A refused seed takes them back. A one-field primary key is left out,
  because the file numbers it. A schema adds; it never removes a rule a field already had.
- **It stores them only where the database already keeps a rule catalog, or with `WITH RULES`.**
  Many tracked schemas say `required: true` today (Cascade, Chinook, Northwind, TPC-E and others).
  Creating a catalog on an ordinary CREATE would switch those databases from text rules to a catalog
  without being asked (AIF-184 ruling A). Without one, CREATE prints a note with the counts.
- **`DDL SCHEMA FROM SQLITE` keeps a DEFAULT** that is a plain value, today or now. An expression, a
  memo default and empty text are listed in `x-sqlite.skipped`.
- **DESCRIBE shows `required` and `default=v`**, in JSON as keys that are there only when set. ODBC
  SQLColumns and the server's column list report the default in `COLUMN_DEF`. `NULLABLE` is
  unchanged: it still says whether the field may hold NULL.
- **Still left:** RD4, the Cascade (section 12) and Chinook marks and the manual pages.

## 11. COPY TO and SORT TO (RD-h, owner card "Refuse the copy", 2026-12-23 PT)

- `COPY TO`, `COPY TO ... AS` and `SORT TO` are refused, with nothing written, while a row they
  would write is blank or NULL in a REQUIRED field whose rule travels with the copy. The refusal
  gives the count and the first ten record numbers. A copy never fills a DEFAULT in.
- Deleted rows are not asked. An existing table is left alone when an OVERWRITE is refused.
- Ways past it: give the rows a value; `WITHOUT RULES`, which copies the data alone; on SORT also
  `FOR`, or `FIELDS` without that field. COPY TO has no FOR.
- When no rule travels (no catalog in the destination database), nothing is checked, as before.
- Not covered: COPY TABLE and the WORKSPACE copies, which copy whole files, rules and rows as they are.
- REQUIRED_DEFAULT: 20 guards, 52 of 52 arms.

## 12. RD4, Cascade's marks (2026-12-23 PT)

- `systems/cascade_erp/scripts/cascade_erp_rules.dts` binds the 105 NOT NULL and 45 DEFAULT of
  Cascade's SQLite schema as rules on the x64 tables: 149 bindings, because Items.UOM has both.
  `tools/cascade_erp/generate_rules.py` writes it from the sealed carrier; `--check` compares.
- The rules live in `schemas/SYSRULE` and `SYSRULEBIND`, not committed, like the display catalogs.
  A clone where the script has not run behaves as before.
- No table file changes. Every field was filled in every row, so nothing needed NOCHECK, and
  `VALIDATE RULES` is OK on all 34 tables. Running the script again writes nothing.
- Primary keys are left out (the file numbers them), and so are the 24 CHECKs of the SQLite schema.
- **Still left in RD4:** Chinook's 18 marks and the manual pages.
