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
| Purchasing | purchase requests, vendors, purchase orders, receiving, invoices, payments | |
| Material management | items, warehouses, stock levels, movements, bins, lots, stock counts, reasons | serial numbers |
| Supply chain | forecasts, supply plans, planned orders, stock transfers, carriers, loads, and the orders and stock of the others | |
| Production | bills of material, work centers, routings, work orders | shop schedule, engineering changes |
| Quality | tests, results | nonconformances, corrective actions |
| Maintenance | | equipment, maintenance plans, maintenance jobs |
| Human resources (HR) | departments, employees, payroll, time cards | positions, leave, training |
| Finance | accounts, journal, entries, months, posting rules | budgets, bank accounts, fixed assets |
| Payroll | payroll runs (one row for each person and period) | pay periods, pay slip lines, pay rates, deductions, pay rules, payroll taxes |
| Projects | | projects, tasks |
| Customer service | | service cases, service contracts |
| Company setup | | companies, sites, currencies, exchange rates |

Reports has V1's nine reports, three of them saved copies that say so, and **Supply outlook**: for each item what
is on hand, coming, asked for and planned. **Orders and invoices** has one row for each purchase order: what it cost, what the
goods we accepted are worth, and what was invoiced and paid. **Customers' orders** does the same for sales: ordered, shipped, invoiced and paid.
**Where stock is** has each item in each warehouse: on hand, in bins and lots, not put away, on hold, and when it was counted.
**Bins and lots, in and out** has every movement with its lot, its bin, the paper it was for, and why. **Production runs** has one row for each work order: pieces ordered, good and scrapped, hours and what they cost at the work centers' rates, parts, and the value of what
was made. **Entries in the books** has every entry line by line, and **Books and papers**
puts what the books say of purchasing, sales, production and stock differences beside what their papers add up to: the difference must be 0.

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

## Purchasing

The second one (owner "next", 2026-12-31). Its five steps are buttons on its tabs and rows of the **Purchasing** menu:

1. **Ask for something to be bought**: anybody can, for up to three items.
2. **Approve a request and order it**: somebody else does. It becomes a purchase order for each vendor.
3. **Goods have come in**: against a line of any open order, those of a supply plan too. What is accepted goes on the shelf;
   what is rejected does not. Part of a line can come, and the rest later.
4. **Enter a vendor's invoice**: for an order, due by the vendor's terms, compared with the goods we accepted.
5. **Pay a vendor**: all or part. It refuses to pay for goods that did not come, unless "Pay it anyway" is ticked.

The rules are in `scripts/cascade_purchasing.py`. What it does not do: limit what a person may approve, send a rejected part
back or ask the vendor for a credit, take in something nobody ordered, pay several invoices with one check, send money, or settle a
difference between an invoice and the goods. V1's own rows do not all agree: of the order lines it says were received, 10 and 12 have no receiving row, so
"Orders and invoices" shows their goods as not accepted.

    python gui/uidef/cascade_purchasing_test.py <dottalkpp>     every form on a copy, refusals too (about 10 seconds)

## Sales

The third one (2027-01-01). Its four steps are buttons on its tabs and rows of the **Sales** menu:

1. **Take a customer's order**: up to three items, at the best price the price lists have for that customer and quantity. It refuses an
   order that goes over the credit limit, unless "Take it anyway" is ticked.
2. **Send a customer's goods**: all that is still to go, or a part of one line. Goods come from the shipping dock first and the main warehouse
   next, or from the warehouse you name, and never from the quality hold. What is not on a shelf stays on the order.
3. **Invoice a customer**: what was shipped and not invoiced yet, due by the customer's terms.
4. **A customer has paid**: all or part. An order that is shipped, invoiced and paid is closed.

The rules are in `scripts/cascade_sales.py`. What it does not do: work out sales tax, reserve stock for an order, take goods back, give a
credit, take one payment for several invoices, or print the invoice. Quotes and returns are still stubs. V1 invoiced orders 1, 3 and 5 before they were
shipped, so those have nothing to invoice when their goods leave.

    python gui/uidef/cascade_sales_test.py <dottalkpp>     every form on a copy, refusals too (about 10 seconds)

## Production

The fourth (2027-01-01). Its four steps are buttons on its tabs and rows of the **Production** menu. A production run is a work order:

1. **Start a production run** (owner "and production runs", 2027-01-01): what, how many and when, for a customer's order or for stock. It names
   the parts that are missing. **Order it** in Supply chain makes the same kind of run from a plan.
2. **Give a work order its parts**: all it still needs, from the warehouse its materials name. What is not there stays on its list.
3. **Work was done**: somebody's hours on one step, good pieces and scrap. It writes a time card that still has to be approved.
4. **Goods are finished**: what passed the last step goes on the shelf, and scrap is written off. The last piece completes the run.

The rules are in `scripts/cascade_production.py`. What it does not do: make one run of several items, use other parts than the bill of material says, give
back parts, stop a run half way, ask for a quality test before goods go on the shelf, or plan the hours of a work center. Hours are kept and shown, and not posted.

    python gui/uidef/cascade_production_test.py <dottalkpp>     every form on a copy, refusals too (about 15 seconds)

## Material management

The fifth (owner "yes", 2027-01-01). Its steps are buttons on its tabs and rows of the **Material management** menu:

1. **Start a stock count** of a warehouse: a line for each bin and lot. Goods can go on moving while it is open.
2. **Write down what was counted**, line by line, or something that is not on the list. A difference needs a reason.
3. **Finish a stock count**: somebody else than who counted a difference approves it. It changes the shelf and posts the differences.
4. **Adjust stock**: one item, more or less, with a reason and a name.
5. **Put goods away**: goods that came in get a bin, a lot, or both. A new lot number makes the lot, with the day it expires.
6. **Move goods to another bin**.
7. **Hold a lot, or release it**. Nothing leaves from a lot on hold.

What other ERPs make people type, this works out:

- **A count does not stop the warehouse.** Each line is compared with the books at the moment it is written down, and the difference is what is posted,
  not the counted number. So goods that are sold between the counting and the approval stay right.
- **Every module uses the lots.** When Sales ships, Production takes parts or Supply chain sends goods, they come out of the lot that expires first, then of what has been there longest, and never
  from one that is on hold or has expired. Nobody chooses a lot.
- **A bad lot is followed by itself.** What a production run makes is a lot with the run's number. So holding a lot of motors also says which runs used it, which
  lots came out of them, and which customers have those.

V1 names one bin for each row of its stock, and V2 starts with all goods in them. `Stock_Places` says what is in which bin and lot, and `Stock_Trail` keeps every movement.
`Stock_Levels` is still how many we have; what it has more than the places is "not put away".

The rules are in `scripts/cascade_materials.py`, and what every module shares is in `scripts/cascade_places.py`. What it does not do: follow single units by serial number
(still a stub), let somebody choose the lot when goods leave, read a bar code, ask a second person for a single adjustment, put what was made of a bad lot on hold by itself,
or say which items to count first. The lot that leaves is the rule's choice. If somebody takes another one from the shelf, the trail is wrong until it is counted.
Goods that were shipped or used before they were put away have no lot, and cannot be followed.

    python gui/uidef/cascade_materials_test.py <dottalkpp>     every form on a copy, refusals too (about 20 seconds)

**What a stub is.** An empty table with a key and its links to the other tables, and a
tab marked "(stub)". You can add, change and delete rows in it. Nothing else knows about
it: no form does a step with it, no rule checks it, and nothing is posted from it. Its
fields are a first proposal and will change when the module is built.

**V1 is not touched.** `dbf/` stays the sealed 34 tables. The first start builds this app's
own copy in `v2/data/` (git ignores it) from V1's schemas and CSV files. A change to the tables' definitions
makes a new copy and moves the old one aside, as for every house app. The app `cascade` is as it was.

**The books.** Three steps of Purchasing (owner "v1 purchassing post", 2027-01-01), three of Sales, two of Production and two of Material management post to the ledger, in the same commit as their papers:

| Step | Debit | Credit | How much |
| --- | --- | --- | --- |
| Goods have come in | 1200 Inventory | 2050 Goods Not Yet Invoiced | what we accepted, at the order's prices |
| Enter a vendor's invoice | 2050 Goods Not Yet Invoiced | 2000 Accounts Payable | what the vendor asks |
| Pay a vendor | 2000 Accounts Payable | 1000 Cash | what we pay |
| Send a customer's goods | 5000 Cost of Goods Sold | 1200 Inventory | the goods at their standard cost |
| Invoice a customer | 1100 Accounts Receivable | 4000 Sales Revenue | what we ask |
| A customer has paid | 1000 Cash | 1100 Accounts Receivable | what came in |
| Give a work order its parts | 1300 Work In Process | 1200 Inventory | the parts at their standard cost |
| Goods are finished | 1200 Inventory, and 5200 Materials Expense for scrap | 1300 Work In Process, and the rest 5300 Manufacturing Overhead | the pieces at their standard cost, and the parts in them |
| Finish a stock count, or adjust stock | 5400 Stock Differences when there are fewer, 1200 Inventory when there are more | the other one | the difference at standard cost |

Each goes through `GLPOST()` of `scripts/cascade_erp_gl.dts`, so an entry balances, a closed month refuses it, and a refusal leaves the papers as they
were. "Try it, save nothing" shows the entry. Finance has the entries, the months (2026 and 2027) and **Posting rules**, which say which account
each kind of posting uses: change a row there, and the next step uses it. Purchasing, Sales, Production and Material management post so far. A standard cost that is changed while a work order is open
makes a difference in account 1300.
Goods come in at the order's price and leave at standard cost, so where the two differ account 1200 keeps the difference: nothing settles it yet.

V2 adds to V1's books accounts 2050 and 5400, and three entries of March 31, 2026: `CATCH-UP` for purchasing, `CATCH-SALES` for sales and `CATCH-MAKE` for production. V1's books have only some of
them, and the entries add the rest, worked out from V1's own rows, so that **Books and papers** agree from the start. `CATCH-SALES` also takes back the cost of V1's order 1, which was in the books
before it was shipped: it is posted when its goods leave. V1's invoices ask for more than its receiving
rows accepted, so account 2050 starts $4,994.10 on the debit side. Months are closed with `GLCLOSE()`; no form does it yet.

**Names.** Plain words of the trade, whoever else uses them: HR, production, material management.
No two-letter module codes, and no table or field named after another vendor's.

**To change it:** edit `tools/cascade_erp/generate_modules.py`, which holds the whole map, then

    python tools/cascade_erp/generate_modules.py --engine <dottalkpp>
    python gui/uidef/cascade_modules_test.py <dottalkpp>     and the five tests above

Everything here but this page and `work/work.py` is written by the first line. A stub that something uses
goes in its `BUILT`, and its input forms in `FORMS`.
