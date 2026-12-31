# exportmap_fixture -- EXPORT_MAP regression fixture

For `dottalkpp/data/scripts/export_map_regression.dts` (2026-12-31 PT): files
written for other programs by a map file, and read back by the same map. The
people are made up.

| Files | What they show |
| --- | --- |
| `orders.csv` | the rows the spec starts with |
| `orders.map` | semicolons, Windows-1252, `DD.MM.YY`, a decimal comma, codes, a word for empty, a column written empty |
| `orders_tab.map` | tabs, no line of names, cents, columns in the order of their numbers |
| `orders_json.map` | JSON, numbers without quotes, `null` |
| `sums.map` | the answer to a question, with two decimals |
| `bad_*.map` | one reason each to refuse, by row and field |

The spec also sends `../importmap_fixture/BOOKS.DAT` in and out by one map, and
the grader compares the bytes. It builds EMO, EMB and EMC under `dbf/` and
erases them at both ends.
