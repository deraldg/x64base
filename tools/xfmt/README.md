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

    python -m tools.xfmt sqlite-in  <db.sqlite> --source-table <t> --table <NAME> --dest <folder>
                                    [--schema <schema.json>] [--overwrite]
    python -m tools.xfmt sqlite-out <table.dbf> <db.sqlite> --table <t> [--replace]

    python -m tools.xfmt geojson-in  <source.geojson|.geojsons> --table <NAME> --dest <folder>
                                     [--format GEOJSON|GEOJSONSEQ] [--schema <schema.json>] [--overwrite]
    python -m tools.xfmt geojson-out <table.dbf> <out.geojson|.geojsons> [--geometry <field>]
                                     [--id <field>] [--format GEOJSON|GEOJSONSEQ] [--original-names]

    python -m tools.xfmt vcard-in  <source.vcf> --table <NAME> --dest <folder> [--overwrite]
    python -m tools.xfmt vcard-out <NAME>PROP.dbf <out.vcf> [--version 4.0|3.0]

Self-checks (temp folders only): `python -m tools.xfmt.test_xfmt_csv` (XF_T1 .. XF_T9),
`python -m tools.xfmt.test_xfmt_json` (XJ_T1 .. XJ_T7), `python -m tools.xfmt.test_xfmt_sqlite`
(XS_T1 .. XS_T9), `python -m tools.xfmt.test_xfmt_geojson` (XG_T1 .. XG_T9) and
`python -m tools.xfmt.test_xfmt_vcard` (XV_T1 .. XV_T10).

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

## SQLite (M3)

The engine reads and writes SQLite itself (AIF-206 section 4a, rulings S-a..S-f, 2026-12-16 PT):
`DDL SCHEMA FROM SQLITE <db> TABLE <t> TO <schema.json>` (the declared-type rule),
`IMPORTSQL FILE <db> TO <T> FORMAT SQLITE TABLE <t>`, `DDL CREATE ... SEED SQLITE <db> TABLE <t>`
and `EXPORT TO <db> SQLITE TABLE <t> [REPLACE]`. One table per command. sqlite-in copies the
database into staging (so the oracle and the engine read the same bytes), lets the engine write the
schema and load it, reads it back with `EXPORT ... NDJSON`, and checks every row against Python's own
`sqlite3` module opened read-only. sqlite-out exports into a staging database first, checks it the
same way against the table's NDJSON, and only then publishes: a new file is moved into place; an
existing database gets the table from a second engine EXPORT (one transaction, all or nothing).

## SQLite equivalence rule, version 1

A read-back row equals the SQLite row when every column passes its rule (columns are matched
to fields through `source_name`, normalized like a CSV header):

1. **NULL** reads back as `null` in a field declared NULL. In a field not declared NULL it is
   stored blank (ruling S-c) and reads back blank.
2. **Text into C / M.** C drops trailing spaces; M must match exactly.
3. **Empty text into a number, date, logical or datetime** reads back blank.
4. **Numbers.** Equal by exact value: `12.5` = `12.50`, but `12.5` stored as `13` in an N(4,0)
   is a mismatch (narrowing is refused, nothing published). B compares as a double.
5. **L.** 1/0 (or true/false, yes/no, T/F, Y/N) read back as true/false.
6. **D.** ISO `YYYY-MM-DD`, read back the same.
7. **T.** An ISO datetime; a zone offset is converted to UTC, as the engine stores it
   (`2009-01-01 10:20:30+02:00` reads back `20090101082030`).
