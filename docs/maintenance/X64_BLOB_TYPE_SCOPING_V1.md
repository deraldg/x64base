# A native BLOB field type for x64 -- scoping V1

Status: **scoping only, no source changed. RULINGS B-0..B-o APPROVED AS RECOMMENDED by the owner 2026-12-17 PT (decision card "Approve all as recommended"). Phase B0 (engine core) starts only on the owner's separate go.**
Owner: `member.derald`. Author: `member.ai.claude` (project thread "Scope a native BLOB type for x64").
Date: 2026-12-17 (PT). Baseline measured: `development` at `2ccc2589c` in `D:\code\ccode` (read only).
Dev queue: **DQ-0084** (feature, rulings approved, no deadline). Lane: AIF-070 (memo lane, per ruling G-g). Parent ticket: OI-094.

Evidence tiers: *source* = read in source, cited `file:line`; *outside* = vendor documentation; *proposed* = this design.

---

## 0. The question in plain words

Derald asked: "did we add blob as a type in x64base for odbc (where blob is not our object memo)".

Short answer: **no.** ODBC shows a BLOB column today, but only for a memo (`M`) field that carries the VFP
"binary" flag. x64 has no BLOB field of its own, and no command can create one: the only x64 tables with a
binary memo are the ODBC test fixtures, which make one by patching a header byte by hand.

