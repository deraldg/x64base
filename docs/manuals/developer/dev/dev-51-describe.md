# DEV-51 DESCRIBE and Self-Describing Objects

```yaml
page_id: DEV-51
title: "DESCRIBE and Self-Describing Objects"
status: DRAFT
review: PENDING
anchor: ANCHOR-DESCRIBE
last_verified: 2026-12-22
evidence_classes: [SOURCE, RUNTIME]
lane: self_describing_objects
related_lanes: [AIF-201, AIF-120]
related_chapters: [DEV-46, DEV-22, DEV-24, DEV-29, DEV-37]
summary: "DESCRIBE reports how each field of a table should be shown -- caption, format, width, hidden, help -- so the CLI, TUI, GUIs and ODBC clients all display it the same way."
```

How wide is this field, which way does it align, what is its caption, how is
its value formatted, should it be shown at all? This page explains the one
answer the engine now gives to those questions, where a database stores its
own answers, the `DESCRIBE` command that reports them, and which surfaces read
it. For the names of the screen parts themselves (grid, record view, status
bar, tooltip) see DEV-46; this page does not repeat them.

Design and rulings: `docs/maintenance/lanes/self_describing_objects/SELF_DESCRIBING_OBJECTS_DESCRIBE_SCOPING_V1.md`
(rulings D-a..D-l) and `docs/maintenance/lanes/self_describing_objects/DESCRIBE_UNIFY_SCOPE_V1.md`
(phase U, rulings U-a..U-h).

## 1. The problem: every surface decided display on its own

Before this lane, each surface that showed a field worked out its display on
its own. The scoping doc (section 0) measured the copies:

- LIST had its own width function (`src/cli/smartlist_output.cpp`), and its
  projection path (`cmd_smartlist.cpp`) had a second copy that had already
  drifted: the AIF-197 fix (a DateTime stored in 8 bytes displays 14; an
  Integer stored in 4 displays 11) reached one path and not the other, so
  `LIST <datetime field>` still cut the value to 8 characters
  (`include/cli/field_display.hpp`, header comment).
- The GUI snapshot (`gui_runtime_adapter.cpp`) sized columns from the stored
  length; the TUI browsers in `src/tv` padded and clamped widths themselves.
- The ODBC driver computed `SQL_DESC_DISPLAY_SIZE` itself; `SQL_DESC_LABEL`
  was the column name and `SQLColumns` REMARKS was always empty.
- `TRANSFORM()` returned its argument, so a display picture could not be
  applied anywhere (`DESCRIBE_UNIFY_SCOPE_V1.md`, section 1).

Nothing in the engine could answer "what is the caption, display width and
format of this field?", so every renderer guessed or restated it. The answer:
one description, reported by the engine, read by every surface -- N + M
instead of N x M.

## 2. The one answer: `cli::fielddisp`

`include/cli/field_display.hpp` is header-only (so the GUI core can use it
without linking the CLI) and holds the shared answer. Its two binding rules,
from the contract:

1. **Facts are not hints.** Name, type, length, decimals, nullable and primary
   come from the table and nothing may override them (ruling D-d). Display
   width, alignment, caption, format, hidden and help are hints that later
   layers may replace.
2. **Every hint says where it came from** (ruling D-e). The provenance string
   is `derived:<rule>`, `default:<rule>`, `domain:<NAME>`, `stored`, or
   `none` when nothing stated it. A renderer may trust `stored` and must treat
   `derived` as a guess.

Units are character cells, never pixels (ruling D-f); a renderer maps cells to
pixels with its own font.

The pieces:

| piece | what it answers |
| --- | --- |
| `kContract` | the contract version, `describe_v1` |
| `display_data_width(f)` | cells the value needs: T at least 18, I at least 11, otherwise the stored length |
| `display_data_width_rule(f)` | the provenance for that width (`derived:length`, `derived:type_T_displays_18`, `derived:type_I_displays_11`) |
| `display_width(a, field1)` | the value width widened for the six-cell `.NULL.` marker on a nullable field |
| `is_numeric_type(t)` | N F I B Y align right, everything else left |
| `FieldDescription` | one field: the facts, then each hint with its `_prov` |
| `describe_field` / `describe_fields` | the derived description of one field, or of every field of an area |

