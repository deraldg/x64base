# Oregon Rain Forest LLC (x64base system bundle)

Status: review-needed. Started 2026-12-25 by member.ai.claude.
Purpose: a teaching company for the pseudo-SAP ERP deep dive. It is the client; PSAP, short for
PseudoSAP, a firm in Eugene, is its ERP service. **Both are fictional.**

**Not affiliated with or endorsed by SAP SE.** SAP and S/4HANA are trademarks of SAP SE. Table and
field names follow the S/4HANA objects students meet in class. The words people read for production terms
(routing, work center) are set in one place, `WORDS` in `scripts/orf_company.py`. Every row is synthetic. Customer and
supplier names are made up.

Oregon Rain Forest builds small specialty boats for Oregon's rivers, lakes, bays and ocean. The office
is in Bend, and the plants are in Medford and Portland. The bicycle company in `../s4style_erp` stays
as it is: this bundle imports its scripts and never writes to it.

**Each boat's parts, stock and build steps:** `BUILD_SHEETS.md`.
**How and why it was built, step by step:** `docs/maintenance/lanes/pseudo_sap_erp/PSEUDO_SAP_BUILD_HISTORY_V1.md`.

## What is here: steps 2 to 4 of the plan, three boats

One business year, 2025.

| Boat | Built in | Boats a year | Price | Standard cost |
|---|---|---|---|---|
| 16 ft drift boat, for rivers | Medford | 90 | $6,400 | $3,817.39 |
| 14 ft lake boat | Medford | 60 | $5,900 | $3,300.49 |
| 17 ft bay skiff, freshwater or saltwater build | Portland | 45 | $14,500 / $14,850 | $8,513.04 / $8,644.04 |

The company also resells motors, trailers and gear as bought: life vests, insulated bottles, canteens, dry
bags, first aid kits. It sells three ways:

| Channel | Who buys | Price | How it is paid |
|---|---|---|---|
| 10 Direct | Families, anglers and river guides, at the two plant counters, a Bend showroom, boat shows and demo days | List | 30% deposit on boats, goods at once |
| 20 Online | Anyone, gear only | List, plus shipping | In full when ordering |
| 30 Wholesale | Marinas and dealers, fly and tackle shops, river guides, camp and resort stores | Boats 15% below list, gear 30% | In 30 or 45 days, up to a credit limit. Some pay late |

| What happens | How |
|---|---|
| A customer orders a boat | 5 to 9 weeks ahead, for a day that follows the season table. Orders already on the books at go-live load on January 1 |
| Deposit | 30% of a boat order, paid within days. It stays a debt to the customer (account 212000) until the invoice, and no run opens before it is in |
| Options | Anchor system, oar set, storage seat, fish box, crab pot puller. Each is a sub-item of its boat on the order (`VBAP.UEPOS`) |
| Online orders | Any day of the week. Paid in full first, then shipped by parcel with one shipping charge |
| Hulls | Welded one at a time, at a steady pace, to stock |
| Seats, benches and kits | Batches of 5 or 10, to stock |
| The truck | Medford makes the benches and storage seats for both plants. A weekly truck takes them to Portland: one document, movement type 301, a line out and a line in |
| The two skiff builds | The same boat with a different kit: magnesium anodes for fresh water, aluminum anodes and stainless fasteners for salt |
| Credit | A wholesale order that would take the buyer over the limit is blocked. It goes ahead when enough older invoices are paid (`VBAK.CMGST`: A passed, B blocked, D released) |
| Boats | One run per boat, tied to its sales order item |
| Hull numbers | Each finished boat gets one, 12 characters, and it follows the boat to its customer |
| Motors, trailers and gear | Bought and resold, never built |
| Parts | Bought once a week against the season and the supplier's lead time |
| Labor | Confirmed per work step, charged to the run at $35 an hour. A finished run settles its variance |
| Sales tax | By the customer's state, none in Oregon or Montana, none on wholesale. The other rates are round samples, not tax advice |

