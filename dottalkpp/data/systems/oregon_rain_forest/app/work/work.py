#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: what the boat company's input forms do: one step of the running loop, in the app's data copy
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: python -I work.py <request> <answer>
"""The app runs this when a button on an input form is pressed (gui/uidef/uidef_work.hpp says how).

No rule of the company is here. Each form is a step of scripts/orf_office.py or scripts/orf_loop.py, the same ones the
command line uses, and this only hands it what was typed. It tells them two things they could not know: where the
app's tables are, and that a form can be tried: then the step is rehearsed and rolled back, and nothing is written.

One dottalkpp program answers all the questions of a step, through a pipe, so a step takes about a second.
UIDEF_ENGINE names that program; the launcher sets it.
"""
from __future__ import annotations

import datetime as dt
import html
import os
import re
import subprocess
import sys
import time
import traceback
from collections import defaultdict
from pathlib import Path

ORF = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ORF / "scripts"))
import orf_company as co  # noqa: E402
from orf_loop import DATA, Engine, Refused, as_day  # noqa: E402
from orf_office import Office  # noqa: E402
from orf_schema import T  # noqa: E402

PRIVATE = ("PAYRATES", "PAYLINES")      # not in the app
FICTION = "Oregon Rain Forest LLC is a made-up company, for learning. This is not a real "


class AppEngine(Engine):
    """The app's data copy, through one dottalkpp program that stays open for the whole step."""

    def __init__(self, program, dbf, lmdb, only_try):
        self.only_try, self.wrote, self.count = only_try, False, 0
        if not Path(program).is_file():
            raise Refused(f"The program that writes the tables is not at {program or '(UIDEF_ENGINE is empty)'}. Start the app with its launcher.")
        self.engine = subprocess.Popen([str(program)], cwd=DATA, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                       text=True, encoding="utf-8", errors="replace", bufsize=1)
        lines = [f"SET PATH DBF {dbf}", f"SET PATH INDEXES {dbf}", f"SET PATH LMDB {lmdb}"]
        for area, table in enumerate((t for t in T if t not in PRIVATE), 1):
            lines += [f"SELECT {area}", f"USE {table}"]
        said = self.run([*lines, "SET MODE SQL"], None)
        if (opened := sum("Opened " in line for line in said)) != len(T) - len(PRIVATE):
            raise RuntimeError(f"only {opened} of the company's tables could be opened:\n" + "\n".join(said[-12:]))

    def run(self, lines, _tables):
        self.count += 1
        mark = f"=={self.count}==done=="
        try:
            self.engine.stdin.write("\n".join([*lines, f"ECHO {mark}"]) + "\n")
            self.engine.stdin.flush()
        except OSError:
            raise RuntimeError("the program that writes the tables stopped") from None
        out = []
        for line in self.engine.stdout:
            line = line.rstrip("\r\n")
            if line.endswith(mark):
                return out
            out.append(line)
        raise RuntimeError("the program that writes the tables stopped:\n" + "\n".join(out[-12:]))

    def write(self, statements):
        self._transaction(statements, "ROLLBACK")
        if not self.only_try:
            self._transaction(statements, "COMMIT")
            self.wrote = True

    def close(self):
        try:
            self.engine.stdin.close()
            self.engine.wait(20)
        except (OSError, subprocess.TimeoutExpired):
            self.engine.kill()


class OneAtATime:
    """Two windows of the app must not take the same number: the second waits until the first step is done."""

    def __init__(self, folder):
        self.path = Path(folder) / "busy"

    def __enter__(self):
        for _ in range(100):
            try:
                self.path.mkdir()
                return self
            except FileExistsError:
                if time.time() - self.path.stat().st_mtime > 600:       # left behind by a step that was cut off
                    return self
                time.sleep(0.2)
        raise Refused("Another window of this app is busy with a step. Try again in a moment.")

    def __exit__(self, *_):
        try:
            self.path.rmdir()
        except OSError:
            pass


