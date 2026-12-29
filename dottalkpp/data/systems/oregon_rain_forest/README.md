# Oregon Rain Forest LLC (x64base system bundle)

Status: review-needed. Started 2026-12-25 by member.ai.claude.
Purpose: a teaching company for the pseudo-SAP ERP deep dive. It is the client; PSAP, short for
PseudoSAP, a firm in Eugene, is its ERP service. **Both are fictional.**

**Not affiliated with or endorsed by SAP SE.** SAP and S/4HANA are trademarks of SAP SE. All tables have
plain names of our own. They started with S/4HANA-style names and moved one area at a time, on 2026-12-25 and 26.
`SAP_NAMES.md` says what each of our names is called in SAP. Every row is synthetic. Customer and
supplier names are made up.

Oregon Rain Forest builds small specialty boats for Oregon's rivers, lakes, bays and ocean. The office
is in Bend, and the plants are in Medford and Portland. The bicycle company in `../s4style_erp` stays
as it is: this bundle imports its scripts and never writes to it.

**The sales catalog, with a picture of everything it sells:** open `catalog/index.html`.
**The company on screen, any day of the year:** open `screens/index.html`. The shop floor in 3D, orders, shelf, money and crew. Look only; nothing is saved. It shows a saved copy of the x64base tables, not a live link.
**The app the company works with:** `.\house_app.run.ps1 boats`. Take an order, build the boat, send the invoice, get paid, and read the reports. `app/README.md` says how.
**The company and all its tables, drawn:** open `diagrams/index.html`. Thirteen sheets: structure, people, trade, and entity relationship diagrams.
**Each boat's parts, stock and build steps:** `BUILD_SHEETS.md`.
**Our names and SAP's:** `SAP_NAMES.md`.
**Who works here, and how an hour becomes pay:** `PEOPLE.md`.
**How and why it was built, step by step:** `docs/maintenance/lanes/pseudo_sap_erp/PSEUDO_SAP_BUILD_HISTORY_V1.md`.

**Learn from it:** [Build Boats, Run a Company](../../../../labtalk/lessons/student/build_boats_run_a_company_v0.md), one module in ten stops. After a table is renamed or a price changes, run
`labtalk/labs/build_boats_run_a_company/check_module.py` and correct the page.

## What is here: steps 2 to 5 of the plan, all six boats

One business year, 2025.

| Boat | Built in | Boats a year | Price | Standard cost |
|---|---|---|---|---|
| 16 ft drift boat, for rivers | Medford | 90 | $6,400 | $3,817.39 |
| 14 ft lake boat | Medford | 60 | $7,000 | $3,300.49 |
| 17 ft bay skiff, freshwater or saltwater build | Portland | 45 | $17,500 / $17,850 | $8,513.04 / $8,644.04 |
| 18 ft jet sled, for shallow rivers, fresh water only | Portland | 30 | $24,000 | $10,007.89 |
| 14 ft river double-ender, wood, built to order | Medford | 4 | $14,000 | $7,360.00 |
| 20 ft surf dory, wood, built to order | Medford | 3 | $19,500 | $10,162.00 |

The two wooden boats carry the history of Oregon's river and surf boats: plywood over wooden frames, brass and bronze fittings, and a numbered
brass builder's plate. One person builds them, one at a time, in a wood bay of their own.

The company also resells motors, trailers and gear as bought: life vests, insulated bottles, canteens, dry
bags, first aid kits. It sells three ways:

| Channel | Who buys | Price | How it is paid |
|---|---|---|---|
| Direct | Families, anglers and river guides, at the two plant counters, a Bend showroom, boat shows and demo days | List | 30% deposit on boats, goods at once |
| Online | Anyone, gear only | List, plus shipping | In full when ordering |
| Wholesale | Marinas and dealers, fly and tackle shops, river guides, camp and resort stores | Boats 15% below list, gear 30% | In 30 or 45 days, up to a credit limit. Some pay late |