The header does NOT decide a surface's presentation policy: LIST's 24-character
header cap and projection clamps stay with LIST, which calls
`display_data_width()` for the part that is a fact.

**Pictures:** `include/cli/picture.hpp` (`cli::picture`, phase U2) is the one
formatter for `TRANSFORM()` pictures, used by `TRANSFORM()`,
`RecordView::formatted()` and the catalog writer (which refuses a bad picture
before storing it). It implements a stated subset of the VFP picture language
and refuses the rest by name (ruling U-c): function codes `@! @Z @B @J @I @R @$ @D`;
template characters `9 # * . , X ! A N L` and literals. Refused: every other
function code and the template characters `$` and `Y`.
**Fit:** `include/cli/field_fit.hpp` (D3a) turns the descriptions into a
character-screen layout, provenance `derived:fit_v1` (section 4).

## 3. Stored display properties, authored in the DDL

Phase D2 lets a database state its own hints (ruling D-c: per database, in
x64 tables, authored in the DDL schema JSON; the x64 header is untouched).
Contract: `include/cli/display_catalog.hpp`.

Two tables in the database's `schemas/` folder, on the AIF-184 rule-catalog
pattern (same database discovery, same supersede chain, same FLOCK):

- `SYSDISPDOM` -- one row per display **domain**, a named set of hints defined
  once and bound by many fields (ruling D-g).
- `SYSDISPFLD` -- one row per `TABLE.FIELD`, optionally naming a domain, with
  its own properties.

The properties (`src/cli/schema_json_v1.schema.json`, `$defs/display_props`
and `$defs/display_field`):

| key | type and limit | meaning |
| --- | --- | --- |
| `caption` | string, max 64 | the label shown for the field |
| `msgid` | string, max 64 | message-catalog key for a translated caption (ruling D-h; DEV-29) |
| `format` | string, max 64 | a `TRANSFORM()` picture, checked against the `cli::picture` subset |
| `align` | `left`, `right`, `center` | alignment |
| `width` | integer 1..99999 | display width in cells |
| `hidden` | boolean | leave the field out of grids |
| `help` | string, max 254 | one line for a status bar or tooltip |
| `domain` | string, max 32 (field only) | the domain this field binds |

Any other key is refused by name. A field carries a `"display"` object; the
schema carries a top-level `"domains"` array. From the regression fixture
`dottalkpp/data/systems/describe_fixture/DSCDOM.schema.json`:

```json
"domains": [
  { "name": "MONEY", "format": "999,999.99", "align": "right", "width": 10, "help": "An amount in dollars" }
],
"fields": [
  { "name": "PRICE", "type": "N", "length": 8, "decimals": 2,
    "display": { "domain": "MONEY", "caption": "Price" } },
  { "name": "SECRET", "type": "C", "length": 10,
    "display": { "hidden": true } }
]
```

**Layering**, lowest to highest: derived (D1) < domain < the field's own row.
A blank cell inherits. Each property a layer supplies is tagged `domain:<NAME>`
or `stored`. Facts are never touched.

**Databases and inheritance** follow AIF-184: a field's row comes from the
table's own (nearest) database; a domain it names is looked up nearest first up
the database chain, so a child database may use or shadow a parent's domain.

**Writing** the catalog:

```text
DDL CREATE DBF X64 <table.dbf> FROM <schema.json>
DDL DISPLAY FROM <schema.json> TO <table.dbf>
DDL VALIDATE <schema.json> USING <contract.schema.json>
```

`DDL CREATE DBF` writes the display rows after creating the table; `DDL
DISPLAY` writes them for a table that already exists; `DDL VALIDATE` checks the
display blocks with the writer's own rules, no table needed. History is a
supersede chain: a change retires the live row (`ACTIVE = F`) and appends a new
one; writing what is already live writes nothing. A schema with one bad
property is refused whole, with nothing stored.

