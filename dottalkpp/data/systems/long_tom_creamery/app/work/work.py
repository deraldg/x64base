#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: what the creamery's input forms do: one step of its daily work, in the app's data copy
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: python -I work.py <request> <answer>
"""The app runs this when a button on an input form is pressed (gui/uidef/uidef_work.hpp says how).

No rule of the company is here. Each form is a step of scripts/ltc_office.py, and this only hands it what was typed. How that is asked and answered,
and how a form can be tried without writing, is in the kit: company_kit/app_desk.py.
"""
from __future__ import annotations

import html
import sys
from collections import defaultdict
from pathlib import Path

LTC = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(LTC / "scripts"))
from ltc_office import Dairy, key10  # noqa: E402  (also puts the kit on the path)
from company_kit import app_desk  # noqa: E402
from company_kit.app_desk import table, usd  # noqa: E402
from company_kit.steps import Refused, as_day  # noqa: E402

DATA = LTC.parents[1]       # dottalkpp/data, where the engine runs


class Desk(app_desk.Desk):
    firm, motto, color = "Long Tom Creamery", "Organic yogurt and aged cheese. Veneta, Oregon", "#2f5d8a"
    fiction = "Long Tom Creamery is a made-up company, for learning. This is not a real "

    def steps(self, today):
        order, run, dairy = self["ORDER"], f"{int(self['RUN'] or 0):012d}", self.office
        return {
            "MILK": lambda: dairy.milk_in(today(), self["FARM"], self.number("POUNDS")),
            "VAT": lambda: dairy.start_vat(today(), self["PART"]),
            "WORK": lambda: dairy.work_run(today(), run, self.number("MINUTES"), self["PERSON"] or None, self.number("LOST", 0)),
            "LAB": lambda: dairy.lab(today(), self["BATCH"], not self["FAILED"]),
            "THROW": lambda: dairy.throw_out(today()),
            "RECALL": lambda: self.recall(),
            "NEWORDER": lambda: dairy.take_order(today(), self["CUSTOMER"], self.goods(3), self.date("WANTED"), self["THEIR_NO"])[1],
            "LOAD": lambda: dairy.load(today(), order),
            "INVOICE": lambda: self.invoice(today(), order),
            "COLLECT": lambda: dairy.collect(today(), order),
            "CREDIT": lambda: dairy.credit(today(), order, self["PART"], self.number("QTY", 0)),
            "BUY": lambda: dairy.buy(today(), dairy.co.PLANT, self.goods(3))[1],
            "ARRIVED": lambda: dairy.receive(today(), self["PURCHASE"]),
            "BILL": lambda: dairy.take_bill(today(), self["PURCHASE"])[1],
            "PAYBILL": lambda: dairy.pay_bill(today(), self["BILL"]),
            "PAPER": lambda: self.invoice_paper(key10(self["INVOICE"])),
            "SHEET": lambda: self.sheet_paper(run),
        }

    def invoice(self, day, order):
        said = self.office.invoice(day, order)
        if not self.office.data.only_try:
            self.invoice_paper(self.office.ask(f"SELECT INVOICE FROM INVOICES WHERE SALESORDER = '{key10(order)}'")[0][0])
        return said

    # ---- the papers
    def invoice_paper(self, key):
        ask = self.office.ask
        found = ask("SELECT i.SALESORDER, i.DAY, o.THEIR_NO, c.NAME, c.STREET, c.CITY, c.STATE, c.ZIP FROM INVOICES AS i JOIN ORDERS AS o ON o.SALESORDER = i.SALESORDER "
                    f"JOIN CUSTOMERS AS c ON c.CUSTOMER = o.CUSTOMER WHERE i.INVOICE = '{key}'")
        if not found:
            raise Refused(f"There is no invoice {key}")
        order, day, their_no, name, street, city, state, zip_code = found[0]
        sent, batches = self.office.sent(order), defaultdict(list)
        for line, batch in ask(f"SELECT ORDERLINE, BATCH FROM MOVES WHERE SALESORDER = '{order}' AND KIND = 'SHIPPED'"):
            batches[int(line)].append(str(int(batch)))
        rows, total = [], 0.0
        for line, part, asked, price in self.office.lines(order):
            qty = sent.get(line, 0)
            total += round(qty * price, 2)
            rows.append((self.office.name(part), ", ".join(batches[line]), f"{asked:,g}", f"{qty:,g}", usd(price), usd(qty * price)))
        left = sum(float(r[0]) for r in ask(f"SELECT AMOUNT FROM ENTRY_LINES WHERE SALESORDER = '{order}' AND ACCOUNT = '121000'"))
        off = sum(float(r[0]) for r in ask("SELECT l.AMOUNT FROM ENTRY_LINES AS l JOIN ENTRIES AS e ON e.ENTRY = l.ENTRY "
                                           f"WHERE l.SALESORDER = '{order}' AND l.ACCOUNT = '121000' AND e.KIND = 'CREDIT'"))
        ends = [("Total", total), *([("Off for expired tubs", off)] if off else []), ("Paid so far", left - total - off), ("Still to pay", left)]
        body = table(("What", "Batch", "Asked for", "Sent", "Price", "Together"), rows)
        body += "<table class=ends>" + "".join(f"<tr{' class=big' if t in ('Total', 'Still to pay') else ''}><td>{t}<td>{usd(v)}" for t, v in ends) + "</table>"
        to = "<br>".join(html.escape(x or "") for x in (name, street, f"{city}, {state} {zip_code}"))
        head = f"<div class=two><p><b>To</b><br>{to}<p>Order {int(order)}{', yours ' + html.escape(their_no) if their_no else ''}<br>Sent {as_day(day)}</div>"
        self.page(f"invoice-{int(key)}", f"Invoice {int(key)}", head + body, "invoice.")
        return [f"Invoice {int(key)} for {name}: ${total:,.2f}, ${left:,.2f} still to pay"]

    def sheet_paper(self, run):
        ask, office = self.office.ask, self.office
        found = ask(f"SELECT r.QTY, r.OPENED, p.NAME, r.BOM FROM RUNS AS r JOIN BOMS AS b ON b.BOM = r.BOM JOIN PARTS AS p ON p.PART = b.PART WHERE r.RUN = '{run}'")
        if not found:
            raise Refused(f"There is no vat sheet {run}")
        qty, opened, name, bom = found[0]
        done = {int(r[0]): (r[1], r[2]) for r in ask("SELECT s.STEP, s.DONE_DAY, p.NAME FROM RUN_STEPS AS s JOIN RUN_CREW AS c ON c.RUN = s.RUN AND c.STEP = s.STEP "
                                                     f"JOIN PEOPLE AS p ON p.PERSON = c.PERSON WHERE s.RUN = '{run}'")}
        parts = defaultdict(list)
        for step, text, need, unit in ask(f"SELECT r.STEP, p.NAME, r.QTY, p.UNIT FROM RUN_PARTS AS r JOIN PARTS AS p ON p.PART = r.PART WHERE r.RUN = '{run}'"):
            parts[int(step)].append(f"{float(need):,g} {unit} {text}")
        rows = []
        for step, erg, work, minutes, makes, *_rest in office.steps(run):
            who = done.get(step)
            rows.append((step, erg, work, "; ".join(parts[step]) or "none", f"{minutes * float(qty) / 60:.3g} h", makes, f"{who[1]}, {as_day(who[0])}" if who else ""))
        batches = [(("In" if float(q) < 0 else "Out"), int(b), text, f"{abs(float(q)):,g}", str(as_day(by))) for b, text, q, by in ask(
            f"SELECT m.BATCH, p.NAME, m.QTY, b.USE_BY FROM MOVES AS m JOIN PARTS AS p ON p.PART = m.PART JOIN BATCHES AS b ON b.BATCH = m.BATCH WHERE m.RUN = '{run}'")]
        body = table(("Step", "Erg", "Work", "Takes in", "Time", "Hands on", "Done by"), rows, left=True)
        if batches:
            body += "<h2>Batches</h2>" + table(("Way", "Batch", "What", "How many", "Good until"), batches, left=True)
        head = f"<div class=two><p><b>{html.escape(name)}</b><br>How many: {float(qty):,g}<br>Recipe {bom}<p>Started {as_day(opened)}</div>"
        self.page(f"vat-{int(run)}", f"Vat sheet {int(run)}", head + body, "work order.")
        return [f"Vat sheet {int(run)}: {name}, {len(done)} of {len(rows)} steps done"]

    def recall(self):
        r = self.office.recall(self["BATCH"])
        stores, sent = {s[0] for s in r["stores"]}, sum(s[4] for s in r["stores"])
        here = sum(b[4] for b in r["batches"])
        body = (f"<p>Batch {r['batch']}, {html.escape(r['name'])}: made {r['made']}, good until {r['use_by']}. Nobody knows yet what is wrong. It may be the milk, so everything made from that "
                f"milk has to come back: <b>{len(r['batches'])} batches. {len(stores)} stores got {sent:,.0f} of them, and {here:,.0f} are still here and must not leave.</b></p>"
                "<h2>The milk</h2>" + table(("Milk batch", "Farm", "Picked up", "Pounds"), [(b, farm, day, f"{q:,.0f}") for b, farm, day, q in r["milk"]], left=True)
                + "<h2>Everything made from it</h2>" + table(("Batch", "What", "Made", "How many", "Still here"), [(b, what, day, f"{q:,.0f}", f"{left:,.0f}") for b, what, day, q, left in r["batches"]], left=True)
                + "<h2>Everyone to call</h2>" + (table(("Store", "City", "What", "Batch", "How many"), [(*s[:4], f"{s[4]:,.0f}") for s in r["stores"]], left=True) if stores else "<p>Nothing has left yet."))
        self.page(f"recall-{r['batch']}", f"Recall from batch {r['batch']}", body, "recall.")
        each = defaultdict(float)
        for store, _city, _what, _batch, qty in r["stores"]:
            each[store] += qty
        return [f"Batch {r['batch']}, {r['name']}, made {r['made']}", "", "The milk in it: " + ("; ".join(f"batch {b} from {farm}" for b, farm, _day, _q in r["milk"]) or "the milk of day one"),
                "", f"To call back: {len(r['batches'])} batches made from that milk. {here:,.0f} are still here and must not leave.", *(f"  {b}  {what}" for b, what, _day, _q, _left in r["batches"]),
                "", f"To call: {len(stores)} stores, {sent:,.0f} tubs, cups and wheels in all", *(f"  {qty:>7,.0f}  {store}" for store, qty in sorted(each.items()))]


if __name__ == "__main__":
    raise SystemExit(app_desk.main(Desk, Dairy, DATA))
