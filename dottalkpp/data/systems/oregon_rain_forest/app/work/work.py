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
command line uses, and this only hands it what was typed. How that is asked and answered, and how a form can be tried
without writing, is in the kit: company_kit/app_desk.py.
"""
from __future__ import annotations

import html
import re
import sys
from collections import defaultdict
from pathlib import Path

ORF = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ORF / "scripts"))
from orf_loop import DATA, Refused, as_day  # noqa: E402  (also puts the kit on the path)
from orf_office import Office  # noqa: E402
from company_kit import app_desk  # noqa: E402
from company_kit.app_desk import table, usd  # noqa: E402


class Desk(app_desk.Desk):
    firm, motto = "Oregon Rain Forest LLC", "Small boats for Oregon's waters. Bend, Medford and Portland"
    fiction = "Oregon Rain Forest LLC is a made-up company, for learning. This is not a real "
    free_text = ("NAME", "STREET", "CITY")

    def steps(self, today):
        order, run, shop = self["ORDER"], f"{int(self['RUN'] or 0):012d}", self.office
        return {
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
        }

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


if __name__ == "__main__":
    raise SystemExit(app_desk.main(Desk, Office, DATA))
