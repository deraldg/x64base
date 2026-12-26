# Long Tom Creamery (a sample company, in progress)

Status: review-needed. Started 2026-12-26 by Claude (Anthropic), for the owner.
Purpose: a teaching company for goods that spoil. It is the client; PSAP (PseudoSAP), a firm in Eugene, is its ERP service. **Both are fictional.**

**Not affiliated with or endorsed by SAP SE, or by any real creamery.** Every row is made up, and no person, farm or store here is based on a real one.

A small yogurt creamery in Veneta, near Eugene, named for the Long Tom River. Three farms, 14 people, one truck and 20 stores, cafes and school kitchens. It makes four yogurts from organic milk: plain, honey
and strained in 32-ounce tubs, and a berry cup of 6 ounces. It teaches what the boats can't: milk that comes whether or not anyone ordered, yogurt that must be sent within two weeks, and one batch that may be bad.

## One year, 2025

| What happens | How |
|---|---|
| Milk comes | Three farms, Monday, Wednesday and Friday. Monday's pickup has the weekend's milk in it |
| Yogurt is made | A vat, whenever there is milk for one: 1,400 plain, 1,500 honey, 4,000 berry cups or 300 strained. It becomes the one that would run out first, against a usual week's orders |
| Some is lost | 0.5 to 2.5% of a vat, in filling |
| It waits for the lab | Two workdays. About one batch in a hundred fails, and all of it is thrown out |
| Stores order | The same day each week, about the same number, called in two workdays before |
| The truck goes | Oldest batch first, in cases of six. If there isn't enough, the store gets what there is, and the rest is dropped |
| Stores pay | In 15 or 30 days, and some pay late |
| Tubs expire in a store | Four weeks after one delivery in five, the store asks its money back for 2 to 10% of the tubs. It comes off the oldest bill it has not paid |

In the recorded year (seed 1959) it sold 404,646 tubs and 283,608 cups for $2,086,647 and **lost $12,441**. Every one of 13 random years loses money, from $9,869 to $31,364. That is left as it is on purpose. Plain yogurt pays most of the rent, the strained tub
pays none, though it costs the most on the shelf, and the yogurts that sell least are thrown out most: 3% of the plain, 11% of the strained. What to do about it is work for a lesson.

- **[The books](BOOKS.md):** profit and loss, what was wasted, balance sheet, cash by month.
- **[People and pay](PEOPLE.md):** who works here, and how an hour becomes pay.
- **[One bad tub](RECALL.md):** the milk in it, the sister batches, and every store to call.
- **[What we guessed](GUESSES.md):** every guess on one page, for someone who knows the work and can correct it.

## Run it

The first two need Python 3.12 and nothing else; the third also needs a built `dottalkpp`. The year goes into `y2025/`, which git ignores.

    cd D:\code\ccode
    $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\ltc_checks.py
    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\generate_ltc.py --out .\dottalkpp\data\systems\long_tom_creamery\y2025

    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\ltc_x64base.py
    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\ltc_recall.py

The first makes 13 random years in a temporary folder, runs all 91 checks on each, plants 27 mistakes to see that the checks find them, and leaves nothing. It takes a minute or two.
The second only makes the year. The third makes it, checks it, builds its 48 tables in x64base, and asks x64base and SQLite 106 questions. Every answer must match. The fourth, run after the third, does one recall in x64base and counts the same tubs one row at a time in Python;
`--every` does it for every batch of yogurt, in about a minute. On Linux, add `--engine <dottalkpp>` to the last two.

To do the recall yourself in x64base, from the data root: `DOTSCRIPT systems/long_tom_creamery/scripts/recall.dts`. To follow another tub, change the one number in it.

| File | What is in it |
|---|---|
| `scripts/ltc_company.py` | The facts: products, farms, stores, prices with their sources, money |
| `scripts/ltc_people.py` | The people, their skills and their pay |
| `scripts/ltc_schema.py` | The tables: the company kit's, with batches, tests, standing orders and credits |
| `scripts/generate_ltc.py` | Makes the year |
| `scripts/ltc_checks.py` | The checks, 13 random years and the planted mistakes |
| `scripts/ltc_books.py` | Writes `BOOKS.md`, checks it, or lists the entries behind one line |
| `scripts/ltc_payslip.py` | Writes `PEOPLE.md`, or shows one pay slip to someone who may see it |
| `scripts/ltc_x64base.py` | The year in x64base, and the questions |
| `scripts/recall.dts` | The recall, in x64base: three views and six questions |
| `scripts/ltc_recall.py` | The same recall counted without x64base, compared; writes `RECALL.md` |
| `scripts/ltc_guesses.py` | Writes `GUESSES.md` from the facts, or checks it |
| `recorded/` | What git keeps of a run: rows and fingerprints of each table, and the answers |

The code that runs the year is in `../company_kit`. How and why it was built: sections 35 to 39 of `docs/maintenance/lanes/pseudo_sap_erp/PSEUDO_SAP_BUILD_HISTORY_V1.md`.

## What is a guess, and what is left out

Prices of milk, honey, berries, tubs, wages, vats and the shelf rest on published figures, named beside each in the facts file. Guesses: the shelf price of honey yogurt, culture, printing on the tub, rent, power, insurance, the size of each store's order, the season, the hours
in a vat, the share lost in filling, the share that fails, how many tubs expire in a store, and how long milk and yogurt keep. How long raw milk may be held in Oregon is still to be checked.

Not here yet: money set aside for credits still to come, the counter at the plant, a cheese, a use for the whey, and the test of each milk load. All three farms get one price all year.
