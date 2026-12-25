# S/4-style ERP test schema (x64base system bundle)

Status: review-needed. Started 2026-12-09 by member.ai.claude (thread "Build an SAP-style ERP test schema").
Purpose: a free, reproducible ERP schema with master data and a full business year of transactions, at
chosen scale factors, to test and benchmark x64base (IMPORTSQL, CDX/LMDB, SQLSEL, ODBC, the ERP command)
against SQLite as the oracle. Recommendation and licensing review:
`/mnt/project-files/sap-erp-schema/SAP_STYLE_ERP_TEST_SCHEMA_RECOMMENDATION_V1.md` (project files).

**Not affiliated with or endorsed by SAP SE.** SAP and S/4HANA are trademarks of SAP SE. Table and field
names follow the S/4HANA objects taught in MIS 3250 (MARA, KNA1, VBAK, EKKO, MATDOC, ACDOCA ...) so a
student can map them to the course. Columns are a subset chosen for this project; nothing is copied from
SAP's data dictionary, and every row is synthetic. Company, customer and vendor names are made up.

## Tables (55)

| Area | Master data | Transactions |
|---|---|---|
| Org units | T001 company code, T001W plant, T001L storage location, TVKO sales org | |
| Business partner | BUT000 (same number as customer/vendor), KNA1, KNB1, KNVV, LFA1, LFB1, LFM1 vendor purchasing-organization data | |
| Material | MARA, MAKT, MARC, MARD (stock at end of run), MBEW | MATDOC (S/4 material document) |
| Finance / CO | SKA1, SKAT, SKB1 G/L accounts (company-code data), CSKS | BKPF, ACDOCA (universal journal) |
| Production | CRHD, STKO, STPO, PLKO, PLPO, MAST material to BOM link, MAPL material to routing link | AUFK, AFKO, AFPO, AFVC production order operations, AFRU order confirmations, RESB reservations (production order components) |
| Purchasing | EINA, EINE | EBAN, EKKO, EKPO, EKET PO schedule lines, EKBE PO history (goods receipts and invoices), RBKP, RSEG |
| Sales | KONH pricing condition headers, KONP pricing condition items | VBAK, VBAP, VBEP sales order schedule lines, LIKP, LIPS, VBRK, VBRP, VBFA |

Simplifications, on purpose: one company code (1000, USD) with two plants; standard price for every
material; 8% tax; link tables folded in (T001K into T001W, BUT100 into
BUT000.BPROLE, CRTX into CRHD); list price kept in MBEW.VERPR instead of condition tables. The definitions
with a description of every field are in `scripts/s4style_schema.py` (the one source for DDL and schemas).

## What the year contains

A day-by-day simulation: sales orders -> deliveries with goods issue (601) -> billing -> customer payments
(clearing); requisitions -> purchase orders -> goods receipt (101) -> supplier invoices -> vendor payments;
production orders with component issue (261) and receipt (101); monthly cost-center expenses; initial
stock (561) and opening cash on Jan 1. Every movement and invoice posts a balanced journal entry.

Built-in truths (`scripts/s4style_checks.py`, 12 checks): every document balances; MARD = signed MATDOC
sum; no negative stock; inventory G/L = stock x standard price; billing/order headers = item sums;
delivery, billing and invoice items reference their predecessors; clearing documents exist.

## Scale factors

| SF | Customers | Vendors | Materials | Sales orders | Rows (all tables) | SQLite size |
|---|---|---|---|---|---|---|
| 0.01 | 20 | 10 | 50 | 500 | 36,083 | 6 MB |
| 1 | 2,000 | 500 | 5,000 | 50,000 | 3,678,394 (ACDOCA 1.4M) | 0.6 GB |

Same --sf and --seed give the same rows on any machine: compare `feeds_sha256` in
`<sf>/s4style_contract.json` (the SQLite file hash depends on the SQLite build, the feed digest does not).

## Run (Windows, from the clone root)

    pwsh -NoProfile -File dottalkpp\data\systems\s4style_erp\scripts\run_s4style.ps1 -SF 0.01

Steps: generate (Python, stdlib only) -> SQLite checks -> feeds/schemas/build script -> engine build
(`DDL CREATE DBF X64`, `IMPORTSQL FILE ... NULL AS \N`, CDX tags, `BUILDLMDB YES`) -> SQLSEL-vs-SQLite
oracle (`proofs/oracle_report.txt`). Generated folders (`sqlite/ feed/ schemas/ dbf/ indexes/ lmdb/`)
are not committed; the scripts, contract and proofs are.

Open: `DOTSCRIPT systems/s4style_erp/sf0_01/scripts/open.dts`. SQLite side: `ERP OPEN
systems/s4style_erp/sf0_01/sqlite/s4style_erp.sqlite`, then `ERP TABLES` / `ERP SELECT ...` (the ERP
domain shortcuts are still Cascade-specific).

## The app

`.\house_app.run.ps1 sap` opens a desktop app over its own copy of these tables:
screens by module, linked rows, editing and live reports. See `app/README.md`.

## License

The generator, scripts and generated data are part of x64base and carry the repository license
(GPL-3.0, root `LICENSE`).
