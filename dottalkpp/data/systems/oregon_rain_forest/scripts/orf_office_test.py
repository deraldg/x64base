#!/usr/bin/env python3
"""Tests of orf_office.py: the year's checks still hold after each step, and a step out of turn is refused and changes nothing.

    python -I orf_office_test.py

It needs the generated year (run_orf.ps1), and works on a SQLite copy that it removes. orf_loop_test.py tests the loop
itself; gui/uidef/orf_app_test.py runs the same steps through the engine.
"""
from __future__ import annotations

import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402
import orf_loop as loop  # noqa: E402
from orf_loop_test import check, fresh, picture, receive_all, results, shapes, year_checks  # noqa: E402
from orf_office import Office  # noqa: E402


def main() -> int:
    with tempfile.TemporaryDirectory() as folder:
        path, _shop = fresh(folder, "office")
        shop = Office(loop.Sqlite(path))

        def good(name, wrong=None):
            # the year pays each bill on its last day; here the user may pay sooner
            wrong = [w for w in year_checks(path) if "each bill is paid when it is due" not in w] + (wrong or [])
            check(name, not wrong, wrong)

        def refuses(name, do):
            before = picture(shop.data)
            try:
                do()
                check(f"refused: {name}", False, "it was done")
            except loop.Refused as why:
                check(f"refused: {name} ({why})", picture(shop.data) == before, "but the data changed")

        day = shop.today()
        who, _said = shop.add_customer(day, "Testa Riverbend", "12 Alder St", "Bend", "OR", "97701")
        good("a new customer")
        refuses("the same customer again", lambda: shop.add_customer(day, "Testa Riverbend", "12 Alder St", "Bend", "OR", "97701"))
        refuses("a customer where we do not sell", lambda: shop.add_customer(day, "Testa Far", "1 A St", "Reno", "XX", "1"))
        refuses("a customer with no street", lambda: shop.add_customer(day, "Testa Far", "", "Bend", "OR", "97701"))

        # a skiff with everything on it, and a surf dory whose wood nobody has ordered
        key, said = shop.order_boat(day, "FG-BS17-S", who, trailer=True, motor=True, options=["OP-CRAB-PULL", "OP-SEAT-BOX"],
                                    gear=[("TG-VEST", 3), ("TG-CANTEEN", 2)])
        good("an order with a trailer, a motor, options and gear", [] if len(shop.order(key)["lines"]) == 7 else said)
        refuses("a motor for a drift boat", lambda: shop.order_boat(day, "FG-DB16", who, motor=True))
        refuses("a crab puller on a drift boat", lambda: shop.order_boat(day, "FG-DB16", who, options=["OP-CRAB-PULL"]))
        refuses("half a vest", lambda: shop.order_boat(day, "FG-DB16", who, gear=[("TG-VEST", 0.5)]))
        refuses("the online store as the place of a direct order", lambda: shop.order_boat(day, "FG-DB16", who, outlet="WEB"))
        shop.collect_deposit(day, key)
        for part, qty in ((p, q) for (p, w), q in list(shop.needs(shop.order(key))[0].items()) if p in co.SENT_TO_PORTLAND):
            shop.send_truck(day, [(part, int(qty))])
        good("the truck")
        refuses("aluminum on the truck", lambda: shop.send_truck(day, [("RM-AL-PLATE", 1)]))
        refuses("more benches than there are", lambda: shop.send_truck(day, [("SF-BENCH-FRT", 999)]))
        receive_all(shop)
        dory, _said = shop.order_boat(day, "FG-SD20", who, options=["OP-OARS", "OP-FISH-BOX"])
        numbers, said = shop.buy_missing(day, dory)
        good(f"what a surf dory misses is bought, on {len(numbers)} purchases")
        refuses("buying it again", lambda: shop.buy_missing(day, dory))
        refuses("a bill for a purchase on its way", lambda: shop.take_bill(day, numbers[0]))
        bills = []
        for number in numbers:
            shop.receive(day, number)
            bills.append(shop.take_bill(day, number)[0])
        good("the purchases arrive and their bills are in")
        refuses("a second bill", lambda: shop.take_bill(day, numbers[0]))
        for bill in bills:
            shop.pay_bill(day, bill)
        good("the bills are paid")
        told = shop.check_parts(day, dory)
        check("and then every part of the dory is there", told[-1].startswith("Every part is there"), told)
        refuses("paying twice", lambda: shop.pay_bill(day, bills[0]))
        shop.open_traveler(day, key)
        run = shop.order(key)["runs"][0][0]
        for _ in shop.steps(run):
            shop.work_run(shop.today(), run)
        refuses("a step after the last one", lambda: shop.work_run(day, run))
        for step in (shop.deliver, shop.invoice, shop.collect):
            step(shop.today(), key)
        good("the skiff is built, delivered and paid")

        # for the shelf
        for part, plant, qty in (("SF-DB16-HULL", co.MEDFORD, 1), ("SF-SEAT-ROW", co.MEDFORD, 3), ("SF-KIT-SALT", co.PORTLAND, 2)):
            before = shop.part(part, plant)["shelf"]
            shop.make(day, part, plant, qty)
            run = shop.ask("SELECT MAX(RUN) FROM RUNS")[0][0]
            for _ in shop.steps(run):
                shop.work_run(shop.today(), run)
            now = shop.part(part, plant)["shelf"]
            good(f"{qty} {part} made for the shelf", [] if now == before + qty else [f"{before} -> {now}"])
        refuses("a boat for the shelf", lambda: shop.make(day, "FG-DB16", co.MEDFORD))
        refuses("making what we buy", lambda: shop.make(day, "RM-EYE", co.MEDFORD))
        refuses("a skiff hull in Medford", lambda: shop.make(day, "SF-BS17-HULL", co.MEDFORD))

        known = {}
        for (_n, *kind), lines in shapes(shop.data.conn, "ORFGEN").items():
            known.setdefault(tuple(kind), []).append({(a, s): has for a, s, has in lines})
        odd = [(kind, number) for (number, *kind), lines in shapes(shop.data.conn, "ORFLOOP").items()
               if not any(all((a, s) in k and has == k[a, s] for a, s, has in lines) for k in known.get(tuple(kind), []))]
        check("its entries use the accounts, sides and links of the year's entries", not odd, odd[:3])
        shop.data.conn.close()
    print(f"{sum(results)}/{len(results)} tests pass")
    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
