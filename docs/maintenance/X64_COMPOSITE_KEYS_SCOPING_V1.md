# Multi-field (composite) keys for x64 -- plan for evaluation V1

Status: **review-needed**. Plan only: no code, no data change. Owner `member.derald`;
author Claude (project thread "Scope multi-field keys for x64"), 2026-12-19 PT.
Measured on `development` 9b38989 (cloud clone). Dev queue item DQ-0149.
Parent lanes: AIF-156 (primary key policy), AIF-184 (field rules per database).

## 0. In plain words

**What "it" means here.** x64 can say "this ONE field is the key". It cannot say "these
fields TOGETHER name one row" -- PO_Lines (PO_ID + Line_Number), or Chinook's PlaylistTrack
(PlaylistId + TrackId), which has no other key at all.

**The approach.** Separate two ideas the engine has fused into one:

1. a **key** -- one or more fields whose combined value names exactly one row, checked on
   every write (SQL's PRIMARY KEY and UNIQUE);
2. a **number generator** -- the engine mints the next number on APPEND (SQL's IDENTITY,
   VFP's AUTOINC).

Today `SET UNIQUE FIELD <f> PRIMARY` is both at once, and that is why a composite key has
nowhere to go: you cannot mint "the next PO_ID + Line_Number". Once they are split, a key is
a list of fields, the check is a probe of a unique index whose key is the existing per-field
index keys laid end to end, and ODBC, XWP, the DDL and the harvest report the list in order.

**Key assumptions.**

- Every existing table behaves exactly as today: a single-field PRIMARY keeps minting, keeps
  refusing edits, keeps its file bytes. Nothing is rewritten on open.
- x64 flavor only. VFP and classic tables refuse a key they cannot carry, as PRIMARY does now.
- The gold standard is the SQL standard as SQLite and PostgreSQL implement it. Borrowed
  ideas are credited (section 9).
- Engine core (`src/xbase`, the write funnel, record semantics) and the CDX/CNX/LMDB
  container builders and maintainers change only after Derald's OK per phase.

## 1. The cases this must cover

| Table | Key | Fields (x64 copy) | Kind in SQLite | Rows | NULLs today |
|---|---|---|---|---|---|
| Cascade BOM_Headers | Item_ID + Revision | N(20), C(1) | UNIQUE | 5 | none (Revision may be NULL, default 'A') |
| Cascade PO_Lines | PO_ID + Line_Number | N(20), N(20) | UNIQUE | 12 | none |
| Cascade Routings | Item_ID + Step_Number | N(20), N(20) | UNIQUE | 12 | none |
| Cascade SO_Lines | SO_ID + Line_Number | N(20), N(20) | UNIQUE | 12 | none |
| Cascade Stock_Levels | Item_ID + Warehouse_ID + Bin_Location | N(20), N(20), C(4) | UNIQUE | 27 | none (Bin_Location may be NULL) |
| Cascade Vendor_Items | Vendor_ID + Item_ID | N(20), N(20) | UNIQUE | 12 | none |
| Chinook PlaylistTrack | PlaylistId + TrackId | I, I | PRIMARY KEY | 8,715 | never (PK) |

Each Cascade table already has a single-field surrogate PRIMARY (POLine_ID and so on), so
the six are **alternate keys**. PlaylistTrack is the one table whose **primary** key is
composite and natural. Later beneficiaries: TPC-C (w_id, d_id, o_id; the README names
composite tags as the next improvement), TPC-H LINEITEM and PARTSUPP.

## 2. What already exists (prior art)

| Where | What it does today | What it means for this plan |
|---|---|---|
| `include/xbase_64.hpp:305` `X64_FIELD_FLAG_PRIMARY` | one field per table, never NULLABLE (AIF-156, R142) | the header slot exists; 14 of its 16 bits are free |
| `include/xbase_64.hpp:624`, `:692` | readers **fail closed** on unknown field-flag and table-flag bits | a new bit makes an old binary refuse the table instead of misreading it -- the safe way to extend the format |
| Charter `AI_PRIMARY_KEY_POLICY_CHARTER_V1.md`, addendum 2026-09-06 | PRIMARY = "generated on APPEND + never edited + never reused = unique", so no duplicate search | that is IDENTITY, not a key. A natural or composite key cannot be minted, so it needs a real value check |
| `src/cli/field_constraints.cpp:315` | a PRIMARY field refuses every user write | keep for PRIMARY parts (K-c) |
| `SET UNIQUE FIELD <f> ON` -> `SYSRULEBIND.UNIQUE_FLG` (AIF-184 5.3) | **no write path checks it**; only `VALIDATE UNIQUE` finds duplicates afterwards | single-field UNIQUE is not enforced either. This plan fixes both with one check |
| `src/cli/row_key_plan.cpp` `plan_registered_uniques` | APPEND **mints a number** into any blank UNIQUE field, any type | finding: marking Cascade `Customer_Code` (C) UNIQUE ON would make a later blank APPEND write a number into it (K-h, K-j) |
| `include/xindex/index_spec.hpp` | `IndexSpec{tag, std::vector<std::string> fields, ascending, unique}` | a field LIST and a unique flag were designed in and never used past one field |
| `include/cdx/cdx.hpp:51`, `include/cnx/cnx.hpp:43` `TagDirEntry` | reserved `flags`, `expr_hash64`, `for_hash64`, `key_type`, `key_len`, all zero | room for "composite" and "unique" bits and a hash of the field list, without a format bump |
| AIF-157 step 3; `cmd_index.cpp` | "A CDX TAG IS A FIELD NAME"; on x64, INDEX ON requires TAG = field name | tags are single-field by design; a composite tag needs its own naming rule (K-g) |
| `include/xindex/lmdb_key.hpp`, `null_key.hpp` | each field type has a fixed-length, order-preserving key, with a NULL class prefix; KEY_FORMAT stamp = 3 | laying part keys end to end keeps sort order, so the codec is reused, not invented |
| DDL `cmd_ddl.cpp:63-70`; spec DDL_PRIMARY_KEY DPK-T1/T5 | `primary_key` is an array of ONE; a composite key is refused by name | the JSON shape already allows N; only the check changes |
| Cascade `meta/*.ddl.json` `indexes[]` | the 6 composites are kept as `order: [...]`, `unique: true`, `status: metadata_only` | the declarations are already harvested from SQLite; nothing reads them |
| DDL `relations[].on[]` | an array of parent/child column pairs | multi-column foreign keys are already expressible |
| SQLSEL (dev-42) | AND terms intersect single-field tag lists (PR 56); "composite (multi-field) tags" listed as not seeked | a composite tag can serve `a = x AND b = y` later (phase K4) |
| ODBC driver `bindings/odbc/src/driver.cpp:1467-1640` | SQLPrimaryKeys always says KEY_SEQ 1; SQLStatistics lists only the PRIMARY field; SQLForeignKeys is empty | must list every part with KEY_SEQ 1..n; FK rows are a separate gap |
| XWP 7.7a (`docs/contracts/X64BASE_XWP_V1.md:370`) | a row is named by its PK value, "at most one field"; a keyless table is read-only | PlaylistTrack is read-only over the server today |
| R142 | the key declaration travels with the table; one disposition function for COPY/SORT/IMPORT, default REFUSE | composite keys inherit the same way |
| DDICT DIFF COPY (M4c, PR 547) | reports Cascade copy missing 17 SQLite UNIQUE (11 single, 6 composite) and Chinook missing PKs | the instrument that proves the gap closed |
| Rushmore scoping (parked 2026-12-15) | assumes single-field tags | composite tags widen it later |

Outside practice:

- **SQL standard**: `PRIMARY KEY (a, b)` and `UNIQUE (a, b)` are table constraints over a
  column list; PK columns are NOT NULL. In UNIQUE, NULLs are distinct by default; SQL:2023
  added `UNIQUE NULLS NOT DISTINCT`, which PostgreSQL 15 implements.
- **SQLite**: composite UNIQUE/PK create `sqlite_autoindex_<table>_N`; NULLs are distinct in
  UNIQUE. A legacy quirk lets NULL into a non-INTEGER PRIMARY KEY column unless NOT NULL or
  WITHOUT ROWID -- x64 should not copy that.
- **Visual FoxPro**: there are no column-list keys. You build an index on an expression such
  as `STR(po_id,10)+STR(line,5)` and mark it PRIMARY (in a database container) or CANDIDATE.
  Index keys are limited to 240 bytes (error 112). The expression form is flexible but opaque:
  a client cannot ask which columns, in which order.
- **ODBC**: SQLPrimaryKeys returns one row per key column with KEY_SEQ = its position
  (1..n) and PK_NAME; SQLStatistics returns one row per index column with ORDINAL_POSITION.
  JDBC `getPrimaryKeys` has the same shape.

## 3. Options

### A. Declare and report only

Composite keys are written into the DDL and the catalog, reported by DESCRIBE, ODBC and the
harvest, and checked on demand by a `VALIDATE KEY` command. No write is refused.

- Pro: small, touches no core and no container builder.
- Con: it repeats the defect the charter found: "a key that holds until you quit is
  worse than no key, because it looks like one" (said of the old process-local map; a key
  nobody checks has the same flaw). Single-field UNIQUE stays unenforced.

### B. Declared keys, enforced by a unique composite tag (recommended)

PRIMARY KEY and UNIQUE become key constraints over a field list. The generator becomes its
own property (IDENTITY). Every write path asks one function whether the row's key values
already exist, by probing a unique tag whose key is the part keys laid end to end.

- Pro: matches the SQL standard, SQLite and every RDBMS a student will meet; ODBC and XWP
  can report it exactly; the same check finally enforces single-field UNIQUE; reuses the
  key codec, the write funnel, the catalog and the tag directory's reserved slots.
- Con: touches engine core (write funnel, header writer) and the container builders, so it
  needs per-phase OKs; a write now costs one index probe per declared key.

### C. VFP-style expression tags with a CANDIDATE flag

`INDEX ON STR(PO_ID,20)+STR(Line_Number,20) TAG POLINE CANDIDATE`.

- Pro: familiar to VFP users; also gives expression tags (UPPER(), substrings).
- Con: the expression evaluator must run inside every builder and maintainer; the key is a
  string, not a field list, so ODBC KEY_SEQ, DDL round trips and foreign-key matching cannot
  read it; padding and NULL pitfalls. This is the "platinum" path for this goal.

**Recommendation: B.** Expression tags (C) stay a possible later lane for ordering and
search, not as the way keys are declared (K-k).

## 4. Design sketch for option B

- **Key object**: name, kind (PRIMARY or UNIQUE), field list in order, NULL rule. A table
  has at most one PRIMARY and any number of UNIQUE keys. A one-field key is just N = 1.
- **IDENTITY**: a flag on one numeric field: "mint the next number when blank on APPEND".
  An existing single-field PRIMARY table reads as PRIMARY + IDENTITY, so nothing changes for
  it. A composite PRIMARY has no IDENTITY; its values come from the writer.
- **Where it is stored** (K-d): PRIMARY in the x64 header (R142, "ok header it is"): the
  PRIMARY bit on each part plus a 4-bit key sequence in the free flag bits. UNIQUE keys in
  the database catalog beside SYSRULEBIND (AIF-184 5.3 already puts UNIQUE there), as
  SYSKEY (one row per key) + SYSKEYFLD (one row per part, with KEY_SEQ). The old
  `UNIQUE_FLG` reads as a one-field key.
- **Physical form** (K-g): a unique tag in the table's structural CDX (and its LMDB env, and
  CNX), named after the key (for example `UQ_POLINE`). Key bytes = each part's existing key
  (NULL class prefix + fixed-length value) laid end to end. The tag directory sets a
  COMPOSITE and a UNIQUE bit in `flags` and stores a hash of the field list in
  `expr_hash64`. The declaration is the authority; the hash only detects drift, which is
  refused with a REINDEX hint.
