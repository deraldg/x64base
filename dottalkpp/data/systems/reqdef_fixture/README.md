# reqdef_fixture -- REQUIRED_DEFAULT regression fixture (AIF-184 phase RD0)

For `dottalkpp/data/scripts/required_default_regression.dts` (2026-12-23 PT,
owner card "Approve both, start tests"; plan
`docs/maintenance/X64_REQUIRED_DEFAULT_SCOPING_V1.md`). Only this README, the
schema file, the CSVs and the two `.gitkeep` files are tracked. The spec builds
RQT, RQD, RQB, RQI and the RQS tables under `dbf/`, and the rule catalog under
`schemas/`, and erases them at both ends.

- `RQTOK.csv`: complete rows. `RQTNODEF.csv`: no QTY or TERMS column.
- `RQINOCODE.csv`: no CODE column. CODE is the last field of RQI, because
  IMPORTSQL mapped CSV columns by position when it was written.
- `RQTLATE.csv`: good rows, then one without a CODE. The whole file must be refused.
- `RQS.schema.json`: a `required` field and a field with a `default`. Neither is
  read by DDL CREATE today. `RQSBLANK.csv` leaves the required one blank;
  `RQSNODEF.csv` leaves the other out.
