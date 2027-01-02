# Company kit

Code that any sample company in `systems/` can use. It came out of Oregon Rain Forest LLC, the boat builder, so that the next
company starts with its own facts instead of a copy of the boats' code. Status: review-needed.

| File | Does |
|---|---|
| `tables.py` | The 42 tables every company has. A company puts in its own words, and the tables and fields only it needs. `with_batches()` adds a 43rd for goods that spoil |
| `generate.py` | Runs a year, one workday at a time, from the facts: orders, buying, building, trucks, sales, taxes, the books |
| `pay.py` | Who did each step, the time cards, the pay slips and their journal entries |
| `taxes_2025.py` | The 2025 taxes on pay, federal and Oregon, and Oregon's tax on a business, with their sources. Not tax advice |
| `rules.py` | What follows from the facts: weights, which step takes a part in, loan payments, wear |
| `bom.py` | The BOM as an object: cost, weight, what to make and buy, where a part is used |
| `checks.py`, `pay_checks.py` | Checks on a year that hold for any company, and the ones on people and pay |
| `batch_checks.py` | Eight checks on batches, only for a company whose goods spoil |
| `flow_checks.py` | Checks on pickups, losses, tests, standing orders and part deliveries, each only for a company that has them |
| `books.py` | Profit and loss, balance sheet and cash by month, with their 20 checks |
| `statements.py` | The tables of the statements as Markdown, and the command that writes or checks a company's books page |
| `payslip.py` | Pay slips, who may see them, and who did each step of a run |
| `x64base.py` | Builds a year's tables in x64base, then asks x64base and SQLite the same questions |
| `small_company/` | The smallest company the kit can run, kept as a test: see below |
| `workdays.py` | A calendar of workdays without holidays, and a year's orders spread over its months |
| `steps.py` | Asks questions of a company's year and writes steps to it, all or nothing, in x64base or in a SQLite copy |
| `backup.py` | Saves an app's data copy and its member list in one file, and puts one back |
| `record.py` | Compares the rows just made with the recorded ones, or records them |
| `table_drawing.py` | Draws tables as boxes and finds a clear path for the lines between them |
| `pictures/shapes.py`, `pictures/render.py` | Solid shapes, and a small renderer that makes a picture of them. Needs numpy and Pillow |
| `chromium.py` | Prints a page to PDF |

## Rules

- Nothing in here names a product, a town, a plant, an account or a table. The company hands those in.
- Read a company's facts when they are needed, never copy them when a file is loaded. The lessons in `labtalk/labs` change prices
  and stock in memory and run the year again.
- A change here can change every company. Afterwards run each company's own checks. For the boats, the rows of the year must
  still be the recorded ones, and `orf_pictures.py --check` and `orf_screens.py --check` ask for a new run when `pictures/` changes.

## Goods that spoil

`KEEPS` says how many days a part is good: `{"RM-MILK": 7}`. It is empty for the boats, and then nothing below exists. A company that uses it takes its tables from
`tables.with_batches(tables.for_company(...))` and its statement lines from `books.Lines(words, batches=True)`. Then

- everything of that part that comes in on one line of a purchase, from one run, or in the opening count is a batch, with a number and a last good day (`BATCHES`);
- each move of the part names its batch (`MOVES.BATCH`), with a line for each batch when it takes from more than one. That is enough to follow a batch from its supplier to every customer;
- the batch whose last good day comes first goes first;
- on the first workday after its last good day, what is left is thrown out (move kind `THROWN`), at planned cost, to account 550000;
- the buyer plans to order no more than the forecast will use before it spoils, rounded up to the supplier's lot. So some is still thrown out.

A product in `LINES` can't be in `KEEPS`: the kit makes one only for an order, so it would be thrown out and never made again. `make_year()` stops and says so. One made for the shelf (`MADE_FROM`, below) can.

## Goods that don't wait

Each of these is off when its fact is empty, as it is for the boats and the stools. Long Tom Creamery uses all of them.

