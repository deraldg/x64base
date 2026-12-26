#!/usr/bin/env python3
"""Run the boat company: take an order, collect the deposit, build the boat through its Ergs, deliver it, get paid.

    python -I orf_loop.py new                            make a working copy of the year, in live/
    python -I orf_loop.py demo                           one drift boat, from order to payment
    python -I orf_loop.py order FG-DB16 [--customer N]   the steps, one at a time. An ORDER is a number, such as 885
    python -I orf_loop.py deposit ORDER
    python -I orf_loop.py check ORDER                    are the parts there? (only reads)
    python -I orf_loop.py receive PURCHASE               parts that were on order arrive (check names the purchase)
    python -I orf_loop.py open ORDER                     open its traveler
    python -I orf_loop.py work ORDER [--minutes M] [--person P]   do the traveler's next step, at its Erg
    python -I orf_loop.py deliver ORDER
    python -I orf_loop.py invoice ORDER
    python -I orf_loop.py collect ORDER
    python -I orf_loop.py show ORDER                     where it stands, and every number linked to it
    options: --day 2026-01-05, --engine PATH (another dottalkpp program), --sqlite FILE (work on a SQLite copy instead)

What links things is keys, not positions: the order's number is on its deposit, traveler, delivery, invoice and
payment; the traveler's number is on every part, hour, builder and hull number.

Each step is one transaction over all its tables. It is rehearsed first and rolled back, and only written when every
statement did what it should. The engine refuses to commit after a failed statement (SET TXNABORT, PR 970), but a statement that
matches no row is not a failure to it, and here it is.
Prices, costs and postings follow the same rules as generate_orf.py; orf_loop_test.py runs the year's checks on them.

Fictional company. Not affiliated with or endorsed by SAP SE.
"""
from __future__ import annotations

import argparse
import datetime as dt
import os
import shutil
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit import office  # noqa: E402
from company_kit.office import CASH, OWED_TO_US, Entry  # noqa: E402
from company_kit.steps import EngineCopy, Refused, Sqlite, as_day  # noqa: E402
from company_kit.workdays import Calendar  # noqa: E402
import orf_company as co  # noqa: E402
import orf_people  # noqa: E402
from orf_schema import T  # noqa: E402  (also puts the bicycle scripts on the path)
from generate_orf import DIRECT  # noqa: E402
from generate_s4style import d, money  # noqa: E402

# The words people read. They are the owner's to change; nothing else depends on them.
TRAVELER = "traveler"

BUNDLE = Path(__file__).resolve().parents[1]
DATA = BUNDLE.parents[1]            # dottalkpp/data, where the engine runs
LIVE = BUNDLE / "live"
CAL = Calendar(dt.date(2024, 12, 1), dt.date(2035, 12, 31))
DEPOSITS, TAX_OWED, SALES, COST_OF_SALES = "212000", "220000", "400000", "500000"
WARRANTY, WARRANTY_ASIDE = "670000", "213000"


class Engine(EngineCopy):
    """The working copy in live/, through the dottalkpp program."""
    tables, how_to_copy = T, "orf_loop.py new"

    def __init__(self, program, home=LIVE):
        super().__init__(program, home, DATA)


