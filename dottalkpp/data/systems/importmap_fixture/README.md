# importmap_fixture -- IMPORT_MAP regression fixture

For `dottalkpp/data/scripts/import_map_regression.dts` (2026-12-31 PT). Made-up
files of other programs, and the map files that say how each fits our tables.
They are byte exact (`.gitattributes` keeps git off them).

| Files | What they show |
| --- | --- |
| `BOOKS.DAT`, `books.map` | a DOS program's fixed places: code page 437, CR LF, amounts in cents, `00000000` for no day, codes, a fixed word for every row, a row count and a total |
| `members.csv`, `members.map` | a spreadsheet: semicolons, `1.250,50`, a minus at the end, years of two digits, a cell with a line break in a column left out |
| `loans.csv`, `loans_tab.map` | tabs, and no line of names |
| `loans.ndjson`, `loans_json.map` | one JSON object a line, with a null |
| `loans_sqlite.map` | a table in a SQLite file that the spec itself writes with `EXPORT` |
| `no key.csv`, `numbered.map` | a name with a space, and rows without a key that get 1, 2, 3 |
| `many.csv`, `bad_many.map` | ten wrong lines: eight are named, two are counted |
| `odd.csv`, `ok.csv`, `bad_*.map` | one thing wrong each; every one is refused, by name |

The spec builds IMB, IMM and IML under `dbf/` and erases them at both ends.
