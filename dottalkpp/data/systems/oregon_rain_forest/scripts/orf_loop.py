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
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402
from orf_schema import T  # noqa: E402  (also puts the bicycle scripts on the path)
from generate_orf import DIRECT, Calendar  # noqa: E402
from generate_s4style import d, money  # noqa: E402

# The words people read. They are the owner's to change; nothing else depends on them.
TRAVELER = "traveler"

BUNDLE = Path(__file__).resolve().parents[1]
DATA = BUNDLE.parents[1]            # dottalkpp/data, where the engine runs
LIVE = BUNDLE / "live"
CAL = Calendar(dt.date(2024, 12, 1), dt.date(2035, 12, 31))
CASH, OWED_TO_US, DEPOSITS, TAX_OWED, SALES = "110000", "121000", "212000", "220000", "400000"
COST_OF_SALES, PARTS_USED, OUTPUT, OFF_PLAN, HOURS_USED = "500000", "510000", "520000", "540000", "940000"
UNFINISHED, UNFINISHED_MOVED = "144000", "545000"
WARRANTY, WARRANTY_ASIDE = "670000", "213000"
NOT_BILLED_YET, OFF_PRICE = "219000", "530000"


class Refused(Exception):
    """A step that must not be done now, and why. Nothing was written."""


# ------------------------------------------------------------------ where the data is
class Sqlite:
    """A SQLite copy of the year. Used by the test, and by anyone without the engine."""

    def __init__(self, path):
        self.conn = sqlite3.connect(path, isolation_level=None)

    def ask(self, sql):
        return [list(row) for row in self.conn.execute(sql)]

    def write(self, statements):
        self.conn.execute("BEGIN IMMEDIATE")
        try:
            for sql, rows in statements:
                if (n := self.conn.execute(sql).rowcount) != rows:
                    raise RuntimeError(f"{n} rows instead of {rows}: {sql}")
        except BaseException:
            self.conn.execute("ROLLBACK")
            raise
        self.conn.execute("COMMIT")


class Engine:
    """The working copy in live/, through the dottalkpp program."""

    def __init__(self, program, home=LIVE):
        self.program, self.home = Path(program).resolve(), Path(home).resolve()
        if not self.program.is_file():
            raise SystemExit(f"No program at {program}. Build dottalkpp, or name one with --engine.")
        if not (self.home / "dbf").is_dir():
            raise SystemExit("There is no working copy yet. Make one with: orf_loop.py new")

    def run(self, lines, tables):
        rel = self.home.relative_to(DATA).as_posix()
        script = [f"SET PATH {slot} {rel}/{slot.lower()}" for slot in ("DBF", "INDEXES", "LMDB")]
        for area, table in enumerate(tables, 1):
            script += [f"SELECT {area}", f"USE {table}"]
        script += ["SET MODE SQL", *lines]
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "step.dts"
            path.write_text("\n".join(script) + "\n", encoding="utf-8")
            done = subprocess.run([str(self.program), "--script", str(path)], cwd=DATA, stdin=subprocess.DEVNULL,
                                  capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=300)
        return done.stdout.splitlines()

    @staticmethod
    def tables_in(sql):
        return [t for t in dict.fromkeys(re.findall(r"\b(?:FROM|JOIN|INTO|UPDATE)\s+(\w+)", sql)) if t in T]

    def ask(self, sql):
        out = self.run(["ECHO ==ask==", sql, "ECHO ==end=="], self.tables_in(sql))
        try:
            start = next(i for i, line in enumerate(out) if line.endswith("==ask=="))
            body = out[start + 1:next(i for i, line in enumerate(out) if line.endswith("==end=="))]
            end = next(i for i, line in enumerate(body) if re.search(r"\d+ row\(s\) selected", line))
        except StopIteration:
            raise RuntimeError("the engine gave no answer to: " + sql + "\n" + "\n".join(out[-8:])) from None
        body = [re.sub(r"^sql> ", "", line) for line in body[:end]]
        rows = [line for line in body if line.strip() and not line.startswith(("SQLSEL:", "[INDEX TRACE]"))]
        return [[None if v.strip() == ".NULL." else v.strip() for v in line.split(" | ")] for line in rows[1:]]

    def write(self, statements):
        self._transaction(statements, "ROLLBACK")       # the rehearsal
        self._transaction(statements, "COMMIT")

    def _transaction(self, statements, ending):
        lines = ["BEGIN"]
        for i, (sql, _rows) in enumerate(statements):
            lines += [f"ECHO =={i}==", sql]
        out = self.run([*lines, f"ECHO =={len(statements)}==", ending, "ECHO ==end=="],
                       list(dict.fromkeys(t for sql, _rows in statements for t in self.tables_in(sql))))
        text = "\n".join(out)
        for i, (sql, rows) in enumerate(statements):
            part = text.partition(f"=={i}==")[2].partition(f"=={i + 1}==")[0]
            staged = re.search(r"staged (\d+) row\(s\) in the active transaction", part)
            if not staged or int(staged[1]) != rows:
                raise RuntimeError(("the rehearsal failed, so nothing was written" if ending == "ROLLBACK" else
                                    "THE WRITE DID NOT GO AS REHEARSED. Look at the data before going on") +
                                   f":\n{sql}\n{part.strip()}")
        last = text.partition(f"=={len(statements)}==")[2]
        if ending == "COMMIT" and "transaction committed" not in last:
            raise RuntimeError(f"the engine did not confirm the write:\n{last.strip()}")


