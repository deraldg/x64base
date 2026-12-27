# Long Tom Creamery's app

The desktop app the creamery would work with. Asked by the owner, 2026-12-26. Prototype, review-needed.

**The company, its people and its rows are made up. PSAP is not affiliated with or endorsed by SAP SE.**

    cd D:\code\ccode
    cmake --build build --config Release --target house_app dottalkpp
    .\house_app.run.ps1 creamery

On Linux: `dottalkpp/data/apps/start_house_app.sh creamery`.

The first start makes the year 2025 and builds the app's own copy of the tables in `data/`
(gitignored). The work you do there is dated from January 2, 2026, and never touches the year itself.
`-Reset` moves the copy aside and makes a new one.

## A day at the creamery

`Today` lists everything that waits for somebody, the oldest first. Pick a line, press the button it asks
for, and the form starts with that farm, batch, vat or order filled in.

| What to do | Button | What it does |
| --- | --- | --- |
| Write the lab answer | Lab answer | The batch may leave, or all of it is thrown out |
| Take the milk in | Take milk in | A farm's milk goes into the tank as a batch of its own, and we owe the farm for it |
| | Start a vat | A full vat of what runs out first. `What to make next` says which |
| Do the next step | Do the next step | Milk and tubs off the shelf, hours booked. The last step gives the batch its number |
| Load the truck | Load the truck | Oldest batch first. What is not there is dropped |
| Send the invoice | Send invoice | The sale is booked, and the invoice opens in your browser, to print |
| Goods should come | Supplies arrived | Tubs, honey or berries onto the shelf |
| Throw it out | Throw out old | Everything past its last good day leaves, at a cost |

`Recall` starts from the number on one tub and lists the milk in it, everything else made from that milk, and
every store to call. It changes nothing.

`Try it, save nothing` on each form says what would happen. When a step is refused, the form says why.
Try some that are refused: a vat of plain before the day's milk is in, or five tubs, which do not fill a case.

The other forms are New order, Take payment, Expired tubs, Order supplies, Bill came, Pay a bill, Print invoice
and Print vat sheet: 17 in all, in the menus Make, Stores and Buy.

## See it on screen

While you work, `../scripts/ltc_live.py` shows the creamery in your browser: the cold room, every batch, the stores, the
money and the crew. A step you do here is on the page a few seconds later. The page only looks.

## Lists and reports

| Page | What is there |
| --- | --- |
| Milk and vats | What to make next, vats, milk and the vats it went into, the cookbook |
| Cold room | Every batch, the stores that got some of it and whose milk is in it; what is on the shelf |
| Stores | Orders, customers with what they take every week, invoices, expired tubs, prices |
| Buying | Purchases, bills, farms and suppliers |
| The books | What happened, accounts, equipment |
| People | Who works here, what they did, what they are signed off for |
| Reports | Sales by product, profit and loss, what we own and owe, cash by month, milk by month, farms, thrown out, lab results, who got too little, who owes us, whom we owe, hours by Erg |

Every list is worked out from the tables when you open it. Any of them can be printed from the File menu.

## Limits

- One person at a time, on the app's own copy. The forms do not work through the SQL server.
- A step cannot be taken back. `-Reset` starts over.
- Nothing happens by itself. In the generated year farms and stores ask on fixed days; here you do it.
- Nobody is paid from here, and rent and power are not booked, so the profit of 2026 leaves them out.
- What each person earns is not in the app. `PAYRATES` and `PAYLINES` are left out of its copy.
- Prices, hours and costs are estimates: `../GUESSES.md`.

## Where it comes from

| Part | Made by |
| --- | --- |
| `tables/`, `display/`, `screens/`, `menu/`, and the rows of `work/` | `../scripts/ltc_app.py`, from `ltc_app_design.py` (pages, forms, menu) and `ltc_app_reports.py` (the questions). `--check` says if they are stale. Do not edit them by hand |
| The three design tables | `ltc_app_design.dts`, run from the data root after `ltc_app.py` |
| `work/work.py` | By hand. It reads a form and calls the rules |
| The rules | `../scripts/ltc_office.py`, on top of the kit's `office.py` |
| The rows of 2025 | `tables/make.py`, which runs the company's generator on the first start |
| What the boats' app has too | `company_kit`: `app_maker.py`, `app_lists.py`, `app_desk.py`, `app_rows.py` |
| The program | `gui/uidef/house_app`; how an app is a row: `dottalkpp/data/apps/README.md` |

Tests: `python gui/uidef/ltc_app_test.py <dottalkpp program>` builds a fresh copy, compares all 99 questions
with SQLite, and does every form. `python -I ../scripts/ltc_office_test.py` does the steps without the app and runs
the year's checks on them.
