# DDICT FROM fixture (metadata viewer M2c, DQ-0104)

`source/` holds the six DATA_DICTIONARY_* schemas and seed CSVs for a two-table
demo family, written by `tools/fullstack_docs/dictionary_snapshot.py`
`build_graph`. `REGRESSION RUN DDICT_FROM` loads them into `dbf/` with
`DDL CREATE DBF X64 ... SEED CSV`, reads them with `DDICT FROM`, and erases them
again, so `dbf/` stays empty in the tree.