**Reading** the catalog: phase U3 split the reader
(`include/cli/display_catalog_read.hpp`, `src/cli/display_catalog_read.cpp`)
from the writer (`src/cli/display_catalog.cpp`), so the GUI core and the ODBC
driver link only the reader plus `rule_catalog.cpp` -- no identity, no table
fence, no JSON (ruling U-f). `load()` reads one database's catalog;
`overlay()` lays the stored layers over a derived `FieldDescription`.

## 4. The command: DESCRIBE

Syntax, from `src/cli/cmd_describe.cpp` (usage block and `DESCRIBE USAGE`):

```text
DESCRIBE
DESCRIBE <alias>
DESCRIBE [<alias>] AS JSON
DESCRIBE [<alias>] AS TEXT
DESCRIBE [<alias>] AS TABLE <out.dbf>
DESCRIBE [<alias>] FIT <cols>x<rows> [AS JSON]
DESCRIBE AGENT <name> [AS JSON]
DESCRIBE FUNCTION <name> [AS JSON]
DESCRIBE COMMAND <name> [AS JSON]
DESCRIBE EXPR <expression> [AS JSON]
DESCRIBE SQLSEL SELECT ... [FIT <cols>x<rows>] [AS JSON]
DESCRIBE VIEW <name> [FIT <cols>x<rows>] [AS JSON]
DESCRIBE USAGE
```

With no alias it describes the current area. Status: experimental; it
mutates no table data.

- **AS TEXT** (the default) prints one row per field: the facts, then width,
  alignment and caption, with bracketed notes for a domain, format, help or
  hidden, a `hints from:` line listing every provenance used, and which
  database the stored properties came from.
- **AS JSON** prints the `describe_v1` document, keys in contract order.
- **AS TABLE `<out.dbf>`** writes one X64 row per field, with provenance
  columns. A relative path lands under TMP; it never overwrites.
- **FIT `<cols>x<rows>`** (D3a) adds how the fields lay out on a character
  screen of that size, in TEXT or JSON only (refused with AS TABLE). Grid:
  chrome 3 lines (header, divider, status), hidden fields skipped, column width
  = max(display width, caption), capped at the screen and flagged cut,
  one-cell gap, packed in field order onto pages of columns. Record form:
  chrome 2 lines, label = widest caption, `" : "`, value = rest of the line,
  two-up when the widest value fits in half the line. It reads no rows. The
  size must be 20..1000 columns by 5..500 rows.
- **AGENT** describes an agent object's contract; it belongs to another lane
  (AIF-204) and shares only the verb.
- **FUNCTION `<name>`** (D4, 2026-12-22) reports what a function takes and
  returns: each argument's name, type and whether it is required or repeats,
  the result type, and how wide the result can be with the rule behind that
  width. The declared types live in one table,
  `src/cli/expr/function_signature.cpp` (`include/cli/expr/function_signature.hpp`);
  the evaluator does not read it, so it describes and never decides. The text
  and examples come from the function catalog. A name the catalog documents but
  the engine cannot call is reported as such, and a disagreement about argument
  counts is printed as a warning. An open table whose alias is FUNCTION is
  still described by a bare `DESCRIBE FUNCTION`.
- **COMMAND `<name>`** (DQ-0069, 2026-12-22) reports the forms a command
  accepts, read from its usage contract in the HELP store: the fixed words, the
  blanks to fill in, which may be left out or repeated, and the allowed values
  where the usage line lists them. It also says what the command changes. The
  marks it reads are the contracts' own (`<blank>`, `[optional]`, `A|B`,
  `...`; `include/cli/usage_line.hpp`). A usage line outside those marks is
  reported as text with the reason and never guessed at. Names match exactly,
  or by a declared alias. It runs nothing, and a new form shows after the next
  `CMDHELP BUILD`.