- **The check** (K-f): one function, `check_keys(area, row image)`, called where a row is
  committed: APPEND finalization, REPLACE / REPLACE_MULTI / BROWSE / CALCWRITE, SQLSEL
  INSERT and UPDATE (table_commit_core), the ODBC driver's commit and journal replay.
  A duplicate is refused with SQLSTATE 23000, naming the key and the values; nothing is
  written. Bulk verbs (IMPORTSQL, COPY, SORT, DDL SEED) pre-validate the whole set and refuse
  the whole operation, as the numeric fix did.
- **NULLs** (K-e): PRIMARY parts may never be NULL. In UNIQUE, NULLs are distinct (SQL
  default), with an optional per-key NULLS NOT DISTINCT.

## 5. Phases

Each phase is one or a few PRs, gets its own go, and lands with its own spec.

| Phase | What | Touches | Needs OK as |
|---|---|---|---|
| K0 | Spec first: KEYS spec with expected-red arms (duplicate via APPEND, REPLACE, SQLSEL INSERT/UPDATE, ODBC, IMPORTSQL, COPY; the UNIQUE minting finding). Test-only. | `tests`, spec registry | plan go |
| K1 | Declaration and reporting, labelled "declared, not enforced": DDL accepts N-field `primary_key` and `keys[]`; header composite PK + IDENTITY bit; SYSKEY/SYSKEYFLD; DESCRIBE, DESCRIBE DATABASE, DDICT, harvest, DIFF COPY; ODBC SQLPrimaryKeys KEY_SEQ; XWP META kind 3 | header writer/reader (**core**), `cmd_ddl`, rules catalog, `describe_database`, driver catalog calls | core |
| K2 | Composite unique tag: key concatenation, tag directory bits + hash, BUILDLMDB / REINDEX / REBUILD / maintainers handle N parts; INDEX_CONTRACT rows | CDX/CNX/LMDB builders and maintainers (**curriculum**) | curriculum |
| K3 | Enforcement: `check_keys()` at the commit points; bulk pre-validate; minting only into IDENTITY fields (K-h) | write funnel, table_commit_core, append, IMPORTSQL/COPY/SORT (**core**) | core |
| K4 | Clients: XWP 1.4 row identity by all PK parts (PlaylistTrack editable); Cascade app edits by key; ODBC SQLStatistics unique rows; SQLSEL equality seek on a composite tag | `src/sqld`, driver, app, SQLSEL | plan go |
| K5 | Data: declare the 6 Cascade keys and PlaylistTrack's PK; rebuild sidecars; oracles + row hashes before and after; DIFF COPY shows no key gaps | data bundles, `generate_keys.py`, `gen_build_dts.py` | data go |
| K6 | Docs: fill dev-24 Primary Keys, manual pages for the new syntax, site primary-keys page (dev review first), credits | docs, site | site review |

