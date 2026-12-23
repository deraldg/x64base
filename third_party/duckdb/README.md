# DuckDB C API header (vendored)

DuckDB is an in-process analytical database by the DuckDB Foundation and its
contributors, <https://duckdb.org>, under the MIT licence (`LICENSE` here).

| File | From | Note |
| --- | --- | --- |
| `duckdb.h` | `duckdb-shared-libs-windows-amd64.tar.gz`, release v2.0.1 | CR characters removed, otherwise unmodified. SHA-256 `1c79e6def4d34d0053d0976b292dd7ca558355dd62cd9d6242ff0cf3dfdd1f99` |
| `LICENSE` | the v2.0.1 source tree | unmodified |

Only the header is in this tree. The library is an optional download, loaded
when the `DUCKDB` command is first used:

- Windows: `tools\duckdb\Get-DuckDB.ps1`
- Linux, macOS: `tools/duckdb/get_duckdb.sh`

To move to a newer DuckDB, change these together: `duckdb.h`, `LICENSE`, the
hash above, `tools/duckdb/duckdb_release.csv`, and `kPinnedVersion` in
`include/duckdb/duckdb_adapter.hpp`. Then run `REGRESSION RUN DUCKDB_CMD`.
