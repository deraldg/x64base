# Data format import and export -- lane scoping (AIF-206, V1)

Status: SCOPED; rulings F-a..F-m APPROVED 2026-12-15 PT by member.derald (decision card
"Approve all, EXPORT fix first", 8:37 PM PT). M0 step F-f LANDED (PR 286). No converter code yet.
Owner `member.derald`; steward `member.ai.claude.cowork`.

This document keeps three things apart (ruling F-h): the SUPPORT POLICY (section 1), the
IMPLEMENTATION STATUS (section 3, measured, per format) and the ROADMAP (section 4).

## 1. Support policy (ruling F-m)

x64base imports and exports common personal, business, geospatial, genealogy and structured-data
formats through converters outside the engine; the engine stays format-agnostic, and only the shared
paths (DDL, IMPORT, EXPORT, the memo store) change in core.

Canonical equivalence (F-d) is a project-wide principle: a round trip is judged against a WRITTEN
equivalence rule for the format, never against "it looks the same".

## 2. Decisions already made (agnostic-planner contract)

A reader with no session memory can execute this lane from this section. Every ruling below is
APPROVED; do not re-derive them.

AMENDED 2026-12-16 PT (owner: "ddl", "why are you not dogfooding our own system"). Where a ruling
says FMTMAP or FMTSRC, read the DDL sidecars that EMIT SIDECARS writes beside the table instead:
FMTMAP = <T>.ddl.json fields[] "source_name" (from the schema_json_v1 field of the same name);
FMTSRC = <T>.load.json source{} "sha256" and "bytes". No separate catalog tables are built. The
rulings' intent (original names kept, source identity kept) is unchanged.

F-a  Text fallback = plain UTF-8 text memo (DTX TextUtf8). Promise is canonical, not byte-exact:
     line breaks inside values come back as LF, empty and absent memo are the same. Exact source
     bytes, when needed, go to FMTSRC. FMTMAP is the only sub-format catalog by default; the
     in-text "@x64fmt:<name>" first line is used only when a table must describe itself without
     FMTMAP, and then a payload whose own text starts with "@x64fmt:" is escaped by a leading
     "@x64fmt:raw" line, so the converter never misreads user content as a header.
F-b  Python package tools/xfmt/ outside the engine. Reads through pydottalk, writes through
     generated DDL schema_json_v1 + IMPORT. Python's json module for JSON.
F-c  No GDAL, and no Shapefile in the early milestones at all.
F-d  Each format declares its own written equivalence rule (CSV: the F-a rule). Round-trip tests
     compare against that rule; byte checks only against FMTSRC. Every rule must list, in writing:
     whitespace and line endings, key or column order, optional and default fields, and any type
     narrowing (e.g. JSON number -> N(p,s)). Anything not on the list must round-trip exactly, and a
     value that would be narrowed beyond the list is refused, not silently changed.
F-e  Order: M0 the F-f EXPORT memo-text lane and the F-j strict read land FIRST, before any
     converter. M1 CSV with memo text (Codex fixture list) proven both directions. M2 JSON/NDJSON on the
     same fixture. Then SQLite, GeoJSON, vCard, GEDCOM 5.5.1 as separate milestones. Everything else
     stays on the long list.
F-f  EXPORT memo text = opt-in clause (working name EXPORT ... MEMO TEXT). Default output unchanged.
     Unreadable or binary memo = the export refuses, naming row and field. Small engine lane, own PR
     and spec. LANDED: PR 286.
F-g  Lane number claimed at landing: AIF-206 (claimed 2026-12-15 PT with this doc).
F-h  Doc lands at docs/maintenance/lanes/data_formats/ by lane branch + PR after the rulings. It keeps
     three parts apart: support policy, implementation status (per format, measured), and roadmap.
F-i  NEW. Publish after verify: converter builds into a fresh destination folder, checks row count
     and reads back every memo, and only then moves the table and its sidecars into place. A partial
     IMPORT is a failed run; the destination is left for inspection, never published.
