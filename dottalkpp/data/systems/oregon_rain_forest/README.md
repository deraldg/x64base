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

## What is here: steps 2 and 3 of the plan, the drift boat

One business year, 2025, of one product: a 16 ft aluminum drift boat built in Medford, with a trailer.
The company also resells gear as bought: life vests, insulated bottles, canteens, dry bags, first aid kits.
It sells directly (channel 10) at the Medford counter, a Bend showroom, and boat shows and demo days, and
through an online store (channel 20), which carries only the gear.

| What happens | How |
|---|---|
| A customer orders a boat | 5 to 9 weeks ahead, for a day that follows the season table. Orders already on the books at go-live load on January 1 |
| Deposit | 30% of a boat order, paid within days. It stays a debt to the customer (account 212000) until the invoice, and no run opens before it is in |
| Options | Anchor system, oar set, storage seat. Each is a sub-item of its boat on the order (`VBAP.UEPOS`) |
| Online orders | Any day of the week. Paid in full first, then shipped by parcel with one shipping charge |
| Hulls | Welded one at a time, at a steady pace, to stock |
| Rower's seats and front benches | Batches of 10, to stock |
| Boats | One run per boat, tied to its sales order item |
| Hull numbers | Each finished boat gets one, 12 characters, and it follows the boat to its customer |
| Trailers and gear | Bought and resold, with a boat, over the counter or online |
| Parts | Bought once a week against the season and the supplier's lead time |
| Labor | Confirmed per work step, charged to the run at $35 an hour. A finished run settles its variance |
| Sales tax | By the customer's state, none in Oregon or Montana. The other rates are round samples, not tax advice |

The year runs forward from a counted opening stock. If a part is missing, the run waits, so a late
delivery makes a boat late instead of stock going below zero. That gives the class a planning question.
With 20 hulls on hand on January 1, 17 of 82 boat orders go out late, mostly in summer.
With 26 hulls it is 4 of 82. Change `OPENING_STOCK` and see.

The hull number follows the federal form (33 CFR 181.25): builder code, five-character serial without I, O
or Q, month and year built, model year. The builder code here, `0RF`, starts with a zero on purpose. It is a
placeholder, not a code assigned to any builder.

**Every weight, hour, cost, price and volume is an estimate** waiting for someone who knows the boats.
They are all in `scripts/orf_company.py`. The finished boat rolls up to $3,817.39, labor included.

## Files

| Script | Does |
|---|---|
| `orf_company.py` | The facts: parts, work steps, prices, seasons, suppliers, customers |
| `orf_schema.py` | The bicycle version's 55 tables plus 5 tables and 7 fields |
| `generate_orf.py` | Runs the year and writes the SQLite file |
| `orf_checks.py` | 42 checks: 18 from the bicycle version (3 adapted) and 24 for the boat builder |
| `orf_feeds.py`, `orf_oracle.py` | Run the bicycle version's feed and SQLSEL-against-SQLite scripts on this company |
| `run_orf.ps1` | All of it, in order |

Added fields: `STPO.AUSCH` planned offcuts, `RESB.MEINS` unit, `EKPO.PEINH` price unit (gas and rope are
priced per 100), `AFPO.KDAUF` and `AFPO.KDPOS` the sales order item a boat is built for, `VBAP.UEPOS` the
boat an option belongs to, `VBAK.VKBUR` the sales office.

Added tables: `SER05` (run), `SER01` (delivery) and `OBJK` (the numbers) for hull numbers; `TVTWT` and
`TVKBT` for the names of channels and sales offices. "Who has hull number X?" is `OBJK` -> `SER01` -> `KNA1`.

## Run (Windows, from the clone root)

    cd D:\code\ccode
    pwsh -NoProfile -File .\dottalkpp\data\systems\oregon_rain_forest\scripts\run_orf.ps1

Add `-SkipBuild` to stop after the feeds. The SQLite file is
`y2025/sqlite/s4style_erp.sqlite`: the shared scripts look for that name. Generated folders are not
committed. The same seed gives the same rows: compare `feeds_sha256` in `y2025/s4style_contract.json`.

## What was run

On Linux (cloud container, GCC build of the engine), 2026-12-25: 42 of 42 checks, also with six other
seeds; all 60 tables loaded; 31 of 31 SQLSEL answers match SQLite (`y2025/proofs/oracle_report.txt`).
**Not yet run on Windows.** The bicycle version's 55 table fingerprints were rebuilt and are unchanged.

## Simplifications, and what comes next

- Runs still open on December 31 keep their parts cost in the year's expenses. SAP would move it to work in process.
- Office salaries and overhead carry only the drift boat's share, one fifth of the whole company's plan.
- All steps of a run are confirmed on its last day.
- The shipping charge sits in the net value of an online order's first item, posted to its own revenue account.
- Tax on a boat order is charged on the invoice, not on the deposit. Card fees and returns are left out.
- Bottom coating, the fourth drift boat option in the plan, is work on the boat itself. It comes with the
  boats that have more than one build.
- The other four boats, Portland's work, the forecast tables and the app screens follow in steps 4 to 7.
- Not yet in `labtalk/registries/test_schemas.yaml`: that row measures the built DBF files, so it follows
  the owner's first Windows build and keep decision.

License: part of x64base, GPL-3.0 (root `LICENSE`).
