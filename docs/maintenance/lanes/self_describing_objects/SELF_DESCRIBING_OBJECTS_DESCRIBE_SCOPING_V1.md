# Self-Describing Objects: the DESCRIBE Contract (Scoping V1)

```yaml
title: Self-describing objects for the orthogonal GUI
status: RULINGS APPROVED 2026-12-14 7:04 PM PT ("go for it", D-a..D-l as recommended); D1 built
date: 2026-12-14 (PT)
requested_by: member.derald
author: member.ai.claude
lane: AIF-201 (project.x64base.gui, lane self_describing_objects)
evidence_classes: [SOURCE, MEASURED, PRIOR-ART]
```

## 0. The question, answered first

> "What if dottalkpp reported, for each object, its own properties that a UI
> could use? ... Does it make our orthogonal GUI idea more realistic or not?"

**Yes, it makes the orthogonal GUI much more realistic. It is the missing
half of the architecture we already started.** Three reasons, all measured:

1. **We already built the "UI schema" half and not the "data schema" half.**
   UIDEF (AIF-120, `gui/uidef/`, DEV-22) describes *forms*: containers,
   flows, ordinals, bindings like `students.*`. It gets its column
   captions and widths from per-form `PROPS` (`caption`, `columnwidths`).
   Nothing in the engine can answer "what is the caption, display width and
   format of `STUDENTS.GPA`?" So each form, or each renderer, has to guess
   or restate it. The most successful metadata-driven systems split it
   exactly this way: JSON Forms (data schema + UI schema), SAP Fiori
   elements (OData `$metadata` + UI annotations) and VFP (DBC field
   properties + SCX forms). DESCRIBE is the data half.
2. **Today every surface computes display facts on its own.** Measured
   2026-12-14 in `D:\code\ccode`:
   - `src/cli/smartlist_output.cpp:37` `field_column_width()`. Its comment
     says "WIDTH IS COMPUTED IN EXACTLY ONE PLACE", but that is only true
     for LIST.
   - `include/gui/core/model.hpp:297` `TableColumn{name,type,width,decimals}`
     is filled separately for the wx Workbench.
   - `bindings/odbc/src/driver.cpp:1322` computes `SQL_DESC_DISPLAY_SIZE`
     (and `SQL_DESC_LABEL` is just the column name) for its own clients.
   - `src/browser/browser_render_console.cpp` and the TUI browsers
     (`src/tv/`) pad and clamp widths themselves.

   That is N surfaces times M object kinds, each with its own rules. One
   DESCRIBE answer turns it into N + M. Every new front end (web, JDBC,
   MCP server AIF-183, pydottalk) gets the answer for free.
3. **It keeps the GUI orthogonal by construction.** The engine reports
   *facts and hints* (types, widths in character cells, captions, formats,
   keys, a suggested fit). It never draws, never knows a pixel and never
   links a GUI library. A front end that vanishes takes nothing with it.
   This is the same rule as the AI-orthogonality gate (prepush 6b), applied
   to GUIs.

**What it does NOT do (the honest half):** every system in the prior art
that tried to generate the *whole* UI from metadata alone ended up adding
an override layer, because generic screens are adequate, not good. Examples
are Naked Objects becoming Apache Isis/Causeway with `layout.xml`, Django
admin ("not for end users"), and Rails scaffolds (generated once, then
hand-edited). DESCRIBE gives every UI a correct *default*. UIDEF stays the
override layer for screens a person designs. We already have both halves.
That is why this is realistic and not just a nice idea.

## 0b. Status (refreshed 2026-12-24 PT)

Owner rulings: D-a..D-l approved 2026-12-14 7:04 PM PT; phase U ("unify")
rulings U-a..U-h approved 2026-12-14 8:56 PM PT ("yes on all, but protect our
code": no engine-core edits without the owner's OK, byte-identical goldens
first, small stacked PRs). Owner 2026-12-15: "scope is gold standard for
self-describing objects". Phase U scope and its rulings:
`DESCRIBE_UNIFY_SCOPE_V1.md` (this folder).

**Built and merged** (development; Windows-proven unless noted)

