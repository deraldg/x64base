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
| create and load, record provenance | `DDL CREATE DBF X64 <stage>\<T>.dbf FROM <schema.json> SEED CSV <src> EMIT SIDECARS` (SEED CSV runs `IMPORTSQL FILE ... DELIM COMMA`: quoted CSV, memo text) |
| read it back | `EXPORT TO <file> MEMO TEXT` (block reads through RowSource) |

The owner's follow-up the same evening was "ddl" and "why are you not dogfooding our own
system": the first M1 built its own CREATE + load steps and two catalog tables (FMTMAP,
FMTSRC) for facts DDL already has a place for. They were retired on 2026-12-16 (PR 291 added
the two DDL pieces that were missing). Where a table came from now lives in the DDL sidecars
EMIT SIDECARS writes beside it:

| Sidecar | What it holds |
| --- | --- |
| `<T>.ddl.json` | the fields, each with `source_name` = its header in the source file |
| `<T>.load.json` | `source{}`: path, `sha256`, `bytes`; `result{}`: `rows_written` |
| `<T>.schema.copy.json` | the schema_json_v1 the table was built from |
| `<T>.indexes.json` | declared indexes (metadata only) |

`<T>.load.json` `schema.path` names the run's staging schema, which is removed after a
successful run; `<T>.schema.copy.json` is the kept copy.

Python adds only what the engine does not do:

- **Build in staging and publish only after a check (F-i).** The table is built in
  `<dest>\.xfmt_staging\<T>_<stamp>_*\`. The engine's own read-back of that table is then
  compared with the source, cell by cell, under the rule below. Only when every cell
  passes are the table's files moved into `<dest>`. A failed run publishes nothing and
  keeps its staging folder for inspection. A run that passes removes it.
- **An independent check.** Python's `csv` module parses the source file and the read-back
  file. It is used only to check the result, never to load data.
- **Source identity check.** The SHA-256 DDL prints for the source must equal the one
  Python computed for the file it checked, or nothing is published.
- **The schema is the contract.** A `--schema` field that already has `source_name` must
  match the source's header in that position, or the run is refused before anything is
  created.

## Use (from the clone root)

    python -m tools.xfmt csv-in  <source.csv> --table <NAME> --dest <folder>
                                 [--schema <schema.json>] [--overwrite] [--keep-staging]
    python -m tools.xfmt csv-out <table.dbf> <out.csv> [--original-names] [--keep-staging]

- `--schema` gives a schema_json_v1 file to use instead of the engine's profile. Use it
  when a column must keep its text, for example ZIP codes with leading zeros.
- `--original-names` writes the header from `<T>.ddl.json` (`source_name`), so the CSV gets
  back the source's own column names.
- The engine is the staged runtime copy `dottalkpp\bin\dottalkpp.exe`; run `.\datarun.ps1`
  once to stage it. Set `XFMT_DOTTALKPP` to use a different one.
- Engine commands split on spaces, so a path that holds a space is refused before anything
  runs.

    python -m tools.xfmt json-in  <source.json|.ndjson> --table <NAME> --dest <folder>
                                  [--format JSON|NDJSON] [--schema <schema.json>] [--overwrite]
    python -m tools.xfmt json-out <table.dbf> <out.json|.ndjson> [--format JSON|NDJSON]
                                  [--original-names]

Self-checks (temp folders only): `python -m tools.xfmt.test_xfmt_csv` (XF_T1 .. XF_T9) and
`python -m tools.xfmt.test_xfmt_json` (XJ_T1 .. XJ_T7).

## JSON and NDJSON (M2)

The engine reads and writes JSON rows itself (2026-12-16 PT, owner card "Engine EXPORT/IMPORT
JSON"): `IMPORTSQL FILE <src> TO <T> FORMAT JSON|NDJSON`, `DDL CREATE ... SEED JSON|NDJSON`, and
`EXPORT TO <file> JSON|NDJSON`. JSON is one array of flat objects (RFC 8259); NDJSON is one object
per line (JSON Lines, jsonlines.org). json-in/json-out wrap them exactly as csv-in/csv-out wrap the
CSV commands: profile, `DDL CREATE ... SEED ... EMIT SIDECARS`, `EXPORT ... NDJSON` read-back,
check with Python's `json` module, publish. json-in also marks a field `"nullable": true` when its
key is ever `null` in the source, because JSON null loads as NULL.

What the engine refuses (nothing is written): a key that matches no field, a nested object or
array, a value whose JSON type does not suit its field (string for C M D T, number for N F I B Y,
true/false for L), and `null` into a field not declared NULL.

## JSON equivalence rule, version 1

A read-back record equals the source record when every field passes its rule:

1. **null** is NULL and reads back as `null`, and only `null` reads back as `null`.
2. **M (memo).** The string must match exactly (CRLF inside the string becomes LF).
3. **C (character).** Trailing spaces are not kept. A missing key and `""` are the same.
4. **Blank.** A missing key on a number, date or logical field reads back missing: EXPORT leaves
   a blank value out of the object, and IMPORTSQL reads a missing key as blank.
5. **N / F / I / B / Y.** Numbers are equal by value (`12.5` = `12.50`). The engine keeps the
   source's digits (the parser's own text, not a double), so EXPORT writes the field's stored
   decimals, for example `12.50` in an N(8,2).
6. **L.** `true` and `false` only.
7. **D.** An ISO `YYYY-MM-DD` string, read back the same.
8. **Structure.** Key order, white space and the array/one-per-line form are not kept. Keys are
   matched through `source_name`; without `--original-names` the read-back keys are the x64 field
   names.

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
   are skipped. Headers are compared through `source_name`, not by text: the x64 field
   name is the engine's normalized name (upper case, any other character becomes `_`).

Byte-for-byte checks belong to the source's hash in `<T>.load.json`, not to the table.

## Known limits (M1)

- If two headers normalize to the same name, IMPORTSQL SCHEMA refuses the file. F-k says
  such names should get a `~n` suffix instead; that is not built yet.
- Writes to a table with memo fields go one row at a time until the bulk-write lane's
  PR 4 (`include/cli/bulk_rows.hpp`, `writes_memo_payloads`).
- DDL SEED CSV refuses a source with a header and no data rows (it removes a table that
  loaded no rows), so csv-in cannot make an empty table from a header-only file.
- pydottalk has no block read, so the converters do not read tables through it. They use
  `EXPORT ... MEMO TEXT` instead.
