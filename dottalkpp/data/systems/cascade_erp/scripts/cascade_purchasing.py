#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's purchasing: requests, orders made from them, goods coming in, vendors' invoices and paying them
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_purchasing_test.py
"""Cascade V2's purchasing. It works on the app's own copy, and writes its steps the way cascade_supply.py does. The rules:

  ASK         anybody can ask for something a vendor sells us.
  ORDER       somebody else must approve it. It becomes one purchase order for each vendor, from the vendor we prefer for each item, at
              that vendor's price, and never fewer than the vendor's minimum.
  RECEIVE     against a line of an order, never more than is still to come. What the inspector accepts goes on the shelf; what is rejected
              does not. Both count as received, as in V1's rows. A rejected part comes again when it is sent back for new ones (cascade_returns.py).
  INVOICE     a vendor's invoice for an order, once. It is due after the vendor's own terms (NET30 is 30 days). What it asks is compared
              with what was accepted, at the order's prices, and a difference is said.
  PAY         all of what is left, or a part. Not for more than the goods we accepted are worth, unless the box for that is ticked.
              Nothing here sends money: it writes down that it was paid.

  THE BOOKS   three steps write in the ledger, each in the same commit as its papers, through GLPOST (cascade_erp_gl.dts):
                receive     Inventory / Goods Not Yet Invoiced      what we accepted, at the order's prices
                invoice     Goods Not Yet Invoiced / Accounts Payable       what the vendor asks
                pay         Accounts Payable / Cash
              So Accounts Payable is what vendors asked and we have not paid, and Goods Not Yet Invoiced is what we accepted less what was
              asked for it. When an order is done, what is left there is a difference somebody must look at.
              They are the books of the order's company, in its money. Goods come in at the rate of the order's day, and the invoice and each payment are at
              the rate of their own; what the rate did in between goes to Exchange Differences (see cascade_money.py).
              The accounts are rows of Posting_Rules, not in this file. A step dated in a closed month is refused, papers and all.

That goods wait in an account of their own until the vendor's invoice comes, and that a table says which account a kind of posting uses, we learned
from Apache OFBiz (see CREDITS.md). None of its code is used.
"""
from __future__ import annotations

import datetime as dt
import re

from cascade_books import Step, typed, write_step
from cascade_money import OURS, rounded
from cascade_supply import HOLD, PO_DONE, SMALL, Supply, as_day, days, num, whole  # noqa: F401
from company_kit.steps import Refused, literal


def usd(v):
    return f"${v:,.2f}"


