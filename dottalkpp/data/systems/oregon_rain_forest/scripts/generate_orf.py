#!/usr/bin/env python3
"""Generate one business year of Oregon Rain Forest LLC (SQLite carrier): six boats, two plants.

Deterministic: the same --seed always gives the same rows. Python standard library only.

    python -I generate_orf.py --out <bundle>/y2025

Writes <out>/sqlite/s4style_erp.sqlite: the file name the shared pseudo-SAP feed and oracle
scripts look for. The company's facts are in orf_company.py and orf_people.py, the tables in orf_schema.py, and the code that
runs the year in company_kit/generate.py.

How it differs from the bicycle generator: the year runs forward, one workday at a time, from
a counted opening stock. A run starts only when its parts are on the shelf, so a late delivery
makes a boat late instead of stock going below zero.
  * hulls are welded one at a time, at a steady pace, to stock;
  * seats, benches and kits are made in batches, to stock, when the shelf runs low;
  * Medford makes the seats and benches for both plants, and a weekly truck takes them to Portland;
  * each boat is built for one sales order item (AFPO.KDAUF, KDPOS);
  * parts and trading goods are bought once a week, against the season and the supplier's lead time;
  * life vests, bottles and other gear are resold as bought: with a boat, or over the counter;
  * a boat order carries its options as sub-items (VBAP.UEPOS) and a 30% deposit, which stays a debt
    to the customer until the invoice; no run opens before the deposit is in;
  * online orders are paid in full first, then shipped by parcel;
  * wholesale orders get a trade price and 30 or 45 days to pay. An order that would take the customer over
    the credit limit is blocked, and goes ahead once enough of the older invoices are paid;
  * every finished boat gets its hull number, which follows it to the customer;
  * labor is posted to the run, and each finished run settles its variance;
  * a run still open at a month end is put on the books as an unfinished boat, and taken off when it is done;
  * sales tax is paid over to each state when that state wants it;
  * equipment wears out month by month, a bank loan is paid back with interest, PSAP gets its fee, and part of each
    boat's price is set aside for warranty repairs;
  * Oregon's business tax is worked out on the last day, and owed until April;
  * pay comes from time cards and rates, twice a month (company_kit/pay.py).

Fictional company. Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks
of SAP SE.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402
import orf_people  # noqa: E402
from orf_schema import T  # noqa: E402  (also puts the kit and the bicycle scripts on the path)
from company_kit.generate import DIRECT, make_year  # noqa: E402, F401
from company_kit.workdays import Calendar  # noqa: E402, F401


def main() -> int:
    return make_year(co, orf_people, T, "generate_orf.py")


if __name__ == "__main__":
    raise SystemExit(main())