# ------------------------------------------------------------------ the steps
class Shop(office.Office):
    """The kit's steps (buying, bills, runs) with the ones only a boat has: an order, its deposit, delivery and invoice."""
    co, T, cal, made_by, may_not_check, traveler = co, T, CAL, "ORFLOOP", orf_people.MAY_NOT_CHECK, TRAVELER

    def order(self, number):
        key = f"{int(number):010d}"
        head = self.ask("SELECT o.CUSTOMER, t.CHANNEL, o.WANTED, o.PLANT, o.SHIPPING FROM ORDERS AS o JOIN OUTLETS AS t ON t.OUTLET = o.OUTLET "
                        f"WHERE o.SALESORDER = '{key}'")
        if not head:
            raise Refused(f"There is no order {number}")
        customer, channel, wanted, plant, shipping = head[0]
        if channel != DIRECT:
            raise Refused("The loop handles boats sold direct. This order came through another channel")
        lines = [dict(line=int(r[0]), part=r[1], plant=plant, qty=float(r[2]), price=float(r[3]), net=money(float(r[2]) * float(r[3])),
                      boat=r[4] == "BOATS")
                 for r in self.ask("SELECT l.LINE, l.PART, l.QTY, l.PRICE, p.FAMILY FROM ORDER_LINES AS l "
                                   f"JOIN PARTS AS p ON p.PART = l.PART WHERE l.SALESORDER = '{key}'")]
        if not any(line["boat"] for line in lines):
            raise Refused(f"Order {number} has no boat in it")
        money_in = self.ask(f"SELECT ENTRY, LINE, AMOUNT FROM ENTRY_LINES WHERE SALESORDER = '{key}' AND ACCOUNT = '{DEPOSITS}' AND AMOUNT < 0")
        runs = self.ask(f"SELECT RUN, BOM, QTY, ORDERLINE FROM RUNS WHERE SALESORDER = '{key}'")
        sent = self.ask(f"SELECT MOVE FROM MOVES WHERE SALESORDER = '{key}'")
        billed = self.ask(f"SELECT INVOICE FROM INVOICES WHERE SALESORDER = '{key}'")
        net = money(sum(line["net"] for line in lines) + float(shipping))
        return dict(key=key, customer=customer, net=net, wanted=as_day(wanted), lines=sorted(lines, key=lambda x: x["line"]),
                    deposit=money_in[0] if money_in else None, runs=[[*r[:3], int(r[3])] for r in sorted(runs)], sent=sent[0][0] if sent else None,
                    invoice=billed[0][0] if billed else None)

    # ---- one method for each step of the loop. Each returns what it did, in words.
    def take_order(self, day, part, customer=None, wanted=None, with_it=(), outlet=None):
        """with_it: what else is on the order, [(part, how many)]; outlet: where it is taken, the plant's own counter if not said."""
        made = self.ask("SELECT b.PLANT, p.FAMILY, p.NAME FROM BOMS AS b JOIN PARTS AS p ON p.PART = b.PART "
                        f"WHERE b.PART = '{part}'")
        if not made or made[0][1] != "BOATS":
            raise Refused(f"{part} is not a boat we build")
        plant, _group, text = made[0]
        if customer:
            customer = f"{int(customer):010d}"
            if not self.ask(f"SELECT CUSTOMER FROM CUSTOMERS WHERE CUSTOMER = '{customer}' AND (KIND = 'FAMILY' OR KIND = 'GUIDE' OR KIND = 'COUNTER')"):
                raise Refused(f"There is no direct customer {customer}")
        else:
            customer = self.ask("SELECT MIN(CUSTOMER) FROM CUSTOMERS WHERE KIND = 'FAMILY'")[0][0]
        wanted = wanted or CAL.on_or_after(day + dt.timedelta(days=42))
        if wanted <= day:
            raise Refused(f"The boat cannot be wanted by {wanted}: today is {day}")
        outlet = outlet or co.COUNTER_OUTLET[plant]
        if not self.ask(f"SELECT OUTLET FROM OUTLETS WHERE OUTLET = '{outlet}' AND CHANNEL = '{DIRECT}'"):
            raise Refused(f"{outlet} is not a place where we sell direct")
        price = self.price(part)
        e = Entry(self, day)
        key = e.number("ORDERS", "SALESORDER", 1)
        e.add("ORDERS", SALESORDER=key, CUSTOMER=customer, OUTLET=outlet, PLANT=plant, DAY=d(day), WANTED=d(wanted), SHIPPING=0.0)
        e.add("ORDER_LINES", SALESORDER=key, LINE=1, PART=part, QTY=1.0, PRICE=price)
        name = self.ask(f"SELECT NAME FROM CUSTOMERS WHERE CUSTOMER = '{customer}'")[0][0]
        e.said.append(f"Order {int(key)}: {text} for {name}, ${price:,.2f}, wanted by {wanted}")
        total = price
        for i, (extra, qty) in enumerate(with_it, 2):
            if qty <= 0 or qty != int(qty):
                raise Refused(f"{extra} is sold by the piece, not {qty:g}")
            x, each = self.part(extra, plant), self.price(extra)
            e.add("ORDER_LINES", SALESORDER=key, LINE=i, PART=extra, QTY=float(qty), PRICE=each, FOR_LINE=1 if extra in co.OPTIONS else None)
            total += money(qty * each)
            e.said.append(f"  with {qty:g} {x['text']}, ${qty * each:,.2f}")
        if with_it:
            e.said.append(f"Together ${total:,.2f} before tax")
        return key, e.write()

    def price(self, part):
        """What one costs a customer who buys direct."""
        found = self.ask(f"SELECT PRICE FROM PRICES WHERE CHANNEL = '{DIRECT}' AND PART = '{part}'")
        if not found:
            raise Refused(f"{part} has no price in direct sales")
        return float(found[0][0])

    def collect_deposit(self, day, number):
        o = self.order(number)
        if o["deposit"]:
            raise Refused("The deposit is already in")
        amount = money(o["net"] * co.DEPOSIT_PERCENT / 100)
        e = Entry(self, day)
        e.enter("RECEIVED", 1400000001, None, [dict(acct=CASH, amt=amount),
                                                 dict(acct=DEPOSITS, amt=-amount, SALESORDER=o["key"])])
        e.said.append(f"${amount:,.2f} in the bank. We owe the customer a boat for it")
        return e.write()

    def needs(self, o):
        """What an order still takes off the shelf, and what other open travelers will: two of {(part, plant): quantity}."""
        need, promised = defaultdict(float), defaultdict(float)
        mine = {r[0] for r in o["runs"]}
        for line in o["lines"]:
            if not line["boat"] and not o["sent"]:
                need[line["part"], line["plant"]] += line["qty"]        # goes along with the boat
            if line["boat"] and not mine:
                for p, q, offcut in self.ask("SELECT l.PART, l.QTY, l.OFFCUT FROM BOM_LINES AS l JOIN BOMS AS b ON b.BOM = l.BOM "
                                             f"WHERE b.PART = '{line['part']}' AND b.PLANT = '{line['plant']}'"):
                    need[p, line["plant"]] += round(line["qty"] * float(q) * (1 + float(offcut) / 100), 3)
        opened = self.ask("SELECT r.RUN, b.PLANT, COUNT(*) FROM RUN_STEPS AS s JOIN RUNS AS r ON r.RUN = s.RUN JOIN BOMS AS b "
                          "ON b.BOM = r.BOM WHERE s.REPORT IS NULL GROUP BY r.RUN, b.PLANT")
        for run, plant, _n in opened:
            for p, q, _step in self.still_needed(run):
                (need if run in mine else promised)[p, plant] += q
        return need, promised

    def check_parts(self, _day, number):
        """What the order still needs, against the shelf less what other open travelers will take."""
        need, promised = self.needs(self.order(number))
        said, short, tight = [], 0, 0
        for (p, plant), q in need.items():
            x = self.part(p, plant)
            here, spare = q <= x["shelf"] + 0.0005, q <= x["shelf"] - promised[p, plant] + 0.0005
            short, tight = short + (not here), tight + (here and not spare)
            said.append(f"{'ok   ' if spare else 'TIGHT' if here else 'SHORT'} {x['text']}: needs {q:g} {x['unit']}, {x['shelf']:g} on the shelf"
                        + (f", {promised[p, plant]:g} promised to others" if promised[p, plant] else ""))
            if not spare:
                said += [f"        {float(q):g} more on purchase {po}, due {as_day(due)}" for po, q, due in self.ask(
                    "SELECT h.PURCHASE, l.QTY, h.DUE FROM PURCH_LINES AS l JOIN PURCHASES AS h ON h.PURCHASE = l.PURCHASE "
                    f"WHERE l.PART = '{p}' AND h.PLANT = '{plant}' AND h.ORDERED IS NOT NULL "
                    "AND NOT EXISTS (SELECT m.MOVE FROM MOVES AS m WHERE m.PURCHASE = l.PURCHASE AND m.PURCH_LINE = l.LINE)")]
        said.append("Nothing more is needed" if not need else f"Kinds of parts missing: {short}" if short else "Every part is there"
                    + (f", but taking the ones marked TIGHT leaves another {TRAVELER} short" if tight else ""))
        return said

    def open_traveler(self, day, number):
        o = self.order(number)
        if o["runs"]:
            raise Refused(f"It already has a {TRAVELER}: {int(o['runs'][0][0])}")
        if not o["deposit"]:
            raise Refused("The deposit is not in yet")
        e = Entry(self, day)
        for line in (x for x in o["lines"] if x["boat"]):
            for _ in range(round(line["qty"])):
                self.start_run(e, day, line["part"], line["plant"], 1.0, SALESORDER=o["key"], ORDERLINE=line["line"])
        return e.write()

    def work(self, day, number, minutes=None, person=None):
        """The next step of the order's first unfinished traveler: parts in, hours reported, and at the last one, the boat."""
        o = self.order(number)
        if not o["runs"]:
            raise Refused(f"There is no {TRAVELER} yet")
        for run, _bom, qty, _line in o["runs"]:
            steps = self.steps(run)
            if todo := [s for s in steps if s[5] is None]:
                break
        else:
            raise Refused("Every step is done")
        line = next(x for x in o["lines"] if x["line"] == _line)
        return self.work_on(day, run, line["part"], line["plant"], float(qty), todo, minutes, person)

    def deliver(self, day, number):
        o = self.order(number)
        if o["sent"]:
            raise Refused(f"It was already delivered, on move {int(o['sent'])}")
        waiting = [int(r[0]) for r in o["runs"] if any(s[5] is None for s in self.steps(r[0]))]
        if waiting or not o["runs"]:
            raise Refused(f"The boat is not finished: {TRAVELER} {waiting[0]} has steps left" if waiting else "The boat was never started")
        e, plant = Entry(self, day), o["lines"][0]["plant"]
        moved, values = e.move("SHIPPED", plant, [(x["part"], x["qty"]) for x in o["lines"]], -1, SALESORDER=o["key"],
                               ORDERLINE=[x["line"] for x in o["lines"]])
        entry = []
        for x, value in zip(o["lines"], values):
            entry += [dict(acct=COST_OF_SALES, amt=value, PART=x["part"], PLANT=plant, QTY=x["qty"], SALESORDER=o["key"]),
                      dict(acct=self.part(x["part"], plant)["stock"], amt=-value, PART=x["part"], PLANT=plant, QTY=-x["qty"])]
            if x["boat"]:
                hulls = [h for run, _b, _q, at in o["runs"] if at == x["line"] for h in self.hulls(run)]
                e.said.append(f"Hull {', '.join(hulls)} is with its customer. It left on move {int(moved)}")
        e.enter("MOVE", 5000000001, moved, entry)
        return e.write()

    def what_came_out(self, e, day, run, out):
        """A boat gets its hull number. A hull, a seat or a kit is made for the shelf."""
        if out[0][0] not in co.BOATS:
            return super().what_came_out(e, day, run, out)
        hull = co.serial_number(int(self.ask("SELECT MAX(HULL) FROM HULLS")[0][0][3:8]) + 1, day)
        e.add("HULLS", HULL=hull, RUN=run)
        return f"hull number {hull}"

    def hulls(self, run):
        return [r[0] for r in self.ask(f"SELECT HULL FROM HULLS WHERE RUN = '{run}'")]

    def invoice(self, day, number):
        o = self.order(number)
        if o["invoice"]:
            raise Refused(f"It was already invoiced: {int(o['invoice'])}")
        if not o["sent"]:
            raise Refused("Nothing was delivered yet")
        rate = float(self.ask("SELECT t.PERCENT FROM CUSTOMERS AS c JOIN SALESTAX AS t ON t.STATE = c.STATE "
                              f"WHERE c.CUSTOMER = '{o['customer']}'")[0][0])
        tax = money(o["net"] * rate / 100)
        gross, who = money(o["net"] + tax), dict(SALESORDER=o["key"])
        e = Entry(self, day)
        key = e.number("INVOICES", "INVOICE", 90000001)
        entry = [dict(acct=OWED_TO_US, amt=gross, **who)]
        for x in o["lines"]:
            entry.append(dict(acct=SALES, amt=-x["net"], PART=x["part"], PLANT=x["plant"], QTY=-x["qty"], **who))
        if tax:
            entry.append(dict(acct=TAX_OWED, amt=-tax))
        e.add("INVOICES", INVOICE=key, SALESORDER=o["key"], DAY=d(day), TAX=tax)
        e.enter("INVOICE", 0, key, entry, number=key)
        aside = [(x, money(x["net"] * co.WARRANTY_PERCENT / 100)) for x in o["lines"] if x["boat"]]
        e.enter("WARRANTY", 100000001, key, [
            dict(acct=account, amt=sign * amt, PART=x["part"], PLANT=x["plant"], SALESORDER=o["key"])
            for x, amt in aside for account, sign in ((WARRANTY, 1), (WARRANTY_ASIDE, -1))])
        paid, line, amount = o["deposit"]
        ahead = -float(amount)
        used = e.enter("APPLIED", 1600000001, None, [dict(acct=DEPOSITS, amt=ahead, **who), dict(acct=OWED_TO_US, amt=-ahead, **who)])
        e.settle(used, [(paid, int(line)), (used, 1)])
        e.said.append(f"Invoice {int(key)}: ${o['net']:,.2f} and ${tax:,.2f} sales tax. The ${ahead:,.2f} deposit is used up, "
                      f"so ${gross - ahead:,.2f} is left to pay")
        return e.write()

    def collect(self, day, number):
        o = self.order(number)
        if not o["invoice"]:
            raise Refused("There is no invoice yet")
        e, rest = self.take_payment(day, o["key"])
        e.said.append(f"${rest:,.2f} in the bank. The customer owes nothing")
        return e.write()

    def show(self, _day, number):
        o = self.order(number)
        said = [f"Order {int(o['key'])}, wanted by {o['wanted']}: " + ", ".join(self.part(x["part"], x["plant"])["text"] for x in o["lines"])]
        said.append(f"  deposit: {'entry ' + o['deposit'][0] if o['deposit'] else 'not in yet'}")
        for run, bom, _q, _line in o["runs"]:
            steps = self.steps(run)
            said.append(f"  {TRAVELER} {int(run)}, recipe {bom}: " + ", ".join(f"{s[1]} {'done' if s[5] else 'to do'}" for s in steps)
                        + "".join(f". Hull {h}" for h in self.hulls(run)))
        said.append(f"  delivery: {'move ' + str(int(o['sent'])) if o['sent'] else 'not yet'}, invoice: {int(o['invoice']) if o['invoice'] else 'not yet'}")
        owed = self.ask(f"SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE SALESORDER = '{o['key']}' AND ACCOUNT IN ('{OWED_TO_US}', "
                        f"'{DEPOSITS}') AND SETTLED_BY IS NULL")[0][0]
        owed = float(owed or 0)
        said.append(f"  the customer owes ${owed:,.2f}" if owed > 0 else f"  we owe the customer ${-owed:,.2f} of boat" if owed else "  nothing is owed")
        return said