Rough size: K0 S, K1 M, K2 L, K3 L, K4 M, K5 S, K6 S.

## 6. What is engine core and what is not

- **Core (OK before change)**: the x64 header field-flag writer and reader
  (`setFieldPrimaryDurable`, `xbase_64.hpp` validation), the write funnel
  (`field_constraints`, `gateFieldWrites`, record commit), `row_key_plan` minting,
  `table_commit_core`.
- **Curriculum (OK before change)**: CDX/CNX containers and their builders/maintainers
  (`src/cdx`, `src/cnx`, CDX/CNX/REBUILD/REINDEX/BUILDLMDB, the SORTED path).
- **Not core**: DDL validation and sidecars, the rules catalog tables, DESCRIBE and the
  harvest, DDICT, ODBC catalog calls, XWP/sqld, SQLSEL planning, the Cascade app, docs.

## 7. Effect on each surface

- **ODBC**: SQLPrimaryKeys gives one row per part, KEY_SEQ 1..n, PK_NAME; SQLStatistics
  adds each unique key's rows (NON_UNIQUE 0, ORDINAL_POSITION per part); writes that break a
  key fail with 23000. SQLForeignKeys could be filled from the DDL relations (separate item).
- **SQLSEL**: INSERT and UPDATE refuse duplicates; later, `a = x AND b = y` seeks the
  composite tag instead of intersecting two lists.
- **XWP / x64base_sqld**: 7.7a changes from "one field" to "all PK parts, in KEY_SEQ order";
  UPDATE/DELETE name the row with `a = ? AND b = ?`; minor version 1.4.
- **DDL**: `primary_key` takes N names; `keys[]` (or the existing `indexes[].unique`)
  becomes physical and enforced; VALIDATE checks parts exist, are not memo/blob, and PK parts
  are not nullable; EMIT SIDECARS writes them; SEED loads, builds the tag, then verifies.
- **Metadata harvest**: DESCRIBE DATABASE / snapshot / Workbench Metadata page gain a
  `keys[]` object per table; DIFF COPY compares key sets with the SQLite original.
- **COPY / SORT / IMPORT (R142)**: keys inherit; PRESERVE must pass the key check;
  REGENERATE applies only to IDENTITY fields.
- **Field rules (AIF-184)**: `UNIQUE_FLG` becomes shorthand for a one-field key.

## 8. Rulings for Derald