The year runs forward from a counted opening stock. If a part is missing, the run waits, so a late
delivery makes a boat late instead of stock going below zero. That gives the class a planning question.
In this year 31 of 172 boat orders go out late. Change `OPENING_STOCK` or a credit limit and see.

The hull number follows the federal form (33 CFR 181.25): builder code, five-character serial without I, O
or Q, month and year built, model year. The builder code here, `0RF`, starts with a zero on purpose. It is a
placeholder, not a code assigned to any builder.

**Every weight, hour, cost, price and volume is an estimate** waiting for someone who knows the boats.
They are all in `scripts/orf_company.py`. The drift boat's and its trailer's prices were checked against real
ones; the trailer's purchase cost was not.

## Files

| Script | Does |
|---|---|
| `orf_company.py` | The facts: parts, work steps, prices, seasons, suppliers, customers |
| `orf_schema.py` | The bicycle version's 55 tables plus 6 tables and 8 fields |
| `generate_orf.py` | Runs the year and writes the SQLite file |
| `orf_checks.py` | 52 checks: 18 from the bicycle version (3 adapted) and 34 for the boat builder |
| `orf_feeds.py`, `orf_oracle.py` | Run the bicycle version's feed and SQLSEL-against-SQLite scripts on this company |
| `orf_sheets.py` | Writes `BUILD_SHEETS.md`: each boat's parts, stock and build steps, from `orf_company.py` |
| `run_orf.ps1` | All of it, in order |

Added fields: `STPO.AUSCH` planned offcuts, `RESB.MEINS` unit, `EKPO.PEINH` price unit (gas and rope are
priced per 100), `AFPO.KDAUF` and `AFPO.KDPOS` the sales order item a boat is built for, `VBAP.UEPOS` the
boat an option belongs to, `VBAK.VKBUR` the sales office,
`VBAK.CMGST` the credit status of an order.

Added tables: `SER05` (run), `SER01` (delivery) and `OBJK` (the numbers) for hull numbers; `TVTWT` and
`TVKBT` for the names of channels and sales offices; `UKMBP_CMS_SGM` for credit limits. "Who has hull number X?" is `OBJK` -> `SER01` -> `KNA1`.

## Run (Windows, from the clone root)

    cd D:\code\ccode
    pwsh -NoProfile -File .\dottalkpp\data\systems\oregon_rain_forest\scripts\run_orf.ps1

Add `-SkipBuild` to stop after the feeds. The SQLite file is
`y2025/sqlite/s4style_erp.sqlite`: the shared scripts look for that name. Generated folders are not
committed. The same seed gives the same rows: compare `feeds_sha256` in `y2025/s4style_contract.json`.

## What was run

On Linux (cloud container, GCC build of the engine), 2026-12-25: 52 of 52 checks, also with six other
seeds; all 61 tables loaded; 36 of 36 SQLSEL answers match SQLite (`y2025/proofs/oracle_report.txt`).
The tables were built with their CDX and LMDB indexes. Rows and indexes together load in about a second.
**Not yet run on Windows.** The bicycle version's 55 table fingerprints were rebuilt and are unchanged.

## Simplifications, and what comes next

- Runs still open on December 31 keep their parts cost in the year's expenses. SAP would move it to work in process.
- Office salaries and overhead carry only these three boats' share, 60% of the whole company's plan.
- All steps of a run are confirmed on its last day.
- The shipping charge sits in the net value of an online order's first item, posted to its own revenue account.
- Tax on a boat order is charged on the invoice, not on the deposit. Card fees and returns are left out.
- An order is worth the same to the credit check whenever it is due, and nobody can overrule a block.
- Medford's truck is not costed. A transfer moves stock value from one plant to the other and nothing else.
- Bottom coating, an option in the plan, is work on the boat itself and is left out so far.
- The jet sled, the two wooden boats, the forecast tables and the app screens follow in steps 5 to 7.
- Not yet in `labtalk/registries/test_schemas.yaml`: that row measures the built DBF files, so it follows
  the owner's first Windows build and keep decision.

License: part of x64base, GPL-3.0 (root `LICENSE`).
