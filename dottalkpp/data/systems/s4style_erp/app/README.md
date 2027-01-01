# Pseudo-SAP ERP app

A desktop app over the S/4-style ERP tables (`../README.md`), built the way the
Cascade app is: owner "can you create a working prototype like students and
cascades using our work and pseudo-sap", 2026-12-24 PT. Prototype, review-needed.

**Not affiliated with or endorsed by SAP SE.** Every row is synthetic.

    cmake --build build --config Release --target sap_app dottalkpp
    .\house_app.run.ps1 sap                              from the clone root
    dottalkpp/data/apps/start_house_app.sh sap           the same on Linux
    .\house_app.run.ps1 sap -Web                         read-only in the browser

The first start builds the app's own copy of the 55 tables in `data/`
(gitignored). Your edits stay there; `-Reset` moves that copy aside and makes a
new one.

## Screens

| Page | Tabs, each with its linked rows below |
| --- | --- |
| Sales (SD) | customers, sales orders, deliveries, billing, document flow, prices |
| Purchasing (MM) | vendors, requisitions, purchase orders, supplier invoices, info records |
| Materials (MM) | materials with their texts, plants and stock; goods movements |
| Production (PP) | production orders, bills of material, routings, work centers |
| Finance (FI/CO) | journal entries with their ACDOCA lines, G/L accounts, cost centers |
| Organization | company codes with their plants and sales organizations, plants with their storage locations, business partners |
| Reports | order to cash, open orders, three-way match, stock value, production status, open receivables, open payables, trial balance |

The reports are SQL over the app's own tables, run when you open them. They are
not stored numbers.

## Rules

- Every table has a hidden number as its primary key (`<TABLE>_NO`). The engine
  makes it when a row is saved.
- The SAP key (`VBELN`, `KUNNR`, `MATNR` and so on, more than one field where SAP
  has that) is a unique key. A repeat is refused, and a saved one is locked.
- A linked ID made of one field must exist, or the row is refused. Links made of
  more than one field are not checked.
- Master data, orders, bills of material and routings can be edited. Deliveries,
  billing, the document flow, goods movements, supplier invoices and the journal
  are read only on these screens, because a posted document is not changed.

## Limits

- It does not post. A new sales order makes no delivery, invoice or journal
  entry, and its header value is what you type, not the sum of its items.
- A list shows its first 200 rows, and a linked list its first 50. A new row past
  that is saved but not in the list: use File, Open table to reach the rest.
- File, Open table can edit any table, the posted ones included. The read-only
  rule is the screens', not the engine's.
- The first start builds the tables and takes 1 to 3 minutes on Windows; later starts
  took 8 to 10 seconds (Grimwood, 2026-12-25), mostly making every screen's controls.
- The `V_*` tables are empty on purpose. They hold the reports' captions.

## Where it comes from

| Part | Made by |
| --- | --- |
| `tables/`, `display/`, `feed/` | `../scripts/s4style_app.py` (scale factor 0.01, the committed seed); `--check` says if they are stale. Do not edit them by hand |
| The reports | `../scripts/s4style_reports.py` |
| The screens | `gui/uidef/author_sap.py`, layout shared with Cascade in `gui/uidef/erp_pages.py` |
| The same screens as rows, for the web page | `screens/SAP_App_Screens`, made from the same document; `screens/sap_app_screens.dts` says how. `uidef_screen_test_sap` says when the two differ |
| The menu | `menu/SAP_App_Menu`, built by `menu/sap_app_menu.dts` |
| The words in six more languages | `words/SAP_App_Words`, built by `words/sap_app_words.dts`; machine translations. SAP's field and table names stay as they are |
| The app itself, one row | `dottalkpp/data/apps/HOUSE_Apps`, row `sap` |

Test: `python gui/uidef/s4style_app_test.py`; with a `dottalkpp` program and a new
data copy it also runs every report in the engine and compares it with SQLite.