# ------------------------------------------------------------------ the forms
class Desk:
    def __init__(self, office, asked, papers):
        self.office, self.asked, self.papers, self.pages, self.day = office, asked, papers, [], None

    def __getitem__(self, name):
        return self.asked.get(name, "")

    def date(self, name):
        try:
            return as_day(self[name]) if self[name] else None
        except ValueError:
            raise Refused(f"{self[name]} is not a day. Write it as 2026-01-15") from None

    def number(self, name, otherwise=None):
        try:
            return float(self[name]) if self[name] else otherwise
        except ValueError:
            raise Refused(f"{self[name]} is not a number") from None

    def goods(self, n):
        """The parts and quantities of a form with several: PART1 and QTY1, and so on."""
        out = []
        for i in range(1, n + 1):
            if part := self[f"PART{i}"]:
                qty = self.number(f"QTY{i}")
                if qty is None:
                    raise Refused(f"How many of {part}?")
                if part in dict(out):
                    raise Refused(f"{part} is on the form twice")
                out.append((part, qty))
        return out

    def do(self, form):
        today = lambda: self.office.today(self.date("DAY"))  # noqa: E731
        order, run, shop = self["ORDER"], f"{int(self['RUN'] or 0):012d}", self.office
        step = {
            "NEWORDER": lambda: self.new_order(today()),
            "NEWCUSTOMER": lambda: shop.add_customer(today(), self["NAME"], self["STREET"], self["CITY"], self["STATE"], self["ZIP"], "GUIDE" if self["GUIDE"] else "FAMILY")[1],
            "DEPOSIT": lambda: shop.collect_deposit(today(), order),
            "CHECK": lambda: shop.check_parts(None, order),
            "BUYMISSING": lambda: shop.buy_missing(today(), order)[1],
            "OPEN": lambda: shop.open_traveler(today(), order),
            "WORK": lambda: shop.work_run(today(), run, self.number("MINUTES"), self["PERSON"] or None),
            "DELIVER": lambda: shop.deliver(today(), order),
            "INVOICE": lambda: self.invoice(today(), order),
            "COLLECT": lambda: shop.collect(today(), order),
            "MAKE": lambda: self.make(today()),
            "TRUCK": lambda: shop.send_truck(today(), self.goods(2)),
            "BUY": lambda: shop.buy(today(), self["PLANT"], self.goods(3))[1],
            "ARRIVED": lambda: shop.receive(today(), self["PURCHASE"]),
            "BILL": lambda: shop.take_bill(today(), self["PURCHASE"])[1],
            "PAYBILL": lambda: shop.pay_bill(today(), self["BILL"]),
            "PAPER": lambda: self.invoice_paper(f"{int(self['INVOICE'] or 0):010d}"),
            "TRAVELER": lambda: self.traveler_paper(run),
        }.get(form)
        if not step:
            raise Refused(f"This app has no step {form}")
        return step()

    def new_order(self, day):
        gear = [(self["GEAR"], self.number("GEAR_QTY", 1))] if self["GEAR"] else []
        return self.office.order_boat(day, self["BOAT"], self["CUSTOMER"], self.date("WANTED"), self["OUTLET"] or None, bool(self["TRAILER"]), bool(self["MOTOR"]),
                                      [o for o in (self["OPTION1"], self["OPTION2"]) if o], gear)[1]

    def make(self, day):
        found = self.office.ask(f"SELECT PART, PLANT FROM BOMS WHERE BOM = '{re.sub('[^A-Za-z0-9-]', '', self['BOM'])}'")
        if not found:
            raise Refused("Pick what to make")
        return self.office.make(day, *found[0], self.number("QTY", 1))

    def invoice(self, day, order):
        said = self.office.invoice(day, order)
        if not self.office.data.only_try:
            key = self.office.ask(f"SELECT INVOICE FROM INVOICES WHERE SALESORDER = '{int(order):010d}'")[0][0]
            self.invoice_paper(key)
        return said

    # ---- the papers, as pages to print
    def page(self, name, title, body, what):
        path = self.papers / f"{name}.html"
        self.papers.mkdir(parents=True, exist_ok=True)
        path.write_text(PAGE.format(title=html.escape(title), body=body, what=FICTION + what), encoding="utf-8")
        self.pages.append(path)

    def invoice_paper(self, key):
        found = self.office.ask("SELECT i.SALESORDER, i.DAY, i.TAX, o.SHIPPING, c.NAME, c.STREET, c.CITY, c.STATE, c.ZIP FROM INVOICES AS i JOIN ORDERS AS o "
                                f"ON o.SALESORDER = i.SALESORDER JOIN CUSTOMERS AS c ON c.CUSTOMER = o.CUSTOMER WHERE i.INVOICE = '{key}'")
        if not found:
            raise Refused(f"There is no invoice {key}")
        order, day, tax, shipping, name, street, city, state, zip_code = found[0]
        lines = sorted(self.office.ask("SELECT l.LINE, p.NAME, l.QTY, l.PRICE FROM ORDER_LINES AS l JOIN PARTS AS p ON p.PART = l.PART "
                                       f"WHERE l.SALESORDER = '{order}'"), key=lambda r: int(r[0]))
        hulls = [r[0] for r in self.office.ask(f"SELECT h.HULL FROM HULLS AS h JOIN RUNS AS r ON r.RUN = h.RUN WHERE r.SALESORDER = '{order}'")]
        # what was owed when it was sent, less what is owed now
        owed = self.office.ask(f"SELECT AMOUNT FROM ENTRY_LINES WHERE SALESORDER = '{order}' AND ACCOUNT = '121000'")
        net = sum(round(float(q) * float(p), 2) for _l, _n, q, p in lines) + float(shipping)
        total, left = net + float(tax), sum(float(r[0]) for r in owed)
        rows = [(n, f"{float(q):g}", usd(float(p)), usd(float(q) * float(p))) for _l, n, q, p in lines]
        body = table(("What", "How many", "Price", "Together"), rows)
        ends = ([("Shipping", float(shipping))] if float(shipping) else []) + [("Sales tax", float(tax)), ("Total", total), ("Paid so far", left - total), ("Still to pay", left)]
        body += "<table class=ends>" + "".join(f"<tr{' class=big' if t in ('Total', 'Still to pay') else ''}><td>{t}<td>{usd(v)}" for t, v in ends) + "</table>"
        to = "<br>".join(html.escape(x or "") for x in (name, street, f"{city}, {state} {zip_code}"))
        head = f"<div class=two><p><b>To</b><br>{to}<p>Order {int(order)}<br>Sent {as_day(day)}" + (f"<br>Hull number {', '.join(hulls)}" if hulls else "") + "</div>"
        self.page(f"invoice-{int(key)}", f"Invoice {int(key)}", head + body, "invoice.")
        return [f"Invoice {int(key)} for {name}: ${total:,.2f}, ${left:,.2f} still to pay"]

    def traveler_paper(self, run):
        found = self.office.ask("SELECT r.QTY, r.SALESORDER, r.OPENED, r.DUE_DAY, p.NAME, r.BOM FROM RUNS AS r JOIN BOMS AS b ON b.BOM = r.BOM JOIN PARTS AS p "
                                f"ON p.PART = b.PART WHERE r.RUN = '{run}'")
        if not found:
            raise Refused(f"There is no traveler {run}")
        qty, order, opened, due, name, bom = found[0]
        done = {int(r[0]): (r[1], r[2]) for r in self.office.ask("SELECT s.STEP, s.DONE_DAY, p.NAME FROM RUN_STEPS AS s JOIN RUN_CREW AS c ON c.RUN = s.RUN AND c.STEP = s.STEP "
                                                                 f"JOIN PEOPLE AS p ON p.PERSON = c.PERSON WHERE s.RUN = '{run}'")}
        parts = defaultdict(list)
        for step, text, need, unit in self.office.ask(f"SELECT r.STEP, p.NAME, r.QTY, p.UNIT FROM RUN_PARTS AS r JOIN PARTS AS p ON p.PART = r.PART WHERE r.RUN = '{run}'"):
            parts[int(step)].append(f"{float(need):g} {unit} {text}")
        rows = []
        for step, erg, work, minutes, makes, *_rest in self.office.steps(run):
            who = done.get(step)
            rows.append((step, erg, work, "; ".join(parts[step]) or "none", f"{minutes * float(qty) / 60:.3g} h", makes, f"{who[1]}, {as_day(who[0])}" if who else ""))
        head = (f"<div class=two><p><b>{html.escape(name)}</b><br>How many: {float(qty):g}<br>Recipe {bom}<p>"
                f"{'For order ' + str(int(order)) if order else 'For the shelf'}<br>Opened {as_day(opened)}<br>Due {as_day(due)}</div>")
        self.page(f"traveler-{int(run)}", f"Traveler {int(run)}", head + table(("Step", "Erg", "Work", "Takes in", "Time", "Hands on", "Done by"), rows, left=True), "work order.")
        return [f"Traveler {int(run)}: {name}, {len(done)} of {len(rows)} steps done"]


