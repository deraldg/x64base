#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's sales: customers' orders, goods going out, our invoices and what customers pay
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_sales_test.py
"""Cascade V2's sales. It works on the app's own copy, beside cascade_purchasing.py. The rules:

  SELL        an order of an active customer, at the best price the price lists have for that customer, quantity and day, else the item's list
              price, in the customer's currency at the rate of the order's day. Not for more than the customer's credit limit (it is in our money), unless the box for that is ticked. What counts against the limit is every
              invoice that is not paid, and what open orders have not been invoiced for. Its sales tax is an estimate.
              A number that the customer gave another order already is refused, as it may be the same order sent twice, unless that box is ticked.
  SHIP        what is left of an order, or a part of one line. From the warehouse that is named, or else from the shipping dock first and the main
              warehouse next, never from the quality hold. What is not on a shelf stays on the order. An order with a shipment that is packed
              already sends that one first, as it was packed. Services have no shelf: they go with the last of the goods.
  INVOICE     what was shipped, did not come back and was not invoiced yet, at the order's prices. Due after the customer's own terms (NET30 is 30 days). Some of V1's
              orders were invoiced before anything was shipped, and those have nothing more to invoice until more goes out.
              Sales tax comes on top, by the rules of cascade_tax.py. What it asks for is kept line by line, so that it can be printed again and says the same.
  PAID        a customer pays all of what is left, or a part. An order that is shipped, invoiced and paid is closed.

  THE BOOKS   three steps write in the ledger, each in the same commit as its papers, through GLPOST (cascade_erp_gl.dts):
                ship        Cost of Goods Sold / Inventory          what left, at the items' standard cost
                invoice     Accounts Receivable / Sales Revenue     what we ask, and the tax in it to Sales Tax Owed
                paid        Cash / Accounts Receivable              what came in
              They are the books of the order's company, in its money, each at the rate of its own day. What a rate did between the invoice and a payment
              goes to Exchange Differences (see cascade_money.py).
              The accounts are rows of Posting_Rules, not in this file. A step dated in a closed month is refused, papers and all.
"""
from __future__ import annotations

import datetime as dt
import re

from cascade_books import Step, typed
from cascade_money import OURS, rounded
from cascade_purchasing import Office
from cascade_supply import HOLD, SALE_DONE, SMALL, as_day, literal, num, whole
from cascade_tax import Taxes
from company_kit.steps import Refused

NOT_OPEN = (*SALE_DONE, "DRAFT")
SHELVES = ("SHIP", "MAIN")                  # where goods are taken from when nobody says, in this order
METHODS = ("ACH", "CHECK", "CREDIT_CARD", "WIRE")


