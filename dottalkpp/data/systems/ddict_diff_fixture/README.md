# DDICT DIFF / ANOMALIES fixture (metadata viewer M4, DQ-0094)

`source/a` and `source/b` are two harvest snapshots (the six DATA_DICTIONARY_*
schemas and seed CSVs each), written by `make_fixture.py` through
`tools/fullstack_docs/dictionary_snapshot.py` `build_graph`. Rerun it after a
`build_graph` change. `REGRESSION RUN DDICT_DIFF` loads them into `dbf/a` and
`dbf/b` with `DDL CREATE DBF X64 ... SEED CSV`, runs `DDICT DIFF` and
`DDICT ANOMALIES` over them, and erases them again, so `dbf/` stays empty in
the tree.

- a: `schema.ddd_demo` (DDDPARENT: ID N6 with tag ID, AMT N8.2; DDDCHILD: PID,
  NOTE C30, relation to DDDPARENT) and `schema.ddd_x32` (the same, flavor x32).
- b: `schema.ddd_demo` a day later (AMT N10.2, new CODE, NOTE gone, a relation
  to DDDGONE, which is not in the family) and `schema.ddd_vfp` (x64 flavor in a
  dbf/vfp folder).
- c (M4c): `schema.ddd_lite`, a SQLite original (PARENT with a UNIQUE autoindex
  on CODE, CHILD with an FK index and a relation, view V_KIDS), and
  `schema.ddd_lite.x64`, its x64 copy (`copy_of`): LITE_* files, the relation
  in the DDL's logical names, NOTE typed N(5), CODE not unique, no primary key
  on CHILD. `DDICT DIFF COPY` reports those four and nothing else.