F-j  NEW. Strict memo read: add a pydottalk call that tells blank, text and unreadable/unsupported
     apart (raises on failure) instead of returning empty. Binding change, not core; same PR as F-f.
F-k  NEW. Names: 192 table / 256 field are the destination build limits. Original names always kept
     in FMTMAP; collisions after case folding or truncation get a ~n suffix (the engine's own fallback
     rule) and the mapping is recorded.
F-m  NEW. Interchange policy sentence, at the top of the lane doc: "x64base imports and exports
     common personal, business, geospatial, genealogy and structured-data formats through converters
     outside the engine; the engine stays format-agnostic, and only the shared paths (DDL, IMPORT,
     EXPORT, the memo store) change in core." Canonical equivalence (F-d) is a project-wide principle.
F-l  NEW. Phase 0 gates (must pass on a live build before M1 starts):
     G1 IMPORT of quoted CSV cells with line breaks and embedded quotes into memo fields;
     G2 whether EXPORT headers on an x64 table are the long logical names or the 10-byte tokens;
     G3 memo payloads above 64 KiB written by IMPORT and read back by pydottalk.

## 3. Implementation status (measured at development 3ebf30d, 2026-12-15 PT)

| Capability | Status | Evidence |
| --- | --- | --- |
| EXPORT CSV / PIPE / SDF | existing; memo fields write the stored value (x64: object id) | src/cli/cmd_export.cpp |
| EXPORT ... MEMO TEXT (CSV, PIPE) | LANDED PR 286; spec EXPORTMEMO; Windows check PASS (curated 39/39) | src/cli/cmd_export.cpp, src/cli/memo_display.cpp (read_memo_text_strict) |
| IMPORT (CSV, memo text, two-pass gate) | existing; CRLF inside a quoted cell comes back as LF | src/cli/csv.cpp read_record; src/cli/cmd_import.cpp |
| IMPORTSQL (comma/pipe/tab), MAP | existing; MAP was a stub (OI-075) until 2026-12-31 PT; it now reads a file by a map file (include/cli/import_map.hpp, spec IMPORT_MAP), and FORMAT SDF reads fixed widths (spec SDF_IMPORT). Until 2026-12-15 PT COMMA ignored quotes and FILE stored memo cells in the id slot (memos read back empty); fixed with spec IMPORTSQL_CSV (lane branch claude/importsql-quoted-csv) | src/cli/cmd_importsql.cpp |
| EXPORTSQL | stub | src/cli/cmd_importsql.cpp |
| DDL schema_json_v1 (types C N F D L M I B Y T) | existing; the converters' write path (F-b) | src/cli/cmd_ddl.cpp |
| pydottalk memo read | get_memo_text returns "" on failure; strict read = F-j, not built | bindings/pydottalk/src/module.cpp |
| pydottalk memo write | NOT possible (set() stages into the 8-byte id slot) | src/xbase/record_view.cpp DbArea::set |
| DDL SEED CSV provenance | 2026-12-16 PT, PR 291: schema field source_name -> <T>.ddl.json; SEED CSV source_bytes/source_sha256 -> OK lines and <T>.load.json; fixed SEED CSV memo attach and its false OK; spec DDL_SEED_CSV | src/cli/cmd_ddl.cpp, src/security/token_crypto.cpp |
| tools/xfmt csv-in / csv-out (M1) | built 2026-12-15 PT (PR 290) on engine commands; refit 2026-12-16 onto DDL CREATE ... SEED CSV ... EMIT SIDECARS, FMTMAP/FMTSRC retired; publish after verify; CSV equivalence rule v1 in tools/xfmt/README.md; self-check XF_T1..T9 9/9 on Linux | tools/xfmt/ |
| JSON / NDJSON rows (M2) | 2026-12-16 PT: IMPORTSQL FILE ... FORMAT JSON|NDJSON (second row reader into the same pass one and writer; SAX keeps number text), DDL SEED JSON|NDJSON, EXPORT JSON|NDJSON (block reads, memo text, blank left out); spec JSON_ROWS; tools/xfmt json-in/json-out, JSON equivalence rule v1, XJ_T1..T7 | src/cli/cmd_importsql.cpp, cmd_ddl.cpp, cmd_export.cpp; tools/xfmt/jsonfmt.py |
| GEDCOM, vCard, GeoJSON, XLSX, Parquet, shapefile | none in the tree | grep over .cpp/.hpp/.py |