- **EXPR `<expression>`** (D4, 2026-12-22) reports what an expression over the
  current table returns: type, decimals, width, whether it can be NULL, and the
  fields it reads. It reads the field list and never a row
  (`src/cli/expr/expression_type.cpp`). The rules that decide text, date and
  date-time results are the evaluator's own; function results come from the
  declared types above. When decimals are given, the width is that of the value
  shown with that many decimals. An expression that cannot run is refused with
  the reason: unknown field or function, wrong argument count, mixed types. One
  that reads a memory variable, a block or a macro is refused too, because its
  result is known only when it runs, and so is one that calls a DEFFN function,
  which declares no result type.
- **SQLSEL `SELECT ...`** (D4, 2026-12-22) reports the columns of a query,
  which may read the workspace's views (2026-12-22). **The query runs** over the open tables and its rows are dropped, so a slow query is a
  slow describe. Only SELECT is taken. Type, length and decimals are SQLSEL's
  own. A column that copies a table field takes that field's hints, stored ones
  included; its caption is dropped when an AS alias renames it. A computed
  column takes the width of its widest value (`measured:rows`, or
  `default:no_rows` when the query returned none).
- **VIEW `<name>`** (DQ-0263, 2026-12-22) reports the columns a reader of that
  view gets, as `SQLSEL SELECT * FROM <name>` returns them, in the SQLSEL shape
  above; the JSON object is `kind: view` with its name, text, row count and
  `read_only`. The view runs once. `DESCRIBE <name>` does the same when no open
  table has that alias. An open table of the same name wins, as it does in
  SQLSEL, and `DESCRIBE VIEW` then says so.
- In EXPR and SQLSEL the words `AS JSON`, `AS TEXT` and `FIT <c>x<r>` at the end
  of the line belong to DESCRIBE.
- Refused by name, not yet built: `ORDER` and `WORKSPACE` objects.

Example, the DESCRIBE_STORED fixture after `DDL CREATE` (expected block DSS-T2,
graded exactly in `src/cli/cmd_regression.cpp`):

```text
DESCRIBE DSCDOM  (describe_v1)
kind: table  file: DSCDOM.dbf  records: 0  fields: 4
#  FIELD   TYPE   LEN DEC  NULL  KEY      WIDTH  ALIGN  CAPTION
1  ID      N        6   0  no    -            6  right  ID
2  NAME    C       20   0  no    -           20  left   Customer name
3  PRICE   N        8   2  no    -           10  right  Price  [domain=MONEY format=999,999.99 help]
4  SECRET  C       10   0  no    -           10  left   SECRET  [hidden]
hints from: derived:length derived:type_numeric default:name derived:type_text stored domain:MONEY
stored display properties: 3 field(s) from database describe_fixture
```

PRICE is N(8,2), but its width is 10 because the MONEY domain says so; the
fact (length 8) is unchanged. The same verb exists in Oracle, MySQL, DuckDB,
Snowflake, Spark and Db2 and in ISO SQL dynamic SQL; those report facts only.
The display hints are this engine's addition.

## 5. Who reads it now

Each step landed as its own PR (`git log --oneline --grep=AIF-201`).

| surface | what it takes from the description | step |
| --- | --- | --- |
| LIST, both paths | the value width, from `cli::fielddisp` | D1 |
| FIELDS, STRUCT, DBAREA | their facts from `describe_fields`; text byte-identical (ruling U-a) | U1 |
| `FIELDS CAPTIONS` | an opt-in column with the stored caption, `-` where none | extra |
| `TRANSFORM()` | real pictures through `cli::picture` | U2 |
| GUI snapshot (`src/gui/core`) | stored caption, width, align, msgid, format, hidden, help; formatted display values | U4 |
| ODBC `SQLColumns` | REMARKS = stored help (ODBC 0.3.6) | U5a |
| ODBC result labels | `SQL_DESC_LABEL` = stored caption for a result column that copies a field under its own name; NAME unchanged (ODBC 0.3.8) | U5b |
| TUI BROWSETV, RECORDVIEW, RECORD windows; wx browse grid and record view | caption as header or label, format, hidden left out of browse grids, help as a wx tooltip | U6 |
| TUI browse grid | column widths from `fit()` | D3b |
| house GUI (ArcticTalk Workbench, `gui/uidef`) | captions, formats, hidden, align, widths; grid and record view sized with FIT | D3 |
| Cascade ERP sample app | captions and display domains on every table and view; its UIDEF stream grids read DESCRIBE | D5a |
| the default form (Cascade app, File, Open table...) | everything: a table with no designed screen gets one from its description alone, and can be edited there | D5 |

