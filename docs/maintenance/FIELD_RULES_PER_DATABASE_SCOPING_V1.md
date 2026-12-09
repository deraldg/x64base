# Field Rules per Database -- Scoping V1 (AIF-184)

Status: RULED 2026-12-08 (owner: "all approved, proceed"); build in phases (section 7).
Owner: `member.derald`. Steward: `member.ai.claude.cowork`.
Claim: `coordination/aif/AIF-184.claim` (run `CLAUDE-20261208-RULES`).
Written 2026-12-08 from a read-only survey on the Windows host (`D:\code\ccode`,
branch `development`, head `ad6aa8f87`). Every "measured" line below names what
was read; nothing was built or run against the engine for this document.

## 0. Agnostic-planner contract

This plan assumes no session memory. A reader with no context should be able to
execute it from the tree alone. Section 1 is what is already decided and must
not be re-litigated; section 9 is what is proposed and waits for the owner.

## 1. Decisions already made

1. **Rules are scoped by DATABASE, not by saved workspace.** Owner, 2026-12-08,
   in reply to the question "scoped by database (recommended) or by saved
   workspace?": "database". The reason given with the question: one DBF can be
   open in several workspaces at once (`college` and `mcc` both open
   `dbf\x64\STUDENTS.DBF`), so per-workspace rules would make one row valid in
   one workspace and refused in another.
2. **PRIMARY lives in the x64 header, and already travels with the table.**
   R139 (owner 2026-09-06) first ruled a catalog table. The next day the
   designation moved into the self-describing x64 header instead
   (`364a59e77`, AIF-156: `X64_FIELD_FLAG_PRIMARY` in the field metadata,
   written by `DbArea::setFieldPrimaryDurable`, `include/xbase.hpp:345`;
   restart proof `bb1012dd9`). R142 (owner 2026-09-09) then ruled that the key
   declaration TRAVELS WITH THE TABLE where the destination can carry it --
   "it inherits if measurable". So a PRIMARY key already rides inside a MINIDB
   container's table bytes. CORRECTION: the first version of this document
   (same day) called R139 "ruled, never built" and put PRIMARY in SYSRULEBIND;
   that missed the header move. UNIQUE-without-PRIMARY has no header flag and
   still lives only in process memory and posture KEY lines.