| What happens | How |
|---|---|
| A customer orders a boat | 5 to 9 weeks ahead, for a day that follows the season table. Orders already on the books at go-live load on January 1 |
| Deposit | 30% of a boat order, paid within days. It stays a debt to the customer (account 212000) until the invoice, and no run opens before it is in |
| Options | Anchor system, oar set, storage seat, fish box, crab pot puller. Each names the line of its boat on the order (`ORDER_LINES.FOR_LINE`) |
| Online orders | Any day of the week. Paid in full first, then shipped by parcel with one shipping charge |
| Hulls | Welded one at a time, to stock, before anyone orders the boat. How many a month comes from the forecast |
| Wooden boats | Built only for an order, in a fixed list of days the wood bay can have one ready, 32 workdays each. Their wood and brass are bought for that order (`STOCK.SOURCE` is `ORDER`). Each step is reported on the day it is done |
| Seats, benches and kits | Batches of 5 or 10, to stock |
| The truck | Medford makes the benches and storage seats for both plants. A weekly truck takes them to Portland: one move of kind `TRUCKED`, a line out and a line in |
| The two skiff builds | The same boat with a different kit: magnesium anodes for fresh water, aluminum anodes and stainless fasteners for salt |
| Credit | A wholesale order that would take the buyer over the limit is blocked. It goes ahead when enough older invoices are paid (`ORDERS.CREDIT`) |
| Boats | One run per boat, tied to its sales order item |
| Hull numbers | Each finished boat gets one, 12 characters, and its run says which order the boat was built for |
| Motors, trailers and gear | Bought and resold, never built |
| Forecast | How many boats of each kind customers will want, month by month. First made in November 2024 from that year's sales, which are made up too. Made again on the first workday of April, July and October, halfway between the first guess and this year's orders |
| Parts | Bought once a week against the forecast and the supplier's lead time |
| Ergs | An Erg is a place where a crew turns inputs into an output, and that output is what the next Erg takes in. SAP's nearest object is the work center |
| BOMs | A BOM says what one thing is made of. Each line names the step that takes the part in, and each step names its Erg |
| Labor | Reported per step, charged to the run at $35 an hour. A finished run settles its variance |
| Sales tax | By the customer's state, none in Oregon or Montana, none on wholesale. The other rates are round samples, not tax advice. Each state gets it on its own due days: Washington by the 25th and Idaho by the 20th of the next month, California after each quarter |
| Unfinished boats | At a month end, the parts and hours in a run that is still open are something the company owns (`144000`). They come off when the run is done |
| Owners' money | $250,000 the owners put in, which is an estimate, and apart from it the profit kept from earlier years |
| Oregon's business tax | $250 plus 0.57% of Oregon sales over $1 million, after a subtraction. Booked on the last day, due in April. Simplified, not tax advice |
| Having a shop | Equipment worth $300,000 wears out over 10 years (`EQUIPMENT`). A $150,000 bank loan is paid back over 7. PSAP gets $2,000 a month. 1% of each boat's price is set aside for warranty repairs. All four are our estimates |

The year runs forward from a counted opening stock. If a part is missing, the run waits, so a late
delivery makes a boat late instead of stock going below zero. That gives the class a planning question.
In this year 30 of 206 boat orders go out late, and 14 of them waited for a lake boat hull or a drift boat hull: last year's sales said 51 lake boats, and
customers wanted 60. Change `last_year`, `OPENING_STOCK` or a credit limit and see.

The hull number follows the federal form (33 CFR 181.25): builder code, five-character serial without I, O
or Q, month and year built, model year. The builder code here, `0RF`, starts with a zero on purpose. It is a
placeholder, not a code assigned to any builder.

**Every weight, hour, cost, price and volume is an estimate** waiting for someone who knows the boats.
They are all in `scripts/orf_company.py`. The prices of the boats, the motors, some of the trailers and the anchor system were set after a look at
real sellers (build history, sections 9 and 15). What the shop pays for motors, trailers and the anchor is about 20% under real list
prices, which is an estimate. The year sells the same number of boats at any price, so its profit does not show what a price rise would earn.

## The company, in our own names

