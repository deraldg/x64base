# Long Tom Creamery (a sample company, in progress)

Status: review-needed. Started 2026-12-26 by Claude (Anthropic), for the owner.
Purpose: a teaching company for goods that spoil. It is the client; PSAP (PseudoSAP), a firm in Eugene, is its ERP service. **Both are fictional.**

**Not affiliated with or endorsed by SAP SE, or by any real creamery.** Every row is made up, and no person, farm or store here is based on a real one.

A small yogurt creamery in Veneta, near Eugene, named for the Long Tom River. Three farms, 14 people, one truck and 20 stores, cafes and school kitchens. So far it makes one thing: plain organic whole-milk
yogurt in a 32-ounce tub. It teaches what the boats can't: milk that comes whether or not anyone ordered, yogurt that must be sent within two weeks, and one batch that may be bad.

## One year, 2025

| What happens | How |
|---|---|
| Milk comes | Three farms, Monday, Wednesday and Friday. Monday's pickup has the weekend's milk in it |
| Yogurt is made | A vat of 1,400 tubs, whenever there is milk for one. No order is needed |
| Some is lost | 0.5 to 2.5% of a vat, in filling |
| It waits for the lab | Two workdays. About one batch in a hundred fails, and all of it is thrown out |
| Stores order | The same day each week, about the same number, called in two workdays before |
| The truck goes | Oldest batch first, in cases of six. If there isn't enough, the store gets what there is, and the rest is dropped |
| Stores pay | In 15 or 30 days, and some pay late |

In the recorded year (seed 1959) it sold 490,620 tubs for $1,951,517, threw out 12,213, and **lost $12,847**. Over 13 random years the result runs from a loss of $31,884 to a profit of $124. That is left as it is on purpose: the
company has one product, and what it wastes decides whether it lives. Changing that is work for a lesson.

## Run it

The first two need Python 3.12 and nothing else; the third also needs a built `dottalkpp`. The year goes into `y2025/`, which git ignores.

    cd D:\code\ccode
    $py12 = Join-Path (git rev-parse --show-toplevel) '.venv312\Scripts\python.exe'
    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\ltc_checks.py
    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\generate_ltc.py --out .\dottalkpp\data\systems\long_tom_creamery\y2025

    & $py12 -I .\dottalkpp\data\systems\long_tom_creamery\scripts\ltc_x64base.py

The first makes 13 random years in a temporary folder, runs all 86 checks on each, plants 19 mistakes to see that the checks find them, and leaves nothing. It takes a minute or two.
The second only makes the year. The third makes it, checks it, builds its 47 tables in x64base, and asks x64base and SQLite 99 questions. Every answer must match. On Linux, add `--engine <dottalkpp>`.

| File | What is in it |
|---|---|
| `scripts/ltc_company.py` | The facts: products, farms, stores, prices with their sources, money |
| `scripts/ltc_people.py` | The people, their skills and their pay |
| `scripts/ltc_schema.py` | The tables: the company kit's, with batches, tests and standing orders |
| `scripts/generate_ltc.py` | Makes the year |
| `scripts/ltc_checks.py` | The checks, 13 random years and the planted mistakes |
| `scripts/ltc_x64base.py` | The year in x64base, and the questions |
| `recorded/` | What git keeps of a run: rows and fingerprints of each table, and the answers |

The code that runs the year is in `../company_kit`. How and why it was built: sections 35 and 36 of `docs/maintenance/lanes/pseudo_sap_erp/PSEUDO_SAP_BUILD_HISTORY_V1.md`.

## What is a guess, and what is left out

Prices of milk, tubs, wages, vats and the shelf rest on published figures, named beside each in the facts file. Guesses: culture, printing on the tub, rent, power, insurance, the size of each store's order, the season, the hours
in a vat, the share lost in filling, the share that fails, and how long milk and yogurt keep. How long raw milk may be held in Oregon is still to be checked.

Not here yet: credits for tubs that expire on a store's shelf, the counter at the plant, the recall, other products, and the test of each milk load. All three farms get one price all year.
