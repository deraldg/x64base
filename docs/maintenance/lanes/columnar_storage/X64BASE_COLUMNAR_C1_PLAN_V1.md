# Columnar C1: column sidecar plan (V1)

Status: C1a done (DQ-0125, PR 502, Grimwood check passed 2026-12-19 PT). C1b done (DQ-0130, PR 510, Grimwood check passed 2026-12-19 PT: 1M build 0.66 s, curated 39/39). C1c done (DQ-0136, PR 519, Grimwood check passed 2026-12-19 PT). C1 complete.
Date: 2026-12-18 PT. Lane: columnar_storage (AIF-209).
Full plan with prior art and options: Claude Doc "Columnar C1: column sidecar
plan" (https://claude.ai/artifact/6UT19xLgbWPzyKhCpSmSUo). This file is the
tree copy of the decisions and of what each step changed.

## What C1 delivers

A rebuildable column copy of an x64 table, a `<table>.xcol` sidecar, and a
check that knows exactly when that copy no longer matches the table. Nothing
reads the copy until C2, so C1 cannot change any query answer. The x64 row
table is always the truth (CS-c); deleting a `.xcol` loses nothing.

## Decisions already made

- CS-a..CS-j approved 2026-12-18 PT (white paper in this folder).
- CS-d, freshness, decided 2026-12-18 PT (owner, card): option A, a write
  counter in the x64 header plus stamps. Rejected: B, stamps only (misses an
  in-place REPLACE inside one clock tick on FAT or some shares); C, checksum
  the table on open (reads the whole table every open).
- CS-h (C3 delta write hook) is not decided; it comes with the C3 plan.

## C1a: the write generation (DQ-0125)

`LargeHeaderExtension::write_generation` (include/xbase_64.hpp, byte 40 of the
extension, file byte 72) takes the old `reserved[0]` slot, which every
writer always wrote as 0. So every existing table reads as generation 0, the
extension stays 64 bytes, and older exes read and write the table as before
(they ignore the field and do not move it).

When it moves:

| Path | Where | How often |
|---|---|---|
| REPLACE, DELETE, RECALL, NULL changes, SQL COMMIT | `DbArea::writeCurrent` | once per open, at the first write |
| APPEND | `DbArea::appendBlank` | same |
| IMPORTSQL / bulk append | `DbArea::bulkAppendFlushChunk_` | same |
| PACK | cmd_pack.cpp, both rewrite paths | once per PACK |
| ZAP | cmd_zap.cpp | once per ZAP |
| WORKSPACE WRITEBACK | cmd_workspace.cpp, on the bytes before they land | once per written .dbf |

The DbArea helper `bumpWriteGeneration_` writes and flushes the new number
BEFORE the row bytes it covers, so a crash in between leaves a copy marked
stale for nothing rather than a changed table whose copy looks fresh. A
read-only open, or an open that only reads, never moves it. Classic and VFP
tables have no slot and are left alone. `DbArea::writeGeneration()` reads
the number from disk.

Not moved, on purpose: CREATE writes 0. FIELDMGR (structure changes) builds
a new table; the `.xcol` will also record a fingerprint of the field
descriptors, so a structure change reads as stale whatever the number says.
TURBOPACK refuses x64 tables. The AIF-178 bypass inventory
(X64BASE_WAL_S0_M3_M4_MEASUREMENTS_V1.md) lists the whole-file rewriters; the
DDL writes it left unclassified write JSON sidecars and a fetched file, not a
live table.

Known gap: an open that already bumped and stays open while BUILDCOL runs
can keep writing without moving the number again. The `.xcol` stamps
(modified time, size, record count) catch it except inside one clock tick on
FAT. C1b plans to refuse BUILDCOL while another session holds the table for
writing.

