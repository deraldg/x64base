#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the papers of Cascade V2's sales that a customer gets: quotes, invoices and packing slips, as pages to print
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: cascade_quotes.py; systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_quotes_test.py
"""What Cascade V2 prints for a customer. It only reads. Each paper is a page for the browser, which prints it or saves it as a PDF. The rules:

  A QUOTE         has each price, when it can be ready, until when it is good, and a place to sign. Not what the goods cost us, and not what our lists say.
  AN INVOICE      has the lines it was written with (Invoice_Lines), so it says the same whenever it is printed. Each tax says its rate, or why there is none, and our
                  number with that office. What was paid since is on it, and what is left.
  A PACKING SLIP  has what is in the box, what comes later, and the lots. It has no prices, as others than the buyer open boxes. One that is packed and
                  has not left can be printed.
  WHO IT IS FROM  is the company whose paper it is. The customer's name and address are those of today.
"""
from __future__ import annotations

import datetime as dt
import html

from cascade_places import SMALL, num, whole
from company_kit.app_desk import table
from company_kit.steps import Refused


def readable(day):
    """May 9, 2026: a customer abroad can read 05/09 in two ways."""
    return f"{(d := dt.date.fromisoformat(str(day))):%B} {d.day}, {d.year}" if day else ""


def many(v):
    return f"{v:,.6f}".rstrip("0").rstrip(".")


def under(*lines):
    """Lines of text, one below the other, without the empty ones."""
    return "<br>".join(html.escape(str(x)) for x in lines if x)