| step | what | where | proof |
| --- | --- | --- | --- |
| D1 | `DESCRIBE [<alias>]` AS TEXT / JSON (describe_v1): facts + derived hints with provenance; one width function for LIST, GUI snapshot and ODBC | `include/cli/field_display.hpp`, `src/cli/cmd_describe.cpp` | `REGRESSION RUN DESCRIBE` |
| D2 | stored hints per DATABASE: `schemas/SYSDISPFLD`, `schemas/SYSDISPDOM` (domains inherited down the database chain), authored only in the DDL schema file (`"display"`, `"domains"`); `DDL CREATE`, `DDL DISPLAY FROM .. TO`, `DDL VALIDATE`; `DESCRIBE ... AS TABLE <out.dbf>` | `src/cli/display_catalog.cpp`, `src/cli/schema_json_v1.schema.json` | `DESCRIBE_STORED` (fixture `systems/describe_fixture`) |
| U1 | FIELDS, STRUCT, DBAREA read `describe_fields`; text byte-identical | `cmd_fields.cpp`, `cmd_struct.cpp`, `cmd_dbarea.cpp` | `FIELD_REPORTS` (raw goldens) |
| U2 | real `TRANSFORM()` (VFP picture subset); stored format applied through `RecordView::formatted` | `include/cli/picture.hpp` | `TRANSFORM_PICTURE` |
| U3 | catalog reader split from the writer (links with xbase + memo + xindex + rule_catalog only) | `include/cli/display_catalog_read.hpp`, `src/cli/display_catalog_read.cpp` | stand-alone link |
| U4 | GUI snapshot overlays stored caption/format/hidden/help | `src/gui/core` | gui core build |
| U5a | ODBC `SQLColumns` REMARKS = stored help (ODBC 0.3.6) | `src/session/session.cpp` | ODBC_DRIVER both flavors |
| U5b | ODBC `SQL_DESC_LABEL` = stored caption for a result column that copies a field under its own name (joins, derived tables, GROUP BY keys; UNION only when both branches agree); NAME unchanged. SQL core: `TupleColumn.source` (interned origin id) | `include/sqlsel/tuple_types.hpp`, `src/session/session.cpp`, `bindings/odbc/src/driver.cpp` | ctest `odbc_result_labels`; ODBC 0.3.8 (Windows + Linux) |
| U6 | TUI record windows and the wx workbench grid use stored caption/format/hidden (help = wx tooltip) | `src/tv/cmd_recordview.cpp`, `src/gui/wx/main_frame.cpp` | Windows build; not yet looked at by the owner |
| extra | `FIELDS CAPTIONS` (opt-in caption column) | `cmd_fields.cpp` | `DESCRIBE_STORED` DSS-T9 |
| extra | STRUCT prints an x64 name longer than its 12-cell column as the descriptor token (`plan_x64_unique_fallback`, owner 2026-12-15) | `cmd_struct.cpp` | `FIELD_REPORTS` FR-T2 |
| AIF-204 | `DESCRIBE AGENT <name>` (another lane, same command) | `cmd_describe.cpp` | that lane's specs |
| D3a | `DESCRIBE [<alias>] FIT <cols>x<rows>` (TEXT, JSON): grid pages of columns (chrome 3 lines, hidden skipped, width = max(display width, caption), cut at the screen), rows visible, record form (chrome 2 lines, label/value widths, fields per page, two-up, cut fields); provenance `derived:fit_v1`; reads no rows. Owner go 2026-12-15 6:29 PM PT; record form reported (the open question below, answered yes). PR open, not merged at the time of writing | `include/cli/field_fit.hpp`, `cmd_describe.cpp` | `DESCRIBE_FIT` (fixture `systems/describe_fit_fixture`); cloud only so far |
| D4, functions | `DESCRIBE FUNCTION <name> [AS JSON]`: declared argument and result types, result width with its rule, for every built-in function; DEFFN names too. Owner go for D4 2026-12-22 PT ("Start with functions"). PR open, not merged at the time of writing | `src/cli/expr/function_signature.cpp`, `src/cli/describe_function.cpp` | `DESCRIBE` DS-T5 and DS-T6; ctest `dottalkpp_function_signature_test`; cloud only so far, DEFFN names not run |
| D4, queries | `DESCRIBE EXPR <expression>` (reads the field list, no row) and `DESCRIBE SQLSEL SELECT ...` (runs the query, drops its rows; FIT works on it). PR open, not merged at the time of writing | `src/cli/expr/expression_type.cpp`, `src/cli/describe_query.cpp` | `DESCRIBE` DS-T7 to DS-T11, `DESCRIBE_STORED` DSS-T10; ctest `dottalkpp_expression_type_test`; cloud only so far |
| D4, catalog | SYSFUNC columns `ARG_TYPES`, `RES_TYPE`, `WIDTH_RULE`, `DETERMIN`, written by `metacollect` from the same declared types; table reloaded, 82 to 87 functions. PR open, not merged at the time of writing | `src/meta/metacollect.cpp`, `SYSFUNC_SEED_v1.dts` | ctest `dottalkpp_function_signature_test` compares every row; cloud only so far |
| D5, wx | the default form: any table gets a window made at run time from DESCRIBE, no UIDEF and no rebuild; rows in the shared grid, the selected row under them as a record form laid out by FIT's rule. Editing (owner "yes add editing", 2026-12-24 PT) is the designed screens' own: type in a box or a cell, Add row, Delete row, Commit edits, Roll back. The Cascade app opens it from its Tables menu, in-process and over `x64base_sqld`. Owner go 2026-12-24 PT ("yes and yes", "begin") | `gui/uidef/uidef_form.cpp`; `Provider::tables` / `open_table` / `close_table` in `uidef_data.hpp` | ctests `uidef_form_test`, `uidef_data_local_test`, `uidef_two_client_test` S0 and S0b; `Check-DEFAULTFORM-Windows.ps1` passed on Grimwood 2026-12-24 for the read-only form, editing is cloud only so far |

