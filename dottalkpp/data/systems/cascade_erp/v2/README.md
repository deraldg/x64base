# Cascade ERP V2: every module, stubs included

Owner, 2026-12-31: "lets stub in the modules like Production Material Managment Supply
Chain etc, avoid SAP terms vocab when possible but some things are what they are".

    .\house_app.run.ps1 cascade2                              Windows
    dottalkpp/data/apps/start_house_app.sh cascade2           Linux

It opens on **Modules**, a list of the modules and how far each one is. The menu
**Modules** goes to each (Ctrl+1 to Ctrl+9 for the first nine).

| Module | Works on | Stubs |
| --- | --- | --- |
| Sales | customers, orders, shipments, invoices, payments, prices | quotes, returns |
| Purchasing | vendors, purchase orders, receiving, invoices, payments | purchase requests |
| Material management | items, warehouses, stock levels, movements | bins, lots, serial numbers, stock counts |
| Supply chain | forecasts, supply plans, planned orders, stock transfers, carriers, loads, and the orders and stock of the others | |
| Production | bills of material, work centers, routings, work orders | shop schedule, engineering changes |
| Quality | tests, results | nonconformances, corrective actions |
| Maintenance | | equipment, maintenance plans, maintenance jobs |
| Human resources (HR) | departments, employees, payroll, time cards | positions, leave, training |
| Finance | accounts, journal | budgets, bank accounts, fixed assets |
| Payroll | payroll runs (one row for each person and period) | pay periods, pay slip lines, pay rates, deductions, pay rules, payroll taxes |
| Projects | | projects, tasks |
| Customer service | | service cases, service contracts |
| Company setup | | companies, sites, currencies, exchange rates |

Reports has V1's nine reports, three of them saved copies that say so, and **Supply outlook**: for each item what
is on hand, coming, asked for and planned.

## Supply chain

The first module that is more than lists (owner "continue", 2026-12-31). Its four steps are buttons on its tabs and
rows of the **Supply chain** menu. Each can be tried first with "Try it, save nothing".

1. **Make a supply plan** reads the stock, the open sales, purchase and work orders, the bills of material and a forecast,
   and lists what to make and buy, when to start, and what will be late. A new plan replaces the one before it.
2. **Order it** turns one planned order into a purchase order, or a work order with its materials and operations.
3. **Send goods** takes goods off one warehouse's stock, with a load when a carrier is named.
4. **They have arrived** puts them on the other warehouse's stock.

The rules are in `scripts/cascade_supply.py`, and its first lines list them all. What it does not do: count a work
center's hours, push an order back when one of its parts is late, put several items on one purchase order, take in part of a
transfer, or write in the books. It does not use V1's `Qty_Committed` and `Qty_OnOrder`, which do not agree with V1's own orders.

The forecast "Spring 2026", the carriers' rows and the four loads are made up for this app. Change the forecast's lines, make
the plan again, and see what moves.

    python gui/uidef/cascade_supply_test.py <dottalkpp>     its rules, and every form on a copy (about 5 seconds)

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

Everything here but this page and `work/work.py` is written by the first line. A stub that something uses
goes in its `BUILT`, and its input forms in `FORMS`.