Findings recorded while building M0 (not fixed; candidates for their own small lane):
- An x64 APPEND BLANK leaves eight spaces in an 8-byte memo slot. Plain EXPORT writes it as
  2314885530818453536 and LIST shows 23148855; expression readers return "" because the object does
  not exist. read_memo_text_strict names it as a blank memo.
- USE datadict/DDBASE (an x64 header beside a .dbt) creates an empty DDBASE.dtx beside a tracked
  fixture.

Phase 0 gates, measured 2026-12-15 PT on a Linux Release build (Windows not yet):
- G1 PASS. Quoted CSV cells with line breaks, blank lines, doubled quotes, edge spaces and tabs
  IMPORT into an x64 memo unchanged, except CRLF inside a cell -> LF (the F-a rule); EXPORT ...
  MEMO TEXT and IMPORT again keep every length.
- G2 PASS. EXPORT headers carry the full long field names; IMPORT maps columns by header name.
- G3 PASS. Memos of 70,000, 100,000 and 200,000 bytes round-trip; no 64 KiB limit on this path.
- Found alongside: IMPORTSQL ignored CSV quotes and stored memo cells in the id slot (memos read
  back empty). Fixed with spec IMPORTSQL_CSV, so M1 can create tables through engine commands.

M1 revised 2026-12-15 PT (owner: "you know we have csv support"): CSV in and out go through the
engine's own commands (IMPORTSQL SCHEMA / DDL CREATE, IMPORT, EXPORT ... CSV MEMO TEXT). Python in
tools/xfmt adds only what the engine lacks: FMTMAP/FMTSRC rows, build-in-staging and publish after
verify (F-i), and the fixture. Python's csv module appears only as an independent oracle in the
verify step, never as a loader.

M1 refit 2026-12-16 PT (owner: "ddl"): create + load is now one DDL command, DDL CREATE DBF X64
<stage>/<T>.dbf FROM <schema> SEED CSV <src> EMIT SIDECARS. The schema carries source_name per
field; the sidecars replace FMTMAP/FMTSRC (see the amendment in section 2). Dogfooding DDL this
way found two SEED CSV defects (no memo attach; OK printed after a failed import), fixed in PR 291.

## 4. Roadmap

| Step | What | Exit gate |
| --- | --- | --- |
| M0 | F-f EXPORT ... MEMO TEXT (DONE, PR 286); F-j strict pydottalk memo read | spec green on Linux and Windows |
| Phase 0 | gates G1-G3 (F-l); tools/xfmt skeleton (DONE) | G1-G3 measured on a live build |
| M1 | CSV with memo text, both directions (BUILT PR 290; DDL refit 2026-12-16; TSV later) | fixture: long names (over 10, 128, 192/256 bytes), UTF-8, quotes, LF and CRLF, blank and unreadable memos, payloads around 64 KiB; publish-after-verify (F-i) |
| M2 | JSON / NDJSON (BUILT 2026-12-16 in the engine: IMPORTSQL FORMAT, DDL SEED, EXPORT; xfmt json-in/out). Gap: a JSON array is parsed whole (SAX into text cells); NDJSON is per line | written equivalence rule (F-d) passes both ways |
| M3 | SQLite (DONE 2026-12-16; plan and state: section 4a) | SQLite equivalence rule v1 |
| M4 | GeoJSON (G1-G3 built 2026-12-16; plan and state: section 4b) | GeoJSON equivalence rule v1 |
| M5..M6 | vCard, GEDCOM 5.5.1, one milestone each | each with its own written rule |
| follow-up | binary-safe BLOB transfer, OI-094 (owner 2026-12-16: a distinct BLOB field type whose bytes live in the memo object store; header change needs a scope check first) | scoping note with rulings |
| later | the long list (XLSX, ODS, XML family, GPX/KML, GeoPackage, Parquet/Arrow, finance, library, health, logs, legacy) | not scheduled; Shapefile and GDAL excluded for now (F-c) |