Ruled to stay as they are: LIST and DISPLAY print raw values (U-ruling);
FIELDMGR SHOW is engine core and untouched (U-g).

D3b is built too: the TUI browse grid and the ArcticTalk Workbench size
themselves with FIT (DEV-51 section 5).

**Not built** (section 7; each needs an owner "go"): the rest of D5, which is
the same form in the Tk, HTML and cell renderers, and UIDEF inheriting from
DESCRIBE.

**Open items** (2026-12-15)
- Report defects recorded in `FIELD_REPORTS`: DBAREA names only C N D L M and
  prints T I Y B F as "Other" (owner order 2026-12-15: fix next); the FIELDS
  header is fixed text and does not follow the name-column width.
- ODBC: `SQL_DESC_BASE_COLUMN_NAME` returns the AS alias, not the field, for an
  aliased column; `SQL_DESC_BASE_TABLE_NAME` is filled for one-table SELECTs
  only (WM-11, deliberate: no write-through on joins).
- Two contract copies differ: `src/cli/schema_json_v1.schema.json` is the one
  `DDL VALIDATE` accepts; `src/schemas/spec/schema_json_v1.schema.json` is older.
- The catalog writer restates the supersede template of
  `rule_catalog_write.cpp`; a shared helper is owed.
- Findings worth keeping: LIST had two copies of the width math (D1); a
  reference into a growing `std::vector<Catalog>` dangled on MSVC only (D2 fix,
  "Linux green is not MSVC green"); COUNT(*) result columns carried an
  uninitialized `area_slot` (fixed with U5b).

## 1. Plan and assumptions (as agreed in the thread, 2026-12-14)

- Scoping only. No code, no commits, until Derald rules.
- "Orthogonal GUI" means every front end (FOXTUI, TVISION, wx Workbench,
  web, ODBC/JDBC clients, AI clients) is optional and draws only from what
  the engine reports, with no UI code in the engine.
- The engine reports facts and hints. It never draws.
- Engine core (`src/xbase`) is protected. Anything proposed here lives
  *above* the core (command/catalog layer) unless a ruling says otherwise.

## 2. What x64base already has (measured)

| piece | where | what it knows | what it lacks |
| --- | --- | --- | --- |
| x64 header field metadata | `src/xbase/x64_field_meta.cpp`, `xbase_64.hpp` | logical names, authoritative lengths, PRIMARY flag. Its comment: "The x64 header is SELF-DESCRIBING" | anything about display |
| DDL schema_json_v1 | e.g. `dottalkpp/data/systems/cascade_erp/meta/CASCADE_Customers.ddl.json` | table, fields (name, descriptor_name, type, length, decimals), indexes, relations | caption, format, mask, display width, help, lookups |
| DDICT objects | `src/datadict/`, DD-084 (`DDOBJECT`, `DDPROFILE`, `DDATTR`) | generic object + attribute catalog (EAV) | not wired to field display |
| Field rules | AIF-184 `SYSRULE`/`SYSRULEBIND`, per DATABASE (ruled 12-08) | validation | display |
| Function catalog | `src/cli/expr/function_catalog.cpp`, `SYSFUNC_IMPORT_v1.csv` | name, category, MIN/MAX_ARGS, summary/syntax text | argument types, result type/width (added 2026-12-22, D4) |
| SQLSEL result metadata | via ODBC `SQLColAttribute` | result column type, size, scale, display size, base table/column, nullable, updatable | caption, format |
| ODBC catalog | `driver.cpp` SQLColumns/SQLTables | `REMARKS` column exists | always empty today |
| UIDEF | `gui/uidef/`, DEV-22 | forms, 20 kinds, 4 flows, bindings, per-form caption/columnwidths/mask/readonly, FONT metric rows, provenance (`authored/imported/inherited`) | a source for field-level defaults |
| GUI-neutral core | `include/gui/core/model.hpp`, `src/gui/core/session.cpp` | TableSnapshot, columns, relations, indexes | captions, formats, alignment |
| Front ends | FOXTUI/TVISION (`src/tv`), wx (`src/gui/wx`), ArcticTalk, web UI | each renders on its own | a shared answer |

**A finding DESCRIBE would surface right away (co-development, T1).** The
Cascade import declares `Since_Date` as `C(10)`, `Credit_Limit` as
`N(20,6)` and `Tax_Exempt` as `N(20,0)`. A describe answer with a display
width of 20 for a yes/no flag makes the import's type loss visible on the
first screen. That is the triad again: the UI layer finding a data-layer bug.

## 3. Prior art, ravaged

For each system: what it stored, where, and the lesson.

### 3.1 dBASE II/III, Clipper (1980s)

- No dictionary. `PICTURE` and `@ SAY ... GET` live in *code*, per screen.
  Clipper `TBrowse` columns are built in code.
