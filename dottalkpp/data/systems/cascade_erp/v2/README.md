# Cascade ERP V2: every module, stubs included

Owner, 2026-12-31: "lets stub in the modules like Production Material Managment Supply
Chain etc, avoid SAP terms vocab when possible but some things are what they are".

    .\house_app.run.ps1 cascade2                              Windows
    dottalkpp/data/apps/start_house_app.sh cascade2           Linux

It opens on **Modules**, a list of the modules and how far each one is. The menu
**Modules** goes to each (Ctrl+1 to Ctrl+9 for the first nine).

| Module | Works on V1's tables | Stubs |
| --- | --- | --- |
| Sales | customers, orders, shipments, invoices, payments, prices | quotes, returns |
| Purchasing | vendors, purchase orders, receiving, invoices, payments | purchase requests |
| Material management | items, warehouses, stock levels, movements | bins, lots, serial numbers, stock counts |
| Supply chain | | forecasts, supply plans, planned orders, stock transfers, carriers, loads |
| Production | bills of material, work centers, routings, work orders | shop schedule, engineering changes |
| Quality | tests, results | nonconformances, corrective actions |
| Maintenance | | equipment, maintenance plans, maintenance jobs |
| Human resources (HR) | departments, employees, payroll, time cards | positions, leave, training |
| Finance | accounts, journal | budgets, bank accounts, fixed assets |
| Projects | | projects, tasks |
| Customer service | | service cases, service contracts |
| Company setup | | companies, sites, currencies, exchange rates |

Reports has V1's nine reports; three of them are saved copies and say so.

**What a stub is.** An empty table with a key and its links to the other tables, and a
tab marked "(stub)". You can add, change and delete rows in it. Nothing else knows about
it: no form does a step with it, no rule checks it, and nothing is posted from it. Its
fields are a first proposal and will change when the module is built.

**V1 is not touched.** `dbf/` stays the sealed 34 tables. The first start builds this app's
own copy in `v2/data/` (git ignores it) from V1's schemas and CSV files. A change to the tables' definitions
makes a new copy and moves the old one aside, as for every house app. The app `cascade` is as it was.

**The books.** V2's copy takes the accounting periods too: point `SET PATH DBF` at
`systems/cascade_erp/v2/data/dbf` and run `GLSETUP()` (`scripts/cascade_erp_gl.dts`). No screen shows them yet.

**Names.** Plain words of the trade, whoever else uses them: HR, production, material management.
No two-letter module codes, and no table or field named after another vendor's.

**To change it:** edit `tools/cascade_erp/generate_modules.py`, which holds the whole map, then

    python tools/cascade_erp/generate_modules.py --engine <dottalkpp>
    python gui/uidef/cascade_modules_test.py <dottalkpp>

Everything here but this page is written by the first line.