## 4a. M3 SQLite plan (owner approved 2026-12-16 PT, rulings S-a..S-f as recommended)

Prior art in the tree, read before building:
- SQLITE command (src/cli/cmd_sqlite.cpp) over src/sqlite/sqlite_adapter. Before S1 the adapter
  always opened read-write with create, returned every value as text (NULL as ""), and had no binding.
- Two SQLite -> x64 generators: tools/cascade_erp/generate_dual_schema_contract.py and
  dottalkpp/data/systems/chinook/scripts/generate_chinook_mirror.py (declared type -> schema_json_v1,
  never value inference; NOT NULL -> required, else nullable; indexes; foreign keys -> relations;
  PSV feed with \N, then DDL CREATE + IMPORTSQL FILE ... NULL AS \N).
- schema_json_v1 already lists "SQLite" as an index engine.
Outside prior art (credit when adopted): SQLite type affinity rules and STRICT tables; the sqlite3
shell's .import/.dump; DuckDB's sqlite scanner.

Steps, one PR each, each with its own check:
| Step | What | State |
|---|---|---|
| S1 | adapter: OpenMode (ReadOnly never creates), typed cells (NULL/INTEGER/REAL/TEXT/BLOB) with declared types, bound parameters, prepared statements, BEGIN IMMEDIATE/COMMIT/ROLLBACK, identifier quoting; CTest dottalkpp_sqlite_adapter_test | built 2026-12-16 |
| S2 | DDL SCHEMA FROM SQLITE <db> TABLE <t> TO <schema.json> (one written declared-type rule in include/sqlite/sqlite_type_map.hpp, source_name, indexes, relations; unmapped type refused by name); spec SQLITE_SCHEMA | built 2026-12-16 |
| S3 | IMPORTSQL FILE <db> TO <T> FORMAT SQLITE TABLE <t> (third row reader, same passes; columns by name; BLOB refused; S-c NULL-to-blank count); DDL CREATE ... SEED SQLITE <db> TABLE <t> (load.json: type SQLITE, table, sha256, bytes); spec SQLITE_IMPORT. Found + fixed: a SEED with a missing source left the empty table behind | built 2026-12-16 |
| S4 | EXPORT [TO] <db> [TYPE] SQLITE TABLE <t> [REPLACE] (EXPORT has no TYPE keyword, so SQLITE is a format word like JSON; TYPE is accepted). Declared types chosen so S2 maps them back: C/V VARCHAR(n), M TEXT, I INTEGER, B DOUBLE, N/F(l,d) DECIMAL(l-2,d), Y DECIMAL(17,4), L BOOLEAN, D DATE, T DATETIME; F comes back as N. One prepared INSERT per row in one BEGIN IMMEDIATE transaction; block reads (row by row under SET FILTER); strict memo text. New database: side file <db>.exporting + rename; existing database: rollback on refusal. Spec SQLITE_EXPORT. Side finding: a binary I/Y/B reads 0, not blank, once any field of its row is replaced, so it exports 0 | built 2026-12-16 |
| S5 | xfmt sqlite-in / sqlite-out on the S2..S4 commands, publish-after-verify with Python sqlite3 as the oracle, SQLite equivalence rule v1 in tools/xfmt/README.md; self-check test_xfmt_sqlite XS_T1..T9 (fixtures built by Python sqlite3 in a temp folder). The engine-side SQLITE_ROWS spec became SQLITE_SCHEMA + SQLITE_IMPORT + SQLITE_EXPORT (S2..S4), each building its fixture with SQLITE EXEC | built 2026-12-16 |

