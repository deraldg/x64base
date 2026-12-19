# Metadata viewer for dottalkpp (scoping V1)

```yaml
title: Metadata viewer for dottalkpp
status: RULINGS APPROVED 2026-12-17 8:36 PM PT ("all as recommended", V-a..V-m); M1 go 8:40 PM PT
date: 2026-12-17 (PT)
requested_by: member.derald
author: member.ai.claude
lane: AIF-201 (project.x64base.gui, lane self_describing_objects)
items: DQ-0091..DQ-0097
evidence_classes: [SOURCE, MEASURED, PRIOR-ART]
```

Filed copy of the Claude Doc https://claude.ai/artifact/5yWmCApZfNFKs7RkBN1xDS
(the doc stays the review surface; this copy is the tree's record).

Most of the metadata is already harvested: one measured catalog covers 34 schema families, 361 tables and 2,778 fields, and DESCRIBE reports facts and display hints per table. The viewer should be one new view over that harvest, fed by the engine itself, not a new harvester. Measured read-only on Grimwood, development at 34952878a (2026-12-17 PT). Derald approved all rulings V-a to V-m as recommended on 2026-12-17 at 8:36 PM PT.

## What is already harvested

The main harvest is labtalk/registries/schema\_catalog\_v1.json (DQ-0040, written 2026-12-17 from Grimwood's data). It already feeds the 34 public /schemas/\<family> pages (site release 159). Everything below was counted from the files, not typed.

| Source | Where | What it holds (measured) | Who reads it today |
| --- | --- | --- | --- |
| Schema catalog | labtalk/registries/schema\_catalog\_v1.json, built by tools/fullstack\_docs/measure\_test\_schemas.py | 34 families (19 schema, 15 system catalog), 361 tables, 2,778 fields as name/type/width/decimals, rows, indexes, relations, purpose, licence, credit, engines | website /schemas pages, section matrix, ecology diagram |
| Family register | labtalk/registries/test\_schemas.yaml + dogfood\_tables.csv | what each family is for, category, licence, credit, data path; 64+21 system tables | the catalog builder, PASS.SCHEMA.CHECK |
| DDL schema JSON | dottalkpp/data/systems/\*/ and data/schemas | 186 files under systems (Cascade 86, Chinook 33, TPC-E 33, house 24, fixtures 10) + 30 in data/schemas: fields, indexes, relations, primary\_key, display, domains | DDL VALIDATE/CREATE, the catalog builder |
| DESCRIBE (describe\_v1) | src/cli/cmd\_describe.cpp | per open table: field facts (name, type, length, decimals, nullable, primary) + hints (width, align, caption, format, hidden, help) with provenance; FIT layout; AS JSON/TEXT/TABLE | LIST, Workbench grids, TUI browse, ODBC labels and REMARKS |
| Display catalogs | each database's schemas/SYSDISPFLD + SYSDISPDOM | 399 field rows + 7 domains, Cascade only | DESCRIBE, Workbench, ODBC |
| Data dictionary | dottalkpp/data/datadict/ | DDOBJECT 100, DDATTR 423, DDEDGE 89, DDSOURCE 7; second long-name set DATA\_DICTIONARY\_\* with 10 objects, 127 attributes | DDICT command |
| Command catalogs | dottalkpp/data/metadata/ | SYSCMD 212, SYSARGS 249, SYSSUBCMD 31, SYSFUNC 82, SYSENTVAR 12, SYSFLDDIC 16, SYSHELP 8, SYSMSG 0 rows | HELP, CMDHELP, contract audit |
| Source harvesters | metacollect (src/meta), @dottalk.usage banners, ecoschema\_map.py | SYSCMD candidates (218 public rows), usage contracts per command, source map for x64base.com/eco | HELP store, /eco page |
| Field reporters | FIELDS, STRUCT, DBAREA, FIELDMGR SHOW, TABLEMETA, DDICT FIELDS, DISPLAY, RECORDVIEW | FIELDS, STRUCT and DBAREA already read describe\_fields (U1) | the shell |
| House GUI | gui/uidef (ArcticTalk Workbench) | Saved catalogs, Database images, DESCRIBE captions in grids; renderers for wx, Tk, HTML and text; data seam uidef\_data.hpp with local and server providers | Workbench, cascade\_app |
| pydottalk | bindings/pydottalk | record API: open, fields, rec\_count, scan\_records, memo reads | Python tools that opt in |

Two facts matter most. The harvest is a website build step, not something the engine can answer. And the builder reads DBF headers with Python dbfread, not with DESCRIBE or pydottalk.

## Named gaps

Twelve gaps, each measured on 2026-12-17 PT. None is fixed by this doc.

| Gap | What is missing | Measured |
| --- | --- | --- |
| G1 Harvest is not live | The engine cannot answer "list this database's tables, fields, indexes and relations". The catalog is a dated JSON made for the website. | DESCRIBE refuses DATABASE/WORKSPACE kinds (D4 not built) |
| G2 Two readers | The builder parses DBF headers with Python dbfread, so its answer can differ from the engine's (x64 long names, NULL flags, vector types). | measure\_test\_schemas.py dbf\_detail() |
| G3 Indexes missing | No index detail for 29 of 34 families (only Cascade, Chinook, TPC-E, the house schema and the DDL test schemas have it): every DBF-only bundle (pseudo-SAP, TPC-H, TPC-DS, TPC-C, MCC x64/x32/VFP) and all 15 system catalogs. CDX/CNX tags and LMDB envs are not read. | idx = 0 in the catalog |
| G4 Relations missing | The same 29 families have no relations. Only families with DDL JSON or SQLite carry them. | rel = 0 |
| G5 Tables without fields | 16 tables show no fields: metadata\_legacy 7, coordination 3, local\_ai 2, per\_database 4 (templates with no file). | catalog nofields |
| G6 DESCRIBE is fields only | describe\_v1 has no index, relation or key-graph block, and needs the table open first. | no index or relation keys in cmd\_describe.cpp |
| G7 pydottalk cannot ask | No way to run DESCRIBE (or any command) from Python, so Python tools re-read headers themselves. | 40 bound methods, none runs a command |
| G8 Command catalog drift | SYSCMD has 212 rows for 253 registered names; SYSMSG has 0 rows; SYSHELP 8. | row counts vs registry().add |
| G9 Two data dictionaries | DD\* (100 objects) and DATA\_DICTIONARY\_\* (10 objects) live side by side, and neither covers the 361 harvested tables. | row counts |
| G10 Captions only for Cascade | SYSDISPFLD exists only under systems/cascade\_erp. Other families show raw names. | one SYSDISPFLD on disk |
| G11 No diff | Nothing compares two snapshots, two flavors (MCC x64 vs x32 vs VFP), or an authority vs its mirror (Cascade SQLite vs x64: Since\_Date C(10), Tax\_Exempt N(20,0)). | no tool found |
| G12 Security catalogs | Identity/RBAC is excluded from the public catalog by ruling (2026-12-16). A local viewer has no rule yet. | excluded\_groups: identity |

## Outside prior art

The open-source catalogs split harvesting (ingestion) from viewing, and that is the lesson to borrow. None of them is worth adopting whole: each needs its own server stack and its own metadata model.

| Tool | Licence | What it is | Lesson for us |
| --- | --- | --- | --- |
| [DataHub](https://atlan.com/openmetadata-vs-datahub) (LinkedIn) | Apache 2.0 | metadata graph, push/pull ingestion connectors, lineage, search | harvest and view are separate services; every entity has a stable URN |
| [OpenMetadata](https://atlan.com/openmetadata-vs-amundsen/) | Apache 2.0 | one metadata model written as JSON Schema entities, ingestion framework, UI | define the metadata contract as a schema first, the same way DDL schema\_json\_v1 works |
| [Amundsen](https://atlan.com/amundsen-vs-datahub) (Lyft) | Apache 2.0 | search-first discovery over a graph store | finding a table by name or field beats browsing a tree |
| [SchemaSpy](https://www.github.com/schemaspy/schemaspy) | LGPL 3 | static HTML per database: tables, columns, keys, ER diagrams, anomalies | per-database pages plus "anomalies" (no PK, orphan FK) is a cheap, teachable report |
| [tbls](https://github.com/k1LoW/tbls) | MIT | CLI that writes schema docs and ER diagrams as Markdown, lints, and diffs the docs against the live database in CI | closest to our --check: docs as files, drift fails the build |
| DBeaver ERD | Apache 2.0 (Community) | ER diagram drawn live from a JDBC/ODBC catalog | already works against our ODBC driver, so it doubles as an outside check of what we report |

The comparison pages ([decube 2026](https://www.decube.io/post/open-source-data-catalog-comparison), [Atlan](https://atlan.com/open-source-data-catalog-tools)) agree that these platforms need Elasticsearch, a graph or SQL store, and Python or Java services. That is too much for a student to reproduce, which fails the house rule on free, reproducible tools. Borrow the ideas and credit them.

## Options and recommendation

Recommended: option B. The engine becomes the one harvester (DESCRIBE grows to databases, indexes and relations), and the viewer is a generated page in the ArcticTalk Workbench. The website keeps its dated /schemas snapshot, built from the same engine answer.

| Option | What it is | Gain | Cost |
| --- | --- | --- | --- |
| A Grow the website | add indexes, relations and search to /schemas only | cheapest, already public | a snapshot, not live; nothing for the shell or GUI; keeps the Python reader (G2) |
| **B Engine harvest + Workbench page** | DESCRIBE DATABASE / INDEXES / RELATIONS as JSON; a "Metadata" page in the house GUI generated by UIDEF; website and pydottalk read the same JSON | one answer for shell, GUI, ODBC, web and AI clients; live; dogfoods DESCRIBE, DDL JSON, UIDEF, the data seam | engine work in src/cli (not src/xbase); a new UIDEF page |
| C New standalone tool | a separate Python/Tk or web viewer | fast to start | a third copy of the same facts, the N x M problem DESCRIBE was built to end |
| D Adopt OpenMetadata or DataHub | push our catalog into an outside platform | mature search and lineage | heavy stack, own model, not reproducible by students; at most a later export |

What the viewer shows (metadata only, never master-data rows, per Derald 2026-12-17):

1. Families by category (testing, sample, development, system), as in the inventory.
2. Per table: fields with facts and hints and their provenance, indexes (CDX/CNX/INX tags, LMDB envs), relations, primary key, rules (SYSRULE), row count.
3. House catalogs: commands, sub-commands, arguments, functions, messages, help topics.
4. Search by table or field name across all families.
5. Diff: snapshot vs snapshot, flavor vs flavor, authority vs mirror.
6. Anomalies in the SchemaSpy sense: no primary key, relation to a missing table, field type lost on import.

## Phases

Each phase is one or a few small PRs, and none starts without Derald's go. Phases M1 and M2 come first because every viewer depends on them.

1. **M1 Engine answers (closes G1, G3, G4, G6).** DESCRIBE grows to `DESCRIBE DATABASE <dir> AS JSON` (every table, field, index tag, LMDB env, relation, key, rule) and adds index and relation blocks to describe\_v1. Command layer only, no src/xbase change. Spec with goldens on Cascade, MCC x64 and one TPC bundle.
2. **M2 The existing harvester, fed by the engine (closes G2, G7).** Restated 2026-12-17 PT after the owner's "you know we have a harvester right?": no new harvester and no pydottalk change. M2a (DQ-0092): measure\_test\_schemas.py `--engine` takes per-table detail from `DESCRIBE DATABASE <dir> AS JSON` run as a dottalkpp script; the house reader tools/fullstack\_docs/dbfread.py stays as the cross-check (owner: "keep it", "register it"). M2b (DQ-0103): the same run writes the x64 long-name DATA\_DICTIONARY\_\* graph (owner: "x64 long-name") with DDL CREATE ... SEED CSV. M2c (DQ-0104): DDICT reads it. Built 2026-12-18 PT as `DDICT FROM <folder> <subcommand>` (any existing subcommand; a relative folder is under the DATA root, e.g. `DDICT FROM datadict/harvest/2026-12-18 OBJECTS`). Read-only: the catalog folder is swapped for that one command only (ScopedCatalogDir), and index lookups stay inside the folder. Spec REGRESSION RUN DDICT\_FROM (fixture systems/ddict\_from\_fixture). The snapshot now uses the live object types CATALOG\_TABLE / CATALOG\_FIELD / CATALOG\_TAG so FIELDS and TAGS find them. --check must show the same 361 tables and 2,778 fields, or explain each difference.
3. **M3 Workbench Metadata page.** Generated by UIDEF from the harvest: family tree, table detail tabs (fields, indexes, relations, display, rules, provenance), house catalogs tab, search box. Read-only. M3a built 2026-12-18 PT: Workbench page "Metadata" (gui/uidef/workbench_metadata.cpp, reads through dottalk::datadict::read_catalog_view like DDICT FROM): snapshot chooser, search, families, tables, Fields / Indexes / Relations / Provenance. Left for M3b: Display and Rules tabs (from DESCRIBE; the snapshot does not carry them) and the house catalogs tab (identity catalogs owner-only, V-g). M3b part 1 built 2026-12-19 PT (owner "go" 12:28 AM PT): DESCRIBE DATABASE adds each bound rule's definition; the harvester keeps stored display properties and rule bindings (Cascade through its x64 mirror, `display_dir`); the snapshot carries them as CATALOG_FIELD attributes (display_*, rule, rule_unique, rule_overrides, rule_definition; long values in the DETAIL memo); the page shows Display and Rules tabs from the snapshot. M3b part 2 built 2026-12-19 PT: the house catalogs view is a Show choice on the page (Schemas and house catalogs / Schemas / House catalogs, by the family kind the harvest stores), not a separate tab; a house catalog table's Provenance carries its dogfood register line (lane, seed, schema_doc, about: new CATALOG_TABLE attributes) and the family's register groups. Identity catalogs stay unharvested (V-g); the page names them in one row. Left for later: an owner-only identity view needs a Workbench sign-in (separate ticket).
4. **M4 Diff and anomalies (closes G11).** Snapshot vs snapshot, MCC x64 vs x32 vs VFP, Cascade SQLite vs x64 mirror; no-PK and lost-type reports. M4a built 2026-12-19 PT (owner "go" 1:26 AM PT): the snapshot model moved from gui/uidef to src/datadict/ddict_schema_model.cpp so DDICT and the Workbench share it; `DDICT DIFF <a> <b> [FAMILY <id>] [AS JSON]`, `DDICT [FROM <f>] DIFF FAMILY <a> <b>`, `DDICT [FROM <f>] ANOMALIES [FAMILY <id>] [AS JSON]`; spec DDICT_DIFF (fixture systems/ddict_diff_fixture). The snapshot now keeps each declared relation with its columns (table attribute relations_on, dangling ones included) and the harvester keeps SQLite primary keys. Anomaly rules: NO_FIELDS, ONE_FIELD, NO_INDEX (SchemaSpy), NO_PRIMARY_KEY, FLAVOR_MISMATCH, DUPLICATE_RELATION and RELATION_FIELD_NO_INDEX (tbls lint), RELATION_TO_MISSING_TABLE, RELATION_FIELD_MISSING; review items, never failures. First cloud findings: no x64 table in any family declares a primary key; the MCC VFP family reads as flavor x64 with CNX tags (the flavor-slot fallback); three fixture.ddl_test_schemas relations point outside the family. Left: M4b Workbench tabs, M4c Cascade/Chinook originals against their x64 copies. M4b built 2026-12-19 PT (PR 525): Workbench Compare with, Changes and Anomalies tabs. M4c built 2026-12-19 PT (owner "m4c go"; owner card: on the website a copy is a section of its original's /schemas page): test_schemas.yaml rows schema.cascade_erp.x64 and schema.chinook.x64 with `copy_of`; `DDICT [FROM <f>] DIFF COPY <family> [AS JSON]` and the Workbench "Compare copy with its original" compare a copy with its original by type class (SQLite affinity rules, sqlite.org/datatype3.html 3.1; DATE/TIME = date, BOOL = logical), indexes by key field, and report what the copy did not carry (primary key, relation, index, UNIQUE unless a rule binding carries it). The snapshot resolves a relation's logical names (Purchase_Orders) to a prefixed copy (CASCADE_Purchase_Orders) by the shortest "_" suffix; the SQLite harvest reads table_xinfo so generated columns (Cascade Line_Total) are listed. First cloud findings: Cascade copy carries every field, primary key and relation but none of the 17 SQLite UNIQUE constraints; Chinook copy carries no primary keys and no relations (its .ddl.json sidecars hold relations [] though the authored schemas declare them, and the schemas declare no primary key). Outside prior art: sqldiff --schema (SQLite only), Liquibase diff, migra (one engine each). Owner 2026-12-19 PT: the tags x64 adds on a table's key fields (primary key, relation columns, on either side) are one note per table (DIFF COPY "notes", Workbench note rows), not changes; Cascade 86 added tags -> 34 notes, Chinook 10 -> 10. A unique or primary key over several fields (6 Cascade composites, Chinook PlaylistTrack) has no x64 facility: the owner is still deciding, no ticket yet.
5. **M5 Over the server.** The Metadata page reads through the data seam's server provider (XWP META DESCRIBE, already planned for x64base\_sqld). Then Derald's two-client test: open two GUI apps over one server on the same data and watch locks, refresh and stale reads. Owner "go" 2026-12-19 PT, in three steps: M5a the server answers indexes and relations (XWP 1.4: META kind 4 in the JDBC getIndexInfo shape, new kind 7 in the getImportedKeys shape, X64_* columns after the JDBC ones; server contract 9i), M5b the Workbench Metadata page gets a server source built from META kinds 1, 2, 3, 4, 6 and 7, M5c the two-client test with a findings doc. M5a built 2026-12-19 PT: both kinds answer from the readers DESCRIBE DATABASE uses, which moved into `cli::tableidx::table_index` and the new `cli::ddlrel` (DDL sidecar relations), so DESCRIBE DATABASE over a folder and the server over the same folder cannot disagree. No engine-core change. M5b built 2026-12-19 PT: the Workbench Metadata page lists the UIDEF_SERVER database as a source and builds the same model over XWP META (gui/uidef/workbench_metadata_server.cpp); Compare with a snapshot pairs it with the harvested family that shares most table names. Cloud proof over a scratch server on the Cascade x64 copy: 43 tables, 399 fields, 103 tags and 58 relations equal to DESCRIBE DATABASE (uidef_metadata_server_test), and 0 changes against the 2026-12-19 harvest of schema.cascade_erp.x64. Rules are not served over XWP. M5c built 2026-12-19 PT: `uidef_two_client_test` runs two copies of the Cascade app's server data layer plus the Metadata reader over one writable scratch server; findings in `METADATA_VIEWER_M5C_TWO_CLIENTS_V1.md` (table-level lock per open transaction as ruled in OW3; no dirty reads, no lost update; one app fix: a rolled-back server transaction no longer leaves the app counting staged edits).
6. **Side tickets, not in this lane:** G8 command catalog drift (SYSCMD 212 vs 253, SYSMSG 0), G9 the two data dictionaries, G10 captions for more families. The viewer shows these gaps instead of hiding them.

## DQ-0069 (self-describing TupTalk GUI)

The viewer does not replace DQ-0069; the two share machinery. DQ-0069 builds a Workbench panel for the TupTalk tuple buffer from TUPTALK's own usage contract, so it is about a tool's verbs, not about tables. The overlap is the idea (a GUI generated from what the engine says about itself) and the plumbing (UIDEF generation, the @dottalk.usage banners). Recommend: keep DQ-0069 as its own ticket, build it after M3 on the same generated-page code, and let the viewer's house-catalogs tab show TUPTALK's usage contract like any other command's.

## Rulings for Derald

| Ruling | Question | Choices | Recommended |
| --- | --- | --- | --- |
| V-a | Scope | metadata only / metadata + rows | **metadata only** (your words: "I am talking about metadata") |
| V-b | One harvest contract that every viewer reads | yes / no | **yes**: the engine's DESCRIBE JSON |
| V-c | Who harvests | the engine (DESCRIBE, through pydottalk) / keep Python dbfread | **the engine**; dbfread stays only as a cross-check |
| V-d | Where the GUI lives | Workbench page generated by UIDEF / new standalone app | **Workbench page** (house GUI ruling 2026-12-15) |
| V-e | Website /schemas | keep as a dated snapshot of the same JSON / drop | **keep**, built from the engine answer |
| V-f | Live vs snapshot | GUI live, website dated / both snapshot | **GUI live, website dated** |
| V-g | Identity and security catalogs | hidden everywhere / shown locally to owner and MAINTAINER only | **shown locally to owner and MAINTAINER only**; still never public |
| V-h | DQ-0069 | keep separate, share machinery / fold in | **keep separate**, build after M3 |
| V-i | Diff and anomalies in the first round | yes (M4) / later | **yes, as M4** |
| V-j | Outside catalog tools | borrow ideas and credit / adopt one | **borrow and credit**; an OpenMetadata export can come later |
| V-k | Command catalog drift (SYSCMD, SYSMSG) | separate ticket / inside this lane | **separate ticket**; the viewer reports the drift |
| V-l | Two GUI clients over one server | test at M5 / skip | **test at M5**, as you asked |
| V-m | Name | no new verb, DESCRIBE grows; GUI page "Metadata" / a new CATALOG command | **DESCRIBE grows**, page named "Metadata" |

## Sources and credits

- In-tree, measured 2026-12-17 PT at development 34952878a: labtalk/registries/schema\_catalog\_v1.json, test\_schemas.yaml, dogfood\_tables.csv, tools/fullstack\_docs/measure\_test\_schemas.py, src/cli/cmd\_describe.cpp, bindings/pydottalk/src/module.cpp, gui/uidef, coordination/DEV\_QUEUE.csv (DQ-0012, DQ-0040, DQ-0069), docs/maintenance/HANDOFF\_METACOLLECT\_METADATA\_COLLECTOR\_2026-07-26.md, AIF120\_WORKBENCH\_CATALOG\_FLOW\_V1.md.
- Project files: DATABASES\_AND\_SCHEMAS\_BY\_CATEGORY\_2026-12-16.md, SELF\_DESCRIBING\_OBJECTS\_DESCRIBE\_SCOPING\_V1.md.
- Outside: [DataHub vs OpenMetadata](https://atlan.com/openmetadata-vs-datahub), [OpenMetadata vs Amundsen](https://atlan.com/openmetadata-vs-amundsen/), [Amundsen vs DataHub](https://atlan.com/amundsen-vs-datahub), [open-source catalog comparison 2026](https://www.decube.io/post/open-source-data-catalog-comparison), [SchemaSpy](https://www.github.com/schemaspy/schemaspy), [tbls by k1LoW](https://github.com/k1LoW/tbls). Licences listed from memory of each project's repository; to be checked before any credit line goes into the manual.
- Credits owed if adopted: SchemaSpy (anomalies report idea), tbls (docs-as-files with drift check), OpenMetadata (schema-first entity model), Amundsen (search-first discovery), DBeaver (ERD as outside check).
