# Long Tom Creamery (a sample company, in progress)

Status: review-needed. Started 2026-12-26 by Claude (Anthropic), for the owner.
Purpose: a teaching company for goods that spoil. It is the client; PSAP (PseudoSAP), a firm in Eugene, is its ERP service. **Both are fictional.**

**Not affiliated with or endorsed by SAP SE, or by any real creamery.** Every row is made up, and no person, farm or store here is based on a real one.

A small yogurt creamery in Veneta, near Eugene, named for the Long Tom River. Three farms, 14 people, one truck and 20 stores, cafes and school kitchens. It makes four yogurts from organic milk: plain, honey
and strained in 32-ounce tubs, and a berry cup of 6 ounces. Milk the yogurt does not need becomes an aged cheese. It teaches what the boats can't: milk that comes whether or not anyone ordered, yogurt that must be sent within two weeks, and one batch that may be bad.

**Learn from it:** [Who Got the Bad Batch?](../../../../labtalk/lessons/student/who_got_the_bad_batch_v0.md), a lesson on following one cup of yogurt back to its milk and forward to every store;
[What Does Whey Cost?](../../../../labtalk/lessons/student/what_does_whey_cost_v0.md), on splitting the cost of one vat between two things;
[How Much Should We Make?](../../../../labtalk/lessons/student/how_much_should_we_make_v0.md), on too much, too little and luck;
and [What Do We Pay the Farmers?](../../../../labtalk/lessons/student/what_do_we_pay_the_farmers_v0.md), on who pays for a fair price.
After a change to the year, run the tests in the four folders of the same names in `labtalk/labs`: `python -m unittest discover -s <folder> -p "test_*.py"`. They say which figures in the lessons have moved.

## The family (made up)

Clara Belle Hazelwood owns the creamery and runs it. Her brother is Eugene Hazelwood, who wrote the book "Indigenous Cultures of the Pacific Northwest" and has a TV show, "Columbus Had It Wrong". He does not work here.
**Clara Belle, Eugene, the book and the show are all made up.** They have nothing to do with any real Hazelwood, or with the Hazelwood dairies that Spokane and Portland once had. Derald chose the names; hazelnuts are an Oregon industry.

## One year, 2025

| What happens | How |
|---|---|
| Milk comes | Three farms, Monday, Wednesday and Friday. Monday's pickup has the weekend's milk in it |
| Yogurt is made | A vat, whenever there is milk for one: 1,400 plain, 1,500 honey, 4,000 berry cups or 300 strained. It becomes the one that would run out first, against a usual week's orders |
| Cheese is made | When even that yogurt has a usual week here or on its way: 144 wheels of 2 pounds. They age 90 days, so the first ones, made in January, are sold in the middle of April |
| Whey runs off | From the cheese and the strained yogurt. A farm fetches it on Fridays for its pigs, at a dollar for a hundred pounds |
| Some is lost | 0.5 to 2.5% of a vat, in filling |
| It waits for the lab | Two workdays. About one batch in a hundred fails, and all of it is thrown out |
| Stores order | The same day each week, about the same number, called in two workdays before |
| The truck goes | Oldest batch first, in cases of six. If there isn't enough, the store gets what there is, and the rest is dropped |
| Stores pay | In 15 or 30 days, and some pay late |
| Tubs expire in a store | Four weeks after one delivery in five, the store asks its money back for 2 to 10% of the tubs. It comes off the oldest bill it has not paid |

In the recorded year (seed 1959) it sold $2,090,069 worth and **earned $8,403**. Of 13 random years, 11 earn a little, at most $17,417, and 2 lose, at most $9,305. Before there was a cheese every one of them lost money, because milk nobody needed became yogurt that was thrown out.
Now that milk becomes something that keeps for a year. It also ties up money: on December 31 there were 1,195 wheels aging, $15,416 spent and not earned back yet.

- **[The app](app/README.md):** the screens the creamery works with. `.\house_app.run.ps1 creamery`
- **The catalog for stores, with a picture of everything it sells:** open `catalog/index.html`.
- **The company in 14 drawings,** from who works here to every table and its links: open `diagrams/index.html`.
- **The company on screen, any day of the year:** open `screens/index.html`. Milk, vats, lab and cold room, any batch and where it went, stores, money and crew. Look only; nothing is saved. It shows a saved copy of the x64base tables, not a live link.
- **The same screens, live, with the work done in the app:** start the app once, then run `scripts/ltc_live.py` (below). The page opens in your browser and follows the app into 2026.
- **[The books](BOOKS.md):** profit and loss, what was wasted, balance sheet, cash by month.
- **[People and pay](PEOPLE.md):** who works here, and how an hour becomes pay.
- **[One bad tub](RECALL.md):** the milk in it, the sister batches, and everyone to call.
- **[What we guessed](GUESSES.md):** every guess on one page, for someone who knows the work and can correct it.

## Run it

The first two need Python 3.12 and nothing else; the third also needs a built `dottalkpp`. The year goes into `y2025/`, which git ignores.

    cd D:\code\ccode
    $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\ltc_checks.py
    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\generate_ltc.py --out .\dottalkpp\data\systems\long_tom_creamery\y2025

    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\ltc_x64base.py
    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\ltc_recall.py

