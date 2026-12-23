# DuckDB (optional)

The `DUCKDB` command runs [DuckDB](https://duckdb.org) inside DotTalk++, the
way `SQLITE` runs SQLite. Use it to query CSV, Parquet and JSON files without
importing them, to open `.duckdb` files, and to check an answer from `SQLSEL`
against an independent engine.

DuckDB is a separate download, about 20 MB (62 MB unpacked). Everything else
in DotTalk++ works without it, and `SQLSEL` never uses it.

## Install the library

dottalkpp itself must be new enough to have the command. If `DUCKDB` answers
`Unknown command`, the program was built before 2026-12-22 PT: install a newer
release, or build the current source first, then come back here:

```powershell
cmake --build build --config Release --target dottalkpp
```

Either:

- unzip `x64base-<version>-duckdb-addon-windows-x64.zip` from the release page
  into the folder that holds your x64base folder. It adds `bin\duckdb.dll` and
  DuckDB's MIT licence. (Releases made after 2026-12-22 have this file.)
- or, from the source tree, run the fetch script. It downloads the one release
  x64base is tested with, checks its SHA-256, and copies it beside dottalkpp:

  ```powershell
  pwsh -NoProfile -File .\tools\duckdb\Get-DuckDB.ps1
  ```

  ```bash
  bash tools/duckdb/get_duckdb.sh                         # into dottalkpp/bin
  bash tools/duckdb/get_duckdb.sh dottalkpp/bin-wsl-lean  # for wslrun.sh
  ```

`DUCKDB STATUS` shows whether the library was found and where it was looked
for. To use another copy, set `DOTTALK_DUCKDB_LIB` to its full path before
starting DotTalk++.

## Use it

```text
DUCKDB OPEN :memory:
DUCKDB SELECT * FROM 'sales.parquet' LIMIT 10
DUCKDB EXEC CREATE TABLE s AS SELECT * FROM read_csv('sales.csv')
DUCKDB SELECT region, sum(amount) FROM s GROUP BY region
DUCKDB CLOSE
```

`DUCKDB USAGE` lists every form. To compare with `SQLSEL`, write the table out
with `EXPORT TO <file>.csv CSV` and query the file.

## Limits

- `SELECT` shows at most 200 rows, and says so when there were more.
- `OPEN <file>` creates the file if it is not there; add `READONLY` to prevent
  that and to refuse every write.
- Extensions and network addresses are off. `INSTALL`, `LOAD` and `https://`
  or `s3://` files are refused.
- DuckDB's memory limit is the engine budget (`SET MEMORY`) at the time of
  `OPEN`.
- DuckDB does not read x64base tables directly.
