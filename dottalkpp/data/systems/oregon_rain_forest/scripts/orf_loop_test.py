#!/usr/bin/env python3
"""Tests of the loop in orf_loop.py: right after every step, refused when it should be, and the same in the engine.

    python -I orf_loop_test.py                      on SQLite copies only
    python -I orf_loop_test.py --engine <program>   also through dottalkpp, compared with SQLite table by table

It needs the generated year (run_orf.ps1). It works on copies and removes them.
"""
from __future__ import annotations

import argparse
import contextlib
import datetime as dt
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402
import orf_loop as loop  # noqa: E402
from orf_schema import T  # noqa: E402

YEAR = loop.BUNDLE / "y2025"
HERE = Path(__file__).resolve().parent
results = []
opened = []


def check(name, good, detail=""):
    results.append(good)
    print(f"{'PASS' if good else 'FAIL'}  {name}" + (f"  {detail}" if detail and not good else ""))


@contextlib.contextmanager
def scratch():
    """A folder for the copies. They are closed before it goes: Windows does not delete a file that is still open."""
    with tempfile.TemporaryDirectory() as folder:
        try:
            yield folder
        finally:
            while opened:
                opened.pop().close()


def fresh(folder, name):
    path = Path(folder) / f"{name}.sqlite"
    shutil.copy(YEAR / "sqlite" / "s4style_erp.sqlite", path)
    opened.append(loop.Sqlite(path))
    return path, loop.Shop(opened[-1])


def on_the_way(shop, part=None):
    """The year's purchases that have not arrived yet, or the ones that bring a part to Medford."""
    rows = shop.ask("SELECT h.PURCHASE, l.PART, h.PLANT FROM PURCH_LINES AS l JOIN PURCHASES AS h ON h.PURCHASE = l.PURCHASE "
                    "WHERE h.ORDERED IS NOT NULL AND NOT EXISTS (SELECT m.MOVE FROM MOVES AS m WHERE m.PURCHASE = l.PURCHASE "
                    "AND m.PURCH_LINE = l.LINE)")
    return sorted({n for n, m, w in rows if part is None or (m, w) == (part, co.MEDFORD)})


def receive_all(shop):
    for number in on_the_way(shop):
        shop.receive(shop.today(), number)


def plain(value, kind):
    """One value, the same whichever side it came from."""
    if value is None:
        return None
    if kind[0] in "NI":
        return round(float(value), 3)
    return str(value).replace("-", "") if kind == "D" else str(value)


def picture(data):
    """Every table, as sorted rows."""
    out = {}
    for table, t in T.items():
        rows = data.ask(f"SELECT {', '.join(c[0] for c in t['cols'])} FROM {table}")
        out[table] = sorted((tuple(plain(v, c[1]) for v, c in zip(r, t["cols"])) for r in rows), key=repr)
    return out


def year_checks(path):
    done = subprocess.run([sys.executable, "-I", str(HERE / "orf_checks.py"), str(path)], capture_output=True, text=True)
    return [line for line in done.stdout.splitlines() if line.startswith("FAIL")] + done.stderr.splitlines()[-1:]


def shapes(conn, made_by):
    """What the entries look like: kind, and for each account its side and the links it carries."""
    links = ("COSTCENTER", "RUN", "PART", "PLANT", "SALESORDER")
    out = {}
    for number, kind, sourced, account, side, *has in conn.execute(
            "SELECT e.ENTRY, e.KIND, e.SOURCE IS NOT NULL, l.ACCOUNT, l.AMOUNT < 0, " + ", ".join(f"l.{x} IS NOT NULL" for x in links)
            + " FROM ENTRIES e JOIN ENTRY_LINES l USING (ENTRY) WHERE e.MADE_BY = ?", [made_by]):
        out.setdefault((number, kind, sourced), set()).add((account, side, frozenset(x for x, h in zip(links, has) if h)))
    return out


