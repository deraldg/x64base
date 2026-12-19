# Columnar C1: column sidecar plan (V1)

Status: C1a done (DQ-0125, PR 502, Grimwood check passed 2026-12-19 PT). C1b and C1c not started.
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

## Next

- C1b: `.xcol` writer and reader, BUILDCOL / DROPCOL / STATUS line, companion
  list (ERASE, COPY, RENAME carry the file).
- C1c: spec XCOL_FRESHNESS, each kind of write flips the line to stale.
