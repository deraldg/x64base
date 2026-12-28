#!/usr/bin/env python3
"""Tests of ltc_office.py: the year's checks still hold after each step, and a step out of turn is refused and changes nothing.

    python -I ltc_office_test.py            about 80 seconds, most of it the year's checks, 16 times

It makes the year in a temporary folder and works on that SQLite file. gui/uidef/ltc_app_test.py runs the same steps through the engine.
"""
from __future__ import annotations

import contextlib
import datetime as dt
import io
import sqlite3
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import generate_ltc  # noqa: E402
import ltc_checks  # noqa: E402
import ltc_company as co  # noqa: E402
import ltc_recall  # noqa: E402
from ltc_office import Dairy, key10  # noqa: E402
from company_kit.steps import Refused, Sqlite, as_day  # noqa: E402

# What the year does by its own rules and a person may do otherwise: open a vat later or of another kind, pay a bill sooner, let the milk truck come twice
THEIR_CHOICE = ("a run was never put off", "of the goods that share a main input", "every pickup came on its day", "each bill is paid when it is due")
TO_LOAD = "nobody gets less than they ordered while"         # true again when today's trucks are loaded
results = []


def check(name, ok, wrong=""):
    results.append(bool(ok))
    print(("PASS  " if ok else "FAIL  ") + name + ("" if ok or not wrong else f": {wrong}"))


def picture(data):
    return {t: data.ask(f"SELECT * FROM {t}") for t in ("ORDERS", "MOVES", "ENTRIES", "STOCK", "TESTS", "RUNS", "PURCH_LINES", "CREDITS")}


