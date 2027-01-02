#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of one payment over several invoices in Cascade V2, from customers and to vendors, and of money we keep for a customer
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: cascade_bank.py; gui/uidef/cascade_money_test.py
"""One payment over several invoices in Cascade V2. It works on the app's own copy. The rules:

  WHICH ONES  a customer's payment is for the invoices that somebody names. When nobody does: for the one invoice, or the only set of them, that comes to
              exactly this amount. Else for the oldest due ones first. The form says which of these it did, and can be tried first.
  TOO MUCH    is refused, or kept for the customer when that is ticked. Kept money is still theirs: it is used on a later invoice, or paid back.
  TOO LITTLE  leaves the last invoice open for the rest. When the rest is just what a credit of theirs is, it says so.
  A VENDOR    is paid for the invoices that are named, in full, or for all that are due until a day. One check or transfer, and one entry in the books.
              An invoice that asks for more than the goods we kept is left out of "all", and refused when it is named.
  ONE MONEY   a payment is of one company and in one currency. For money that is not the company's own, the bank's amount can be given. Without it, the
              rate of the day is used.

  THE BOOKS   each payment is one entry, in the same commit as its papers, through GLPOST (cascade_erp_gl.dts):
                from a customer     Cash / Accounts Receivable          what we keep for them too, as money they have with us
                to a vendor         Accounts Payable / Cash
                kept money used     nothing, unless the rates of the two days differ
                kept, paid back     Accounts Receivable / Cash
"""
from __future__ import annotations

import itertools

from cascade_books import Step, typed
from cascade_places import num, whole
from cascade_returns import SIDES, Returner
from cascade_sales import METHODS
from cascade_supply import as_day, literal
from company_kit.steps import Refused

MOST = 14                                   # of more open invoices than this, no set is looked for
WHO = {"customer": ("Customers", "Customer_ID", "Customer_Name"), "vendor": ("Vendors", "Vendor_ID", "Vendor_Name")}


