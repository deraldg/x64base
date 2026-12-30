# Chinook (DBeaver sample) as an x64base system bundle

Status: review-needed. Built 2026-12-08 by member.ai.claude on Grimwood (Windows x64, MSVC
Release), rebuilt 2026-12-09 on the engine with the import fixes (60be24363) and the field-rules
retirement (849ad9636): the feed now carries SQLite's own datetime text and the bundle needs no
rules file. Committed 2026-12-09 on the owner's go, without `lmdb/` (derived, about 1.4 GB;
the build's BUILDLMDB YES makes it).

Source: DBeaver EE 26.3.0's own sample, copied byte-identical (SHA-256
`BDF635BE69850BD3BE09C9A2DBEEF7DDFB80036BD3EF3381383CD03B61E4A61A`) from
`%APPDATA%\DBeaverData\workspace6\.metadata\sample-database-sqlite-1\Chinook.db`. It is the
classic Chinook schema: 11 tables, 15,607 rows, 11 FKs, no BLOBs, no memo-length text.

## Credit and license

Chinook is the work of **Luis Rocha**, published at
https://github.com/lerocha/chinook-database under the MIT license
(Copyright (c) 2008-2024 Luis Rocha). DBeaver ships it as its SQLite sample.
The music catalog comes from a real iTunes library; the customer and employee
names are made up.

The project keeps both copies (owner ruling 2026-12-09): the original SQLite
file under `sqlite/` for SQLite work, and this x64base conversion for
comparisons. Both carry the license: `sqlite/LICENSE.md` beside the original
and `LICENSE.md` at the bundle root for the conversion (the DBF tables, feeds,
schemas and proofs are derived from Luis Rocha's data). Keep the notice with
any copy that is shipped.

## Layout

| Path | What |
|---|---|
| `sqlite/Chinook.db` | the source, authoritative, opened read-only by every tool here |
| `scripts/generate_chinook_mirror.py` | SQLite -> `feed/*.psv` + `schemas/*.schema.json` + `chinook_contract.json` |
| `scripts/gen_build_dts.py` | contract -> `scripts/chinook_build.dts` |
| `scripts/chinook_build.dts` | DDL CREATE DBF X64, IMPORTSQL FILE ... NULL AS \N, CDX tags, BUILDLMDB YES (rerun-safe) |
| `../../scripts/chinook.dts` | `DO chinook`: enters workspace CHINOOK with its DBF/INDEXES/LMDB paths |
| `scripts/chinook_enter_check.dts` | graded check for `DO chinook` (4 markers; `proofs/enter_check_transcript.txt`) |
| `scripts/chinook_open.dts` | opens all 11 tables with CDX orders and 6 REL relations |
| `scripts/chinook_oracle.py` | 14 SQLSEL vs SQLite pairs; report in `proofs/oracle_report.txt` |
| `dbf/ indexes/` | the x64 tables and CDX containers (committed) |
| `app/` | the house app over these tables: its menu, designed screens and captions (`house_app.run.ps1 chinook`; `../../apps/README.md`) |
| `lmdb/` | the CDX tags' LMDB envs: NOT committed, made by the build |
| `../../workspaces/chinook.dtschema` | WORKSPACE SAVE chinook V3 (tables + relations); local only, not committed |

Type mapping (declared type, never inference): INTEGER -> I, NUMERIC(10,2) -> N(12,2),
DATETIME -> T, NVARCHAR(n) -> C(n). Columns without NOT NULL are `nullable` and keep real
NULLs (Composer 978, Company 49, ... all preserved). Tags: every PK and FK column.
Primary keys (2026-12-19 PT): the build stamps each table's SQLite primary key into the
x64 header after the load (`SET UNIQUE FIELD <f> PRIMARY`, then `VALIDATE UNIQUE`), since
IMPORTSQL refuses to feed a stamped key. PlaylistTrack's key is two fields (PlaylistId,
TrackId); x64 has no multi-field key yet, so it stays unstamped. The `.ddl.json` sidecars
carry the 11 declared relations (EMIT SIDECARS copies them; the Dec 9 build predates that).

Rebuild from the data root: `DOTSCRIPT systems/chinook/scripts/chinook_build.dts`. On a fresh
clone run it once before opening: it recreates `lmdb/` (the script uses only data-root-relative
paths, so it works from any clone).
Enter: `DO chinook` -- workspace CHINOOK, paths on this bundle; `WORKSPACE SWITCH CHINOOK`
later restores them (R131). Then `USE <table>` by name.
Open: `DOTSCRIPT systems/chinook/scripts/chinook_open.dts` (full fidelity) or
`WORKSPACE LOAD chinook` (tables + relations, no index orders, see F8).
Oracle: `.venv312\Scripts\python.exe -I dottalkpp\data\systems\chinook\scripts\chinook_oracle.py`
-> 14/14 PASS (joins, 3-table chains, self LEFT JOIN, NOT EXISTS, NULL counts, UTF-8, T, I, N).

