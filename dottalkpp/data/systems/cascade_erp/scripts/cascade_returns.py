#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's returns and credits: goods customers send back, goods we send back to vendors, and the money for both
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_returns_test.py
"""Cascade V2's returns and credits. It works on the app's own copy. Every return is of a line of an order. So its price, its currency, its cost and its
lot are known, and nobody types them. The rules:

  AGREE       a customer may send back what they were sent and still have, with a reason. They get a credit, or new ones instead.
  BACK        what came, and what somebody saw: good ones go on the shelf, scrapped ones are written off, and all others go to the quality hold, from
              which nothing is sold. They go back into the lot they left from, and take back the cost they left with, not today's.
  NEW ONES    sent instead are as if the first ones never left: they are still to go on the same order. So there is no credit and no second invoice.
  CREDIT      for goods: the price the customer paid, less what we keep (each reason has its percent). Only for what was invoiced: goods that came back
              before that are left out of the invoice. Without goods: an amount off an order, with the reason in words. Never more than was invoiced. Somebody
              else than who looked at the goods approves it.
  SEND BACK   goods of an order's line to the vendor, out of our stock, or those that were rejected at the door and never were in it. A lot on hold can go.
              When the vendor sends new ones instead, the line of the order waits for them.
  THEIR CREDIT    is compared with what they invoiced us for and we did not keep.
  USE         a credit, ours or theirs, first comes off the open invoices of its own order, by itself. What is left can come off another invoice of the same
              customer or vendor, in the same money and the same company's books, or is paid back. Nothing here sends money.

  THE BOOKS   each in the same commit as its papers, through GLPOST (cascade_erp_gl.dts):
                back            Inventory, and Materials Expense for scrap / Cost of Goods Sold
                credit          Returns and Credits, and the tax of it from Sales Tax Owed / Accounts Receivable
                send back       Goods Not Yet Invoiced / Inventory          at the order's prices. Nothing for what was rejected: it never was in the books
                their credit    Accounts Payable / Goods Not Yet Invoiced
                paid back       Accounts Receivable / Cash, or Cash / Accounts Payable
              A credit has the rate of its order's newest invoice. What a rate did before it is used goes to Exchange Differences (see cascade_money.py).

That a return names the line of the order it was sold on we learned from Apache OFBiz (see CREDITS.md). None of its code is used.
"""
from __future__ import annotations

from cascade_books import Step, typed
from cascade_company import Group
from cascade_money import rounded
from cascade_places import SMALL, num, whole
from cascade_sales import METHODS
from cascade_supply import HOLD, as_day, literal
from company_kit.steps import Refused

# What differs between a credit we gave and one a vendor gave. way: 1 when using it makes what a customer owes larger again
SIDES = {"customer": dict(credits="Customer_Credits", key="Credit_ID", invoices="AR_Invoices", invoice="AR_Invoice_ID", who="Customer_ID", order="SO_ID", rule="RECEIVABLE", way=1, module="SALES", letters="CU"),
         "vendor": dict(credits="Vendor_Credits", key="Vendor_Credit_ID", invoices="AP_Invoices", invoice="AP_Invoice_ID", who="Vendor_ID", order="PO_ID", rule="PAYABLE", way=-1, module="PROCUREMENT", letters="VU")}


