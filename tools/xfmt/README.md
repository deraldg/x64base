# tools/xfmt -- format converters outside the engine

Lane: data formats, AIF-206. Lane doc:
`docs/maintenance/lanes/data_formats/DATA_FORMAT_SUPPORT_SCOPING_V1.md`
(rulings F-a .. F-m).

## Rule: the engine does the table work

The converters create, load and read every table only through engine commands.
This was the owner's ruling on 2026-12-15 PT ("you know we have csv support").

| Step | Engine command |
| --- | --- |
| profile a CSV, propose a schema | `IMPORTSQL SCHEMA <src> DELIM COMMA` |
| create the table | `DDL CREATE DBF X64 <stage>\<T>.dbf FROM <schema.json>` |
| load it | `IMPORTSQL FILE <src> TO <T> DELIM COMMA` (quoted CSV, memo text) |
| read it back | `EXPORT TO <file> MEMO TEXT` (block reads through RowSource) |
| catalog rows | `IMPORT` into FMTMAP / FMTSRC, created by DDL from `schemas/` |

Python adds only what the engine does not do:

- **Build in staging and publish only after a check (F-i).** The table is built in
  `<dest>\.xfmt_staging\<T>_<stamp>_*\`. The engine's own read-back of that table is then
  compared with the source, cell by cell, under the rule below. Only when every cell
  passes are the table's files moved into `<dest>`. A failed run publishes nothing and
  keeps its staging folder for inspection. A run that passes removes it.
- **An independent check.** Python's `csv` module parses the source file and the read-back
  file. It is used only to check the result, never to load data.
- **FMTMAP / FMTSRC (F-a, F-k).** FMTMAP keeps each column's original header beside the
  x64 field name the engine gave it, in source order. FMTSRC records the source file's
  SHA-256, path, size and row count. Both are x64 tables in `<dest>`, defined by
  `schemas/*.schema.json`.

## Use (from the clone root)

    python -m tools.xfmt csv-in  <source.csv> --table <NAME> --dest <folder>
                                 [--schema <schema.json>] [--overwrite] [--keep-staging]
    python -m tools.xfmt csv-out <table.dbf> <out.csv> [--original-names] [--keep-staging]

- `--schema` gives a schema_json_v1 file to use instead of the engine's profile. Use it
  when a column must keep its text, for example ZIP codes with leading zeros.
- `--original-names` writes the header from FMTMAP, so the CSV gets back the source's own
  column names.
- The engine is the staged runtime copy `dottalkpp\bin\dottalkpp.exe`; run `.\datarun.ps1`
  once to stage it. Set `XFMT_DOTTALKPP` to use a different one.
- Engine commands split on spaces, so a path that holds a space is refused before anything
  runs.

Self-check: `python -m tools.xfmt.test_xfmt_csv` (cases XF_T1 .. XF_T8, temp folders only).

## CSV equivalence rule (F-d), version 1

The read-back value equals the source value when, and only when, the rule for the field's
type says so. Anything this list does not cover is refused, not changed.

1. **Line endings.** CRLF inside a cell is LF. The engine's CSV reader joins the physical
   lines of a quoted cell with LF.
2. **M (memo).** The text must match exactly after rule 1: spaces, tabs, blank lines and a
   trailing line break are all kept. An empty cell is a blank memo.
3. **C (character).** Trailing spaces are not kept, because a C field is space-padded.
   Leading spaces are kept.
4. **N / F / I / B / Y (numbers).** The source must be a canonical decimal: an optional
   `-`, no leading zeros (`0` alone is allowed), and an optional fraction. The value must
   be numerically equal (`12.5` = `12.50`). A value such as `007` or `+5` is refused,
   because the number would lose its text.
5. **D (date).** `YYYY-MM-DD` or `YYYYMMDD` in the source; the read-back is `YYYYMMDD`.
6. **L (logical).** `T TRUE Y YES 1` read back as `T`, and `F FALSE N NO 0` as `F`, in any
   case. The source's spelling is not kept.
7. **Empty cells** stay empty. An empty L cell may read back as `F`.
8. **Structure.** A UTF-8 BOM before the header is dropped. Blank lines between records
   are skipped. Headers are compared through FMTMAP, not by text: the x64 field name is
   the engine's normalized name (upper case, any other character becomes `_`).

Byte-for-byte checks belong to FMTSRC (the source's hash), not to the table.

## Known limits (M1)

- If two headers normalize to the same name, IMPORTSQL SCHEMA refuses the file. F-k says
  such names should get a `~n` suffix instead; that is not built yet.
- Writes to a table with memo fields go one row at a time until the bulk-write lane's
  PR 4 (`include/cli/bulk_rows.hpp`, `writes_memo_payloads`).
- pydottalk has no block read, so the converters do not read tables through it. They use
  `EXPORT ... MEMO TEXT` instead.