What does NOT change: **LIST, SMARTLIST and DISPLAY stay raw** (ruling U-b:
field names as headers, stored data -- the VFP split); **FIELDMGR SHOW is
engine core and untouched** (ruling U-g); the TV edit window keeps raw values
because it edits the stored value. A table with no stored hints renders as
before.

## 6. Proofs

Regression specs, all in the `kRegressionSpecs` list of
`src/cli/cmd_regression.cpp`, scripts under `dottalkpp/data/scripts/`. All are
explicit-run until soaked:

| spec | script | what it grades |
| --- | --- | --- |
| `DESCRIBE` | `describe_regression.dts` | D1: TEXT exact (T displays 14, I 11, nullable widens to `.NULL.`, PRIMARY), the JSON document parsed and compared whole, five refusals, LIST shows a DateTime whole; D4: DESCRIBE FUNCTION text and refusals exact, the JSON of YEAR compared whole; DESCRIBE EXPR and DESCRIBE SQLSEL text, refusals and JSON exact, the record pointer unmoved |
| `DESCRIBE_STORED` | `describe_stored_regression.dts` | D2: DDL CREATE stores rows; stored caption and `domain:MONEY` hints; JSON provenance; DDL DISPLAY re-run writes nothing; a child database resolves the parent's domain; a misspelled key refused; AS TABLE; DDL VALIDATE; FIELDS CAPTIONS; DESCRIBE SQLSEL carries the stored caption and domain |
| `DESCRIBE_FIT` | `describe_fit_regression.dts` | D3a: FIT 80x25 and 132x43 exact, the JSON fit block, FIT 1000x8, six refusals |
| `DESCRIBE_COMMAND` | `describe_command_regression.dts` | DQ-0069: TUPTALK's forms exact, four refused usage lines with their reasons, an alias, the refusals, the JSON compared whole; on a private HELP store built from source by the spec |
| `FIELD_REPORTS` | `field_reports_regression.dts` | U1: FIELDS, STRUCT and DBAREA text graded raw, byte for byte |
| `DESCRIBE_VIEW` | `describe_view_regression.dts` | DQ-0263: a view over a join and over a view (names, source fields, FIT, the JSON object), a view inside DESCRIBE SQLSEL, no rows, the refusals, an open table of the same name, the record pointer unmoved |
| `TRANSFORM_PICTURE` | `transform_picture_regression.dts` | U2: number and text pictures, refusals |

Fixtures `dottalkpp/data/systems/describe_fixture` (with `child/`) and
`describe_fit_fixture` are erased at both ends of a run. Run one from the clone
root with `./datarun.ps1 -CommandLines 'REGRESSION RUN DESCRIBE_STORED'`.

Outside the registry: the ctest `dottalkpp_function_signature_test` (D4) fails
when a built-in function has no declared types, when a declared one does not
exist, or when a real call returns something wider or of another type than
declared. It also fails when a row of `SYSFUNC.dbf` disagrees with the declared
types: `ARG_TYPES` ("text X, count N optional"), `RES_TYPE`, `WIDTH_RULE` and
`DETERMIN` are written by `metacollect` from `function_signature.cpp`, so the
types can be read as data, for example
`SQLSEL SELECT CAN_NAME, ARG_TYPES FROM SYSFUNC WHERE RES_TYPE = "D"`.
`dottalkpp_expression_type_test` (D4) holds what DESCRIBE EXPR says
against the evaluator's own answers; `dottalkpp_usage_line_test` (DQ-0069)
holds the usage-line reader to "reads completely, or refused with a reason"; the ctests `odbc_result_labels` (U5b) and
`uidef_describe_test` (`gui/uidef/workbench_describe_test.cpp`). Cloud proof
transcripts for D1, D2, U1-U4, U5a and U6 are in `labtalk/proofs/runs/`
(`20261214_aif201_describe_*_cloud.txt`).