Rulings:
- S-a One table per command; whole-database copy later, as an xfmt loop.
- S-b No type guessing from values: the declared-type rule or a refusal. BLOB columns are refused.
- S-c Blank N/D/L/T and x64 NULL export as SQLite NULL. On import, NULL into a nullable field is NULL;
  into a non-nullable field it is stored blank (as an empty CSV cell), with a count line.
- S-d Exported tables are plain, not STRICT (STRICT keeps only INTEGER/REAL/TEXT/BLOB/ANY and older
  readers cannot open it).
- S-e Export never overwrites an existing table unless REPLACE; side file, then rename.
- S-f The Cascade and Chinook generators stay as they are; moving them onto S2 is a later, separate ask.

## 4b. M4 GeoJSON plan (owner approved 2026-12-16 PT, rulings G-a..G-g as recommended)

Prior art in the tree: nothing spatial (no lat/lon, WKT or geometry code found by grep). Reused: the
JSON row reader and mapping in src/cli/cmd_importsql.cpp (IMPORTSQL FORMAT JSON), the EXPORT JSON
writer, DDL SEED/SCHEMA and the fixture-folder pattern (dottalkpp/data/json_rows/).
Outside prior art (credited): RFC 7946 GeoJSON, RFC 8142 GeoJSON Text Sequences, and the GDAL
GeoJSON and GeoJSONSeq drivers (properties become fields, geometry a column; GDAL also writes a
top-level "name" member on a FeatureCollection, which ruling G-f refuses).

Rulings:
- G-a The geometry is kept as its own GeoJSON text in memo GEOMETRY (compact, numbers as written).
  WKT can come later.
- G-b No LON/LAT fields are made.
- G-c Nested properties are refused, naming the feature and the property.
- G-d WGS84 only: a "crs" member is refused unless it names CRS84 or EPSG:4326. No reprojection, no GDAL.
- G-e Light checks: Feature/FeatureCollection shape, 2 or 3 numbers per position, closed polygon
  rings. Winding is kept as written.
- G-f The feature "id" goes into a field (ID). "bbox" is accepted and not stored (it can be
  recomputed). Any other extra member is refused.
- G-g Both FeatureCollection (.geojson) and GeoJSONSeq (one Feature per line, RS prefix allowed).

Steps, one PR each, each with its own check:
| Step | What | State |
|---|---|---|
| G1 | IMPORTSQL FILE ... FORMAT GEOJSON|GEOJSONSEQ (fourth row reader: a number-keeping JSON tree, the G checks, then the JSON rows mapping), IMPORTSQL SCHEMA profile (GEOMETRY proposed as M), DDL CREATE ... SEED GEOJSON|GEOJSONSEQ; spec GEOJSON_IMPORT (fixtures dottalkpp/data/geojson_rows/, schema geojson_rows.schema.json) | built 2026-12-16 |
| G2 | EXPORT [TO] <file> GEOJSON|GEOJSONSEQ GEOMETRY <field> [ID <field>] (memo or text geometry field; text or number id field, left out when blank); geometry text written as stored minus whitespace outside strings, numbers as written; blank/NULL geometry -> null; a geometry that fails IMPORTSQL's own checks (shared include/cli/geojson_tree.hpp, after a Copilot review) refuses the export (row, field, no file); other fields as properties by the JSON value rules; block reads, per row under SET FILTER; spec GEOJSON_EXPORT (exports re-seed through G1, bytes pinned) | built 2026-12-16 |
| G3 | xfmt geojson-in/out (tools/xfmt/geojsonfmt.py) on the G1/G2 commands, publish-after-verify with Python json (Decimal numbers) as the oracle, geojson-out checked against the table's own EXPORT NDJSON, --original-names; GeoJSON equivalence rule v1 in tools/xfmt/README.md; self-check test_xfmt_geojson XG_T1..T9 | built 2026-12-16 |

Gaps, stated: a FeatureCollection is parsed whole (GeoJSONSeq streams line by line); a numeric
feature id needs an N field named ID (a C field refuses it, as for JSON); there are no spatial
queries or indexes.