Proof (Linux, core-lmdb): new ctest `dottalkpp_x64_write_generation_test`
(every write path moves it by exactly 1 per open, reads and read-only opens
never, the bump is on disk before the first row, both whole-file helpers,
classic tables untouched, an older table goes 0 -> 1). The golden-bytes x64
fixtures (GB_X64.dbf, GI_X64.dbf) change at byte 72 only, 00 -> 01, because
their fixture script writes rows after CREATE.

## C1b: BUILDCOL / DROPCOL (DQ-0130, 2026-12-19 PT)

Built in the CLI, no new engine module: include/cli/xcol_store.hpp (format
and freshness rules), src/cli/xcol_store.cpp, src/cli/cmd_xcol.cpp.

- `BUILDCOL [FIELDS a, b] [VERIFY]`, `BUILDCOL STATUS`, `BUILDCOL VERIFY ONLY`,
  `DROPCOL`. The current area only.
- Format version 1: 128-byte header (stamps, field fingerprint), blocks of
  8,192 rows (deleted flags, then per column a status byte per row and the
  values), a column directory, a block index (offset, length, null count,
  FNV-1a checksum, 16-byte min and max zone keys per column block), and a
  24-byte footer (header and body checksums). N/F are the exact double the
  FOR evaluator reads (`fieldNumFromBuffer`); C D L I Y T are raw field
  bytes; M and W have no column form and are skipped and named.
- Written as `<table>.xcol.tmp` under the table lock and renamed into place;
  refused if the stamps moved during the build. A torn or damaged file reads
  as unusable, never fresh. STATUS reads the header and footer only; VERIFY
  re-reads the body checksum and every value against the table.
- Freshness: write generation, modified time, size, record count and a
  fingerprint of the field descriptors. The known gap above is closed for
  the building session: `DbArea::rearmWriteGeneration()` (owner approved
  2026-12-19 PT, one inline line in include/xbase.hpp) makes the next write
  in the same open move the generation again. Another process that already
  bumped and keeps writing without a table lock is still caught only by the
  stamps.
- STATUS and DESCRIBE print one XCOL line only when a copy exists. ERASE
  removes the copy (companion list); DDL CREATE OVERWRITE retires it. COPY
  makes a new table, so no copy goes with it. There is no table RENAME
  command.
- Proof (Linux, core-lmdb): spec XCOL_BUILD (registry 195) and
  src/tests/test_xcol_cli.py (20,000 rows in 3 blocks; torn, no footer,
  header flip, body flip, junk, rebuild). 1M rows (5 columns): build
  0.4-0.5 s, 54.7 MB; VERIFY about 0.35 s.

## C1c: every write marks the copy stale (DQ-0136, 2026-12-19 PT)

Spec XCOL_FRESHNESS (registry 196) builds a fresh copy before each step and
reads BUILDCOL STATUS after it:

| Step | XCOL line |
|---|---|
| LIST, COUNT FOR, SQLSEL SELECT, close and reopen | fresh |
| REPLACE, DELETE, RECALL, APPEND BLANK | stale (write generation) |
| SQLSEL INSERT, UPDATE, DELETE | stale (write generation) |
| SQLSEL UPDATE matching no row | fresh (nothing changed) |
| IMPORTSQL, PACK, ZAP | stale (write generation) |
| FIELDMGR APPEND | stale (table structure changed) |
| COPY TO | the new table has no copy |
| DDL CREATE DBF ... OVERWRITE | the old copy is retired |

src/tests/test_xcol_cli.py adds CROSS-W (a write from another process reads
as generation N -> N+1) and CROSS-R (a reading process leaves it fresh).

Found while writing it: ZAP warned "header does not end with 0x0D
terminator" on every x64 table, because it read the last header byte; the
x64 terminator sits on the descriptor grid, as PACK already checked. Fixed
in cmd_zap.cpp. Noted, not changed: FIELDMGR rebuilds the table, so its
write generation restarts low; the field fingerprint (and the file stamps)
still mark the copy stale.

## Next

- C2: X64BASE_COLUMNAR_C2_PLAN_V1.md (C2a FOR block skipping, DQ-0138).
