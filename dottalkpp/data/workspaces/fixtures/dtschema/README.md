# DTSCHEMA header fixtures (frozen)

Owner ruling 2026-12-13 (DTSCHEMA 4 plan, rulings S-b and S-e): the
`dtr_legacy_*` files keep the OLD `DTSHEMA` spelling on purpose, forever, so
the reader's promise that every pre-v4 file still opens stays tested. Do not
"fix" their spelling, and do not migrate them with the shipped postures.

Read by the `DTSCHEMA_READ` regression (dottalkpp/data/scripts/dtschema_read_regression.dts).

| File | Header | Expected |
|---|---|---|
| dtr_legacy_v1 | DTSHEMA 1 | loads |
| dtr_legacy_v2 | DTSHEMA 2 | loads |
| dtr_legacy_v3 | DTSHEMA 3 | loads |
| dtr_spelled_v2 | DTSCHEMA 2 | loads (right spelling, old number) |
| dtr_v4_definition | DTSCHEMA 4 / KIND DEFINITION | loads |
| dtr_v4_session | DTSCHEMA 4 / KIND SESSION, plus an AREA field the reader does not know (`engine=`) | loads; the unknown field is ignored (S-d) |
| dtr_bad_legacy_v4 | DTSHEMA 4 | refused (never existed) |
| dtr_bad_v5 | DTSCHEMA 5 | refused (newer than this reader) |
| dtr_bad_v4_nokind | DTSCHEMA 4, no KIND | refused |
| dtr_bad_v4_kind | DTSCHEMA 4 / KIND BOGUS | refused |

Used by DTSCHEMA_ENGINE (ruling B-j), not by DTSCHEMA_READ. They name `DTEA.dbf`
and `DTEA.cnx`, which that spec creates in the default DBF and INDEXES slots:

| fixture | carries | expected |
|---|---|---|
| dte_absent | a CNX AREA line with no `engine=` (every file before B-j) | loads, area pinned SORTED |
| dte_badword | a CNX AREA line with `engine=QUICKSORT` | loads with a warning, area not pinned |

Every fixture names one table, `STUDENTS.dbf`, resolved against the DBF slot
(the spec sets `SETPATH DBF dbf/x64`). No DBFROOT, so no machine path is frozen.