- Lesson: when display facts live in screens, every screen repeats them and
  they drift. Third-party "data dictionary" add-ons for Clipper existed
  because of this pain. **Negative example.**

### 3.2 Progress 4GL / OpenEdge (1984-)

- The schema itself carries `LABEL`, `COLUMN-LABEL`, `FORMAT "x(20)"`,
  `HELP`, `VALEXP`/`VALMSG`, `INITIAL`. A bare `DISPLAY customer.` statement
  builds a correctly labelled, correctly sized frame with no screen code.
- Lesson: **the closest ancestor of this idea, and it worked for 40 years.**
  Format strings double as display width (`x(20)` = 20 cells). Override per
  frame is allowed.

### 3.3 Clarion data dictionary (1986-)

- The dictionary stores per field: prompt text, column heading, picture,
  screen control type, validity checks. Templates generate browse and form
  procedures from it.
- Lesson: dictionary-first works. But *generated code* drifts once a person
  edits it, so Clarion added "embed points" to protect hand edits.

### 3.4 PowerBuilder extended attributes (1991-)

- Display metadata stored **in the database as tables**: `PBCatTbl`,
  `PBCatCol` (`pbc_labl` label, `pbc_hdr` heading, `pbc_jtfy` justify,
  `pbc_mask` display format, `pbc_edit` edit style, `pbc_cmnt`, width
  hints), `PBCatFmt`, `PBCatVld`, `PBCatEdt`. New DataWindows pick them up.
- Lesson: **the strongest precedent for dogfooding.** The metadata lives as
  ordinary tables next to the data, so it can be queried, diffed and
  shipped. Weakness: copied into each DataWindow at design time, so later
  catalog edits do not flow to existing windows (snapshot vs live).

### 3.5 FoxPro / Visual FoxPro DBC (1995-)

- The `.DBC` is itself a DBF. Field properties via `DBGETPROP()`/
  `DBSETPROP()`: `Caption`, `Comment`, `Format`, `InputMask`,
  `DisplayClass`, `DisplayClassLibrary`, `DefaultValue`, `RuleExpression`,
  `RuleText`. `AFIELDS()` returns an 18-column array (name, type, width,
  decimals, null, ... rules, captions via DBC). Drag a field from the DBC
  onto a form and you get a labelled control of the `DisplayClass` type.
- Lesson: the house's own lineage. Catalog-as-table, read by both the
  designer and the runtime. Weakness: free tables had none of it, and
  properties were set per field with no inheritance or domains.

### 3.6 Microsoft Access (1992-)

- Field properties: `Caption`, `Format`, `InputMask`, `DecimalPlaces`,
  `Description` (shown in the status bar), `DisplayControl` (text, combo
  lookup), plus datasheet `ColumnWidth`, `ColumnOrder`, `ColumnHidden`.
  Forms and datasheets inherit them, and "Property Update Options" can push
  a change to bound controls.
- Lesson: users love inherited defaults. Lookup fields in tables (combo
  as a *field* property) were later widely called a mistake, because they
  hide the real stored value. **Keep lookups as a hint, never a value
  substitution.**

### 3.7 Delphi TField and the BDE Data Dictionary (1995-)

- `TField.DisplayLabel`, `DisplayWidth`, `DisplayFormat`, `EditMask`,
  `Alignment`, `Visible`. Data-aware controls (`TDBGrid`, `TDBEdit`) read
  them. The BDE Data Dictionary stored "attribute sets" so many fields
  shared one definition.
- Lesson: **attribute sets = domains.** Define "Money" or "PhoneUS" once and
  bind many fields to it. That is far less to maintain than per-field.

### 3.8 ODBC / JDBC (1992-, 1997-)

- `SQLColAttribute`: `SQL_DESC_DISPLAY_SIZE` (max characters needed to
  display), `SQL_DESC_LABEL`, base table/column, nullable, updatable.
  `SQLColumns.REMARKS`. JDBC `ResultSetMetaData.getColumnDisplaySize()`,
  `getColumnLabel()`.
- Lesson: the *wire contract* every generic client already reads (DBeaver,
  Access, Excel, SQL Server linked server). If DESCRIBE feeds our driver's
  `LABEL` and `REMARKS`, every third-party tool shows our captions with no
  work on their side. **Cheap, very visible win.**

### 3.9 ANSI/SPARC three-schema architecture (1975)

- Conceptual, internal, *external* schemas. External schemas are the user
  views.
- Lesson: the theory says display metadata belongs to the external layer,
  not the stored record. **It argues for keeping it out of the x64 header**
  (see ruling D-c).

### 3.10 Smalltalk MVC, Naked Objects, Apache Isis/Causeway (1979-, 2002-)

- Naked Objects (Pawson, 2004): the UI is generated entirely from domain
  objects, with no hand-written UI. Apache Isis, now Causeway, kept the idea
  but added annotations (`@PropertyLayout`, `@DomainObjectLayout`),
  `layout.xml` files, and hint methods (`title()`, `iconName()`,
  `cssClass()`).