`COMPANY` is one row: the company's name, city and state, the money it keeps its books in, and how each of its hull numbers starts. No other table names the
company, because there is only one. SAP repeats a company code on most of its tables, since one system there can hold many companies.

With it, all 43 tables have names of our own. `SAP_NAMES.md` says where each thing lives in SAP, table by table and column by column.

## Parts and stock, in our own names

| Table | Holds |
|---|---|
| `PARTS` | Everything we buy, make or sell: name, kind, family, unit, weight |
| `STOCK` | One part at one plant: how many, where it is kept, whether we buy it (for the shelf, or for one order), make or truck it, how long that takes, what one costs |
| `MOVES` | A part going on or off the shelf, plus or minus, and what for: `OPENING`, `BOUGHT`, `BUILT`, `USED`, `SHIPPED` or `TRUCKED` |
| `PLANTS`, `PLACES` | Where we build, and where stock is kept there |

A part's moves add up to what is on the shelf. What we make weighs what its parts do, so its weight is never typed in.

## Buying, in our own names

| Table | Holds |
|---|---|
| `SUPPLIERS` | Who we buy from, and how many days we have to pay |
| `OFFERS` | What a supplier sells us: price, for how many units, days from order to arrival |
| `PURCHASES` | One purchase: supplier, plant, the day the shop asked, the day it was ordered, the day it is due |
| `PURCH_LINES` | Its lines: part, how many, the price agreed |
| `BILLS` | What a supplier asks us to pay, and when it came |
| `BILL_LINES` | Its lines, each for a line of a purchase: how many, how much |

What arrived is not stored here a second time: it is the purchase's moves of kind `BOUGHT`. So the three things to compare before
paying are `PURCH_LINES` (what we ordered), `MOVES` (what came) and `BILL_LINES` (what they ask for).

## Production, in our own names

| Table | Holds |
|---|---|
| `ERGS` | Each Erg: place, kind, spots, hours open, skill, tools, cost center |
| `BOMS` | Each BOM: what it makes, in which plant, version, first day it may be used |
| `BOM_LINES` | What it is made of: part, quantity for one, offcuts, and the step that takes it in |
| `BOM_STEPS` | Its steps, from Erg to Erg: the work, the minutes, and what each hands on |
| `FORECASTS` | Each time the planner guessed what customers will want: the day, the first month it covers, and what the guess was based on |
| `FORECAST_LINES` | Its lines, one for a hull and a month: how many boats we expect customers to want, and how many hulls to start |
| `RUNS` | One job in the shop: which BOM, how many, when, for which sales order line |
| `RUN_STEPS` | The run's steps, and what was reported when each was done |
| `RUN_PARTS` | The parts set aside for the run |

Each fact is stored once. How much of a part was used is the sum of the run's moves, and a part's unit is on
the part. Spots, hours open, skills and tools are estimates. The year does not plan around spots: the check script
shows how full each Erg gets. The fullest is final assembly in Portland, at 104% in March. It can pass 100% because all the hours of a boat are counted on the day it is
finished, and some of March's boats were begun in February. Whether that is what makes boats late is a question for a class.

The forecast in force in a month is the latest one that had begun. `R_GUESS`, a report in the app, puts it beside what customers wanted. A forecast is kept when a new
one is made, so anyone can see later what we thought at the time.

Ask a BOM (after the year is generated; `DB` is `y2025/sqlite/s4style_erp.sqlite`):

    python -I scripts/orf_bom.py DB cost FG-DB16       what it costs and weighs, line by line
    python -I scripts/orf_bom.py DB need FG-DB16 10    what to make and buy for ten, after what is on the shelf
    python -I scripts/orf_bom.py DB used RM-AL-PLATE   everything a part goes into

## Customers and sales, in our own names

| Table | Holds |
|---|---|
| `CUSTOMERS` | Who buys from us, and of what kind. Wholesale buyers also have days to pay and a credit limit |
| `CHANNELS`, `OUTLETS` | Three ways to sell, and the six places where we do. Each outlet belongs to one channel |
| `PRICES`, `SALESTAX` | What a part costs in a channel; what a state takes |
| `ORDERS`, `ORDER_LINES` | Who ordered what, where, for which day and at what price |
| `INVOICES` | What we ask a customer to pay, one for a whole order |
| `HULLS` | Each hull number and the run that built the boat |

