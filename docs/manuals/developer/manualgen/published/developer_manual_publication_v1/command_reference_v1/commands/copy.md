<!-- CANDIDATE ONLY: report-only command-reference page; no publication authority. -->
# COPY

- Catalog/topic: `DOT` / `COPY`
- Status: `supported`
- Implemented/supported: `T` / `T`
- Primary/confidence: `DOTREF` / `CATALOG`

## Summary

Copy the current DBF, convert the current table to a target DBF flavor, or copy a filesystem file.

## Status

- implemented=yes; supported=yes

## Syntax

- COPY &lt;source&gt; TO &lt;target&gt;

## Usage

- COPY USAGE
- COPY TO &lt;DBFNAME&gt; [WITH SIDECARS] [OVERWRITE]
- COPY TO &lt;DBFNAME&gt; AS &lt;MSDOS|DBASE|FOX26|FOXPRO|VFP|X64&gt; [KEY DROP] [OVERWRITE]
- COPY TO &lt;DBFNAME&gt; AS X64 VECTOR [KEY DROP] [OVERWRITE]
- COPY FILE &lt;SRC&gt; TO &lt;DST&gt; [OVERWRITE]

## Copy a table between workspaces

Open both workspaces in this session. Use `COPY TABLE STUDENTS FROM mcc_x64 TO mcc_v3 WITH INDEXES`
to name both ends. To copy the current table out, use `COPY TABLE TO mcc_v3 WITH INDEXES`.
To bring a table in, close every area using the destination first, then name
the table explicitly, for example `COPY TABLE STUDENTS FROM mcc_x64 OVERWRITE`.

An omitted table name comes from the current work area. An omitted workspace
defaults to the current workspace. Specify at least one of `FROM` and `TO`.
Even with `OVERWRITE`, the command refuses an open destination before writing.

Source supplement from `src/cli/cmd_copy.cpp` (usage, examples and notes).
The provenance counts below describe the original HELP extract only.

## Example

- COPY TO students_copy
- COPY TO students_x64 AS X64 VECTOR OVERWRITE
- COPY TO students_vfp AS VFP
- COPY TO students_backup WITH SIDECARS OVERWRITE
- COPY FILE source.txt TO tmp\source_copy.txt OVERWRITE

## Note

- COPY USAGE prints usage and does not require an open table.
- COPY TO requires an open table.
- COPY FILE does not require an open table.
- WITH SIDECARS applies only to binary COPY TO.
- OVERWRITE is required when the destination already exists.
- KEY DROP accepts a destination that cannot carry the source's primary key. Without it, COPY TO ... AS REFUSES rather than discarding the designation in silence -- which is what a downgrade to VFP, FOX26 or
- MSDOS does, since those headers have nowhere to record one.
- Binary COPY TO takes exactly one destination token; a stray token after it REFUSES (corrected 2026-09-23: COPY TO &lt;name&gt; VECTOR without AS X64 used to fall through to a silent binary copy).
- refuses:
- VECTOR without AS X64 (any position), stray tokens after the binary destination, unknown flavors, key-carrying source into a keyless target without KEY DROP.

## Related

- USE
- EXPORT
- PACK

## Provenance

- Topic key: `DOT|COPY`
- Included HELP rows: `33`
- HELP reference run: `MANRUN-20260924T230323Z-76AD9EBC`
- Disposition run: `MANRUN-20260925T002350Z-BF0876DF`
- Authority: `candidate_only`; `publication_authority_claimed=0`
