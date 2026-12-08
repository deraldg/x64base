<!-- CANDIDATE ONLY: report-only command-reference page; no publication authority. -->
# VDISK

- Catalog/topic: `DOT` / `VDISK`
- Status: `supported`
- Implemented/supported: `T` / `T`
- Primary/confidence: `DOTREF` / `CATALOG`

## Summary

Manage the in-process RAM virtual disk used by in-memory X64 DBF tables, native CDX-V64 indexes, and related transient storage.

## Syntax

- `VDISK USAGE`
- `VDISK MOUNT | ON`
- `VDISK UNMOUNT | OFF | CLEAR`
- `VDISK STATUS`
- `VDISK CONFIG`

## Storage behavior

- MOUNT points DBF, INDEXES, and LMDB slots under the relocatable RAM slot.
- CREATE X64, USE, CDX, SET ORDER, and REINDEX can then operate with no corresponding table or index file on disk.
- STATUS reports the RAM root, mount state, bytes used, and resident files.
- The default RAM root is `<DATA>/ram`; use `SET PATH RAM <path>` before MOUNT to relocate it.

## Ephemeral-data warning

UNMOUNT, OFF, and CLEAR drop every resident RAM file. VDISK is process-local and ephemeral; treat those actions as destructive to in-memory data.

## Configuration boundary

The optional `bin/vdisk.ini` configuration is a local, review-required extension until its source/config files are committed. Core VDISK and ramfs behavior are supported and runtime-proven independently of that extension.

## Related

- SET PATH
- CDX
- SET ORDER
- REINDEX

## Provenance

- Topic key: `DOT|VDISK`
- Included HELP rows: `37`
- HELP reference run: `DOCFLUSH-20260722-001/help_meta_export_v5`
- Disposition run: `POSTBASELINE_SUPPORTED_COVERAGE_REPAIR`

