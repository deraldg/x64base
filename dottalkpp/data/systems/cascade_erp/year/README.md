# Cascade's made-up year, 2026

Status: review-needed. Owner go 2026-12-31: "yes", to a made-up year of trade "so the play button has a busy year to show".
**Nothing here happened.** V1 (`../dbf`, `../sqlite`) is only read, and V2 (`../v2`) is not used.

**Watch it:** open [`../screens/year.html`](../screens/year.html) in a browser and press play. It needs nothing else.

**Build the tables** (from `dottalkpp/data/systems/cascade_erp`; `<dottalkpp>` is the program, on Windows `..\..\..\bin\dottalkpp.exe`):

    python -I scripts/cascade_year.py --engine <dottalkpp>             about 10 seconds
    python -I scripts/cascade_screens.py --year --engine <dottalkpp>   the page's data, after a change

That writes `year/data/` (git ignores it): `dbf/` with 37 x64base tables, the same rows as SQLite in `sqlite/` and as text in `csv/`.
Run again, it moves the old folder aside as `data.old-<stamp>` and deletes nothing. `--seed 7 --try` makes another year and only checks it.

## What is in it

V1's 34 tables with V1's own fields, and three more: `CASCADE_Status_Log` (the day each paper got each status, which V1 does not keep), and the
accounting periods and entries of `scripts/cascade_erp_gl.dts`. January to November are closed and December is open, so `GLOPEN()` and `GLPOST()` work in this copy.

| From V1, unchanged | New for the year |
|---|---|
| Customers, vendors, prices, bills of material, routings, accounts, work centers, warehouses, departments, tests, V1's 16 people | 450 orders and everything that follows from them: purchases, work orders, time cards, tests, stock movements, shipments, invoices, payments, pay, the ledger |

With the recorded seed (2026): 450 orders, 97 shipped late; sold $2,215,700, earned $27,656. Nine seeds (2026 and 1 to 8) earn between -$37,797 and $65,772.

**What goes wrong:** motors due in May come 24 workdays late; 45% of one lot of valve bodies is turned away in August or September; the machining center stands still
from October 12 to 20; and Evergreen Hydraulics pays nothing from September 8 to November 15. A customer over its credit limit has its new orders held.

## How it is checked

`cascade_year.py` saves nothing unless all 21 checks hold: every shelf is the sum of its movements and never below zero, every entry balances, every paper has its own entry,
receivables, payables, stock and work in process agree with their accounts, and hours paid are hours worked. SQLite also enforces V1's own rules and links.
Eight of the checks are then asked of the x64base tables. `GLCHECK()` says OK too, but takes about 4 minutes on this many lines.

## What is guessed

- **How much, how often, how late:** all of it, in the tables at the top of `scripts/cascade_year_rules.py`.
- **Three more people** (E207 to E209). V1's shop cannot make enough to pay V1's salaries.
- **Reorder points, lot sizes and opening stock.** V1's are for a few orders a month.
- **Subassemblies:** V1 has no routing for them, so they take one step at Paint and Finish. V1 lists no parts for the valve trim, so it is made from shop time alone.
- **Signs:** a stock movement is plus when goods come in and minus when they go out. V1's quantities are all plus. Finished goods lie in Shipping, everything else in Main.
- **Money:** opening cash, rent and the wear of machines. What is withheld from pay is paid out the same day, because V1 has no account for it. The tax rates are V1's flat ones, not real ones.
- **Left out:** time off, returns, discounts, sales tax, closing the year into equity.