This document scopes a real one: a declared `BLOB` field type, separate from the memo, so that a plain memo
(text, or one of the engine's own objects such as a MINIDB) never holds user bytes, and a BLOB never holds
anything else.

## 1. Two earlier rulings point different ways -- please confirm the later one

| When | Ruling | What it said |
|---|---|---|
| 2026-12-04 | **G-e** (`docs/maintenance/GENERAL_FIELD_FPT_READS_SCOPING_V1.md:283`) | "NO declared type. Binary is a property of the x64 object memo (DTX): an M field with the binary flag." The missing piece was a stored content type. |
| 2026-12-16 | **OI-094 direction** (`coordination/OPEN_ITEMS.md:97`, "gold standard") | "A distinct declared BLOB field type, its bytes stored in the existing memo object store as Binary objects ... a plain M memo never holds bytes." The letter and header rulings come to the owner before any build. |

Today's question ("where blob is not our object memo") matches the 12-16 direction. This scope follows it and
asks ruling **B-0** to record that it replaces G-e. Both agree on the important part: **the bytes live in the
DTX object store.** They differ only on whether the schema declares the type.

## 2. Prior art in the tree (measured)

**Storage already speaks binary.**
- The DTX sidecar has a payload kind for it: `dtx::PayloadKind::Binary = 0x0002` (`include/memo/dtx_format.hpp:46`), alongside `TextUtf8`. Each object header records kind, byte count, an optional CRC32 and `previous_version_of` (copy-on-write versions).
- `MemoStore::update_binary_id` appends a Binary object, copy-on-write, never rewrites (`src/memo/memostore.cpp:522`; WM-10b, AIF-177).
- `MemoStore::get_payload_id` reads either kind (`include/memo/memostore.hpp:83`); `get_text_id` and the strict reader refuse a Binary object by name (`include/memo/memo_text_strict.hpp:53`).
- `memo_object.hpp:53` already classifies a content type (`application/octet-stream` default), but nothing persists it (the G-e gap).

**The record slot is ready.** An x64 `M(8)` holds a raw little-endian uint64 object id (`include/xbase_64.hpp:230`). `xbase/x64_memo_slot.hpp` owns the one predicate that says how to read a memo slot (rule R149). A BLOB slot can be the same 8 bytes.

**Binary today = a flag on M.**
- `decode_field_flags` reads descriptor byte 18 bit `0x04` as "binary" (autoincrement `0x0C` excluded first) (`include/xbase_vfp.hpp:209`), and x64 (version `0x64`) carries that byte (`include/xbase_vfp.hpp:192`).
- SQLSEL's `field_is_binary_memo` = memo + that flag (`src/cli/sqlsel_statement.cpp:11763`); UPDATE/INSERT write Binary objects for it (`:12034`) and refuse to overwrite a binary object in a text memo (`:12014`), and refuse to overwrite an engine container (MINIDB, workspace snapshot, SESSION posture: `memo_text_is_container`, `:11770`).
- **No writer sets the flag.** The ODBC fixture says so: "The engine has no writer for a binary memo, so the fixture ... sets the VFP binary flag (0x04) on the NOTES descriptor" (`bindings/odbc/tests/fixture.hpp:50`).

**The type catalog.** `include/datatype_index.hpp:371`: `W "Blob"`, `StorageFamily::Blob`, SQL name `BLOB`, flagged `TF_VFP_ONLY`; support MSDOS None, FOX26 None, VFP Planned, **x64 Planned**, SQL ReadWrite, TupTalk Planned. `Q "VarBinary"` (`:358`) is the same, all Planned. The catalog row is documentation only: `support_for()` has no callers outside the header (`:346` comment).
**The create gate.** `supports_type_now` for `Flavor::X64` accepts C N F D L M I B Y T and nothing else (`src/xbase/dbf_create.cpp:762`). `CREATE` (`src/cli/cmd_create.cpp:337`), DDL (`src/cli/cmd_ddl.cpp:1004`) and the rewrite specs (`include/xbase/rewrite_specs.hpp:184`) all go through it, so one switch decides what DDL may declare.

**ODBC.**
- Read: `W` and `G` map to `SQL_LONGVARBINARY` (`bindings/odbc/src/driver.cpp:936`), type name `BLOB` (or `GENERAL`) (`:1165`), not searchable (`:1370`), both listed by SQLGetTypeInfo at 2,147,483,647 bytes (`:1673`); bytes move as `SQL_C_BINARY` (ODBC-018, ruling D7).
- Write: a binary parameter binds only to a binary SQL type, otherwise `07006` (`:1914`), and reaches `update_binary_id` through SQLSEL (WM-10b).

**Import and export refuse bytes on purpose.**
- SQLite type map: `BLOB` -> "BLOB columns are refused (ruling S-b)" (`include/sqlite/sqlite_type_map.hpp:157`); IMPORTSQL refuses a BLOB value (`src/cli/cmd_importsql.cpp:716`).
- ODBC client: a binary column "waits for OI-094" and refuses the schema (`src/cli/cmd_odbc.cpp:78, 902, 1267`); `ODBC QUERY` already prints binary as `0x` hex (`:76`).
- `EXPORT ... MEMO TEXT` / JSON refuse a memo that is not text, naming row and field, and leave no file (`src/cli/cmd_export.cpp:50`).

**Display precedent.** The legacy FPT path shows General/Picture as `<General N bytes>` / `<Picture N bytes>`, never the bytes (`src/cli/memo_display.cpp:115`). The Workbench "Inspect image" reads memo payloads with a 1 MiB preview cap and a 128 MiB image cap (`docs/maintenance/AIF120_WORKBENCH_MEMO_IMAGE_V1.md`).

**Other rulings this must obey.**
- NULL R1-R5 (`docs/maintenance/DESIGN_X64_NATIVE_NULL_V1.md`): per-row bitmap in the x64 header; blank is not NULL; NULL lowest; SQLSEL uses SQL NULL logic; a COPY of a NULL into a target that can't hold it refuses.
- AIF-180 W-f: VFP `G` and `P` writes stay refused; the FPT writer covers `M` only.
- G-d: VFP `G` -> x64 conversion waits; G-g: General content becomes a DTX object type in AIF-070.
- `x64_memo_slot` / R149 and the memo storage contract warnings (`include/xbase_64.hpp:222-266`): `cmd_use.cpp` attaches a store when it sees type `M` only, and PACK/MEMO GC must know every slot that names an object or they strand payloads.
- pydottalk exposes `get_memo_text_strict` only (`bindings/pydottalk/src/module.cpp:4`): no bytes path.
- File BOM (`TABLE_FILE_SET_BOM_SCOPING_V1.md`): the `.dtx` sidecar kind is already registered; nothing in it mentions binary.

## 3. Prior art outside

| System | Binary type | Where the bytes live | Limit | Notes |
|---|---|---|---|---|
| VFP 9 | `W` Blob; `Q` Varbinary; `M NOCPTRANS` | W: in the `.fpt` memo file, 4-byte pointer in the row. Q: inline, fixed width. | W: memo file 2 GB; Q: 254 bytes | VFP 9 added W **beside** M rather than relying on the NOCPTRANS flag ([Blob](https://learn.microsoft.com/en-us/previous-versions/visualstudio/foxpro/0t1k839z(v=vs.80)), [Varbinary](https://learn.microsoft.com/en-us/previous-versions/visualstudio/foxpro/swbw1ewb(v=vs.80)), [field types](https://learn.microsoft.com/en-us/previous-versions/ww305zh2(v=vs.90))) |
| SQLite | `BLOB` storage class | in the row/overflow pages | default 1,000,000,000 bytes, hard max 2^31-1 ([limits](https://Sqlite.org/limits.html)) | `X'..'` hex literal; incremental I/O via `sqlite3_blob_open` ([blob_open](https://www2.sqlite.org/c3ref/blob_open.html)) |
| PostgreSQL | `bytea`; separate Large Objects | bytea: TOAST, same as `text`. LO: `pg_largeobject`, referenced by OID | bytea 1 GB; LO up to 4 TB | hex output by default; LO = streaming API, but orphans unless cleaned ([TOAST and BLOBs](https://www.enterprisedb.com/postgres-tutorials/postgresql-toast-and-working-blobsclobs-explained), [large objects](https://www.postgresql.org/docs/7.4/largeobjects.html)) |
| SQL Server | `varbinary(max)` (old `image`); FILESTREAM | LOB pages, shared machinery with `varchar(max)`; FILESTREAM = files on NTFS | 2^31-1 | Microsoft advises FILESTREAM only when objects average over ~1 MB ([FILESTREAM](https://learn.microsoft.com/en-us/previous-versions/sql/2014/relational-databases/blob/filestream-sql-server?view=sql-server-2014), [best practices](https://learn.microsoft.com/en-us/archive/blogs/blogdoezequiel/best-practices-on-filestream-implementations)) |
| SQL standard | `BINARY LARGE OBJECT` (BLOB) beside `CHARACTER LARGE OBJECT` (CLOB) | implementation-defined | implementation-defined | |

**The pattern every one of them follows:** the *schema* declares binary and text as different types, but the
*storage* is shared (TOAST for text and bytea, LOB pages for varchar(max) and varbinary(max), the .fpt for M and
W). Nobody ships a separate file just for binary in the normal path; the separate store (PG large objects,
FILESTREAM) is an opt-in for very large objects with a streaming API. That is the gold standard this proposes.

## 4. Options

| | Option | What it means | Cost | Verdict |
|---|---|---|---|---|
| **A** | Keep G-e: binary-flagged `M` | Add only a way to declare it (`M BINARY` in CREATE/DDL). | Smallest | Memo still means two things; every memo consumer must check a flag; the very confusion Derald asked about stays |
| **B** | **Own type letter `W` (BLOB), bytes in the existing `.dtx` as Binary objects** | New declared type; 8-byte object-id slot like `M(8)`; same sidecar, same PACK/GC, same copy-on-write | Medium; one core header change | **Recommended (gold)**: matches VFP 9 W, SQL BLOB, PG/SQL Server shared storage |
| C | Own letter, **separate sidecar** (`.dtb` or similar) | Bytes in a new file | New BOM kind, new GC, new backup and COPY rules, two stores to keep in step | Platinum for no gain at our sizes |
| D | Own letter, **inline** bytes in the record | Fixed-width bytes in the row | Row width; that is VFP `Q` Varbinary, a different, small-value type | Not a BLOB. Park `Q` as its own later item |

## 5. Proposed rulings (plain words, recommendation first)

**B-0. Which ruling stands.** Recommend: the 12-16 OI-094 direction (a declared BLOB type) replaces G-e's "no declared type". G-e's other point stays: bytes live in the DTX object store, and a stored content type is still wanted (B-e).

**B-a. Type letter and name.** Recommend **`W`, shown as `BLOB`.** It is the letter VFP 9 uses, the type catalog row exists, and ODBC already reports `W` as BLOB. Change the catalog x64 support from Planned to ReadWrite and drop `TF_VFP_ONLY` from that row. *Alternative:* a new x64-only letter. That costs a letter VFP readers would not know, for nothing.

**B-b. Storage.** Recommend **8-byte object id in the row, bytes as `PayloadKind::Binary` objects in the table's existing `.dtx`.** Width is always 8. Zero-length value = object id 0. No new sidecar, no new BOM kind. `x64_memo_slot_kind()` learns that `W(8)` is `ObjectId8`, so PACK, MEMO GC, COPY and the store attach (`cmd_use.cpp`) all see BLOB slots through the one predicate (R149).

**B-c. Header and old binaries.** Recommend **a new x64 table flag `DBF64_FLAG_HAS_BLOB`** added to `DBF64_KNOWN_TABLE_FLAGS`, same pattern as the NULL bitmap flag: an older dottalkpp refuses the table ("unknown bits") instead of guessing at a type byte it does not know. Descriptor type byte `W`, width 8. B0 must first *measure* what today's reader does with an unknown type byte, as proof the flag is needed.

**B-d. Keep the two kinds apart.** Recommend:
- A `W` field holds **only opaque bytes**. The engine never reads them as text, never treats them as a MINIDB or workspace container, never translates a code page.
- An `M` field holds **only text or engine objects** (the object memo). Writers never set the 0x04 binary flag on an x64 M again.
- **Existing binary-flagged M** (only test fixtures today) stays readable, so old files open; a FIELDMGR/ALTER step converts `M`+binary to `W` (phase B5). New tables cannot be created with it.

**B-e. Content type.** Recommend **not in the first cut.** SQL engines don't store one; the application does. Display may *guess* one with `memo_object` classify (e.g. `<blob 20,481 bytes image/png>`), clearly marked as a guess. A stored content type is a DTX object-header change and goes to its own later ruling with G-d (VFP General conversion), which needs it.

**B-f. Size limit.** Recommend **hard cap 2,147,483,647 bytes** (2^31-1: SQLite's hard max, SQL Server's, and what our ODBC driver already advertises), and a **default limit of 1 GiB** settable lower (`SET BLOBMAX`), like SQLite's default. First cut reads and writes the whole value in memory. Streaming (chunked `SQLPutData`/`SQLGetData` to and from the store, PG large-object style) is a later item.

**B-g. NULL.** Recommend: a BLOB can be declared `NULL` like any x64 field (R1 bitmap). **NULL is not the empty BLOB** (R3): NULL = bitmap bit set; empty = zero bytes, object id 0, not NULL. COPY of a NULL BLOB into a target that cannot hold NULL refuses (P2 card).

**B-h. Indexing and comparison.** Recommend: **no index, no ORDER BY, no GROUP BY, no DISTINCT, no join key, no `=`/`<` on a BLOB** in the first cut; each refuses by name. Allowed: `IS [NOT] NULL`, `LEN()`/`OCTET_LENGTH()`, and a new hash function (SHA-256, hex) so people can compare or deduplicate by hash. INDEX ON a BLOB expression refuses.

**B-i. How LIST, DISPLAY, BROWSE show it.** Recommend **`<blob N bytes>`** (with a guessed content type when B-e's guess succeeds), `.NULL.` for NULL, `<blob 0 bytes>` for empty. Never the bytes. Same rule in TupTalk and the Workbench preview, which can add a hex peek of the first bytes.

**B-j. Getting bytes in and out from the CLI.** Recommend extending the existing **`COPY MEMO field TO file [OVERWRITE]`** (`src/cli/cmd_copy_memo.cpp`; today FoxPro/VFP `.fpt` tables only, with a byte-exact `RAW` mode) to x64 `W` fields, and building **`APPEND MEMO field FROM file [OVERWRITE]`**, the VFP command that is only named in `src/cli/fox_standard_catalog.cpp:201` today, as its pair. No new command word. Plus two functions for scripts: one reads a file into a BLOB value, one writes a BLOB value to a file (the VFP `FILETOSTR`/`STRTOFILE` idea). `REPLACE w WITH "text"` refuses: text is not bytes.

**B-k. ODBC.** Recommend:
- Read: `W` already maps to `SQL_LONGVARBINARY` "BLOB": keep. Column size = the B-f limit.
- Write: switch the WM-10b binary path to fire for `W` (and for legacy binary-flagged M). A text parameter to a `W` column keeps refusing with `07006`; a binary parameter to a plain `M` refuses too.
- `SQL_DESC_SEARCHABLE` stays `SQL_PRED_NONE`. A WHERE compare on a BLOB refuses (`HY000` with the name), per B-h.

**B-l. SQLSEL.** Recommend: a `W` column is selectable; the CLI shows it per B-i, ODBC returns bytes. Support the SQL standard **`X'0A1B..'` hex literal** for INSERT/UPDATE from the CLI. `LENGTH`/`OCTET_LENGTH` and the hash function work; everything in B-h refuses by name.

**B-m. IMPORT, EXPORT, IMPORTSQL, DDL (closes OI-094).** Recommend:
- `DDL` schema_json_v1: type `"W"` (alias `"BLOB"`); `DDL SCHEMA FROM SQLITE` maps BLOB -> W; the SQLite type map stops refusing BLOB (lifts S-b for typed BLOB columns).
- `IMPORTSQL FORMAT SQLITE` writes a BLOB value as a Binary object; `EXPORT ... SQLITE` writes it back as a BLOB.
- `ODBC` client (AIF-205): BINARY/VARBINARY/LONGVARBINARY columns land as `W` instead of refusing.
- Text formats (CSV, PIPE, JSON, NDJSON): bytes go as **base64**, and the export says so (a header note or a JSON `{"base64": "..."}` value); never raw bytes. SDF refuses a BLOB.
- Every byte transfer checks **length and SHA-256** on both sides (as SEED already records in load.json), per OI-094.
- `COPY TO ... AS VFP`: refuse a source with BLOB values until the AIF-180 FPT writer covers W (W-f pattern); dBASE/FOX26 targets refuse.

**B-n. pydottalk.** Recommend a `get_blob(field)` that returns Python `bytes` (and `None` for NULL), never `str`.

**B-o. Tracking.** Recommend: **DQ-0084** in the dev queue now (feature, needs rulings, no deadline), lane **AIF-070** (memo lane, per G-g), OI-094 kept as the data-format side and closed by phase B3. Claim a separate AIF only if you want the BLOB work out of AIF-070.

## 6. Phases (after the owner's go; each is one PR)

| Phase | What | Touches the core? |
|---|---|---|
| B0 (**built 2026-12-18 PT, owner go; see section 8**) | Measure today's reader on an unknown type byte; catalog row; `supports_type_now` X64 + `W`; `DBF64_FLAG_HAS_BLOB`; create/open/read/write of the object id; `x64_memo_slot` learns `W`; store attach; PACK/GC see BLOB slots; NULL bitmap; unit test + a spec | **Yes: scope check first** |
| B1 | LIST/DISPLAY/BROWSE `<blob N bytes>`; `COPY MEMO` for x64 W + new `APPEND MEMO`, byte-exact; `REPLACE` text refusal; size limit + `SET BLOBMAX` (built 2026-12-18, section 9; file functions moved to B2) | no |
| B2 | ODBC read/write for W; SQLSEL `X'..'`, `LENGTH`, hash, the B-h refusals; the two script file functions and `LEN()` (from B1); ODBC regression rows (both flavors) | no |
| B3 | DDL type; SQLite map + IMPORTSQL + EXPORT SQLITE; ODBC client; base64 in CSV/JSON; length + SHA-256 checks. **Closes OI-094** | no |
| B4 | pydottalk `get_blob` | no |
| B5 | FIELDMGR/ALTER: binary-flagged `M` -> `W` converter | small |
| later | stored content type (with G-d); streaming I/O; `Q` Varbinary; COPY AS VFP for W (AIF-180) | DTX format for content type |

## 7. What is not decided here
- Whether a BLOB can live in a RAM/MINIDB-resident table on day one (the memo store attach there is different; B0 will measure).
- Whether TupTalk tuples carry BLOB values or only references.
- Encryption or compression of BLOB objects.

---
Credits: VFP Blob/Varbinary design (Microsoft); SQLite BLOB and limits (SQLite, public domain); PostgreSQL bytea/TOAST and large objects (PostgreSQL Global Development Group); SQL Server varbinary(max)/FILESTREAM (Microsoft).

## 8. B0 as built (2026-12-18 PT)

Owner "go" on B0 2026-12-18 PT. Branch `claude/dq-0084-blob-b0`.

**Measured first (B-c).** On the build before B0 (Linux, development `8aed61b`), an x64 table whose memo descriptor was patched to `W` opened without complaint, read the eight id bytes as character text, `REPLACE` wrote text over them, and `PACK` reported "Sidecar(s): none", stranding the `.dtx`. So the table flag is needed, and is in.

**What changed.**
- `include/xbase/x64_memo_slot.hpp`: slot kind `BlobId8` for `W(8)`; `is_x64_blob_field()`, `is_x64_object_slot()` (M(8) or W(8): the storage question) and `type_uses_object_store()`. `is_x64_memo_field()` still means text memo only.
- `include/xbase_64.hpp`: `DBF64_FLAG_HAS_BLOB = 0x20`, in the known flags; `x64_check_blob_fields()` refuses a table whose W fields and flag disagree, or a W that is not 8 wide.
- `src/xbase/dbf_create.cpp`: x64 accepts `W`, always 8 wide; sets HAS_MEMO and HAS_BLOB.
- `src/xbase/record_view.cpp`: the record codec reads and writes W(8) as the 8-byte id; `DbArea::set()` refuses anything but "" or a decimal id on a W field.
- `include/cli/memo_field_store.hpp`: `REPLACE w WITH "text"` refuses by name.
- `src/cli/cmd_create.cpp`, `cmd_ddl.cpp`, `cmd_use.cpp`, `odbc_catalog.cpp`, `src/session/session.cpp`, pydottalk: W tables attach the object store.
- `src/cli/cmd_pack.cpp`, `memo_verify.cpp`: W slots are DTX objects. **Defect fixed on the way:** PACK copied every object with `get_text_id()`, which refuses a Binary object, so it reported "not found" and zeroed the slot. That already applied to binary-flagged memos (the ODBC D7 shape). PACK now carries each object with its kind.
- `include/datatype_index.hpp`: W row x64 ReadWrite, no longer VFP-only.

**Proof (Linux, cloud container).** `ctest -R dottalkpp_x64_blob_format_test` passes, covering create, flags, the slot owner, a 300-byte Binary round trip, the text refusal, NULL vs empty, and three tampered headers. CLI: `PACK` kept the object byte-exact (Binary kind, 300 bytes); `MEMO VERIFY` counts the BLOB ref with 0 orphans; the pre-B0 build refuses the table ("x64 table_flags contain unknown bits").

**Still as before until B1.** LIST/DISPLAY show the object id for a W field (as they do for M). No CLI command writes BLOB bytes yet.


## 9. B1 as built (2026-12-18 PT)

Owner "go" on B1 2026-12-18 PT, after B0 merged (PR 443) and its Windows check passed (curated 39/39). Branch `claude/dq-0084-blob-b1`.

**What changed.**
- Display (B-i): `cli_memo::x64_blob_marker()` in `src/cli/memo_display.cpp` is the one place a BLOB becomes text: `<blob N bytes>`, `<blob 0 bytes>` for the empty BLOB, `<blob refused: ...>` when the store cannot answer. It reads only the object size. DISPLAY, `?` and TupTalk (through `resolve_display_value`), LIST (both row printers), BROWSE (`browse_format.cpp`) and BROWSETUI use it; NULL still shows `.NULL.`, decided first. LIST sizes a W column at 23 cells (`field_display.hpp`, rule `derived:type_W_displays_blob_marker_23`). BROWSETUI does not edit a BLOB; it points at APPEND MEMO.
- `EXPORT ... MEMO TEXT` (and the vCard and SQLite exporters, which use the same strict read) refuse a BLOB by name until B3 carries it as base64.
- `COPY MEMO <blob> TO <file> [OVERWRITE]` writes the bytes exactly; NULL writes nothing; the empty BLOB writes a 0-byte file. `APPEND MEMO <blob> FROM <file> [OVERWRITE]` (new; VFP's command) adds the file's bytes on the end, or replaces them with OVERWRITE, as a new Binary object, written through `xbase::cli::replaceFieldStored` (the REPLACE funnel). Both print the byte count and the SHA-256 (`security/token_crypto.hpp`, as DDL SEED does). Bodies in `src/cli/cmd_copy_memo.cpp`; strict byte read `read_blob_strict_by_id()` beside the text read in `include/memo/memo_text_strict.hpp`.
- `SET BLOBMAX TO <bytes>|DEFAULT` (B-f): `include/xbase/x64_blob_limits.hpp` owns the limit (default 1 GiB, hard cap 2147483647, refused not clamped), process-wide, for every later writer.
- Spec `BLOB_B1` (explicit-run; `scripts/blob_b1_regression.dts`, validator `BlobB1V1`) with fixture `dottalkpp/data/blob_bytes_v1.bin` (515 bytes, every byte value plus CR LF 0x1A; `-text`). Mutation check: dropping one OVERWRITE turns it FAIL, restoring it PASS.

**Moved to B2, on purpose.** The two script file functions (read a file into a BLOB value, write one out) and `LEN()` on a BLOB need a byte value inside expressions, which arrives with the `X'..'` literal. B2 now carries them.

**Scope kept.** COPY MEMO and APPEND MEMO work on x64 W only: an x64 text memo M still takes REPLACE (COPY MEMO refuses it), and FoxPro/VFP memo writes stay with lane AIF-180.

**Proof (Linux, cloud container, core preset).** `BLOB_B1: PASS`; ctest 64/66 (the two environmental failures as on development); X64NULLASSERT, EXPORTMEMO, WORKSPACE_MEMO, SQLSEL_DML_NULL pass; curated suite verdicts identical spec by spec to B0.


## 10. B2a as built (2026-12-18 PT)

Owner "go" on B2 2026-12-18 PT, after B1 merged (PR 450) and its Windows check passed (curated 39/39). B2 is split into two PRs: B2a (this section) and B2b (`LENGTH`/`OCTET_LENGTH`, a hash function, the two file functions and `LEN()`, ODBC_DRIVER rows on Grimwood). Branch `claude/dq-0084-blob-b2`.

**Measured first.** On the build before B2a (Linux, development `d04cb844`), SQLSEL treated a W column as its display text: `ORDER BY`, `GROUP BY`, `DISTINCT` and `MAX` ran on `<blob N bytes>`, and `INSERT ... VALUES (3,'abc')` gave "COMMIT: partial OK=0 FAIL=1" and left a journal that replayed at the next USE, after which later statements were refused for "buffered changes outside this SQL transaction".

**What changed.**
- ODBC read (B-d): `src/session/session.cpp` decodes a native W as its bytes (`memo_payload`, slot kind `BlobId8`; the space-filled slot is the empty BLOB) and reports the column as binary; the driver already maps `W` to `SQL_LONGVARBINARY`.
- ODBC write: binary parameters already reach SQLSEL as byte values (WM-10b, `ByteValueScope`); `src/cli/sqlsel_statement.cpp` now lets them into a W slot (`memo_field_writable`, `append_memo_objects` with `update_binary_id`). Zero bytes store the empty BLOB; SET BLOBMAX applies (ConstraintViolation, names the limit). Text into a W is refused by name with nothing applied, which ends the half-applied COMMIT above.
- Hex literal (B-k): `include/sqlsel/blob_sql.hpp` (header-only) rewrites each `X'..'` of an INSERT VALUES or UPDATE SET value into a byte value, the same route a binary parameter takes, so CLI and ODBC store identically. `X''` is the empty BLOB. Odd digit counts and non-hex characters are refused; a hex literal anywhere else (WHERE, a SELECT) is refused by name.
- B-h refusals (`blob_use_refusal`): a BLOB may be selected as a plain item, stored, tested with IS [NOT] NULL and counted. Compare (WHERE/ON/HAVING), ORDER BY, GROUP BY, DISTINCT, any function but COUNT, and expressions are refused by name, for SELECT (CLI and ODBC) and for INSERT/UPDATE/DELETE. Known limit: the check is by column name before binding, so a same-named non-BLOB column of another table in the same statement is refused too.

**Proof (Linux, cloud container).** New ctest `odbc_native_blob` (`bindings/odbc/tests/blob_test.cpp`, odbc-linux preset): a 259-byte binary parameter, zero bytes, `X'..'` insert and update, NULL, the refusals, SET BLOBMAX, and a fresh read-only session reading the bytes back exactly. odbc-linux ctest 8/8. New spec `BLOB_B2` (explicit-run; `scripts/blob_b2_regression.dts`, validator `BlobB2V1`): PASS; mutation check (one changed literal) turns it FAIL. 37 SQLSEL specs plus BLOB_B1, EXPORTMEMO and WORKSPACE_MEMO give the same verdicts spec by spec as the build without B2a (the FAILs there are this container's, no index library). Core ctest: the same two environmental failures as on development.


## 11. B2b as built (2026-12-18 PT)

Second half of B2, under the same owner "go" of 2026-12-18 PT, after B2a merged (PR 454, build fix PR 456) and its Windows check passed (curated 39/39). Branch `claude/dq-0084-blob-b2b`.

**What changed.**
- A BLOB has a value in expressions: its bytes. One reader, `cli_memo::x64_blob_bytes()` in `src/cli/memo_display.cpp` (strict Binary read of the slot's object), is used by FORMULA and REPLACE (`src/cli/expr/rhs_eval.cpp`), the record view (`glue_xbase.cpp`), the TupleRow builder (option `blob_bytes`) and the CLI SQLSEL cells (`cli_cell_value` in `sqlsel_statement.cpp`). The display does not change: `? PIC`, LIST and SQLSEL result rows still show `<blob N bytes>` (B-i).
- `LEN()`, `LENGTH()` and `OCTET_LENGTH()` count the bytes (the last two are new names for LEN in the shared function table, so every evaluator has them).
- `SHA256(x)` returns the lowercase hex digest of any value's bytes, through the libsodium helper DDL SEED and COPY MEMO already use.
- `FILETOBLOB(path)` reads a file's bytes (missing file and over-BLOBMAX refused by name); `REPLACE <blob> WITH FILETOBLOB(..)` or `WITH <other blob field>` stores them as a new Binary object through `cli::blob_object_for_bytes()`, the APPEND MEMO path (copy-on-write, BLOBMAX). Text into a BLOB is still refused.
- `BLOBTOFILE(value, path [, overwrite])` writes the bytes through a side file and a rename, refuses an existing file unless `overwrite` is .T., and returns the byte count. Path rules are FILE()'s: a bare name resolves in the DBF slot, `./name` or `tmp/name` in the data root.
- SQLSEL: a BLOB may be the whole argument of LENGTH, OCTET_LENGTH or SHA256 in any clause (`WHERE LENGTH(PIC) > 3` works); every other B-h refusal stands. `COUNT(PIC)` counts the empty BLOB as a value (only NULL is skipped).
- ODBC_DRIVER regression: fixture table `t_wblob` (ID, PIC W NULL) in `tools/odbc_inspect/fixture_gen.cpp`; probes `type.wblob-hex`, `-describe`, `-length`, `-compare` and `write.wblob-text`, `-param`, `-hex` in `probes.psd1`. They run on Windows only (Invoke-OdbcRegression, both driver flavors).

**Limits, said plainly.**
- FILETOBLOB and BLOBTOFILE are CLI functions. SHA256 was too in B2b; B2c (section 12) put it in the SQL core.
- A CLI expression over a BLOB reads its bytes per row (up to BLOBMAX, default 1 GiB, in memory). A plain `SELECT PIC` reads them too, since the CLI cell now holds bytes; the display reads only the size.
- `ORDER BY LENGTH(PIC)` is not supported, because SQLSEL ORDER BY takes a bare field name today (not BLOB-specific).
- A throwing function in FORMULA reports through the shell as "Command error: BLOBTOFILE: ...".

**Proof (Linux, cloud container).** New spec `BLOB_B2B` (explicit-run; `scripts/blob_b2b_regression.dts`, validator `BlobB2bV1`): PASS with TALK on and off; mutation check (the rhs_eval BLOB branch disabled) turns it FAIL ("B2B-T1 line 2 mismatch, expected 5, actual 1"), restored PASS. BLOB_B1 and BLOB_B2 still PASS. `odbc_native_blob` extended with LENGTH/OCTET_LENGTH over the session: PASS. The fixture generator builds on Linux and `t_wblob` reads back 4 bytes with the expected digest. 37 SQLSEL specs plus BLOB_B1, EXPORTMEMO and WORKSPACE_MEMO, and the curated suite, give the same verdicts as the B2a build. The ODBC_DRIVER rows need the Windows run.


## 12. B2c as built (2026-12-18 PT): SHA256 over ODBC

Owner, after B2b merged (PR 458): "add them to the odbc". SHA256 is done here. The two file functions stay CLI only (owner ruling 2026-12-18 PT, card: "Keep them CLI only"), because over ODBC they would run in the client's process (Excel, Access, a SQL Server linked server as its service account), so SQL text could read or overwrite any file it can reach. Prior art: SQLite keeps readfile()/writefile() in its shell, not the library; SQL Server's OPENROWSET(BULK) needs a separate permission. A client sends file bytes as a binary parameter, as today.

**What changed.** New header-only `include/security/sha256.hpp`: SHA-256 per NIST FIPS 180-4 (public standard; credit NIST), own code, no dependency. `SHA256()` in `src/cli/expr/fn_string.cpp` now calls it and is registered outside `SQLSEL_CORE_ONLY`, so the CLI and the ODBC driver share one function. libsodium is not added to the driver: its nolmdb flavor has no outside dependencies by design, and the security code (tokens, passwords) keeps libsodium through `security/token_crypto.hpp`.

**Proof (Linux, cloud container).** New ctest `dottalkpp_sha256_crosscheck_test` (`src/tests/test_sha256_crosscheck.cpp`): the four FIPS 180-2 vectors (empty, abc, 448-bit, a million a) and 1229 byte-for-byte comparisons with libsodium (every length 0..1100, 64 random lengths up to 1 MiB, the same bytes in uneven chunks): PASS. `odbc_native_blob` checks SHA256 over the session (ABC, the hex insert, NULL, SHA256 in WHERE): PASS; odbc-linux ctest 8/8. ODBC driver regression, nolmdb flavor on Linux with the new probe `type.wblob-sha256`: 254 PASS, 0 FAIL. BLOB_B1, BLOB_B2, BLOB_B2B PASS.


## 13. B3a as built (2026-12-18 PT): BLOBs through SQLite and the text formats

Owner "go" on B3 2026-12-18 PT. The plan posted to the owner split B3 into SQLite (B3a), the text formats and the ODBC client. The text formats came along with SQLite in this PR, because the xfmt SQLite round trip verifies through an NDJSON export, so B3a covers SQLite and the text formats; B3b is the ODBC client (closes OI-094). Branch `claude/dq-0084-blob-b3`.

**Prior art reused.** One row writer for every IMPORTSQL format (the plan loop types each cell by its target field, then the writer stores it); `sq::Cell::blob()` in the SQLite adapter; `cli::blob_object_for_bytes()` (the APPEND MEMO / REPLACE store: BLOBMAX, copy-on-write); `cli_memo::x64_blob_bytes()` (the B2b reader); EXPORT's all-or-nothing side file (MEMO TEXT); `security/sha256.hpp` (B2c); the xfmt equivalence rules and their sqlite3 oracle. New only: `include/cli/base64.hpp` (RFC 4648, strict decoder) and `include/cli/blob_tally.hpp` (the check line).

**What changed.**
- `DDL SCHEMA FROM SQLITE` maps a declared `BLOB` column to W (`include/sqlite/sqlite_type_map.hpp`), replacing ruling S-b's refusal. DDL schemas accept type `W` or `BLOB` (`cmd_ddl.cpp`, `schema_json_v1.schema.json`).
- IMPORTSQL (and every DDL SEED through it): **the target field type decides.** A W field takes a SQLite BLOB cell's bytes, base64 text from CSV/PIPE/TAB, or `{"base64": "..."}` from JSON and NDJSON (the only nested object allowed; any other key keeps the old "flat records only" refusal). A SQLite BLOB into any other field, SQLite text into W, a JSON string into W, bad base64 and an over-BLOBMAX value refuse the whole load, naming line, column and field, without echoing the cell.
- EXPORT: CSV and PIPE write base64, JSON and NDJSON `{"base64": "..."}` (NULL -> empty cell / null), SQLITE a BLOB column with the same bytes. SDF is refused (fixed widths). A table with a BLOB always writes through the side file.
- **The check line.** Every import and export that moves a BLOB prints, per BLOB field, `IMPORT:` or `EXPORT: BLOB <f>: <n> value(s), <bytes> byte(s), <k> NULL, sha256 <hex>`: SHA-256 over the non-NULL values in row order, each prefixed by its 8-byte big-endian length (so a split between two values cannot hide). Equal lines at both ends of a move mean the same bytes in the same rows (ruling B-n's length + hash check).
- `COPY TO ... AS VFP` from a table with a BLOB was already refused by name ("field type 'W' is not implemented for target flavor VFP"); unchanged.
- xfmt: SQLite rule 8 (a BLOB reads back as `{"base64"}` and decodes to the same bytes); check XS_T5 now round-trips a BLOB instead of expecting the refusal.

**Limits, said plainly.**
- CSV and PIPE have no NULL, so a NULL BLOB exported to CSV reads back as the empty BLOB (the check line then shows one more value and no NULL). JSON, NDJSON and SQLite keep NULL apart.
- A BLOB is base64 in text formats, about 4/3 of its size, held in memory per cell.
- The ODBC client (`IMPORTSQL ... FORMAT ODBC`) still refuses binary columns: phase B3b.

**Proof (Linux, cloud container).** New spec `BLOB_B3` (explicit-run; `scripts/blob_b3_regression.dts`, validator `BlobB3V1`, fixture `blob_b3_bad_base64.csv`): PASS. Mutation checks: BLOB mapped to M in the type map -> FAIL (markers); export base64 dropping the last byte -> FAIL (B3-T4 check line missing); restored PASS. Updated specs SQLITE_SCHEMA (T7 now uses an unknown declared type, POINT) and SQLITE_IMPORT (T11: a BLOB into a memo is refused): PASS. Unchanged verdicts: JSON_ROWS, IMPORTSQL_CSV, DDL_SEED_CSV, EXPORTMEMO, WORKSPACE_MEMO, BLOB_B1, BLOB_B2, BLOB_B2B PASS; SQLITE_EXPORT fails only SE-T9 in the cloud's LEAN build (SET FILTER is a DEV-build command), as before. xfmt tests: sqlite 9/9, json 7/7, csv 9/9, geojson 9/9, vcard 10/10.


## 14. B3b as built (2026-12-18 PT): binary columns through the ODBC client

Under the same owner go on B3, after B3a merged (PR 461) and its Windows check passed (16/16, curated 39/39). Branch `claude/dq-0084-blob-b3b`. This closes OI-094 (its row is removed from `coordination/OPEN_ITEMS.md`; the register keeps no closed rows).

**Prior art reused.** The ODBC client already read binary cells as `0x` hex (`get_cell` in `src/odbc_client/odbc_client_live.cpp`, for QUERY) and already mapped BINARY, VARBINARY and LONGVARBINARY to W (`land_type`); IMPORTSQL's `importsql_ext` row source and B3a's W branch (strict base64, BLOBMAX, the check line) do the rest. Nothing new is written for storing.

**What changed.**
- `ODBC SCHEMA` / `ODBC IMPORT` no longer refuse a binary column: it lands as W (note "BLOB (bytes unchanged)" in COLUMNS and SCHEMA).
- `importsql_ext::Rows` carries one `binary` flag per column. The ODBC reader turns the client's hex back into raw bytes (`hex_to_bytes` in `cmd_odbc.cpp`); IMPORTSQL then applies the SQLite rules: a binary column goes only into W, a W field takes only a binary column (or NULL), refused by name with nothing written.
- Every ODBC import of a BLOB prints the B3a check line, so it can be compared with the source (or with an EXPORT of the landed table).

**Limits, said plainly.** A binary value passes through memory three times (hex text from the driver, raw bytes, base64 for the plan loop), so one cell costs about 4.3 times its size while it is read; BLOBMAX (default 1 GiB) bounds what is stored, not what the driver hands over. ODBC QUERY still prints binary as `0x` hex.

**Proof (Linux, cloud container; `labtalk/proofs/runs/20261218_dq0084_b3b_cloud.txt`).** Development-product build (the ODBC command lives in the EXTERNAL component) with unixODBC and the SQLite ODBC driver 0.99991. Through the SQLite3 driver: 5 rows incl. NULL, the empty BLOB, 1000 zero bytes and 76,800 bytes, every length and SHA-256 equal to Python's `hashlib` over the source; the landed table exported back to SQLite gives the same check line. Dogfood loop: an x64 table with a W field, read through our own x64base ODBC driver (nolmdb, Linux build) by the ODBC client, lands with the same digests. Refusals: text into a BLOB field and binary into a memo field (APPEND), nothing appended. Unit test `dottalkpp_odbc_client_test` PASS; specs ODBC_CLIENT, BLOB_B3, SQLITE_IMPORT, SQLITE_EXPORT (all of it, including SE-T9, in the development build), IMPORTSQL_CSV, JSON_ROWS PASS.

## 15. B4 as built (2026-12-18 PT): pydottalk

Owner go on B4 2026-12-18 PT ("next"), and on writes from Python with the usual fallback ("it is time to make the changes if we are ready and have a fall back as usual"). Ruling B-n named only the read (`get_blob` -> `bytes`, `None` for NULL); `set_blob` goes beyond it on that go. Branch `claude/dq-0084-blob-b4`. The fallback is the PR itself: nothing changes for a non-BLOB field, and leaving the PR unmerged (or reverting its merge) restores B3 exactly.

**Prior art reused.** pydottalk links only the xbase, memo and xindex libraries, not the CLI, so the CLI's `cli::blob_object_for_bytes()` could not be called from it. Its storing core moved into the memo header as `dottalk::memo::store_blob_bytes()` (`include/memo/memo_text_strict.hpp`, beside the reader `read_blob_strict_by_id()` both already used): limit check, copy-on-write `MemoStore::update_binary_id`, the empty BLOB as a blank slot. The CLI wrapper keeps its own messages and now calls it, so REPLACE, APPEND MEMO and pydottalk store a BLOB through one routine. The limit is the same process-wide SET BLOBMAX value (`include/xbase/x64_blob_limits.hpp`); the record write is `DbArea::replaceFieldStored` / `replaceFieldNull` (lock, index and trigger envelope).

**What Python sees** (`bindings/pydottalk/src/module.cpp`, version 0.5.0):
- `get_blob(field)` -> `bytes`, `b""` for the empty BLOB, `None` for NULL. `get_field`, `read_record` and `scan_records` give the same `bytes` for a W field (before B4 they gave the 8-byte object id as text). An unreadable object raises, naming record and field.
- `set_blob(field, data)` takes `bytes` or `bytearray` (stored unchanged), or `None` (NULL; refused for a field not declared NULL), and writes the record. A `str` is refused (text is not bytes, as REPLACE refuses it); a field that is not W, an unknown field and a value over the limit are refused with the stored value left as it was.
- `set(idx, text)` and `set_field(name, text)` refuse a W field (they write the raw slot, which for a BLOB is an object id).
- `blob_max()` / `set_blob_max(n)` are SET BLOBMAX for the Python process (`None` = DEFAULT, 1 GiB; 1 .. 2^31-1 bytes).
- Table wrapper (`table.py`): `blob(field)`, `set_blob(field, data)`; `get(field)` gives bytes for W.

**Found and fixed here.** pydottalk had not compiled since B0: B0 added `xbase::is_x64_memo_field` to `x64_memo_slot.hpp`, which the binding includes, and its own static copy of the same function became ambiguous by argument lookup. Nobody builds pydottalk on every PR, so it went unseen. The binding now uses the shared function (same meaning: an x64 M(8) object slot).

**Proof (Linux, cloud container, Python 3.12, pybind11 3.x).** `bindings/pydottalk/src/test_blob.py --cli <dottalkpp> --module-dir <dir>`: R1 rows written by the CLI (SQLSEL `X'..'`, NULL, empty) read back as bytes through all four readers; W1 Python writes 76,800 bytes (all 256 byte values), `bytearray`, `b""` and `None`, and the CLI's LEN and SHA256 equal `hashlib` over what Python wrote; W2 a rewrite leaves another row's bytes alone; F1 eight refusals, the row unchanged; P1 after reopen, and through the Table wrapper, Python and the CLI agree. The pydottalk ctest smokes pass (with `DOTTALK_DBF` pointed at a tracked STUDENTS fixture; the default sandbox copy is not in the tree). The CLI specs BLOB_B1, BLOB_B2, BLOB_B2B and BLOB_B3 still PASS after the hoist.

**Not covered.** The engine has no IIF (found writing the test; the test prints the NULL check on its own line). LEN and SHA256 of a NULL BLOB in the CLI give 0 and the empty digest rather than NULL; B2b graded only `? PIC` for NULL. Neither is changed here.

## 16. B5 as built (2026-12-18 PT): memo-to-BLOB converter

Owner go on B5 2026-12-18 PT ("go"). Branch `claude/dq-0084-blob-b5`. Ruling B-d said a binary-flagged x64 memo (M(8) with descriptor byte 18 bit 0x04, the shape WM-10b wrote through ODBC before W existed) stays readable and is converted to W by a FIELDMGR/ALTER step.

**Prior art reused.** `FIELDMGR MODIFY <name> TYPE <type>` was already a documented verb (`src/cli/cmd_fieldmgr.cpp`) whose engine side, `fields::modifyType` in `src/xbase/fields_mgr.cpp`, answered "not implemented yet". There is no ALTER anywhere, so no second surface was added. The exclusive hold is FIELDMGR APPEND's (`xbase::locks::ExclusiveTableHold`, MW3); the in-place header patch follows `DbArea::setFieldPrimaryDurable` (writes through the area's own stream); the row read is the strict BLOB reader every BLOB path uses (`read_blob_strict_by_id`); the check line is B3's `cli_blob::BlobTally`; the stale-index warning is APPEND's.

**What it does.** `FIELDMGR MODIFY PIC TYPE W` (also `W(8)` or `BLOB`) on the open x64 table:
1. Refuses, with nothing changed: a non-x64 table; an unknown field; a field that is already W; any field that is not M(8) ("other type changes are not implemented yet"); a text memo with no binary flag (B-d: a memo holds text, a BLOB holds bytes); a table another session holds.
2. Reads every record (deleted ones too) as bytes: NULL is counted, a blank slot is the empty BLOB, every other id must name a Binary object. The first record that cannot be read as bytes refuses the whole command, naming the record (`include/cli/blob_retype.hpp`, shared with the ctest).
3. Writes ONE header block from offset 0 to the end of the field's descriptor: type byte 'W', bit 0x04 cleared (the NULL bit 0x02 is kept), `DBF64_FLAG_HAS_BLOB` set. The rows and the `.dtx` are not touched: both types store the same 8-byte object id. One write keeps the descriptor and the table flag together (a table with W and no flag, or the reverse, refuses to open).
4. Prints `FIELDMGR MODIFY: BLOB <f>: n value(s), b byte(s), k NULL, sha256 ...` (the B3 check line, so an EXPORT afterwards can be compared), then closes and reopens the table with its memo store.
5. If an index container is attached it warns that it is now STALE: the CDX/LMDB fingerprint hashes NAME|TYPE|LENGTH|DECIMALS per field, so a same-width type change makes it refuse until rebuilt (as after FIELDMGR APPEND).

**Engine-core touch, stated.** `src/xbase/fields_mgr.cpp` gains `fields::retypeMemoToBlob` (declared in `include/xbase/fields.hpp`). No record, positioning or write path changed; the engine takes the row check as a callback because the xbase library does not link the memo store.

**Proof (Linux, cloud container).**
- ctest `dottalkpp_x64_blob_convert_test` (`src/tests/test_x64_blob_convert.cpp`), 18 checks. The fixture is built the way the ODBC tests build theirs (M(8), Binary objects through `update_binary_id`, bit 0x04 set by hand). Rows hold 300 bytes, NULL, empty and 76,800 bytes. After the conversion every byte after the descriptors is unchanged, no other header byte changed, the `.dtx` is unchanged, every row reads back the same bytes, and the check line equals one computed from the source bytes. Six refusals each leave the files byte-identical: text memo, Text object in a binary-flagged field (record named), numeric field, unknown field, VFP table, already W.
- CLI end to end `src/tests/test_x64_blob_convert_cli.py --cli <dottalkpp>`. The CLI makes a W table with SQLSEL X'..'; the script turns PIC back into the old shape by hand. The CLI then refuses NOTE and ID, converts PIC, prints the check line, and after a reopen reads the same SHA-256 as `hashlib`, with NULL and empty kept.
- BLOB_B1, BLOB_B2, BLOB_B2B and BLOB_B3 still PASS. The cloud curated suite fails the same 15 specs with and without this change, measured on both builds (fixtures that are only on Grimwood), so it is graded on Windows.

**Not covered.** A text memo to BLOB, which B-d rules out; the owner can ask for it with an explicit keyword. Any other MODIFY form.
