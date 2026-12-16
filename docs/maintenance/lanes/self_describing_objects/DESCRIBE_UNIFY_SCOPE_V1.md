# DESCRIBE phase U ("unify"): one description, every consumer -- scope and rulings

Status: DONE (filed 2026-12-15 PT). Rulings U-a..U-h approved 2026-12-14
8:56 PM PT ("yes on all, but protect our code"); U1-U6 built and merged
2026-12-14/15, U5 split into U5a (REMARKS, ODBC 0.3.6) and U5b (result labels,
ODBC 0.3.8). What was built, with proofs: section 0b of
`SELF_DESCRIBING_OBJECTS_DESCRIBE_SCOPING_V1.md`. The text below is the scope
as written before any code. AIF-201, lane self_describing_objects. 2026-12-14 PT.
Owner asked "5. go" for: move the field reports, LIST and ODBC onto the shared
description, and apply the stored format through RecordView.

## 1. What was measured (development 2de6290, 2026-12-14 PT)

| consumer | where | what it prints today | uses cli::fielddisp? |
| --- | --- | --- | --- |
| FIELDS | src/cli/cmd_fields.cpp | # name type len dec, own setw | no |
| STRUCT | src/cli/cmd_struct.cpp | # name type len dec + index info, fixed widths 12/4/4/4 | no |
| DBAREA | src/cli/cmd_dbarea.cpp | # name type-name len dec, fixed widths | no |
| TABLEMETA | src/cli/tabledata.cpp | key : value facts, types only | no |
| DDICT FIELDS | src/cli/cmd_ddict.cpp | the data-dictionary catalog rows (not the live table) | no, and should not: it reports the catalog |
| DISPLAY STRUCTURE | src/cli/cmd_display.cpp | field list | no |
| FIELDMGR SHOW | src/xbase/fields_mgr.cpp | field list | no; lives in ENGINE CORE (src/xbase) |
| RECORDVIEW (TUI) | src/tv/cmd_recordview.cpp | name : value per field, own name width | no |
| LIST / SMARTLIST | src/cli/smartlist_output.cpp, cmd_smartlist.cpp | value width | YES since D1 (width only) |
| GUI snapshot | src/gui/core/gui_runtime_adapter.cpp | display_width, caption, align | YES, derived hints only (gui_core cannot link the stored catalog) |
| ODBC | bindings/odbc/src/driver.cpp:1308-1322, 1352+ | LABEL = field name, DISPLAY_SIZE = its own math, REMARKS empty | no (driver links xbase/memo/xindex + a few cli files) |
| RecordView (value formatter) | include/cli/record_view.hpp | trims C, trims N, D as YYYYMMDD, L as bool | n/a |

FINDING: TRANSFORM() is a pass-through placeholder (src/cli/expr/fn_string.cpp:16
says so; dt_transform returns its argument). So a stored "format" (a TRANSFORM
picture such as 999,999.99) cannot be applied anywhere yet. That is the real
work behind "apply the stored format through RecordView".

FINDING: the field reporters print FACTS only (name, type, length, decimals),
each with its own column widths. They do not print hints. Moving them onto
describe_fields buys one fact source (and x64 logical names, PRIMARY, nullable
read one way), not new output.

## 2. Plan, in order (each step its own PR, each with a spec and a negative control)

U1  Field facts from one place. FIELDS, STRUCT, DBAREA, DISPLAY STRUCTURE,
    TABLEMETA's field facts and the TUI RECORDVIEW name column read
    cli::fielddisp::describe_fields. Text byte-identical: guarded by capturing
    each report on fixture tables before and after (golden transcript spec).
    FIELDMGR SHOW is left alone (engine core; see U-g).
U2  TRANSFORM, for real. One C++ function cli::picture::apply(value, type,
    picture) implementing a defined subset of the VFP picture language
    (function codes @! @Z @B @J @I @R @$ @^ and template characters 9 # X ! A
    L N , . $ *). TRANSFORM() uses it; RecordView gains formatted(fid0, desc)
    that applies the stored format through it. Spec with a table of
    picture/value/expected rows (VFP behaviour from its docs, credited).
U3  Split the display catalog into a READER (no identity, no fence; only
    rule_catalog path walk + DBF read) and the WRITER (DDL). The reader is what
    ODBC and gui_core can link.
U4  GUI snapshot overlays stored hints (caption, width, align, hidden, format
    via U2).
U5  ODBC: SQL_DESC_LABEL = caption, SQL_DESC_DISPLAY_SIZE = display width,
    SQLColumns REMARKS = help. Column NAME stays the field name. New driver
    release (0.3.5) for both flavors, run through REGRESSION RUN ODBC_DRIVER.
U6  TUI browse/RECORDVIEW use caption and format (after U2).

## 3. Rulings needed (recommendations marked)

U-a  Old reports keep their text byte-identical; only the fact source moves.
     RECOMMEND yes (specs and people read them).
U-b  LIST / SMARTLIST / DISPLAY stay RAW: field names as headers, stored data,
     no stored caption or format. Captions and formats apply in BROWSE, the GUI,
     ODBC labels and the TUI record view. RECOMMEND yes: this is the VFP split
     (DBC captions show in BROWSE and forms, never in LIST) and keeps every
     existing LIST spec stable.
U-c  TRANSFORM implements a stated SUBSET of the VFP picture language, refusing
     (not ignoring) codes outside it, with the subset listed in its usage.
     RECOMMEND yes.
U-d  TRANSFORM is a fix to an existing function, so TRANSFORM() output changes
     for every script that already passes a picture (today they get the value
     back unchanged). RECOMMEND yes, called out in release notes; measure first
     how many tracked scripts call TRANSFORM with a picture.
U-e  ODBC labels follow the stored caption. RECOMMEND yes, released as 0.3.5.
     Clients like Access and DBeaver will show "Customer name" over the column
     whose name is still NAME.
U-f  Split the catalog reader out (U3) rather than linking the CLI into ODBC
     and gui_core. RECOMMEND yes.
U-g  FIELDMGR SHOW (engine core) is NOT touched in this phase. RECOMMEND yes;
     protective of the core. Revisit only with your scope check.
U-h  Order U1 -> U2 -> U3 -> U4 -> U5 -> U6. RECOMMEND yes; U1 is smallest
     and proves the shared source, U2 is the biggest real gap.

## 4. Not in this phase

FIT (D3), non-table objects (D4), UIDEF inheriting from DESCRIBE (D5).