# ------------------------------------------------------------------ what one step writes
def literal(v):
    if v is None:
        return "NULL"
    return repr(v) if isinstance(v, (int, float)) else "'" + str(v).replace("'", "''") + "'"


def as_day(text):
    return dt.date.fromisoformat(text if "-" in text else f"{text[:4]}-{text[4:6]}-{text[6:8]}")


class Entry:
    """The rows one step adds and changes, written together or not at all."""

    def __init__(self, shop, day):
        self.shop, self.day, self.rows, self.changes, self.said = shop, day, defaultdict(list), [], []
        shop.entry = self       # what the last step wrote, for whoever wants to show it
        self.numbers = {}

    def add(self, table, **row):
        columns = T[table]["cols"]
        if wrong := set(row) - {c[0] for c in columns}:
            raise KeyError(f"{table} has no {wrong}")
        if missing := [c[0] for c in columns if not c[2] and row.get(c[0]) is None]:
            raise ValueError(f"{table} needs {missing}")
        self.rows[table].append([row.get(c[0]) for c in columns])

    def change(self, table, values, where, rows=1):
        self.changes.append((f"UPDATE {table} SET {', '.join(f'{k} = {v}' for k, v in values.items())} WHERE {where}", rows))

    def number(self, table, column, low, high=None, width=10):
        """The next free number of a series: one after the highest in use."""
        key = (table, column, low)
        if key not in self.numbers:
            top = self.shop.ask(f"SELECT MAX({column}) FROM {table} WHERE {column} >= '{low:0{width}d}'"
                                + (f" AND {column} <= '{high:0{width}d}'" if high else ""))
            self.numbers[key] = int(top[0][0]) if top and top[0][0] else low - 1
        self.numbers[key] += 1
        return f"{self.numbers[key]:0{width}d}"

    def enter(self, kind, series, source, lines, number=None):
        """One entry in the books. A plus is a debit, a minus a credit, and the lines add up to zero."""
        if round(sum(line["amt"] for line in lines), 2):
            raise ValueError(f"the entry {kind} does not add up to zero: {lines}")
        number = number or self.number("ENTRIES", "ENTRY", series, series + 99_999_999)
        self.add("ENTRIES", ENTRY=number, DAY=d(self.day), KIND=kind, SOURCE=source, MADE_BY="ORFLOOP")
        for i, line in enumerate(lines, 1):
            line = dict(line)
            self.add("ENTRY_LINES", ENTRY=number, LINE=i, AMOUNT=money(line.pop("amt")), ACCOUNT=line.pop("acct"), **line)
        return number

    def settle(self, by, items):
        """Mark lines of entries as settled. Lines of this same entry are changed before they are written."""
        where = {c[0]: i for i, c in enumerate(T["ENTRY_LINES"]["cols"])}
        for number, line in items:
            mine = [r for r in self.rows["ENTRY_LINES"] if (r[where["ENTRY"]], r[where["LINE"]]) == (number, line)]
            if mine:
                mine[0][where["SETTLED_BY"]] = by
            else:
                self.change("ENTRY_LINES", {"SETTLED_BY": literal(by)}, f"ENTRY = '{number}' AND LINE = {line} AND SETTLED_BY IS NULL")

    def move(self, kind, plant, goods, sign, number=None, first=1, **links):
        """Goods onto the shelf (+1) or off it (-1): [(part, quantity)]. Returns the document and each line's value."""
        number, values = number or self.number("MOVES", "MOVE", 4900000001, 4999999999), []
        for i, (part, qty) in enumerate(goods):
            p = self.shop.part(part, plant)
            if sign < 0 and p["shelf"] < qty - 0.0005:
                raise Refused(f"{p['text']}: {qty:g} {p['unit']} needed and {p['shelf']:g} on the shelf")
            values.append(money(qty * p["cost"]))
            self.add("MOVES", MOVE=number, LINE=first + i, DAY=d(self.day), KIND=kind, PART=part, PLANT=plant, PLACE=p["place"],
                     QTY=sign * qty, VALUE=sign * values[-1], **{k: v[i] if isinstance(v, list) else v for k, v in links.items()})
            self.change("STOCK", {"ON_HAND": f"ON_HAND {'+' if sign > 0 else '-'} {qty!r}"}, f"PART = '{part}' AND PLANT = '{plant}'")
        return number, values

    def write(self):
        statements = []
        for table, rows in self.rows.items():
            columns = ", ".join(c[0] for c in T[table]["cols"])
            for i in range(0, len(rows), 8):
                some = rows[i:i + 8]
                values = ", ".join("(" + ", ".join(map(literal, r)) + ")" for r in some)
                statements.append((f"INSERT INTO {table} ({columns}) VALUES {values}", len(some)))
        self.shop.data.write(statements + self.changes)
        self.said.append("wrote " + ", ".join(f"{t} {len(r)}" for t, r in self.rows.items())
                         + (f"; changed {len(self.changes)} more rows" if self.changes else ""))
        return self.said