def main() -> int:
    with tempfile.TemporaryDirectory() as folder:
        with contextlib.redirect_stdout(io.StringIO()):
            generate_ltc.main(["--out", folder])
        path = Path(folder) / "sqlite" / "s4style_erp.sqlite"
        shop = Dairy(Sqlite(path))
        one = lambda sql: shop.ask(sql)[0][0]  # noqa: E731
        at_first = {name for name, n in ltc_checks.ask(path) if n}
        check("the year is right before the first step", not at_first, at_first)

        def good(name, wrong=(), but=()):
            """but: a check that has to wait until the day is over"""
            bad = [q for q, n in ltc_checks.ask(path) if n and not q.startswith((*THEIR_CHOICE, *but))]
            check(name, not bad and not wrong, [*bad, *wrong])

        def refuses(name, do, because=""):
            before = picture(shop.data)
            try:
                do()
                check(f"refused: {name}", False, "it was done")
            except Refused as why:
                check(f"refused: {name} ({why})", picture(shop.data) == before and because in str(why), "but the data changed, or for another reason")

        # Friday, January 2, 2026: the first day after the year
        day = shop.today()
        check("the first open day is January 2, 2026", day == dt.date(2026, 1, 2), day)
        waiting = [r[0] for r in shop.ask("SELECT BATCH FROM TESTS WHERE ANSWERED IS NULL ORDER BY BATCH")]
        refuses("a lab answer for a batch without a sample", lambda: shop.lab(day, 1, True))
        for batch in waiting[1:]:
            shop.lab(day, batch, True)
        good(f"the lab passes {len(waiting) - 1} batches", but=[TO_LOAD])
        refuses("a second answer", lambda: shop.lab(day, waiting[1], False), "already")
        shop.lab(day, waiting[0], False)
        left = float(one(f"SELECT SUM(QTY) FROM MOVES WHERE BATCH = '{waiting[0]}'"))
        good("a batch that failed is thrown out whole", [] if abs(left) < 0.0005 else [left], but=[TO_LOAD])

        farms = [r[0] for r in shop.ask(f"SELECT SUPPLIER FROM OFFERS WHERE PART = '{co.MILK}' ORDER BY SUPPLIER")]
        for farm in farms:
            shop.milk_in(day, farm)
        good("the three farms' milk comes in, as it was asked for", but=[TO_LOAD])
        refuses("milk from the packaging company", lambda: shop.milk_in(day, one(f"SELECT SUPPLIER FROM OFFERS WHERE PART = '{co.TUB}'")))

        # the two vats the year left open, and one of ours
        for run in [r[0] for r in shop.ask("SELECT DISTINCT RUN FROM RUN_STEPS WHERE REPORT IS NULL ORDER BY RUN")]:
            while (left := [s for s in shop.steps(run) if s[5] is None]):
                if len(left) > 1 and len(left) == len(shop.steps(run)):
                    refuses("counting what was lost before the last step", lambda r=run: shop.work_run(day, r, lost=5))
                shop.work_run(day, run, lost=round(float(shop.run_of(run)[0]) / 100) if len(left) == 1 else 0)
            good(f"vat sheet {int(run)} is finished: {shop.run_of(run)[1]}, 1% lost", but=[TO_LOAD])
        refuses("a vat of milk", lambda: shop.start_vat(day, co.MILK))
        made = 0
        try:
            while made < 20:
                shop.start_vat(day, co.YOGURT)
                made += 1
        except Refused as why:
            check(f"plain yogurt goes in {made} more vats, and then there is not enough milk ({why})", made and "raw" in str(why), why)
        good("the open vat sheets have promised their milk", but=[TO_LOAD])

        # orders: Friday's are waiting to be loaded
        ready = [r[0] for r in shop.ask(f"SELECT SALESORDER FROM ORDERS WHERE WANTED = '{day}' ORDER BY SALESORDER")]
        refuses("an invoice before the truck left", lambda: shop.invoice(day, ready[0]))
        said = [shop.load(day, order) for order in ready]
        good(f"{len(ready)} trucks' worth of orders is loaded")
        check("a store hears what it does not get", any("dropped" in line for lines in said for line in lines))
        refuses("loading one twice", lambda: shop.load(day, ready[0]), "left already")
        for order in ready:
            shop.invoice(day, order)
        good("their invoices ask for what was sent")
        refuses("a second invoice", lambda: shop.invoice(day, ready[0]))
        shop.collect(day, ready[0])
        good("the first store pays")
        refuses("paying twice", lambda: shop.collect(day, ready[0]), "already paid")
        refuses("loading an order the year dropped", lambda: shop.load(day, one("SELECT MAX(SALESORDER) FROM ORDERS WHERE CREDIT = 'BLOCKED'")), "dropped")

        # new orders
        store = one("SELECT CUSTOMER FROM CUSTOMERS WHERE NAME = 'Lantern Cafe'")
        usual, said = shop.take_order(day, store)
        good("a cafe's standing order, for the season", [] if one(f"SELECT STANDING FROM ORDERS WHERE SALESORDER = '{usual}'") else said)
        again, _said = shop.take_order(day, store)
        weeks = [as_day(one(f"SELECT WANTED FROM ORDERS WHERE SALESORDER = '{k}'")) for k in (usual, again)]
        check("the next one is for the week after", (weeks[1] - weeks[0]).days == 7, weeks)
        refuses("five tubs", lambda: shop.take_order(day, store, [(co.YOGURT, 5)]), "cases")
        refuses("milk for a cafe", lambda: shop.take_order(day, store, [(co.MILK, 60)]), "no price")
        refuses("a Sunday", lambda: shop.take_order(day, store, [(co.YOGURT, 6)], dt.date(2026, 1, 11)))
        big, said = shop.take_order(day, store, [(co.YOGURT, 1200)])
        good("an order over what we agreed is written down and blocked", [] if "BLOCKED" in said[-2] else said)
        refuses("loading it", lambda: shop.load(day, big), "pay something first")

        # tubs that expired in a store: an order of November, a customer with an unpaid invoice
        def old(part, more=""):
            return shop.ask("SELECT o.SALESORDER, l.QTY FROM ORDERS o JOIN MOVES l ON l.SALESORDER = o.SALESORDER AND l.PART = '" + part + "' JOIN CUSTOMERS c ON c.CUSTOMER = o.CUSTOMER "
                            "WHERE o.WANTED BETWEEN '2025-11-20' AND '2025-12-02' AND c.KIND = 'GROCER' AND NOT EXISTS (SELECT 1 FROM CREDITS k WHERE k.SALESORDER = o.SALESORDER)" + more)[0]
        order, qty = old(co.YOGURT)
        few = max(1, int(-float(qty) * 0.03))
        shop.credit(day, order, co.YOGURT, few)
        good(f"credit for {few} tubs that expired")
        refuses("the same credit twice", lambda: shop.credit(day, order, co.YOGURT, few), "already")
        refuses("credit for what left today", lambda: shop.credit(day, ready[0], co.YOGURT, 1))
        refuses("credit for more than they got", lambda: shop.credit(day, old(co.HONEY_TUB)[0], co.HONEY_TUB, 99_999), "expired")

        # buying, and then two weeks go by: each morning the lab answers and what is too old goes
        refuses("throwing out what is still good", lambda: shop.throw_out(day), "nothing is past")
        numbers, _said = shop.buy(day, co.PLANT, [(co.TUB, 8000), (co.CULTURE, 10)])
        thrown = []
        while (day := shop.cal.add(day, 1)) <= dt.date(2026, 1, 20):
            for batch, taken in shop.ask("SELECT BATCH, TAKEN FROM TESTS WHERE ANSWERED IS NULL"):
                if shop.cal.add(as_day(taken), 2) == day:
                    shop.lab(day, batch, True)
            with contextlib.suppress(Refused):
                thrown += shop.throw_out(day)
        good(f"two weeks go by, and {sum(x.startswith('Thrown out') for x in thrown)} times something is past its day and thrown out", but=[TO_LOAD])
        day = shop.today()
        shop.receive(day, numbers[0])
        bill, _said = shop.take_bill(day, numbers[0])
        shop.pay_bill(day, bill)
        good("tubs ordered on January 2 arrive, are billed and paid", but=[TO_LOAD])
        shop.milk_in(shop.today(), farms[0], 1234)
        weighed = shop.ask("SELECT QTY, DAY FROM MOVES WHERE KIND = 'BOUGHT' ORDER BY MOVE DESC LIMIT 1")[0]
        shop.milk_in(shop.today(), farms[0])
        good(f"a pickup is weighed at {float(weighed[0]):,.0f} pounds, and the farm's next one is the usual", [] if float(weighed[0]) == 1234 else weighed, but=[TO_LOAD])

        # the recall, against the plain count of ltc_recall.py
        conn = sqlite3.connect(path)
        year, wrong, tubs = ltc_recall.Year(conn), [], [r[0] for r in shop.ask("SELECT BATCH FROM MOVES WHERE KIND = 'BUILT' ORDER BY BATCH")][5::23]
        for tub in tubs:
            got, (_tub, milk, batches, stores, _off, _all) = shop.recall(tub), year.recall(tub)
            if ([key10(b[0]) for b in got["batches"]], round(sum(s[4] for s in got["stores"])), {s[0] for s in got["stores"]}) != ([b[0] for b in batches], round(sum(s[6] for s in stores)), {s[1] for s in stores}):
                wrong.append(tub)
        conn.close()
        check(f"the recall finds the same batches, stores and tubs as a plain count, for {len(tubs)} tubs", not wrong, wrong)
        refuses("a recall from a batch of milk", lambda: shop.recall(one("SELECT MIN(BATCH) FROM MOVES WHERE KIND = 'BOUGHT'")))
        shop.data.close()  # Windows does not delete a file that is still open
    print(f"{sum(results)}/{len(results)} tests pass")
    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
