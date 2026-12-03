# WAL snapshot reads, stage 0 -- M3 and M4 measurements V1

Status: **measurement, review-needed. No code changed.**
Owner: `member.derald`. Author: `member.ai.claude` (project thread "Scope
WAL-based snapshot reads"). Date: 2026-12-03.
Baseline: `development` at `ba8a6085a`.
Lane: stage 0 of `docs/maintenance/X64BASE_WAL_SNAPSHOT_READS_SCOPING_V1.md`
(ruling R-i: one new lane). **Number not yet allocated** -- `AIFgen.ps1 -Lane
wal-snapshot-s0` is the owner's to run.

Evidence tier for everything below: `source-evidenced` (git grep and reading at
the baseline). Nothing was built or run.

---

## M3 -- the must-understand header gate ALREADY EXISTS

Ruling R-g said: ship a must-understand header flag a release before WAL mode,
so an older build refuses a WAL-mode table instead of corrupting it. The
scoping doc said whether such a gate exists was not measured. **Measured: it
exists, and has shipped since July.**

| What | Where |
| --- | --- |
| x64 extension carries `table_flags` (u32) | `include/xbase_64.hpp:100` |
| Known bits: `HAS_MEMO 0x01`, `HAS_RECID_PK 0x02`, `STRICT_FALLBACK_NAMES 0x04`, `HAS_META_BLOCK 0x08`, `HAS_NULL_BITMAP 0x10` | `include/xbase_64.hpp:189-209`, mask `DBF64_KNOWN_TABLE_FLAGS` `:301-306` |
| **Any unknown bit is refused**: `fail("x64 table_flags contain unknown bits")` | `include/xbase_64.hpp:658-660` |
| The check runs on every x64 open: `readHeader` -> `validate_large_header_extension` -> `throw` | `include/xbase_64.hpp:718-721`, reached from `DbArea::readHeader`, `src/xbase/dbf_file.cpp:281-283` |
| Introduced by | `fecc3951e` (2026-07-14), first contained in tag `v0.6.0` (`git tag --contains`) |

**Consequence for the plan:** R-g's intent is already met for the engine. Every
build from `v0.6.0` on refuses an x64 table carrying a bit it does not know, so
WAL mode needs only to **reserve a new bit** (proposed `DBF64_FLAG_WAL_MODE =
0x20`) in S2, added to `DBF64_KNOWN_TABLE_FLAGS` in the same build that can
honour it. No extra release lead is needed, and M3 needs **no code in S0**.

**One gap, outside the engine:** `tools/fullstack_docs/dbfread.py:312-322`
reads `table_flags` only to test bit `0x10` and ignores unknown bits, so it
would read a WAL-mode table's DBF silently (checkpointed state only). It is a
read-only tool, so this is stale reads, not corruption. Recommended: make it
refuse unknown bits, mirroring the engine, either in S0 or in S2 before the bit
is reserved. Other Python readers that parse the header
(`tools/datadict/parsers/dbf_header_parser.py`, `tools/dbf/minidb_depth_census.py`,
`tools/gui_preview/*`) were found by `git grep "table_flags\|0x64"` and were not
read; they belong to the same follow-up.

---

## M4 -- who reads or writes DBF bytes outside the record choke point

### Method

1. `git grep "\.io()\|\bio()\."` over `src/` and `include/`, excluding
   `src/AIPortal` and `src/xbase/dbf_file.cpp`, to find every user of the
   DbArea byte stream.
2. `git grep` for whole-file operations (`copy_file`, `rename`, `resize_file`,
   `MoveFileEx`, `CopyFile`) and for raw streams (`ofstream`, `ifstream`,
   `fstream`, `fopen`, `CreateFileW`) over `src/cli`, `src/xbase`, `src/memo`,
   then each hit in a DBF-touching command was read and classified.

**Scope limit, stated:** step 2's stream grep was filtered to lines mentioning a
path or table, so a raw stream named without those words would be missed. The
file list was read by hand; a raw stream on a DBF in a file not listed below was
not looked for. This is an inventory to start S2 from, not a proof of absence.

### A. The engine choke point holds

Inside `DbArea`, record bytes move in exactly these places:

| Site | Kind |
| --- | --- |
| `src/xbase/record_view.cpp:86-87`, `:101-102` | record read (`readCurrent`, raw variant) |
| `src/xbase/record_view.cpp:285-287` | record write (`writeCurrent`) |
| `src/xbase/dbf_file.cpp:393-500` | `appendBlank` and the header record-count patch (`:464`, `:477`) |
| `src/xbase/x64_field_meta.cpp:91-138` | X64M metadata block read (header area, not records) |
| `src/xbase/dbf_create.cpp` | table creation |

`src/cdx/cdx_file.cpp` and `src/cnx/cnx_file.cpp` use their own `io()` on
their own files, not the DBF. **So the WAL overlay planned at
`gotoRec64`/`readCurrent` covers every engine record read, and the WAL writer
at `writeCurrent`/`appendBlank` covers every engine record write**, except the
bypasses below.

### B. Bypass WRITERS (must be routed or fenced in WAL mode)

| Site | What it does | WAL-mode rule |
| --- | --- | --- |
| **`src/cli/cmd_recall.cpp:145-171`, called at `:238`** | **RECALL clears the delete flag with its own `std::fstream` on the DBF path**, not through `writeCurrent`. It also bypasses the table buffer, and computes the offset from the classic 32-bit `HeaderRec` (`data_start`, `cpr`, `num_of_recs`) rather than the x64 extension. | **Finding (F-1, below).** Must go through `writeCurrent` before WAL mode can be honest. |
| `src/cli/cmd_pack.cpp:309-398` (renames), `:581-686`, `:1011-1067` (streams) | PACK rewrites the DBF, and the DTX with it, into a temp file and swaps by rename | whole-file: full checkpoint, no marks, then reset the WAL (table fingerprint changes) |
| `src/cli/cmd_turbo_pack.cpp:223`, `:439-458` | TURBOPACK, same shape, DBF only | same as PACK |
| `src/cli/cmd_zap.cpp:185-199`, `:312-378` | ZAP rebuilds a header-only DBF and swaps | same as PACK |
| `src/xbase/fields_mgr.cpp:364-376` | structure change: temp file, rename-swap | same as PACK |
| `src/cli/cmd_workspace.cpp:4715-4740` | WORKSPACE WRITEBACK replaces files under the workspace's DBF root, with `.__wbak` backups | same as PACK for any DBF it replaces |
| `src/cli/cmd_ddl.cpp:255-268`, `:422-431` | `write_text_file`, `copy_file_safe`, `save_bytes_file` | **not classified** -- whether any target is a live DBF was not read |

### C. Bypass READERS (see only checkpointed bytes in WAL mode)

| Site | What it does | WAL-mode rule |
| --- | --- | --- |
| `src/cli/cmd_copy.cpp:190-216` `copy_file_binary`, used at `:296`, `:833`, `:1301`, `:1411` | COPY forms that move the DBF as bytes | full checkpoint before the byte copy, or the copy is stale |
| `src/cli/cmd_pack.cpp`, `cmd_turbo_pack.cpp`, `cmd_zap.cpp` (source reads) | read the original DBF raw while rebuilding | covered by the whole-file rule above |
| `tools/fullstack_docs/dbfread.py` and the other Python header readers in M3 | read the DBF directly | refuse unknown `table_flags` (M3) |

`src/cli/cmd_sort.cpp:534`, `cmd_tupexport.cpp:284`, `cmd_index.cpp:241/264`,
`cmd_validate_unique.cpp:509`, `cmd_autodbf.cpp`, `cmd_importsql.cpp` and
`cmd_ersatz.cpp` open streams on **output or input files that are not the live
table** (sorted copies, exports, index files, reports, CSV/SQL sources) and are
not bypasses of the live DBF.

### F-1. RECALL writes the DBF behind the engine's back

`dbf_clear_delete_flag_on_disk` (`src/cli/cmd_recall.cpp:145-171`) is the one
record-level write found outside `writeCurrent`. Three consequences, read from
source and not run:

1. **Table buffer bypass.** A RECALL under `TABLE ON` lands on disk at once,
   unbuffered and unjournaled, while every other record write in the area is
   buffered.
2. **Geometry.** It reads the 32-byte classic `HeaderRec` and uses
   `num_of_recs` (32-bit) and `data_start`/`cpr` (16-bit header fields). For an
   x64 table `data_start_64`/`record_size_64` are authoritative; they agree with
   the 16-bit mirrors while they fit (the x64 validator checks that,
   `xbase_64.hpp:650-656`), so this is likely correct today for ordinary
   tables and wrong past the 16-bit and 32-bit limits. Not measured.
3. **WAL mode.** It would write the DBF directly while the WAL holds frames, so
   a snapshot reader would never see the recall and checkpoint would overwrite
   it.

Recommended S0 fix: RECALL clears the flag through `DbArea` and `writeCurrent`
(the delete path already uses `deleteCurrent` -> `writeCurrent`,
`dbf_file.cpp:507-515`). Small, and independent of WAL. **Not done here**; it
is source, and needs the lane number and the owner's go like M1 and M2.

---

## What changes in the stage-0 plan

| Item | Before measuring | After |
| --- | --- | --- |
| M3 header flag | design + wire a refusal, ship a release ahead | **already shipped (`v0.6.0`)**; S2 just reserves bit `0x20`. Follow-up: Python readers refuse unknown bits |
| M4 bypass inventory | unknown size | 1 record-level bypass writer (RECALL), 5 whole-file rewriters + 1 unclassified, 1 byte-copy reader family, Python header readers |
| New S0 item | -- | **F-1: route RECALL through `writeCurrent`** |
| M1, M2 | unchanged | unchanged; waiting on the lane number |

## NOT CLAIMED

- Nothing run. F-1's effects are read from source.
- The M4 inventory is bounded by the greps named in Method; it is not a proof
  that no other bypass exists.
- `cmd_ddl.cpp`'s targets were not classified.
- The Python readers other than `dbfread.py` were found, not read.

## GOOD NEIGHBOR

- WHAT CHANGED: one new document, this file.
- WHOSE AREA: WAL snapshot stage 0 (owner's design lane). F-1 sits in RECALL's
  area; named here, not fixed.
- AUTHORIZATION: owner, 2026-12-03, decision card "Go: M1 to M4 as proposed".
- VERIFY / UNDO: re-run the greps in Method at `ba8a6085a`; delete this file to
  undo.