## 4c. M5 vCard plan (owner approved 2026-12-16 PT, rulings V-a..V-h as recommended)

Prior art in the tree: no vCard code (grep for vcard, vcf, jcard found only this roadmap). Reused:
the IMPORTSQL row-reader seam (map_json_records, pass one, the gates, the bulk writer), DDL SEED
... EMIT SIDECARS, schema_json_v1 relations, the EXPORT writer and xfmt.
Outside prior art (credited): RFC 6350 (vCard 4.0), RFC 2426 (vCard 3.0), the versit vCard 2.1
specification (QUOTED-PRINTABLE, CHARSET, bare parameters), RFC 6868 (parameter value encoding),
RFC 7095 jCard and RFC 6351 xCard (not built). Python vobject (Apache-2.0) and Java ez-vcard (BSD)
were read as references for exporter quirks; no code was copied. CardDAV (RFC 6352) is out of scope.

Rulings:
- V-a Two tables: CARD (one row per card: CARD_ID, VERSION, UID, FN, N_FAMILY, N_GIVEN,
  N_ADDITIONAL, N_PREFIX, N_SUFFIX, ORG, TITLE, BDAY) and CARDPROP (one row per property, lossless:
  CARD_ID, SEQ, GRP, NAME, PARAMS memo, VALUE memo). Templates schemas/vcard_card.schema.json and
  vcard_prop.schema.json declare CARDPROP.CARD_ID -> CARD.CARD_ID.
- V-b Read 2.1, 3.0 and 4.0. Write 4.0 by default, VERSION 3.0 on request, never 2.1.
- V-c VALUE is stored unescaped. Structured and list values (N, ADR, ORG, GENDER, CLIENTPIDMAP,
  CATEGORIES, NICKNAME, REQUEST-STATUS) keep their escapes except \n, so their separators stay
  readable; N is also split into the CARD columns.
- V-d Inline binary (PHOTO, LOGO, SOUND as base64 or data: URI) stays text, never decoded, until
  the BLOB type (OI-094).
- V-e CARD_ID is the card's ordinal in the file. UID is a column. Duplicates are not merged.
- V-f X- and unknown properties are kept. Refused, naming the card and line: missing BEGIN, END or
  VERSION; a line with no colon; a 3.0/4.0 card with no FN; bad QUOTED-PRINTABLE or base64.
- V-g 3.0 and 4.0 are UTF-8. 2.1 CHARSET may be UTF-8, ISO-8859-1 or Windows-1252 (decoded to
  UTF-8); any other charset is refused.
- V-h Output is CRLF, folded at 75 octets without splitting a UTF-8 character, properties in stored
  order. The equivalence rule ignores folding, line ends, parameter order and case, and escaping form.

Steps, one PR each, each with its own check:
| Step | What | State |
|---|---|---|
| V1 | IMPORTSQL FILE ... FORMAT VCARD|VCARDPROP (fifth row reader over the shared parser include/cli/vcard_parse.hpp), IMPORTSQL SCHEMA profile (PARAMS/VALUE M, VERSION text), DDL CREATE ... SEED VCARD|VCARDPROP, the two schema templates; spec VCARD_IMPORT (fixtures dottalkpp/data/vcard_rows/, -text) | built 2026-12-16 |
| V2 | EXPORT [TO] <f.vcf> VCARD [VERSION 3.0|4.0] from a CARDPROP-shaped table (src/cli/export_vcard.cpp): one card per CARD_ID in CARD_ID/SEQ order, stored VERSION rows replaced, text escaped, structured values with their stored escapes, URI values as stored, base64 -> data: URI in 4.0 (ENCODING=b kept in 3.0), PARAMS as stored, CRLF, folded at 75 octets without splitting UTF-8; no FN (3.0: no N) refuses; side file + rename; spec VCARD_EXPORT (exports re-seed through V1, bytes pinned) | built 2026-12-16 |
| V3 | xfmt vcard-in/out (tools/xfmt/vcardfmt.py): vcard-in = two DDL SEEDs (VCARD, VCARDPROP) from the shipped schema templates in staging, NDJSON read-back, source SHA-256 checked, both tables published or neither; vcard-out = EXPORT VCARD + NDJSON, file re-read, CRLF and 75-octet lines checked; independent Python vCard reader (RFC 6350/2426/6868 + 2.1, Python codecs) as the checker; vCard equivalence rule v1 in tools/xfmt/README.md; self-check test_xfmt_vcard XV_T1..T10 | built 2026-12-16 |