STEPS = {"deposit": Shop.collect_deposit, "check": Shop.check_parts, "receive": Shop.receive, "open": Shop.open_traveler, "work": Shop.work,
         "deliver": Shop.deliver, "invoice": Shop.invoice, "collect": Shop.collect, "show": Shop.show}


def new_copy():
    """live/ is a copy of the generated year. An older one is moved aside, never deleted."""
    if not (BUNDLE / "y2025" / "dbf" / "RUNS.dbf").is_file():
        raise SystemExit("The year is not built yet. Run run_orf.ps1 first.")
    if LIVE.exists():
        old = next(p for i in range(1, 1000) if not (p := LIVE.with_name(f"live.old-{i}")).exists())
        LIVE.rename(old)
        print(f"moved the last working copy to {old.name}")
    for part in ("dbf", "indexes", "lmdb"):
        shutil.copytree(BUNDLE / "y2025" / part, LIVE / part)
    print(f"made {LIVE.name}/ from the year 2025")


def demo(shop, day, part, customer=None):
    """The whole loop for one boat. Yields (step, what happened)."""
    key, said = shop.take_order(day, part, customer)
    yield "order", said
    for step in ("deposit", "check", "open"):
        yield step, STEPS[step](shop, day, key)
    for n in range(len(co.MADE[part][5])):
        day = CAL.add(day, 1)
        yield "work", shop.work(day, key)
    for step in ("deliver", "invoice", "collect", "show"):
        yield step, STEPS[step](shop, day, key)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("do", choices=["new", "demo", "order", *STEPS])
    ap.add_argument("what", nargs="?", help="the boat for order and demo, the order's number for the rest")
    ap.add_argument("--customer")
    ap.add_argument("--wanted", type=dt.date.fromisoformat)
    ap.add_argument("--minutes", type=float)
    ap.add_argument("--person", help="who did the step, such as P08")
    ap.add_argument("--day", type=dt.date.fromisoformat)
    ap.add_argument("--engine", default=str(DATA.parent / "bin" / ("dottalkpp.exe" if os.name == "nt" else "dottalkpp")))
    ap.add_argument("--sqlite")
    a = ap.parse_args()
    if a.do == "new":
        new_copy()
        return 0
    if a.do not in ("demo", "order") and not (a.what or "").isdigit():
        ap.error(f"{a.do} needs a number")
    shop = Shop(Sqlite(a.sqlite) if a.sqlite else Engine(a.engine))
    # one clerk at a time: the next numbers are read before the step is written
    lock = Path(a.sqlite + ".clerk") if a.sqlite else LIVE / "clerk.lock"
    try:
        os.close(os.open(lock, os.O_CREAT | os.O_EXCL))
    except FileExistsError:
        print(f"Someone else is writing. If not, a step was cut off: check the data, then delete {lock}")
        return 1
    try:
        day = shop.today(a.day)
        if a.do == "demo":
            for step, said in demo(shop, day, a.what or "FG-DB16", a.customer):
                print(f"{step}\n  " + "\n  ".join(said))
        elif a.do == "order":
            print("\n".join(shop.take_order(day, a.what or "FG-DB16", a.customer, a.wanted)[1]))
        else:
            print("\n".join(shop.work(day, a.what, a.minutes, a.person) if a.do == "work" else STEPS[a.do](shop, day, a.what)))
    except Refused as why:
        print(f"Not done: {why}.")
        return 1
    finally:
        lock.unlink()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