class Office(Supply):
    """Purchasing's steps, beside the supply chain's."""
    T = [*Supply.T, *(f"CASCADE_{t}" for t in ("Employees", "Purchase_Requests", "Request_Lines", "Receiving", "AP_Invoices", "AP_Payments",
                                                   "GL_Accounts", "GL_Journal", "GL_Entries", "GL_Periods", "Posting_Rules",
                                                   "Return_Lines", "Return_Reasons", "Customer_Credits", "Vendor_Credits", "Credit_Uses"))]

    def person(self, n, what):
        found = self.ask(f"SELECT First_Name, Last_Name, Status FROM CASCADE_Employees WHERE Employee_ID = {n}")
        if not found or found[0][2] != "ACTIVE":
            raise Refused(f"{what} must be somebody who works here now")
        return f"{found[0][0]} {found[0][1]}"

    # ---- the books
    also = None                             # what goes in the same commit as the next entry, when its number is known

    def under(self, table, key, row, number, rest):
        """A new paper whose number other rows carry. It is saved first, as DRAFT, and rest(its key) writes all that goes with it, its Status too, in one
        commit. Refused after that, the DRAFT is taken away again. When the form is only tried, rest gets 0."""
        data, n = self.data, 0
        row = {**row, "Status": "DRAFT"}
        if data.only_try:
            data._transaction(self.rows(table, [row]), "ROLLBACK")
        else:
            data.write(self.rows(table, [row]))
            n = whole(self.ask(f"SELECT MAX({key}) FROM CASCADE_{table} WHERE {number} = {literal(row[number])} AND Status = 'DRAFT'")[0][0])
        try:
            return rest(n)
        except Refused:
            if n:
                data.write([(f"DELETE FROM CASCADE_{table} WHERE {key} = {n} AND Status = 'DRAFT'", 1)])
                data.wrote = False
            raise

    def post(self, step, day, module, letters, about, dollars, debit, credit):
        """Writes a step with its entry: dollars from one kind of account to another. Returns its lines, to be read."""
        return self.post_all(step, day, module, letters, about, [(debit, dollars), (credit, -dollars)])

    def post_all(self, step, day, module, letters, about, amounts):
        """The same for any number of accounts: [(the code of a row of Posting_Rules, dollars)], a debit plus and a credit minus. What is 0 is left out.
        step.company is whose books they are, else the first company's, and the amounts are in that company's own money."""
        firm = self.firm(step.company)
        step.company = firm["id"]
        found = self.ask(f"SELECT Status FROM CASCADE_GL_Periods WHERE Period = '{day:%Y-%m}'")
        if not found:
            raise Refused(f"The books have no month {day:%Y-%m}")
        if found[0][0] != "OPEN":
            raise Refused(f"The books of {day:%Y-%m} are closed")
        sides, said, rules = [], [], {}
        if amounts := [(rule, cents) for rule, dollars in amounts if (cents := round(dollars * 100))]:
            for rule, cents in amounts:
                account = self.ask(f"SELECT a.Account_ID, a.Account_Code, a.Account_Name, a.Active FROM CASCADE_Posting_Rules r JOIN CASCADE_GL_Accounts a ON a.Account_ID = r.Account_ID WHERE r.Rule_Code = '{rule}'")
                if len(account) != 1 or not num(account[0][3]):
                    raise Refused(f"Posting_Rules must name one active account for {rule}")
                number = whole(account[0][0])
                if number in rules:
                    raise Refused(f"Posting_Rules names the same account for {rules[number]} and {rule}")
                rules[number] = rule
                sides.append((number, cents))
                said.append(f"  {'debit ' if cents > 0 else 'credit'} {account[0][1]} {account[0][2]}: {self.show(abs(cents) / 100, firm['money'])}")
            ref = self.number("GL_Entries", "Source_Ref", letters, day)
            step.entry = (module, ref, about, sides)
            for _table, row in step.new:    # a payment says which entry it is in
                if "Entry_Ref" in row:
                    row["Entry_Ref"] = ref
            if self.also:                   # a line of a bank statement that this entry is for (cascade_bank.py)
                self.also(step, module, ref, sum(cents for rule, cents in amounts if rule == "CASH") / 100)
            said.insert(0, f"In the books, {ref}:" if firm["id"] == OURS else f"In the books of {firm['name']}, {ref}:")
        if not step.placed:                 # which bins and lots the goods come out of (cascade_places.py)
            places, trail = self.taken([(r["Item_ID"], r["Warehouse_ID"], -r["Qty"], r["Unit_Cost"], r["Reference_Type"], r["Reference_ID"]) for t, r in step.new if t == "Inventory_Movements" and r["Qty"] < 0], day)
            for n, had, now in places:
                step.change("Stock_Places", "Place_ID", n, Qty_Here=(had, now))
            for row in trail:
                step.add("Stock_Trail", **row)
        write_step(self.data, step, day)
        return said

    def settle(self, amount, left, money, firm, now, then, booked, cleared):
        """A payment of an invoice, in the company's money: (what it is at the rate of its day, what of the invoice in the books it takes away). The last payment takes what is left there."""
        self.amount_in(amount, money)
        rest = round(booked - cleared, 2)
        return self.worth(amount, money, now, firm), rest if amount == left else min(rest, self.worth(amount, money, then, firm))

    # ---- asking and ordering
    def request(self, who, goods, day, needed=None, company=None):
        firm = self.firm(company)
        name, items = self.person(who, "Whoever asks"), self.items()
        if not goods:
            raise Refused("Say what is needed")
        self.dated(day)
        if needed and needed < day:
            raise Refused(f"It cannot be needed on {needed}, before it is asked for on {day}")
        for i, qty in goods:
            if i not in items:
                raise Refused(f"There is no item {i}")
            if items[i]["vendor"] is None:
                raise Refused(f"No vendor sells us {items[i]['sku']}" + (". We make it ourselves" if items[i]["make"] else ""))
            if not 0 < qty < 1e9:
                raise Refused(f"How many of {items[i]['sku']}? It must be more than 0")
        no = self.number("Purchase_Requests", "Request_Number", "PQ", day)
        self.note(no)
        self.write(("Purchase_Requests", "Request_ID", dict(Request_Number=no, Company_ID=firm["id"], Employee_ID=who, Request_Date=str(day), Needed_By=str(needed) if needed else None, Status="OPEN"), "Request_Number",
                    lambda n: self.rows("Request_Lines", [dict(Request_ID=n, Line_Number=k, Item_ID=i, Qty_Requested=q) for k, (i, q) in enumerate(goods, 1)])))
        return [f"Request {no}, by {name}" + ("" if firm["id"] == OURS else f", for {firm['name']}"), *(f"  {q:g} of {items[i]['sku']}" for i, q in goods), "Somebody else can order it now"]

    def approve(self, request, who, day=None):
        """A request becomes a purchase order for each vendor."""
        found = self.ask(f"SELECT Request_Number, Employee_ID, Request_Date, Needed_By, Status, Company_ID FROM CASCADE_Purchase_Requests WHERE Request_ID = {request}")
        if not found:
            raise Refused(f"There is no request {request}")
        no, asker, asked, needed, state, company = found[0]
        if state != "OPEN":
            raise Refused(f"Request {no} is {state}")
        name = self.person(who, "Whoever approves it")
        if who == whole(asker):
            raise Refused(f"{name} asked for it, so somebody else must approve it")
        self.two_people(["REQUEST"], no, "wrote this request down", "ORDER", day or as_day(asked))
        day, items, by_vendor, told = self.dated(day or as_day(asked)), self.items(), {}, []
        if day < as_day(asked):
            raise Refused(f"It cannot be ordered on {day}, before it was asked for on {asked}")
        for line, i, qty in self.ask(f"SELECT Request_Line_ID, Item_ID, Qty_Requested FROM CASCADE_Request_Lines WHERE Request_ID = {request} ORDER BY Line_Number"):
            it, qty = items.get(whole(i)), num(qty)
            if it is None or it["vendor"] is None:
                raise Refused(f"No vendor sells us item {whole(i)} now")
            if qty < it["least"]:
                told.append(f"{it['sku']}: {it['least']:g} and not {qty:g}, because the vendor sells no fewer")
            by_vendor.setdefault(it["vendor"], []).append((whole(line), whole(i), max(qty, it["least"]), it))
        if not by_vendor:
            raise Refused(f"Request {no} has no lines")
        firm = self.firm(whole(company))
        vendors = {whole(v): n for v, n in self.ask("SELECT Vendor_ID, Vendor_Name FROM CASCADE_Vendors")}
        new, asks, said = [], [], [f"Request {no}, approved by {name}"]
        for k, (v, lines) in enumerate(by_vendor.items()):
            po, ready = self.number("Purchase_Orders", "PO_Number", "PO", day, k), day + dt.timedelta(max(it["lead"] for *_, it in lines))
            coin = self.coin(lines[0][3]["money"])
            rate, each = self.rate(coin["id"], firm, day), [rounded(q * it["price"], coin["decimals"]) for _l, _i, q, it in lines]
            total = round(sum(each), 2)
            asks.append((f"V{v}", total, coin["id"]))

            def rest(n, lines=lines, each=each):
                return [*self.rows("PO_Lines", [dict(PO_ID=n, Item_ID=i, Line_Number=at, Qty_Ordered=q, Qty_Received=0, Unit_Price=it["price"], Line_Total=each[at - 1])
                                                for at, (_l, i, q, it) in enumerate(lines, 1)]),
                        *((f"UPDATE CASCADE_Request_Lines SET PO_ID = {n} WHERE Request_Line_ID = {line}", 1) for line, *_ in lines)]
            new.append(("Purchase_Orders", "PO_ID", dict(Company_ID=firm["id"], Currency_ID=coin["id"], Exchange_Rate=rate, PO_Number=po, Vendor_ID=v, Order_Date=str(day), Expected_Date=str(ready), Status="SENT", Total_Amount=total, Approved_By=who,
                                                         Notes=f"Request {no}"[:21]), "PO_Number", rest))
            said.append(f"Purchase order {po}: {vendors[v]}, {self.show(total, coin['id'])}, expected {ready}")
            said += [f"  {x}" for x in self.said_rate(coin["id"], firm, rate)]
            if needed and ready > as_day(needed):
                said.append(f"  That is {days((ready - as_day(needed)).days)} later than it is needed")
        self.allowed("ORDER", day, asks, no, (whole(asker),))
        first = new[0][4]       # the request is done in the same transaction as the orders
        new[0] = (*new[0][:4], lambda n: [*first(n), (f"UPDATE CASCADE_Purchase_Requests SET Status = 'ORDERED' WHERE Request_ID = {request} AND Status = 'OPEN'", 1)])
        self.write(*new)
        return said + told

    # ---- goods coming in
    def first_of(self, firm, places):
        """The warehouse goods come in when nobody says: the main one, or a company's own first one."""
        whose = self.firms_of()
        mine = [w for w in places if whose[w] == firm["id"] and places[w][0] != HOLD]
        if not mine:
            raise Refused(f"{firm['name']} has no warehouse yet. Add one in Company setup")
        return next((w for w in mine if places[w][0] == "MAIN"), mine[0])

    def receive(self, line, qty=None, rejected=0.0, inspector=None, warehouse=None, day=None):
        found = self.ask("SELECT l.PO_ID, l.Item_ID, l.Qty_Ordered, l.Qty_Received, l.Unit_Price, o.PO_Number, o.Order_Date, o.Expected_Date, o.Status, i.SKU, o.Company_ID, o.Currency_ID, o.Exchange_Rate FROM CASCADE_PO_Lines l "
                         f"JOIN CASCADE_Purchase_Orders o ON o.PO_ID = l.PO_ID JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE l.POLine_ID = {line}")
        if not found:
            raise Refused(f"There is no order line {line}")
        po, item, ordered, came, price, no, placed, expected, state, sku, company, money, rate = found[0]
        left = num(ordered) - num(came)
        if state in PO_DONE or state == "DRAFT" or left < SMALL:
            raise Refused(f"Nothing of {sku} is still to come on {no}")
        qty, day = left if qty is None else qty, self.dated(day or as_day(expected or placed))
        if day < as_day(placed):
            raise Refused(f"It cannot come on {day}, before it was ordered on {placed}")
        if not 0 < qty <= left + SMALL:
            raise Refused(f"{left:g} of {sku} are still to come on {no}, not {qty:g}")
        if not 0 <= rejected <= qty:
            raise Refused(f"{qty:g} came, so {rejected:g} of them cannot be rejected")
        if inspector is not None:
            self.person(inspector, "The inspector")
        places = {whole(w): (code, name) for w, code, name in self.ask("SELECT Warehouse_ID, Warehouse_Code, Warehouse_Name FROM CASCADE_Warehouses")}
        firm, money, rate = self.firm(whole(company)), self.coin(whole(money))["id"], num(rate)
        there = warehouse or self.first_of(firm, places)
        if there not in places:
            raise Refused("There is no such warehouse")
        self.own(firm, there, places[there][1], no)
        good, item, po = qty - rejected, whole(item), whole(po)
        step, worth = Step(), self.worth(good * num(price), money, rate, firm)      # at the order's own rate
        step.company = firm["id"]
        step.add("Receiving", Books_Value=worth, PO_ID=po, POLine_ID=line, Receipt_Date=str(day), Qty_Received=qty, Qty_Accepted=good, Qty_Rejected=rejected, Inspector_ID=inspector,
                 Warehouse_ID=there, Status="ACCEPTED" if not rejected else "PARTIAL" if good else "REJECTED")
        step.change("PO_Lines", "POLine_ID", line, Qty_Received=(num(came), round(num(came) + qty, 6)))
        if good:
            if shelf := self.ask(f"SELECT Stock_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item} AND Warehouse_ID = {there}"):
                step.change("Stock_Levels", "Stock_ID", whole(shelf[0][0]), Qty_OnHand=(num(shelf[0][1]), round(num(shelf[0][1]) + good, 6)))
            else:
                step.add("Stock_Levels", Item_ID=item, Warehouse_ID=there, Qty_OnHand=good, Qty_Committed=0, Qty_OnOrder=0)
            step.add("Inventory_Movements", Item_ID=item, Warehouse_ID=there, Movement_Type="RECEIPT", Qty=good, Unit_Cost=self.worth(num(price), money, rate), Reference_Type="PO", Reference_ID=po,
                     Movement_Date=str(day), Created_By=inspector)
        others = sum(max(0.0, num(a) - num(b)) for a, b in self.ask(f"SELECT Qty_Ordered, Qty_Received FROM CASCADE_PO_Lines WHERE PO_ID = {po} AND POLine_ID <> {line}"))
        more = others + left - qty
        step.change("Purchase_Orders", "PO_ID", po, Status=(state, "PARTIAL" if more > SMALL else "RECEIVED"))
        post, lot, tests = lambda: self.post(step, day, "PROCUREMENT", "RC", f"Goods of {no}", worth, "STOCK", "TO_INVOICE"), "", []  # noqa: E731
        if good and self.must_pass(item, "INCOMING"):       # each delivery is a lot, so that one that fails does not hold the others
            books, lot, tests = self.in_a_lot(step, post, item, there, good, self.worth(num(price), money, rate), day, f"{no}-R{len(self.ask(f'SELECT Receipt_ID FROM CASCADE_Receiving WHERE PO_ID = {po}')) + 1}", "INCOMING", "CAME IN", "PO", po)
        else:
            books = post()
        said = [f"{no}: {qty:g} of {sku} came in, {good:g} on the shelf of {places[there][1]}" + (f", lot {lot}" if lot else ""), *self.waits_for(lot, tests)]
        if rejected:
            said.append(f"{rejected:g} rejected. They are not on the shelf, and no more will come for them unless you send them back for new ones")
        return [*said, "All of the order is here" if more <= SMALL else f"{more:g} pieces of the order are still to come", *books]

    # ---- the vendor's invoice, and paying it
    def accepted(self, po):
        """What the goods we accepted on an order, and did not send back, are worth at the order's prices."""
        worth = lambda q: sum(num(q) * num(p) for q, p in self.ask(q))  # noqa: E731
        return round(worth(f"SELECT r.Qty_Accepted, l.Unit_Price FROM CASCADE_Receiving r JOIN CASCADE_PO_Lines l ON l.POLine_ID = r.POLine_ID WHERE r.PO_ID = {po}")
                     - worth(f"SELECT r.Qty_Returned, l.Unit_Price FROM CASCADE_Vendor_Returns r JOIN CASCADE_PO_Lines l ON l.POLine_ID = r.POLine_ID WHERE r.PO_ID = {po} AND r.From_Shelf = 1 AND r.Status <> 'DRAFT'"), 2)

    def credits_for(self, po):
        """What the vendor gave us back of an order's invoices."""
        return round(sum(num(a) for a, in self.ask(f"SELECT Total_Amount FROM CASCADE_Vendor_Credits WHERE PO_ID = {po} AND Status <> 'DRAFT'")), 2)

    def unused(self, vendor):
        """A line about the vendor's credits that nobody used yet, or none."""
        left = [f"{no}, {self.show(round(num(t) - num(u), 2), whole(m))}" for no, t, u, m in self.ask(f"SELECT Credit_Number, Total_Amount, Amount_Used, Currency_ID FROM CASCADE_Vendor_Credits WHERE Vendor_ID = {vendor} AND Status = 'OPEN' ORDER BY Vendor_Credit_ID")]
        return ["They still owe us a credit: " + "; ".join(left)] if left else []

    def invoice(self, po, number, amount, day):
        found = self.ask(f"SELECT o.PO_Number, o.Vendor_ID, o.Order_Date, o.Status, v.Vendor_Name, v.Payment_Terms, o.Company_ID, o.Currency_ID, o.Exchange_Rate FROM CASCADE_Purchase_Orders o JOIN CASCADE_Vendors v ON v.Vendor_ID = o.Vendor_ID WHERE o.PO_ID = {po}")
        if not found or found[0][3] in ("DRAFT", "CANCELLED"):
            raise Refused(f"There is no open order {po}")
        no, vendor, placed, _state, name, terms, company, money, rate = found[0]
        firm, money = self.firm(whole(company)), self.coin(whole(money))["id"]
        number, self_day = number.strip(), self.dated(day)
        if not 1 <= len(number.encode()) <= 14:
            raise Refused("The vendor's invoice number must be 1 to 14 letters long")
        typed(number, "The vendor's invoice number")
        if not 0.005 <= amount < 1e9:
            raise Refused("An invoice asks for more than 0")
        self.amount_in(amount, money)
        if self_day < as_day(placed):
            raise Refused(f"It cannot be of {day}, before the order of {placed}")
        if any((n or "").upper() == number.upper() for n, in self.ask(f"SELECT Invoice_Number FROM CASCADE_AP_Invoices WHERE Vendor_ID = {whole(vendor)}")):
            raise Refused(f"{name}'s invoice {number} is here already")
        net = re.fullmatch(r"NET(\d{1,3})", terms or "")
        due = day + dt.timedelta(int(net[1]) if net else 30)
        before = sum(num(a) for a, in self.ask(f"SELECT Total_Amount FROM CASCADE_AP_Invoices WHERE PO_ID = {po}"))
        # the goods came in at the order's rate, and what we owe is at the rate of the invoice's day. Between the two is an exchange difference
        step, now = Step(), self.rate(money, firm, day)
        goods, owe = self.worth(amount, money, num(rate), firm), self.worth(amount, money, now, firm)
        step.company = firm["id"]
        step.add("AP_Invoices", Company_ID=firm["id"], Currency_ID=money, Exchange_Rate=now, Books_Goods=goods, Books_Total=owe, Books_Paid=0, Vendor_ID=whole(vendor), Invoice_Number=number, Invoice_Date=str(day), Due_Date=str(due), Total_Amount=amount, Amount_Paid=0, Status="OPEN", PO_ID=po)
        self.note(number, f"V{whole(vendor)}")
        books = self.post_all(step, day, "PROCUREMENT", "VI", f"Invoice {number}", [("TO_INVOICE", goods), ("PAYABLE", -owe), ("EXCHANGE", owe - goods)])
        usd = lambda v: self.show(v, money)  # noqa: E731
        worth, asks = self.accepted(po), round(before + amount - self.credits_for(po), 2)
        said = [f"{name}'s invoice {number} for {no}: {usd(amount)}, due {due}", *self.said_rate(money, firm, now)]
        if asks == worth:
            return [*said, "It asks for what we accepted", *self.unused(whole(vendor)), *books]
        return [*said, f"Look at it before you pay: for this order we are asked {usd(asks)} in all, and the goods we accepted and kept are worth {usd(worth)}", *self.unused(whole(vendor)), *books]

    def check_number(self, method, number, day):
        """How a vendor is paid, and the number of that check or transfer: the next one when nobody says."""
        method, used = method.strip().upper() or "CHECK", [n or "" for n, in self.ask("SELECT Check_Number FROM CASCADE_AP_Payments")]
        if method not in ("CHECK", "ACH"):
            raise Refused("It is paid by CHECK or ACH")
        if not (number := number.strip()):
            start = "" if method == "CHECK" else f"ACH-{day:%y}"
            last = max([int(u[len(start):]) for u in used if u.startswith(start) and u[len(start):].isdigit()], default=10000 if method == "CHECK" else 0)
            number = f"{last + 1}" if method == "CHECK" else f"{start}{last + 1:04d}"
        if len(number.encode()) > 10:
            raise Refused("The number of a check or a transfer can be 10 letters long")
        typed(number, "The number of a check or a transfer")
        if number in used:
            raise Refused(f"{number} is used already")
        return method, number

    def too_much(self, po, more):
        """Why an order's invoices may not be paid by more, or nothing: for goods that did not come, were rejected or went back."""
        worth = self.accepted(po)
        out = round(sum(num(a) for a, in self.ask(f"SELECT Amount_Paid FROM CASCADE_AP_Invoices WHERE PO_ID = {po}")) + more - self.credits_for(po), 2)
        if out <= worth:
            return ""
        money = self.ask(f"SELECT Currency_ID FROM CASCADE_Purchase_Orders WHERE PO_ID = {po}")[0][0]
        usd = lambda v: self.show(v, whole(money))  # noqa: E731
        return f"We would have paid {usd(out)} for goods worth {usd(worth)}: the rest did not come, was rejected or went back"

    def pay(self, invoice, amount=None, method="CHECK", number="", day=None, anyway=False):
        found = self.ask(f"SELECT i.Invoice_Number, i.Invoice_Date, i.Due_Date, i.Total_Amount, i.Amount_Paid, i.PO_ID, v.Vendor_Name, i.Status, i.Company_ID, i.Currency_ID, i.Exchange_Rate, i.Books_Total, i.Books_Paid, i.Vendor_ID FROM CASCADE_AP_Invoices i JOIN CASCADE_Vendors v ON v.Vendor_ID = i.Vendor_ID WHERE i.AP_Invoice_ID = {invoice}")
        if not found:
            raise Refused(f"There is no invoice {invoice}")
        no, dated, due, total, paid, po, name, was, company, money, rate, booked, cleared, vendor = found[0]
        firm, money = self.firm(whole(company)), self.coin(whole(money))["id"]
        usd = lambda v: self.show(v, money)  # noqa: E731
        left, day, po = round(num(total) - num(paid), 2), self.dated(day or as_day(due)), whole(po)
        amount = left if amount is None else amount
        if left <= 0:
            raise Refused(f"{name}'s invoice {no} is paid")
        if round(amount, 2) != amount or not 0 < amount <= left:
            raise Refused(f"{usd(left)} is left to pay on {no}, not {amount:,g}")
        if day < as_day(dated):
            raise Refused(f"It cannot be paid on {day}, before the invoice of {dated}")
        if po and not anyway and (why := self.too_much(po, amount)):
            raise Refused(why + ". Tick \"Pay it anyway\" if that is right")
        self.two_people(["INVOICE"], no, f"entered invoice {no}", "PAY", day, f"V{whole(vendor)}")
        self.allowed("PAY", day, [(f"V{whole(vendor)}", amount, money)], no)
        method, number = self.check_number(method, number, day)
        state = "PAID" if amount == left else "PARTIAL"
        step, now = Step(), self.rate(money, firm, day)
        cash, off = self.settle(amount, left, money, firm, now, num(rate), num(booked), num(cleared))
        step.company = firm["id"]
        step.add("AP_Payments", Books_Amount=cash, AP_Invoice_ID=invoice, Payment_Date=str(day), Amount=amount, Method=method, Check_Number=number, Entry_Ref="")
        step.change("AP_Invoices", "AP_Invoice_ID", invoice, Amount_Paid=(num(paid), round(num(paid) + amount, 2)), Books_Paid=(num(cleared), round(num(cleared) + off, 2)), Status=(was, state))
        books = self.post_all(step, day, "FINANCE", "VP", f"Paid {no}", [("PAYABLE", off), ("CASH", -cash), ("EXCHANGE", cash - off)])
        return [f"{name}'s invoice {no}: {usd(amount)} paid by {method} {number}", "It is paid in full" if state == "PAID" else f"{usd(round(left - amount, 2))} is left", *self.unused(whole(vendor)), *self.said_rate(money, firm, now), *books]
