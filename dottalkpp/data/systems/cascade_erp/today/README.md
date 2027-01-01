# Cascade's work of today

Status: review-needed. Owner go 2026-12-31: "next", after the Today list was offered as the next step. **The company and its orders are made up.**

A page that lists what is to be done today in the warehouse, the shop and the office. Choose a job to see what it will change: the shelf, the papers
and the lines in the ledger. Its button then writes all of it in x64base tables, and posts the entry through `GLPOST` (`../scripts/cascade_erp_gl.dts`).

From `dottalkpp/data/systems/cascade_erp` (`<dottalkpp>` is the program, on Windows `..\..\..\bin\dottalkpp.exe`, which is also what it takes without `--engine`):

    python -I scripts/cascade_today.py --new --engine <dottalkpp>      once: a practice copy in today/data, about 10 seconds
    python -I scripts/cascade_today.py --engine <dottalkpp>            opens http://127.0.0.1:3041, for this computer only
    python -I scripts/cascade_today.py --check --engine <dottalkpp>    does everything still add up? With --ledger, GLCHECK() too: some minutes

The copy is the made-up year (`../year/README.md`) stopped on the evening of December 8, 2026, so the work of December 9 is still to be done. Nothing outside
`today/data` is written, and git ignores that folder. `--new` again moves the old copy aside as `data.old-<stamp>` and deletes nothing.

## What is on the list

| Job | Shows when | Posts |
|---|---|---|
| Put a delivery on the shelf | expected today or before | Inventory, Accounts Payable. The last delivery of an order also makes the vendor's bill |
| Ship an order | wanted within 7 days and on the shelf; from its day on, half of it is enough | Cost of Goods Sold, Inventory |
| Start a work order | due within 14 workdays and every part is here | Work In Process, Inventory |
| Finish a work order | only its last step is left | Inventory, scrap to Materials Expense, Work In Process, the rest to Overhead |
| Send an invoice | more was shipped than invoiced | Accounts Receivable, Sales Revenue |
| Take in a payment | due today or before; part of it is fine | Cash, Accounts Receivable |
| Pay a bill | due within 10 days | Accounts Payable, Cash |

What cannot be done yet stands under "Has to wait", with what is missing. Goods and parts go to the earliest date first. The rules are in `../scripts/cascade_desk.py`.

## How a button writes

One `dottalkpp` program locks the tables, looks that nothing changed since the worker looked, and puts every change in its buffers. Then `GLPOST` checks the entry and
the period, and its `GROUPCOMMIT` saves the papers, the shelf and the ledger as one group. If anything is refused, all of it is dropped. Afterwards the rows are read again.

Proof: `python src/tests/test_cascade_today.py <dottalkpp>`, about 90 seconds. Three days of work give the same rows in x64base and in SQLite, refusals change nothing,
and 25 kills while saving leave each step there whole or not at all.

## What it does not do

- **No new orders come in**, and nobody buys or plans. After a few days the list runs dry; then `--new`.
- **The shop's steps in between** and their hours are not on the list, nor are tests, pay and the month's end. The periods end on December 31.
- **No sign-in.** Everybody is the same warehouse and office person, as in the year.
- **No undo button.** A wrong entry is turned around with `GLREVERSE()`, which does not turn the papers around.
- It is not in the desktop app and not on try.x64base.ai. V2 (`../v2`) is not used.

`--record FILE` plays the day through in a copy of the copy and writes the page with the answers in it, as one file to send. Its buttons write nothing.
