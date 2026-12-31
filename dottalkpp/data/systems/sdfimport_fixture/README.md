# sdfimport_fixture -- SDF_IMPORT regression fixture

For `dottalkpp/data/scripts/sdf_import_regression.dts` (2026-12-31 PT). Small
fixed-width files, made up, byte exact (`.gitattributes` keeps git off them):

| File | What it holds |
| --- | --- |
| `BOOKS.DAT` | three books, CR LF line ends, an empty line, a line cut short after the title, a DOS end mark |
| `STRAY.DAT` | line 2 has text at places the test names no column for |
| `BADNUM.DAT` | line 2 has a price that is no number |
| `KEYED.DAT` | a value for a PRIMARY key column |

The spec builds SDO, SDI, SDB and SDK under `dbf/` and erases them at both ends;
only this README, the files above and `dbf/.gitkeep` are tracked.