class Payer(Returner):
    """The steps of payments over several invoices, beside the others'."""
    T = Returner.T

    def open_ones(self, side, who, firm=None):
        """Every open invoice of somebody, the oldest due first."""
        s = SIDES[side]
        found = self.ask(f"SELECT {s['invoice']}, Invoice_Number, Invoice_Date, Due_Date, Total_Amount, Amount_Paid, Status, {s['order']}, Company_ID, Currency_ID, Exchange_Rate, Books_Total, Books_Paid FROM CASCADE_{s['invoices']} "
                         f"WHERE {s['who']} = {who} AND Status NOT IN ('PAID', 'DRAFT') ORDER BY Due_Date, {s['invoice']}")
        out = [dict(id=whole(n), no=no, dated=as_day(d), due=as_day(due), left=round(num(t) - num(p), 2), paid=num(p), state=state, order=whole(o), firm=whole(f) or 1, money=self.coin(whole(m))["id"], rate=num(r), booked=num(b), cleared=num(c))
               for n, no, d, due, t, p, state, o, f, m, r, b, c in found]
        return [i for i in out if i["left"] > 0 and firm in (None, i["firm"])]

    def named_ones(self, side, who, name, firm, money, numbers):
        """(the invoices a payment can be for, those that are named), all of one company and one currency."""
        bills = self.open_ones(side, who, firm)
        if len(set(numbers)) < len(numbers):
            raise Refused("The same invoice is there twice")
        some = [next((i for i in bills if i["id"] == n), None) for n in numbers]
        if None in some:
            raise Refused(f"An invoice you chose is not an open one of {name}" + (f" from {self.firm(firm)['name']}" if firm else ""))
        kinds = sorted({(i["firm"], i["money"]) for i in some or bills})
        if len(kinds) > 1 and not some:     # their own money first
            own = self.coin(whole(self.ask(f"SELECT Currency_ID FROM CASCADE_{WHO[side][0]} WHERE {WHO[side][1]} = {who}")[0][0]))["id"]
            kinds = [k for k in kinds if k[1] == (money or own)] or kinds
        if len(kinds) > 1:
            raise Refused("One payment is of one company and in one currency. " + ("Choose others" if some else "Say which company, or choose the invoices"))
        return [i for i in bills if (i["firm"], i["money"]) == kinds[0]] if kinds else [], some

    @staticmethod
    def just_these(bills, amount):
        """The sets of invoices that come to exactly an amount, two of them at most."""
        cents, out = round(amount * 100), []
        for n in range(1, len(bills) + 1) if len(bills) <= MOST else (1, len(bills)):
            for some in itertools.combinations(bills, n):
                if sum(round(i["left"] * 100) for i in some) == cents:
                    out.append(list(some))
                    if len(out) == 2:
                        return out
        return out

    def called(self, side, who):
        table, key, name = WHO[side]
        found = self.ask(f"SELECT {name} FROM CASCADE_{table} WHERE {key} = {who}")
        if not found:
            raise Refused(f"There is no such {side}")
        return found[0][0]

    def paid_off(self, side, step, bills, money, firm, now, day, cash, row):
        """Writes what a payment takes off each of [(invoice, amount)]. cash: what it is in the books. Returns (what it takes off in the books, lines to read, {order: amount})."""
        s, off, said, orders, got = SIDES[side], 0.0, [], {}, 0.0
        for k, (i, amount) in enumerate(bills, 1):
            worth, less = self.settle(amount, i["left"], money, firm, now, i["rate"], i["booked"], i["cleared"])
            worth = round(cash - got, 2) if k == len(bills) else worth
            got, off = round(got + worth, 2), round(off + less, 2)
            done = amount == i["left"]
            step.add("AR_Payments" if side == "customer" else "AP_Payments", **{s["invoice"]: i["id"]}, Payment_Date=str(day), Amount=amount, Books_Amount=worth, **row)
            step.change(s["invoices"], s["invoice"], i["id"], Amount_Paid=(i["paid"], round(i["paid"] + amount, 2)), Books_Paid=(i["cleared"], round(i["cleared"] + less, 2)), Status=(i["state"], "PAID" if done else "PARTIAL"))
            said.append(f"  {i['no']}: {self.show(amount, money)}" + (", paid in full" if done else f", and {self.show(round(i['left'] - amount, 2), money)} is left"))
            if i["order"]:
                orders[i["order"]] = round(orders.get(i["order"], 0.0) + amount, 2)
        return off, said, orders

    def in_cash(self, cash, amount, money, firm, now):
        """What a payment is in the books: what the bank says, or at the rate of the day."""
        if cash is None:
            return self.worth(amount, money, now, firm)
        if money == firm["money"]:
            if cash != amount:
                raise Refused(f"The bank has {self.show(cash, money)}, and not {self.show(amount, money)}")
        else:
            self.amount_in(cash, firm["money"])
            if not 0.5 < cash / max(self.worth(amount, money, now, firm), .01) < 2:
                raise Refused(f"{self.show(amount, money)} cannot be {self.show(cash, firm['money'])} at the rate of the day")
        return cash

    # ---- from a customer
    def paid_many(self, customer, numbers=(), amount=None, method="", reference="", day=None, keep=False, firm=None, cash=None):
        name = self.called("customer", customer)
        bills, some = self.named_ones("customer", customer, name, firm, None, numbers)
        firm = self.firm((some or bills or [dict(firm=firm)])[0]["firm"])
        money = (some or bills)[0]["money"] if bills else self.coin(whole(self.ask(f"SELECT Currency_ID FROM CASCADE_Customers WHERE Customer_ID = {customer}")[0][0]))["id"]
        usd = lambda v: self.show(v, money)  # noqa: E731
        day = self.dated(day)
        if early := next((i for i in some if i["dated"] > day), None):
            raise Refused(f"It cannot be paid on {day}, before the invoice {early['no']} of {early['dated']}")
        bills = [i for i in bills if i["dated"] <= day]
        if amount is None:
            if not some:
                raise Refused("Say how much came, or which invoices it is for")
            amount = round(sum(i["left"] for i in some), 2)
        if not amount > 0:
            raise Refused("A payment is more than 0")
        self.amount_in(amount, money)
        why = ""
        if not some:
            found = self.just_these(bills, amount)
            some = found[0] if len(found) == 1 else bills
            why = f"{'This is' if len(some) == 1 else 'These are'} the only open invoice{'' if len(some) == 1 else 's'} that come{'s' if len(some) == 1 else ''} to {usd(amount)}" if len(found) == 1 else "Nobody said which invoices, so the oldest due ones come first"
        rest, pairs = amount, []
        for i in some:
            if rest > 0:
                pairs.append((i, min(rest, i["left"])))
                rest = round(rest - pairs[-1][1], 2)
        unpaid = [i for i in some if i["id"] not in [p["id"] for p, _a in pairs]] if numbers else []
        if rest and not keep:
            raise Refused(f"{usd(rest)} more came than {'these invoices ask for' if some else 'they owe us'}. Tick \"Keep the rest for them\", or look again")
        if (method := method.strip().upper() or "ACH") not in METHODS:
            raise Refused("It is paid by " + ", ".join(METHODS[:-1]) + " or " + METHODS[-1])
        number = self.number("Receipts", "Receipt_Number", "PM", day)
        reference = typed(reference.strip(), "The reference") or number
        if len(reference) > 13:
            raise Refused("The reference can be 13 letters long")
        if self.ask(f"SELECT Payment_ID FROM CASCADE_AR_Payments WHERE Reference = {literal(reference)}") or self.ask(f"SELECT Receipt_ID FROM CASCADE_Receipts WHERE Reference = {literal(reference)} AND Status <> 'DRAFT'"):
            raise Refused(f"{reference} is here already")
        now = self.rate(money, firm, day)
        booked = self.in_cash(cash, amount, money, firm, now)
        kept = self.worth(rest, money, now, firm) if pairs else booked
        said = [f"{name} paid {usd(amount)} by {method}, {reference}", *([why] if why and pairs else [])]
        short = round(sum(i["left"] for i in some) - amount, 2)
        credit = [no for no, t, u in self.ask(f"SELECT Credit_Number, Total_Amount, Amount_Used FROM CASCADE_Customer_Credits WHERE Customer_ID = {customer} AND Status = 'OPEN' AND Currency_ID = {money}") if numbers and short > 0 and round(num(t) - num(u), 2) == short]

        def write(n):
            step = Step()
            step.company = firm["id"]
            off, lines, orders = self.paid_off("customer", step, pairs, money, firm, now, day, round(booked - kept, 2), dict(Method=method, Reference=reference, Receipt_ID=n or 1, Entry_Ref=""))
            lines += [f"  {i['no']}: nothing, and {usd(i['left'])} is left" for i in unpaid]
            if n:
                step.change("Receipts", "Receipt_ID", n, Status=("DRAFT", "OPEN" if rest else "USED"))
            if rest:
                lines.append(f"{usd(rest)} is kept for them. Use it on a later invoice, or pay it back")
            if credit:
                lines.append(f"What is left is just their credit {credit[0]}. Use it, and all of this is paid")
            closed = self.close_orders(step, orders)
            return [*lines, *self.said_rate(money, firm, now), *closed, *self.post_all(step, day, "FINANCE", "CP", f"Received {reference}", [("CASH", booked), ("RECEIVABLE", -round(off + kept, 2)), ("EXCHANGE", round(off + kept - booked, 2))])]
        return said + self.under("Receipts", "Receipt_ID", dict(Receipt_Number=number, Customer_ID=customer, Receipt_Date=str(day), Amount=amount, Amount_Used=round(amount - rest, 2), Method=method, Reference=reference, Company_ID=firm["id"], Currency_ID=money,
                                                                 Exchange_Rate=now, Books_Amount=booked, Books_Used=round(booked - kept, 2), Paid_Back=0), "Receipt_Number", write)

    def use_kept(self, receipt, invoice=None, amount=None, method="", reference="", day=None):
        """Money that we kept for a customer: on one of their invoices, or back to them."""
        found = self.ask(f"SELECT Receipt_Number, Customer_ID, Receipt_Date, Amount, Amount_Used, Company_ID, Currency_ID, Exchange_Rate, Books_Amount, Books_Used, Reference FROM CASCADE_Receipts WHERE Receipt_ID = {receipt} AND Status = 'OPEN'")
        if not found:
            raise Refused("Nothing is left of that payment")
        no, customer, came, total, used, company, money, rate, booked, cleared, theirs = found[0]
        firm, money, total, used, rate, booked, cleared, name = self.firm(whole(company)), self.coin(whole(money))["id"], num(total), num(used), num(rate), num(booked), num(cleared), self.called("customer", whole(customer))
        left, day = round(total - used, 2), self.dated(day)
        usd = lambda v: self.show(v, money)  # noqa: E731
        if day < as_day(came):
            raise Refused(f"It cannot be used on {day}, before it came on {came}")
        if amount is not None and not (round(amount, 2) == amount and 0 < amount <= left):
            raise Refused(f"{usd(left)} is left of {no}, not {amount:,g}")
        step, lines, closed = Step(), [], []
        step.company = firm["id"]
        gone = lambda took: self.settle(took, left, money, firm, rate, rate, booked, cleared)[1]  # noqa: E731
        if invoice is not None:
            if method or reference:
                raise Refused("How and the reference are for money that is paid back. Leave them empty")
            _all, (bill,) = self.named_ones("customer", whole(customer), name, firm["id"], money, [invoice])
            if bill["money"] != money:
                raise Refused(f"Invoice {bill['no']} is in another currency than {no}")
            if bill["dated"] > day:
                raise Refused(f"It cannot be used on {day}, before the invoice of {bill['dated']}")
            took = min(left, bill["left"]) if amount is None else amount
            if took > bill["left"]:
                raise Refused(f"{usd(bill['left'])} is left to pay on {bill['no']}, not {took:,g}")
            had = gone(took)
            off, lines, orders = self.paid_off("customer", step, [(bill, took)], money, firm, rate, day, had, dict(Method="ON ACCOUNT", Reference=theirs, Receipt_ID=receipt, Entry_Ref=""))
            closed, amounts, back = self.close_orders(step, orders), [("RECEIVABLE", round(had - off, 2)), ("EXCHANGE", round(off - had, 2))], {}
            said = [f"{usd(took)} that we kept for {name} since {came}:"]
        else:
            if amount not in (None, left):
                raise Refused(f"All of it is paid back at once, {usd(left)}. Use some on an invoice first")
            self.allowed("PAY", day, [(f"C{whole(customer)}", left, money)], no)
            if (method := method.strip().upper() or "ACH") not in METHODS:
                raise Refused("It is paid back by " + ", ".join(METHODS[:-1]) + " or " + METHODS[-1])
            reference = typed(reference.strip(), "The reference") or self.number("Receipts", "Back_Reference", "RB", day)
            if len(reference) > 13:
                raise Refused("The reference can be 13 letters long")
            took, now = left, self.rate(money, firm, day)
            had, cash = gone(took), self.worth(took, money, now, firm)
            back = dict(Paid_Back=(0, took), Back_Date=("", str(day)), Back_Reference=("", reference))
            amounts = [("RECEIVABLE", had), ("CASH", -cash), ("EXCHANGE", round(cash - had, 2))]
            said = [f"We paid {usd(took)} of {no} back to {name} by {method}, {reference}", *self.said_rate(money, firm, now)]
        step.change("Receipts", "Receipt_ID", receipt, Amount_Used=(used, round(used + took, 2)), Books_Used=(cleared, round(cleared + had, 2)), Status=("OPEN", "USED" if took == left else "OPEN"), **back)
        rest = round(left - took, 2)
        return [*said, *lines, f"{usd(rest)} is still kept for them" if rest else "Nothing of it is left", *closed, *self.post_all(step, day, "FINANCE", "CU", f"Kept money {no}", amounts)]

    # ---- to a vendor
    def pay_many(self, vendor, numbers=(), until=None, method="CHECK", number="", day=None, anyway=False, firm=None, cash=None):
        name = self.called("vendor", vendor)
        if bool(numbers) == bool(until):
            raise Refused("Choose the invoices, or say until which day all that is due is paid, and not both")
        bills, some = self.named_ones("vendor", vendor, name, firm, None, numbers)
        day, by_order, pairs, left_out = self.dated(day or until), {}, [], []
        for i in some or [i for i in bills if i["due"] <= until]:
            if i["dated"] > day:
                raise Refused(f"It cannot be paid on {day}, before the invoice {i['no']} of {i['dated']}")
            more = round(by_order.get(i["order"], 0.0) + i["left"], 2)
            why = "" if anyway or not i["order"] else self.too_much(i["order"], more)
            if why and some:
                raise Refused(f"{i['no']}: {why}. Tick \"Pay it anyway\" if that is right")
            if why:
                left_out.append(f"  {i['no']} is left out. {why}")
                continue
            by_order[i["order"]] = more
            pairs.append((i, i["left"]))
        if not pairs:
            raise Refused(" ".join([f"Nothing of {name} is due until {until}" if not left_out else "Nothing is paid.", *(x.strip() for x in left_out)]))
        firm, money, total = self.firm(pairs[0][0]["firm"]), pairs[0][0]["money"], round(sum(a for _i, a in pairs), 2)
        for i, _a in pairs if not self.also else ():
            self.two_people(["INVOICE"], i["no"], f"entered invoice {i['no']}", "PAY", day, f"V{vendor}")
        self.allowed("PAY", day, [(f"V{vendor}", total, money)], ", ".join(i["no"] for i, _a in pairs))
        method, number = self.check_number(method, number, day)
        now = self.rate(money, firm, day)
        booked = self.in_cash(cash, total, money, firm, now)
        step = Step()
        step.company = firm["id"]
        off, lines, _orders = self.paid_off("vendor", step, pairs, money, firm, now, day, booked, dict(Method=method, Check_Number=number, Entry_Ref=""))
        return [f"{name}: {self.show(total, money)} paid by {method} {number}, for {len(pairs)} invoice{'s' if len(pairs) > 1 else ''}", *lines, *left_out, *self.unused(vendor), *self.said_rate(money, firm, now),
                *self.post_all(step, day, "FINANCE", "VP", f"Paid by {method} {number}", [("PAYABLE", off), ("CASH", -booked), ("EXCHANGE", round(booked - off, 2))])]