What left the shop is in `MOVES`, which names the order and its line. "Who has hull number X?" goes from `HULLS` to its run, the run's
order and the customer:

    SELECT h.HULL, c.NAME FROM HULLS AS h JOIN RUNS AS r ON r.RUN = h.RUN JOIN ORDERS AS o ON o.SALESORDER = r.SALESORDER
      JOIN CUSTOMERS AS c ON c.CUSTOMER = o.CUSTOMER

It also names the buyers of finished boats that have not left yet. Join `MOVES` for those that have.

## The books, in our own names

| Table | Holds |
|---|---|
| `ACCOUNTS` | Each account: its number, its name in plain words, and its kind: `OWN`, `OWE`, `OWNERS`, `INCOME`, `COST` or `INSIDE` |
| `ENTRIES` | One event in the books: its day, its kind, and the paper it came from |
| `ENTRY_LINES` | Its lines, which add up to zero. A line names its account and what it is about: the part, the run, the order, the purchase or the bill |
| `COSTCENTERS` | The groups that costs are kept for, and who leads each |

The kinds of entry are `OPENING`, `MOVE`, `HOURS`, `OFFPLAN`, `UNFINISHED`, `BILL`, `PAID`, `INVOICE`, `RECEIVED`, `APPLIED`, `WARRANTY`, `COSTS`,
`LOAN`, `WEAR`, `SALESTAX`, `OURTAX`, `PAYRUN` and `PAYTAX`. Plus is a debit and minus is a credit.

`SETTLED_BY` on a line names the entry that closed it. A line of 121000 (customers owe us) or 211000 (we owe suppliers) without it is still open. So this asks which
bills are not paid yet:

    SELECT s.NAME, b.BILL, b.DAY, l.AMOUNT FROM ENTRY_LINES AS l JOIN BILLS AS b ON b.BILL = l.BILL
      JOIN SUPPLIERS AS s ON s.SUPPLIER = b.SUPPLIER WHERE l.SETTLED_BY IS NULL

A part, its plant and how many stand on a move and again on the entry's lines. That is on purpose: it lets a check compare the shelf with the books.

## People and pay, in our own names

| Table | Holds |
|---|---|
| `PEOPLE` | Everyone who works here: job, plant, boss, first and last day |
| `SKILLS` | The kinds of Erg each person is trained for |
| `RUN_CREW` | Who did each step of a run. The minutes stay in `RUN_STEPS` |
| `TIMECARDS` | Hours by person and day: work, extra hours, holiday, vacation, sick time |
| `PAYRATES` | **Private.** What each person is paid, and their tax choices, from a day on |
| `PAYRULES` | Taxes and insurance: rate, who pays, where it stops, source |
| `PAYRUNS` | The pay runs, twice a month |
| `PAYLINES` | **Private.** The lines of each pay slip |

Everyone is made up. There are no Social Security numbers, bank numbers, birth dates or addresses.

## Run the company: one boat from order to payment

The year is a record. `orf_loop.py` does the next piece of work on a copy of it (`live/`), through x64base:

    python -I scripts/orf_loop.py new                 make the copy
    python -I scripts/orf_loop.py demo                one drift boat, from order to payment
    python -I scripts/orf_loop.py order FG-DB16       or step by step. It answers with the order's number, such as 926
    python -I scripts/orf_loop.py deposit 926         then check, open, work (once for each step), deliver, invoice, collect
    python -I scripts/orf_loop.py receive 4500000260  a purchase arrives
    python -I scripts/orf_loop.py show 926            where it stands, and every number linked to it

A **recipe** is a BOM with its steps, the **cookbook** is all of them, and a **traveler** is one recipe being made for one order
(`RUNS`). They are linked by keys. A step out of turn is refused with its reason, and a step that is done is written to all its
tables or to none. One person at a time: the next numbers are read before a step is written.