ODBC: per-user DSNs `x64base_chinook` (READONLY, this `dbf/`) and `x64base_chinook_rwprobe`
(READWRITE, a scratch copy of an empty Genre) on driver 0.3.4 nolmdb.

## Findings (co-development)

- **F1 ODBC: T fields block the whole table.** `SELECT *` on Employee and Invoice -> `0A000`
  "Field needs a lossless session-owned ODBC decoder" (session.cpp decoder accepts CNFDLIYB;
  no T). Selecting only non-T columns works.
- **F2 IMPORTSQL FILE stores an unaccepted T value as BLANK, silently.** The native T gate
  (field_store_validation.cpp) accepts only `YYYYMMDD[HHMMSS]`; ISO `1962-02-18 00:00:00` is
  refused there, but IMPORTSQL reported `Rows imported: 8` with every date blank. SQLSEL's
  path does take ISO. Worked around by feeding compact stamps.
  FIXED 60be24363: IMPORTSQL converts ISO D/T per field (UTC rules); the feed now carries the
  ISO text as SQLite holds it. Spec IMPORTSQL_ISO.
- **F3 Engine bootstrap rules key on bare field names, for every table.**
  field_constraints.cpp: any field named STATE must match `^[A-Z][A-Z]$` (also STATUS, AGE,
  PRICE, AMOUNT, BALANCE, GPA). Customer.State "Dublin" refused the import. Worked around
  with a bundle-local rules.meta binding; a foreign schema migration should not need one.
  FIXED 849ad9636 (AIF-184 P5): the name-keyed rules are retired; rules come only from the
  database's own rule catalog. The bundle's rules files are gone; Customer.State loads as-is.
- **F4 IMPORTSQL FILE is not all-or-nothing.** The F3 refusal at data row 46 left 45 rows
  appended (IMPORT's notes promise nothing is appended on refusal; IMPORTSQL did).
  FIXED 60be24363: IMPORTSQL checks every row first; one bad value refuses the file, nothing
  appended. Spec IMPORTSQL_ISO.
- **F5 Stale index after DDL CREATE ... OVERWRITE.** The old CDX/LMDB stay in the INDEXES
  path, USE auto-attaches them, and IMPORTSQL FILE does not maintain the attached tags.
  Result: COUNT under the order said 45 of 59, and a SQLSEL CDX-seek join returned wrong
  counts (Q06: 16/17/12 vs 21/20/18) with no warning. Plain BUILDLMDB in a script then refuses
  without YES, so the first rebuild silently kept the stale index.
  FIXED 60be24363: CREATE ... OVERWRITE retires the old indexes and LMDB envs, naming each;
  IMPORT and IMPORTSQL keep the attached index current. Spec IMPORT_INDEX.
- **F6 ODBC: non-ASCII text.** Reading a row with any UTF-8 cell -> `22018` "Non-ASCII text
  encoding is not defined by this slice" (6 of 11 Chinook tables); writing one via a WCHAR
  parameter -> same 22018. The engine itself stores and compares UTF-8 fine (Q09 passes).
- **F7 ODBC write path (DBeaver Data Transfer shape).** On a READWRITE DSN: INSERT literal,
  INSERT with `?` params, NULL param, and BEGIN/COMMIT all work. `CREATE TABLE` -> `0A000`
  "Only SELECT is accepted by this context", so a Data Transfer that creates its target fails;
  mapping into an existing table works for ASCII rows only (F6). For Chinook that would fail
  on 6 tables and cannot read back 2 (F1). The live DBeaver GUI run was not done.
- **F8 WORKSPACE SAVE (default V2) records bare dbf names**, so LOAD in a fresh session aborts
  (looks in data/dbf). V3 records DBFROOT/LMDBROOT and loads 11 tables + 6 relations, but no
  INDEXROOT and no index orders: joins fall back to nested-loop scans.
- **F9 small:** DDL CREATE with a relative output path writes under `data/tmp/`, while USE
  resolves the same path from `data/`; a DOTSCRIPT nested inside a DOTSCRIPT did not find a
  data-root-relative path; PlaylistTrack's composite PK has no tag form (a tag is one field).
  The build script now avoids the first by pointing the TMP slot at `dbf/` for the build.
  Measured again 2026-12-09: `DO chinook` inside a running script looks for
  `systems/chinook/scripts/chinook.dts` (beside the running script) and reports "script not
  found"; at the prompt it finds `scripts/chinook.dts` in the SCRIPTS slot. Not fixed here.