def usd(v):
    return f"{'-' if v < -0.004 else ''}${abs(v):,.2f}"


def table(heads, rows, left=False):
    cells = lambda tag, row: "".join(f"<{tag}>{html.escape(str(c))}" for c in row)  # noqa: E731
    return f"<table class={'left' if left else 'money'}><tr>{cells('th', heads)}" + "".join(f"<tr>{cells('td', r)}" for r in rows) + "</table>"


PAGE = """<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>{title}</title>
<style>body{{font:15px/1.5 system-ui,sans-serif;color:#17251f;max-width:52rem;margin:2.5rem auto;padding:0 1rem}}
h1{{font-size:1.7rem;margin:0 0 1rem}} .firm{{border-bottom:3px solid #1f5c45;padding-bottom:.6rem;margin-bottom:1.5rem}} .firm b{{font-size:1.15rem}}
.two{{display:flex;justify-content:space-between;gap:2rem}} table{{border-collapse:collapse;width:100%;margin:1rem 0}} th{{text-align:left;border-bottom:2px solid #17251f}}
th,td{{padding:.35rem .5rem;vertical-align:top}} td{{border-bottom:1px solid #cdd8d2}} .money th:not(:first-child),.money td:not(:first-child),.ends td:last-child{{text-align:right;font-variant-numeric:tabular-nums}}
.ends{{width:20rem;margin-left:auto}} .big{{font-weight:700}} small{{color:#4a5a53}} @media print{{body{{margin:0}}}}</style>
<div class=firm><b>Oregon Rain Forest LLC</b><br>Small boats for Oregon's waters. Bend, Medford and Portland</div>
<h1>{title}</h1>{body}<p><small>{what} PSAP is not affiliated with or endorsed by SAP SE.</small></html>
"""