`orf_loop_test.py --engine <dottalkpp program>` checks all of this. It takes about three minutes, so `run_orf.ps1` does not run it.

## Files

Code that knows nothing about boats is not here. It is in `../company_kit`, for the next sample company to use too; its README says what each part does.

| Script | Does |
|---|---|
| `orf_company.py` | The facts: parts, work steps, prices, seasons, suppliers, customers |
| `orf_schema.py` | All 43 tables, in our own names: the kit's 42, with a boat builder's words, and `HULLS` |
| `generate_orf.py` | Runs the year and writes the SQLite file. The work is in the kit's `generate.py` |
| `orf_people.py` | The facts about people: jobs, skills, rates, vacations, and the insurance we pay for them. The 2025 taxes, with their sources, and the rules that turn hours into pay are in the kit |
| `orf_payslip.py` | Shows a pay slip to someone who may see it, and who built a boat; writes `PEOPLE.md`. With a real sign-in in front of it: `labtalk/staff_door/README.md` |
| `orf_checks.py` | 104 checks: 18 from the bicycle version (4 adapted), 74 for the boat builder and 12 for people and pay |
| `orf_loop.py`, `orf_loop_test.py` | Runs the company one step at a time, and the tests of that |
| `orf_bom.py` | The BOM as an object: cost, weight, what to make and buy, where a part is used |
| `orf_sap_map.py` | Reads SAP's tables from ours, so checks written for SAP's names still run, and writes `SAP_NAMES.md` |
| `orf_feeds.py`, `orf_oracle.py` | Run the bicycle version's feed and SQLSEL-against-SQLite scripts on this company |
| `orf_books.py`, `orf_books_oracle.py` | Writes the statements in `BOOKS.md` and checks them; asks x64base and SQLite for the same lines |
| `orf_sheets.py` | Writes `BUILD_SHEETS.md`: each boat's parts, stock and build steps, from `orf_company.py` |
| `orf_catalog.py` | Builds the sales catalog, `catalog/index.html`, from `catalog/catalog.yaml` and `orf_company.py`; `--pdf` prints it |
| `orf_pictures.py` | Draws the catalog's 24 pictures from the models in `catalog/draw`; needs numpy and Pillow |
| `orf_screens.py` | Writes `screens/data.js` from the year's x64base tables, with SQLite asked the same questions as a check, and `screens/models.js` from the catalog's boat models. Run it after the data, a price or a boat changes, once `run_orf.ps1` has built the tables; `--single FILE` makes one file to send. Writing needs numpy, `--check` does not |
| `orf_diagrams.py` | Draws `diagrams/index.html` from the schema and the year, and checks each link in the data; `--pdf` prints it on 11 by 17 inch sheets. After a table is added or renamed, change its place in `AREAS`, and `FOLLOWED` if its links are there, then run it |
| `run_orf.ps1` | All of it, in order |

## The sales catalog

`catalog/catalog.yaml` holds the words and the order of the pages. Names, weights, parts, prices and what fits what come
from `orf_company.py`, so **after any price change, rebuild the catalog in the same commit**; `run_orf.ps1` stops if it is out of date:

    cd D:\code\ccode
    $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
    $orf = '.\dottalkpp\data\systems\oregon_rain_forest'
    & $py12 -I "$orf\scripts\orf_catalog.py" --pdf .\tmp\orf_catalog.pdf

The PDF needs Chromium, found the same way as for the manual, and is not committed. The build stops if the catalog promises
a part that is not in the boat's BOM, or leaves out something that has a price. The pictures are drawn, not photographed: each is a 3D
model in `catalog/draw`. Only the lengths come from the products; the other sizes are estimates for drawing. To redraw them:

    cd D:\code\ccode
    $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
    & $py12 -m pip install numpy pillow
    & $py12 .\dottalkpp\data\systems\oregon_rain_forest\scripts\orf_pictures.py

Fonts: National Park and Source Serif 4, under the SIL Open Font License (`catalog/fonts`).