class Seller(Taxes, Office):
    """Sales' steps, beside the others'."""
    to_print = None                         # (what paper, its number) that a step just wrote, so the form can show it (cascade_papers.py)
    T = [*Office.T, *Taxes.T, *(f"CASCADE_{t}" for t in ("Customers", "Price_Lists", "Shipments", "Shipment_Lines", "AR_Invoices", "AR_Payments", "Receipts", "Invoice_Lines"))]

    # ---- what an order is worth
    def sale(self, order):
        found = self.ask("SELECT o.SO_Number, o.Customer_ID, o.Order_Date, o.Required_Date, o.Ship_Date, o.Status, c.Customer_Name, c.Payment_Terms, o.Company_ID, o.Currency_ID FROM CASCADE_Sales_Orders o "
                         f"JOIN CASCADE_Customers c ON c.Customer_ID = o.Customer_ID WHERE o.SO_ID = {order}")
        if not found or found[0][5] in ("DRAFT", "CANCELLED"):
            raise Refused(f"There is no open order {order}")
        *some, company, money = found[0]
        return dict(zip(("no", "customer", "placed", "wanted", "shipped", "state", "name", "terms"), some), firm=self.firm(whole(company)), money=self.coin(whole(money))["id"])

    def lines(self, order):
        return [dict(id=whole(n), item=whole(i), sku=sku, service=kind == "SERVICE", cost=num(cost), ordered=num(qty), sent=num(sent), back=num(back), returned=num(came), kept=num(sent) - num(came), left=max(0.0, num(qty) - num(sent)), price=num(price) * (1 - num(off) / 100))
                for n, i, sku, kind, cost, qty, sent, back, came, price, off in self.ask(
                    "SELECT l.SOLine_ID, l.Item_ID, i.SKU, i.Item_Type, i.Standard_Cost, l.Qty_Ordered, l.Qty_Shipped, l.Qty_Backordered, l.Qty_Returned, l.Unit_Price, l.Discount_Pct "
                    f"FROM CASCADE_SO_Lines l JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE l.SO_ID = {order} ORDER BY l.Line_Number")]

    def asked(self, order):
        """(what an order was invoiced for, what of that is paid), with its sales tax"""
        rows = self.ask(f"SELECT Total_Amount, Amount_Paid FROM CASCADE_AR_Invoices WHERE SO_ID = {order}")
        return round(sum(num(t) for t, _p in rows), 2), round(sum(num(p) for _t, p in rows), 2)

    def sold(self, order):
        """What an order was invoiced for without sales tax. Goods are compared with this."""
        return round(sum(num(t) - num(x) for t, x in self.ask(f"SELECT Total_Amount, Tax_Amount FROM CASCADE_AR_Invoices WHERE SO_ID = {order}")), 2)

    def credited(self, order):
        """What we gave back of an order's invoices for goods: before what we kept of it."""
        return round(sum(num(g) for g, in self.ask(f"SELECT Goods_Amount FROM CASCADE_Customer_Credits WHERE SO_ID = {order} AND Status <> 'DRAFT'")), 2)

    def done(self, order, kept, paid_more=0.0, credited_more=0.0):
        """True when an order is paid, and nothing of what the customer kept is still to be invoiced."""
        asked, paid = self.asked(order)
        return 0 < asked == round(paid + paid_more, 2) and kept <= round(self.sold(order) - self.credited(order) - credited_more, 2)

    @staticmethod
    def value(lines, which):
        """What lines are worth at the order's prices, in the order's money."""
        return round(sum(round(x[which] * x["price"], 2) for x in lines), 2)

    # ---- taking an order
    def price(self, item, customer, qty, day, otherwise):
        """In our own money, as the price lists are."""
        good = [num(p) for p, who, least, start, end in self.ask(f"SELECT Price, Customer_ID, Min_Qty, Effective_Date, Expiry_Date FROM CASCADE_Price_Lists WHERE Item_ID = {item}")
                if whole(who) in (None, 0, customer) and num(least) <= qty and (start or "") <= str(day) and (not end or end >= str(day))]
        return min(good, default=num(otherwise))

    def owes(self, customer, day):
        """What counts against a customer's credit limit, in our own money at the rates of a day. All our companies count together."""
        ours, left = self.firm(), lambda v, money: self.worth(v, whole(money), self.rate(whole(money), self.firm(), day), ours) if v else 0.0
        unpaid = sum(left(num(t) - num(p), m) for t, p, m in self.ask(f"SELECT Total_Amount, Amount_Paid, Currency_ID FROM CASCADE_AR_Invoices WHERE Customer_ID = {customer}"))
        for order, state, money, goods, tax in self.ask(f"SELECT SO_ID, Status, Currency_ID, Subtotal, Tax_Amount FROM CASCADE_Sales_Orders WHERE Customer_ID = {customer}"):
            if state not in ("DRAFT", "CANCELLED", "CLOSED"):
                lines = self.lines(whole(order))
                unpaid += left(max(0.0, self.value(lines, "ordered") - self.value(lines, "returned") - self.sold(whole(order)) + self.credited(whole(order))) * (1 + num(tax) / num(goods) if num(goods) else 1), money)
        unpaid -= sum(left(num(t) - num(u), m) for t, u, m in self.ask(f"SELECT Total_Amount, Amount_Used, Currency_ID FROM CASCADE_Customer_Credits WHERE Customer_ID = {customer} AND Status = 'OPEN'"))
        unpaid -= sum(left(num(t) - num(u), m) for t, u, m in self.ask(f"SELECT Amount, Amount_Used, Currency_ID FROM CASCADE_Receipts WHERE Customer_ID = {customer} AND Status = 'OPEN'"))
        return round(unpaid, 2)

    def sell(self, customer, goods, day, wanted=None, rep=None, anyway=False, company=None, theirs="", quote=None):
        """theirs: the number the customer gave the order. quote: an offer they said yes to (cascade_quotes.py): its number, currency, {item: price}, and what is written with the order."""
        found = self.ask(f"SELECT Customer_Name, Status, Credit_Limit, Currency_ID FROM CASCADE_Customers WHERE Customer_ID = {customer}")
        if not found or found[0][1] != "ACTIVE":
            raise Refused("Choose a customer we sell to now")
        name, _state, limit, money = found[0]
        firm, coin, ours = self.firm(company), self.coin(quote["money"] if quote else whole(money)), self.firm()["money"]
        if rep is not None:
            self.person(rep, "The sales person")
        if not goods:
            raise Refused("Say what is ordered")
        self.dated(day)
        if wanted and wanted < day:
            raise Refused(f"It cannot be wanted on {wanted}, before it is ordered on {day}")
        if len(theirs := typed(theirs.strip(), "Their order number")) > 20:
            raise Refused("Their order number can be 20 letters long")
        twice = self.ask(f"SELECT SO_Number, Order_Date FROM CASCADE_Sales_Orders WHERE Customer_ID = {customer} AND Their_Number = {literal(theirs)} AND Status NOT IN ('DRAFT', 'CANCELLED')") if theirs else []
        if twice and not anyway:
            raise Refused(f"{name} gave the number {theirs} to order {twice[0][0]} of {twice[0][1]} already, so this may be the same order. Tick \"Take it anyway\" if it is another one")
        rate = self.rate(coin["id"], firm, day)
        listing = self.listed(coin["id"], day) / coin["per"]          # the price lists are in our own money
        lines, said = [], []
        for k, (i, qty) in enumerate(goods, 1):
            item = self.ask(f"SELECT SKU, List_Price FROM CASCADE_Items WHERE Item_ID = {i} AND Active = 1")
            if not item:
                raise Refused(f"There is no item {i}")
            sku, listed = item[0]
            if not 0 < qty < 1e9:
                raise Refused(f"How many of {sku}? It must be more than 0")
            price = quote["prices"][i] if quote else self.price(i, customer, qty, day, listed)
            if price <= 0:
                raise Refused(f"{sku} has no price, so we do not sell it")
            if coin["id"] != ours and not quote:
                price = rounded(price / listing, coin["decimals"])
            lines.append(dict(Item_ID=i, Line_Number=k, Qty_Ordered=qty, Qty_Shipped=0, Qty_Backordered=0, Qty_Returned=0, Unit_Price=price, Discount_Pct=0, Line_Total=rounded(qty * price, coin["decimals"])))
            said.append(f"  {qty:g} of {sku} at {self.show(price, coin['id'])}")
        goods, owes, limit = round(sum(x["Line_Total"] for x in lines), 2), self.owes(customer, day), num(limit)
        area, taxes = self.taxes_of(customer, firm, day)
        tax, _in_books, taxed = self.tax_rows(taxes, goods, coin["id"], rate, firm, day)
        total = round(goods + tax, 2)
        usd, more = lambda v: self.show(v, ours), total if coin["id"] == ours else rounded(total * listing)
        if owes + more > limit + .004 and not anyway:
            raise Refused(f"With this order {name} would owe us {usd(owes + more)}, and the credit limit is {usd(limit)}. Tick \"Take it anyway\" if that is right")
        no = self.number("Sales_Orders", "SO_Number", "SO", day)
        if owes + more > limit + .004:
            self.allowed("OVER", day, [(f"C{customer}", total, coin["id"])], no)
        self.write(("Sales_Orders", "SO_ID", dict(Company_ID=firm["id"], Currency_ID=coin["id"], Exchange_Rate=rate, SO_Number=no, Customer_ID=customer, Order_Date=str(day), Required_Date=str(wanted or day), Status="CONFIRMED", Subtotal=goods, Tax_Amount=tax, Total_Amount=total,
                                                  Sales_Rep_ID=rep, Their_Number=theirs, Quote_ID=quote["id"] if quote else 0), "SO_Number", lambda n: [*self.rows("SO_Lines", [dict(SO_ID=n, **x) for x in lines]), *(quote["also"] if quote else [])]))
        return [f"Order {no} of {name}: {self.show(total, coin['id'])}, wanted on {wanted or day}" + ("" if firm["id"] == OURS else f", sold by {firm['name']}"), *said, *(self.tax_said(area, taxed, coin["id"]) if tax else []),
                *([f"At the prices of quote {quote['no']}"] if quote else [] if coin["id"] == ours else [f"Our prices, at {listing * coin['per']:g} {self.coin()['code']} for {coin['per']} {coin['code']}"]), f"With it, {name} owes us or has on order {usd(owes + more)} of {usd(limit)}"]

    # ---- goods going out
    def ship(self, order, line=None, qty=None, warehouse=None, carrier=None, tracking="", day=None):
        o, lines = self.sale(order), self.lines(order)
        no, state = o["no"], o["state"]
        if state in NOT_OPEN or not any(x["left"] > SMALL for x in lines):
            raise Refused(f"Nothing of {no} is still to go")
        day = self.dated(day or as_day(o["wanted"] or o["placed"]))
        if day < as_day(o["placed"]):
            raise Refused(f"It cannot go on {day}, before it was ordered on {o['placed']}")
        if qty is not None and line is None:
            raise Refused("Say which line how many are for")
        places = {whole(w): (code, name) for w, code, name in self.ask("SELECT Warehouse_ID, Warehouse_Code, Warehouse_Name FROM CASCADE_Warehouses")}
        packed = self.ask(f"SELECT Shipment_ID, Warehouse_ID, Ship_Date, Carrier, Tracking_No FROM CASCADE_Shipments WHERE SO_ID = {order} AND Status = 'PACKED' ORDER BY Shipment_ID")
        firm, whose = o["firm"], self.firms_of()
        if packed:
            box, there, was_day, was_carrier, was_tracking = packed[0]
            box, there = whole(box), whole(there)
            if line is not None or warehouse not in (None, there):
                raise Refused(f"Shipment {box} of {no} is packed already. Send that first: leave the line, how many and the warehouse empty")
            inside = {whole(n): num(q) for n, q in self.ask(f"SELECT SOLine_ID, Qty_Shipped FROM CASCADE_Shipment_Lines WHERE Shipment_ID = {box}")}
            use = [there]
        elif warehouse is not None:
            if warehouse not in places:
                raise Refused("There is no such warehouse")
            if places[warehouse][0] == HOLD:
                raise Refused(f"What is in {places[warehouse][1]} may not be sold")
            self.own(firm, warehouse, places[warehouse][1], no)
            use = [warehouse]
        else:
            mine = [w for w in places if whose[w] == firm["id"] and places[w][0] != HOLD]
            use = [w for code in SHELVES for w in mine if places[w][0] == code] or mine
        if not use:
            raise Refused(f"{firm['name']} has no warehouse to send it from. Add one in Company setup, or say which")
        if carrier is not None:
            found = self.ask(f"SELECT Carrier_Name FROM CASCADE_Carriers WHERE Carrier_ID = {carrier}")
            if not found:
                raise Refused("There is no such carrier")
            carrier = typed(found[0][0][:13], "The carrier's name")
        if len(tracking := typed(tracking.strip(), "The tracking number")) > 13:
            raise Refused("The tracking number can be 13 letters long")

        for x in lines:                     # a cost is in our money, and the books in the company's
            x["cost"] = self.cost_in(x["cost"], firm, day)
        # what is on the shelves, and how many of each line go
        held = self.held(day)               # lots that may not leave
        shelf = {(whole(i), whole(w)): [whole(s), num(q), num(q), held.get((whole(i), whole(w)), 0.0)] for s, i, w, q in self.ask("SELECT Stock_ID, Item_ID, Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels")}
        here = ", ".join(places[w][1] for w in use if w in places)
        if line is not None and line not in [x["id"] for x in lines]:
            raise Refused(f"That line is not on {no}")
        sent, moves = {}, {}
        for x in [x for x in lines if not x["service"]]:
            want = inside.get(x["id"], 0.0) if packed else x["left"] if line is None or (line == x["id"] and qty is None) else qty if line == x["id"] else 0.0
            if (packed or line == x["id"]) and not (0 <= want <= x["left"] + SMALL and (packed or want > 0)):
                raise Refused(f"{x['left']:g} of {x['sku']} are still to go on {no}, not {want:g}")
            found = [(w, shelf[x["item"], w]) for w in use if (x["item"], w) in shelf]
            have = sum(max(0.0, s[2] - s[3]) for _w, s in found)
            if (packed or line is not None) and have < want - SMALL:
                raise Refused(f"{x['sku']}: {want:g} to send and {have:g} in {here}")
            take = sent[x["id"]] = min(want, have)
            for w, s in found:
                part = min(take, max(0.0, s[2] - s[3]))
                if part > SMALL:
                    s[2], take = s[2] - part, take - part
                    moves[x["id"], w] = (x, part)
        last = all(sent[x["id"]] >= x["left"] - SMALL for x in lines if not x["service"])
        for x in [x for x in lines if x["service"]]:
            if line == x["id"]:
                sent[x["id"]] = x["left"] if qty is None else qty
                if not 0 < sent[x["id"]] <= x["left"] + SMALL:
                    raise Refused(f"{x['left']:g} of {x['sku']} are still to go on {no}, not {sent[x['id']]:g}")
            else:
                sent[x["id"]] = inside.get(x["id"], 0.0) if packed else x["left"] if line is None and last else 0.0
        if not any(q > SMALL for q in sent.values()):
            raise Refused(f"Nothing of {no} is in {here}")

        step, said = Step(), []
        step.company = firm["id"]
        for (_n, w), (x, part) in moves.items():
            step.add("Inventory_Movements", Item_ID=x["item"], Warehouse_ID=w, Movement_Type="ISSUE", Qty=-part, Unit_Cost=x["cost"], Reference_Type="SO", Reference_ID=order, Movement_Date=str(day))
        for stock, had, now, _held in shelf.values():
            if had != now:
                step.change("Stock_Levels", "Stock_ID", stock, Qty_OnHand=(had, round(now, 6)))
        for x in lines:
            if (q := sent[x["id"]]) > SMALL:
                step.change("SO_Lines", "SOLine_ID", x["id"], Qty_Shipped=(x["sent"], round(x["sent"] + q, 6)), Qty_Backordered=(x["back"], round(x["left"] - q, 6)))
                said.append(f"  {q:g} of {x['sku']}")
            x["now"], x["still"] = x["kept"] + q, max(0.0, x["left"] - q)
        all_gone = not any(x["still"] > SMALL for x in lines)
        new = ("CLOSED" if self.done(order, self.value(lines, "now")) else "SHIPPED") if all_gone else "PICKING"
        step.change("Sales_Orders", "SO_ID", order, Status=(state, new), **(dict(Ship_Date=(o["shipped"] or "", str(day))) if all_gone else {}))
        cost = sum(round(part * x["cost"], self.coin(firm["money"])["decimals"]) for x, part in moves.values())
        post = lambda: self.post(step, day, "SALES", "SH", f"Cost of {no}", cost, "COST", "STOCK")  # noqa: E731
        if packed:
            step.change("Shipments", "Shipment_ID", box, Status=("PACKED", "SHIPPED"), Ship_Date=(was_day or "", str(day)), Carrier=(was_carrier or "", carrier or was_carrier or ""),
                        Tracking_No=(was_tracking or "", tracking or was_tracking or ""))
            books = post()
        else:
            box, books = self.boxed(step, post, dict(SO_ID=order, Ship_Date=str(day), Carrier=carrier, Tracking_No=tracking or None, Warehouse_ID=use[0], Status="DRAFT"), {n: q for n, q in sent.items() if q > SMALL})
        rest = [f"  {x['still']:g} of {x['sku']}" for x in lines if x["still"] > SMALL]
        self.to_print = ("shipment", box)
        return [f"{no}: {'shipment ' + str(box) if box else 'a shipment'} has left for {o['name']}", *said, *(["Still to go:", *rest] if rest else ["All of the order has gone"]), *books]

    def boxed(self, step, post, row, sent):
        """A new shipment. Its lines carry its key, which the engine gives when it is saved. So it is saved first, as DRAFT, which nothing here counts,
        and gets its Status in the same commit as its lines, the shelf and the ledger. Refused after that, the DRAFT is taken away again."""
        data, box = self.data, 0
        if data.only_try:
            self.data._transaction(self.rows("Shipments", [row]), "ROLLBACK")
        else:
            data.write(self.rows("Shipments", [row]))
            box = whole(self.ask(f"SELECT MAX(Shipment_ID) FROM CASCADE_Shipments WHERE SO_ID = {row['SO_ID']} AND Status = 'DRAFT'")[0][0])
            step.change("Shipments", "Shipment_ID", box, Status=("DRAFT", "SHIPPED"))
        for n, q in sent.items():
            step.add("Shipment_Lines", Shipment_ID=box or 1, SOLine_ID=n, Qty_Shipped=q)
        try:
            return box, post()
        except Refused:
            if box:
                data.write([(f"DELETE FROM CASCADE_Shipments WHERE Shipment_ID = {box} AND Status = 'DRAFT'", 1)])
                data.wrote = False
            raise

    # ---- our invoice, and what the customer pays
    def invoiced(self, order):
        """{line of an order: [how many were invoiced and not credited, for how much]}. 0 is what belongs to no line."""
        out = {}
        for paper in ("JOIN CASCADE_AR_Invoices p ON p.AR_Invoice_ID = l.AR_Invoice_ID", "JOIN CASCADE_Customer_Credits p ON p.Credit_ID = l.Credit_ID"):
            for line, qty, amount in self.ask(f"SELECT l.SOLine_ID, l.Qty_Invoiced, l.Line_Amount FROM CASCADE_Invoice_Lines l {paper} WHERE p.SO_ID = {order} AND p.Status <> 'DRAFT'"):
                at = out.setdefault(whole(line) or 0, [0.0, 0.0])
                at[0], at[1] = round(at[0] + num(qty), 6), round(at[1] + num(amount), 2)
        return out

    def invoice_rows(self, lines, parts, amount):
        """The rows of a paper's lines. lines: the order's. parts: {line: (how many, for how much)}. They come to amount: a cent that rounding makes has a row of its own."""
        rows = [dict(SOLine_ID=x["id"], Item_ID=x["item"], Qty_Invoiced=parts[x["id"]][0], Unit_Price=round(x["price"], 6), Line_Amount=parts[x["id"]][1]) for x in lines if x["id"] in parts and any(abs(v) > SMALL for v in parts[x["id"]])]
        if rest := round(amount - sum(r["Line_Amount"] for r in rows), 2):
            rows.append(dict(SOLine_ID=0, Item_ID=0, Qty_Invoiced=0, Unit_Price=0, Line_Amount=rest))
        return [dict(Line_Number=k, **r) for k, r in enumerate(rows, 1)]

    def bill(self, order, day=None):
        o = self.sale(order)
        firm, money = o["firm"], o["money"]
        usd = lambda v: self.show(v, money)  # noqa: E731
        sent, asked = self.value(self.lines(order), "kept"), round(self.sold(order) - self.credited(order), 2)
        amount = rounded(sent - asked, self.coin(money)["decimals"])
        if amount <= 0:
            raise Refused(f"There is nothing to invoice for {o['no']}: {usd(sent)} was shipped and kept, and {usd(asked)} is invoiced")
        left = self.ask(f"SELECT MAX(Ship_Date) FROM CASCADE_Shipments WHERE SO_ID = {order} AND Status <> 'DRAFT' AND Status <> 'PACKED'")[0][0]
        day = self.dated(day or as_day(left or o["placed"]))
        if left and day < as_day(left):
            raise Refused(f"It cannot be of {day}, before the goods left on {left}")
        net, no = re.fullmatch(r"NET(\d{1,3})", o["terms"] or ""), self.number("AR_Invoices", "Invoice_Number", "AR", day)
        due = day + dt.timedelta(int(net[1]) if net else 30)
        rate = self.rate(money, firm, day)
        area, taxes = self.taxes_of(whole(o["customer"]), firm, day)
        tax, tax_booked, rows = self.tax_rows(taxes, amount, money, rate, firm, day)
        total = round(amount + tax, 2)
        booked = self.worth(total, money, rate, firm)
        lines, before = self.lines(order), self.invoiced(order)
        parts = {x["id"]: (round(x["kept"] - had[0], 6), round(round(x["kept"] * x["price"], 2) - had[1], 2)) for x in lines for had in [before.get(x["id"], (0.0, 0.0))]}
        goods = self.invoice_rows(lines, parts, amount)

        def rest(n):
            step = Step()
            step.company, self.to_print = firm["id"], ("invoice", n)
            for row in goods:
                step.add("Invoice_Lines", AR_Invoice_ID=n or 1, **row)
            if n:                           # until here it asked for nothing, so one that is left behind counts for nothing
                step.change("AR_Invoices", "AR_Invoice_ID", n, Total_Amount=(0, total), Tax_Amount=(0, tax), Books_Total=(0, booked), Books_Tax=(0, tax_booked), Status=("DRAFT", "OPEN"))
            for row in rows:
                step.add("Tax_Lines", AR_Invoice_ID=n or 1, **row)
            return self.post_all(step, day, "SALES", "SI", f"Invoice {no}", [("RECEIVABLE", booked), ("SALES", round(tax_booked - booked, 2)), ("SALES_TAX", -tax_booked)])
        books = self.under("AR_Invoices", "AR_Invoice_ID", dict(Company_ID=firm["id"], Currency_ID=money, Exchange_Rate=rate, Books_Total=0, Books_Paid=0, Books_Tax=0, Customer_ID=whole(o["customer"]), Invoice_Number=no, Invoice_Date=str(day), Due_Date=str(due),
                                                                Total_Amount=0, Tax_Amount=0, Amount_Paid=0, SO_ID=order), "Invoice_Number", rest)
        return [f"Invoice {no} to {o['name']} for {o['no']}: {usd(total)}, due {due}", *([f"  Goods: {usd(amount)}"] if tax else []), *self.tax_said(area, rows, money), *self.limit_said(rows, firm, day, 0.0 if not self.data.only_try else self.worth(amount, money, rate, firm)),
                *self.said_rate(money, firm, rate), *books]

    def paid(self, invoice, amount=None, method="", reference="", day=None):
        found = self.ask("SELECT i.Invoice_Number, i.Invoice_Date, i.Due_Date, i.Total_Amount, i.Amount_Paid, i.SO_ID, c.Customer_Name, i.Status, i.Company_ID, i.Currency_ID, i.Exchange_Rate, i.Books_Total, i.Books_Paid FROM CASCADE_AR_Invoices i "
                         f"JOIN CASCADE_Customers c ON c.Customer_ID = i.Customer_ID WHERE i.AR_Invoice_ID = {invoice}")
        if not found:
            raise Refused(f"There is no invoice {invoice}")
        no, dated, due, total, before, order, name, was, company, money, rate, booked, cleared = found[0]
        firm, money = self.firm(whole(company)), self.coin(whole(money))["id"]
        usd = lambda v: self.show(v, money)  # noqa: E731
        left, day, order = round(num(total) - num(before), 2), self.dated(day or as_day(due)), whole(order)
        amount = left if amount is None else amount
        if left <= 0:
            raise Refused(f"Invoice {no} is paid")
        if round(amount, 2) != amount or not 0 < amount <= left:
            raise Refused(f"{usd(left)} is left to pay on {no}, not {amount:,g}")
        if day < as_day(dated):
            raise Refused(f"It cannot be paid on {day}, before the invoice of {dated}")
        if (method := method.strip().upper() or "ACH") not in METHODS:
            raise Refused("It is paid by " + ", ".join(METHODS[:-1]) + " or " + METHODS[-1])
        reference = typed(reference.strip(), "The reference") or self.number("AR_Payments", "Reference", "RCT", day)
        if len(reference) > 13:
            raise Refused("The reference can be 13 letters long")
        if self.ask(f"SELECT Payment_ID FROM CASCADE_AR_Payments WHERE Reference = {literal(reference)}"):
            raise Refused(f"{reference} is here already")
        state, step, now = "PAID" if amount == left else "PARTIAL", Step(), self.rate(money, firm, day)
        cash, off = self.settle(amount, left, money, firm, now, num(rate), num(booked), num(cleared))
        step.company = firm["id"]
        step.add("AR_Payments", Books_Amount=cash, AR_Invoice_ID=invoice, Payment_Date=str(day), Amount=amount, Method=method, Reference=reference, Entry_Ref="")
        step.change("AR_Invoices", "AR_Invoice_ID", invoice, Amount_Paid=(num(before), round(num(before) + amount, 2)), Books_Paid=(num(cleared), round(num(cleared) + off, 2)), Status=(was, state))
        said = [f"{name} paid {usd(amount)} of invoice {no} by {method}, {reference}", "It is paid in full" if state == "PAID" else f"{usd(round(left - amount, 2))} is left", *self.said_rate(money, firm, now)]
        if order and (o := self.sale(order))["state"] == "SHIPPED":
            if self.done(order, self.value(self.lines(order), "kept"), amount):
                step.change("Sales_Orders", "SO_ID", order, Status=("SHIPPED", "CLOSED"))
                said.append(f"Order {o['no']} is closed")
        return [*said, *self.post_all(step, day, "FINANCE", "CP", f"Received {no}", [("CASH", cash), ("RECEIVABLE", -off), ("EXCHANGE", off - cash)])]
