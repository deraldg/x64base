# ddlkey_fixture -- DDL_PRIMARY_KEY regression fixture

For the DDL_PRIMARY_KEY regression spec (2026-12-17, owner card "Primary keys,
declared in DDL"). Only this README, the schema files, `DKEY.csv` and
`dbf/.gitkeep` are tracked. The spec builds `dbf/DKEY.dbf` and erases it at
both ends.

- `DKEY.schema.json` declares `"primary_key": ["ID"]`; the table is seeded from
  `DKEY.csv` (keys 5, 7, 9), so the next APPEND mints 10.
- `DKEYC.schema.json` names the same field twice in its key (refused). Until 2026-12-23 PT it held a two-field key, refused because x64 stored one key field; since DQ-0149 K1 a two-field key is accepted, and the KEYS spec (T8/T9) grades it.
- `DKEYN.schema.json` keys a nullable field (refused).
- `DKEYX.schema.json` keys a field the schema does not declare (refused).

Why: server clients name rows by primary key, never by record number
(`docs/contracts/X64BASE_XWP_V1.md` section 7.7a).
