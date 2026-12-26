# Oregon Rain Forest's app

The desktop app the boat company would work with. Asked by the owner, 2026-12-26: "what about the
application itself, the input screens, and report screens?" Prototype, review-needed.

**The company and its rows are made up. PSAP is not affiliated with or endorsed by SAP SE.**

    cmake --build build --config Release --target house_app dottalkpp
    .\house_app.run.ps1 boats                            from the clone root
    dottalkpp/data/apps/start_house_app.sh boats         the same on Linux

The first start makes the year 2025 and builds the app's own copy of the tables in `data/`
(gitignored). The work you do there is dated from January 2, 2026, and never touches the year itself.
`-Reset` moves the copy aside and makes a new one.

## A boat, from order to payment

`Today` lists the boats sold direct that are not finished and paid for, and says what is next for each.
Pick a row, press the button it asks for, and the form starts with that order filled in.

| What is next | Button | What it does |
| --- | --- | --- |
| | New order | Customer, boat, trailer, motor, options, gear, at today's prices |
| Take the deposit | Take deposit | 30 percent into the bank. No boat is started before it |
| | Check parts, Order missing parts | What is short, and a purchase for each supplier |
| Open the traveler | Open traveler | A copy of the boat's recipe goes to the first Erg |
| Do the next step | Do the next step | Parts off the shelf, hours booked. The last step gives the boat its hull number |
| Deliver | Deliver | The boat and all that goes with it leave the shelf |
| Send the invoice | Send invoice | The sale and the sales tax are booked; the invoice opens in your browser, to print |
| Take the payment | Take payment | What is left goes into the bank |

`Try it, save nothing` on each form says what would happen. When a step is refused, the form says why.
Order 822 is one to try: its boat is ready, but the two canteens that go with it have not arrived.
Purchase 4500000255 brings them, with `Parts arrived`.

The other forms are New customer, Order parts, Parts arrived, Bill came, Pay a bill, Make for the shelf,
Send the truck, Print invoice and Print traveler: 18 in all, in the menus Sell, Shop and Buy.

## Lists and reports

| Page | What is there |
| --- | --- |
| Selling | Orders, customers, invoices, prices |
| The shop | What waits at each Erg, travelers, the cookbook, boats built |
| Parts | On the shelf, purchases, bills, suppliers |
| The books | What happened, accounts, equipment |
| People | Who works here, what they did, what they are signed off for |
| Reports | Sales by boat, profit and loss, what we own and owe, cash by month, who owes us, whom we owe, parts to buy or make, parts on their way, late boats, forecast and orders, hours by Erg |

Every list is worked out from the tables when you open it. Any of them can be printed from the
File menu. Below most lists are the rows that belong to the one you picked.

## Limits

- One person at a time, on the app's own copy. The forms do not work through the SQL server.
- Orders for one boat, sold direct. Wholesale and online orders can be read, not taken.
- A step cannot be taken back. `-Reset` starts over.
- Sales tax is not paid from here, and nobody is paid: 2026 has no time cards or pay runs, so its
  profit leaves out wages that no boat has used.
- What each person earns is not in the app. `PAYRATES` and `PAYLINES` are left out of its copy.
- Every price, hour and cost is an estimate, as in the rest of the company.

## Where it comes from

| Part | Made by |
| --- | --- |
| `tables/`, `display/`, `screens/`, `menu/`, and the rows of `work/` | `../scripts/orf_app.py`, from `orf_app_design.py` (pages, forms, menu) and `orf_app_reports.py` (every question). `--check` says if they are stale. Do not edit them by hand |
| The three design tables | `orf_app_design.dts`, run from the data root after `orf_app.py` |
| `work/work.py` | By hand. It reads a form and calls the rules |
| The rules | `../scripts/orf_loop.py` (one boat, order to payment) and `../scripts/orf_office.py` (customers, buying, bills, making for the shelf, the truck) |
| The rows of 2025 | `tables/make.py`, which runs the company's generator on the first start |
| What the creamery's app has too | `company_kit`: `office.py`, `app_maker.py`, `app_lists.py`, `app_desk.py`, `app_rows.py` |
| The program | `gui/uidef/house_app`; how an app is a row: `dottalkpp/data/apps/README.md` |

Test: `python gui/uidef/orf_app_test.py <dottalkpp program>`. It builds a fresh copy, compares all 95
questions with SQLite, and does every form, from an order to its payment.
