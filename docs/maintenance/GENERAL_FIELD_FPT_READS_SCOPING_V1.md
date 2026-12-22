# General (G) field reads and the legacy FPT memo reader -- scoping V1

Status: **design and scoping only, review-needed. No source changed.**
Rulings: G-e **decided** 2026-12-04; G-0 and G-a, G-b, G-c, G-f taken by
default in section 8a (reversible); G-g **decided** (AIF-070); G-d **decided** (unwrap yes, x64 conversion later); W-a..W-g **decided** (8e, lane AIF-180).
**PARKED, then RESUMED 2026-12-04** ("if it is a short job proceed"); the
quick reader is built, see section 8a. Earlier note: No AIF claimed. Pick up on
his ask. He would like a quick FPT reader when it resumes: the fast path is a
direct port of `tools/vfp/read_vfp_binary.py` `read_memo` (header, block size,
`>II` block header, pointer decided by field width) into an engine read-only
reader, with G returned as raw bytes; sections 5-6 are the fuller design.
Revised 2026-12-04 on the owner's correction: x64base has never had FPT
support, in any version, and has never supported VFP indexes. FPT reading is
framed below as a NEW capability to decide on, not a missing piece.
Owner: `member.derald`. Author: `member.ai.claude` (Claude, project thread
"Scope General field reads"). Date: 2026-12-04.
Baseline: `development` at `231fc011d`.
Lane: **AIF-180, VFP and dBASE memo files** (claimed 2026-12-04, claim
`coordination/aif/AIF-180.claim`; owner: "it needs it's own aif -- vfp and
dbase memos are new territory"). AIF-180 owns the `.fpt` reader, the `.dbt`
slot, W0 and the writer plan (sections 8a, 8c, 8d, 8e). **G content as a DTX
object type stays in AIF-070**, the memo lane, per G-g (section 8, 5a of
`MEMO_RESIDENT_MINIDB_V1.md`). Sections written before the split still say
AIF-070; read them as AIF-180 except where they speak of the DTX object type.

Evidence tiers: `source-evidenced` (read in source, cited `file:line`),
`runtime-proven` (run here, platform named), `planned` (this design).

---

## 0. Why this exists

The ODBC D7 work (AIF-177, project thread "Finish ODBC D7 binary reads and
field skipping") is making a selected General column refuse cleanly with
`0A000` instead of reading it. The reason given was: no engine flavour can
create a G field, x64 has no storage for one, and a real read needs a VFP FPT
reader. Derald agreed on 2026-12-04 to scope that as its own lane, design
first. This document measures what exists and lists the decisions.

**Two separate things, kept apart on purpose.**

1. **A defect, independent of any feature decision.** x64base has never read
   `.fpt` (or `.dbt`) memo files, by design. But a VFP table with memo fields
   still OPENS, and its memo and General values print as four raw pointer
   bytes with no error (section 1.4). The honest behaviour for a format the
   product does not support is a clean refusal that names the field and the
   format. That is ruling G-0 and is recommended whatever else is decided.
2. **A possible new feature.** Reading VFP memo files at all (`M`, `G`, `P`)
   would be new capability, not a repair. G is only the smallest part of it:
   a G reader is an FPT reader plus nothing. Whether x64base wants that is a
   product question (VFP data import or migration), not a defect.

---

## 1. What exists (measured)

### 1.1 Engine type tables

- `src/xbase/dbf_create.cpp:735` `supports_type_now`: **no flavour lists `G`.**
  MSDOS/FOX26 = C N F D L M; VFP = those plus I B Y T V; X64 = C N F D L M I B Y T.
  The comment at `:756` records that the VFP and X64 lists were split on
  purpose so a type added to one does not leak into the other. `source-evidenced`
- `src/cli/dbf64_header_validate.cpp:45,91`: `G` is a *known* type with no
  length rule, so a foreign table carrying one opens. `source-evidenced`
- `src/tuple/tuple_cell_adapter.cpp:101`: `G` -> `CellType::Blob`.
- `src/cli/sqlsel_statement.cpp:99`: M/G/P are skipped when not decoded.
- `bindings/odbc/src/driver.cpp:713` reports `G` as `SQL_LONGVARBINARY`;
  `bindings/odbc/src/session.cpp:184` throws `unsupported` "General field
  storage has no x64 decoder". (D7 thread owns these files; not touched here.)

### 1.2 Memo layer

- `include/memo/memo_backend.hpp:15-22,50-54`: `BackendKind { None, DTX, FPT }`
  with FPT documented as "future backend ... Fox/VFP compatibility". An enum
  value and a comment only; no FPT backend has ever existed. `source-evidenced`
- `src/xbase/dbarea.cpp:261-273`: detects a co-located `.fpt` / `.dbt` and sets
  `MemoKind::FPT/DBT`. Every consumer of `memoKind()` (`cmd_pack`, `cmd_zap`,
  `cmd_turbo_pack`, `fields_mgr`, `cmd_wamreport`, `schema_area_state`) uses it
  only to **refuse** or to **report**. No caller reads a block. `source-evidenced`
- `src/xbase/dbf_create.cpp:93` `create_fpt_seed`: the engine *writes* an empty
  FPT header (next-free=1, block size 64) for legacy creates. Write-only.
- DTX already carries binary: `include/memo/dtx_format.hpp:44`
  `PayloadKind { TextUtf8=1, Binary=2 }`, `src/memo/memostore.cpp:292`.
  But **only the kind is persisted, not a content type**:
  `src/memo/memo_manager.cpp:30-37` maps Binary -> `application/octet-stream`.
- `src/memo/memo_object.cpp`: a content-type classifier already exists
  (`ImageBlob`, `DocumentBlob`, ... `BinaryBlob`) with capabilities
  (`externally_openable`, `text_displayable`). It has nothing persisted to
  classify yet.

### 1.3 Prior art outside the engine

- `tools/vfp/read_vfp_binary.py` (AIF-120, Python stdlib) **is a working FPT
  reader**: header, block size, `>II` block header, and the pointer rule
  *width 4 = binary LE block number, width 10 = ASCII digits* -- decided by
  field width, never by sniffing (`read_memo`, docstring explains the
  0x34333231 trap). It hands G back as raw bytes (`_binary_value`). This is
  the reference to port, not to re-derive.
- `tools/vfp/write_vfp_binary.py` writes `.SCT` (same block format).
- AIF-120 R33: VFP text must be decoded through the DBF language-driver byte
  (header offset 29), not latin1. `LANGUAGE_DRIVER` table in the reader.
- VFP 9 is installed on the host (`C:\Program Files (x86)\Microsoft Visual
  FoxPro 9`) and AIF-120 already drives it with `.prg` fixture builders
  (`tools/vfp/make_nullfix.prg`). So real VFP-written fixtures are cheap.

### 1.4 Runtime check (Windows host, MSVC Release, `dottalkpp` beta 1.c `f2e809b3`)

A scratch copy of VFPX `Northwind/categories.dbf/.fpt` (VFP 0x31) opened via
`./datarun.ps1`: `Opened categories (vfp-autoinc) : Record count 9`. `LIST` and
`DISPLAY` print `DESCRIPTIO` (M) and `PICTURE` (G) as 4 raw pointer bytes
(control characters). **VFP text memos are unreadable from the CLI today**, and
nothing says so. `runtime-proven`. Scratch copy only; corpus untouched.

### 1.5 What a VFP General field holds (measured on the VFPX corpus)

`D:\dev\vfp-corpus` (licence unresolved, not vendored; see its PROVENANCE.md)
has five G columns. Measured with a stdlib scanner, read-only:

| table | field | rows | FPT block type | payload size | inner object |
|---|---|---|---|---|---|
| Northwind/categories | PICTURE | 8 (+1 null) | 2 | 10,746 | `PBrush`, BMP at +78 |
| Data/employee | PHOTO | 15 | 2 | 21,617-21,662 | `PBrush`, BMP at +82 |
| Tastrade/Data/category | PICTURE | 8 | 2 | 10,762-10,782 | `PBrush`, BMP |
| Solution/Ole/graph | MSGRAPH | 1 | 2 | 16,261 | `MSGraph`, OLE2 compound file at +90, `METAFILEPICT` presentation |

`runtime-proven` (Python 3, Windows host). Structure of every G payload:

1. **FPT block header** `>II`: type **2** (object; text memo = 1, picture = 0)
   and length. Microsoft's FPT page documents 0 and 1 only; 2 is confirmed
   here on 32 rows and matches the `dbfread` library's mapping.
2. **An Access-style OLE object header**: starts `0x1C15` (bytes `15 1C`),
   then header size (39 or 47), then the OLE class / name strings.
3. **An OLE 1.0 stream**: version `0x00000501`, class name (`PBrush`,
   `MSGraph`), native data length, native data.
4. **The native data**: for Paintbrush, a complete BMP whose own size field
   is self-consistent (10,648 of a 10,656-byte native block); for MSGraph, an
   OLE2 structured-storage document (`D0 CF 11 E0`).
5. **A presentation copy** (metafile or DIB) after the native data.

So a G value is *not* a file. It is a Windows OLE container whose payload may
or may not be a recognisable file, depending on which OLE server put it there.
Paintbrush unwraps cleanly to a BMP. A `Package` object would unwrap to the
original file. MSGraph unwraps to a compound document only MSGraph can render.

---

## 2. What "reading G over ODBC/CLI" can mean

Three distinct levels, cheapest first:

- **L1 Raw.** Return the FPT block payload (items 2-5 above) byte-exact as
  `SQL_LONGVARBINARY`. This is what the D7 ruling already prescribes for G,
  and what the classic Microsoft drivers did: the VFP ODBC/OLE DB providers
  and Access both hand back the OLE-wrapped bytes and leave unwrapping to the
  client. (Industry behaviour from knowledge, **not measured here**; G-b asks
  whether to verify it against the VFP OLE DB provider before relying on it.)
- **L2 Unwrapped native.** Strip the Access header and OLE1 framing and return
  the native data (the BMP). Useful, but only defined for some OLE classes,
  and lossy: the presentation copy and class identity are dropped.
- **L3 Rendered.** Turn MSGraph and other server-specific objects into an
  image. Needs the OLE server; Windows-only; not a database job.

---

## 3. Should x64 get G storage?

Recommendation: **no `G` type in x64.** Reasons:

- OLE embedding is a dead end the industry left: it ties the bytes to a
  Windows COM server, it is not portable, and no current database models it.
  The modern equivalent is a binary large object plus a content type
  (SQL Server `varbinary(max)`, PostgreSQL `bytea`, SQLite `BLOB`).
- x64 already has the modern half: DTX `PayloadKind::Binary` and the
  content-type classifier in `memo_object.cpp`. What is missing is only a
  **persisted content type** beside the binary payload.
- The owner has ruled x64's format is not tied to VFP compatibility, and the
  VFP/X64 type split in `supports_type_now` was made deliberately.

So in x64, "a picture in a row" is a binary memo with a content type, and `G`
stays a **foreign, read-only legacy type** that the engine can read from VFP
tables. Converting a VFP table to x64 would map `G` -> binary memo carrying the
raw L1 bytes (lossless) with content type `application/x-ole-object`, and
optionally a second, unwrapped copy where L2 succeeds (ruling G-d).

Whether x64 also wants a *declared* binary-memo type (VFP has `W` blob and `Q`
varbinary; the header validator already knows both) is a separate question,
listed as G-e because it is the same storage decision seen from the schema.

---

## 4. Options

| | What | Cost | Gold or platinum |
|---|---|---|---|
| **A** | Clean refusal only (G-0): CLI and ODBC refuse a VFP/dBASE memo, General or Picture value by name and format; D7's `0A000` for G stays. No FPT feature. | small | **gold** for a product that does not claim the format |
| **B** | Engine FPT reader (read-only) filling `BackendKind::FPT`, port of `read_vfp_binary.py`. Serves VFP `M` as text (codepage via language driver), `G` and `P` as L1 raw bytes, to CLI and ODBC alike. | medium: one reader, pointer rule, codepage, bounds checks, fixtures | **gold** -- what the Microsoft drivers did |
| **C** | B plus an explicit unwrap: an L2 extractor for OLE1 Paintbrush and Package objects, exposed as a command or function (for example `COPY GENERAL <field> TO <file>`), never as the default column value. | small on top of B | optional extra |
| **D** | B plus x64 conversion: `COPY TO ... X64` maps G -> binary memo + persisted content type. Needs the DTX content-type field. | medium; touches DTX format | gold for migration |
| **E** | Write support for VFP G (APPEND GENERAL). Needs an OLE server to build a valid container. | high, Windows-only | **platinum -- recommend not doing** |

Recommended path: **A now, whatever else is decided.** B (and C, D after it)
only if the owner wants VFP data to be readable or importable; that is a
product choice, and x64's format is not tied to VFP compatibility. Never E.
Sections 5 and 6 design B so the choice can be made with its cost visible.

---

## 5. Design sketch for B (planned)

- **Where.** An `FptReader` behind `IMemoBackend` with `BackendKind::FPT`,
  read-only. Opened lazily on first payload read, so an unselected memo never
  opens the sidecar (the D7 rule "unselected memos do not open the sidecar"
  carries over unchanged).
- **Pointer.** Width 4 -> `uint32` LE block number; width 10 -> ASCII digits;
  any other width refuses. Never sniff. (Ported rule, section 1.3.)
- **Block.** Offset = block x block size (header `>H` at byte 6, which VFP
  lets be 1 -- `write_vfp_binary.py` uses 1 for `.SCT`). Header `>II`
  (type, length). Refuse a block past EOF or a length past EOF, naming both
  numbers, as the Python reader does.
- **Type check.** `M` expects block type 1, `G` 2, `P` 0. A mismatch is
  reported, not silently decoded (open question G-f: refuse or warn).
- **Text.** `M` bytes go through the DBF language-driver codepage to UTF-8.
  `M` flagged binary (VFP `NOCPTRANS`, field flag 0x04) stays bytes -- the same
  flag the D7 thread calls "binary-flagged M".
- **Surfaces.** CLI `?`/`DISPLAY`/`LIST` stop printing pointer bytes: text
  memos show text, G shows a short marker such as `<General 10746 B PBrush>`.
  ODBC: `G` and binary `M` -> `SQL_LONGVARBINARY`, chunked `SQLGetData`, the
  D7 contract. ODBC work waits for D7 to land and is done by whoever then
  owns `session.cpp`.
- **Never writes.** Reading touches neither `.dbf` nor `.fpt`; the ODBC
  harness byte-identical guard extends to `.fpt`.
- **dBASE `.dbt`** shares the pointer rule but not the block format; included
  only if G-c says so.

## 6. Proof plan (planned)

- **Fixtures generated, not vendored.** A `.prg` run under the local VFP 9
  builds a table with C, M (text, with non-ASCII under a named codepage), M
  NOCPTRANS, and G (`APPEND GENERAL ... FROM` a small BMP this project
  authors), plus a null G. The VFPX corpus stays a measurement source only,
  because its licence is unresolved.
- **Oracle.** `tools/vfp/read_vfp_binary.py` and VFP 9 itself; the engine must
  return the same bytes for every block.
- **Hostile cases.** Block past EOF, length past EOF, block size 0, wrong block
  type, width-10 ASCII pointer, `0x34333231` pointer.
- **ODBC.** Harness probes: a G column read in chunks byte-equal to the oracle;
  the existing `type.memo` probes stay green; `.fpt` unchanged after reads.

## 7. Coordination

- The D7 thread is editing `bindings/odbc/src/session.cpp`, `driver.cpp`,
  `fixture.hpp` and memo-adjacent code now. This scoping changed none of them.
- B's engine reader touches `src/memo` and `include/memo`. It should start
  after D7 commits, or in files D7 does not touch, agreed on the BBS
  `board.worklog` first.
- The D7 `0A000` refusal for G is correct until B lands; B replaces it.

## 8. Rulings needed

- **G-0. Refuse instead of printing pointer bytes.** For a table whose memo
  sidecar is `.fpt` or `.dbt`, any read of an `M`, `G` or `P` value refuses,
  naming the field and saying the memo format is not supported; the rest of
  the row stays readable. *Recommended, now, independent of G-c.* (Whether
  ODBC already refuses non-x64 `M` cleanly is to be checked, not assumed.)

- **G-a. x64 storage.** No `G` in x64; binary memo + persisted content type is
  x64's equivalent; G stays a foreign read-only type. *Recommended.*
  Alternative: add a native x64 G.
- **G-b. ODBC value for G.** L1 raw OLE-wrapped bytes, matching the classic
  drivers. *Recommended.* Alternative: L2 unwrapped where possible. Sub-ask:
  verify the VFP OLE DB provider's actual output on the host first (cheap,
  VFP 9 is installed).
- **G-c. Build an FPT reader at all?** A new read-only feature covering VFP
  `M`, `G`, `P` (option B). *Recommended only if VFP data import is a goal*;
  otherwise G-0 alone is complete. If yes: dBASE `.dbt` now or later.
  G-b, G-d and G-f only matter if G-c is yes.
- **G-d. Unwrap and conversion. RULED 2026-12-04 (Derald, project chat):**
  "yes g-d we want to unwrap, vfp tables - we will wait on g fields in x64 for
  a bit". YES to option C, an unwrap command for General values in VFP
  tables. Option D, converting G into the x64 object memo, WAITS. Proposal for
  C is section 8b; build after the owner agrees to it.

- **G-e. Declared binary type in x64. RULED 2026-12-04 (Derald, project chat,
  "yes"): NO declared type.** Binary is a property of the x64 object memo
  (DTX): an `M` field with the binary flag, as today. Nothing is added beside
  it. The one missing piece is a STORED CONTENT TYPE on the DTX object
  (`image/png` and so on; `memo_object.cpp` already classifies one but nothing
  persists it). VFP `G` data converts into that (option D), not into a new
  field letter. The owner's framing: the x64 object memo is the superior
  design, so a VFP-style type is not wanted.
- **G-f. Block-type mismatch.** Refuse the value, or return it with a warning.
- **G-g. Lane number. RULED 2026-12-04 (Derald, project chat):** "add it to
  the memo lane, it will become another supported object type like the
  minidb". Folded into **AIF-070**, no new number. Direction recorded with it:
  General/OLE content becomes another supported DTX object type alongside the
  MINIDB object type (`docs/maintenance/MEMO_RESIDENT_MINIDB_V1.md`), carried
  by the stored content type G-e calls for -- not a VFP field letter.

## 8a. BUILT 2026-12-04 (owner: "if it is a short job proceed")

The quick reader, option B cut to the CLI. Rulings taken by default and open
to reversal: G-a no x64 G; G-f REFUSE on block-type mismatch; G-c `.dbt` LATER.

- `include/xbase/fpt_reader.hpp`, `src/xbase/fpt_reader.cpp`: read-only port of
  `read_memo`. Width decides the pointer; the text codec's trailing-SPACE strip
  is undone for width 4 (those are the pointer's HIGH bytes, so padding with
  zeros would silently read the wrong block); EOF, length and block-type
  checks refuse with the numbers. Opens per call, never writes.
- `src/cli/memo_display.cpp` `resolve_legacy_memo`: non-x64 table, `.fpt`
  sidecar, field M/G/P. M -> stored bytes; G/P -> `<General N bytes>` /
  `<Picture N bytes>`; null -> empty; anything unreadable ->
  `<memo refused: reason>` (G-0). A VFP M/G/P with no `.fpt` refuses the same
  way. **`.dbt` tables are untouched** (the help store and datadict use them).
- Wired into DISPLAY (`resolve_display_value`), expressions
  (`glue_xbase.cpp` both record views, `rhs_eval.cpp`), and LIST
  (`smartlist_output.cpp`, VFP's own `Memo`/`memo`, `Gen`/`gen` markers,
  pointer only, no file read).
- Test: `src/tests/test_fpt_reader.cpp` (CTest `dottalkpp_fpt_reader_test`).
- Runtime-proven, Windows host, MSVC Release: Northwind `categories` LIST shows
  `Memo`/`Gen`; `? DESCRIPTIO` = "Soft drinks, coffees, teas, beers, and ales",
  `? LEN(DESCRIPTIO)` = 43; `? PICTURE` = `<General 10746 bytes>`; employee
  NOTES reads in full, PHOTO = `<General 21662 bytes>`. Scratch copies only.

**ODBC, added the same day after ODBC-018 (fd6187f9e) freed the files; owner
"do it".** `bindings/odbc/src/session.cpp` `fpt_payload`: for a non-x64 table
with an `.fpt` inside the data root, M -> UTF-8 text by the table's language
driver (header byte 29; 0x03 cp1252 decoded, any other driver passes ASCII and
refuses non-ASCII), or bytes when binary-flagged (reported `W`); G -> the FPT
block payload byte-exact as `SQL_LONGVARBINARY` (G-b, raw OLE container); P and
`.dbt` refuse `unsupported`. x64 G still refuses. Proof: `odbc_sqlsel_test`
VFP fixture with a hand-built `.fpt` (cp1252 text incl. 0x80 -> U+20AC, General
bytes with NULs, NULL pointers, past-EOF refusal, unselected bad memo does not
block its table, `.dbf`/`.fpt` bytes unchanged). Windows host, MSVC Release:
ODBC harness `ODBC-FPT` gate PASS 93/0 FAIL, bindings ctest 3/3, main CTest
46/46, curated suite 39/39. The CLI still prints stored bytes untranslated.
No unwrap command (C), no x64 conversion (D), no writes (E).

## 8b. Unwrap command (G-d) -- approved and BUILT 2026-12-04

`COPY MEMO <field> TO <file> [RAW]`, current record. `COPY MEMO` is the
FoxPro command name and is already in the catalogue
(`src/cli/fox_standard_catalog.cpp`), but nothing implements it today.

- On a VFP text memo (M): writes the memo bytes as stored.
- On a General field (G): unwraps. It reads the Access-style header and the
  OLE1 framing and writes only the native data:
  - `PBrush` (Paintbrush): the embedded BMP. Measured on four corpus tables;
    the BMP's own size field matches.
  - `Package`: the original file the user embedded. This comes from the OLE1
    format; there is no corpus sample, so a VFP 9 fixture is needed before
    claiming it.
  - Any other class (MSGraph, Word, Excel, ...): refuses and names the class.
    Its native data only means something to that program.
- `RAW`: writes the whole stored block, the OLE container as VFP stored it,
  for any class.
- Refuses to overwrite an existing file. It writes the target only; the table
  and the `.fpt` are never written. No x64 tables in this step (that is G-d's
  deferred half).
- Proof: unit tests on hand-built OLE1 PBrush and Package payloads; the
  corpus BMPs byte-equal to an independent extraction; a VFP 9 `.prg` that
  embeds a known BMP and a packaged file.

**Built as proposed** (owner "yes", 2026-12-04), with one addition matching
COPY FILE: an explicit `OVERWRITE` replaces an existing target. Code:
`src/xbase/ole_unwrap.cpp` (pure function over the G bytes),
`src/cli/cmd_copy_memo.cpp`, branch in `src/cli/cmd_copy.cpp`. Unit tests in
`src/tests/test_fpt_reader.cpp` (PBrush with trailing native padding, Package
with and without a leading size word, MSGraph/linked/truncated refusals).

Runtime-proven, Windows host, MSVC Release:
- PBrush, VFPX corpus (scratch copies): Northwind `categories` row 1 ->
  10,648-byte BMP, employee row 3 -> 21,526 B, Tastrade `category` row 2 ->
  10,678 B; all three byte-equal to an independent Python extraction, and the
  employee BMP opens as a 192x223 photograph. `RAW` byte-equals the stored
  block. MSGraph (`MSGraph.Chart.5`) refuses and names its class.
- Package, VFP-written: `tools/vfp/make_general_fixture.prg` run under VFP 9.
  A text file and a BMP both embed as class `Package` on this Windows (Paint
  is not a registered OLE server), and both unwrap byte-equal to the files
  VFP was given (47 B and 70 B).
- Curated suite 39/39, main CTest 46/46.

## 8c. FPT writes -- scoping, design only, NOT BUILT (owner "yes", 2026-12-04)

Lane AIF-180 (was filed under AIF-070 until the split, 8e). Asked for: REPLACE/APPEND into M, creating VFP tables with memo
fields, block allocation and reuse, PACK, locking, the journal and AIF-178
durable sync, plus P fields, VFP binary M, and code pages beyond cp1252.
Everything below was measured on scratch copies (Windows host, MSVC Release
`dottalkpp`, VFP 9), never on the corpus or the data root.

### 8c.1 What DotTalk++ does today -- three defects, one of them corrupting

Measured with `./datarun.ps1` on scratch copies:

| Step | Result | Class |
|---|---|---|
| `REPLACE DESCRIPTIO WITH "hello..."` on VFPX `categories` (M, width 4) | the first four bytes of the TEXT are written into the binary pointer slot (`hell`); the value then reads `<memo refused: block 1819043176 past end>` | **silent corruption** |
| `CREATE VFP vnew (id I, notes M)` | `notes` is created **M width 10**, not 4; the `.fpt` seed has next-free **1** and the block size at bytes **4-5** instead of 6-7, so the reader sees block size 0 | wrong format |
| ...then `REPLACE notes WITH "new memo"` | the text is stored inline in the 10-byte slot | wrong format |
| VFP 9 `USE vnew` | error 1748, "This file is incompatible with the current version" | VFP refuses our file |
| `COPY TO xvfp AS VFP` from an x64 memo table | the x64 object id (`1`) is copied verbatim into an M(10) slot; no memo text is carried; same bad seed | data loss |
| `PACK` / `ZAP` on a memo table | refuse ("legacy memo block remapping missing" / "memo block handling not implemented") | honest refusal |

Code behind it: non-x64 M values go through the ordinary field writer, so
REPLACE treats the pointer slot as text (`cmd_replace.cpp` converts memo text
only for x64, via `memo_field_store::build_x64_memo_stored_value`).
`build_field_specs` in `include/xbase/rewrite_specs.hpp` gives every non-x64
memo width 10. `create_fpt_seed` in `src/xbase/dbf_create.cpp` writes the
block size immediately after the next-free word.

Nothing reads the `.fpt` back during a write, so none of these is visible until
a later read. The REPLACE row is the one to stop first (ruling W-c).

### 8c.2 What VFP 9 does -- measured

`CREATE TABLE m1 FREE (id I, notes M, bin M NOCPTRANS)`, then a REPLACE per
step, a copy of the `.dbf`/`.fpt` after each (script:
`tools/vfp/measure_fpt_writes.prg`):

| Step | Pointer | Header next-free | `.fpt` size |
|---|---|---|---|
| fresh table | -- | **8** (512 / 64), block size 64 at bytes 6-7, bytes 4-5 zero | 512 |
| notes = 10 x "a" | block 8 | 9 | 576 |
| notes = 10 x "b" (same size) | block 8, **rewritten in place** | 9 | 576 |
| notes = 50 x "c" (still fits 64 - 8) | block 8, in place | 9 | 576 |
| notes = 200 x "d" (needs 4 blocks) | **block 9, appended**; block 8 abandoned | 13 | 832 |
| notes = 5 x "e" (shrinks) | block 9, in place | 13 | 832 |
| bin = 00 01 C8 "x" | block 13, block type **1** | 14 | 896 |
| notes = "" | pointer **0**; block 9 abandoned | 14 | 896 |
| `PACK` (one row deleted) | memo **compacted too**: bin moves to block 8 | 9 | 576 |
| `PACK MEMO` | no change | 9 | 576 |

So VFP's rule is simple and has no free list: **rewrite in place when the new
value fits the blocks the old one occupies, otherwise append at next-free and
abandon the old run; an empty value stores pointer 0; the file is padded to a
whole block; PACK rewrites the memo file compactly.** Wasted blocks are
reclaimed only by PACK or PACK MEMO.

Also measured:
- `NOCPTRANS` sets field flag **0x04** and changes nothing in the `.fpt`: the
  block type is still 1. The binary M variant is a field flag, not a block
  type, which is what the reader already assumes.
- `CREATE TABLE p1 FREE (id I, pic P)` is accepted by VFP 9; the seed is
  identical. P block type 0 is from the format, not from a VFP-written P value.
- `CPCURRENT()` is 1252 here and every new table carried language driver 0x03.

### 8c.3 Design

A new `xbase::fpt` writer beside the reader, one function at the centre:

`WriteResult write_memo(memo_path, field_type, field_width, old_raw, bytes)`
returns the new pointer slot (4-byte little-endian, or 10-digit ASCII for
width 10) and never touches the `.dbf`. The caller writes the slot.

1. **Allocation = VFP's rule** (ruling W-a). Read the old block's length; if
   `8 + new length` fits `ceil((8 + old length) / bs) * bs`, rewrite in place;
   otherwise write at next-free, pad to a block, advance next-free. Empty value
   -> slot 0 (width 4) or blanks (width 10). No free list: a free list VFP
   does not know about would be overwritten the first time VFP appends.
2. **Order is memo first, pointer second.** Write the block, update the header,
   `durable_sync` the `.fpt` (the AIF-178 helper is per-path and already used
   for the DTX in `cmd_commit.cpp`), then write and sync the `.dbf` slot. A
   crash between the two leaves an orphan block -- the same outcome as VFP's
   abandoned blocks, and PACK reclaims it -- never a pointer to nothing.
3. **Locking.** The next-free word is shared state. Take the table's
   `xbase::locks` FLOCK for the allocate-write-advance section, and the record
   RLOCK as today for the slot. This serialises DotTalk++ processes only (see
   non-claims: live VFP does not see our `.lock` sidecars).
4. **Text encoding** (ruling W-g). M without flag 0x04: UTF-8 in, transcoded to
   the table's language driver; a character the code page cannot hold
   **refuses** the write, never stores `?`. M with flag 0x04 (`NOCPTRANS`):
   bytes as given.
5. **Callers.** REPLACE, APPEND FROM / INSERT, and `COPY TO ... AS VFP` from an
   x64 memo table (reads each x64 memo object, writes it through the writer).
   G and P stay **refused** for writes (rulings G-a / W-f).
6. **Creation.** `create_fpt_seed`: next-free `512 / bs` (8), block size at
   bytes 6-7. `build_field_specs`: memo width **4** for VFP targets, 10 only
   for FOX26 / MSDOS. Proof: VFP 9 opens a DotTalk++-created table and reads
   a DotTalk++-written memo, and the reverse.
7. **PACK, ZAP, PACK MEMO.** PACK rewrites `.dbf` and `.fpt` together into a
   new pair and swaps both, remapping pointers, as VFP does and as the x64
   memo-aware PACK already does for the DTX. ZAP resets the `.fpt` to its
   header. PACK MEMO compacts the `.fpt` alone.
8. **Buffered tables and the journal** (ruling W-b). TBJ2 carries x64 memo
   records through the memo store; nothing carries an FPT write. First cut:
   **refuse BUFFER ON for a table with FPT memo fields**, with a message,
   rather than journal half of a change. Journal support is a later step.

### 8c.4 Code pages beyond cp1252

Today the read path converts driver 0x03 only and refuses non-ASCII under any
other driver. Proposed (ruling W-e): add the single-byte Windows and DOS code
pages by their VFP language-driver bytes -- 0x01 (437), 0x02 (850), 0x03
(1252), 0xC8 (1250), 0xC9 (1251), 0xCA (1254), 0xCB (1253), and the rest of the
`CPZERO` table once each byte is checked against VFP's own list -- as generated
256-entry tables, used both ways (read: to UTF-8; write: from UTF-8, refusing
the unmappable). Double-byte pages (932, 936, 949, 950) keep refusing. None of
these was measured: no corpus table carried another driver byte.

### 8c.5 Rulings

| Id | Question | Recommendation |
|---|---|---|
| W-a | Block reuse | **Match VFP**: in place when it fits, else append and abandon; PACK reclaims. A free list costs platinum and breaks the first time VFP appends. |
| W-b | Buffered writes to FPT memos | **Refuse BUFFER ON** for those tables in the first cut; TBJ support later. |
| W-c | The REPLACE corruption, now | **Refuse** writes to M/G/P on non-x64 tables at once, as a defect fix (small; no format work), until the writer lands. |
| W-d | CREATE VFP and COPY TO AS VFP memos | **Fix to VFP's shape**: M width 4, seed next-free 8, block size at 6-7. Until the writer exists, COPY AS VFP refuses a source with memo values instead of dropping them. |
| W-e | Code pages | Single-byte Windows + DOS now; double-byte refuses. |
| W-f | G and P writes | Stay refused (G-a). Reading and COPY MEMO are unchanged. |
| W-g | Text that the code page cannot hold | Refuse the write and name the character; never substitute. |

### 8c.6 Size

| Step | What | Estimate |
|---|---|---|
| W0 | W-c guard, plus the W-d seed and width fix and the COPY AS VFP refusal, with tests | half a day |
| W1 | `fpt_writer` (allocation, header, padding, ordering, sync, FLOCK), unit tests in the style of `test_fpt_reader.cpp` | 2 days |
| W2 | REPLACE, APPEND FROM / INSERT, COPY TO AS VFP through the writer; BUFFER refusal; VFP 9 round-trip proof both ways | 1.5 days |
| W3 | PACK, ZAP, PACK MEMO for FPT tables | 1 day |
| W4 | Single-byte code pages, read and write | 1 day |

About six working days in all. W0 stands alone and is the one worth doing now.

### 8c.6a W0 -- BUILT 2026-12-04 (owner "yes")

- **Refusal.** `validate_field_constraint_for_store`
  (`src/cli/field_constraints.cpp`) refuses every write to an M/G/P field of a
  non-x64 table, before any constraint lookup. Every user-value door reaches it:
  the REPLACE/CALCWRITE funnel, `gateFieldWrites` (BROWSE, REPLACE_MULTI,
  INSERT/UPDATE, IMPORTSQL) and SQLSEL's store path. dBASE and Fox 2.x memos are
  refused too: they had the same defect, and there is no `.dbt` writer.
- **Seed.** `create_fpt_seed`: next-free 8, bytes 4-5 zero, block size at 6-7.
  Byte-identical to the `.fpt` VFP 9 writes for `CREATE TABLE`.
- **Width.** CREATE VFP and COPY TO AS VFP give M width 4; FOX26/MSDOS stay 10.
- **Empty slot = block 0.** `appendBlank` and `storeFieldsToBuffer` write four
  zero bytes into an empty VFP memo slot. They used to write spaces (block
  0x20202020), which VFP 9 rejected with error 41 on the first read. A slot
  that holds a pointer is unchanged.
- **COPY TO AS** refuses, before the target exists, when a memo cell holds a
  value. It refuses in every pairing except x64 -> x64, which carries the
  DTX. A source with empty memos still copies.

Proof (Windows host, MSVC Release, scratch copies only):
- On VFPX `categories`, REPLACE into `DESCRIPTIO` is refused, including under
  TABLE BUFFER ON, and so is REPLACE into `PICTURE`. The `.fpt` stays byte-equal
  to the corpus file, and a REPLACE into the C field `CATEGORYNA` still works.
- A `CREATE VFP` table, copied AS VFP, opens in VFP 9. VFP wrote a memo into
  it, and DotTalk++ read the memo back (`written by vfp`, LEN 14).
- COPY AS VFP and COPY AS X64 both refuse from a VFP 9-made table with a value
  in its binary memo (`BIN`), and COPY AS VFP refuses from an x64 table with a
  memo value.
- The seed is unit-tested in `test_fpt_reader.cpp` for VFP and FOX26.
- Main CTest 46/46 and curated suite 39/39.

Observed, not changed: USE on a VFP memo table creates an empty 4 KB `.dtx`
beside it. The owner ruled that fine the same day (section 8d).

### 8c.7 Non-claims for this section

- Concurrent writes with a **running VFP** on the same table are not claimed:
  VFP locks with OS byte ranges, and DotTalk++ locks with `.lock` sidecars that
  VFP cannot see. Concurrent DotTalk++ processes are covered by the FLOCK.
- APPEND FROM and INSERT were not run against an FPT table; they are assumed to
  share REPLACE's field-writer path and its defect. Check before W0 closes.
- P values written by VFP were not measured, only P table creation.
- `.dbt` (dBASE) writes are outside this section, as reads were (G-c).

## 8d. Owner direction 2026-12-04: one flavor dispatch for support files

Owner, project chat 2026-12-04, recorded in substance:

- **The empty `.dtx` that USE creates beside a VFP memo table is fine.** It
  stays as it is (8c.6a recorded it as an open observation; that is now closed).
- **`.dbt` is planned.** dBASE memos get a declared slot in the memo dispatch
  now, so a reader can drop in later without reshaping anything.
- **Support files follow the flavor.** The CLI already identifies each DBF
  flavor from its header, through the trinity (`xbase.hpp`, `xbase_vfp.hpp`,
  `xbase_64.hpp`). For the first time, the same flavor dispatch can manage the
  support files -- memo sidecars and indexes -- for dBASE and FoxPro as well
  as for x64.

What that means for this lane, as design (only the slot below is built):

| Flavor (from the header) | Memo sidecar | Pointer slot | Status |
|---|---|---|---|
| x64 | `.dtx` object memo | M(8) object id | built |
| VFP | `.fpt` | M/G/P(4), binary LE | read built; write is 8c W1-W3 |
| FoxPro 2.x | `.fpt` | M(10), ASCII digits | read built (the reader takes width 10) |
| dBASE III/IV | `.dbt` | M(10), ASCII digits | **slot declared, refuses** |

Today `DbArea` picks the memo kind by which sidecar exists (`.fpt` first, then
`.dbt`, `src/xbase/dbarea.cpp`), not by the flavor. The direction is to invert
that: the flavor names the sidecar it expects, and a missing or mismatched
sidecar is a stated refusal rather than a guess. Indexes take the same route
later (CDX/IDX for FoxPro, NDX/MDX for dBASE); none of those is in scope here.

**Built now, the `.dbt` slot** (`resolve_legacy_memo`,
`src/cli/memo_display.cpp`):
- A blank slot reads as an empty memo.
- A real dBASE pointer (ASCII digits) refuses: `<memo refused: dBASE .dbt
  memos are planned, not read yet (block N)>`.
- Anything else in the slot is text an older DotTalk++ stored inline before W0.
  It still displays as it always did, so no existing data is hidden.

Writes to `.dbt` memo fields were already refused by W0.

## 8e. W rulings DECIDED and the lane split (owner, 2026-12-04)

Owner, project chat 2026-12-04, on the seven questions in 8c.5: "We can go with
these recommendations but as a background project, when we are idle -- waiting
or other results. it needs it's own aif -- vfp and dbase memos are new
territory".

| Id | Ruling |
|---|---|
| W-a | **Match VFP**: rewrite in place when it fits, else append and abandon; PACK reclaims. No free list. |
| W-b | **Refuse BUFFER ON** for tables with FPT memo fields in the first cut; TBJ support later. |
| W-c | Built (W0, `b82238c60`). |
| W-d | Built (W0, `b82238c60`); COPY carries memo text once the writer exists. |
| W-e | **Single-byte Windows code pages plus DOS 437/850**, read and write; double-byte refuses. |
| W-f | **G and P writes stay refused**; reads and COPY MEMO stay. |
| W-g | **Refuse** a character the code page cannot hold, naming it; never substitute. |

**Schedule: background.** W1-W4 (8c.6, about five and a half days) are worked
only when the owner says there is idle time -- while waiting on other results
-- and never ahead of foreground work. Nothing of W1-W4 is started.
**ODBC comes first** (owner, same day: "we don't let it hold up our odbc
work"). Where this lane and the ODBC work (AIF-177) touch the same files --
`bindings/odbc/src/session.cpp` reads `.fpt` through the AIF-180 reader -- the
ODBC work has the files. This lane waits for it, and never blocks or reorders
an ODBC commit.

**Lane.** New AIF-180 for VFP and dBASE memo files (reader, `.dbt` slot,
writer, PACK/ZAP, code pages). G content as a DTX object type stays in
AIF-070. The AIF-180 intake-queue row and its `projects.yaml` entry (under
`project.x64base.runtime`, with the W0 and reader proofs) were added
2026-12-05.

## 9. What this does not claim

- Classic-driver behaviour in section 2 is from knowledge, not measured.
- Only five corpus G columns were measured, four PBrush and one MSGraph.
  `Package` was measured later, on the VFP 9-written fixture (section 8b).
- No `.dbt` was examined.

## Good Neighbor / ownership

WHAT_CHANGED: one new documentation file, this one.
WHOSE_AREA: none claimed (G-g). Reads AIF-177 ODBC and AIF-120 VFP tooling.
AUTHORIZATION: Derald, project chat 2026-12-04, yes to opening a separate lane
for real General field reads, design first.
VERIFY: re-run the commands in sections 1.4 and 1.5.
UNDO: delete this file.
RESIDUE: a scratch copy of the VFPX Northwind `categories` table and a scanner
script in this session's temp scratchpad, outside the tree. Nothing in the
tree, the corpus or the data root was written.

## Addendum 2026-12-22 PT: Blob fields (W), DQ-0242

- **Block type.** Visual FoxPro writes a Blob into a type 1 block, the same as a
  memo. Measured on two Northwind tables it wrote: `categories.PICTURE` 8 of 8
  and `employees.PHOTO` 9 of 9, all JPEG. The reader expects type 1 and refuses
  any other type, as ruling G-f does for the others.
- **Where it reads.** `cli_memo::x64_blob_bytes()` and `x64_blob_marker()` now
  answer for both kinds of BLOB, so DISPLAY, `?`, LEN, SHA256, TUPLE, SQLSEL,
  EXPORT, COPY MEMO and ODBC follow the x64 rules. LIST shows `Blob` or `blob`,
  the FoxPro way, without opening the .fpt.
- **Writes.** REPLACE used to write text over a Blob's pointer. It is refused
  now, with M, G and P, in `field_constraints.cpp`; COPY TO refuses it too.
- **Empty slots.** APPEND BLANK filled an empty W(4) slot with spaces, not the
  four zero bytes it writes for M, G and P. The owner approved the fix
  2026-12-21 PT; `dbf_file.cpp` and `record_view.cpp` now treat W the same, and
  `dottalkpp_fpt_reader_test` checks the bytes. Not tried in FoxPro itself.
- Graded by REGRESSION VFP_BLOB_READ on handmade tables
  (`tools/vfp/make_vfp_blob_fixture.py`).