| Fact | What it does |
|---|---|
| `PICKUPS` | Goods that come on fixed weekdays, needed or not: `(weekday, supplier, part, about how many)`, up or down by `PICKUP_SWING`. After a holiday they come the next workday. Several suppliers can bring the same part, at the same price |
| `MADE_FROM` | `{(product, plant): (main input, lot)}`: a run of that size starts whenever there is enough of the main input. The product goes on the shelf, for no order in particular. When several goods share a main input, each run makes the one that would run out first: the least on the shelf and on its way, against a usual week of `STANDING` orders, among those whose other parts are here |
| `LOSES` | `{product: (least %, most %)}` lost in a run and counted at its last step. The loss shows in the books as made above the planned cost |
| `TESTED` | `{product: (workdays, % that fail)}`: a new batch waits for its answer (`TESTS`). A batch that fails is thrown out whole |
| `STANDING` | `{customer: (weekday, {product: how many})}`: the same order each week, by `STANDING_SEASON`, up or down by `STANDING_SWING`, in packs of `STANDING_PACK`, called in `STANDING_AHEAD` workdays before |
| `STANDING_FROM` | `{product: (month, day)}`: the first day customers want it, for something that is new this year |
| `LEFTOVER` | `{product: weeks}`: one of the goods in `MADE_FROM` that is made only from what the others do not need: when even the one that would run out first has that many usual weeks on the shelf or on its way |
| `AGES` | `{product: days}`: how old a batch must be before it may be used or sent |
| `ALSO_MAKES`, `BYPRODUCTS` | `{product: {by-product: how much from one}}`, and `{by-product: (kind, family, unit, weight, text, planned cost, for this many)}`: what else comes out of a run, as cheese gives whey. It goes on the shelf with the main thing, at its own planned cost, and the main thing carries the rest of the run. How much the by-product should carry is the company's choice |
| `SENDS_WHAT_IT_HAS` | A wholesale order goes out on the day it is wanted with the full packs there are, and the rest is dropped. First come, first served |
| `TAKES_BACK` | `{product: (days after delivery, % of deliveries, (least %, most %))}`: a wholesale customer asks for money back on tubs that went bad on their shelf. It comes off their oldest unpaid invoice. Nothing returns to our stock |

`TESTED` needs its table from `tables.with_tests()`, after `with_batches()`, `STANDING` needs two from `with_standing_orders()`, `ALSO_MAKES` one from `with_byproducts()`, and `TAKES_BACK` two from `with_credits()` and a line in the statements: `books.Lines(..., credits=True)`. A company that makes hundreds at a time needs more decimals for one piece's share of a run: `tables.finer()`.

## The test company

`small_company` is Kit Test Stool Company: one plant, one product, six bought parts, three people. It is made up, and it is a test, not a sample company to learn from.
`try_stools.py` runs five random years and every check in the kit, and compares the facts the kit reads with the list below. Then it runs five more in which the glue, the oil and the seats spoil,
and plants nine mistakes in one of them, each of which a check must find. Run it after every change here:

    cd D:\code\ccode
    $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
    & $py12 -I .\dottalkpp\data\systems\company_kit\small_company\try_stools.py --engine datarun

With `--engine` it also builds one year of each kind in x64base, 42 tables and 43, and asks x64base and SQLite for every table's size and sums and every line of the statements. That leaves the folders
`y2025` and `batches2025` there, which git ignores. Without `--engine` it takes about twenty seconds and leaves nothing.

It does not reach everything: no wholesale, online store, options, truck, goods for resale, serial numbers or building to order. For those the boats are the only proof so far.

## Use

A script in a company's `scripts` folder puts `systems` on the path, then imports from the kit:

    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    from company_kit.workdays import Calendar

## What a company brings

Two modules of facts. Oregon Rain Forest's are `orf_company.py` (`co` below) and `orf_people.py` (`people`), and each fact is explained there. The shortest that work are
in `small_company`: an empty list means the company does not do that.

| Facts in `co` | Names |
|---|---|
| The company | `COMPANY` `HQ` `STATE` `PLANTS` `PLANT_CODES` `MAIN_PLANT` `PLACES` `COST_CENTERS` `BOOKS_CENTER` `PARCEL_CENTER` `COMPANY_FIELDS` `MADE_BY` |
| What it sells | `LINES` (each line with its `season` and, for a forecast, `last_year`) `PRICES` `GEAR` `AHEAD` `START` `OPEN` `SERIALS` `serial_number()` `WARRANTY_PERCENT` |
| Parts and building | `BOUGHT` `MADE` `MADE_AT` `USED_UP` `STOCK_ACCOUNT` `DRYING` `KEEPS` `PICKUPS` `PICKUP_SWING` `MADE_FROM` `LOSES` `TESTED` `AGES` `LEFTOVER` `ALSO_MAKES` `BYPRODUCTS` `RUN_LOT` `OPENING_STOCK` `SENT_BY_TRUCK` `TRUCK_COVER` `LABOR_RATE` |
| Planning ahead | `PLANNED_ON` (month and day of the year before) `PLAN_AGAIN` (the months whose first workday brings a new forecast) |
| The Ergs | `WORK_CENTERS` `ERG_KINDS` `ERG_HOURS` `ERG_SPOTS` `ASSEMBLY` `TAKES_IN` `STEP_TAKES_IN` `STEP_MAKES` |
| Where it sells | `CHANNELS` `OUTLETS` `COUNTER_OUTLET` `OUTLET_MIX` `TRADE_DESK` `WEB` `COUNTERS` `COUNTER_SALES` `ONLINE_ORDERS` `ONLINE_SEASON` `REPEAT_BUYERS` `SHIPPING` `PARCEL_COST` `DEPOSIT_PERCENT` |
| Who it deals with | `SUPPLIERS` `TOWNS` `SHOPPER_TOWNS` `MORE_FIRST` `MORE_LAST` `REGULARS` `REGULAR_KIND` `REGULAR_TERMS` `REGULARS_AT_COUNTER` `TRADE_KINDS` `TRADE_BUYERS` `TRADE_DISCOUNT` `DEALER` `STANDING` `STANDING_SEASON` `STANDING_SWING` `STANDING_AHEAD` `STANDING_PACK` `STANDING_FROM` `SENDS_WHAT_IT_HAS` `TAKES_BACK` |
| Money and taxes | `OPENING_CASH` `OWNERS_PUT_IN` `OVERHEAD` `EQUIPMENT` `EQUIPMENT_YEARS` `LOAN` `loan_payments()` `worn_off()` `ERP_FEE` `TAX_PERCENT` `TAX_RETURNS` `business_tax()` `ACCOUNT_NAMES` |
| From `rules.py`, bound to the facts | `weight()` `erg_name()` `takes_at()` `step_makes()` |