Found by V3 (2026-12-16 PT, Linux): DDL SEED / IMPORTSQL FILE with a target stores a text value longer than its C field cut short with no message (a 90-character FN into CARD.FN C(80): IMPORT: OK, Rows imported: 1). xfmt catches it (the value does not match the source, nothing is published). Owner ruling the same day: refuse; IMPORTSQL now refuses the whole load and names the line, column and field (PR 310).

Gaps, stated: no CardDAV sync, no merging of duplicate contacts, no decoding of PHOTO/LOGO/SOUND
bytes; a nested card (2.1 AGENT with an embedded vCard) is refused; the CARD table must have every
CARD column (an unknown key is refused, as for JSON). EXPORT writes PARAMS as stored, so 3.0-only
parameter forms (TYPE=pref, TYPE=INTERNET) are not rewritten for 4.0; a CRLF inside a value comes
back as one line break.

Owner ruling 2026-12-16 PT ("refuse"): IMPORTSQL FILE with a target, and so every DDL SEED format,
refuses the whole load when a text value is longer than its C field, naming the line, column and
field; width counts bytes, trailing spaces do not (src/cli/cmd_importsql.cpp; spec IMPORTSQL_CSV
IQ_T9/T10). Found by xfmt vcard-in: a 90-byte FN was stored in CARD.FN C(80) cut short with
IMPORT: OK. The store gate (field_store_validation) still truncates for REPLACE, and the plain
IMPORT command is unchanged.

## 4d. M6 GEDCOM plan (owner approved 2026-12-16 PT, rulings D-a..D-i as recommended)

Prior art in the tree: no GEDCOM code (grep for gedcom, ged, ansel, INDI found only unrelated
text). Reused: the IMPORTSQL row-reader seam (map_json_records, pass one, the gates, the bulk
writer, the refuse-on-long-text rule), DDL SEED ... EMIT SIDECARS, schema_json_v1 relations, and the
vCard pattern (one header-only parser, one FORMAT per table shape, shipped templates).
Outside prior art (credited): the FamilySearch GEDCOM 7.0 specification (7.0.18, Apache-2.0,
Intellectual Reserve, Inc.; no spec text or test file copied into the tree), GEDCOM 5.5.1 (1999,
re-released 2019) and GEDCOM 5.5.5 (gedcom.org, 2019); ANSEL is ANSI/NISO Z39.47 with the GEDCOM
5.5.1 additions (BE, BF, CD, CE, CF, FC). The ANSEL table was cross-checked against the MIT Python
package "ansel" 1.0.0 (David Haney); ged4py (MIT) and gedcom7 were read as references; python-gedcom
(GPLv2) was not used as a model. No code was copied. The Latin composition table in the parser was
generated from Unicode 15.1 data with Python's unicodedata.

Rulings:
- D-a Four tables: GEDLINE (lossless, one row per line: REC_ID, SEQ, LEVEL, XREF, TAG, PATH, VALUE
  memo), INDI (XREF, NAME, GIVEN, SURNAME, SEX, BIRT_DATE, BIRT_PLAC, DEAT_DATE, DEAT_PLAC), FAM
  (XREF, HUSB, WIFE, MARR_DATE, MARR_PLAC) and FAMCHILD (FAM_XREF, CHIL_XREF, ORD). Templates
  schemas/gedcom_line, gedcom_indi, gedcom_fam, gedcom_child .schema.json declare FAM.HUSB and
  FAM.WIFE -> INDI.XREF and FAMCHILD -> FAM and -> INDI.