def on_sqlite(folder):
    # two boats, each on its own copy, with and without sales tax
    bank = "SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT = '110000'"
    for boat, state in (("FG-DB16", "OR"), ("FG-LB14", "WA")):
        path, shop = fresh(folder, boat)
        customer = shop.ask(f"SELECT MIN(CUSTOMER) FROM CUSTOMERS WHERE KIND IN ('FAMILY', 'GUIDE') AND STATE = '{state}'")[0][0]
        before = shop.ask(bank)[0][0]
        for n, (step, _said) in enumerate(loop.demo(shop, shop.today(), boat, customer), 1):
            wrong = year_checks(path)
            check(f"{boat}: every check of the year holds after step {n}, {step}", not wrong, wrong)
        price = co.PRICES[boat] * (1 + (co.TAX_PERCENT[state]) / 100)
        check(f"{boat}: the bank went up by its price, with tax if there is any", abs(shop.ask(bank)[0][0] - before - price) < 0.005)
        conn = sqlite3.connect(path)
        known = {}
        for (_n, *kind), lines in shapes(conn, "ORFGEN").items():
            known.setdefault(tuple(kind), []).append({(a, s): has for a, s, has in lines})
        odd = []
        for (number, *kind), lines in shapes(conn, "ORFLOOP").items():
            mine = {(a, s): has for a, s, has in lines}
            if not any(set(mine) <= set(k) and all(mine[x] == k[x] for x in mine) for k in known.get(tuple(kind), [])):
                odd.append((kind, number, mine))
        conn.close()
        check(f"{boat}: its entries use the accounts, sides and links of the year's entries", not odd, odd[:2])

    # a step out of turn is refused and changes nothing
    _path, shop = fresh(folder, "refused")
    day = shop.today()

    def refuses(name, do):
        before = picture(shop.data)
        try:
            do()
            check(f"refused: {name}", False, "it was done")
        except loop.Refused as why:
            check(f"refused: {name} ({why})", picture(shop.data) == before, "but the data changed")

    refuses("an order for something we do not build", lambda: shop.take_order(day, "TG-VEST"))
    refuses("an unknown customer", lambda: shop.take_order(day, "FG-DB16", "999"))
    refuses("a boat wanted yesterday", lambda: shop.take_order(day, "FG-DB16", None, day - dt.timedelta(1)))
    refuses("an entry dated in a closed year", lambda: shop.today(dt.date(2025, 6, 2)))
    refuses("an entry on a Sunday", lambda: shop.today(dt.date(2026, 1, 4)))
    refuses("an order that does not exist", lambda: shop.collect_deposit(day, 99999))
    online = shop.ask("SELECT MAX(o.SALESORDER) FROM ORDERS AS o JOIN OUTLETS AS t ON t.OUTLET = o.OUTLET WHERE t.CHANNEL = 'ONLINE'")[0][0]
    refuses("an online order", lambda: shop.collect_deposit(day, online))
    number = on_the_way(shop)[0]
    shop.receive(day, number)
    refuses("a purchase that already arrived", lambda: shop.receive(day, number))
    waiting = on_the_way(shop)[-1]
    conn = sqlite3.connect(_path)
    ordered = conn.execute("SELECT ORDERED FROM PURCHASES WHERE PURCHASE = ?", (waiting,)).fetchone()
    conn.execute("UPDATE PURCHASES SET ORDERED = NULL WHERE PURCHASE = ?", (waiting,))
    conn.commit()
    refuses("a purchase that was asked for but not ordered", lambda: shop.receive(day, waiting))
    conn.execute("UPDATE PURCHASES SET ORDERED = ? WHERE PURCHASE = ?", (*ordered, waiting))
    conn.commit()
    conn.close()
    key, _said = shop.take_order(day, "FG-DB16")
    turn = {"open": loop.Shop.open_traveler, "work": loop.Shop.work, "deliver": loop.Shop.deliver, "invoice": loop.Shop.invoice,
            "collect": loop.Shop.collect}
    for name, step in turn.items():
        refuses(f"{name} before the deposit", lambda step=step: step(shop, day, key))
    shop.collect_deposit(day, key)
    refuses("a second deposit", lambda: shop.collect_deposit(day, key))
    shop.open_traveler(day, key)
    refuses("a second traveler", lambda: shop.open_traveler(day, key))
    refuses("a step that takes no time", lambda: shop.work(day, key, 0))
    refuses("someone from the other plant", lambda: shop.work(day, key, None, "P11"))
    refuses("someone who was never trained for it", lambda: shop.work(day, key, None, "P07"))
    refuses("someone who has left", lambda: shop.work(day, key, None, "P13"))
    shop.work(day, key)
    refuses("deliver a half-built boat", lambda: shop.deliver(day, key))
    kept = shop.part("RM-OARLOCK", co.MEDFORD)["shelf"]
    shop.data.conn.execute("UPDATE STOCK SET ON_HAND = 1 WHERE PART = 'RM-OARLOCK'")
    refuses("a step with a part missing", lambda: shop.work(day, key))
    shop.data.conn.execute("UPDATE STOCK SET ON_HAND = ? WHERE PART = 'RM-OARLOCK'", [kept])
    shop.work(day, key, None, "P08")
    refuses("a final inspection by the person who fitted the boat", lambda: shop.work(day, key, None, "P08"))
    shop.work(day, key)
    refuses("a step after the last one", lambda: shop.work(day, key))
    refuses("an invoice before delivery", lambda: shop.invoice(day, key))
    shop.deliver(day, key)
    refuses("a second delivery", lambda: shop.deliver(day, key))
    shop.invoice(day, key)
    refuses("a second invoice", lambda: shop.invoice(day, key))
    shop.collect(day, key)
    refuses("a second payment", lambda: shop.collect(day, key))

    # direct orders the year left open go on where they stand, one of them for a wooden boat
    path, shop = fresh(folder, "left_open")
    receive_all(shop)
    left = [r[0] for r in shop.ask("SELECT r.SALESORDER FROM RUNS r JOIN RUN_STEPS s USING (RUN) JOIN ORDERS o USING (SALESORDER) JOIN OUTLETS t USING (OUTLET) "
                                   "WHERE t.CHANNEL = 'DIRECT' "
                                   "AND s.REPORT IS NULL GROUP BY 1 ORDER BY 1")]
    built = {r[0] for r in shop.ask("SELECT b.PART FROM RUNS r JOIN BOMS b USING (BOM) JOIN RUN_STEPS s USING (RUN) WHERE s.REPORT IS NULL")}
    check("the year leaves a wooden boat open", bool(built & set(co.WOODEN)), built)
    for order in left:
        for step in [loop.Shop.work] * len(shop.steps(shop.order(order)["runs"][0][0])) + [
                loop.Shop.deliver, loop.Shop.invoice, loop.Shop.collect]:
            step(shop, shop.today(), order)
        wrong = year_checks(path)
        check(f"order {int(order)}, open at the end of the year, is built, delivered and paid", not wrong, wrong)

    # purchases arrive
    path, shop = fresh(folder, "arrive")
    receive_all(shop)
    wrong = year_checks(path)
    check("every check of the year holds after the purchases on the way arrive", not wrong and not on_the_way(shop), wrong)

    # a part runs out: the shop is told which purchase brings it, and can go on when that arrives
    path, shop = fresh(folder, "missing")
    part = next(p for p, *_ in co.MADE["FG-DB16"][4] if on_the_way(shop, p))
    text, number = shop.part(part, co.MEDFORD)["text"], on_the_way(shop, part)[0]
    shop.data.conn.execute("UPDATE STOCK SET ON_HAND = 0 WHERE PART = ? AND PLANT = ?", (part, co.MEDFORD))
    key, _said = shop.take_order(shop.today(), "FG-DB16")
    told = "\n".join(shop.check_parts(None, key))
    check("a missing part is named, with the purchase that brings it", f"SHORT {text}" in told and number in told, told)
    shop.receive(shop.today(), number)
    check("and when that arrives, the part is no longer missing", f"SHORT {text}" not in "\n".join(shop.check_parts(None, key)))