`people` has `PEOPLE` `PAY` `RULES` `STATE_TAX` `PLANT_GROUPS` `MAY_NOT_CHECK` `DAY_HOURS` `EXTRA_PAY` `MOST_EXTRA_WEEKDAY` `MOST_EXTRA_SATURDAY` `MOST_EXTRA_WEEK`
`SICK_DAYS` `VACATION` `VACATION_WEEKS` `WEEKS_ASKED`.

A company in another state needs that state's tax rules beside Oregon's in `taxes_2025.py`.

## A desktop app

Two companies have one: the boats and the creamery. The kit has what both share.

| File | What is in it |
|---|---|
| `office.py` | The daily steps every company has: buying, bills, money, and one entry in the books for each |
| `app_lists.py` | The lists and reports both apps show, and the views under them |
| `app_maker.py` | Writes an app's tables, screens, menu and forms from a company's design |
| `members.py` | An app's people in x64base's own security: sign-in, roles and rights, in a member list of the app's own |
| `app_desk.py` | What runs behind a form: read it, do the step or only try it, answer, print |
| `app_rows.py` | Makes the year's rows when an app starts for the first time |

A company brings its own office (`ltc_office.py`), lists (`ltc_app_reports.py`), pages and forms (`ltc_app_design.py`), and a short `app/work/work.py`. The creamery's are the shorter example.
After a change here run both apps' tests, `gui/uidef/orf_app_test.py` and `gui/uidef/ltc_app_test.py`, and `orf_app.py --check` and `ltc_app.py --check`.

## A sales catalog

| File | What is in it |
|---|---|
| `catalog.py` | Builds a catalog's page from its words and the company's facts, checks that everything with a price is in it, and writes one file to send or a PDF |
| `picture_files.py` | Draws the pictures, and says if one is missing, changed by hand, or older than its model |
| `pictures/` | The renderer and the simple shapes |

A company brings `catalog/catalog.yaml`, `catalog/catalog.css`, the models in `catalog/draw`, and a function for each type of page (`ltc_catalog.py`, `orf_catalog.py`).

## Drawings of the company and its tables

| File | What is in it |
|---|---|
| `company_drawing.py` | Puts the sheets on one page, checks every link between tables in the data, and prints a PDF. Also the cards, the chart of who answers to whom, and the bands of money from suppliers to customers |

A company brings its own sheets, a place for every table, and its colors and letters (`ltc_diagrams.py`, `orf_diagrams.py`). A table without a place stops the script, and so does a link that no row uses, unless the company lists it as unused.

## Screens in a browser

| File | What is in it |
|---|---|
| `screens.py` | Reads a year from its x64base tables, with SQLite as the referee, days as numbers (shelf, purchases, books, Ergs, people without their pay), writes it as a script a page can open from disk, checks if it is out of date, and puts everything in one file to send |
| `live.py` | The same screens as a page for this computer's browser, read again from the app's x64base tables whenever a step was written. It only reads, and it never shows half a step |

A company brings its own `screens/` folder: the page, its style and what it draws. The two companies' pages share an idea, a day dial that moves everything, but no code yet. Only the creamery has a live page: its dial goes on past the year. The boats' page still ends on December 31.

Still in the boat folder: the running loop that takes one boat to its payment, the build sheets, and the questions asked of both x64base and SQLite.