6. **Rules must be saved inside MINIDB containers** (owner 2026-12-08: "we will
   need to save the rules to minidb containers too"), and the owner accepted
   every proposed ruling EXCEPT those touched by MINIDB and by "the concept of
   encapsulation and inheritance". Section 5.9 and the revised rulings in
   section 9 answer that.
7. **Owner accepted unchanged (2026-12-08):** R-a, R-e, R-g, R-j, R-k (see
   section 9). R-e is read as untouched by MINIDB: it is only the text form.
3. **PRIMARY semantics** (AIF-156, owner 2026-09-06): a primary key is never
   edited, never reused, and minted on creation. Enforcement is field identity
   (one comparison), not an index probe. Already built in
   `field_constraints.cpp` (`c.primary` refusal). This lane stores the
   declaration; it does not change the semantics.
4. **Retiring the hidden name catalog belongs to THIS lane** (coordinator,
   2026-12-08), not to the Chinook import/index thread, which keeps its own
   files and its F3 workaround until this lane ships.
5. **The house pattern for engine catalogs is an ordinary x64 table** with
   attribution and a supersede chain (`WORKSPACES.dbf`, the identity `SYS*`
   tables). R139 named it as the model.
8. **Derivation runs downward only** (R1), and **a composition inherits
   durability, it never confers it** (R135). Rule inheritance below follows
   both: definitions flow from an enclosing database down to the databases
   inside it, never up.

## 2. What exists today (measured)

| Piece | Where | What it does | Scope |
|---|---|---|---|
| Hidden name catalog | `src/cli/field_constraints.cpp:110` `bootstrap_constraint_for_name` | GPA 0..4; AGE, DRIVER_AGE >= 16; STATUS in A,I,S; PRICE, AMOUNT, BALANCE >= 0; STATE `^[A-Z][A-Z]$`. Keyed on bare field name. | Every table everywhere |
| File rule catalog | `src/cli/rule_catalog.cpp` | `schemas/rules.meta` holds `[RULE name]` sections (REQUIRED, MIN, MAX, ENUM/IN, PATTERN, MESSAGE, DEFAULT, UNIQUE, PRIMARY; TYPE accepted and ignored). `schemas/tables/<TABLE>.rules` holds `[TABLE T]` and `FIELD=RULE`. | The first `SCHEMAS`/`schemas` folder found walking up from the DBF's folder: in effect, per database folder |
| Precedence | `field_constraints.cpp:277-278` | File binding first; hidden catalog only when no file binding. PRIMARY merges on top (third source). | |
| Bindings on disk | `dottalkpp/data/schemas/tables/STUDENTS.rules`; `dottalkpp/data/systems/chinook/schemas/tables/CUSTOMER.rules` (untracked, Chinook thread) | STUDENTS: SID, GPA, GENDER, MAJOR, EMAIL. Chinook: CUSTOMER.STATE freed from the hidden STATE pattern (README finding F3). | |
| Duplicate catalog | `dottalkpp/data/meta/rules.meta` | Byte-for-byte copy of `schemas/rules.meta`. Nothing reads it (the resolver looks for `SCHEMAS`). | Dead |
| RULE command | `src/cli/cmd_rule.cpp` | STATUS, SHOW, LIST, PATHS, USAGE. Read-only by its own contract. | |
| Posture KEY lines | `src/cli/cmd_workspace.cpp:2402` | WORKSPACE SAVE writes `KEY <table> <field> UNIQUE|PRIMARY`; LOAD replays them into `unique_reg`. | Per saved workspace |
| Key registry | `include/cli/unique_registry.hpp` | Process-local map; dies with the shell. Holds UNIQUE; PRIMARY is read from the header. | Per process |
| PRIMARY header flag | `include/xbase_64.hpp:275` `X64_FIELD_FLAG_PRIMARY`; `DbArea::setFieldPrimaryDurable` | Durable PRIMARY designation inside the x64 field metadata (AIF-156, `364a59e77`). x64 flavour only. | Per table, travels with the file |
| MINIDB 1 container | writer `build_minidb_container` `src/cli/cmd_workspace.cpp:3301`; scanner `include/dottalk/minidb.hpp`; hydrate `include/dottalk/minidb_hydrate.hpp` | `MINIDB 1` / `POSTURE <len>` / `FILE <len> <relpath>` ... / `END`. Carries the posture plus the BYTES of every in-scope table, its active index (`indexes/...`) and its memo sidecar. Paths relative, so the payload is location-free. Hydrated into the RAM VFS by `WORKSPACE LOAD <name> MEMO RAM`. Does NOT carry anything from `schemas/`: no rule files today. | Per saved image |
| Data-dictionary plans | `docs/datadict/packages/DD-011_*`, `DD-012_*` | Report-only maps of this contract; proposed DD_RULE, DD_RULE_BINDING, DD_RULE_PROPERTY. | Paper |
| JSON schema range | `src/schemas/students.schema.json` | `GPA range min 0 max 4` for DDL VALIDATE. Not read by the constraint layer. | DDL only |
| `SYSFLDDIC` | `dottalkpp/data/metadata/SYSFLDDIC.dbf`, `src/meta/metacollect.cpp` | Field dictionary for the engine's own help metadata. Not a constraint store; not a fit. | Engine metadata |

**Read cost.** `rule_catalog::constraint_for_field` opens and parses both files
on every call, i.e. once per field write. No cache.

**Enforcement choke points.** `cli::replaceFieldStored` (via `gate` in
`src/cli/xbase_cli_write.cpp:83`) and `src/cli/sqlsel_statement.cpp:5504`
(the SQL path, which ODBC uses). `validate_current_record_constraints` (APPEND
finalization) has NO caller, so REQUIRED and DEFAULT are not applied at APPEND.

**Rules disappear inside a hydrated MINIDB today.** Two reasons, both read
from source: the container carries no `schemas/` member, and
`find_schemas_dir_for_area` walks the REAL filesystem with `fs::is_directory`,
which cannot see the RAM VFS a hydrated table lives in. So a table loaded
`MEMO RAM` gets either no rules or whatever `schemas` the walk happens to find
on disk above the mount directory. Not measured at runtime; a P0 marker should
pin it.

**No spec covers RULE** (grep of `specs`, `tests`, `cmd_regression*.cpp` and
`dottalkpp/scripts` for RULE verbs and the hidden-catalog messages: none).

## 3. Blast radius of the hidden catalog (measured 2026-12-08)

Every `.dbf` under `dottalkpp/data`, read with `tools/fullstack_docs/dbfread.py`
(case-folded paths de-duplicated), checked for the eight trigger names:

- **182 tables** carry at least one trigger field. STATUS 142, GPA 22, STATE 13,
  AMOUNT 11, BALANCE 4, PRICE 3. **AGE and DRIVER_AGE: zero tables.**
- Biggest groups: `metadata/identity` 25, `dbf/cascade_dbf` 20,
  `systems/cascade_erp` 20, `dbf/sandbox` 17, `metadata` 7, `dbf/x64` 6.
- **The engine's own catalogs are inside the radius.** `SYSUSER.STATUS` holds
  `0` on all 18 rows and `SYSPROOF.STATE` holds values such as
  `runtime_observed`. Both violate the hidden rules, so those rows were written
  by paths that do not pass the choke point. A CLI REPLACE on either field would
  be refused today.
- **College (`dbf/x64`).** STUDENTS has GPA (already bound by STUDENTS.rules)
  and has NO AGE and NO STATUS field. The college table the hidden catalog
  actually governs is **ENROLL.STATUS** (686 rows, all `A`).
  Correction to the 2026-12-08 summary in the project chat, which said
  "STUDENTS's AGE and STATUS": the seeding target is ENROLL.STATUS.
- **cascade_erp ships `schema/` (singular).** The resolver looks for
  `schemas`/`SCHEMAS`, so cascade cannot carry its own rules today; it would
  fall through to `dottalkpp/data/schemas`.

**Documents that promise the hidden behaviour** and must change when it is
retired: `docs/manuals/user/odbc.md` ("some field names carry rules on every
table", around line 244), `bindings/odbc/RELEASE_NOTES.md:327`,
`docs/maintenance/X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md:1399`.

## 4. What is missing for the goal

1. Authoring from the engine (RULE has no write verbs).
2. Value overrides on a binding (AGE 16 in one database and 18 in another means
   two named rules today).
3. A catalog that is an x64 table (history, attribution, SQLSEL/ODBC visible).
4. Caching.
5. A durable home for UNIQUE (PRIMARY already has one, in the header).
6. Spec coverage.
7. A clean retirement of the hidden catalog.
8. Rules inside MINIDB containers, sealed with the tables they govern.
9. Inheritance: a database inside another cannot reuse its parent's named
   rules today (the walk-up stops at the first `schemas` it finds).

## 5. Design

### 5.1 What a "database" is

The folder that owns a `schemas` folder, found by the SAME walk-up the resolver
uses today (`find_schemas_dir_for_area`). `dottalkpp/data` is one database;
each `systems/<name>` with its own `schemas` is another. No new concept and no
new resolver. (R-a asks whether to accept `schema/` too, for cascade.)

### 5.2 The two tables

Both x64 DBFs, created on first write by the engine, never hand-made.
Location proposed in R-b: `<db>/schemas/SYSRULE.dbf` and
`<db>/schemas/SYSRULEBIND.dbf`, beside the text files they replace.

`SYSRULE` -- one row per named rule.

| Field | Type | Meaning |
|---|---|---|
| RULE_ID | N(10) | PRIMARY, minted |
| RULE_NAME | C(32) | upper-case, unique among ACTIVE rows |
| REQUIRED | L | |
| MIN_VAL | C(40) | string, interpreted by field type as today |
| MAX_VAL | C(40) | |
| ENUM_VALS | M | comma list |
| PATTERN | C(254) | regex, or the `basic-email` token |
| DEFAULT_VAL | C(40) | |
| MESSAGE | C(120) | |
| ACTIVE | L | supersede chain: a change writes a new row and clears ACTIVE on the old |
| VER_AT | T | UTC (T-field ruling 2026-12-04) |
| BY_MEMBER | C(40) | who changed it |
| DESCR | C(120) | |

`SYSRULEBIND` -- one row per bound field.

| Field | Type | Meaning |
|---|---|---|
| BIND_ID | N(10) | PRIMARY, minted |
| TABLE_NAME | C(64) | upper-case logical table name, as `table_name_upper` resolves it today |
| FIELD_NAME | C(32) | upper-case |
| RULE_NAME | C(32) | may be blank: a binding can carry only overrides and/or the UNIQUE flag |
| MIN_VAL, MAX_VAL, ENUM_VALS, PATTERN, MESSAGE, REQUIRED_OVR | as above | overrides; blank means inherit, `-` clears (R-d) |
| UNIQUE_FLG | L | UNIQUE-without-PRIMARY declaration (no header flag exists for it) |
| ACTIVE, VER_AT, BY_MEMBER | | as SYSRULE |

SYSRULE also gets `ORIGIN C(254)`: blank for a rule defined here, or the
database it was copied from when a MINIDB save or a COPY flattened an inherited
definition in (5.9). It is provenance, never consulted for resolution.

Effective constraint for a field, nearest first (R-d, R-m):
1. the binding's own overrides;
2. the rule it names, as defined in this database;
3. else the same name as defined in the nearest ENCLOSING database (5.9);
4. PRIMARY from the x64 header, merged on top as today.
One field, one ACTIVE binding.

### 5.3 Keys

PRIMARY is already durable in the x64 header (section 1 item 2) and is NOT
stored in SYSRULEBIND: a second home for it would be a second authority (R5).
`SET UNIQUE FIELD <f> ON` writes `UNIQUE_FLG` on the binding. Posture KEY lines
stay readable for old postures but stop being written; on LOAD the header wins
for PRIMARY, the catalog wins for UNIQUE, and any disagreement with a KEY line
is reported (R-f).

### 5.4 Workspaces

Given ruling 1, a posture carries no rule values. The `RULESET` posture line
floated on 2026-12-08 is **not proposed for build** (R-g): with database scope
there is nothing for it to select yet.

### 5.5 Verbs

```
RULE DEFINE <name> [MIN v] [MAX v] [ENUM a,b,c] [PATTERN re] [DEFAULT v]
                   [REQUIRED ON|OFF] [MESSAGE text]
RULE DROP   <name>                       && refused while a binding uses it
RULE BIND   <table>.<field> [TO <name>] [MIN v] [MAX v] [ENUM ...] [PATTERN ...] [MESSAGE ...]
RULE UNBIND <table>.<field>
RULE IMPORT [<schemas dir>]              && rules.meta + tables/*.rules -> tables
RULE EXPORT [<schemas dir>]              && tables -> text, for git and bundles
RULE SHOW / LIST / STATUS / PATHS        && unchanged, plus a SOURCE column:
                                         && CATALOG | FILE | BOOTSTRAP | PRIMARY
```

Text grammar gains one optional form so EXPORT is lossless:
`AGE=AGE_RANGE MIN=18 MAX=99` in a `.rules` file (R-e). MESSAGE is free text to
end of line, so it must be the last token on a RULE line.

### 5.6 Precedence and transition

1. If the database has SYSRULEBIND: it is the only source of bindings (plus
   PRIMARY from the header); rule names resolve through 5.2's chain.
2. Else, if it has the text files: read them, as today (keeps Chinook and any
   bundle working with no migration step).
3. Else: the hidden catalog, until phase 4 deletes it.

R-c asks whether text files stay a runtime source after IMPORT or become seed
only.

### 5.7 Caching

Resolve every field's effective constraint once at USE and keep the vector on
the area. Invalidate in-process on RULE DEFINE/BIND/UNBIND/DROP/IMPORT and SET
UNIQUE. Cross-process (`dottalk_bbsd`, the ODBC driver's host process) needs a
cheap staleness check: compare SYSRULEBIND's header last-update and record count
at statement start, re-resolve on change (R-h). The current per-write file parse
goes away. A hydrated MINIDB checks its RAM copies the same way; another process
cannot see that RAM VFS at all, so no cross-process question arises for it. A
change to a PARENT database's definition reaches a child on the child's next
freshness check, because the check covers every catalog in the resolution chain.

### 5.8 Seeding and retirement

- `RULE IMPORT` on `dottalkpp/data` (STUDENTS.rules) and `systems/chinook`.
- Add one college binding the hidden catalog supplies today:
  `ENROLL.STATUS` -> a `STATUS_AIS` rule, ENUM `A,I,S` (R-i, RULED: keep as
  is). The letters' meaning is NOT known; the owner's guess is Admitted,
  Inactive, Suspended. Record it as provisional in DESCR, e.g.
  "A,I,S kept from the old hidden rule; meaning provisional (owner guess
  2026-12-08: Admitted, Inactive, Suspended)", and keep MESSAGE to the fact:
  "STATUS must be one of A, I, S".
- Delete `bootstrap_constraint_for_name`. The 182-table radius then drops to
  what is explicitly bound. Nothing else is re-bound by default (R-j), because
  on the measured evidence the hidden rules are WRONG for most of those tables
  (SYSUSER, SYSPROOF, Chinook) rather than protecting them.
- Delete the dead `dottalkpp/data/meta/rules.meta` (R-k).
- Update the three documents in section 3.

### 5.9 MINIDB containers: encapsulation and inheritance

**Encapsulation: a MINIDB is a database, so it carries its own rules.**
At `WORKSPACE SAVE <name> MEMO MINIDB`, `build_minidb_container` adds two
members beside the tables: `schemas/SYSRULE.dbf` and `schemas/SYSRULEBIND.dbf`.
They are DERIVED at save, not byte copies, because the source catalog covers
tables outside the save scope:
- every ACTIVE binding for an in-scope table;
- every rule those bindings name, FLATTENED: a definition inherited from an
  enclosing database is copied in, with `ORIGIN` naming where it came from;
- no history (R-l): the supersede chain stays in the source database.

The posture needs no new line; the members are found by path. Old loaders skip
nothing they need to read, since a container without these members is a
container with no rules, exactly as today.

**Sealed on load.** After `LOAD ... MEMO RAM`, the carried pair is the ONLY rule
source for the container's tables: nothing from the disk database it was saved
from, and nothing from the database it is loaded into (R-n). That is what makes
a container portable and reproducible. Edits made while hydrated go to the RAM
copies and persist through the next `SAVE ... MINIDB` or `WRITEBACK`, like any
member table.

**Resolver change.** `find_schemas_dir_for_area` must consult the RAM VFS
(`xbase::ramfs`) for a table that lives there, resolving `schemas/` under the
hydration root, and must NOT walk on to the real disk above the mount.

**Inheritance on disk: definitions flow down, bindings never do (R-m).**
Databases nest by folder: `dottalkpp/data` encloses `systems/chinook`. The
walk-up keeps going past the first `schemas` to collect named rule DEFINITIONS
from every enclosing database, nearest first. A child may shadow a parent's
rule by defining the same name. BINDINGS never inherit: a binding names a table
in its own database. Downward only (R1): a parent never sees a child's rules.
Example: Chinook could bind `EMPLOYEE.STATE` to a parent-defined free-text rule
without copying it, and a parent change reaches it.

**Nested containers.** A MINIDB stored in a memo of another database's table is
a snapshot taken at save. It does not inherit live from the database that hosts
the memo; it carries the flattened copy instead. That is R135 applied: a
composition inherits durability, it never confers it, so the container must not
depend on a host that may change or vanish.

**Copies (R-o, following R142 "it inherits if measurable").** `COPY TO`,
`SORT TO` and `IMPORT` into another database carry the source table's bindings
into the destination's catalog, flattening any rule not visible there, and
report what was carried. A destination that resolves to no database with a
`schemas` folder cannot carry them; that is a DEMOTION and is refused by default,
with an explicit clause to proceed without rules (syntax not ruled, as in R142).

## 6. Out of scope (named so nobody assumes it)

- UNIQUE-without-PRIMARY enforcement (needs an index probe; AIF-156 left it out).
- Wiring `validate_current_record_constraints` into APPEND (REQUIRED/DEFAULT at
  append). Worth its own row; it is a write-path change.
- Cross-field and cross-table rules (foreign keys, `END_DT >= START_DT`).
- Carrying value rules (MIN, MAX, ENUM, PATTERN) inside the DBF header. Only
  PRIMARY lives there; the header has no room for rule text and a format
  change touches every reader.

## 7. Phases

| Phase | Work | Touches | Gate |
|---|---|---|---|
| P0 | Spec `RULES_DB` capturing TODAY: file binding wins, hidden catalog fallback, Chinook F3 shape, RULE SHOW output, and what a `MEMO RAM` table resolves to (expected: no rules or the wrong ones). Green on current build. | specs only | owner go |
| P1 | SYSRULE/SYSRULEBIND creation, IMPORT, EXPORT, the read path with USE-time cache, precedence 5.6, definition inheritance down the folder tree (R-m). Hidden catalog still present. | `rule_catalog.*`, `cmd_rule.cpp`, `field_constraints.cpp` (lookup order only) | P0 green |
| P2 | DEFINE/DROP/BIND/UNBIND verbs with usage contracts. | `cmd_rule.cpp` | P1 |
| P3 | MINIDB: derived rule members at save, sealed resolution after hydrate, VFS-aware resolver (5.9). | `cmd_workspace.cpp` (`build_minidb_container`), `minidb_hydrate.hpp`, `rule_catalog.cpp` | P1; MINIDB home lane AIF-070, hydration code cites AIF-120 |
| P4 | UNIQUE_FLG, SET UNIQUE writes the catalog (catalog databases only, ruling A), posture KEY lines yield to the catalog; COPY/SORT carry bindings (R-o), WITHOUT RULES for a copy into no database. | `unique_registry.*`, `cmd_workspace.cpp`, `cmd_set*`, the R142 disposition function | owner go |
| P5 | Seed ENROLL.STATUS, delete the hidden catalog, flip P0's markers, update ODBC docs and release notes. | `field_constraints.cpp`, docs | owner go; coordinate with the Chinook thread |

None of P1-P5 touches `src/xbase`.

### 7.1 Build status (2026-12-08, Windows host, MSVC Release)

- **P0 built.** `RULES_DB` (`rules_db_regression.dts`) 10/10 over
  `systems/rules_fixture`. The `MEMO RAM` probe was left to P3, where the
  resolver becomes ramfs-aware.
- **P1 + P2 built.** `src/cli/rule_catalog.*` (read path, chain, stamp cache),
  `src/cli/rule_catalog_write.*` (CLI only: the ODBC driver compiles
  `rule_catalog.cpp` and must not pull in the writer), `src/cli/cmd_rule.cpp`
  (STATUS/SHOW/LIST/PATHS/IMPORT/EXPORT/DEFINE/DROP/BIND/UNBIND).
  `field_constraints.cpp` was not changed: its existing lookup already calls
  the resolver, which now returns nothing for an unbound field so the hidden
  catalog still answers (P5 retires it). `RULES_CATALOG`
  (`rules_catalog_regression.dts`) 12/12, with a child database under the
  fixture for inheritance and shadowing.
- **Measured green:** both specs; `REGRESSION CURATED SUITE` 39 passed, 0
  failed; CTest 52/52; `build\odbc-check` driver build and its 5 tests;
  `check_field_write_callers.py` (with an EXEMPT_FILES entry for the
  supersede chain in `rule_catalog_write.cpp`) and `check_append_callers.py`.
- **Known weakness:** RC_T12 checks that `tmp/rules_catalog_export/tables/RLA.rules`
  exists, and `tmp/` is not cleared between runs, so a stale file from an
  earlier run would satisfy it. The script language has no file delete or
  file read; the EXPORT line's "N written" count shows a real rewrite in the
  transcript.
- **Found in passing:** `COUNT FOR <cond> TO <var>` is refused ("unexpected
  input after the end of the expression: 'TO'"), and the following marker
  `? "X:" + (nOld >= 3)` over the never-assigned variable printed `.T.` rather
  than erroring. The spec no longer uses either; the undefined-variable
  comparison is worth its own look.
- **P3 built (2026-12-08, Windows host, MSVC Release).**
  - Save: `build_minidb_container` adds `schemas/SYSRULE.dbf` and
    `schemas/SYSRULEBIND.dbf` when any in-scope table has a binding. They are
    derived by `write::derive_flat_catalog` into a scratch folder with the
    ordinary writer and carried as bytes, so a container catalog is a disk
    catalog. A rule inherited from an enclosing database is copied in with
    ORIGIN naming its folder. No binding in scope means no members, exactly as
    before. The save prints `RULES: carrying N rule(s), M binding(s)`.
  - Load: hydration drops any earlier RAM pair first (ramfs `open(create)`
    does not truncate), then the container's members land in the VFS.
  - Disk-sourced RAM hydration (a posture-only `LOAD ... MEMO RAM`) now carries
    the same derived pair. Before P3 a RAM table walked up out of the mount
    (`data/ram` exists on disk) and got the data root's rules.
  - Resolver: a RAM table's chain is SEALED at the mount root. RAM catalogs are
    read through a read-write handle (the VFS refuses read-only opens), and the
    cache stamp uses VFS size (no mtime in the VFS).
  - `RULE BIND` and the other writers work on a RAM catalog.
  - Spec `RULES_MINIDB` 6/6. `RULES_DB` and `RULES_CATALOG` still green;
    curated suite 39/0; CTest 52/52; ODBC driver build and 5 tests; both
    write-path gates. Workspace specs WORKSPACE_V3, _RAM, _SESSION, _WRITEBACK,
    _SCOPE, SQLSEL_WORKSPACE and CNX_VDISK pass; WORKSPACE_MINIDB is ungraded
    and printed all four DB_ markers .T.
    WORKSPACE_MEMO fails on `WM_G1`, an assertion graded by another session's
    uncommitted `WorkspacePersistenceV1` grader (INDEX ON leaves the pointer
    off SO_ID 6); nothing on that path reads rules.
- **Not done in P3, by decision:** `WORKSPACE WRITEBACK` does not write a RAM
  rule edit back. It writes open areas only, and writing a flattened catalog
  over the source database would erase its history and inheritance. A RAM edit
  persists only through the next `SAVE ... MINIDB`. Co-resident hydrations
  share one RAM `schemas/`; the latest hydration's pair wins and the load says
  so.
- **Found in passing (not this lane's):** `minidb::materialize` writes VFS
  members with `ramfs::open(create)`, which does not truncate, so re-hydrating
  a smaller table image over a larger one keeps the old tail bytes.
- **Residue from building P3:** the spec was first registered without
  `mints_catalog`, so four early runs wrote `rules_minidb` and `rules_posture`
  rows into the production `data/workspaces/WORKSPACES.dbf` (8 rows). The flag
  is set now and later runs land in `tmp/wscat_run_*`. The rows are left for
  the owner to retire (`WORKSPACE DELETE rules_minidb`, `WORKSPACE DELETE
  rules_posture`); that file is not part of any AIF-184 commit.
- **P4 built (2026-12-09 UTC, Windows host, MSVC Release).**
  - Ruling A (owner, 2026-12-09): an ordinary command writes rules only into a
    database that already keeps SYSRULE/SYSRULEBIND. A database whose rules are
    still text files is left alone, so no canary over the data root changes a
    tracked file. Option C, converting such a database automatically, is
    backlog AIF-185 as an opt-in (configuration or command line).
  - UNIQUE: `SYSRULEBIND.UNIQUE_FLG` is read and written; the text form is a
    bare `UNIQUE` token on the binding line (`CODE=CODE_XYZ UNIQUE`), which
    RULE EXPORT writes before MESSAGE. A flag-only binding (no rule, no
    override) constrains no value and falls through to the hidden catalog
    until P5.
  - `SET UNIQUE FIELD <f> ON|OFF` in a catalog database writes the flag
    (`write::set_unique`, keeping the binding's rule and overrides) and prints
    `stored in <dir>`. OFF on a flag-only binding retires it. In a catalog
    database the session map is NOT written on ON, because a cached declaration
    outlives the catalog row and followed the next same-named table into its
    APPEND (measured: RULES_DB's RLA minted CODE after RULES_UNIQUE_COPY's RLA
    declared it, RD_T4 red; fixed and both green in one process). Elsewhere
    `SET UNIQUE` behaves exactly as before.
  - `RULE BIND` keeps an existing UNIQUE flag; `RULE UNBIND` on a flagged
    binding retires the rule and keeps a flag-only row.
  - `unique_reg::is_unique_field` and `list_unique_fields` add the catalog's
    UNIQUE fields to the header stamp and the session map, so `SET UNIQUE`,
    `VALIDATE UNIQUE` and APPEND minting all see a durable declaration in a
    fresh process.
  - Posture `KEY ... UNIQUE` lines: SAVE omits a UNIQUE the table's catalog
    holds; LOAD reports and does not apply a KEY UNIQUE line the catalog does
    not hold ("the catalog wins"). PRIMARY lines are unchanged (the x64 header
    is its home). Text-ruled databases keep writing and applying KEY lines.
  - Copies (R-o): `COPY TO`, `COPY TO ... AS <flavor>` and `SORT TO` call
    `write::carry_rules` after the table is written. The source table's own
    bindings go into the destination database's catalog under the new table
    name; a named rule the destination's chain cannot see is copied in with
    ORIGIN naming where it was defined. One line reports it: `COPY TO: rules
    carried to <dir>: N binding(s)[, M rule(s) copied in]`. A text-ruled
    destination is skipped with a note when the source is a catalog.
  - Demotion: a copy of a table whose catalog database binds it, into a folder
    with no schemas folder above it, is refused BEFORE anything is written.
    `WITHOUT RULES` (COPY anywhere in the clause list; SORT anywhere outside
    quotes) proceeds and says the rules were not carried. Text-ruled sources
    are not refused (ruling A).
  - Not built: IMPORT. It reads a CSV/PSV, which carries no field rules, so
    there is nothing to carry; `COPY TABLE` between workspaces is a byte copy
    of files inside one database's folder tree and was left alone.
  - Spec `RULES_UNIQUE_COPY` (`rules_unique_copy_regression.dts`) 11/11.
    `RULES_DB`, `RULES_CATALOG`, `RULES_MINIDB`, `PKPOLICY`, `PKDURABLE` (with
    `DOTTALK_ALLOW_HOST_COMMANDS=1`) and `TABLE_FILE_SET` green; curated suite
    VERDICT PASS; `key_metadata_regression.dts` by DO still loads its KEY
    UNIQUE line on the text-ruled data root.
  - **Found in passing:** a `LOCATE` that finds nothing prints `Not Located.`
    and leaves `EOF()` `.F.` with the pointer where it was (measured
    2026-12-09). `LOCATE ... / ? (.NOT. EOF())` is therefore NOT a found test.
    RC_T11 used it and could have passed falsely; it and every RU_ marker now
    re-test the LOCATE predicate on the record LOCATE stopped at. The `$`
    operator did not evaluate in a `?` marker; `AT(...) > 0` did.
  - **Residue:** `dottalkpp/logs/RULES_UNIQUE_DB/SCHEMAS` (rules.meta,
    tables/RLA.rules) stays between runs: gitignored, rewritten by every run.
- **P5 built (2026-12-09 UTC, Windows host, MSVC Release).**
  - `bootstrap_constraint_for_name` is deleted from `field_constraints.cpp`.
    A field has a value rule only when its own database binds one; the
    182-table radius of section 3 drops to what is explicitly bound (R-j).
  - Seeded `ENROLL.STATUS -> STATUS_AIS` (ENUM A,I,S, DESCR provisional per
    R-i) as TEXT in the data root (`schemas/rules.meta` + new
    `schemas/tables/ENROLL.rules`), not by `RULE IMPORT`. Section 5.8 planned
    an import of the data root; ruling A (R-p) came after it, and converting
    the data root would make every canary's `SET UNIQUE` write its catalog.
    The data root stays a text database until someone converts it on purpose.
  - **`dottalkpp/data/schemas/rules.meta` is now TRACKED.** It was untracked on
    development and purged from main on 2026-11-26 (79f247456) while
    `tables/STUDENTS.rules`, which names its rules, stayed tracked, so a clean
    clone or the published tree had STUDENTS bindings to rules that did not
    exist. Publishing it to main is a separate promotion step.
  - `dottalkpp/data/meta/rules.meta` (R-k) was untracked and byte-identical to
    the schemas copy; it was moved out of the tree (to the session scratchpad),
    not tracked-deleted.
  - Specs: RULES_DB flipped RD_T6..T8 (unbound STATUS, PRICE and STATE now
    take Q, -1 and "Dublin") and gained RD_T11/T12 (a disposable ENROLL under
    data/tmp refuses Q and takes I through the seeded binding), 12/12.
    RULES_CATALOG's RC_T7 flipped to `RC_T7_unbind_frees_price` (after UNBIND,
    150 lands). RULES_MINIDB, RULES_UNIQUE_COPY, PKPOLICY, TABLE_FILE_SET,
    curated suite VERDICT PASS, CTest 52/52, ODBC driver 5/5, write-path gate
    green. No other spec or canary asserted a hidden-rule message (searched).
  - Docs: `docs/manuals/user/odbc.md` section 5 trap rewritten;
    `bindings/odbc/RELEASE_NOTES.md` known-limit bullet annotated (a driver
    built before this engine change still applies the hidden rules);
    `X64BASE_ODBC_WRITE_MODE_SCOPING_V1.md` finding marked resolved.
  - Chinook: its own `systems/chinook/schemas` (another thread's files, not
    touched) now governs its tables alone; the hidden STATE/STATUS rules that
    refused Chinook values (F3) no longer apply.

## 8. Coordination

`field_constraints.cpp` is also edited by the Chinook import/index thread and by
AIF-180 (W-c write refusal). This lane changes only the lookup order (P1) and
deletes one function (P5). P3 touches `build_minidb_container` and the hydrate
path. The MINIDB home lane is AIF-070 (`MEMO_RESIDENT_MINIDB_V1.md`); the
hydration code's own comments cite AIF-120 for the scan/admission/materialize
split, although the AIF-120 intake row is the application UI DSL lane, so that
citation looks wrong and is reported, not changed here (R133: a subset of a
lane keeps that lane's number, so P3 is cross-referenced, not renumbered). Chinook keeps its `CUSTOMER.rules` workaround; under
5.6 it keeps working unchanged, and P1's IMPORT turns it into catalog rows.

## 9. Rulings

All rulings below are the owner's as of 2026-12-08. R-a, R-e, R-g, R-j, R-k
accepted as first proposed; R-i ruled; R-b, R-c, R-d, R-f, R-h, R-l (revised
for MINIDB) and R-m, R-n, R-o (new) approved together: "all approved, proceed".

| ID | Question | Status | Answer or recommendation |
|---|---|---|---|
| R-a | Accept `schema/` (singular) as a database's rules folder, for cascade_erp? | RULED | No. One spelling; cascade gets a `schemas/` when it needs rules. |
| R-b | Where do SYSRULE/SYSRULEBIND live? | RULED (revised) | On disk, `<db>/schemas/`. Inside a MINIDB, the same two tables ride as members at `schemas/SYSRULE.dbf` and `schemas/SYSRULEBIND.dbf`, so a container is laid out like a database. |
| R-c | After IMPORT, are the text files still read at runtime? | RULED (revised) | No. One source per database, and a hydrated MINIDB counts as a database: its carried tables are its only source. Text is seed and EXPORT output. |
| R-d | Overrides and inheritance order | RULED (revised) | Nearest wins: binding override, then this database's definition, then the nearest enclosing database's. Blank inherits; `-` clears. |
| R-e | Inline overrides in `.rules` text (`AGE=AGE_RANGE MIN=18`)? | RULED | Yes. |
| R-f | Keys: who wins when sources disagree? | RULED (revised) | PRIMARY stays in the x64 header (already built, travels with the table and into MINIDB) and is not duplicated in the catalog. UNIQUE goes in SYSRULEBIND. On LOAD the header wins for PRIMARY, the catalog for UNIQUE; a disagreeing posture KEY line is reported; KEY lines stop being written. |
| R-g | Build the posture `RULESET` line? | RULED | Not now. |
| R-h | How do changes reach other processes? | RULED (revised) | Cache at USE plus a per-statement freshness check across every catalog in the chain (own and enclosing), so a parent change reaches children. A hydrated MINIDB checks its RAM copies; no other process can see them. |
| R-i | ENROLL.STATUS codes | RULED | Keep A, I, S. Meaning unknown; owner's provisional guess (Admitted, Inactive, Suspended) goes in DESCR, labelled as a guess. |
| R-j | Re-bind other STATUS/STATE/PRICE fields when the hidden catalog goes? | RULED | No; bind deliberately per database. |
| R-k | Delete `dottalkpp/data/meta/rules.meta`? | RULED | Yes. |
| R-l | Rule history | RULED (revised) | On disk: supersede chain (new row, old one inactive). Inside a MINIDB: active rows only, a snapshot; the history stays with the source database. |
| R-m | Do named rules inherit into databases nested inside another? | RULED (new) | Yes, definitions only, downward only (R1); a child may shadow a name. Bindings never inherit. |
| R-n | Is a hydrated MINIDB sealed from outside rules? | RULED (new) | Yes. At save it gets a flattened copy of every rule it uses; after load nothing outside applies, neither the database it came from nor the one it is loaded into (R135). |
| R-o | Do COPY TO / SORT TO / IMPORT carry a table's rules? | RULED (new) | Yes, into the destination database's catalog, reported (R142 "it inherits if measurable"). If the destination has no rules folder, that is a demotion: refused by default, with an explicit clause to proceed without rules. |
| R-p | What does an implicit rule write (SET UNIQUE, a copy's carry) do in a database whose rules are still text files? | RULED (2026-12-09) | A, default: leave it alone; the command works as before and stores nothing there. Converting is deliberate (`RULE IMPORT`). C (automatic conversion) becomes an opt-in by configuration or command line: backlog AIF-185. B (writing the text files) rejected: the text files are a database's only copy of its rules, not a log or a derived index. |
| R-q | Syntax of the clause that lets a copy proceed without rules | RULED (2026-12-09, with A) | `WITHOUT RULES`. Workspaces keep their `KEY ... UNIQUE` lines wherever uniqueness is not held in rule tables. |

---

## 10. Addendum (2026-12-09, UNOFFICIAL): layered rules and nested BOMs

Status: design only, no code. The owner called this "unofficial" and said
"do it" to writing it down (project chat, 2026-12-09). Nothing below changes
a ruling in section 9; where it touches one, it says so. The proposed rulings
in 10.7 are PROPOSED, not ruled.

### 10.1 The question

Two owner prompts, same afternoon:

- "each workspace gets a rule file as part of the workspace, so it can be
  saved as part of the bom, a file can have a bom and a workspace can have a
  bom too right?"
- "the system should have a place for default rules? as simple as including a
  rules.ini with the exe in the bin folder, its totally optional, you could
  even call it with the init.ini or the dottalkpp.ini?"

plus a constraint: "the absence of a supporting file for a dbf is bad", and
"so much of what make workspace work is conventions, like grouping your data
files in the same folder".

### 10.2 Three optional layers, narrowing in order

| Layer | Where it lives | Loaded when | Holds |
|---|---|---|---|
| 1. System | a rules file in `bin/`, NAMED by a line in `dottalkpp.ini` (or `init.ini`) | at INIT, only if the ini names it | policies only (10.3) |
| 2. Database | `<db>/schemas/SYSRULE` + `SYSRULEBIND` (or the text form until imported), as sections 1-9 rule | at USE (R-h freshness) | field rules, UNIQUE, ranges, enums |
| 3. Workspace | an overlay rule file that belongs to the workspace and rides in its BOM | at WORKSPACE LOAD / OPEN | tightening and soft rules only (10.4) |

Each later layer may only NARROW what the earlier ones allow. That is the
layered-config shape (system, then project, then user) with one difference:
here a later layer may never loosen, only tighten or annotate.

**Never auto-loaded by presence.** `dottalkpp.ini` and `init.ini` are already
command scripts that INIT runs from the exe directory (`src/cli/cmd_init.cpp`),
so the system layer is reached by a COMMAND in one of them, for example
`SET RULES SYSTEM TO rules.ini`, not by the engine noticing a file in `bin/`.
A missing line means no system layer. A line naming a file that is not there
is an error at INIT (10.5), not a silent skip. The command form is a proposal;
see R-s.

### 10.3 The system layer holds policies, never field rules

Allowed: strict vs warn mode for rule violations; refuse vs round when a value
carries more decimals than the field (today: round, since 2179d6054); a
default date window; whether a copy into a rule-less destination refuses
(today: refuses unless `WITHOUT RULES`, R-q).

Not allowed: any rule keyed by a field NAME (GPA 0 to 4, AGE >= 16). That is
exactly the hidden catalog P5 deleted from `field_constraints.cpp`; a GPA rule
at the exe level would bind every table on the machine that happens to have a
GPA field, which is the defect R-j and P5 removed. The system layer has no
table or field addressing at all, so it cannot reintroduce it.

### 10.4 The workspace overlay: tighten or annotate, never loosen

The database layer stays the authority for integrity (ruling 1 of section 1):
a rule must hold for every reader, including ODBC and a plain USE that knows
nothing about a workspace. So the overlay may:

- add a rule to a field that has none (a class exercise's extra range check);
- narrow a database rule (AGE >= 18 where the database says >= 16);
- add SOFT rules: warnings that do not refuse, display formats, messages;

and may NOT clear, widen or disable a database rule. An overlay entry that
would loosen one is refused when the overlay loads, naming the database rule
it conflicts with (not silently ignored, not silently applied).

Consequence worth stating: a write that passes inside the workspace can still
be refused by the database layer, but never the reverse. The table stays
valid for every tool.

Relation to R-g ("posture RULESET line: not now"): the overlay is a FILE that
the workspace's BOM lists, not a line inside the posture. R-g stands; if the
overlay is built, the posture gains at most a reference to the file.

### 10.5 BOMs nest, and a declared member that is missing is an error

This joins `TABLE_FILE_SET_BOM_SCOPING_V1.md` (the "table file set"), which
already lists field-rule bindings as member kinds 21 (text `.rules`) and 22
(`SYSRULEBIND` rows), and proposes in P-10 that ERASE removes a table's
bindings and COPY carries them.

| BOM | Members | References |
|---|---|---|
| Table | the DBF, memo store, indexes, sidecars, DDL receipts, and its rule binding (`tables/<T>.rules` or its `SYSRULEBIND` rows) | the rules it cites in its database |
| Database | its tables (by name), `schemas/` (SYSRULE, SYSRULEBIND, rules.meta) | an enclosing database (R-m inheritance) |
| Workspace | its posture, its overlay rule file (10.4) | the databases and tables it opens, by path |

Each layer lists the one below BY REFERENCE and does not copy it, the way a
package manifest names dependencies. The exception already ruled is MINIDB:
a self-contained image copies its members and carries a flattened rule set
(R-n), because it must hydrate with nothing outside it.

**Missing members.** The owner's "the absence of a supporting file for a dbf
is bad" becomes: a member the BOM DECLARES that is not on disk is an error at
USE or WORKSPACE OPEN, naming the member and its kind. Today several such
absences are silent (an attached CDX gone, a `.rules` file naming a rule its
`rules.meta` lacks, which is the STUDENTS case P5 found on main). Members
that are not declared are not looked for: a table with no `.rules` simply has
no rules, as today.

**Conventions stay the default.** Grouping a table's files in one folder,
`schemas/` beside the tables, `<stem>.cdx` beside `<stem>.dbf`: the BOM does
not have to spell these out. It records only the EXCEPTIONS (a CDX in another
folder, a rules file shared from elsewhere), so the common case stays as
simple as `USE STUDENTS` and the unusual case stops being invisible.

### 10.6 Provenance: every rule says where it came from

Every effective rule carries its layer and source (`system:bin/rules.ini`,
`database:<db>/schemas/SYSRULE row RL_ID 12`,
`workspace:<name>/overlay`), and an inherited one also names the enclosing
database (R-m). A refusal prints it:

```text
REPLACE: AGE refused -- AGE_ADULT (>= 18) from workspace CLASS3 overlay;
         the database allows >= 16 (schemas/SYSRULE AGE_RANGE)
```

`RULE STATUS` / `RULE SHOW` gain the same column. The catalog already records
ORIGIN for flattened rules (P4 `carry_rules`); this generalises it.

### 10.7 Proposed rulings (UNOFFICIAL; none ruled)

| ID | Question | Proposed answer |
|---|---|---|
| R-r | Adopt the three layers (system, database, workspace), each optional? | Yes, narrowing in that order; the database stays the integrity authority. |
| R-s | How is the system layer loaded? | By a command line in `dottalkpp.ini` or `init.ini` (e.g. `SET RULES SYSTEM TO rules.ini`), never by a file's presence. A named file that is missing is an error at INIT. |
| R-t | What may the system layer contain? | Policies only (10.3). No field- or table-addressed rule; the hidden name catalog stays retired. |
| R-u | What may a workspace overlay do? | Tighten and add soft rules only; an entry that would loosen a database rule is refused at load, naming the conflict. |
| R-v | Is the overlay a posture line or a file? | A file listed in the workspace BOM; R-g (no RULESET line) stands. |
| R-w | Do BOMs nest by reference? | Yes: table, database, workspace, each naming the layer below; MINIDB is the copy-everything exception already ruled (R-n). |
| R-x | Is a declared-but-missing member an error? | Yes, at USE / WORKSPACE OPEN, naming member and kind. Undeclared members are not looked for. |
| R-y | Must conventions be written into a BOM? | No. Folder conventions are the default; a BOM records exceptions only. |
| R-z | Does every rule carry provenance, shown on refusal? | Yes (10.6). |

### 10.8 Order, if and when it is built

1. Provenance (10.6): cheap, useful on its own, no new file formats.
2. Missing-member errors for what is already declared (a `.rules` naming an
   absent rule; an attached index gone), joining the table-file-set lane.
3. System layer: the INIT command and the policy set.
4. Workspace overlay and the workspace BOM, after the table file set registry
   exists, so the overlay is a registered member from its first commit.

No AIF is claimed for this yet: the overlay and the workspace BOM sit inside
AIF-184 (rules) and the table-file-set lane; claim one if the owner promotes
this from unofficial.