The first makes 13 random years in a temporary folder, runs all 93 checks on each, plants 33 mistakes to see that the checks find them, and leaves nothing. It takes a minute or two.
The second only makes the year. The third makes it, checks it, builds its 49 tables in x64base, and asks x64base and SQLite 109 questions. Every answer must match. The fourth, run after the third, does one recall in x64base and counts the same tubs one row at a time in Python;
`--every` does it for every batch we made, in a minute or two. On Linux, add `--engine <dottalkpp>` to the last two.

To do the recall yourself in x64base, from the data root: `DOTSCRIPT systems/long_tom_creamery/scripts/recall.dts`. To follow another tub, change the one number in it.

| File | What is in it |
|---|---|
| `scripts/ltc_company.py` | The facts: products, farms, stores, prices with their sources, money |
| `scripts/ltc_people.py` | The people, their skills and their pay |
| `scripts/ltc_schema.py` | The tables: the company kit's, with batches, tests, standing orders, credits and by-products |
| `scripts/generate_ltc.py` | Makes the year |
| `scripts/ltc_checks.py` | The checks, 13 random years and the planted mistakes |
| `scripts/ltc_books.py` | Writes `BOOKS.md`, checks it, or lists the entries behind one line |
| `scripts/ltc_payslip.py` | Writes `PEOPLE.md`, or shows one pay slip to someone who may see it |
| `scripts/ltc_x64base.py` | The year in x64base, and the questions |
| `scripts/recall.dts` | The recall, in x64base: three views and six questions |
| `scripts/ltc_recall.py` | The same recall counted without x64base, compared; writes `RECALL.md` |
| `scripts/ltc_office.py` | The daily work the app's forms do: milk in, vats, lab, truck, invoices, recall. `ltc_office_test.py` tests it |
| `scripts/ltc_app.py` | Writes the app's files from `ltc_app_design.py` and `ltc_app_reports.py`, or checks them |
| `scripts/ltc_catalog.py` | Builds the catalog, `catalog/index.html`, from `catalog/catalog.yaml` (words) and `ltc_company.py` (facts); `--pdf` prints it, `--check` says if it is out of date |
| `scripts/ltc_pictures.py` | Draws the catalog's six pictures and the labels in them from the models in `catalog/draw`; needs numpy and Pillow |
| `scripts/ltc_diagrams.py` | Draws `diagrams/index.html` from the company's facts, the tables and the year, and checks every link in the data; `--pdf` prints it on 11 by 17 inch sheets, `--check` says if it is out of date. Run it again after any change to the facts, the tables or the year |
| `scripts/ltc_screens.py` | Writes `screens/data.js` from the year's x64base tables (run `ltc_x64base.py` first), after asking SQLite the same questions and comparing it with the books and the shelf; `--check` says if it is out of date, `--single FILE` makes one file to send. Run it again after any change to the year |
| `scripts/ltc_live.py` | Serves the same screens to this computer's browser, at http://127.0.0.1:3040, read from the app's x64base tables each time a step is written. It writes nothing. Ctrl+C stops it |
| `scripts/ltc_live_test.py` | Builds the app's tables in a temporary folder, does steps to them and to a SQLite copy of the year, and compares the page's data after each one. Saves what it said in `tmp/` |
| `scripts/ltc_guesses.py` | Writes `GUESSES.md` from the facts, or checks it |
| `recorded/` | What git keeps of a run: rows and fingerprints of each table, and the answers |

The live screens, on Windows:

    cd D:\code\ccode
    $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\ltc_live.py

The code that runs the year is in `../company_kit`. How and why it was built: from section 35 on in `docs/maintenance/lanes/pseudo_sap_erp/PSEUDO_SAP_BUILD_HISTORY_V1.md`.

## What is a guess, and what is left out

Prices of milk, honey, berries, tubs, wages, vats and the shelf, and the milk in a pound of cheese, rest on published figures, named beside each in the facts file. Guesses: the shelf price of honey yogurt and of a cheese this young, the price of whey, how long the cheese ages, culture, printing on the tub, rent, power, insurance, the size of each store's order, the season, the hours
in a vat, the share lost in filling, the share that fails, how many tubs expire in a store, and how long milk and yogurt keep. How long raw milk may be held in Oregon is still to be checked.

Not here yet: money set aside for credits still to come, the counter at the plant, the weight a cheese loses as it ages, and the test of each milk load. All three farms get one price all year.

## The catalog

Prices, recipes, truck days and waiting times come from `ltc_company.py`, so **after a change there, rebuild the catalog in the same commit**. The build stops if a product page names something that is not in the recipe,
or if something that has a price is missing.

    cd D:\code\ccode
    $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\ltc_catalog.py --pdf .\tmp\ltc_catalog.pdf

The PDF needs Chromium, found the same way as for the manual, and is not committed. The packages, their labels and their sizes are made up. Fonts: Caprasimo and Hanken Grotesk, under the SIL Open Font License (`catalog/fonts`).