## Run (Windows, from the clone root)

    cd D:\code\ccode
    pwsh -NoProfile -File .\dottalkpp\data\systems\oregon_rain_forest\scripts\run_orf.ps1

A run writes only to `y2025`, which git ignores, so it never gets in the way of a sync. It says whether the rows are the same as
the recorded ones in `recorded/`. After a change to the data, add `-Record` to put this run's reports there, and commit them.

Add `-SkipBuild` to stop after the feeds. The SQLite file is
`y2025/sqlite/s4style_erp.sqlite`: the shared scripts look for that name. Generated folders are not
committed. The same seed gives the same rows: `scripts/orf_record.py` compares them table by table.

## What was run

On Linux (cloud container, GCC build of the engine), 2026-12-26: 104 of 104 checks, also with twenty other
seeds; all 43 tables loaded; 64 of 64 SQLSEL answers about the company and 42 of 42 about the books match SQLite (`recorded/`).
The tables were built with their CDX and LMDB indexes. Rows and indexes together load in about a second.
The bicycle version's 55 table fingerprints were rebuilt and are unchanged.

The loop: 69 of 69 tests, with all 43 tables the same in x64base and SQLite after two boats.

On Windows, Derald ran `run_orf.ps1` four times. The third, on 2026-12-26, was with every table under our own names and three boats: 100 of 100 checks,
12 of 12 for pay, 20 of 20 for the books, the same rows as the recorded year, the tables built in 9.5 seconds, and 62 of 62 and 42 of 42 answers the same as SQLite.
The fourth, the same day at commit 8b06c4aea5, had the six boats and the forecast: 104 of 104, 12 of 12 and 20 of 20 checks, 64 of 64 and 42 of 42 questions, and the same rows as recorded.
On 2026-12-28 (UTC), asked about trying the app, Derald wrote that "all works". What was run was not listed, so the loop's tests and the app's test have no recorded result from Windows.

## Who found what

The ideas and decisions are Derald's. Claude (Anthropic) wrote the scripts, the data and the text, and made the estimates marked as ours.
Grok (xAI) found the price list that kept the drift boat at $6,400, and the hours, price and builder's plate behind the wooden river
boat. Codex (OpenAI) counted the drift boat's cost again and found boats to compare. Claude also found the real prices behind the motors, the skiff, the lake boat and the trailers. Claude opened the pages before we
used them. Each source and its finder: "Who found what" in the build history.

## Simplifications, and what comes next

- The year ends with December's sales tax and California's last quarter still to pay. The loop cannot pay them yet.
- All steps of an aluminum boat are reported on its last day. Only the wooden boats, which take weeks, report each step on its own day.
- The wooden boats' ready days are a fixed list, and there is one builder. If that person left, there would be no wooden boats.
- The loop cannot place a purchase yet. So a new wooden boat uses wood that was bought for another order, and `check` warns about it.
- Every BOM is at version 1. No recipe changes during the year.
- A boat weighs what its parts do, and the weights of the parts are estimates.
- An Erg has no setup time, scrap or breakdowns yet.
- An order leaves whole, in one go, and one invoice bills all of it. Sending an order in parts would need invoices with lines of their own.
- Tax on a boat order is charged on the invoice, not on the deposit. Card fees and returns are left out.
- An order is worth the same to the credit check whenever it is due, and nobody can overrule a block.
- Medford's truck is not costed. A transfer moves stock value from one plant to the other and nothing else.
- Bottom coating, an option in the plan, is work on the boat itself and is left out so far.
- Nothing plans 2026 yet: the last forecast ends in December 2025, and the app and the loop cannot make a new one.
- Only hulls are forecast. Seats, benches and kits are made when the shelf runs low, and parts are bought to match.
- The forecast knows last year and this year's orders. It knows nothing of the weather, the price of gas or a rival's sale.
- Listed for the website's schemas page since 2026-12-28 (`schema.oregon_rain_forest` in `labtalk/registries/test_schemas.yaml`).
  Its counts were measured from the tables built on Linux. After a data or table change, measure again.

License: part of x64base, GPL-3.0 (root `LICENSE`).