| # | Question | Recommendation |
|---|---|---|
| K-a | Which option? | B: declared keys enforced by a unique composite tag |
| K-b | Split the number generator (IDENTITY) from the key? | Yes. Old single-field PRIMARY tables read as PRIMARY + IDENTITY, unchanged |
| K-c | May PRIMARY parts be edited? | No: keep the 2026-09-06 "never edit a primary key" ruling for every part. UNIQUE parts stay editable, checked |
| K-d | Where do keys live? | PRIMARY in the x64 header (part bits + 4-bit sequence; old binaries refuse the table); UNIQUE in SYSKEY/SYSKEYFLD beside SYSRULEBIND |
| K-e | NULLs in UNIQUE keys? | Distinct by default (SQL, SQLite); optional NULLS NOT DISTINCT per key (SQL:2023). PK parts never NULL |
| K-f | Where is the check, and how does it refuse? | One `check_keys()` at the commit points; 23000 naming key and values; bulk verbs refuse the whole operation |
| K-g | Physical form and naming? | Unique tag in the structural CDX/LMDB/CNX named after the key; part keys end to end; declaration is the authority, `expr_hash64` detects drift |
| K-h | Stop minting numbers into blank UNIQUE fields? | Yes, only IDENTITY mints; measure which tables rely on it first |
| K-i | Limits? | Up to 15 parts; total key at most 511 bytes (the LMDB key limit); longer is refused at declaration |
| K-j | The pending Cascade sync marks 11 single-field UNIQUE with SET UNIQUE FIELD ON. Wait? | Hold the ON marks (they mint and are not checked); keep them as DDL declarations until K3 |
| K-k | Expression (VFP-style) tags? | Park as a separate later lane |
| K-l | A key over only some rows (a partial or filtered key)? | Not now. Try the NULL shortcut first (section 10, K2 rulings) |

## 9. Credits

SQL standard (ISO/IEC 9075) table constraints and SQL:2023 NULLS NOT DISTINCT; PostgreSQL
(UNIQUE null treatment, version 15); SQLite (autoindexes, NULL handling in UNIQUE);
Microsoft Visual FoxPro (PRIMARY/CANDIDATE index types, key length limit); Microsoft ODBC
(SQLPrimaryKeys KEY_SEQ, SQLStatistics); Luis Rocha's Chinook database (MIT) for the
PlaylistTrack case.

Sources: learn.microsoft.com/sql/odbc/reference/syntax/sqlprimarykeys-function;
learn.microsoft.com/previous-versions/dzy3hzw9(v=vs.90) (VFP error 112, invalid key length);
learn.microsoft.com/previous-versions/9x4e2b05(v=vs.90) (VFP INDEX command);
postgresql.org/about/featurematrix/detail/392/ (UNIQUE NULLS NOT DISTINCT).

## 10. Progress

- 2026-12-22 PT: owner card "Approve plan, start tests" -- rulings K-a..K-k approved as
  recommended, and K0 started. K1, K2 and K3 still need the owner's OK one at a time.
- K0 = spec KEYS (`dottalkpp/data/scripts/keys_policy_regression.dts`, fixture
  `systems/keys_fixture`, grader KeysPolicyV1 in `src/cli/cmd_regression.cpp`): 9 guards
  green, 0 of 11 key arms green on the cloud build (Linux, development 84e7df7b), as
  `kKeysAcceptanceExpected = 0` records. Measured: APPEND wrote "1" into a blank UNIQUE C field.
- Related owner ruling (OI-035, 2026-12-22 PT, "Warn now, stop later"): numbering a blank
  field only because it is named SID gets a warning now (DQ-0261) and ends with the IDENTITY
  mark of ruling K-b.
  2026-12-25 PT: the owner says SID was only his autoincrement test field and the name rule
  was never the design ("that should be a type not a name"): AIF156_FINDING_NUMBERING_BY_THE_NAME_SID_V1.md.
- 2026-12-22 PT, DQ-0261 built: `plan_sid_if_needed` (src/cli/row_key_plan.cpp) reports a
  name-only SID number through a notice sink, once per table file per process. Only the CLI
  (`main.cpp`) installs the sink, so the ODBC driver, the GUI and the tests stay silent. The
  line: `NOTE: <table>.SID was numbered <n> only because the field is named SID; nothing
  declares it. Numbering by name will end. To keep it: SET UNIQUE FIELD SID PRIMARY.` KEYS
  gains guards G10 (the numbering still happens) and G11 (exactly one notice over two
  APPENDs). Measured on cloud Linux: the curated suite gives the same verdicts and the same
  failure lines with and without the change (34/39 on both; the 5 reds are cloud fixtures);
  only NOTE lines are added. 33 specs whose scripts name SID: no new red.
- 2026-12-23 PT, K1 first part (owner "go for multi-field and calculated keys"): a
  PRIMARY key of 2..15 fields is declared and reported, not enforced.
  - Header (`include/xbase_64.hpp`): each part carries PRIMARY plus its position in bits
    4..7 (`X64_FIELD_KEYSEQ_MASK`). A one-field key is written exactly as before (position
    0) and still means PRIMARY + IDENTITY (K-b). The reader refuses a position without
    PRIMARY, a repeated position, a gap, a one-part composite, and a one-field mark beside
    parts. An older binary refuses a composite-key table ("unknown flag bits"); measured on
    a development 6cc34d1b build, which still opens a one-field-key table.
  - `DbArea::setPrimaryKeyDurable(parts)` writes it; `primaryKeyFields()` reads it in key
    order. `primaryFieldIndex()` answers only for the one-field key, so the write funnel,
    the minting planner, COPY key travel, the GUI and XWP see a composite table as keyless
    until K3/K4.
  - DDL `primary_key` takes 1..15 names (VALIDATE: declared, once each, not nullable, no
    memo/blob part, lengths + 1 each <= 511); CREATE stamps it after the seed;
    `.ddl.json` carries `primary_key_enforced: false` for a composite key.
  - DESCRIBE: KEY column `PK n/N` and a `primary key: A, B (declared; duplicates are not
    refused yet)` line; DESCRIBE DATABASE `primary_key` in key order plus
    `primary_key_enforced: false`; ODBC SQLPrimaryKeys one row per part, KEY_SEQ 1..N
    (pyodbc on cloud Linux: KPT -> PLAYLIST 1, TRACK 2; DKEY -> ID 1, unchanged).
  - KEYS: 2 of 11 arms green (T8, T9), guard G12 for DESCRIBE; DDL_PRIMARY_KEY now refuses
    a repeated key field where it refused a two-field key.
  - Left for the second K1 PR: UNIQUE keys over several fields in SYSKEY/SYSKEYFLD and
    the harvest/DIFF COPY. Left for later phases: XWP META kind 3 and server row
    identity (K4), COPY carrying a composite key, the IDENTITY bit (K3).