# ------------------------------------------------------------------ the steps
class Shop:
    def __init__(self, data):
        self.data, self.ask = data, data.ask

    def today(self, wanted=None):
        """The day a step is dated. Never before the last day in the books, nor in days whose hours are already paid."""
        last = max(as_day(self.ask(f"SELECT MAX({c}) FROM {t}")[0][0]) for t, c in (("ENTRIES", "DAY"), ("ORDERS", "DAY")))
        paid = as_day(self.ask("SELECT MAX(LAST_DAY) FROM PAYRUNS")[0][0])
        first = CAL.on_or_after(max(last, paid + dt.timedelta(days=1)))
        if wanted is None:
            return first
        if wanted < first:
            raise Refused(f"The books are closed before {first}, so nothing can be dated {wanted}")
        if CAL.on_or_after(wanted) != wanted:
            raise Refused(f"The shop is closed on {wanted}")
        return wanted

    def part(self, m, plant):
        (kind, unit, text), = self.ask(f"SELECT KIND, UNIT, NAME FROM PARTS WHERE PART = '{m}'")
        shelf = self.ask(f"SELECT PLACE, ON_HAND, COST, COST_PER FROM STOCK WHERE PART = '{m}' AND PLANT = '{plant}'")
        if not shelf:
            raise Refused(f"{text} is not kept in plant {plant}")
        place, on_hand, cost, per = shelf[0]
        return dict(text=text, unit=unit, place=place, shelf=float(on_hand), cost=float(cost) / float(per), stock=co.STOCK_ACCOUNT[kind])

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

    def steps(self, run):
        """A traveler's steps, each with its Erg: (step, erg, work, planned minutes, makes, report, cost center, kind)."""
        rows = self.ask("SELECT s.STEP, b.ERG, b.WORK, b.MINUTES, b.MAKES, s.REPORT, e.COSTCENTER, e.KIND FROM RUN_STEPS AS s JOIN RUNS AS r "
                        "ON r.RUN = s.RUN JOIN BOM_STEPS AS b ON b.BOM = r.BOM AND b.STEP = s.STEP JOIN ERGS AS e ON e.ERG = b.ERG "
                        f"WHERE s.RUN = '{run}'")
        return sorted(([int(r[0]), r[1], r[2], float(r[3]), r[4], r[5], r[6], r[7]] for r in rows))

    def still_needed(self, run):
        """What a traveler has not taken yet: (part, quantity, step)."""
        used = {p: -float(q) for p, q in self.ask(f"SELECT PART, SUM(QTY) FROM MOVES WHERE RUN = '{run}' AND KIND = 'USED' GROUP BY PART")}
        rows = self.ask(f"SELECT PART, QTY, STEP FROM RUN_PARTS WHERE RUN = '{run}'")
        return [(p, left, int(step)) for p, q, step in rows if (left := round(float(q) - used.get(p, 0.0), 3)) > 0.0005]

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

    def receive(self, day, number):
        """A purchase arrives, whole: onto the shelf at planned cost, owed to the supplier at the price agreed."""
        lines = sorted(self.ask("SELECT l.LINE, l.PART, h.PLANT, l.QTY, l.PRICE, l.PRICE_PER, h.ORDERED FROM PURCH_LINES AS l "
                                f"JOIN PURCHASES AS h ON h.PURCHASE = l.PURCHASE WHERE l.PURCHASE = '{number}'"), key=lambda x: int(x[0]))
        if not lines:
            raise Refused(f"There is no purchase {number}")
        if not lines[0][6]:
            raise Refused("The shop asked for it, but it is not ordered yet")
        if self.ask(f"SELECT MOVE FROM MOVES WHERE PURCHASE = '{number}'"):
            raise Refused("It already arrived")
        e, entry, plant = Entry(self, day), [], lines[0][2]
        moved, values = e.move("BOUGHT", plant, [(x[1], float(x[3])) for x in lines], +1, PURCHASE=number,
                               PURCH_LINE=[int(x[0]) for x in lines])
        for (item, part, _w, qty, price, per, _o), value in zip(lines, values):
            p, qty = self.part(part, plant), float(qty)
            price = money(qty * float(price) / float(per))
            ref = dict(PART=part, PLANT=plant, PURCHASE=number, PURCH_LINE=int(item))
            entry += [dict(acct=p["stock"], amt=value, QTY=qty, **ref), dict(acct=NOT_BILLED_YET, amt=-price, **ref)]
            if off := round(price - value, 2):
                entry.append(dict(acct=OFF_PRICE, amt=off, **ref))
            e.said.append(f"{qty:g} {p['unit']} of {p['text']} on the shelf")
        e.enter("MOVE", 5000000001, moved, entry)
        return e.write()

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

    def start_run(self, e, day, part, plant, qty, **order):
        """A traveler: the recipe's steps, still to do, and the parts it will take. order: the line it is made for."""
        bom = [b for b in self.ask(f"SELECT BOM, VERSION, FROM_DAY FROM BOMS WHERE PART = '{part}' AND PLANT = '{plant}'") if as_day(b[2]) <= day]
        if not bom:
            raise Refused(f"There is no recipe for {part} in plant {plant}")
        bom, version, _from = max(bom, key=lambda b: int(b[1]))
        parts = self.ask(f"SELECT LINE, PART, QTY, OFFCUT, STEP FROM BOM_LINES WHERE BOM = '{bom}'")
        steps = self.ask(f"SELECT STEP, ERG FROM BOM_STEPS WHERE BOM = '{bom}'")
        run = e.number("RUNS", "RUN", 1000001, width=12)
        e.add("RUNS", RUN=run, BOM=bom, QTY=float(qty), OPENED=d(day), START_DAY=d(day), DUE_DAY=d(CAL.add(day, co.MADE[part][3])), **order)
        for n, _erg in steps:
            e.add("RUN_STEPS", RUN=run, STEP=int(n))
        for n, p, q, offcut, step in parts:
            e.add("RUN_PARTS", RUN=run, LINE=int(n), PART=p, QTY=round(float(q) * (1 + float(offcut) / 100) * qty, 3), STEP=int(step))
        e.said.append(f"{TRAVELER.capitalize()} {int(run)}, from recipe {bom} version {version}: "
                      + " -> ".join(erg for _n, erg in sorted(steps, key=lambda s: int(s[0]))))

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

    def work_on(self, day, run, part, plant, qty, todo, minutes=None, person=None):
        """The first of a traveler's steps that are left, todo."""
        step, erg, text, planned, makes, _report, cost_center, kind = todo[0]
        minutes = float(planned * qty if minutes is None else minutes)
        if minutes <= 0:
            raise Refused("A step takes more than zero minutes")
        person, name = self.builder(day, run, plant, kind, cost_center, person)
        e, ref = Entry(self, day), dict(RUN=run)
        goods = [(p, q) for p, q, at in self.still_needed(run) if at == step]
        cost = 0.0
        if goods:
            number, values = e.move("USED", plant, goods, -1, RUN=run)
            lines = []
            for (p, q), v in zip(goods, values):
                lines += [dict(acct=PARTS_USED, amt=v, PART=p, PLANT=plant, QTY=q, **ref),
                          dict(acct=self.part(p, plant)["stock"], amt=-v, PART=p, PLANT=plant, QTY=-q)]
            e.enter("MOVE", 5000000001, number, lines)
            cost += sum(values)
        report, labor = e.number("RUN_STEPS", "REPORT", 1), money(minutes / 60 * co.LABOR_RATE)
        e.change("RUN_STEPS", {"DONE_DAY": literal(d(day)), "MINUTES": literal(minutes), "GOOD": literal(qty), "SCRAP": "0.0",
                               "REPORT": literal(report)}, f"RUN = '{run}' AND STEP = {step} AND REPORT IS NULL")
        e.add("RUN_CREW", RUN=run, STEP=step, PERSON=person)
        e.enter("HOURS", 200000001, report, [dict(acct=HOURS_USED, amt=labor, PLANT=plant, **ref),
                                                    dict(acct=HOURS_USED, amt=-labor, PLANT=plant, COSTCENTER=cost_center)])
        cost += labor
        e.said.append(f"{erg}: {text.lower()}, by {name}, labor {minutes / 60:.3g} h. "
                      + (f"Took in ${cost - labor:,.2f} of parts" if goods else "Took in no parts") + f". Hands on: {makes[0].lower() + makes[1:]}")
        if len(todo) == 1:
            self.finish(e, day, run, part, plant, qty, cost)
        return e.write()

    def builder(self, day, run, plant, kind, cost_center, person=None):
        """Who does a step: works in that plant, is trained for that kind of Erg, and never checks their own work."""
        able = {p: (name, home) for p, name, home, at, last, signed in self.ask(
            "SELECT p.PERSON, p.NAME, p.COSTCENTER, p.PLANT, p.LAST_DAY, k.SIGNED_OFF FROM PEOPLE AS p JOIN SKILLS AS k "
            f"ON k.PERSON = p.PERSON WHERE k.KIND = '{kind}'")
            if at == plant and as_day(signed) <= day and (last is None or as_day(last) >= day)}
        if kind == "CHECK":
            own = {p for p, k in self.ask("SELECT c.PERSON, e.KIND FROM RUN_CREW AS c JOIN RUNS AS r ON r.RUN = c.RUN JOIN BOM_STEPS AS b "
                                          f"ON b.BOM = r.BOM AND b.STEP = c.STEP JOIN ERGS AS e ON e.ERG = b.ERG WHERE c.RUN = '{run}'")
                   if k in ("WELD", "FIT")}
            if person in own:
                raise Refused("Nobody checks their own work")
            able = {p: v for p, v in able.items() if p not in own}
        if person and person not in able:
            raise Refused(f"{person} does not work here, or is not trained for this step")
        if not able:
            raise Refused("Nobody here is trained for this step")
        person = person or min(able, key=lambda p: (able[p][1] != cost_center, p))      # the Erg's own people first
        return person, able[person][0]

    def finish(self, e, day, run, part, plant, qty, cost):
        """The last step: the boat goes on the shelf at its planned cost, the difference is booked, and it gets its hull number."""
        ref = dict(RUN=run)
        before = self.ask(f"SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE RUN = '{run}' AND ACCOUNT IN ('{PARTS_USED}', '{HOURS_USED}')")[0][0]
        cost += float(before or 0)
        number, (value,) = e.move("BUILT", plant, [(part, qty)], +1, RUN=run)
        e.enter("MOVE", 5000000001, number, [
            dict(acct=self.part(part, plant)["stock"], amt=value, PART=part, PLANT=plant, QTY=qty, **ref),
            dict(acct=OUTPUT, amt=-value, PART=part, PLANT=plant, QTY=-qty, **ref)])
        off = round(money(cost) - value, 2)
        if off:
            e.enter("OFFPLAN", 100000001, run, [dict(acct=OFF_PLAN, amt=off, PART=part, PLANT=plant, **ref),
                                                     dict(acct=OUTPUT, amt=-off, PART=part, PLANT=plant, **ref)])
        waiting = float(self.ask(f"SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE RUN = '{run}' AND ACCOUNT = '{UNFINISHED}'")[0][0] or 0)
        if waiting:     # it was open at a month end, and stood on the books as an unfinished boat
            e.enter("UNFINISHED", 100000001, run, [dict(acct=UNFINISHED, amt=-waiting, PART=part, PLANT=plant, **ref),
                                                    dict(acct=UNFINISHED_MOVED, amt=waiting, PART=part, PLANT=plant, **ref)])
        if part not in co.BOATS:        # a hull, a seat or a kit, made for the shelf
            e.said.append(f"Finished: {qty:g} on the shelf. It cost ${cost:,.2f}, planned ${value:,.2f}")
            return
        serial = int(self.ask("SELECT MAX(HULL) FROM HULLS")[0][0][3:8]) + 1
        hull = f"{self.ask('SELECT HULLCODE FROM COMPANY')[0][0]}{serial:05d}{'ABCDEFGHIJKL'[day.month - 1]}{day.year % 10}{day.year % 100:02d}"
        e.add("HULLS", HULL=hull, RUN=run)
        e.said.append(f"Finished: hull number {hull}. It cost ${cost:,.2f}, planned ${value:,.2f}")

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
        due = self.ask(f"SELECT ENTRY, LINE, AMOUNT FROM ENTRY_LINES WHERE SALESORDER = '{o['key']}' AND ACCOUNT = '{OWED_TO_US}' "
                       "AND SETTLED_BY IS NULL")
        if not due:
            raise Refused("It is already paid")
        rest = money(sum(float(r[2]) for r in due))
        e = Entry(self, day)
        paid = e.enter("RECEIVED", 1400000001, None, [dict(acct=CASH, amt=rest),
                                                        dict(acct=OWED_TO_US, amt=-rest, SALESORDER=o["key"])])
        e.settle(paid, [(r[0], int(r[1])) for r in due] + [(paid, 2)])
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