- Lesson: **pure generation is not enough. A layout override file was added
  within a few years.** Our UIDEF is that override file, and we already
  have it.

### 3.11 Django admin, Rails scaffolding (2005-)

- Django: the model field carries `verbose_name`, `help_text`, `choices`,
  `max_length`, and `ModelAdmin` gets `list_display`, `fieldsets`, all
  interpreted at runtime. Rails: `scaffold` generates code once.
- Lesson: **runtime interpretation beats one-time generation.** Django admin
  stays correct as the model changes. Rails scaffolds go stale the moment
  someone edits them. DESCRIBE must be read live, not used to generate code.

### 3.12 OData CSDL + vocabularies, SAP Fiori elements (2013-)

- `$metadata` gives types and keys. Vocabularies layer on display:
  `Common.Label`, `Common.Text`, `Measures.ISOCurrency`, `UI.LineItem`
  (columns of a list), `UI.FieldGroup`, `UI.HeaderInfo`,
  `UI.SelectionFields`. Fiori elements render whole list/object pages from
  these at runtime. Annotations can come from the backend (CDS) or be
  overlaid locally per app.
- Lesson: **the modern industrial gold standard, and it matches the
  pseudo-SAP lane.** Two key ideas: (a) annotations are *layered*, so the
  backend default can be overridden by an app layer; (b) the vocabulary is
  closed and versioned.

### 3.13 JSON Schema + JSON Forms / react-jsonschema-form (2015-)

- The data schema (types, `title`, `description`, `format`, `enum`,
  `maxLength`) is kept separate from the UI schema (layouts:
  `VerticalLayout`, `HorizontalLayout`, `Control` with `scope:
  #/properties/x`). If there is no UI schema, a default is generated from
  the data schema.
- Lesson: **this is our exact split.** DESCRIBE = data schema with `title`
  (caption) and hints. UIDEF = UI schema. If no UIDEF exists, the renderer
  generates a default from DESCRIBE. JSON is also the natural wire format
  for the web and MCP.

### 3.14 Model-driven low-code (Dataverse/Power Apps, Salesforce, Oracle APEX, Odoo)

- All of them use per-field display metadata in a catalog, plus per-view
  layouts stored as records (Odoo views are XML rows, Salesforce page
  layouts are metadata records).
- Lesson: **layouts as records in the catalog** is mainstream. UIDEF-as-a-DBF
  is in good company.

### 3.15 The recurring failure modes (what to design against)

| failure | seen in | design answer |
| --- | --- | --- |
| Display facts restated per screen and drifting | dBASE/Clipper, our current N surfaces | one DESCRIBE answer, read live |
| Generated code goes stale | Rails, Clarion, PowerBuilder copy-at-design | interpret at runtime, never generate source |
| Generic UI is merely adequate | Naked Objects, Django admin | UIDEF override layer stays |
| Value substitution hides real data | Access lookup fields | lookups are hints, never stored or substituted |
| Per-field metadata is too much work | VFP, Access | domains / attribute sets (Delphi, Progress) |
| Pixels leak into the model | many | character cells only, renderer maps to pixels (UIDEF FONT rows already do this) |
| Guess presented as fact | UIDEF R-rule "a derived value must say it is derived" | every value carries provenance |
| Captions not localizable | VFP, Access | caption = message-catalog key + default text |

## 4. The proposed DESCRIBE contract (describe_v1)

### 4.1 The command

```text
DESCRIBE <object> [AS JSON | TABLE <name> | TEXT] [FIT <cols>x<rows>] [LOCALE <id>]
```

`<object>` may be:

| kind | example | answer covers |
| --- | --- | --- |
| TABLE / alias | `DESCRIBE STUDENTS` | fields + display, keys, orders, relations, default fit |
| VIEW (SQLSEL result or saved query) | `DESCRIBE SQLSEL SELECT ...` | result columns with inferred type/width, base table/column for each, updatable |
| RELATION / tuple spec | `DESCRIBE students.lname,enroll.grade` | the joined row: one entry per column, which alias owns it |
| ORDER / index | `DESCRIBE ORDER STUDENTS.LNAME` | key expression, key type/width, unique, engine (CDX/CNX/LMDB) |
| EXPRESSION | `DESCRIBE EXPR PROPER(lname)+", "+fname` | result type, width, decimals, deterministic, fields referenced |
| FUNCTION | `DESCRIBE FUNCTION TRANSFORM` | args (name, type, optional), result type and width rule, category |
| WORKSPACE | `DESCRIBE WORKSPACE` | areas, relations, current orders (the GUI tree's whole model) |

`AS TABLE <name>` writes the answer as an x64 table (dogfood), so it can be
`USE`d, `LIST`ed, diffed, and bound in UIDEF.

### 4.2 The answer shape (JSON form; the TABLE form has the same fields)

```json
{
  "describe": "describe_v1",
  "object": {"kind": "table", "name": "STUDENTS", "alias": "students",
             "source": "mcc/students.dbf", "database": "mcc"},
  "fields": [
    {"name": "GPA", "ordinal": 7, "type": "N", "length": 4, "decimals": 2,
     "nullable": false, "key": null,
     "caption": {"value": "GPA", "msgid": "FLD.STUDENTS.GPA", "prov": "stored"},
     "format":  {"value": "9.99", "prov": "domain:GPA"},
     "mask":    {"value": null, "prov": "none"},
     "align":   {"value": "right", "prov": "derived:type"},
     "display_width": {"value": 4, "prov": "derived:length+decimals"},
     "min_width": {"value": 3, "prov": "derived:caption"},
     "hidden": {"value": false, "prov": "default"},
     "help": {"value": "Grade point average, 0.00 to 4.00", "prov": "stored"},
     "lookup": null,
     "rule_ref": "SYSRULE:GPA_RANGE"}
  ],
  "keys": {"primary": "STUDENT_ID", "unique": ["EMAIL"]},
  "orders": [{"name": "LNAME", "expr": "UPPER(LNAME)", "engine": "CDX"}],
  "relations": [{"child": "enroll", "on": "STUDENT_ID"}],
  "fit": {"request": "80x25", "columns_shown": ["STUDENT_ID","LNAME","FNAME","GPA"],
          "columns_paged": ["EMAIL","MAJOR"], "row_height": 1,
          "record_layout": {"cols": 2, "rows": 6}, "prov": "derived:fit_v1"}
}
```

Since 2026-12-23 (AIF-184 RD3) a field may also carry `"required": true` and
`"default": "<value>"`, from its rule in the table's own database. They are
facts, so they have no `prov`, and they are left out when not set.

Rules:

1. **Every hint carries `prov`**: `stored`, `domain:<name>`,
   `derived:<rule>`, `default`, or `none`. A renderer may trust `stored`
   and must treat `derived` as a guess. (This is UIDEF's own rule: "a reader
   that derives a dimension must record that it derived it".)
2. **Units are character cells, never pixels.** The renderer maps cells to
   pixels using its font (UIDEF `FONT` rows already exist for this).
3. **The vocabulary is closed and versioned** (`describe_v1`), like UIDEF's
   `PROPS`. An unknown key on input is noted, not silently used.
4. **Facts versus hints.** Type, length, decimals, nullable and keys are
   *facts* from the engine and cannot be overridden. Caption, format, mask,
   align, width, hidden, help and lookup are *hints* and can be layered.
5. **Read live, never generated into source** (Django lesson).
6. **Lookups are hints only**: `{"table": "MAJORS", "key": "CODE",
   "show": "NAME"}`. The stored value is never replaced (Access lesson).

### 4.3 Layering (the Fiori/Causeway lesson)

Precedence, lowest to highest:

1. engine facts and derived defaults
2. domain (attribute set) the field is bound to
3. per-field stored properties (per DATABASE)
4. UIDEF form/control `PROPS` (per screen)
5. the renderer's user preferences (column moved or resized by the user)

Each layer can only set hints. None can change a fact.

### 4.4 "Functions do the calculations and report"

Two kinds of calculation, both done once in shared code instead of in every
UI:

- **Static result description.** `DESCRIBE EXPR` / `DESCRIBE FUNCTION` gives
  the result type and width *without running over the data* (the way SQL
  infers result metadata, and the way our ODBC driver already does for
  SQLSEL columns). This lets a grid size a calculated column before row 1
  is read.
- **Fit / layout calculation.** `FIT <cols>x<rows>` returns which columns
  fit on one screen in `fields` order, which spill to a second page, and a
  record-form layout (label column plus value column) for a detail view.
  Every TUI, wx grid and web table gets the same answer, so an 80x25
  FOXTUI and a 132-column terminal behave predictably.
- **Not** computed in the engine: pixel geometry, fonts, colors, themes.
  Those belong to the renderer.

## 5. Where the display properties live (storage options)

| option | description | pros | cons |
| --- | --- | --- | --- |
| A. x64 header bytes | extend `X64FieldMetaEntry` | travels with the file; no sidecar | touches the protected core; fixed size; violates three-schema separation; every caption edit rewrites the table header |
| B. DDICT `DDATTR` (EAV) | reuse DD-084 object/attribute rows | exists already | EAV is hard to query and validate; no types per attribute; DDICT is a build/catalog lane, not per-database |
| C. **Per-database x64 tables** `SYSDISPDOM` (domains) + `SYSDISPFLD` (field hints), authored in DDL schema JSON | same pattern as AIF-184 `SYSRULE`/`SYSRULEBIND` (ruled per DATABASE 12-08) | dogfood; queryable; diffable; matches PowerBuilder `PBCatCol` and VFP DBC; DDL stays the single source | two more catalog tables to keep in step with DDL |
| D. JSON sidecar only | `*.display.json` next to each table | trivial | another sidecar kind (the File-BOM thread already counts 26); not queryable by the engine |

**Recommendation: C.** The DDL schema_json gets an optional `display` block
per field plus a `domains` list. `DDL CREATE`/`DDL APPLY` loads them into
`SYSDISPDOM`/`SYSDISPFLD` in the database's `schemas/` folder, exactly like
SYSRULE. DESCRIBE reads the tables. The x64 header is untouched.

## 6. Consumers, in the order they would switch over

1. **One shared width/caption function** used by LIST, the GUI snapshot and
   the ODBC driver (removes three copies). This needs no new storage.
2. **ODBC/JDBC**: `SQL_DESC_LABEL` = caption, `REMARKS` = help,
   `SQL_DESC_DISPLAY_SIZE` = display_width. DBeaver, Access and Excel show
   it right away.
3. **wx Workbench + gui/core**: `TableColumn` gains caption, align, format,
   hidden, plus a provenance flag.
4. **FOXTUI / TVISION / ArcticTalk browsers**: use `FIT` for 80x25.
5. **UIDEF**: a `grid` bound to `students.*` with no `columnwidths` takes
   them from DESCRIBE, and records `inherited` provenance (the existing
   UIDEF value).
6. **Web UI, pydottalk, MCP server (AIF-183)**: the JSON form as is. An AI
   client asking "what is in this table?" gets the same answer a human's
   grid does.

## 7. Phasing (each phase its own PR, no phase starts without a "go")

| phase | scope | storage needed | proof |
| --- | --- | --- | --- |
| D0 | this doc + rulings; contract `describe_v1` spec page | none | rulings recorded |
| D1 | `DESCRIBE` table/alias, facts + derived hints only; the one shared width function; LIST + GUI snapshot + ODBC use it | none | new spec `DESCRIBE`; LIST output byte-identical before/after; ODBC regression both flavors |
| D2 | domains + field hints: DDL `display` block, `SYSDISPDOM`/`SYSDISPFLD`, layering 1-3 | option C | MCC/LabTalk house schema gets captions; DBeaver shows them |
| D3 | `FIT` layout calculation; TUIs use it | none | 80x25 and 132x43 golden outputs |
| D4 | `DESCRIBE EXPR` / `FUNCTION` / SQLSEL view; SYSFUNC gains arg/result types | SYSFUNC columns | function catalog contract check |
| D5 | UIDEF inheritance from DESCRIBE; web renderer default form with no UIDEF | none | one table with zero UIDEF renders in Tk, HTML and cell |

D1 alone already pays for itself (three width copies become one, and ODBC
gets better labels) and needs no storage decision.

## 8. Rulings for Derald (D-a .. D-l)

Each has a recommendation (gold standard unless noted).

| id | question | options | recommendation | why |
| --- | --- | --- | --- | --- |
| D-a | Adopt "self-describing objects" as the basis of the orthogonal GUI? | yes / no / later | **yes** | prior art 3.2-3.13; collapses N x M to N + M |
| D-b | Command name | `DESCRIBE` / `DISPLAY STRUCTURE` extended / `AFIELDS()` | **`DESCRIBE`** (keep `DISPLAY STRUCTURE` as is; maybe an `AFIELDS()` function later for VFP familiarity) | SQL/Oracle/DuckDB users know `DESCRIBE`; STRUCTURE output is human text with its own contract |
| D-c | Where display hints live | A header / B DDATTR / C SYS tables / D sidecar | **C**, per DATABASE, authored in DDL JSON | dogfood, three-schema separation, protects core, matches SYSRULE ruling |
| D-d | Facts vs hints | hints can override facts / cannot | **cannot** | a caption may vary, a type may not |
| D-e | Provenance on every hint | yes / no | **yes** | UIDEF already requires it; stops guesses becoming "measurements" |
| D-f | Units | character cells / pixels / both | **character cells only** | xBase and ODBC display size are cells; pixels belong to the renderer |
| D-g | Domains (attribute sets) in v1 | yes / later | **yes** | Delphi/Progress lesson; far less to maintain |
| D-h | Captions localizable | message-catalog key + default / plain text | **key + default text** | ties into the messaging audit lane; no retrofit later |
| D-i | Lookups | hint only / value substitution | **hint only** | Access lesson |
| D-j | Live vs generated | read live / generate UI source | **read live** | Rails/Clarion/PowerBuilder staleness |
| D-k | Output forms in v1 | JSON + TABLE + TEXT / JSON only | **all three** | JSON for web/MCP, TABLE for dogfood and UIDEF binding, TEXT for the shell and manual proofs |
| D-l | First phase | D1 (no storage) / D2 first | **D1** | pays off immediately, no storage decision needed, proves the contract on three real consumers |

Open question for discussion (not a ruling yet): should `FIT` also report
a *record form* layout (label/value columns) for detail views in D3, or
leave detail layout to UIDEF? Recommended: report it, marked
`derived:fit_v1`, because TUIs need it most and have no UIDEF today.

## 8b. Dogfooding, giants, and legal (Derald, 2026-12-14 7 PM PT)

Derald's meaning of dogfooding: **reuse our own code and ideas wherever
possible, to normalize**. Standing on the shoulders of giants is good, and
so is staying legal. Applied to this lane:

**Reuse of our own code and ideas (nothing new where something exists):**

| need | reuse, not reinvent |
| --- | --- |
| hint vocabulary + closed-set rule | UIDEF `PROPS` keys (`caption`, `mask`, `columnwidths`, `readonly`) and its "unknown key noted, not used" rule; DESCRIBE uses the same key names |
| provenance | UIDEF `PROVENANCE` (`authored/imported/inherited`) extended, not a second scheme |
| per-database catalog tables | the AIF-184 `SYSRULE`/`SYSRULEBIND` pattern (folder, sealing, inheritance) |
| authoring source | DDL schema_json_v1 (one source), loaded by `DDL CREATE/APPLY`, as for SYSRULE |
| rules shown in the UI | `rule_ref` points at SYSRULE, never restates the rule |
| captions in other languages | the messaging catalog (msgid), not a new string store |
| width math | the existing `field_column_width()` in LIST becomes THE shared function (D1) |
| result types of expressions | the SQLSEL/ODBC result-metadata code that already computes type/size/display size |
| function signatures | SYSFUNC gets arg/result type columns instead of a new function catalog |
| AS TABLE output, scripting | x64 tables, IMPORTSQL/SQLSEL, pydottalk for Python consumers |
| tests | the spec registry (`DESCRIBE` spec), ODBC regression, curated suite |

**Giants:** take the *ideas*, which are free to use: data schema vs UI
schema (JSON Forms), layered annotations (OData/Fiori), catalog-as-tables
(PowerBuilder, VFP DBC), schema labels and formats (Progress), domains
(Delphi), runtime interpretation (Django). All are credited in section 9.

**Legal:** ideas, architectures and the general concept of a field caption
are not owned by anyone. What can be owned is *expression*: documentation
text, code, and possibly distinctive vocabulary files. So:
- use our own names (`SYSDISPDOM`, `SYSDISPFLD`, `describe_v1`), not
  `PBCatCol` or `UI.LineItem`;
- write our own docs and examples, never paste vendor text;
- if we ever import an outside file or code (for example an OData
  vocabulary file or the JSON Forms library for the web renderer), check its
  licence first and record it in the third-party credits page, as for
  Chinook (MIT);
- interoperability wire formats (ODBC `SQL_DESC_LABEL`, JDBC
  `getColumnLabel`, JSON Schema `title`) are published standards meant to be
  implemented, so filling them is fine.

## 9. Credits (house rule: everyone gets credited)

Ideas borrowed here, to be credited in the manual when they land: Progress
Software (OpenEdge/4GL schema labels and formats), SoftVelocity (Clarion
data dictionary), Sybase/SAP/Appeon (PowerBuilder extended attribute
tables), Microsoft (FoxPro DBC, Access field properties, ODBC), Borland/
Embarcadero (Delphi TField, BDE Data Dictionary), Oracle (JDBC
ResultSetMetaData), ANSI/SPARC (three-schema architecture), Richard Pawson
(Naked Objects) and the Apache Causeway project, Django Software
Foundation, Rails, OASIS OData and SAP (vocabularies, Fiori elements),
JSON Schema and EclipseSource (JSON Forms).

## 10. Sources

- PowerBuilder extended attribute system tables: <https://docs.appeon.com/pb2019/connecting_to_your_database/ch13s06.html>, <https://docs.appeon.com/pb2021/pbug/ug66510.html>
- Apache Causeway UI layout and hints: <https://causeway.apache.org/userguide/3.1.0/ui-layout-and-hints.html>
- SAP OData UI vocabulary: <https://sap.github.io/odata-vocabularies/vocabularies/UI.html>; Common vocabulary: <https://sap.github.io/odata-vocabularies/vocabularies/Common.html>
- JSON Forms UI schema: <https://eclipsesource.com/blogs/2016/12/27/json-forms-day-2-introducing-the-ui-schema>
- House sources (measured 2026-12-14 PT, D:\code\ccode): `docs/manuals/developer/dev/dev-22-uidef-gui-language.md`, `src/cli/smartlist_output.cpp`, `include/gui/core/model.hpp`, `bindings/odbc/src/driver.cpp`, `src/xbase/x64_field_meta.cpp`, `dottalkpp/data/systems/cascade_erp/meta/*.ddl.json`, `docs/datadict/specs/DD084_DDICT_OBJECTS_REPRESENTATION_PLAN_v0.md`, `SYSFUNC_IMPORT_v1.csv`.
- VFP DBC, Access, Delphi, Progress, Clarion, ODBC, JDBC, Django and Rails facts are from their long-standing published documentation (not re-fetched in this pass).
