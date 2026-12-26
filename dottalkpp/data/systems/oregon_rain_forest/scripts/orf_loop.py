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
from generate_orf import BUKRS, DIRECT, SPART, VKORG, WAERS, Calendar  # noqa: E402
from generate_s4style import INV_ACCT, SLOC_FG, SLOC_RAW, d, money  # noqa: E402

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

    def journal(self, kind, series, source, key, lines, number=None):
        """One journal entry. A plus is a debit, a minus a credit, and the lines add up to zero."""
        if round(sum(line["amt"] for line in lines), 2):
            raise ValueError(f"the entry {kind} does not add up to zero: {lines}")
        number = number or self.number("BKPF", "BELNR", series, series + 99_999_999)
        year, month = str(self.day.year), self.day.month
        self.add("BKPF", BUKRS=BUKRS, BELNR=number, GJAHR=year, BLART=kind, BLDAT=d(self.day), BUDAT=d(self.day),
                 MONAT=f"{month:02d}", WAERS=WAERS, AWTYP=source, AWKEY=(key + year)[:20], USNAM="ORFLOOP")
        for i, line in enumerate(lines, 1):
            line = dict(line)
            amount, account = money(line.pop("amt")), line.pop("acct")
            self.add("ACDOCA", RLDNR="0L", RBUKRS=BUKRS, GJAHR=year, BELNR=number, DOCLN=f"{i:06d}", RACCT=account.zfill(10),
                     DRCRK="S" if amount >= 0 else "H", HSL=amount, RHCUR=WAERS, BUDAT=d(self.day), POPER=f"{month:03d}",
                     BLART=kind, **line)
        return number

    def settle(self, by, items):
        """Mark journal lines as settled. Lines of this same entry are changed before they are written."""
        where = {c[0]: i for i, c in enumerate(T["ACDOCA"]["cols"])}
        for year, number, line in items:
            mine = [r for r in self.rows["ACDOCA"] if (r[where["GJAHR"]], r[where["BELNR"]], r[where["DOCLN"]]) == (year, number, line)]
            if mine:
                mine[0][where["AUGBL"]], mine[0][where["AUGDT"]] = by, d(self.day)
            else:
                self.change("ACDOCA", {"AUGBL": literal(by), "AUGDT": literal(d(self.day))},
                            f"BELNR = '{number}' AND DOCLN = '{line}' AND GJAHR = '{year}' AND AUGBL IS NULL")

    def move(self, kind, plant, goods, sign, number=None, first=1, **links):
        """Goods onto the shelf (+1) or off it (-1): [(part, quantity)]. Returns the document and each line's value."""
        number, values = number or self.number("MATDOC", "MBLNR", 4900000001, 4999999999), []
        for i, (part, qty) in enumerate(goods):
            p = self.shop.part(part, plant)
            if sign < 0 and p["shelf"] < qty - 0.0005:
                raise Refused(f"{p['text']}: {qty:g} {p['unit']} needed and {p['shelf']:g} on the shelf")
            values.append(money(qty * p["cost"]))
            self.add("MATDOC", MBLNR=number, MJAHR=str(self.day.year), ZEILE=f"{first + i:04d}", BWART=kind, MATNR=part, WERKS=plant,
                     LGORT=p["place"], SHKZG="S" if sign > 0 else "H", MENGE=qty, MEINS=p["unit"], DMBTR=values[-1],
                     BUDAT=d(self.day), **{k: v[i] if isinstance(v, list) else v for k, v in links.items()})
            self.change("MARD", {"LABST": f"LABST {'+' if sign > 0 else '-'} {qty!r}"},
                        f"MATNR = '{part}' AND WERKS = '{plant}' AND LGORT = '{p['place']}'")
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
        last = max(as_day(self.ask(f"SELECT MAX({c}) FROM {t}")[0][0]) for t, c in (("BKPF", "BUDAT"), ("VBAK", "ERDAT")))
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
        (kind, unit, text), = self.ask("SELECT a.MTART, a.MEINS, t.MAKTX FROM MARA AS a JOIN MAKT AS t ON t.MATNR = a.MATNR "
                                       f"WHERE a.MATNR = '{m}'")
        place = SLOC_FG if kind in ("FERT", "HAWA") else SLOC_RAW
        shelf = self.ask(f"SELECT LABST FROM MARD WHERE MATNR = '{m}' AND WERKS = '{plant}' AND LGORT = '{place}'")
        if not shelf:
            raise Refused(f"{text} is not kept in plant {plant}")
        (price, per), = self.ask(f"SELECT STPRS, PEINH FROM MBEW WHERE MATNR = '{m}' AND BWKEY = '{plant}'")
        return dict(text=text, unit=unit, place=place, shelf=float(shelf[0][0]), cost=float(price) / float(per), stock=INV_ACCT[kind])

    def order(self, number):
        key = f"{int(number):010d}"
        head = self.ask(f"SELECT KUNNR, VTWEG, NETWR, VDATU, VKBUR FROM VBAK WHERE VBELN = '{key}'")
        if not head:
            raise Refused(f"There is no order {number}")
        customer, channel, net, wanted, _office = head[0]
        if channel != DIRECT:
            raise Refused("The loop handles boats sold direct. This order came through another channel")
        lines = [dict(line=r[0], part=r[1], plant=r[2], qty=float(r[3]), price=float(r[4]), net=float(r[5]), boat=r[6] == "BOATS")
                 for r in self.ask("SELECT p.POSNR, p.MATNR, p.WERKS, p.KWMENG, p.NETPR, p.NETWR, m.MATKL FROM VBAP AS p "
                                   f"JOIN MARA AS m ON m.MATNR = p.MATNR WHERE p.VBELN = '{key}'")]
        if not any(line["boat"] for line in lines):
            raise Refused(f"Order {number} has no boat in it")
        money_in = self.ask(f"SELECT GJAHR, BELNR, DOCLN, HSL, AUGBL FROM ACDOCA WHERE KDAUF = '{key}' "
                            f"AND RACCT = '{DEPOSITS.zfill(10)}' AND HSL < 0")
        runs = self.ask(f"SELECT RUN, BOM, QTY, ORDERLINE FROM RUNS WHERE SALESORDER = '{key}'")
        sent = self.ask(f"SELECT VBELN FROM LIPS WHERE VGBEL = '{key}'")
        billed = self.ask(f"SELECT VBELN FROM VBRP WHERE AUBEL = '{key}'")
        return dict(key=key, customer=customer, net=float(net), wanted=as_day(wanted), lines=sorted(lines, key=lambda x: x["line"]),
                    deposit=money_in[0] if money_in else None, runs=sorted(runs), delivery=sent[0][0] if sent else None,
                    invoice=billed[0][0] if billed else None)

    def steps(self, run):
        """A traveler's steps, each with its Erg: (step, erg, work, planned minutes, makes, report, cost center, kind)."""
        rows = self.ask("SELECT s.STEP, b.ERG, b.WORK, b.MINUTES, b.MAKES, s.REPORT, e.COSTCENTER, e.KIND FROM RUN_STEPS AS s JOIN RUNS AS r "
                        "ON r.RUN = s.RUN JOIN BOM_STEPS AS b ON b.BOM = r.BOM AND b.STEP = s.STEP JOIN ERGS AS e ON e.ERG = b.ERG "
                        f"WHERE s.RUN = '{run}'")
        return sorted(([int(r[0]), r[1], r[2], float(r[3]), r[4], r[5], r[6], r[7]] for r in rows))

    def still_needed(self, run):
        """What a traveler has not taken yet: (part, quantity, step)."""
        used = {p: float(q) for p, q in self.ask(f"SELECT MATNR, SUM(MENGE) FROM MATDOC WHERE AUFNR = '{run}' AND BWART = '261' "
                                                 "GROUP BY MATNR")}
        rows = self.ask(f"SELECT PART, QTY, STEP FROM RUN_PARTS WHERE RUN = '{run}'")
        return [(p, left, int(step)) for p, q, step in rows if (left := round(float(q) - used.get(p, 0.0), 3)) > 0.0005]

    # ---- one method for each step of the loop. Each returns what it did, in words.
    def take_order(self, day, part, customer=None, wanted=None):
        made = self.ask("SELECT b.PLANT, m.MATKL, t.MAKTX FROM BOMS AS b JOIN MARA AS m ON m.MATNR = b.PART JOIN MAKT AS t "
                        f"ON t.MATNR = b.PART WHERE b.PART = '{part}'")
        if not made or made[0][1] != "BOATS":
            raise Refused(f"{part} is not a boat we build")
        plant, _group, text = made[0]
        if customer:
            customer = f"{int(customer):010d}"
            if not self.ask(f"SELECT KUNNR FROM KNVV WHERE KUNNR = '{customer}' AND VTWEG = '{DIRECT}'"):
                raise Refused(f"There is no direct customer {customer}")
        else:
            customer = self.ask(f"SELECT MIN(KUNNR) FROM KNVV WHERE VTWEG = '{DIRECT}' AND KDGRP = '02'")[0][0]
        wanted = wanted or CAL.on_or_after(day + dt.timedelta(days=42))
        if wanted <= day:
            raise Refused(f"The boat cannot be wanted by {wanted}: today is {day}")
        price = float(self.ask("SELECT p.KBETR FROM KONH AS h JOIN KONP AS p ON p.KNUMH = h.KNUMH "
                               f"WHERE h.KSCHL = 'PR00' AND h.VAKEY = '{VKORG}{DIRECT}{part}'")[0][0])
        e = Entry(self, day)
        key = e.number("VBAK", "VBELN", 1)
        e.add("VBAK", VBELN=key, AUART="OR", ERDAT=d(day), VKORG=VKORG, VTWEG=DIRECT, SPART=SPART, VKBUR=co.COUNTER_OFFICE[plant],
              KUNNR=customer, BSTNK="BOAT ORDER", VDATU=d(wanted), NETWR=price, WAERK=WAERS)
        e.add("VBAP", VBELN=key, POSNR="000010", MATNR=part, WERKS=plant, KWMENG=1.0, VRKME="EA", NETPR=price, NETWR=price)
        e.add("VBEP", VBELN=key, POSNR="000010", ETENR="0001", EDATU=d(wanted), WMENG=1.0, BMENG=1.0)
        name = self.ask(f"SELECT NAME1 FROM KNA1 WHERE KUNNR = '{customer}'")[0][0]
        e.said.append(f"Order {int(key)}: {text} for {name}, ${price:,.2f}, wanted by {wanted}")
        return key, e.write()

    def collect_deposit(self, day, number):
        o = self.order(number)
        if o["deposit"]:
            raise Refused("The deposit is already in")
        amount = money(o["net"] * co.DEPOSIT_PERCENT / 100)
        e = Entry(self, day)
        e.journal("DZ", 1400000001, "BKPF", "", [dict(acct=CASH, amt=amount),
                                                 dict(acct=DEPOSITS, amt=-amount, KUNNR=o["customer"], KDAUF=o["key"])])
        e.said.append(f"${amount:,.2f} in the bank. We owe the customer a boat for it")
        return e.write()

    def check_parts(self, _day, number):
        """What the order's boats still need, against the shelf less what other open travelers will take."""
        o = self.order(number)
        need, promised = defaultdict(float), defaultdict(float)
        mine = {r[0] for r in o["runs"]}
        for line in o["lines"]:
            if line["boat"] and not mine:
                for p, q, offcut in self.ask("SELECT l.PART, l.QTY, l.OFFCUT FROM BOM_LINES AS l JOIN BOMS AS b ON b.BOM = l.BOM "
                                             f"WHERE b.PART = '{line['part']}' AND b.PLANT = '{line['plant']}'"):
                    need[p, line["plant"]] += round(line["qty"] * float(q) * (1 + float(offcut) / 100), 3)
        opened = self.ask("SELECT r.RUN, b.PLANT, COUNT(*) FROM RUN_STEPS AS s JOIN RUNS AS r ON r.RUN = s.RUN JOIN BOMS AS b "
                          "ON b.BOM = r.BOM WHERE s.REPORT IS NULL GROUP BY r.RUN, b.PLANT")
        for run, plant, _n in opened:
            for p, q, _step in self.still_needed(run):
                (need if run in mine else promised)[p, plant] += q
        said, short, tight = [], 0, 0
        for (p, plant), q in need.items():
            x = self.part(p, plant)
            here, spare = q <= x["shelf"] + 0.0005, q <= x["shelf"] - promised[p, plant] + 0.0005
            short, tight = short + (not here), tight + (here and not spare)
            said.append(f"{'ok   ' if spare else 'TIGHT' if here else 'SHORT'} {x['text']}: needs {q:g} {x['unit']}, {x['shelf']:g} on the shelf"
                        + (f", {promised[p, plant]:g} promised to others" if promised[p, plant] else ""))
            if not spare:
                said += [f"        {float(q):g} more on purchase {po}, due {as_day(due)}" for po, q, due in self.ask(
                    "SELECT p.EBELN, p.MENGE, t.EINDT FROM EKPO AS p JOIN EKET AS t ON t.EBELN = p.EBELN AND t.EBELP = p.EBELP "
                    f"WHERE p.MATNR = '{p}' AND p.WERKS = '{plant}' AND t.WEMNG < t.MENGE")]
        said.append("Nothing more is needed" if not need else f"Kinds of parts missing: {short}" if short else "Every part is there"
                    + (f", but taking the ones marked TIGHT leaves another {TRAVELER} short" if tight else ""))
        return said

    def receive(self, day, number):
        """A purchase arrives, whole: onto the shelf at planned cost, owed to the supplier at the price agreed."""
        lines = sorted(self.ask("SELECT p.EBELP, p.MATNR, p.WERKS, p.MENGE, p.NETWR, t.WEMNG, h.LIFNR FROM EKPO AS p JOIN EKET AS t "
                                "ON t.EBELN = p.EBELN AND t.EBELP = p.EBELP JOIN EKKO AS h ON h.EBELN = p.EBELN "
                                f"WHERE p.EBELN = '{number}'"))
        if not lines:
            raise Refused(f"There is no purchase {number}")
        if any(float(x[5]) for x in lines):
            raise Refused("It already arrived")
        e, entry, plant, supplier = Entry(self, day), [], lines[0][2], lines[0][6]
        moved, values = e.move("101", plant, [(x[1], float(x[3])) for x in lines], +1, EBELN=number, EBELP=[x[0] for x in lines],
                               LIFNR=supplier)
        for i, ((item, part, _w, qty, price, _in, _s), value) in enumerate(zip(lines, values), 1):
            p, qty, price = self.part(part, plant), float(qty), float(price)
            ref = dict(MATNR=part, WERKS=plant, EBELN=number, EBELP=item)
            entry += [dict(acct=p["stock"], amt=value, MSL=qty, **ref), dict(acct=NOT_BILLED_YET, amt=-price, LIFNR=supplier, **ref)]
            if off := round(price - value, 2):
                entry.append(dict(acct=OFF_PRICE, amt=off, **ref))
            e.add("EKBE", EBELN=number, EBELP=item, VGABE="1", GJAHR=str(day.year), BELNR=moved, BUZEI=f"{i:06d}", BEWTP="E",
                  BWART="101", BUDAT=d(day), MENGE=qty, DMBTR=price, SHKZG="S")
            e.change("EKET", {"WEMNG": repr(qty)}, f"EBELN = '{number}' AND EBELP = '{item}' AND WEMNG = 0")
            e.said.append(f"{qty:g} {p['unit']} of {p['text']} on the shelf")
        e.journal("WE", 5000000001, "MKPF", moved, entry)
        return e.write()

    def open_traveler(self, day, number):
        o = self.order(number)
        if o["runs"]:
            raise Refused(f"It already has a {TRAVELER}: {int(o['runs'][0][0])}")
        if not o["deposit"]:
            raise Refused("The deposit is not in yet")
        e = Entry(self, day)
        for line in (x for x in o["lines"] if x["boat"]):
            bom = self.ask(f"SELECT BOM, VERSION, FROM_DAY FROM BOMS WHERE PART = '{line['part']}' AND PLANT = '{line['plant']}'")
            bom, version, _from = max((b for b in bom if as_day(b[2]) <= day), key=lambda b: int(b[1]))
            parts = self.ask(f"SELECT LINE, PART, QTY, OFFCUT, STEP FROM BOM_LINES WHERE BOM = '{bom}'")
            steps = self.ask(f"SELECT STEP, ERG FROM BOM_STEPS WHERE BOM = '{bom}'")
            for _ in range(round(line["qty"])):
                run = e.number("RUNS", "RUN", 1000001, width=12)
                e.add("RUNS", RUN=run, BOM=bom, QTY=1.0, OPENED=d(day), START_DAY=d(day),
                      DUE_DAY=d(CAL.add(day, co.MADE[line["part"]][4])), SALESORDER=o["key"], ORDERLINE=line["line"])
                for n, _erg in steps:
                    e.add("RUN_STEPS", RUN=run, STEP=int(n))
                for n, part, q, offcut, step in parts:
                    e.add("RUN_PARTS", RUN=run, LINE=int(n), PART=part, QTY=round(float(q) * (1 + float(offcut) / 100), 3), STEP=int(step))
                e.said.append(f"{TRAVELER.capitalize()} {int(run)}, from recipe {bom} version {version}: "
                              + " -> ".join(erg for _n, erg in sorted(steps, key=lambda s: int(s[0]))))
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
        step, erg, text, planned, makes, _report, cost_center, kind = todo[0]
        line = next(x for x in o["lines"] if x["line"] == _line)
        plant, part, qty = line["plant"], line["part"], float(qty)
        minutes = float(planned * qty if minutes is None else minutes)
        if minutes <= 0:
            raise Refused("A step takes more than zero minutes")
        person, name = self.builder(day, run, plant, kind, cost_center, person)
        e, ref = Entry(self, day), dict(AUFNR=run)
        goods = [(p, q) for p, q, at in self.still_needed(run) if at == step]
        cost = 0.0
        if goods:
            number, values = e.move("261", plant, goods, -1, **ref)
            lines = []
            for (p, q), v in zip(goods, values):
                lines += [dict(acct=PARTS_USED, amt=v, MATNR=p, WERKS=plant, MSL=q, **ref),
                          dict(acct=self.part(p, plant)["stock"], amt=-v, MATNR=p, WERKS=plant, MSL=-q)]
            e.journal("WA", 5000000001, "MKPF", number, lines)
            cost += sum(values)
        report, labor = e.number("RUN_STEPS", "REPORT", 1), money(minutes / 60 * co.LABOR_RATE)
        e.change("RUN_STEPS", {"DONE_DAY": literal(d(day)), "MINUTES": literal(minutes), "GOOD": literal(qty), "SCRAP": "0.0",
                               "REPORT": literal(report)}, f"RUN = '{run}' AND STEP = {step} AND REPORT IS NULL")
        e.add("RUN_CREW", RUN=run, STEP=step, PERSON=person)
        e.journal("CO", 200000001, "AFRU", report, [dict(acct=HOURS_USED, amt=labor, WERKS=plant, **ref),
                                                    dict(acct=HOURS_USED, amt=-labor, WERKS=plant, RCNTR=cost_center)])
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
        ref = dict(AUFNR=run)
        before = self.ask(f"SELECT SUM(HSL) FROM ACDOCA WHERE AUFNR = '{run}' AND RACCT IN ('{PARTS_USED.zfill(10)}', "
                          f"'{HOURS_USED.zfill(10)}')")[0][0]
        cost += float(before or 0)
        number, (value,) = e.move("101", plant, [(part, qty)], +1, **ref)
        e.journal("WE", 5000000001, "MKPF", number, [
            dict(acct=self.part(part, plant)["stock"], amt=value, MATNR=part, WERKS=plant, MSL=qty, **ref),
            dict(acct=OUTPUT, amt=-value, MATNR=part, WERKS=plant, MSL=-qty, **ref)])
        off = round(money(cost) - value, 2)
        if off:
            e.journal("SA", 100000001, "AUAK", run, [dict(acct=OFF_PLAN, amt=off, MATNR=part, WERKS=plant, **ref),
                                                     dict(acct=OUTPUT, amt=-off, MATNR=part, WERKS=plant, **ref)])
        waiting = float(self.ask(f"SELECT SUM(HSL) FROM ACDOCA WHERE AUFNR = '{run}' AND RACCT = '{UNFINISHED.zfill(10)}'")[0][0] or 0)
        if waiting:     # it was open at a month end, and stood on the books as an unfinished boat
            e.journal("SA", 100000001, "WIP", run, [dict(acct=UNFINISHED, amt=-waiting, MATNR=part, WERKS=plant, **ref),
                                                    dict(acct=UNFINISHED_MOVED, amt=waiting, MATNR=part, WERKS=plant, **ref)])
        serial = int(self.ask("SELECT MAX(SERNR) FROM OBJK")[0][0][3:8]) + 1
        hull = f"{co.BUILDER_CODE}{serial:05d}{'ABCDEFGHIJKL'[day.month - 1]}{day.year % 10}{day.year % 100:02d}"
        tag = e.number("OBJK", "OBKNR", 1)
        e.add("SER05", OBKNR=tag, PPAUFNR=run, PPPOSNR="0001", PPWERK=plant)
        e.add("OBJK", OBKNR=tag, OBZAE=1, MATNR=part, SERNR=hull, TASER="SER05")
        e.said.append(f"Finished: hull number {hull}. It cost ${cost:,.2f}, planned ${value:,.2f}")

    def deliver(self, day, number):
        o = self.order(number)
        if o["delivery"]:
            raise Refused(f"It was already delivered, on delivery {int(o['delivery'])}")
        waiting = [int(r[0]) for r in o["runs"] if any(s[5] is None for s in self.steps(r[0]))]
        if waiting or not o["runs"]:
            raise Refused(f"The boat is not finished: {TRAVELER} {waiting[0]} has steps left" if waiting else "The boat was never started")
        e, plant = Entry(self, day), o["lines"][0]["plant"]
        key = e.number("LIKP", "VBELN", 80000001)
        e.add("LIKP", VBELN=key, LFART="LF", ERDAT=d(day), VSTEL=plant, KUNNR=o["customer"], WADAT_IST=d(day))
        moved, values = e.move("601", plant, [(x["part"], x["qty"]) for x in o["lines"]], -1, VBELN_IM=key,
                               VBELP_IM=[x["line"] for x in o["lines"]], KUNNR=o["customer"])
        entry = []
        for i, (x, value) in enumerate(zip(o["lines"], values), 1):
            p = self.part(x["part"], plant)
            e.add("LIPS", VBELN=key, POSNR=x["line"], MATNR=x["part"], WERKS=plant, LGORT=p["place"], LFIMG=x["qty"],
                  VGBEL=o["key"], VGPOS=x["line"])
            e.add("VBFA", VBELV=o["key"], POSNV=x["line"], VBELN=key, POSNN=x["line"], VBTYP_V="C", VBTYP_N="J", RFMNG=x["qty"], ERDAT=d(day))
            e.add("VBFA", VBELV=key, POSNV=x["line"], VBELN=moved, POSNN=f"{i:06d}", VBTYP_V="J", VBTYP_N="R", RFMNG=x["qty"], ERDAT=d(day))
            entry += [dict(acct=COST_OF_SALES, amt=value, MATNR=x["part"], WERKS=plant, MSL=x["qty"], KDAUF=o["key"]),
                      dict(acct=p["stock"], amt=-value, MATNR=x["part"], WERKS=plant, MSL=-x["qty"])]
            if x["boat"]:
                hulls = [h for run, _b, _q, at in o["runs"] if at == x["line"] for h in self.hulls(run)]
                tag = e.number("OBJK", "OBKNR", 1)
                e.add("SER01", OBKNR=tag, LIEF_NR=key, POSNR=x["line"], DATUM=d(day), KUNDE=o["customer"], ANZSN=len(hulls))
                for n, hull in enumerate(hulls, 1):
                    e.add("OBJK", OBKNR=tag, OBZAE=n, MATNR=x["part"], SERNR=hull, TASER="SER01")
                e.said.append(f"Hull {', '.join(hulls)} is with its customer, on delivery {int(key)}")
        e.journal("WA", 5000000001, "MKPF", moved, entry)
        return e.write()

    def hulls(self, run):
        return [r[0] for r in self.ask("SELECT o.SERNR FROM SER05 AS s JOIN OBJK AS o ON o.OBKNR = s.OBKNR "
                                       f"WHERE s.PPAUFNR = '{run}'")]

    def invoice(self, day, number):
        o = self.order(number)
        if o["invoice"]:
            raise Refused(f"It was already invoiced: {int(o['invoice'])}")
        if not o["delivery"]:
            raise Refused("Nothing was delivered yet")
        state = self.ask(f"SELECT REGIO FROM KNA1 WHERE KUNNR = '{o['customer']}'")[0][0]
        rate = float(self.ask("SELECT p.KBETR FROM KONH AS h JOIN KONP AS p ON p.KNUMH = h.KNUMH "
                              f"WHERE h.KSCHL = 'MWST' AND h.VAKEY = 'US{state}'")[0][0])
        tax = money(o["net"] * rate / 100)
        gross, who, year = money(o["net"] + tax), dict(KUNNR=o["customer"], KDAUF=o["key"]), str(day.year)
        e = Entry(self, day)
        key = e.number("VBRK", "VBELN", 90000001)
        entry = [dict(acct=OWED_TO_US, amt=gross, **who)]
        for x in o["lines"]:
            e.add("VBRP", VBELN=key, POSNR=x["line"], MATNR=x["part"], FKIMG=x["qty"], NETWR=x["net"], VGBEL=o["delivery"],
                  VGPOS=x["line"], AUBEL=o["key"], AUPOS=x["line"])
            e.add("VBFA", VBELV=o["delivery"], POSNV=x["line"], VBELN=key, POSNN=x["line"], VBTYP_V="J", VBTYP_N="M", RFMNG=x["qty"], ERDAT=d(day))
            entry.append(dict(acct=SALES, amt=-x["net"], MATNR=x["part"], WERKS=x["plant"], MSL=-x["qty"], **who))
        if tax:
            entry.append(dict(acct=TAX_OWED, amt=-tax))
        e.add("VBRK", VBELN=key, FKART="F2", FKDAT=d(day), KUNRG=o["customer"], NETWR=o["net"], MWSBK=tax, WAERK=WAERS, BUKRS=BUKRS, BELNR=key)
        e.journal("RV", 0, "VBRK", key, entry, number=key)
        aside = [(x, money(x["net"] * co.WARRANTY_PERCENT / 100)) for x in o["lines"] if x["boat"]]
        e.journal("SA", 100000001, "WARTY", key, [
            dict(acct=account, amt=sign * amt, MATNR=x["part"], WERKS=x["plant"], KDAUF=o["key"])
            for x, amt in aside for account, sign in ((WARRANTY, 1), (WARRANTY_ASIDE, -1))])
        paid_year, paid, line, amount, _by = o["deposit"]
        ahead = -float(amount)
        used = e.journal("DA", 1600000001, "BKPF", "", [dict(acct=DEPOSITS, amt=ahead, **who), dict(acct=OWED_TO_US, amt=-ahead, **who)])
        e.settle(used, [(paid_year, paid, line), (year, used, "000001")])
        e.said.append(f"Invoice {int(key)}: ${o['net']:,.2f} and ${tax:,.2f} sales tax. The ${ahead:,.2f} deposit is used up, "
                      f"so ${gross - ahead:,.2f} is left to pay")
        return e.write()

    def collect(self, day, number):
        o = self.order(number)
        if not o["invoice"]:
            raise Refused("There is no invoice yet")
        due = self.ask(f"SELECT GJAHR, BELNR, DOCLN, HSL FROM ACDOCA WHERE KDAUF = '{o['key']}' AND RACCT = '{OWED_TO_US.zfill(10)}' "
                       "AND AUGBL IS NULL")
        if not due:
            raise Refused("It is already paid")
        rest = money(sum(float(r[3]) for r in due))
        e = Entry(self, day)
        paid = e.journal("DZ", 1400000001, "BKPF", "", [dict(acct=CASH, amt=rest),
                                                        dict(acct=OWED_TO_US, amt=-rest, KUNNR=o["customer"], KDAUF=o["key"])])
        e.settle(paid, [r[:3] for r in due] + [(str(day.year), paid, "000002")])
        e.said.append(f"${rest:,.2f} in the bank. The customer owes nothing")
        return e.write()

    def show(self, _day, number):
        o = self.order(number)
        said = [f"Order {int(o['key'])}, wanted by {o['wanted']}: " + ", ".join(self.part(x["part"], x["plant"])["text"] for x in o["lines"])]
        said.append(f"  deposit: {'entry ' + o['deposit'][1] if o['deposit'] else 'not in yet'}")
        for run, bom, _q, _line in o["runs"]:
            steps = self.steps(run)
            said.append(f"  {TRAVELER} {int(run)}, recipe {bom}: " + ", ".join(f"{s[1]} {'done' if s[5] else 'to do'}" for s in steps)
                        + "".join(f". Hull {h}" for h in self.hulls(run)))
        said.append(f"  delivery: {int(o['delivery']) if o['delivery'] else 'not yet'}, invoice: {int(o['invoice']) if o['invoice'] else 'not yet'}")
        owed = self.ask(f"SELECT SUM(HSL) FROM ACDOCA WHERE KDAUF = '{o['key']}' AND RACCT IN ('{OWED_TO_US.zfill(10)}', "
                        f"'{DEPOSITS.zfill(10)}') AND AUGBL IS NULL")[0][0]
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
    for n in range(len(co.MADE[part][6])):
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