- 2026-12-23 PT, K1 second part: UNIQUE keys over 1..15 fields, declared and
  reported, not enforced.
  - Stored in the table's own database (the nearest `schemas/` folder up from the
    table, as the rule and display catalogs find it) as `SYSKEY` (one row per key
    version: TABLE_NAME, KEY_NAME, KEY_KIND = UNIQUE, NULLS = D) and `SYSKEYFLD`
    (one row per part: KEY_SEQ 1..N, FIELD_NAME). Superseded versions stay as
    ACTIVE = F history. Code: `include/cli/key_catalog.hpp`, `src/cli/key_catalog.cpp`.
  - Declared by a DDL schema's `keys` list (`{"name": "UQ_POLINE", "fields": [...]}`):
    VALIDATE checks name (identifier, at most 32, not `PK_*`, once), fields (declared,
    once each, no memo/blob, lengths + 1 each <= 511); CREATE stores them after the
    table and its display properties, and `.ddl.json` carries them with
    `enforced: false`. A table with no database is refused with the reason.
  - `indexes[].unique` stays metadata only (73 schemas use it); turning those into
    keys is K5's data step.
  - DESCRIBE prints `unique key NAME: A, B (declared; duplicates are not refused yet)`
    and `AS JSON` a `keys` list; DESCRIBE DATABASE a `keys` list per table and a text
    line. Both appear only when a table has keys, so existing outputs are unchanged.
  - KEYS guard G13 (fixture `keys_fixture/KPU.schema.json`, own database
    `keys_fixture/ukdb/`). `schema_json_v1.schema.json` now allows 1..15
    `primary_key` names and documents `keys`.
  - Not yet: MINIDB travel (WORKSPACE SAVE ... MINIDB carries SYSRULE/SYSRULEBIND but
    not SYSKEY/SYSKEYFLD), ODBC SQLStatistics rows, DDICT/harvest and DIFF COPY.
