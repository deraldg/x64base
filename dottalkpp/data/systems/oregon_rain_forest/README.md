# Oregon Rain Forest LLC (x64base system bundle)

Status: review-needed. Started 2026-12-25 by member.ai.claude.
Purpose: a teaching company for the pseudo-SAP ERP deep dive. It is the client; PSAP, short for
PseudoSAP, a firm in Eugene, is its ERP service. **Both are fictional.**

**Not affiliated with or endorsed by SAP SE.** SAP and S/4HANA are trademarks of SAP SE. Table and
field names follow the S/4HANA objects students meet in class; every row is synthetic. Customer and
supplier names are made up.

Oregon Rain Forest builds small specialty boats for Oregon's rivers, lakes, bays and ocean. The office
is in Bend, and the plants are in Medford and Portland. The bicycle company in `../s4style_erp` stays
as it is: this bundle imports its scripts and never writes to it.

## What is here: step 2 of the plan, the drift boat

One business year, 2025, of one product: a 16 ft aluminum drift boat built in Medford, with a trailer.
The company also resells gear as bought: life vests, insulated bottles, canteens, dry bags, first aid kits.

| What happens | How |
|---|---|
| A customer orders a boat | 5 to 9 weeks ahead, for a day that follows the season table. Orders already on the books at go-live load on January 1 |
| Hulls | Welded one at a time, at a steady pace, to stock |
| Rower's seats and front benches | Batches of 10, to stock |
| Boats | One run per boat, tied to its sales order item |
| Trailers and gear | Bought and resold. Gear also sells over the counter in Medford |
| Parts | Bought once a week against the season and the supplier's lead time |
| Labor | Confirmed per work step, charged to the run at $35 an hour. A finished run settles its variance |
| Sales tax | By the customer's state, none in Oregon. The other rates are round samples, not tax advice |

The year runs forward from a counted opening stock. If a part is missing, the run waits, so a late
delivery makes a boat late instead of stock going below zero. That gives the class a planning question.
With 20 hulls on hand on January 1, 13 of 80 boat orders go out late, mostly in early summer.
With 24 hulls it is 7 of 81. Change `OPENING_STOCK` and see.

**Every weight, hour, cost, price and volume is an estimate** waiting for someone who knows the boats.
They are all in `scripts/orf_company.py`. The finished boat rolls up to $3,817.39, labor included.

## Files

| Script | Does |
|---|---|
| `orf_company.py` | The facts: parts, work steps, prices, seasons, suppliers, customers |
| `orf_schema.py` | The bicycle version's 55 tables plus 5 fields |
| `generate_orf.py` | Runs the year and writes the SQLite file |
| `orf_checks.py` | 32 checks: 18 from the bicycle version (2 adapted) and 14 for the boat builder |
| `orf_feeds.py`, `orf_oracle.py` | Run the bicycle version's feed and SQLSEL-against-SQLite scripts on this company |
| `run_orf.ps1` | All of it, in order |

Added fields: `STPO.AUSCH` planned offcuts, `RESB.MEINS` unit, `EKPO.PEINH` price unit (gas and rope are
priced per 100), `AFPO.KDAUF` and `AFPO.KDPOS` the sales order item a boat is built for.

## Run (Windows, from the clone root)

    cd D:\code\ccode
    pwsh -NoProfile -File .\dottalkpp\data\systems\oregon_rain_forest\scripts\run_orf.ps1

Add `-SkipBuild` to stop after the feeds. The SQLite file is
`y2025/sqlite/s4style_erp.sqlite`: the shared scripts look for that name. Generated folders are not
committed. The same seed gives the same rows: compare `feeds_sha256` in `y2025/s4style_contract.json`.

## What was run

On Linux (cloud container, GCC build of the engine), 2026-12-25: 32 of 32 checks, also with six other
seeds; all 55 tables loaded; 27 of 27 SQLSEL answers match SQLite (`y2025/proofs/oracle_report.txt`).
**Not yet run on Windows.** The bicycle version's 55 table fingerprints were rebuilt and are unchanged.

## Simplifications, and what comes next

- Runs still open on December 31 keep their parts cost in the year's expenses. SAP would move it to work in process.
- Office salaries and overhead carry only the drift boat's share, one fifth of the whole company's plan.
- All steps of a run are confirmed on its last day.
- Customers pay the whole price at delivery. The 30% deposit, options and hull numbers are step 3.
- The other four boats, Portland's work, the forecast tables and the app screens follow in steps 4 to 7.
- Not yet in `labtalk/registries/test_schemas.yaml`: that row measures the built DBF files, so it follows
  the owner's first Windows build and keep decision.

License: part of x64base, GPL-3.0 (root `LICENSE`).