- D-b Read 5.5.1, 5.5.5 and 7.0 (5.5 is read as 5.5.1). Write back the version the file came in.
- D-c UTF-8, ASCII, UTF-16 and ANSEL in (ANSEL decoded to UTF-8, accents composed: NFC for Latin
  letters); UTF-8 out, HEAD.CHAR changed to UTF-8 on export.
- D-d CONT and CONC joined into one VALUE (CONT is a line break); @@ decoded on read (5.5.x
  everywhere, 7.0 only at the start of a value) and re-encoded on write.
- D-e Refused, naming the line: no HEAD, no TRLR, text after TRLR, a level jump, a duplicate id, an
  orphan CONT/CONC, CONC in 7.0, an unknown version or CHAR. A pointer to a record not in the file
  is kept and counted; @VOID@ is kept in GEDLINE and stored blank in HUSB, WIFE and CHIL_XREF.
- D-f Dates are stored as GEDCOM text, never as D fields.
- D-g Custom tags (underscore, 7.0 extension tags) are kept as GEDLINE rows.
- D-h No privacy filter (gap): files often hold living people; ours are invented.
- D-i Our own fixtures (dottalkpp/data/gedcom_rows/, -text); the FamilySearch test files are used
  only as outside input on Grimwood.

Steps, one PR each, each with its own check:
| Step | What | State |
|---|---|---|
| D1 | include/cli/gedcom_parse.hpp, IMPORTSQL FILE ... FORMAT GEDLINE|GEDINDI|GEDFAM|GEDCHILD (sixth row reader), IMPORTSQL SCHEMA profile (VALUE M, ids text), DDL CREATE ... SEED of the same names (a shape with no rows keeps its empty table), the four templates; spec GEDCOM_IMPORT | built 2026-12-16 |
| D2 | EXPORT [TO] <f.ged> GEDCOM from a GEDLINE-shaped table: lines rebuilt in REC_ID/SEQ order, CONC at 255 for 5.5.x, CONT only for 7.0, @@ re-encoded, CRLF, UTF-8; spec GEDCOM_EXPORT | planned |
| D3 | xfmt gedcom-in/out: four tables published or none, independent Python GEDCOM reader as the checker, GEDCOM equivalence rule v1, self-check XD_* | planned |

Notes from D1: TAG is stored as written, not upper-cased as the plan first said, because 7.0 tags
are case-sensitive and GEDLINE is the lossless shape. GIVEN and SURNAME come from NAME.GIVN and
NAME.SURN when present, else from the text before and between the slashes of the first NAME; BIRT,
DEAT and MARR columns read the first such event. Leading spaces before a level are skipped in 5.5.x
and refused in 7.0.

## 5. Name map (FMTMAP) and source store (FMTSRC) -- SUPERSEDED 2026-12-16

Not built. The DDL sidecars hold the same facts (section 2 amendment). The proposal is kept below
as the record of what was planned.

    FMTMAP: TABLE C(192), FIELD C(256), SRC_NAME M, LOGICAL C(256), TOKEN C(10),
            FORMAT C(32), SUBFMT C(32), MEMOMODE C(8), SRCHASH C(64)
    FMTSRC: SRCHASH C(64), FORMAT C(32), SRCNAME M, BYTES M

Defined by a DDL schema_json_v1 file when Phase 0 starts, not by hand.

## 6. Reviews and credits

The plan was reviewed against the source three times on 2026-12-15 PT: Codex (four points, all
verified in source), and two outside AIs whose authors were not named. Their texts, ASCII-normalized,
and the first-draft review are kept outside the tree in the project files
(data-formats/DATA_FORMAT_PLAN_REVIEW_V1.md, sections 6, 8 and 9).
Libraries named for later milestones (nlohmann-json, sqlite3, pugixml, OpenXLSX, Apache Arrow,
DuckDB, GDAL) get a credit line when, and only when, one is adopted.
