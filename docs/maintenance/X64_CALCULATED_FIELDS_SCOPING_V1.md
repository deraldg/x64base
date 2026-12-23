---
title: Calculated (stored generated) fields for x64 -- plan for evaluation
status: review-needed
date: 2026-12-23 PT
owner: member.derald
lane: AIF-156 (keys and field rules)
related: docs/maintenance/X64_COMPOSITE_KEYS_SCOPING_V1.md (ruling K-k), docs/maintenance/FIELD_RULES_PER_DATABASE_SCOPING_V1.md (AIF-184)
---

# Calculated (stored generated) fields for x64 -- plan for evaluation

Asked by Derald on 2026-12-23 PT ("what about calculated keys?", then "go for
multi-field and calculated keys"). This is a plan, not code. Every ruling in
section 7 is his.

## 0. In plain words

A calculated field is a real field whose value the engine works out from a
formula over the same row, every time the row is written. Nobody types into it.
Because the value is stored, it can be indexed, searched and used as a part of a
key like any other field.

Example from our own data: Cascade's `PO_Lines.Line_Total` is
`GENERATED ALWAYS AS (Qty_Ordered * Unit_Price) STORED` in the SQLite original
(`dottalkpp/data/systems/cascade_erp/sqlite/x64base_mirror/schemas/PO_Lines.schema.json`,
`sqlite_sql`). The x64 copy carries it today as a plain `N(20,6)` that anyone can
overwrite with a wrong total.

Example of a "calculated key": a stored `EMAIL_KEY = UPPER(ALLTRIM(EMAIL))`
marked UNIQUE stops two sign-ups that differ only in capitals. This is how
PostgreSQL, MySQL, SQLite and SQL Server all answer "a key on an expression"
for a declared key, and it is why this plan comes instead of VFP-style
expression tags (ruling K-k of the keys plan parks those).

## 1. What already exists (prior art)

In the tree:

- **CALCWRITE** (`src/cli/cmd_calcwrite.cpp`): evaluates an expression against
  the current record and writes the result into a field, with type
  normalization, validation, memo conversion, table-buffer semantics and index
  upkeep. It is the write half of a calculated field, run by hand.
- **The compiled field-call evaluator** (DQ-0211, `src/cli/expr/value_eval.cpp`,
  `field_calls_are_pure`): an expression over fields is compiled once and
  evaluated per row; the purity check already tells a deterministic call from
  one that is not.
- **Field rules per database** (AIF-184, SYSRULE / SYSRULEBIND in
  `<db>/schemas`): the database's own catalog of per-field rules, sealed into a
  minidb, inherited downward. A formula is one more per-field fact of the same
  kind.
- **The x64 header field flags** (`include/xbase_64.hpp`): PRIMARY and NULLABLE
  today; readers fail closed on an unknown bit, so a new bit makes an older
  binary refuse the table instead of writing a wrong value into it.
- **The write funnel** (`xbase::cli::replaceFieldStored`, field_constraints)
  and the commit points listed in the keys plan, section 4: the same places a
  computed value must be refreshed.
- **The metadata harvest** already reads SQLite generated columns (DDICT DIFF
  COPY, `table_xinfo`), so a copy that loses `GENERATED` can be reported.
- **The numeric write gate** (2026-12-08): refuses a value that overflows the
  declared width and refuses a whole bulk operation up front.

Outside:

- SQL:2003 generated columns, `GENERATED ALWAYS AS (expr) STORED`.
- PostgreSQL 12+ (stored only), MySQL 5.7+ (virtual and stored), SQLite 3.31+
  (virtual and stored), SQL Server computed columns (`PERSISTED`), Oracle
  virtual columns. All of them allow an index on a stored (or deterministic)
  generated column, and all forbid writing one directly.
- Visual FoxPro had no generated fields; it had field DEFAULT values and field
  RULES in the database container, which is the shape AIF-184 already follows.

What is missing: nothing declares a formula on a field, nothing refuses a direct
write to such a field, and nothing refreshes it when its inputs change.

## 2. Options

- **A. Stored generated fields (recommended).** The value is computed on write
  and stored. Indexable, a valid key part, readable by every client (ODBC, VFP
  readers of the bytes) with no evaluator.
- **B. Virtual fields.** Computed on read, not stored. Saves bytes, but cannot
  be in a CDX/LMDB tag or a key without an expression index, and every reader
  needs the evaluator. Later, if wanted.
- **C. Expression tags (VFP).** An index on `UPPER(LAST)+STR(ID,10)` with no
  field behind it. Parked by K-k: other programs see only a string and cannot
  tell which fields form the key, and every index builder must run the formula.

## 3. Design sketch for option A

- **Declaration.** DDL `schema_json_v1` field gains
  `"generated": {"expr": "Qty_Ordered * Unit_Price", "stored": true}`. A
  command form (`SET FIELD <f> GENERATED AS <expr>`) comes after DDL.
- **Where it lives.** A new x64 header field flag `GENERATED` marks the field
  (so the table itself says "do not write this" even outside its database, and
  older binaries refuse it). The formula text lives in the database catalog
  beside the field rules (a column on SYSRULEBIND or a small SYSCALC table;
  recommended since 2026-12-23: SYSCALC, the same pattern as the UNIQUE keys'
  SYSKEY/SYSKEYFLD, so SYSRULEBIND stays one row per value rule),
  sealed into a minidb with them. Opened without its database, a generated
  field is read-only and says why.
- **Allowed formulas.** Deterministic only: fields of the same row, literals,
  and pure functions (the DQ-0211 purity check). Refused: DATE(), TIME(),
  RECNO(), random, other tables, other generated fields that form a cycle.
  Generated fields may use earlier generated fields; order is resolved once.
- **Writes.** A direct write (REPLACE, CALCWRITE, SQLSEL INSERT/UPDATE naming
  it, BROWSE, ODBC) is refused with SQLSTATE 428C9 (the PostgreSQL / DB2 code
  for writing a generated column). INSERT may name it only as DEFAULT.
- **Refresh.** At each commit point, before the key check (K3): compute every
  generated field from the row image, normalize as CALCWRITE does, and refuse
  the write if the result does not fit. One function, called where
  `check_keys()` will be called, so the two can never disagree about which row
  image is committed.
- **Backfill.** Declaring on a table with rows computes every row in one pass
  through the block layer, and refuses the declaration if any row fails.
- **NULL.** The result follows the evaluator: a NULL input gives NULL if the
  field is nullable, otherwise the declaration is refused when any row would
  be NULL.
- **Index and key part.** A generated field is an ordinary field to the index
  builders and to `primary_key` / `keys[]`. A key over `EMAIL_KEY` is exactly a
  multi-field key with N = 1.

## 4. Phases

| Phase | What | Touches | Needs OK as |
|---|---|---|---|
| G0 | Spec first, test-only: Line_Total stays correct after REPLACE of an input, direct write refused, INSERT computes it, DDL declares it, purity refusal. Expected-red arms, ratchet constant. | tests, spec registry | plan go |
| G1 | Declare and report: DDL `generated`, header flag, catalog column, DESCRIBE / DDICT / harvest show the formula, ODBC reports the column read-only (SQLColAttribute SQL_DESC_UPDATABLE = SQL_ATTR_READONLY) | header (**core**), cmd_ddl, rules catalog, describe, driver | core |
| G2 | Compute on write at the commit points; refuse direct writes; backfill | write funnel, commit core (**core**) | core |
| G3 | Clients and data: Cascade Line_Total declared generated; DIFF COPY shows it carried; XWP marks it read-only | data, sqld, ddict | data go |
| G4 | Docs: manual pages, dev chapter, credits | docs | site review |

Rough size: G0 S, G1 M, G2 M, G3 S, G4 S. G2 should land after keys K3 so the
refresh and the key check share one commit hook.

## 5. Effect on each surface

- **ODBC**: the column is reported read-only; a write fails with 428C9.
- **SQLSEL**: INSERT computes it; UPDATE of an input recomputes it; a WHERE on
  it can use its tag like any field.
- **IMPORTSQL / COPY / SORT**: a source column mapped to a generated field is
  refused unless the mapping says to ignore it; the value is computed.
- **Field rules (AIF-184)**: a formula is a rule kind; inheritance downward is
  the same.
- **Keys (K-plan)**: no change to the key design; a generated field is a field.

## 6. Dependencies for the other planned lanes

- **Foreign keys** need the multi-field key object (a foreign key names a
  parent key, possibly composite, by its parts in KEY_SEQ order) and the same
  commit hook. A generated field can be a foreign-key part.
- **Required and default values**: DEFAULT is applied at the same commit point,
  before generated fields are computed (a default can feed a formula; a formula
  never feeds a default). REQUIRED is checked after.
- **One commit hook, one order** (agreed with the foreign-key and required/default
  plan, 2026-12-23 PT): 1 DEFAULT, 2 IDENTITY numbering (a blank IDENTITY field
  gets its number), 3 generated fields, 4 REQUIRED and value rules, 5 keys
  (`check_keys`), 6 foreign keys. IDENTITY comes before the formulas so a formula
  may read the row's own number; keys come after them so a generated field can be
  a key part.

## 7. Rulings for Derald

| # | Question | Recommendation |
|---|---|---|
| G-a | Stored, virtual or both? | Stored now (option A); virtual later only if wanted |
| G-b | Where does the formula live? | Header flag GENERATED (fail closed in old binaries) + formula text in a SYSCALC table in the database catalog, beside SYSRULEBIND and SYSKEY |
| G-c | Which formulas are allowed? | Deterministic only: same-row fields, literals, pure functions; no date/time/RECNO/other tables; no cycles |
| G-d | What happens to a direct write? | Refused, SQLSTATE 428C9; INSERT may name it only as DEFAULT |
| G-e | When is it computed? | At every commit point, in the same hook as the key check, before it |
| G-f | Declaring on a table that has rows? | Backfill in one pass; refuse the declaration if any row fails |
| G-g | Order with keys? | G2 after keys K3, sharing one commit hook |
| G-h | First real use? | Cascade PO_Lines / SO_Lines Line_Total, then an UPPER(EMAIL) key example in the manual |
| G-i | May a generated field be part of a key? | UNIQUE and FOREIGN KEY parts yes; PRIMARY KEY parts no (its value changes when its inputs change, and a primary key is never edited) |

Ruled 2026-12-23 PT (Derald, "I accept al of those reccomendatons, I agree, keep primary keys simple for now"): G-i as recommended. A DDL schema or key declaration naming a generated field in `primary_key` is refused at declaration; UNIQUE keys and foreign keys may name one. Code for generated fields still needs its own go (G0 onwards).

## 8. Credits

- SQL:2003 generated columns (ISO/IEC 9075).
- PostgreSQL Global Development Group (generated columns, PostgreSQL 12), MySQL
  (Oracle), SQLite (D. Richard Hipp and team, 3.31), Microsoft SQL Server
  computed columns, Oracle virtual columns.
- Fox Software / Microsoft Visual FoxPro for the database-container field rules
  and defaults that AIF-184 follows.
- Cascade ERP schema (house) and its SQLite original for the worked example.
