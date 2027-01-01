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
              price. Not for more than the customer's credit limit, unless the box for that is ticked. What counts against the limit is every
              invoice that is not paid, and what open orders have not been invoiced for. No sales tax is worked out.
  SHIP        what is left of an order, or a part of one line. From the warehouse that is named, or else from the shipping dock first and the main
              warehouse next, never from the quality hold. What is not on a shelf stays on the order. An order with a shipment that is packed
              already sends that one first, as it was packed. Services have no shelf: they go with the last of the goods.
  INVOICE     what was shipped and not invoiced yet, at the order's prices. Due after the customer's own terms (NET30 is 30 days). Some of V1's
              orders were invoiced before anything was shipped, and those have nothing more to invoice until more goes out.
  PAID        a customer pays all of what is left, or a part. An order that is shipped, invoiced and paid is closed.

  THE BOOKS   three steps write in the ledger, each in the same commit as its papers, through GLPOST (cascade_erp_gl.dts):
                ship        Cost of Goods Sold / Inventory          what left, at the items' standard cost
                invoice     Accounts Receivable / Sales Revenue     what we ask
                paid        Cash / Accounts Receivable              what came in
              The accounts are rows of Posting_Rules, not in this file. A step dated in a closed month is refused, papers and all.
"""
from __future__ import annotations

import datetime as dt
import re

from cascade_books import Step, typed
from cascade_purchasing import Office, usd
from cascade_supply import HOLD, SALE_DONE, SMALL, as_day, literal, num, whole
from company_kit.steps import Refused

NOT_OPEN = (*SALE_DONE, "DRAFT")
SHELVES = ("SHIP", "MAIN")                  # where goods are taken from when nobody says, in this order
METHODS = ("ACH", "CHECK", "CREDIT_CARD", "WIRE")


class Seller(Office):
    """Sales' steps, beside the others'."""
    T = [*Office.T, *(f"CASCADE_{t}" for t in ("Customers", "Price_Lists", "Shipments", "Shipment_Lines", "AR_Invoices", "AR_Payments"))]

    # ---- what an order is worth
    def sale(self, order):
        found = self.ask("SELECT o.SO_Number, o.Customer_ID, o.Order_Date, o.Required_Date, o.Ship_Date, o.Status, c.Customer_Name, c.Payment_Terms FROM CASCADE_Sales_Orders o "
                         f"JOIN CASCADE_Customers c ON c.Customer_ID = o.Customer_ID WHERE o.SO_ID = {order}")
        if not found or found[0][5] in ("DRAFT", "CANCELLED"):
            raise Refused(f"There is no open order {order}")
        return dict(zip(("no", "customer", "placed", "wanted", "shipped", "state", "name", "terms"), found[0]))

    def lines(self, order):
        return [dict(id=whole(n), item=whole(i), sku=sku, service=kind == "SERVICE", cost=num(cost), ordered=num(qty), sent=num(sent), back=num(back), left=max(0.0, num(qty) - num(sent)), price=num(price) * (1 - num(off) / 100))
                for n, i, sku, kind, cost, qty, sent, back, price, off in self.ask(
                    "SELECT l.SOLine_ID, l.Item_ID, i.SKU, i.Item_Type, i.Standard_Cost, l.Qty_Ordered, l.Qty_Shipped, l.Qty_Backordered, l.Unit_Price, l.Discount_Pct "
                    f"FROM CASCADE_SO_Lines l JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE l.SO_ID = {order} ORDER BY l.Line_Number")]

    def asked(self, order):
        """(what an order was invoiced for, what of that is paid)"""
        rows = self.ask(f"SELECT Total_Amount, Amount_Paid FROM CASCADE_AR_Invoices WHERE SO_ID = {order}")
        return round(sum(num(t) for t, _p in rows), 2), round(sum(num(p) for _t, p in rows), 2)

    @staticmethod
    def worth(lines, which):
        return round(sum(round(x[which] * x["price"], 2) for x in lines), 2)

    # ---- taking an order
    def price(self, item, customer, qty, day, otherwise):
        good = [num(p) for p, who, least, start, end in self.ask(f"SELECT Price, Customer_ID, Min_Qty, Effective_Date, Expiry_Date FROM CASCADE_Price_Lists WHERE Item_ID = {item}")
                if whole(who) in (None, 0, customer) and num(least) <= qty and (start or "") <= str(day) and (not end or end >= str(day))]
        return min(good, default=num(otherwise))

    def owes(self, customer):
        """What counts against a customer's credit limit."""
        unpaid = sum(num(t) - num(p) for t, p in self.ask(f"SELECT Total_Amount, Amount_Paid FROM CASCADE_AR_Invoices WHERE Customer_ID = {customer}"))
        for order, state in self.ask(f"SELECT SO_ID, Status FROM CASCADE_Sales_Orders WHERE Customer_ID = {customer}"):
            if state not in ("DRAFT", "CANCELLED", "CLOSED"):
                unpaid += max(0.0, self.worth(self.lines(whole(order)), "ordered") - self.asked(whole(order))[0])
        return round(unpaid, 2)

    def sell(self, customer, goods, day, wanted=None, rep=None, anyway=False):
        found = self.ask(f"SELECT Customer_Name, Status, Credit_Limit FROM CASCADE_Customers WHERE Customer_ID = {customer}")
        if not found or found[0][1] != "ACTIVE":
            raise Refused("Choose a customer we sell to now")
        name, _state, limit = found[0]
        if rep is not None:
            self.person(rep, "The sales person")
        if not goods:
            raise Refused("Say what is ordered")
        self.dated(day)
        if wanted and wanted < day:
            raise Refused(f"It cannot be wanted on {wanted}, before it is ordered on {day}")
        lines, said = [], []
        for k, (i, qty) in enumerate(goods, 1):
            item = self.ask(f"SELECT SKU, List_Price FROM CASCADE_Items WHERE Item_ID = {i} AND Active = 1")
            if not item:
                raise Refused(f"There is no item {i}")
            sku, listed = item[0]
            if not 0 < qty < 1e9:
                raise Refused(f"How many of {sku}? It must be more than 0")
            price = self.price(i, customer, qty, day, listed)
            if price <= 0:
                raise Refused(f"{sku} has no price, so we do not sell it")
            lines.append(dict(Item_ID=i, Line_Number=k, Qty_Ordered=qty, Qty_Shipped=0, Qty_Backordered=0, Unit_Price=price, Discount_Pct=0, Line_Total=round(qty * price, 2)))
            said.append(f"  {qty:g} of {sku} at {usd(price)}")
        total, owes, limit = round(sum(x["Line_Total"] for x in lines), 2), self.owes(customer), num(limit)
        if owes + total > limit + .004 and not anyway:
            raise Refused(f"With this order {name} would owe us {usd(owes + total)}, and the credit limit is {usd(limit)}. Tick \"Take it anyway\" if that is right")
        no = self.number("Sales_Orders", "SO_Number", "SO", day)
        self.write(("Sales_Orders", "SO_ID", dict(SO_Number=no, Customer_ID=customer, Order_Date=str(day), Required_Date=str(wanted or day), Status="CONFIRMED", Subtotal=total, Tax_Amount=0, Total_Amount=total,
                                                  Sales_Rep_ID=rep), "SO_Number", lambda n: self.rows("SO_Lines", [dict(SO_ID=n, **x) for x in lines])))
        return [f"Order {no} of {name}: {usd(total)}, wanted on {wanted or day}", *said, f"With it, {name} owes us or has on order {usd(owes + total)} of {usd(limit)}"]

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
            use = [warehouse]
        else:
            use = [w for code in SHELVES for w, (c, _n) in places.items() if c == code]
        if not use:
            raise Refused("Say which warehouse it leaves from")
        if carrier is not None:
            found = self.ask(f"SELECT Carrier_Name FROM CASCADE_Carriers WHERE Carrier_ID = {carrier}")
            if not found:
                raise Refused("There is no such carrier")
            carrier = typed(found[0][0][:13], "The carrier's name")
        if len(tracking := typed(tracking.strip(), "The tracking number")) > 13:
            raise Refused("The tracking number can be 13 letters long")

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
        for (_n, w), (x, part) in moves.items():
            step.add("Inventory_Movements", Item_ID=x["item"], Warehouse_ID=w, Movement_Type="ISSUE", Qty=-part, Unit_Cost=x["cost"], Reference_Type="SO", Reference_ID=order, Movement_Date=str(day))
        for stock, had, now, _held in shelf.values():
            if had != now:
                step.change("Stock_Levels", "Stock_ID", stock, Qty_OnHand=(had, round(now, 6)))
        for x in lines:
            if (q := sent[x["id"]]) > SMALL:
                step.change("SO_Lines", "SOLine_ID", x["id"], Qty_Shipped=(x["sent"], round(x["sent"] + q, 6)), Qty_Backordered=(x["back"], round(x["left"] - q, 6)))
                said.append(f"  {q:g} of {x['sku']}")
            x["now"], x["still"] = x["sent"] + q, max(0.0, x["left"] - q)
        all_gone = not any(x["still"] > SMALL for x in lines)
        asked, paid = self.asked(order)
        new = ("CLOSED" if 0 < asked == paid and self.worth(lines, "now") <= asked else "SHIPPED") if all_gone else "PICKING"
        step.change("Sales_Orders", "SO_ID", order, Status=(state, new), **(dict(Ship_Date=(o["shipped"] or "", str(day))) if all_gone else {}))
        cost = sum(round(part * x["cost"], 2) for x, part in moves.values())
        post = lambda: self.post(step, day, "SALES", "SH", f"Cost of {no}", cost, "COST", "STOCK")  # noqa: E731
        if packed:
            step.change("Shipments", "Shipment_ID", box, Status=("PACKED", "SHIPPED"), Ship_Date=(was_day or "", str(day)), Carrier=(was_carrier or "", carrier or was_carrier or ""),
                        Tracking_No=(was_tracking or "", tracking or was_tracking or ""))
            books = post()
        else:
            box, books = self.boxed(step, post, dict(SO_ID=order, Ship_Date=str(day), Carrier=carrier, Tracking_No=tracking or None, Warehouse_ID=use[0], Status="DRAFT"), {n: q for n, q in sent.items() if q > SMALL})
        rest = [f"  {x['still']:g} of {x['sku']}" for x in lines if x["still"] > SMALL]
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
    def bill(self, order, day=None):
        o = self.sale(order)
        sent, asked = self.worth(self.lines(order), "sent"), self.asked(order)[0]
        amount = round(sent - asked, 2)
        if amount <= 0:
            raise Refused(f"There is nothing to invoice for {o['no']}: {usd(sent)} was shipped, and {usd(asked)} is invoiced")
        left = self.ask(f"SELECT MAX(Ship_Date) FROM CASCADE_Shipments WHERE SO_ID = {order} AND Status <> 'DRAFT' AND Status <> 'PACKED'")[0][0]
        day = self.dated(day or as_day(left or o["placed"]))
        if left and day < as_day(left):
            raise Refused(f"It cannot be of {day}, before the goods left on {left}")
        net, no = re.fullmatch(r"NET(\d{1,3})", o["terms"] or ""), self.number("AR_Invoices", "Invoice_Number", "AR", day)
        due = day + dt.timedelta(int(net[1]) if net else 30)
        step = Step()
        step.add("AR_Invoices", Customer_ID=whole(o["customer"]), Invoice_Number=no, Invoice_Date=str(day), Due_Date=str(due), Total_Amount=amount, Amount_Paid=0, Status="OPEN", SO_ID=order)
        books = self.post(step, day, "SALES", "SI", f"Invoice {no}", amount, "RECEIVABLE", "SALES")
        return [f"Invoice {no} to {o['name']} for {o['no']}: {usd(amount)}, due {due}", *books]

    def paid(self, invoice, amount=None, method="", reference="", day=None):
        found = self.ask("SELECT i.Invoice_Number, i.Invoice_Date, i.Due_Date, i.Total_Amount, i.Amount_Paid, i.SO_ID, c.Customer_Name, i.Status FROM CASCADE_AR_Invoices i "
                         f"JOIN CASCADE_Customers c ON c.Customer_ID = i.Customer_ID WHERE i.AR_Invoice_ID = {invoice}")
        if not found:
            raise Refused(f"There is no invoice {invoice}")
        no, dated, due, total, before, order, name, was = found[0]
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
        state, step = "PAID" if amount == left else "PARTIAL", Step()
        step.add("AR_Payments", AR_Invoice_ID=invoice, Payment_Date=str(day), Amount=amount, Method=method, Reference=reference)
        step.change("AR_Invoices", "AR_Invoice_ID", invoice, Amount_Paid=(num(before), round(num(before) + amount, 2)), Status=(was, state))
        said = [f"{name} paid {usd(amount)} of invoice {no} by {method}, {reference}", "It is paid in full" if state == "PAID" else f"{usd(round(left - amount, 2))} is left"]
        if order and (o := self.sale(order))["state"] == "SHIPPED":
            asked, had = self.asked(order)
            if asked == round(had + amount, 2) and self.worth(self.lines(order), "sent") <= asked:
                step.change("Sales_Orders", "SO_ID", order, Status=("SHIPPED", "CLOSED"))
                said.append(f"Order {o['no']} is closed")
        return [*said, *self.post(step, day, "FINANCE", "CP", f"Received {no}", amount, "CASH", "RECEIVABLE")]