## 7. Open rulings and what is NOT done

Not built (each needs an owner go):

- **D4, the rest** -- `FUNCTION`, `EXPR`, `SQLSEL` and the SYSFUNC type columns
  are built. `ORDER` and `WORKSPACE` are refused by name and not scheduled.
- **D5, the rest** -- the wx default form is built, editing included. The same
  form in the Tk, HTML and cell renderers, and UIDEF inheriting from DESCRIBE,
  are not.
- **`LOCALE <id>`** is in the scoping doc's proposed syntax, not the command;
  **lookups** (ruling D-i, hint only) are in the proposed answer shape, not the
  stored properties.

Recorded open items:

- SQLSEL reports text for the result of a function it has no type for: `YEAR`,
  for example. DESCRIBE EXPR says number and DESCRIBE SQLSEL says text for the
  same call (measured 2026-12-22). Changing SQLSEL's answer changes what ODBC
  clients see, so it needs its own owner decision.
- Function catalog against engine (found 2026-12-22 by the D4 check, not
  fixed): `ATC` and `LIKE()` are documented but fail when called; `AT`'s
  documented third argument is refused; `COALESCE`, `NVL` and `IFNULL` work in
  conditions and in SQLSEL but have no catalog entry.
- The FIELDS header is fixed text and does not follow its name-column width.
  `FIELD_REPORTS` records it as is, not endorsed; fixing it is a separate owner
  decision.
- Two contract copies differ: `src/cli/schema_json_v1.schema.json` (the one
  `DDL VALIDATE` accepts, with the display properties) and
  `src/schemas/spec/schema_json_v1.schema.json` (older, none).
- The catalog writer restates the supersede template of
  `rule_catalog_write.cpp`; a shared helper is owed.
- Cascade: an ODBC regression and an Access re-check of the new labels and
  REMARKS were owed on the Windows host when the captions landed.
- FIT: wide glyphs count one cell; dates display at their stored length, as
  LIST does (`DESCRIBE_FIT`, NOT CLAIMED).
- UIDEF findings from D5a, not fixed: `BINDING` is C(64) and cuts long column
  lists in silence; SOURCE aliases must equal table basenames.

Closed since the scoping doc was written: DBAREA now names T I Y B F from the
house type registry (`FIELD_REPORTS`), and `SQL_DESC_BASE_COLUMN_NAME` names
the field under an AS alias.

## 8. References

- Design and status: the two lane docs named at the top (section 0b of the
  scoping doc is the build table).
- Code: `src/cli/cmd_describe.cpp`, `include/cli/field_display.hpp`,
  `include/cli/field_fit.hpp`, `include/cli/picture.hpp`,
  `src/cli/describe_function.cpp`, `src/cli/expr/function_signature.cpp`,
  `src/cli/describe_query.cpp`, `src/cli/expr/expression_type.cpp`,
  `include/cli/display_catalog.hpp`, `src/cli/display_catalog.cpp`,
  `include/cli/display_catalog_read.hpp`, `src/cli/display_catalog_read.cpp`,
  `src/cli/cmd_ddl.cpp`, `src/cli/schema_json_v1.schema.json`.
- Cascade: `tools/cascade_erp/generate_display.py`,
  `dottalkpp/data/systems/cascade_erp/scripts/cascade_erp_display.dts`,
  `gui/uidef/author_cascade.py`, `gui/uidef/uidef_wx.py`.
- Chapters: DEV-46 (screen-part names), DEV-22 (UIDEF, the per-screen override
  layer), DEV-24 (primary keys), DEV-29 (`msgid`), DEV-37 (ODBC driver).