def in_engine(folder, program):
    home = loop.BUNDLE / "live.test"
    if home.exists():
        raise SystemExit(f"{home} is there already. Look at it, and remove it if nobody needs it.")
    try:
        for part in ("dbf", "indexes", "lmdb"):
            shutil.copytree(YEAR / part, home / part)
        engine = loop.Shop(loop.Engine(program, home))
        _path, lite = fresh(folder, "engine")
        start = picture(engine.data)
        check("the engine's copy and SQLite's start out the same", start == picture(lite.data))

        # a wrong statement in the middle must leave nothing behind
        class Broken(loop.Engine):
            def write(self, statements):
                super().write([*statements, ("UPDATE STOCK SET ON_HAND = 0 WHERE PART = 'NO-SUCH-PART'", 1)])
        try:
            loop.Shop(Broken(program, home)).take_order(engine.today(), "FG-DB16")
            check("a step with a wrong statement is stopped", False)
        except RuntimeError as why:
            check("a step with a wrong statement is stopped at the rehearsal", "nothing was written" in str(why), str(why))
        check("and it left nothing behind", picture(engine.data) == start)

        for shop in (engine, lite):
            receive_all(shop)
        for boat in ("FG-DB16", "FG-LB14"):
            told = [list(loop.demo(shop, shop.today(), boat)) for shop in (engine, lite)]
            check(f"{boat}: the engine and SQLite tell the same story", told[0] == told[1])
        mine, theirs = picture(engine.data), picture(lite.data)
        off = [t for t in T if mine[t] != theirs[t]]
        check(f"all {len(T)} tables are the same in the engine and in SQLite", not off, off)
        check("and the loop did change them", mine != start)
    finally:
        shutil.rmtree(home, ignore_errors=True)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--engine")
    a = ap.parse_args()
    with scratch() as folder:
        on_sqlite(folder)
        if a.engine:
            in_engine(folder, a.engine)
        else:
            print("SKIP  the engine: give its program with --engine")
    print(f"{sum(results)}/{len(results)} tests pass")
    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