8. **BLOB** goes into a BLOB field (type W, DQ-0084 B3; this replaces ruling S-b's refusal). It reads
   back from NDJSON as `{"base64": "..."}` and must decode (strict RFC 4648) to the same bytes.
Out direction (sqlite-out): the same rules, with the x64 table as the source; a blank number,
date, logical or datetime is SQL NULL there (ruling S-c).

## GeoJSON and GeoJSONSeq (M4)

The engine reads and writes GeoJSON itself (AIF-206 section 4b, rulings G-a..G-g, 2026-12-16 PT):
`IMPORTSQL FILE <src> TO <T> FORMAT GEOJSON|GEOJSONSEQ`, `DDL CREATE ... SEED GEOJSON|GEOJSONSEQ`
and `EXPORT TO <file> GEOJSON|GEOJSONSEQ GEOMETRY <field> [ID <field>]`. GEOJSON is one
FeatureCollection (or one Feature) per RFC 7946; GEOJSONSEQ is one Feature per line with a leading
RS (0x1E), per RFC 8142. One feature is one row: its properties by key, its `id` in ID, and its
geometry as GeoJSON text in memo GEOMETRY (null geometry is NULL). geojson-in / geojson-out wrap
them as json-in / json-out do; the oracle is Python's `json` module with numbers as Decimal.
geojson-out checks the engine's GeoJSON against the table's own `EXPORT ... NDJSON` before it
publishes, and `--original-names` puts the source property keys back (numbers stay as written).

What the engine refuses (nothing is written): a nested property (G-c), a `crs` other than
CRS84/EPSG:4326 (G-d), a position that is not 2 or 3 numbers or an open polygon ring (G-e), any
member RFC 7946 does not define other than `bbox` (G-f), a property whose key maps to GEOMETRY
(or to ID when the feature has an id), and a bare geometry with no Feature. EXPORT applies the same
geometry checks (include/cli/geojson_tree.hpp), so every file it writes re-seeds.
Credits: RFC 7946, RFC 8142, and the GDAL GeoJSON and GeoJSONSeq drivers (properties as fields,
geometry as a column).

## GeoJSON equivalence rule, version 1

A read-back feature equals the source feature when:

1. **Properties** pass the JSON equivalence rule (above), field by field, keys matched through
   `source_name`.
2. **id.** A string id reads back as the same text (trailing spaces dropped, C field); a number id
   reads back equal by value (N field). A feature with no id reads back with none.
3. **geometry.** The stored text parses to the same geometry object: the same members and nesting,
   numbers equal by value (`1e2` = `100`), member order ignored. The engine stores the text with
   every number as written, so the text itself also comes back unchanged apart from the white space
   outside strings. `null` reads back as `null`.
4. **Not kept:** `bbox` (it can be recomputed from the geometry), an accepted WGS84 `crs`, member
   order, white space, and the FeatureCollection/GeoJSONSeq form.
5. **Winding** of polygon rings is kept as written; nothing is re-oriented (G-e).

## vCard (M5)

The engine reads and writes vCard itself (AIF-206 section 4c, rulings V-a..V-h, 2026-12-16 PT):
`IMPORTSQL FILE <src> TO <T> FORMAT VCARD|VCARDPROP`, `DDL CREATE ... SEED VCARD|VCARDPROP` and
`EXPORT TO <file> VCARD [VERSION 4.0|3.0]`. A file becomes two tables (V-a): `<NAME>` holds one
row per card (CARD_ID, VERSION, UID, FN, the five N parts, ORG, TITLE, BDAY) and `<NAME>PROP`
holds every property of every card in order (CARD_ID, SEQ, GRP, NAME, PARAMS, VALUE). The
schemas are the shipped templates `dottalkpp/data/schemas/vcard_card.schema.json` and
`vcard_prop.schema.json`, with the table names set.

vcard-in loads both tables in staging with one DDL SEED each, reads both back with
`EXPORT ... NDJSON`, checks the engine's source SHA-256, and publishes **both tables or neither**.
vcard-out runs `EXPORT ... VCARD` on a property table, reads the file back and checks it against
the table's own `EXPORT ... NDJSON` before it moves the file into place; it also checks CRLF line
ends and lines of 75 octets or less. VERSION 2.1 is read, never written (V-b).

The checker is an independent vCard reader in `vcardfmt.py`, written from RFC 6350 (4.0),
RFC 2426 (3.0), the versit vCard 2.1 specification (QUOTED-PRINTABLE, CHARSET, bare parameters)
and RFC 6868 (^n ^^ ^' in parameter values), decoding with Python's own codecs (`cp1252`,
`latin-1`, `base64`). It shares no code with the engine's reader.

## vCard equivalence rule, version 1

A stored property equals the source property when:

1. **Order and identity.** Cards are numbered 1..n in file order (CARD_ID); properties are
   numbered 1..n in card order (SEQ). GRP and NAME match (NAME upper case).
2. **Parameters** compare as parsed structures: names case-insensitive, parameter order ignored,
   a repeated parameter merged into one value list (value order kept), quotes and RFC 6868
   carets decoded, ENCODING values case-insensitive. ENCODING=QUOTED-PRINTABLE/8BIT/7BIT and
   CHARSET are consumed by decoding and not kept.
3. **Values.** Folding (CRLF + one space or tab), 2.1 soft line breaks and line ends do not count.
   QUOTED-PRINTABLE and CHARSET (UTF-8; ISO-8859-1 and Windows-1252 in 2.1) are decoded to UTF-8.
   Text values compare unescaped; structured and list values (N, ADR, ORG, GENDER, CLIENTPIDMAP,
   CATEGORIES, NICKNAME, REQUEST-STATUS) compare with their escapes, except that `\n` is a line
   break (V-c). Base64 values compare as base64 text without white space (V-d). VERSION rows
   hold the card's version.
4. **Writing (vcard-out).** VERSION rows are replaced by the chosen version. In 4.0 a base64 value
   becomes `data:<media type>;base64,<text>` (media type from TYPE: a TYPE with a slash as is,
   else image/ or audio/ for SOUND, else application/octet-stream), ENCODING is dropped and, for
   PHOTO, LOGO, SOUND and KEY, TYPE too. In 3.0 a base64 value keeps ENCODING=b, and a `data:`
   value with no VALUE parameter gets VALUE=uri. A CR LF or CR inside a value reads back as LF.
5. **The CARD row** holds the first UID, FN, TITLE and BDAY values, the five N components
   (unescaped) and the non-empty ORG components joined with "; ". A C field compares without
   trailing spaces; a value longer than its field does not match, so the tables are not
   published. Since PR 310 the engine refuses such a load itself (owner ruling "refuse");
   before it, the engine stored the value cut short and only this check caught it.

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
