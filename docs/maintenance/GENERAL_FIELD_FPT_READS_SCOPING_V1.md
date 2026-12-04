# General (G) field reads and the legacy FPT memo reader -- scoping V1

Status: **design and scoping only, review-needed. No source changed.**
Rulings: G-e **decided** 2026-12-04; G-0 and G-a, G-b, G-c, G-f taken by
default in section 8a (reversible); G-g **decided** (AIF-070); G-d **decided** (unwrap yes, x64 conversion later).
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
Lane: **AIF-070, the memo lane** (Virtual Workspaces & Memo-Resident
Mini-Databases). Ruled G-g 2026-12-04, no new AIF (owner rule 2026-08-30,
R133: subsets are grandfathered).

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

## 9. What this does not claim

- Classic-driver behaviour in section 2 is from knowledge, not measured.
- Only five corpus G columns were measured, four PBrush and one MSGraph. No
  `Package` object was seen; its unwrap is from the OLE1 format, untested.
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