class Returner(Group):
    """The steps of returns and credits, beside the others'."""
    T = Group.T

    # ---- what they share
    def reason(self, n):
        found = self.ask(f"SELECT Reason_Code, Reason_Name, Fee_Pct FROM CASCADE_Return_Reasons WHERE Return_Reason_ID = {n} AND Active = 1")
        if not found:
            raise Refused("There is no such reason")
        return dict(code=found[0][0], name=found[0][1], fee=num(found[0][2]))

    def onto(self, step, item, warehouse, qty, cost, lot, day, ref, who):
        """Goods come back onto a shelf, in the lot they left from. They are in no bin until they are put away."""
        if shelf := self.ask(f"SELECT Stock_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item} AND Warehouse_ID = {warehouse}"):
            step.change("Stock_Levels", "Stock_ID", whole(shelf[0][0]), Qty_OnHand=(num(shelf[0][1]), round(num(shelf[0][1]) + qty, 6)))
        else:
            step.add("Stock_Levels", Item_ID=item, Warehouse_ID=warehouse, Qty_OnHand=qty, Qty_Committed=0, Qty_OnOrder=0)
        step.add("Inventory_Movements", Item_ID=item, Warehouse_ID=warehouse, Movement_Type="RETURN", Qty=qty, Unit_Cost=cost, Reference_Type="RT", Reference_ID=ref, Movement_Date=str(day), Created_By=who)
        if lot:
            at = dict(item=item, wh=warehouse, bin=None, lot=lot)
            if place := next((p for p in self.places_of(f"WHERE p.Warehouse_ID = {warehouse}") if (p["item"], p["bin"], p["lot"]) == (item, None, lot)), None):
                step.change("Stock_Places", "Place_ID", place["id"], Qty_Here=(place["qty"], round(place["qty"] + qty, 6)))
            else:
                step.add("Stock_Places", Item_ID=item, Warehouse_ID=warehouse, Lot_ID=lot, Qty_Here=qty)
            step.add("Stock_Trail", **self.track(at, qty, cost, day, "RETURNED", "RT", ref, None, who))

    # ---- a customer sends goods back
    def agree(self, goods, reason, day, instead=False):
        why, lines, orders = self.reason(reason), [], set()
        if not goods:
            raise Refused("Say what comes back")
        for n, qty in goods:
            found = self.ask(f"SELECT l.SO_ID, l.Item_ID, i.SKU, i.Item_Type FROM CASCADE_SO_Lines l JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE l.SOLine_ID = {n}")
            if not found:
                raise Refused(f"There is no order line {n}")
            order, item, sku, kind = whole(found[0][0]), whole(found[0][1]), found[0][2], found[0][3]
            if kind == "SERVICE":
                raise Refused(f"{sku} is a service, so it cannot come back. Give a credit for the order instead")
            orders.add(order)
            at = next(x for x in self.lines(order) if x["id"] == n)
            coming = sum(max(0.0, num(a) - num(b)) for a, b in self.ask(
                f"SELECT l.Qty_Agreed, l.Qty_Back FROM CASCADE_Return_Lines l JOIN CASCADE_Returns r ON r.Return_ID = l.Return_ID WHERE l.SOLine_ID = {n} AND l.No_More = 0 AND r.Status IN ('AGREED', 'PART')"))
            have = at["kept"] - coming
            if not SMALL < qty <= have + SMALL:
                raise Refused(f"They have {max(0.0, have):g} of {sku} from that order" + (f", beside {coming:g} that should come back already" if coming else "") + f", so {qty:g} cannot come back")
            lines.append((n, item, sku, qty, at["price"]))
        if len(orders) > 1:
            raise Refused("Those lines are of several orders. Each order has a return of its own")
        [order] = orders
        o = self.sale(order)
        self.dated(day)
        left = self.ask(f"SELECT MIN(Ship_Date) FROM CASCADE_Shipments WHERE SO_ID = {order} AND Status <> 'DRAFT' AND Status <> 'PACKED'")[0][0]
        if day < as_day(left or o["placed"]):
            raise Refused(f"It cannot be agreed on {day}, before the goods left on {left or o['placed']}")
        no = self.number("Returns", "Return_Number", "RT", day)
        self.write(("Returns", "Return_ID", dict(Return_Number=no, Customer_ID=whole(o["customer"]), SO_ID=order, Return_Date=str(day), Return_Reason_ID=reason, Status="AGREED"), "Return_Number",
                    lambda r: self.rows("Return_Lines", [dict(Return_ID=r, Line_Number=k, SOLine_ID=n, Item_ID=item, Qty_Agreed=qty, Qty_Back=0, Qty_Good=0, Qty_Scrapped=0, What_Next="REPLACE" if instead else "CREDIT", No_More=0)
                                                         for k, (n, item, _sku, qty, _price) in enumerate(lines, 1)])))
        worth = round(sum(round(qty * price, 2) for *_x, qty, price in lines), 2)
        said = [f"Return {no} of {o['name']}, for {o['no']}: {why['name'][:1].lower()}{why['name'][1:]}", *(f"  {qty:g} of {sku}, sold at {self.show(rounded(price, self.coin(o['money'])['decimals']), o['money'])}" for _n, _i, sku, qty, price in lines)]
        if instead:
            return [*said, "New ones go out on the same order when these are here"]
        keep = self.fee(worth, why, o["money"])
        return [*said, f"They paid or owe {self.show(worth, o['money'])} for them" + (f", and we keep {why['fee']:g} %: {self.show(keep, o['money'])}" if keep else "")]

    def fee(self, goods, why, money):
        return rounded(goods * why["fee"] / 100, self.coin(money)["decimals"])

    def lots_out(self, order, item):
        """{lot: how many of it the customer of an order still has}"""
        out = {}
        for sql in (f"SELECT Lot_ID, Qty FROM CASCADE_Stock_Trail WHERE Item_ID = {item} AND Reference_Type = 'SO' AND Reference_ID = {order} AND What = 'TAKEN' AND Lot_ID > 0",
                    f"SELECT t.Lot_ID, t.Qty FROM CASCADE_Stock_Trail t JOIN CASCADE_Returns r ON r.Return_ID = t.Reference_ID WHERE t.Item_ID = {item} AND t.Reference_Type = 'RT' AND t.What = 'RETURNED' AND t.Lot_ID > 0 AND r.SO_ID = {order}"):
            for lot, qty in self.ask(sql):
                out[whole(lot)] = round(out.get(whole(lot), 0.0) - num(qty), 6)
        return {lot: q for lot, q in out.items() if q > SMALL}

    def cost_out(self, order, item, firm, day):
        """What one of an item cost when it left for an order, in the books' money. V1's own shipments did not say, and had the standard cost."""
        left = [(-num(q), num(c)) for q, c in self.ask(f"SELECT Qty, Unit_Cost FROM CASCADE_Inventory_Movements WHERE Item_ID = {item} AND Reference_Type = 'SO' AND Reference_ID = {order} AND Movement_Type = 'ISSUE' AND Qty < 0")]
        if left:
            return round(sum(q * c for q, c in left) / sum(q for q, _c in left), 6)
        return self.cost_in(num(self.ask(f"SELECT Standard_Cost FROM CASCADE_Items WHERE Item_ID = {item}")[0][0]), firm, day)

    def owed(self, back, order, line=None, more=0.0):
        """What a return still has to be credited, before what we keep. more of a line came in this step, and are not in the tables yet."""
        price, lines = {x["id"]: x["price"] for x in self.lines(order)}, self.lines(order)
        goods, mine = 0.0, 0.0
        for n, so_line, qty, what in self.ask(f"SELECT Return_Line_ID, SOLine_ID, Qty_Back, What_Next FROM CASCADE_Return_Lines WHERE Return_ID = {back}"):
            if what == "CREDIT":
                qty = num(qty) + (more if whole(n) == line else 0.0)
                goods += round(qty * price[whole(so_line)], 2)
                if whole(n) == line:
                    mine = whole(so_line)
        for x in lines:
            if x["id"] == mine:
                x["kept"] -= more
        had = sum(num(g) for g, in self.ask(f"SELECT Goods_Amount FROM CASCADE_Customer_Credits WHERE Return_ID = {back} AND Status <> 'DRAFT'"))
        return round(max(0.0, min(goods - had, self.sold(order) - self.credited(order) - self.value(lines, "kept"))), 2)

    def credit_rows(self, back, order, goods):
        """The lines of a credit for a return, below zero, as they take away lines of invoices: what came back of each, and was invoiced and not kept."""
        lines, had, came = self.lines(order), self.invoiced(order), {}
        for line, qty in self.ask(f"SELECT SOLine_ID, Qty_Back FROM CASCADE_Return_Lines WHERE Return_ID = {back} AND What_Next = 'CREDIT'"):
            came[whole(line)] = round(came.get(whole(line), 0.0) + num(qty), 6)
        for line, qty in self.ask(f"SELECT l.SOLine_ID, l.Qty_Invoiced FROM CASCADE_Invoice_Lines l JOIN CASCADE_Customer_Credits k ON k.Credit_ID = l.Credit_ID WHERE k.Return_ID = {back} AND k.Status <> 'DRAFT'"):
            came[whole(line)] = round(came.get(whole(line), 0.0) + num(qty), 6)
        parts = {}
        for x in lines:
            qty, (asked, _amount) = came.get(x["id"], 0.0), had.get(x["id"], (0.0, 0.0))
            if (take := round(min(qty, asked - x["kept"]), 6)) > SMALL:
                parts[x["id"]] = (-take, -round(take * x["price"], 2))
        return self.invoice_rows(lines, parts, -goods)

    def came_back(self, line, qty, good, scrap, who, warehouse=None, lot=None, day=None, last=False):
        found = self.ask("SELECT l.Return_ID, l.SOLine_ID, l.Item_ID, l.Qty_Agreed, l.Qty_Back, l.Qty_Good, l.Qty_Scrapped, l.What_Next, l.No_More, r.Return_Number, r.SO_ID, r.Return_Date, r.Status, r.Return_Reason_ID, i.SKU, l.Last_Date, l.Employee_ID "
                         f"FROM CASCADE_Return_Lines l JOIN CASCADE_Returns r ON r.Return_ID = l.Return_ID JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE l.Return_Line_ID = {line}")
        if not found:
            raise Refused(f"There is no return line {line}")
        back, so_line, item, agreed, before, was_good, was_scrap, what, closed, no, order, since, state, reason, sku, was_day, was_who = found[0]
        back, so_line, item, order, left = whole(back), whole(so_line), whole(item), whole(order), num(agreed) - num(before)
        if state not in ("AGREED", "PART") or num(closed) or left <= SMALL:
            raise Refused(f"Nothing of {sku} is still to come back on {no}")
        o, name = self.sale(order), self.person(who, "Whoever looked at them")
        firm, day = o["firm"], self.dated(day or as_day(since))
        self.note(no)
        qty = left if qty is None else qty
        if day < as_day(since):
            raise Refused(f"It cannot be back on {day}, before it was agreed on {since}")
        if not 0 <= qty <= left + SMALL or (qty <= SMALL and not last):
            raise Refused(f"{left:g} of {sku} should still come back on {no}, not {qty:g}")
        if good < 0 or scrap < 0 or good + scrap > qty + SMALL:
            raise Refused(f"{qty:g} came, so {good:g} good and {scrap:g} scrapped cannot be right")
        hold = max(0.0, round(qty - good - scrap, 6))

        # where they go, and the lot they left from
        places = {whole(w): (code, called) for w, code, called in self.ask("SELECT Warehouse_ID, Warehouse_Code, Warehouse_Name FROM CASCADE_Warehouses")}
        there, whose = warehouse, self.firms_of()
        if warehouse is not None:
            if warehouse not in places:
                raise Refused("There is no such warehouse")
            if places[warehouse][0] == HOLD:
                raise Refused("The quality hold is for those that are not said to be good. Leave the warehouse empty")
            self.own(firm, warehouse, places[warehouse][1], no)
        elif good:
            there = self.first_of(firm, places)
        waits = next((w for w, (code, _n) in places.items() if code == HOLD and whose[w] == firm["id"]), None)
        if hold and waits is None:
            raise Refused(f"{firm['name']} has no quality hold. Say of each whether it is good or scrapped")
        at = next(x for x in self.lines(order) if x["id"] == so_line)
        lots, told = self.lots_out(order, item), []
        codes = {whole(n): c for n, c in self.ask("SELECT Lot_ID, Lot_Number FROM CASCADE_Lots")}
        if lot is not None:
            if lots.get(lot, 0.0) < qty - SMALL:
                raise Refused(f"They have {lots.get(lot, 0.0):g} of that lot from {o['no']}, not {qty:g}")
        elif lots and qty:
            sent = sum(x["kept"] for x in self.lines(order) if x["item"] == item)
            if sent > sum(lots.values()) + SMALL:
                told.append("Some of these were sent without a lot, so they go back without one. If they are of " + " or ".join(codes[n] for n in lots) + ", say so under Lot")
            elif len(lots) == 1:
                lot = next(iter(lots))
            else:
                raise Refused("They were sent some of several lots. Say which these are: " + ", ".join(f"{codes[n]} ({q:g})" for n, q in lots.items()))

        step, cost = Step(), self.cost_out(order, item, firm, day)
        step.company = firm["id"]
        for where, part in ((there, good), (waits, hold)):
            if part > SMALL:
                self.onto(step, item, where, part, cost, lot, day, back, who)
        fault = self.new_fault(step, "RETURNED", item, hold, f"{no}: {self.reason_of(whole(reason))['name']}", day, who, lot, waits) if hold > SMALL else ""
        step.change("Return_Lines", "Return_Line_ID", line, Qty_Back=(num(before), round(num(before) + qty, 6)), Qty_Good=(num(was_good), round(num(was_good) + good, 6)), Qty_Scrapped=(num(was_scrap), round(num(was_scrap) + scrap, 6)),
                    No_More=(0, int(last)), **(dict(Last_Date=(was_day or "", str(day)), Employee_ID=(whole(was_who) or 0, who)) if qty else {}))
        if qty and what == "REPLACE":       # as if they never left
            step.change("SO_Lines", "SOLine_ID", so_line, Qty_Shipped=(at["sent"], round(at["sent"] - qty, 6)), Qty_Backordered=(at["back"], round(at["left"] + qty, 6)))
            step.change("Sales_Orders", "SO_ID", order, Status=(o["state"], "PICKING"))
        elif qty:
            step.change("SO_Lines", "SOLine_ID", so_line, Qty_Returned=(at["returned"], round(at["returned"] + qty, 6)))
        others = self.ask(f"SELECT Qty_Agreed, Qty_Back, No_More FROM CASCADE_Return_Lines WHERE Return_ID = {back} AND Return_Line_ID <> {line}")
        open_still = (not last and left - qty > SMALL) or any(not num(c) and num(a) - num(b) > SMALL for a, b, c in others)
        came = num(before) + qty > SMALL or any(num(b) > SMALL for _a, b, _c in others)
        due = self.owed(back, order, line, qty)
        new = ("PART" if came else "AGREED") if open_still else "CANCELLED" if not came else "HERE" if due else "DONE"
        step.change("Returns", "Return_ID", back, Status=(state, new))
        decimals = self.coin(firm["money"])["decimals"]
        shelf, lost = rounded(round(good + hold, 6) * cost, decimals), rounded(scrap * cost, decimals)
        books = self.post_all(step, day, "SALES", "SR", f"Back from {o['no']}", [("STOCK", shelf), ("SCRAP", lost), ("COST", -round(shelf + lost, 2))])

        said = [f"{no}: {qty:g} of {sku} came back from {o['name']}, and {name} looked at them" if qty else f"{no}: no more of {sku} will come"]
        said += [f"  {part:g} {text}" for part, text in ((good, f"good, in {places[there][1]}" if good else ""), (hold, f"in {places[waits][1]}, until somebody decides about fault {fault} in Quality" if hold else ""), (scrap, "scrapped")) if part > SMALL]
        if lot:
            said.append(f"They are of lot {codes[lot]}")
        said += told
        if qty and what == "REPLACE":
            said.append(f"New ones to go on {o['no']}: {qty:g}")
        elif due and not open_still:
            said.append(f"All of it is here. Somebody can give the credit, for {self.show(due, o['money'])} of goods")
        elif qty and not due:
            said.append("They were not invoiced, and now they will not be. There is nothing to give back")
        if open_still:
            said.append("More of this return should still come")
        if lot and qty and self.ask(f"SELECT Reason_Code FROM CASCADE_Return_Reasons WHERE Return_Reason_ID = {whole(reason)}")[0][0] == "FAULTY":
            gone = self.went(lot)
            said += [f"They are faulty. Where else lot {codes[lot]} went, with this order in it:", *gone, "Hold the lot in Material management, if the others may be faulty too"] if gone else []
        return [*said, *books]

    # ---- credits, ours and the vendors'
    def newest_rate(self, side, order, money, firm, day):
        """The rate of an order's newest invoice."""
        s = SIDES[side]
        found = self.ask(f"SELECT Exchange_Rate, Invoice_Date FROM CASCADE_{s['invoices']} WHERE {s['order']} = {order} ORDER BY {s['invoice']} DESC")
        if found and as_day(found[0][1]) > day:
            raise Refused(f"It cannot be of {day}, before the invoice of {found[0][1]}")
        return num(found[0][0]) if found else self.rate(money, firm, day)

    def spend(self, side, step, credit, amount, had, total, used, booked, cleared, rate, money, firm, day, invoices):
        """Takes up to amount of a credit off invoices, in turn. had: whether there is a row of the credit yet to change. Returns (how much it took, what of the
        credit in the books, what of the invoices in the books, {order: how much of its invoices}, lines to read)."""
        s, took, off_credit, off_bills, orders, said = SIDES[side], 0.0, 0.0, 0.0, {}, []
        for n, no, owes, paid, state, then, worth, gone, order in invoices:
            left = round(num(owes) - num(paid), 2)
            part = min(left, round(amount - took, 2))
            if part <= 0:
                continue
            took = round(took + part, 2)
            rest = round(booked - cleared - off_credit, 2)
            mine = rest if round(used + took, 2) == total else min(rest, self.worth(part, money, rate, firm))
            theirs = round(num(worth) - num(gone), 2)
            theirs = theirs if part == left else min(theirs, self.worth(part, money, num(then), firm))
            off_credit, off_bills = round(off_credit + mine, 2), round(off_bills + theirs, 2)
            state_now = "PAID" if part == left else "PARTIAL"
            step.change(s["invoices"], s["invoice"], whole(n), Amount_Paid=(num(paid), round(num(paid) + part, 2)), Books_Paid=(num(gone), round(num(gone) + theirs, 2)), Status=(state, state_now))
            step.add("Credit_Uses", **{s["key"]: credit or 1, s["invoice"]: whole(n)}, Use_Date=str(day), Amount=part, Books_Amount=mine, Method="INVOICE")
            if order := whole(order):
                orders[order] = round(orders.get(order, 0.0) + part, 2)
            said.append(f"{self.show(part, money)} of it comes off invoice {no}" + (", and that is paid now" if part == left else f". {self.show(round(left - part, 2), money)} is left to pay there"))
        if credit and took:
            step.change(s["credits"], s["key"], credit, Amount_Used=(used, round(used + took, 2)), Books_Used=(cleared, round(cleared + off_credit, 2)), Status=(had, "USED" if round(used + took, 2) == total else "OPEN"))
        elif credit and had == "DRAFT":
            step.change(s["credits"], s["key"], credit, Status=(had, "OPEN"))
        return took, off_credit, off_bills, orders, said

    def open_bills(self, side, where):
        s = SIDES[side]
        return self.ask(f"SELECT {s['invoice']}, Invoice_Number, Total_Amount, Amount_Paid, Status, Exchange_Rate, Books_Total, Books_Paid, {s['order']} FROM CASCADE_{s['invoices']} WHERE {where} AND Status NOT IN ('PAID', 'DRAFT') ORDER BY {s['invoice']}")

    def close_orders(self, step, orders, order=None, credited=0.0):
        """Customers' orders that are done now. orders: {order: how much of its invoices this step took away}; credited: what this step credits of one."""
        said = []
        for n in {**orders, **({order: 0} if order else {})}:
            o = self.sale(n)
            if o["state"] == "SHIPPED" and self.done(n, self.value(self.lines(n), "kept"), orders.get(n, 0.0), credited if n == order else 0.0):
                step.change("Sales_Orders", "SO_ID", n, Status=("SHIPPED", "CLOSED"))
                said.append(f"Order {o['no']} is closed")
        return said

    def credit(self, back, order, amount, fee, why, who, day=None):
        """For a return, or for an order whose goods stay where they are."""
        if (back is None) == (order is None):
            raise Refused("Say which return the credit is for, or which order, and not both")
        name, why = self.person(who, "Whoever approves it"), typed(why.strip(), "The reason")
        if len(why) > 40:
            raise Refused("The reason can be 40 letters long")
        state = None
        if back is not None:
            if amount is not None:
                raise Refused("The return says how much. Leave that empty, or write what we keep")
            found = self.ask(f"SELECT Return_Number, SO_ID, Status, Return_Reason_ID FROM CASCADE_Returns WHERE Return_ID = {back}")
            if not found or found[0][2] not in ("PART", "HERE"):
                raise Refused("Nothing of that return waits for a credit")
            no, order, state, reason = found[0][0], whole(found[0][1]), found[0][2], self.reason_of(whole(found[0][3]))
            looked = self.ask(f"SELECT Employee_ID, Last_Date FROM CASCADE_Return_Lines WHERE Return_ID = {back} AND Qty_Back > 0")
            if who in [whole(n) for n, _d in looked]:
                raise Refused(f"{name} looked at the goods, so somebody else must approve the credit")
            self.two_people(["BACK"], no, "wrote down that these goods came back", "CREDIT", day or as_day(max(d for _n, d in looked)))
            came = as_day(max(d for _n, d in looked))
            day, why = day or came, why or reason["name"]
            if day < came:
                raise Refused(f"It cannot be of {day}, before the goods came back on {came}")
        elif amount is None or not why:
            raise Refused("For an order, say how much and why")
        elif fee:
            raise Refused("We keep something only of goods that come back. Write how much they get")
        o = self.sale(order)
        firm, money = o["firm"], o["money"]
        asked, given = self.sold(order), round(sum(num(t) - num(x) for t, x in self.ask(f"SELECT Total_Amount, Tax_Amount FROM CASCADE_Customer_Credits WHERE SO_ID = {order} AND Status <> 'DRAFT'")), 2)
        if back is not None:
            goods = self.owed(back, order)
            if not goods:
                raise Refused(f"There is nothing to give back for {no}: what came back was credited already, or was never invoiced")
            keep = self.fee(goods, reason, money) if fee is None else fee
            self.amount_in(keep, money)
            if not 0 <= keep <= goods:
                raise Refused(f"The goods are {self.show(goods, money)}, so we cannot keep {keep:,g}")
            total = round(goods - keep, 2)
        else:
            goods, keep, total = 0.0, 0.0, amount
            self.amount_in(total, money)
            if not total > 0:
                raise Refused("A credit is more than 0")
            if day is None:
                raise Refused("Say which day")
        less = max(0.0, round(total - (asked - given), 2)) if back is not None else 0.0     # another credit for the order has given some of it already
        total = round(total - less, 2)
        if total > round(asked - given, 2) + .004:
            raise Refused(f"{self.show(asked, money)} was invoiced for {o['no']}" + (f", and {self.show(given, money)} is given back already" if given else "") + f", so {self.show(total, money)} is too much")
        if total < 0 or (not total and back is None):
            raise Refused(f"All of {o['no']} is given back already")
        self.dated(day)
        rate = self.newest_rate("customer", order, money, firm, day)
        goods_back = self.credit_rows(back, order, goods) if goods else []
        net, number = total, self.number("Customer_Credits", "Credit_Number", "CN", day)
        tax, tax_booked, taxed = self.tax_back(order, net, round(asked - given, 2), money, rate, firm, day) if net else (0.0, 0.0, [])
        total = round(net + tax, 2)
        booked = self.worth(total, money, rate, firm)
        self.allowed("CREDIT", day, [(f"C{whole(o['customer'])}", total, money)], number)
        said = [f"Credit {number} to {o['name']} for {o['no']}: {self.show(total, money)}, approved by {name}"]
        if keep:
            said.append(f"The goods are {self.show(goods, money)}, and we keep {self.show(keep, money)}")
        if tax:
            said.append(f"The sales tax of {self.show(net, money)} goes back too: {self.show(tax, money)}")
        if less:
            said.append(f"{self.show(less, money)} of it was given back already, by another credit for {o['no']}")

        def rest(n):
            step = Step()
            step.company = firm["id"]
            took, off, bills, orders, lines = self.spend("customer", step, n, total, "DRAFT", total, 0.0, booked, 0.0, rate, money, firm, day, self.open_bills("customer", f"SO_ID = {order}"))
            if n and not total:             # we keep all of it
                step.sets = [s for s in step.sets if s[0] != "Customer_Credits"]
                step.change("Customer_Credits", "Credit_ID", n, Status=("DRAFT", "USED"))
            if back is not None and state == "HERE":
                step.change("Returns", "Return_ID", back, Status=("HERE", "DONE"))
            for row in goods_back:
                step.add("Invoice_Lines", Credit_ID=n or 1, **row)
            for row in taxed:
                step.add("Tax_Lines", Credit_ID=n or 1, **row)
            done = self.close_orders(step, orders, order, goods)
            books = self.post_all(step, day, "SALES", "SC", f"Credit {number}", [("CREDITED", round(booked - tax_booked, 2)), ("SALES_TAX", tax_booked), ("RECEIVABLE", round(off - bills - booked, 2)), ("EXCHANGE", round(bills - off, 2))])
            left = round(total - took, 2)
            return [*lines, *([f"{self.show(left, money)} is left for another invoice, or to be paid back"] if left else []), *self.said_rate(money, firm, rate), *done, *books]
        return said + self.under("Customer_Credits", "Credit_ID", dict(Credit_Number=number, Customer_ID=whole(o["customer"]), SO_ID=order, Return_ID=back, Credit_Date=str(day), Goods_Amount=goods, Fee=keep, Total_Amount=total, Tax_Amount=tax, Amount_Used=0, Why=why,
                                                                       Employee_ID=who, Company_ID=firm["id"], Currency_ID=money, Exchange_Rate=rate, Books_Total=booked, Books_Tax=tax_booked, Books_Used=0), "Credit_Number", rest)

    def reason_of(self, n):
        """A reason, also one that is not used any more."""
        code, name, fee = self.ask(f"SELECT Reason_Code, Reason_Name, Fee_Pct FROM CASCADE_Return_Reasons WHERE Return_Reason_ID = {n}")[0]
        return dict(code=code, name=name, fee=num(fee))

    def use_credit(self, side, credit, invoice=None, amount=None, method="", reference="", day=None):
        s = SIDES[side]
        found = self.ask(f"SELECT Credit_Number, {s['who']}, Credit_Date, Total_Amount, Amount_Used, Status, Company_ID, Currency_ID, Exchange_Rate, Books_Total, Books_Used FROM CASCADE_{s['credits']} WHERE {s['key']} = {credit} AND Status <> 'DRAFT'")
        if not found:
            raise Refused(f"There is no credit {credit}")
        no, who, given, total, used, state, company, money, rate, booked, cleared = found[0]
        firm, money, total, used, booked, cleared, rate = self.firm(whole(company)), self.coin(whole(money))["id"], num(total), num(used), num(booked), num(cleared), num(rate)
        left = round(total - used, 2)
        self.dated(day)
        if state != "OPEN" or left <= 0:
            raise Refused(f"All of credit {no} is used")
        if day < as_day(given):
            raise Refused(f"It cannot be used on {day}, before the credit of {given}")
        if amount is not None and not (round(amount, 2) == amount and 0 < amount <= left):
            raise Refused(f"{self.show(left, money)} is left of credit {no}, not {amount:,g}")
        step = Step()
        step.company = firm["id"]
        if invoice is not None:
            if method or reference:
                raise Refused("How and the reference are for money that is paid back. Leave them empty")
            bill = self.ask(f"SELECT Invoice_Number, {s['who']}, Company_ID, Currency_ID, Invoice_Date, Total_Amount, Amount_Paid FROM CASCADE_{s['invoices']} WHERE {s['invoice']} = {invoice}")
            if not bill:
                raise Refused(f"There is no invoice {invoice}")
            name, whose, its_firm, its_money, dated, owes, paid = bill[0]
            if (whole(whose), self.firm(whole(its_firm))["id"], self.coin(whole(its_money))["id"]) != (whole(who), firm["id"], money):
                raise Refused(f"Invoice {name} is of another {side}, company or currency than credit {no}")
            open_now = round(num(owes) - num(paid), 2)
            if open_now <= 0:
                raise Refused(f"Invoice {name} is paid")
            if day < as_day(dated):
                raise Refused(f"It cannot be used on {day}, before the invoice of {dated}")
            if amount is not None and amount > open_now:
                raise Refused(f"{self.show(open_now, money)} is left to pay on {name}, not {amount:,g}")
            self.amount_in(amount or 0.0, money)
            took, off, bills, orders, said = self.spend(side, step, credit, min(left, open_now) if amount is None else amount, state, total, used, booked, cleared, rate, money, firm, day, self.open_bills(side, f"{s['invoice']} = {invoice}"))
            said = [f"Credit {no}:", *said, *(self.close_orders(step, orders) if side == "customer" else [])]
            amounts = [(s["rule"], s["way"] * round(off - bills, 2)), ("EXCHANGE", s["way"] * round(bills - off, 2))]
        else:
            took = left if amount is None else amount
            self.amount_in(took, money)
            if side == "customer":
                self.allowed("PAY", day, [(f"C{whole(who)}", took, money)], no)
            if (method := method.strip().upper() or "ACH") not in METHODS:
                raise Refused("It is paid back by " + ", ".join(METHODS[:-1]) + " or " + METHODS[-1])
            reference = typed(reference.strip(), "The reference") or self.number("Credit_Uses", "Reference", "RF", day)
            if len(reference) > 13:
                raise Refused("The reference can be 13 letters long")
            if self.ask(f"SELECT Credit_Use_ID FROM CASCADE_Credit_Uses WHERE Reference = {literal(reference)}"):
                raise Refused(f"{reference} is here already")
            now = self.rate(money, firm, day)
            cash, off = self.settle(took, left, money, firm, now, rate, booked, cleared)
            step.add("Credit_Uses", **{s["key"]: credit}, Use_Date=str(day), Amount=took, Books_Amount=off, Method=method, Reference=reference, Entry_Ref="")
            step.change(s["credits"], s["key"], credit, Amount_Used=(used, round(used + took, 2)), Books_Used=(cleared, round(cleared + off, 2)), Status=(state, "USED" if took == left else "OPEN"))
            who_paid = f"We paid {self.show(took, money)} of credit {no} back" if side == "customer" else f"They paid {self.show(took, money)} of credit {no} back"
            said = [f"{who_paid} by {method}, {reference}", *self.said_rate(money, firm, now)]
            amounts = [(s["rule"], s["way"] * off), ("CASH", -s["way"] * cash), ("EXCHANGE", s["way"] * round(cash - off, 2))]
        rest = round(left - took, 2)
        return [*said, f"{self.show(rest, money)} of the credit is left" if rest else "All of the credit is used", *self.post_all(step, day, s["module"] if invoice is not None else "FINANCE", s["letters"], f"Credit {no}", amounts)]

    # ---- we send goods back
    def send_back(self, line, qty, rejected, spot, warehouse, reason, instead, day):
        found = self.ask("SELECT l.PO_ID, l.Item_ID, l.Qty_Ordered, l.Qty_Received, l.Unit_Price, o.PO_Number, o.Vendor_ID, o.Status, i.SKU, o.Company_ID, o.Currency_ID, o.Exchange_Rate, v.Vendor_Name FROM CASCADE_PO_Lines l "
                         f"JOIN CASCADE_Purchase_Orders o ON o.PO_ID = l.PO_ID JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID JOIN CASCADE_Vendors v ON v.Vendor_ID = o.Vendor_ID WHERE l.POLine_ID = {line}")
        if not found:
            raise Refused(f"There is no order line {line}")
        po, item, _ordered, came, price, no, vendor, state, sku, company, money, rate, name = found[0]
        po, item, why = whole(po), whole(item), self.reason(reason)
        firm, money, rate = self.firm(whole(company)), self.coin(whole(money))["id"], num(rate)
        got = self.ask(f"SELECT Receipt_Date, Qty_Accepted, Qty_Rejected, Books_Value FROM CASCADE_Receiving WHERE POLine_ID = {line}")
        gone = self.ask(f"SELECT Qty_Returned, Books_Value FROM CASCADE_Vendor_Returns WHERE POLine_ID = {line} AND From_Shelf = {int(not rejected)} AND Status <> 'DRAFT'")
        have = round(sum(num(r[2 if rejected else 1]) for r in got) - sum(num(q) for q, _v in gone), 6)
        what = "were rejected when they came and are still here" if rejected else "were accepted and did not go back"
        if qty is None and not rejected:
            raise Refused(f"How many go back? {have:g} of {sku} {what}")
        qty = have if qty is None else qty
        if not SMALL < qty <= have + SMALL:
            raise Refused(f"{max(0.0, have):g} of {sku} from {no} {what}, so {qty:g} cannot go back")
        self.dated(day)
        if day < (first := min(as_day(r[0]) for r in got)):
            raise Refused(f"They cannot leave on {day}, before they came on {first}")
        step, where, at = Step(), "", None
        step.company = firm["id"]
        if rejected:
            if spot is not None or warehouse is not None:
                raise Refused("What was rejected is in no bin and no warehouse of ours. Leave those empty")
            worth = 0.0
        else:
            places = {whole(w): (code, called) for w, code, called in self.ask("SELECT Warehouse_ID, Warehouse_Code, Warehouse_Name FROM CASCADE_Warehouses")}
            if spot is not None:
                at = next((p for p in self.places_of(f"WHERE p.Place_ID = {spot}") if p["item"] == item), None)
                if at is None or warehouse not in (None, at["wh"]):
                    raise Refused(f"No {sku} is in that bin or lot" + (" of that warehouse" if at else ""))
                if qty > at["qty"] + SMALL:
                    raise Refused(f"{at['qty']:g} of {sku} are in {self.spot(at)}, not {qty:g}")
                warehouse = at["wh"]
            warehouse = warehouse or self.first_of(firm, places)
            if warehouse not in places:
                raise Refused("There is no such warehouse")
            self.own(firm, warehouse, places[warehouse][1], no)
            shelf = self.ask(f"SELECT Stock_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item} AND Warehouse_ID = {warehouse}")
            if not shelf or num(shelf[0][1]) < qty - SMALL:
                raise Refused(f"{num(shelf[0][1]) if shelf else 0:g} of {sku} are in {places[warehouse][1]}, not {qty:g}")
            # the last of a line takes what is left of its value, so no cent stays behind
            rest = round(sum(num(r[3]) for r in got) - sum(num(v) for _q, v in gone), 2)
            worth, where = rest if abs(have - qty) <= SMALL else min(rest, self.worth(qty * num(price), money, rate, firm)), f" from {places[warehouse][1]}" + (f", {self.spot(at)}" if at else "")
            step.change("Stock_Levels", "Stock_ID", whole(shelf[0][0]), Qty_OnHand=(num(shelf[0][1]), round(num(shelf[0][1]) - qty, 6)))
        if instead:                         # as if they never came
            step.change("PO_Lines", "POLine_ID", line, Qty_Received=(num(came), round(num(came) - qty, 6)))
            step.change("Purchase_Orders", "PO_ID", po, Status=(state, "PARTIAL"))
        billed = round(sum(num(a) for a, in self.ask(f"SELECT Total_Amount FROM CASCADE_AP_Invoices WHERE PO_ID = {po}")) - self.credits_for(po), 2)
        kept = round(self.accepted(po) - (0.0 if rejected else qty * num(price)), 2)
        waits = not instead and billed > kept
        number, each = self.number("Vendor_Returns", "Return_Number", "RV", day), self.worth(num(price), money, rate)
        said = [f"Return {number}: {qty:g} of {sku} go back to {name}{where}", why["name"]]
        if instead:
            said.append(f"New ones to come on {no}: {qty:g}")
        elif waits:
            said.append(f"They invoiced {self.show(billed, money)} for {no}, and what we keep of it is worth {self.show(kept, money)}. Enter their credit when it comes")
        else:
            said.append(f"They did not invoice these, so no credit is needed. Look that their invoice for {no} leaves them out")

        def rest_of(n):
            if not rejected:
                step.add("Inventory_Movements", Item_ID=item, Warehouse_ID=warehouse, Movement_Type="RETURN", Qty=-qty, Unit_Cost=each, Reference_Type="VR", Reference_ID=n or 1, Movement_Date=str(day))
                if at:                      # this bin or lot, and not the one the rule would take. It may be on hold
                    step.placed = True
                    step.change("Stock_Places", "Place_ID", at["id"], Qty_Here=(at["qty"], round(at["qty"] - qty, 6)))
                    step.add("Stock_Trail", **self.track(at, -qty, each, day, "TAKEN", "VR", n or 1))
            if n:
                step.change("Vendor_Returns", "Vendor_Return_ID", n, Status=("DRAFT", "SENT" if waits else "DONE"))
            return self.post(step, day, "PROCUREMENT", "VR", f"Sent back of {no}", worth, "TO_INVOICE", "STOCK")
        return said + self.under("Vendor_Returns", "Vendor_Return_ID", dict(Return_Number=number, Vendor_ID=whole(vendor), PO_ID=po, POLine_ID=line, Item_ID=item, Qty_Returned=qty, From_Shelf=int(not rejected), Return_Date=str(day), Return_Reason_ID=reason,
                                                                            What_Next="REPLACE" if instead else "CREDIT", Books_Value=worth), "Return_Number", rest_of)

    def vendor_credit(self, po, back, number, amount, day):
        found = self.ask(f"SELECT o.PO_Number, o.Vendor_ID, v.Vendor_Name, o.Company_ID, o.Currency_ID, o.Exchange_Rate FROM CASCADE_Purchase_Orders o JOIN CASCADE_Vendors v ON v.Vendor_ID = o.Vendor_ID WHERE o.PO_ID = {po} AND o.Status <> 'DRAFT'")
        if not found:
            raise Refused(f"There is no order {po}")
        no, vendor, name, company, money, then = found[0]
        firm, money, vendor, number = self.firm(whole(company)), self.coin(whole(money))["id"], whole(vendor), typed(number.strip(), "The number of their credit")
        self.dated(day)
        if not 1 <= len(number) <= 14:
            raise Refused("The number of their credit must be 1 to 14 letters long")
        if any((n or "").upper() == number.upper() for n, in self.ask(f"SELECT Credit_Number FROM CASCADE_Vendor_Credits WHERE Vendor_ID = {vendor}")):
            raise Refused(f"{name}'s credit {number} is here already")
        if not amount > 0:
            raise Refused("A credit is more than 0")
        self.amount_in(amount, money)
        waiting = [(whole(n), r, as_day(d)) for n, r, d in self.ask(f"SELECT Vendor_Return_ID, Return_Number, Return_Date FROM CASCADE_Vendor_Returns WHERE PO_ID = {po} AND Status = 'SENT' ORDER BY Vendor_Return_ID")]
        if back is not None and back not in [n for n, *_ in waiting]:
            raise Refused(f"That return is not of {no}, or does not wait for a credit")
        mine = [r for r in waiting if back in (None, r[0])]
        if mine and day < (sent := max(d for *_, d in mine)):
            raise Refused(f"It cannot be of {day}, before the goods went back on {sent}")
        billed = round(sum(num(a) for a, in self.ask(f"SELECT Total_Amount FROM CASCADE_AP_Invoices WHERE PO_ID = {po}")) - self.credits_for(po), 2)
        if amount > billed + .004:
            raise Refused(f"They invoiced {self.show(billed, money)} for {no}, less what they credited, so {self.show(amount, money)} is too much")
        should = round(billed - self.accepted(po), 2)
        rate = self.newest_rate("vendor", po, money, firm, day)
        booked, goods = self.worth(amount, money, rate, firm), self.worth(amount, money, num(then), firm)
        said = [f"{name}'s credit {number} for {no}: {self.show(amount, money)}", *(f"  for return {r}" for _n, r, _d in mine)]
        said.append("It is as much as it should be" if amount == should else f"Look at it: they invoiced {self.show(billed, money)}, and what we kept is worth {self.show(self.accepted(po), money)}, so it should be {self.show(max(0.0, should), money)}")

        def rest(n):
            step = Step()
            step.company = firm["id"]
            took, off, bills, _orders, lines = self.spend("vendor", step, n, amount, "DRAFT", amount, 0.0, booked, 0.0, rate, money, firm, day, self.open_bills("vendor", f"PO_ID = {po}"))
            for r, _no, _d in mine:
                step.change("Vendor_Returns", "Vendor_Return_ID", r, Status=("SENT", "DONE"))
            books = self.post_all(step, day, "PROCUREMENT", "VC", f"Credit {number}", [("PAYABLE", round(booked - off + bills, 2)), ("TO_INVOICE", -goods), ("EXCHANGE", round(goods - booked + off - bills, 2))])
            left = round(amount - took, 2)
            return [*lines, *([f"{self.show(left, money)} is left for another invoice of theirs, or to be paid back"] if left else []), *self.said_rate(money, firm, rate), *books]
        return said + self.under("Vendor_Credits", "Vendor_Credit_ID", dict(Credit_Number=number, Vendor_ID=vendor, PO_ID=po, Credit_Date=str(day), Total_Amount=amount, Amount_Used=0, Company_ID=firm["id"], Currency_ID=money, Exchange_Rate=rate,
                                                                            Books_Goods=goods, Books_Total=booked, Books_Used=0), "Credit_Number", rest)
