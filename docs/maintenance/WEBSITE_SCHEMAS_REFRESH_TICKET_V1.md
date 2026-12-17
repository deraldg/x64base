# Website /schemas refresh + drill-down cards -- ticket brief (DQ-0040)

Status: ticket only, nothing built. Raised 2026-12-16 PT by member.derald:
"update the schemas section of the website to reflect all of our current work,
also make the cards drill down". No deadline. Site changes need the owner's
review in dev (npm run dev) before any publish.

## Prior art (measured 2026-12-16 PT, read only)

- Page: x64base-site `app/schemas/page.tsx` (413 lines, branch
  claude/project-thread-s6mew5). Sections: Cascade ERP (34 tables, 58 FK
  edges, 9 views, two Mermaid SVGs), "other database schemas" family cards,
  "Test and benchmark schemas" cards, "A table of databases".
- Family cards (`schemaFamilies`) are a TYPED array: names, counts and
  carriers are hand-written, with no authority and no freshness contract.
- Test/benchmark cards come from `public/artifacts/test-schemas-v1.json`
  (scripts/derive-test-schemas-authority.mjs <- ccode
  `labtalk/registries/test_schemas.yaml` + `test_schemas_v1.json`, counts by
  `tools/fullstack_docs/measure_test_schemas.py`). Last measured at engine
  bddcebed3 (2026-12-13); 10 rows.
- No card links anywhere: every card is a plain `<article>`.
- Drill-down precedent: x64base.com/eco/ (ecoschema_map.py generator, single
  source, input SHA stamp, check:freshness contract `eco-page-inputs`).
- Section matrix: ccode `tools/fullstack_docs/website_section_matrix_v1.csv`
  row `schemas` (dynamic/manual); per-section rows to add with the work.
- Related pages: docs/labtalk/ai-portal-schemas, docs/engine/pinocchio-benchmarks
  (business schemas against SQLite), docs/labtalk/overview (two colleges).
- Sibling item: DQ-0039 (Development Environment section).
- Engine facilities to dogfood for the detail pages: DDL schema_json_v1 files
  (50 under dottalkpp/data/systems/), DESCRIBE, STRUCT/TABLEMETA, the
  register labtalk/registries/dogfood_tables.csv, pydottalk for reading x64
  tables from Python.

## "Current work" not on the page (source: the 2026-12-16 inventory
DATABASES_AND_SCHEMAS_BY_CATEGORY, grouped testing / sample / development / system)

- System catalogs missing entirely: conch lease (SYSCON*), dev + PR queue
  (SYSQRUN/SYSQITEM/SYSQDONE), worktrees (SYSWT*), scheduled passes
  (SYSPASS*), contracts audit (SYSCONTRACT*), accomplishments ledger
  (SYSACCOMP/SYSACCANCH), build matrix (SYSBUILDOPT/SYSBUILDMX), benchmark
  ledger (SYSRECIPE/SYSBENCHRUN/SYSBENCHITEM), local AI (SYSMODEL,
  SYSRAGCHUNK, SYSCHATLNK), per-database display hints (SYSDISPDOM/SYSDISPFLD)
  and field rules (SYSRULE/SYSRULEBIND), workspace catalog (WORKSPACES,
  GROUPS, GROUPMEM).
- Typed counts to re-measure, not trust: Identity/RBAC says 9 tables (the
  inventory lists 10); Cascade says 34 tables while dbf/cascade_dbf holds 43
  tables + 6 views (measure which is the logical schema and say why).
- Test/benchmark rows to add or refresh: TPC-H scales incl. sf1, DESCRIBE /
  field-rules / table-name-length fixtures, LabTalk house schema, DDL test
  schemas, memo format zoo and format ladder; re-measure at a current engine
  commit.
- Engines/flavors per schema are not shown: x64/x32/VFP/dBASE, CDX/CNX/LMDB,
  ODBC DSNs, oracles/twins (SQLite, DuckDB, MS Access, SQL Server linked server).

## Ask

1. Every card on /schemas comes from a register + measurement + derive script
   (no typed counts), with a freshness contract like eco-page-inputs.
2. Every card drills down to a detail page (e.g. /schemas/<id>/): tables and
   fields (from DDL schema JSON / DESCRIBE), indexes, relations, views,
   engines/flavors, where it lives, licence + credit lines (Chinook MIT etc.),
   and links to the pages that use it (benchmarks, manuals, lessons).
3. Section-matrix rows for the new pages; credits for every borrowed dataset.

## Owner rulings (2026-12-16 PT, member.derald)

1. Register: "fix". Fix the known gaps in labtalk/registries/dogfood_tables.csv
   first (item DQ-0041: SYSRULE/SYSRULEBIND, the DDICT DD* and DATA_DICTIONARY_*
   sets, sys WORKSPACES/GROUPS/GROUPMEM; SYSPRQ* and the duplicate SYSACCOMP row
   were already closed by AIF-208 Q1/Q4); DQ-0040 depends on it. The register
   gained a DATA_DIR column (where each table lives), which the cards can use.
2. Public scope: "all catalogs but security". Every catalog gets a card and a
   detail page except the security catalogs (Identity/RBAC, metadata/identity).

Pickup note: likely split into PR-sized items: register + measure, derive +
cards, detail pages, matrix rows. Both items stay tickets until the owner says go.