def books(office):
    """What the step put in the books, account by account."""
    entry = getattr(office, "entry", None)
    if not entry or not entry.rows["ENTRY_LINES"]:
        return []
    at = {c[0]: i for i, c in enumerate(T["ENTRY_LINES"]["cols"])}
    total = defaultdict(float)
    for r in entry.rows["ENTRY_LINES"]:
        total[r[at["ACCOUNT"]]] += r[at["AMOUNT"]]
    names = dict(office.ask("SELECT ACCOUNT, NAME FROM ACCOUNTS"))
    lines = [f"  {names[a]:<44}{v:>14,.2f}" for a, v in sorted(total.items()) if abs(v) > 0.004]
    return ["", "In the books:"] + lines if lines else []


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    request, answer = map(Path, sys.argv[1:])
    asked = dict(line.partition("=")[::2] for line in request.read_text(encoding="utf-8").splitlines() if "=" in line)
    form, only_try, data = asked.pop("form"), asked.pop("try") == "1", None
    lmdb = Path(asked.pop("lmdb"))
    # a box holds a key, a name or a number: nothing the SQL below could take for its own
    if any("'" in v for k, v in asked.items() if k not in ("NAME", "STREET", "CITY", "dbf")):
        raise SystemExit("a key has no quote in it")
    try:
        with OneAtATime(request.parent):
            data = AppEngine(os.environ.get("UIDEF_ENGINE", ""), asked.pop("dbf"), lmdb, only_try)
            office = Office(data)
            desk = Desk(office, asked, lmdb / "papers")
            said = desk.do(form)
            entry = getattr(office, "entry", None)
            day = [f"Dated {entry.day}"] if entry else []
            wrote = [x for x in said if x.startswith("wrote ")]
            text = [x for x in said if not x.startswith("wrote ")] + books(office) + [""] + day
            if only_try and entry:
                text = ["Only tried. Nothing was written. It would do this:", ""] + text
            elif wrote:
                text += ["W" + x[1:] for x in wrote]
            text += [f"OPEN {p}" for p in desk.pages]
            first = "OK"
    except Refused as no:
        first, text = "NO", [f"Not done: {no}", "Nothing was written."]
    except Exception as wrong:  # noqa: BLE001  (whatever it is, the form must say it)
        traceback.print_exc()
        sure = "Nothing was written." if data and not data.wrote else "Look at the lists before you do it again."
        first, text = "WRONG", ["Something went wrong. " + sure, "", str(wrong)]
    finally:
        if data and hasattr(data, "engine"):
            data.close()
    part = answer.with_suffix(".part")
    part.write_text("\n".join([first, *text]) + "\n", encoding="utf-8")
    os.replace(part, answer)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