class Papers:
    """It needs self.ask, and what Money and Seller have."""

    def sender(self, firm):
        """(the company's name, the line under it)"""
        where, tax = self.ask(f"SELECT City FROM CASCADE_Sites WHERE Company_ID = {firm['id']} AND Active = 1 ORDER BY Site_ID"), self.ask(f"SELECT Company_ID, Tax_Number FROM CASCADE_Companies WHERE Company_ID = {firm['id']}")[0][1]
        return firm["name"], ". ".join(x for x in (where[0][0] if where else "", f"Tax number {tax}" if tax else "") if x)

    def address(self, customer):
        name, person, street, city, state, code = self.ask(f"SELECT Customer_Name, Contact_Name, Address, City, State, Zip FROM CASCADE_Customers WHERE Customer_ID = {customer}")[0]
        return under(name, person, street, f"{city or ''}, {state or ''} {code or ''}".strip(" ,"))

    @staticmethod
    def top(who, about):
        """The customer on the left, and [(what, value)] on the right."""
        return f"<div class=two><p>{who}</p><p>" + "<br>".join(f"{html.escape(k)}: <b>{html.escape(str(v))}</b>" for k, v in about if v) + "</p></div>"

    @staticmethod
    def ends(rows):
        """The sums below the lines. The last one is what counts."""
        return "<table class=ends>" + "".join(f"<tr{' class=big' if k == len(rows) else ''}><td>{html.escape(a)}<td>{html.escape(b)}" for k, (a, b) in enumerate(rows, 1)) + "</table>"

    def paper(self, kind, n):
        """(file name, title, body, who it is from, the line under that, what is said below) of a quote, an invoice or a packing slip."""
        return {"quote": self.quote_paper, "invoice": self.invoice_paper, "shipment": self.packing_slip}[kind](n)

    def quote_paper(self, n):
        found = self.ask("SELECT Quote_Number, Customer_ID, Quote_Date, Valid_Until, Status, Subtotal, Tax_Amount, Total_Amount, Company_ID, Currency_ID, Employee_ID, Note, Old_Quote FROM CASCADE_Quotes "
                         f"WHERE Quote_ID = {n} AND Status <> 'DRAFT'")
        if not found:
            raise Refused(f"There is no quote {n}")
        no, customer, day, until, state, goods, tax, total, company, money, rep, note, old = found[0]
        money, show = whole(money), lambda v: self.show(num(v), whole(money))
        who = self.ask(f"SELECT First_Name, Last_Name, Position, Email, Phone FROM CASCADE_Employees WHERE Employee_ID = {whole(rep) or 0}")
        terms = self.ask(f"SELECT Customer_ID, Payment_Terms FROM CASCADE_Customers WHERE Customer_ID = {whole(customer)}")[0][1] or ""
        rows = [(self.goods_name(what, sku), many(num(qty)), show(price), show(each), "" if kind == "SERVICE" else "from stock" if not whole(ready) else f"about {whole(ready)} day{'s' if whole(ready) > 1 else ''}")
                for sku, what, kind, qty, price, each, ready in self.ask(
                    f"SELECT i.SKU, i.Description, i.Item_Type, l.Qty_Quoted, l.Unit_Price, l.Line_Total, l.Ready_Days FROM CASCADE_Quote_Lines l JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE l.Quote_ID = {n} ORDER BY l.Line_Number")]
        over = {"ORDERED": "This quote was ordered.", "DECLINED": "This quote was declined.", "REPLACED": "This quote was replaced by a newer one."}.get(state)
        body = (f"<p><b>{over}</b></p>" if over else "") + self.top(self.address(whole(customer)), [("Quote", no), ("Date", readable(day)), ("Good until", readable(until)), ("In place of", old)])
        body += table(("What", "How many", "Each", "Together", "Leaves after your order"), rows)
        body += self.ends([("Goods", show(goods)), ("Sales tax, estimated", show(tax)), ("Total", show(total))] if num(tax) else [("Total", show(total))])
        body += f"<p>{html.escape(note)}</p>" if note else ""
        body += f"<p>{self.to_pay(terms)} The days are an estimate, and nothing is reserved until you order.</p>"
        body += (f"<p>Your contact: {html.escape(f'{who[0][0]} {who[0][1]}, {who[0][2]}')}<br>{under(who[0][3], who[0][4])}</p>" if who else "")
        body += f"<p>To order, sign here or send us an order that names {html.escape(no)}.</p><p><br>______________________________ &nbsp; ______________ &nbsp; ____________________<br><small>Name and signature, date, and your order number</small></p>" if not over else ""
        return f"quote-{no}", f"Quote {no}", body, *self.sender(self.firm(whole(company))), "Cascade is a made-up company, and this is not a real offer."

    @staticmethod
    def to_pay(code):
        """NET30, in words."""
        return f"To be paid within {code[3:]} days of the invoice." if code.startswith("NET") and code[3:].isdigit() and int(code[3:]) else "To be paid at once." if code == "NET0" else ""

    def boxes_of(self, invoice, order):
        """[(day, carrier, number)] of the boxes an invoice is for: the first pieces sent are the first ones asked for."""
        asked, out = {}, []                 # {line: (pieces on the invoices before this one, and with this one)}
        for n, line, qty in self.ask(f"SELECT x.AR_Invoice_ID, x.SOLine_ID, x.Qty_Invoiced FROM CASCADE_Invoice_Lines x JOIN CASCADE_AR_Invoices i ON i.AR_Invoice_ID = x.AR_Invoice_ID WHERE i.SO_ID = {order} AND x.AR_Invoice_ID <= {invoice} AND x.Qty_Invoiced > 0"):
            a, b = asked.get(whole(line), (0.0, 0.0))
            asked[whole(line)] = (a + (num(qty) if whole(n) < invoice else 0.0), b + num(qty))
        went, seen = {}, set()
        for box, day, carrier, number, line, qty in self.ask("SELECT s.Shipment_ID AS Box, s.Ship_Date, s.Carrier, s.Tracking_No, x.SOLine_ID, x.Qty_Shipped FROM CASCADE_Shipments s JOIN CASCADE_Shipment_Lines x ON x.Shipment_ID = s.Shipment_ID "
                                                             f"WHERE s.SO_ID = {order} AND s.Status NOT IN ('DRAFT', 'PACKED') ORDER BY Box"):
            first, line = went.get(whole(line), 0.0), whole(line)
            went[line] = first + num(qty)
            a, b = asked.get(line, (0.0, 0.0))
            if box not in seen and max(first, a) < min(went[line], b) - SMALL:
                seen.add(box)
                out.append((day, carrier, number))
        return out

    @staticmethod
    def goods_name(what, sku):
        """An item as its customer reads it. The number is there once."""
        return what if sku in what else f"{what} ({sku})"

    def invoice_paper(self, n):
        found = self.ask("SELECT i.Invoice_Number, i.Customer_ID, i.Invoice_Date, i.Due_Date, i.Total_Amount, i.Amount_Paid, i.Tax_Amount, i.SO_ID, i.Company_ID, i.Currency_ID, o.SO_Number, o.Their_Number, o.Order_Date FROM CASCADE_AR_Invoices i "
                         f"JOIN CASCADE_Sales_Orders o ON o.SO_ID = i.SO_ID WHERE i.AR_Invoice_ID = {n} AND i.Status <> 'DRAFT'")
        if not found:
            raise Refused(f"There is no invoice {n}")
        no, customer, day, due, total, paid, tax, order, company, money, so, theirs, placed = found[0]
        money, firm = whole(money), self.firm(whole(company))
        show, left = lambda v: self.show(num(v), money), round(num(total) - num(paid), 2)
        goods = {whole(i): (sku, what) for i, sku, what in self.ask("SELECT Item_ID, SKU, Description FROM CASCADE_Items")}
        rows = []
        for item, qty, price, amount in self.ask(f"SELECT Item_ID, Qty_Invoiced, Unit_Price, Line_Amount FROM CASCADE_Invoice_Lines WHERE AR_Invoice_ID = {n} ORDER BY Line_Number"):
            sku, what = goods.get(whole(item), ("", "Rounding"))
            rows.append(((self.goods_name(what, sku) if sku else what) + (", came back before it was credited" if num(qty) < 0 else ""), many(num(qty)) if sku else "", show(price) if sku else "", show(amount)))
        if not rows:
            raise Refused(f"Invoice {no} has no lines, so nobody can say what it was for")
        sent = self.boxes_of(n, whole(order))
        taxes = self.ask(f"SELECT t.Tax_Name, t.Rate, t.Tax_Amount, t.Why, o.Office_Name, o.Tax_Office_ID FROM CASCADE_Tax_Lines t JOIN CASCADE_Tax_Offices o ON o.Tax_Office_ID = t.Tax_Office_ID WHERE t.AR_Invoice_ID = {n} ORDER BY t.Tax_Line_ID")
        sums = [("Goods", show(num(total) - num(tax))), *((f"{name}, {num(rate):g} %", show(amount)) for name, rate, amount, why, _o, _n in taxes if not why)]
        sums.append(("Total", show(total)))
        if num(paid):
            sums += [("Paid, or taken off", show(-num(paid))), ("Left to pay", show(left))]
        body = self.top(self.address(whole(customer)), [("Invoice", no), ("Date", readable(day)), ("To be paid by", readable(due)), ("Your order", theirs), ("Our order", f"{so} of {readable(placed)}")])
        body += table(("What", "How many", "Each", "Together"), rows) + self.ends(sums)
        # a customer may be asked for this by their own tax office. That we do not collect somewhere is no business of theirs
        free = [why for why in dict.fromkeys(why for *_x, why, _o, _n in taxes) if why and ("exempt" in why or "permit" in why)]
        body += "".join(f"<p>No {html.escape(', '.join(t[0] for t in taxes if t[3] == why))}: {html.escape(why[0].lower() + why[1:])}.</p>" for why in free)
        mine = {whole(o): p for o, p in self.ask(f"SELECT Tax_Office_ID, Permit_Number FROM CASCADE_Tax_Permits WHERE Company_ID = {firm['id']}") if p}
        numbers = dict.fromkeys(f"Our number with {office}: {mine[whole(o)]}" for _t, _r, _a, why, office, o in taxes if whole(o) in mine and not why)
        body += f"<p>{under(*numbers)}</p>" if numbers else ""
        if sent:
            body += f"<p>{under('Goods sent:', *(readable(d) + ''.join(f', {x}' for x in (carrier, number) if x) for d, carrier, number in sent))}</p>"
        body += "<p><b>It is paid. Thank you.</b></p>" if left <= 0 else f"<p>Please name <b>{html.escape(no)}</b> with your payment, so that we find it.</p>"
        return f"invoice-{no}", f"Invoice {no}", body, *self.sender(firm), "Cascade is a made-up company, and this is not a real invoice. Do not pay it."

    def packing_slip(self, n):
        found = self.ask("SELECT s.SO_ID, s.Ship_Date, s.Carrier, s.Tracking_No, s.Status, w.Warehouse_Name, o.SO_Number, o.Their_Number, o.Customer_ID, o.Company_ID, o.Ship_To_Address FROM CASCADE_Shipments s JOIN CASCADE_Sales_Orders o ON o.SO_ID = s.SO_ID "
                         f"LEFT JOIN CASCADE_Warehouses w ON w.Warehouse_ID = s.Warehouse_ID WHERE s.Shipment_ID = {n} AND s.Status <> 'DRAFT'")
        if not found:
            raise Refused(f"There is no shipment {n}")
        order, day, carrier, number, state, place, so, theirs, customer, company, door = found[0]
        order, boxes = whole(order), {}
        for box, line, qty in self.ask(f"SELECT x.Shipment_ID, x.SOLine_ID, x.Qty_Shipped FROM CASCADE_Shipment_Lines x JOIN CASCADE_Shipments s ON s.Shipment_ID = x.Shipment_ID WHERE s.SO_ID = {order} AND s.Status <> 'DRAFT'"):
            boxes.setdefault(whole(box), {})[whole(line)] = num(qty)
        # goods that came back for new ones are still to go again, when they came back before this box left
        again = {}
        for line, qty, last in self.ask(f"SELECT l.SOLine_ID, l.Qty_Back, l.Last_Date FROM CASCADE_Return_Lines l JOIN CASCADE_Returns r ON r.Return_ID = l.Return_ID WHERE r.SO_ID = {order} AND l.What_Next = 'REPLACE' AND l.Qty_Back > 0"):
            if last and last <= (day or ""):
                again[whole(line)] = again.get(whole(line), 0.0) + num(qty)
        lots = {}                           # which box a lot was in is only known when one box left on that day
        if len(self.ask(f"SELECT Shipment_ID FROM CASCADE_Shipments WHERE SO_ID = {order} AND Ship_Date = '{day}' AND Status NOT IN ('DRAFT', 'PACKED')")) == 1 and state != "PACKED":
            for item, lot, qty in self.ask(f"SELECT t.Item_ID, l.Lot_Number, t.Qty FROM CASCADE_Stock_Trail t JOIN CASCADE_Lots l ON l.Lot_ID = t.Lot_ID WHERE t.Reference_Type = 'SO' AND t.Reference_ID = {order} AND t.What = 'TAKEN' AND t.Trail_Date = '{day}' ORDER BY t.Trail_ID"):
                at = lots.setdefault(whole(item), {})
                at[lot] = at.get(lot, 0.0) - num(qty)
        rows, later = [], 0.0
        for line, item, sku, what, qty in self.ask(f"SELECT l.SOLine_ID, l.Item_ID, i.SKU, i.Description, l.Qty_Ordered FROM CASCADE_SO_Lines l JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE l.SO_ID = {order} ORDER BY l.Line_Number"):
            line, here = whole(line), boxes.get(n, {}).get(whole(line), 0.0)
            left = max(0.0, num(qty) + again.get(line, 0.0) - sum(b.get(line, 0.0) for k, b in boxes.items() if k <= n))
            later += left
            if here > SMALL or left > SMALL:
                rows.append((self.goods_name(what, sku), ", ".join(f"{lot}: {many(q)}" for lot, q in lots.get(whole(item), {}).items()) if here > SMALL else "", many(num(qty)), many(here), many(left) if left > SMALL else "", "\u2610" if here > SMALL else ""))
        who = self.address(whole(customer)) + (f"<br>{html.escape(door)}" if door else "")
        body = ("<p><b>Packed. It has not left yet.</b></p>" if state == "PACKED" else "") + self.top(who, [("Shipment", n), ("Left on" if state != "PACKED" else "Leaves on", readable(day)), ("From", place), ("Carried by", carrier), ("Tracking number", number), ("Your order", theirs), ("Our order", so)])
        head = ("What", "Lot", "Ordered", "In this box", "Comes later", "Checked")
        if not any(r[1] for r in rows):
            head, rows = head[:1] + head[2:], [r[:1] + r[2:] for r in rows]
        body += table(head, rows)
        body += "<p>What comes later is still on your order. You need not order it again.</p>" if later > SMALL else "<p>This completes your order.</p>"
        body += f"<p>Is something missing or damaged? Tell us, and name shipment {n}.</p>"
        return f"packing-{so}-{n}", f"Packing slip {n}", body, *self.sender(self.firm(whole(company))), "Cascade is a made-up company, and this is not a real shipment."