- 2026-12-23 PT, K2: duplicates on a multi-field key are FOUND, through an index of the
  key's own. Still not refused (that is K3).
  - Ruling K-g revised by the owner's card "Key index of its own" (2026-12-23 PT): not a
    tag in the structural CDX/CNX/LMDB. Each multi-field PRIMARY key (`PK_<TABLE>`) and
    each UNIQUE key in SYSKEY gets one LMDB env at `<LMDB root>/<stem>.kix/<KEY_NAME>/`
    (xindex::LmdbBackend, duplicate keys sorted, value = record number) plus `stamp.txt`
    (key name, parts, table rows, bytes and time). SET ORDER, SEEK, the CDX/CNX order
    builders and REINDEX are untouched (curriculum), so REINDEX does not rebuild a key
    index; the check rebuilds it whenever the stamp no longer matches the table. Since
    2026-12-28 the stamp also names the number of entries, and counts only while `data.mdb`
    is there and holds that many: a cleaning tool had taken `data.mdb` and left the stamp,
    and every key looked free. Test: `src/tests/test_lost_key_index_cli.py`.
  - Key bytes: each part at its fixed length, end to end. C/V parts are the raw padded
    text, case kept (an exact compare, unlike the upper-cased CDX tags); other types use
    `xindex::lmdbkey::base_key`. A row with a NULL part is left out (NULLS DISTINCT, the
    SQL default); a deleted row is kept, because RECALL can bring it back.
  - A build without LMDB (`DOTTALK_INDEX_MODE=NONE`) answers the same question by a
    table scan and says "table scan" where the LMDB build says "key index".
  - Prior art reused instead of a new verb (owner, "look for prior art for a unique
    command"): `VALIDATE UNIQUE KEY <name>|ALL [FOR <condition>]` checks one key or all;
    bare `VALIDATE UNIQUE` checks the unique fields and then the keys; bare `SET UNIQUE`
    lists the keys after the unique fields. REPAIR stays a FIELD option (it renumbers one
    numeric field). Code: `include/cli/key_index.hpp`, `src/cli/key_index.cpp`,
    `src/cli/cmd_validate_unique.cpp`, `src/cli/cmd_setunique.cpp`.
  - Filters (owner, "remember we have filters too"): SET FILTER never hides a row from a
    key check, and a note says so when one is on. `FOR <condition>` (the shared
    `cli::scan::RowMatcher`) checks part of a table: a duplicate counts only when two or
    more of its rows match, and every result line names the condition.
  - ERASE and DDL CREATE ... OVERWRITE remove `<stem>.kix` with the table
    (`table_companions.hpp`; file set row 28 in `TABLE_FILE_SET_BOM_SCOPING_V1.md`).
  - KEYS guard G14: SET UNIQUE lists UQ_PO_LINE, the clean check, a repeated (100, 1) at
    records 1 and 4, the FOR check, the check under SET FILTER, an unknown key name.
  - Option for the owner, not built: a FILTERED unique key (a key that applies only to
    some rows, like a PostgreSQL partial unique index or a FoxPro `INDEX ... FOR`). Cost:
    a FOR_EXPR column in SYSKEY, a key index holding only the matching rows, and in K3
    every write evaluates the condition before and after to know whether the row enters
    or leaves the key. INDEX ON has no FOR clause today, so there is no index-side prior
    art to reuse.
- 2026-12-23 PT, owner rulings (Derald, "I accept al of those reccomendatons, I agree,
  keep primary keys simple for now look for the shortcut possiblity"):
  - **K3 go**: writes refuse a duplicate key. It builds on the required/default write
    work (AIF-184 RD2, PR 817), which changes the same commit code.
  - **Calculated fields in keys** (calculated-fields plan, ruling G-i): UNIQUE and FOREIGN
    KEY parts may be generated fields; PRIMARY KEY parts may not. Primary keys stay
    simple: a numbered ID or plain stored fields, never edited.
  - **K-l, keys over only some rows: not now.** Look into the NULL shortcut instead: a
    nullable field that holds the value for the rows the key covers and NULL for the rest,
    with a UNIQUE key over it (key checks leave out rows with a NULL part).
- 2026-12-23 PT, the NULL shortcut measured (cloud Linux, development 8f6a613e). Table EMP:
  EMP_ID, ACTIVE L, BADGE C(8), BADGE_ACT C(8) nullable, UNIQUE key UQ_BADGE_ACT
  (BADGE_ACT) in its own database.
  - **It works at the key.** After `SQLSEL UPDATE EMP SET BADGE_ACT = CASE WHEN ACTIVE =
    TRUE THEN BADGE ELSE NULL END WHERE EMP_ID > 0`, `VALIDATE UNIQUE KEY ALL` read
    "unique across 2 record(s) ... 3 row(s) with a NULL part left out" with B100 and B200
    each held by one active and one inactive employee; activating the second B200 holder
    and running the UPDATE again reported the duplicate B200 at records 3 and 4.
  - **It needs a real NULL; a blank is a value.** A blank C part is a key value, so two
    blanks collide. The DDL seed wrote empty CSV cells as blanks, not NULL, although the
    schema says `null_policy: EMPTY_AS_NULL`.
  - **It must be a SYSKEY key, not SET UNIQUE FIELD.** `VALIDATE UNIQUE FIELD` reports
    each NULL as a "blank value" problem, and APPEND mints a number into a blank field
    marked by SET UNIQUE FIELD (K-h).
  - **Today only two writers produce the NULL**: `REPLACE f WITH NULL` and SQLSEL CASE ...
    ELSE NULL. `CALCWRITE f = NULL` stores the text "NULL" while saying it wrote NULL;
    `IIF(ACTIVE, BADGE, NULL)` and even `IIF(ACTIVE, "yes", "no")` fail in REPLACE,
    CALCWRITE and `?` (REPLACE stores the expression text itself, "IIF(ACTI").
  - **Found on the way, not a key defect**: a bare logical field as a condition is true on
    every row. `COUNT FOR ACTIVE` gave 5 of 5 (3 are .T.), `COUNT FOR .NOT. ACTIVE` gave 0,
    `SQLSEL ... WHERE ACTIVE` returned all 5, and `CASE WHEN ACTIVE` took THEN on every row,
    while `ACTIVE = .T.` / `ACTIVE = TRUE` were right. VALIDATE UNIQUE KEY ... FOR ACTIVE
    inherits it. Same on a VFP copy of the table (COUNT FOR ACTIVE 5, ACTIVE = .T. 2), so
    it is not x64-only.
  - **So the shortcut is the right shape for a generated field**, which would compute
    `CASE WHEN ACTIVE = TRUE THEN BADGE ELSE NULL END` on every write (G-e). That needs a
    formula language that can return NULL, and the bare-logical and IIF defects fixed
    first. Until then a user can keep BADGE_ACT by hand with the SQLSEL UPDATE above.

- 2026-12-23 PT, owner card "Should a blank field count as a key value?": **a blank is a
  value** (option B; the card had recommended leaving blank rows out). Only a NULL part
  leaves a row out of a key, as in SQL. So a second row whose key parts are all blank is a
  repeat, and a new row gets its key parts inside a buffered edit (TABLE ON, APPEND,
  REPLACE the parts, COMMIT), where the check runs once at COMMIT. Owner's note on the
  card: "this sounds like a future trap" -- the trap is a plain APPEND BLANK on a table
  with a UNIQUE key, which can work only once until that APPEND gets its own handling.
- 2026-12-23 PT, K3 first part: REPLACE, COMMIT and SQLSEL **refuse** a repeated key.
  - One check, `dottalk::keys::check_writes()` (`src/cli/key_index.cpp`), runs before the
    write: for each multi-field PRIMARY key, each SYSKEY UNIQUE key and each one-field
    `SET UNIQUE FIELD` field (as a one-part key `F_<FIELD>`; a one-field PRIMARY key is
    left to the PRIMARY gate), it asks the key's own index for holders of the new key and
    checks the rows of the same write against each other. Rows whose own key the same
    write changes do not count as holders, so swapping two keys in one COMMIT passes.
  - Where it runs: `replaceFieldStored` / `replaceFieldNull` with TABLE OFF (REPLACE and
    every caller of the write funnel), and `commit_prepare_area` right after
    `complete_new_rows` (AIF-184 RD2's marked spot), which covers COMMIT and every SQLSEL
    autocommit. Deleted rows in the buffer are skipped (a deleted row keeps its key).
    The SQL core built alone (`SQLSEL_CORE_ONLY`: the ODBC driver and x64base_sqld)
    does not run the COMMIT check yet; that is the clients phase, K4.
  - The refusal: `23000: the write would repeat unique key UQ_PO_LINE (PO_ID, LINE_NO) =
    100, 1, already held by record 1; nothing was written`. A blank part prints as
    `(blank)`. COMMIT keeps the buffer; a refused SQLSEL autocommit is now ROLLED BACK
    (`SQLSEL: INSERT refused -- ...; the statement was rolled back.`) so the next
    statement runs, as in SQL. Before, any ConstraintViolation at an autocommit (the
    REQUIRED check too) held the transaction open and refused every later DML.
  - A stored PRIMARY key part is never changed (K-c): a REPLACE of a part on a stored
    row is refused. A new row gets its parts inside TABLE ON before COMMIT.
  - Index upkeep: a direct write moves its keys in the index and re-stamps it; a COMMIT
    leaves the index stale and the next check rebuilds it. `DOTTALK_KEY_CHECK=0` turns
    the check off (the KEYS spec then reads 2 of 11, the K2 shape).
  - Measured on cloud Linux (817's branch f017e701 + development): two plain APPEND BLANK
    with TABLE OFF both land (APPEND is not checked yet; VALIDATE finds the repeat);
    TABLE ON, APPEND, APPEND, COMMIT is refused (blank, blank); TABLE ON, APPEND, REPLACE
    the parts, COMMIT lands; four rows with NULL parts (NULL, NULL and 100, NULL twice
    each) all land and VALIDATE reports 5 rows left out; REPLACE of a part to NULL and
    back to a held pair is refused; after a refused SQLSEL INSERT the next INSERT lands.
  - KEYS: 5 of 11 arms (T1, T2, T3 new), 14/14 guards (G14 now asserts the refused
    REPLACE and the kept value). Related specs and the curated suite give the same
    verdicts with the check on and off (curated 34/39; the 5 reds are cloud fixtures).
    A build without LMDB (`DOTTALK_INDEX_MODE=NONE`) passes KEYS the same way.
  - Not yet (K3 second part): APPEND BLANK with TABLE OFF, legacy INSERT/UPDATE,
    IMPORTSQL (whole import refused, T6), REPLACE ALL/BROWSE paths that bypass the
    funnel, and the DDL CREATE seed (T10, T11). Third part: K-h, APPEND stops minting
    into a blank UNIQUE field (T7). Open question for the owner: a blank N part and 0
    are different keys today (the raw bytes differ); xBase reads both as 0.
- 2026-12-23 PT, K3 second part: the older INSERT and UPDATE, IMPORTSQL and the DDL seed
  refuse a repeated key too. Same check, `dottalk::keys::check_writes()`.
  - Legacy `INSERT` (TABLE OFF, `cmd_sql_insert.cpp` `insert_one_row`): checked after the
    DEFAULT/REQUIRED step and before the append. Under TABLE ON the row is staged and COMMIT
    checks it (part one).
  - Legacy `UPDATE` (`cmd_sql_update.cpp`): it now finds the rows its WHERE picks first,
    checks them as one write (two picked rows set to one key also repeat), then writes them.
    Nothing is written when one repeats.
  - `IMPORTSQL` (`cmd_importsql.cpp`): every planned row is checked, against the stored
    rows and each other, before the first row is written; one repeat refuses the whole
    import (`IMPORT: REFUSED`). A refusal that names a record past the end of the table adds
    "(record N is a row of this import)".
  - `DDL CREATE ... SEED` (`cmd_ddl.cpp` `ddl_seed_key_repeat`): after the seed loads and
    the key is stamped, the composite PRIMARY key and each `keys` entry are checked; a repeat
    removes the new table (`DDL CREATE DBF: REFUSED -- 23000: the seed repeats primary key
    PK_KPTD (PLAYLIST, TRACK) = 1, 10 at records 1, 3; the new table was removed.`).
  - User values are put in stored form through the field store's own normalizer
    (`user_row`, `validate_and_normalize`) before their key bytes are made. A field the
    append mints when the write leaves it out (a SET UNIQUE FIELD field, SID) is not known
    yet, so a key with that part is not checked for that row (`mark_minted`).
  - A refused SQLSEL statement's message no longer also says the transaction is still
    open: the autocommit was rolled back (part one), so that advice was wrong.
  - Wording: DDL/DESCRIBE/SET UNIQUE now say `(repeats refused on write; APPEND not yet)`;
    VALIDATE's duplicate line says the rows were written before the key was checked, or
    by APPEND.
  - KEYS: 9 of 11 arms (T4, T5, T6, T10 new). DDL_PRIMARY_KEY DPK-T4 now sets TALK ON
    before its APPEND BLANK: APPEND prints "Appended blank record" only with TALK on, so the
    spec read red whenever an earlier spec or REGRESSION ... QUIET left TALK off (every
    Windows KEYS check since K1 reported it).
  - Still open: APPEND (TABLE OFF) is not checked and mints into a blank UNIQUE field
    (T7, K-h, part three); `indexes[].unique` stays metadata until K5 (T11); REPLACE ALL /
    BROWSE paths that write without the funnel; the ODBC driver and x64base_sqld (K4).
- 2026-12-23 PT, K3 third part: ruling K-h, and a plain APPEND is checked.
  - **K-h ("stop minting numbers into blank UNIQUE fields? Yes, only IDENTITY mints")**:
    `plan_registered_uniques` (`src/cli/row_key_plan.cpp`) numbers only the one-field
    PRIMARY key, which reads as PRIMARY + IDENTITY (K-b). A field marked only `SET UNIQUE
    FIELD <f> ON` stays blank on APPEND (before, APPEND wrote "1" into a blank C code).
    SID numbered by name is unchanged (DQ-0261 warns; it ends with the IDENTITY mark).
    `DOTTALK_UNIQUE_MINT=1` brings back numbering of every unique field.
    `minted_field_names()` names what an append numbers; IMPORTSQL's per-row choice and the
    key check's "not known yet" fields read it.
  - **Measured first, as K-h asked**: no table in `dottalkpp/data` outside `tmp/` carries a
    SYSRULEBIND; the scripts that mark a non-primary field `SET UNIQUE FIELD ... ON`
    (`key_metadata_regression.dts`, `rules_unique_copy_regression.dts`, the MCC canaries'
    BLDG, `pydottalk_shakedown.dts`) do not grade a number APPEND wrote into it. The specs
    that run in the cloud give the same verdicts with the old behaviour
    (`DOTTALK_KEY_CHECK=0 DOTTALK_UNIQUE_MINT=1`) and the new.
  - **Plain APPEND** (`append_support.cpp` `keys_allow_blank_rows`, called by APPEND BLANK,
    APPEND n and the raw appends, after the DEFAULT/REQUIRED step and before the lock):
    the new blank rows, with their DEFAULTs, are checked like any write. A blank part is a
    value, so on a table with a UNIQUE key the second blank row is refused:
    `APPEND: refused -- 23000: the write would repeat unique key UQ_PO_LINE (PO_ID, LINE_NO)
    = (blank), (blank), already held by record 5; nothing was written.` followed by
    `Use TABLE ON, APPEND, REPLACE the key fields, COMMIT, or SQLSEL INSERT with the
    values.` -- the trap the owner named on the blank card, now a refusal with its way out.
  - A key with a part the write mints is skipped for that row, and its index is then left
    stale (rebuilt at the next check) instead of re-stamped without the new row.
  - KEYS: 10 of 11 arms (T7 new), guard G15 (two plain APPEND BLANKs on KPU: one lands,
    one refused). Only T11 stays red (`indexes[].unique` is metadata until K5).
- 2026-12-23 PT, K3 fourth part: the write paths that went around the funnel.
  - **REPLACE ALL / REPLACE ... FOR** was already checked: each row goes through
    `replaceFieldStored`, so the row that would repeat is refused and the command stops
    there, saying how many rows were already written (`REPLACE: stopped at record 2: 23000:
    ...; 1 record(s) were already written.`). That is the existing REPLACE scope rule and
    FoxPro's; it is order dependent (two rows that swap a key refuse at the first). SQLSEL
    UPDATE checks all its rows as one write and has no such order.
  - **MULTIREP** (`cmd_replace_multi.cpp`, TABLE OFF) checks all its fields as one row
    before its single write, so a pair that changes together is judged on its new value.
    BROWSETUI (cli and tv) saves through MULTIREP. TABLE ON stages, and COMMIT checks.
  - **The browser SAVE** (`browse/browse_edit.cpp` `commit_staged`, used by SIMPLEBROWSER)
    checks the staged fields as one row; a refusal keeps the staged edits
    (`SAVE blocked: 23000: ...`). Proved by hand: a browser inside REGRESSION RUN reads the
    caller's script, so KEYS cannot drive it.
  - **IMPORT** (CSV) checks every row against the stored rows and each other in pass one,
    holding only each row's key fields; one repeat imports nothing.
  - Wording: DDL/DESCRIBE/SET UNIQUE now say `(repeats refused on write; ODBC not yet)`;
    VALIDATE's duplicate line names ODBC and the SQL server as the writers not checked yet.
  - KEYS: guards G16 (MULTIREP refused, then a free pair lands) and G18 (IMPORT of two rows
    that repeat each other writes nothing); 18/18 guards, 10 of 11 arms.
  - Still open: the ODBC driver and x64base_sqld (K4, needs the owner's go);
    `indexes[].unique` (K5, T11).
- 2026-12-23 PT, K4: the ODBC driver and x64base_sqld refuse a repeated key (owner,
  12-23 PT: "yes bring odbc totally up tp date").
  - The SQL core list (`cmake/X64baseSqlselCore.cmake`) now has `src/cli/key_index.cpp`
    and `src/cli/key_catalog_read.cpp`, the read side of the key catalog split out of
    `key_catalog.cpp` (the writer needs the identity layer and the DBF creator, which the
    driver does not have). COMMIT's key check is no longer `#if !defined(SQLSEL_CORE_ONLY)`.
  - Where the key index lives: LMDB when the build has it (`DOTTALK_HAS_XINDEX &&
    DOTTALK_WITH_INDEX`: the CLI's LMDB build, the lmdb driver, x64base_sqld). A build with
    the index layer but no LMDB (the nolmdb driver, `DOTTALK_INDEX_MODE=LEGACY`) used to
    name `LmdbBackend` anyway; it now reads the table and keeps each key's holders in
    memory per table and key, with the table's fingerprint. A passing write moves its keys
    in the copy; any other change to the table changes the fingerprint and the next write
    reads the table again. One copy per process, shared by its connections.
  - A COMMIT that applies its whole area now moves the keys in the index (or the copy)
    instead of leaving it stale, so the next write does not rebuild it.
  - The LMDB key index is built in ONE write transaction (`bulk_put`, LmdbBackend's own
    layout). `LmdbBackend::upsert` commits per call, and the first checked write on a
    1M-row table took 154 s.
  - Measured, cloud Linux, `bindings/odbc/tests/keys_test.cpp --bench` (INSERT through
    the session into a table with a two-field UNIQUE key):

        rows   flavor   first INSERT   next INSERTs   refused repeat
        100k   nolmdb       187 ms       1.0-1.2 ms        0.6 ms
        1M     nolmdb      2.1 s         1.4-2.0 ms        0.5 ms
        1M     lmdb        3.6 s         1.9-2.7 ms        0.8 ms   (154 s before bulk_put)

    The nolmdb copy of a 1M-row key held about 205 MB (peak resident set of the whole
    test). The first write after another program changed the table pays the read again.
  - `odbc_keys_test` (ctest `odbc_keys`, both flavors): K1 a repeated pair refused with
    23000 and nothing written, K2 a free pair lands, K3 an UPDATE onto a held pair refused,
    K4 a second connection sees the first one's row, K5 a write by another program is
    seen, K6 one INSERT of two rows that repeat each other refused, K7 NULL parts land.
    With `DOTTALK_KEY_CHECK=0` K1 fails, so the test reads the check.
  - Wording: DDL/DESCRIBE/SET UNIQUE say `(repeats refused on write)` again.
  - What else the CLI enforces on a write that the driver left out, measured from the
    `SQLSEL_CORE_ONLY` branches: nothing besides this check. The field rules, REQUIRED and
    DEFAULT (0.3.10) and primary-key minting were already in the core; the other branches
    are read-side (SET CASE, column copies, index-only MIN/MAX, order caches). Foreign keys
    are enforced nowhere yet (FK0 is test-only), and triggers have no user surface.
  - Not yet: a driver release (0.3.11) needs the owner's own yes. `indexes[].unique` (K5).
