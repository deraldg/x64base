#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's quotes: what we offer a customer, until when, and what becomes of it
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_quotes_test.py
"""Cascade V2's quotes. It works on the app's own copy. A quote posts nothing, and keeps nothing on the shelf for the customer. The rules:

  QUOTE       up to three items, at the best price the price lists have for that customer, quantity and day, or at a price somebody agreed. In the customer's
              currency. Not below what an item costs us, unless the box for that is ticked. It is good for 30 days, when nobody says until when.
  IT SAYS     to whoever writes it, and not to the customer: what is left after the standard cost, from how many on our lists have a lower price, and whether the
              customer's credit limit is enough for it.
  READY       what is on the shelves and no open order waits for goes from stock. For more, the item's own lead time is said. Nobody reserves it.
  ANOTHER     quote can take the place of an open one. Without goods it has the same ones at the same prices. The old one stays, and says it was replaced.
  YES         makes the order, in one commit with the quote, at the quote's prices, also when our lists changed since. All of it, or fewer of a line. Not after
              its last day, unless the box for that is ticked. The order is checked as any other (SELL in cascade_sales.py).
  NO          keeps why, so that somebody can count it.
"""
from __future__ import annotations

import datetime as dt

from cascade_bank import Banker
from cascade_books import typed
from cascade_money import rounded
from cascade_papers import Papers
from cascade_places import SMALL, num, whole
from cascade_sales import NOT_OPEN
from cascade_supply import HOLD, as_day, days
from company_kit.steps import Refused

GOOD_FOR = 30                               # days, when nobody says until when


class Quoter(Papers, Banker):
    """The quotes' steps, and the papers that are printed, beside all the others'."""
    T = [*Banker.T, *(f"CASCADE_{t}" for t in ("Quotes", "Quote_Lines", "Quote_Reasons"))]

    def quote_of(self, n):
        found = self.ask("SELECT q.Quote_Number, q.Customer_ID, q.Quote_Date, q.Valid_Until, q.Status, q.Company_ID, q.Currency_ID, q.Employee_ID, q.Note, c.Customer_Name FROM CASCADE_Quotes q "
                         f"JOIN CASCADE_Customers c ON c.Customer_ID = q.Customer_ID WHERE q.Quote_ID = {n}")
        if not found or found[0][4] == "DRAFT":
            raise Refused(f"There is no quote {n}")
        no, customer, day, until, state, firm, money, rep, note, name = found[0]
        return dict(id=n, no=no, customer=whole(customer), day=as_day(day), until=as_day(until), state=state, firm=whole(firm), money=whole(money), rep=whole(rep) or None, note=note or "", name=name)

    def open_quote(self, n):
        q = self.quote_of(n)
        if q["state"] != "OPEN":
            raise Refused(f"Quote {q['no']} is not open any more: " + {"ORDERED": "the customer said yes", "DECLINED": "the customer said no", "REPLACED": "a newer one took its place"}.get(q["state"], q["state"]))
        return q

    def quote_lines(self, n):
        return [dict(id=whole(i), item=whole(item), sku=sku, qty=num(qty), price=num(price), ready=whole(ready) or 0) for i, item, sku, qty, price, ready in self.ask(
            "SELECT l.Quote_Line_ID, l.Item_ID, i.SKU, l.Qty_Quoted, l.Unit_Price, l.Ready_Days FROM CASCADE_Quote_Lines l JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID "
            f"WHERE l.Quote_ID = {n} ORDER BY l.Line_Number")]

    def free_of(self, item, firm, day):
        """How many of an item a company could send, that none of its open orders waits for."""
        codes, whose, held = {whole(w): c for w, c in self.ask("SELECT Warehouse_ID, Warehouse_Code FROM CASCADE_Warehouses")}, self.firms_of(), self.held(day)
        here = sum(max(0.0, num(q) - held.get((item, whole(w)), 0.0)) for w, q in self.ask(f"SELECT Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item}") if whose[whole(w)] == firm["id"] and codes[whole(w)] != HOLD)
        waits = sum(max(0.0, num(q) - num(s)) for q, s, state, of in self.ask(
            f"SELECT l.Qty_Ordered, l.Qty_Shipped, o.Status, o.Company_ID FROM CASCADE_SO_Lines l JOIN CASCADE_Sales_Orders o ON o.SO_ID = l.SO_ID WHERE l.Item_ID = {item}") if state not in NOT_OPEN and (whole(of) or 1) == firm["id"])
        return max(0.0, here - waits)

    def cheaper_from(self, item, customer, qty, price, day):
        """(from how many on, at which price) our lists have less for, or None. In our own money."""
        more = sorted((num(least), num(p)) for p, who, least, start, end in self.ask(f"SELECT Price, Customer_ID, Min_Qty, Effective_Date, Expiry_Date FROM CASCADE_Price_Lists WHERE Item_ID = {item}")
                      if whole(who) in (None, 0, customer) and num(least) > qty and num(p) < price and (start or "") <= str(day) and (not end or end >= str(day)))
        return more[0] if more else None

    # ---- the steps
    def quote(self, customer, goods, prices, day, until=None, rep=None, company=None, old=None, note="", anyway=False):
        """goods: [(item, how many)]. prices: {item: the price somebody agreed}, in the quote's money."""
        before = self.open_quote(old) if old is not None else None
        if before:
            if customer not in (None, before["customer"]):
                raise Refused(f"Quote {before['no']} is {before['name']}'s, so another customer's cannot take its place")
            if day < before["day"]:
                raise Refused(f"It cannot be of {day}, before {before['no']} of {before['day']}")
            customer, rep, note = before["customer"], rep or before["rep"], note or before["note"]
            if company not in (None, before["firm"]):
                raise Refused(f"Quote {before['no']} is of {self.firm(before['firm'])['name']}")
            company = before["firm"]
            if not goods and not prices:
                same = self.quote_lines(old)
                goods, prices = [(x["item"], x["qty"]) for x in same], {x["item"]: x["price"] for x in same}
        if customer is None:
            raise Refused("Say which customer")
        found = self.ask(f"SELECT Customer_Name, Status, Credit_Limit, Currency_ID FROM CASCADE_Customers WHERE Customer_ID = {customer}")
        if not found or found[0][1] != "ACTIVE":
            raise Refused("Choose a customer we sell to now")
        if not goods:
            raise Refused("Say what is asked for")
        name, _state, limit, money = found[0]
        firm, coin, ours = self.firm(company), self.coin(before["money"] if before else whole(money)), self.firm()["money"]
        if rep is not None:
            self.person(rep, "The sales person")
        if len(note := typed(note.strip(), "The note")) > 60:
            raise Refused("The note can be 60 letters long")
        self.dated(day)
        until = until or day + dt.timedelta(GOOD_FOR)
        if until < day:
            raise Refused(f"It cannot be good until {until}, before it is written on {day}")
        rate, listing = self.rate(coin["id"], firm, day), self.listed(coin["id"], day) / coin["per"]
        show, usd = lambda v: self.show(v, coin["id"]), lambda v: self.show(v, ours)
        lines, said, left, asks, loss = [], [], 0.0, 0.0, False
        for k, (i, qty) in enumerate(goods, 1):
            item = self.ask(f"SELECT SKU, List_Price, Standard_Cost, Item_Type, Lead_Days FROM CASCADE_Items WHERE Item_ID = {i} AND Active = 1")
            if not item:
                raise Refused(f"There is no item {i}")
            sku, listed, cost, kind, lead = item[0]
            if not 0 < qty < 1e9:
                raise Refused(f"How many of {sku}? It must be more than 0")
            ours_now = self.price(i, customer, qty, day, listed)
            ask = ours_now if coin["id"] == ours else rounded(ours_now / listing, coin["decimals"])
            price = prices.get(i, ask)
            if price <= 0:
                raise Refused(f"{sku} has no price. Write the one you agreed" if i not in prices else f"The price of {sku} must be more than 0")
            self.amount_in(price, coin["id"])
            worth = price * listing
            if worth < num(cost) - .004 and not anyway:
                raise Refused(f"{sku} costs us {usd(num(cost))}, and {show(price)}{'' if coin['id'] == ours else ', which is ' + usd(rounded(worth)) + ','} is less. Tick \"Even below our cost\" if that is right")
            loss = loss or worth < num(cost) - .004
            free = 0.0 if kind == "SERVICE" else self.free_of(i, firm, day)
            ready = 0 if kind == "SERVICE" or free >= qty - SMALL else max(1, whole(lead) or 0)
            total = rounded(qty * price, coin["decimals"])
            left, asks = left + qty * (worth - num(cost)), asks + qty * worth
            lines.append(dict(Line_Number=k, Item_ID=i, Qty_Quoted=qty, Qty_Taken=0, List_Price=ask, Unit_Price=price, Line_Total=total, Ready_Days=ready))
            said.append(f"  {qty:g} of {sku} at {show(price)}" + (f", and our lists say {show(ask)}" if ask and ask != price else "") + ("" if kind == "SERVICE" else ", from stock" if not ready else f", {days(ready)} after the order: {free:g} are free now"))
            if more := self.cheaper_from(i, customer, qty, worth, day):
                said.append(f"  From {more[0]:g} on, our lists say {show(more[1] if coin['id'] == ours else rounded(more[1] / listing, coin['decimals']))}. They may want to know")
        goods_total = round(sum(x["Line_Total"] for x in lines), 2)
        area, taxes = self.taxes_of(customer, firm, day)
        tax, _in_books, taxed = self.tax_rows(taxes, goods_total, coin["id"], rate, firm, day)
        total = round(goods_total + tax, 2)
        owes, more = self.owes(customer, day), total if coin["id"] == ours else rounded(total * listing)
        no = self.number("Quotes", "Quote_Number", "QT", day)
        if loss:
            self.allowed("OVER", day, [(f"C{customer}", total, coin["id"])], no)

        def rest(n):
            self.to_print = ("quote", n)
            return [*self.rows("Quote_Lines", [dict(Quote_ID=n, **x) for x in lines]),
                    *([(f"UPDATE CASCADE_Quotes SET Status = 'REPLACED', Closed_Date = '{day}' WHERE Quote_ID = {old} AND Status = 'OPEN'", 1)] if before else [])]
        self.write(("Quotes", "Quote_ID", dict(Quote_Number=no, Customer_ID=customer, Quote_Date=str(day), Valid_Until=str(until), Status="OPEN", Subtotal=goods_total, Tax_Amount=tax, Total_Amount=total, Company_ID=firm["id"], Currency_ID=coin["id"],
                                               Exchange_Rate=rate, Employee_ID=rep or 0, Old_Quote=before["no"] if before else "", Note=note, Closed_Date="", Quote_Reason_ID=0), "Quote_Number", rest))
        out = [f"Quote {no} for {name}: {show(total)}, good until {until}", *said, *(self.tax_said(area, taxed, coin["id"]) if tax else [])]
        if before:
            out.append(f"It takes the place of {before['no']}")
        out += ["", "For us, and not on the paper:", f"  {usd(rounded(left))} is left after what the goods cost, {100 * left / asks:.0f} % of the price"]
        if owes + more > num(limit) + .004:
            out.append(f"  If they say yes, they owe us {usd(owes + more)}, and their credit limit is {usd(num(limit))}")
        return out

    def said_yes(self, quote, takes, day, wanted=None, theirs="", anyway=False):
        """takes: how many of its first, second and third line, None for all of a line."""
        q, lines = self.open_quote(quote), self.quote_lines(quote)
        if day < q["day"]:
            raise Refused(f"They cannot say yes on {day}, before the quote of {q['day']}")
        if day > q["until"] and not anyway:
            raise Refused(f"Quote {q['no']} was good until {q['until']}. Write a new one in its place, or tick \"Take it anyway\" to keep its prices")
        some, also, told, wait = [], [], [], 0
        for k, x in enumerate(lines):
            qty = x["qty"] if k >= len(takes) or takes[k] is None else takes[k]
            if not 0 <= qty <= x["qty"] + SMALL:
                raise Refused(f"{x['qty']:g} of {x['sku']} are on {q['no']}, not {qty:g}. Write a new quote for more")
            if qty <= SMALL:
                told.append(f"They do not want the {x['qty']:g} of {x['sku']}")
                continue
            if qty < x["qty"]:
                told.append(f"{qty:g} of {x['sku']}, and not {x['qty']:g}, at the same price")
            some.append((x["item"], qty))
            also.append((f"UPDATE CASCADE_Quote_Lines SET Qty_Taken = {qty!r} WHERE Quote_Line_ID = {x['id']}", 1))
            wait = max(wait, x["ready"])
        if any(t is not None for t in takes[len(lines):]):
            raise Refused(f"{q['no']} has only {len(lines)} line{'s' if len(lines) > 1 else ''}")
        if not some:
            raise Refused("That is none of it. Say that the customer said no instead")
        also.append((f"UPDATE CASCADE_Quotes SET Status = 'ORDERED', Closed_Date = '{day}' WHERE Quote_ID = {quote} AND Status = 'OPEN'", 1))
        said = self.sell(q["customer"], some, day, wanted or day + dt.timedelta(wait), q["rep"], anyway, q["firm"], theirs, dict(id=quote, no=q["no"], money=q["money"], prices={x["item"]: x["price"] for x in lines}, also=also))
        return [f"{q['name']} said yes to {q['no']}", *told, *said]

    def said_no(self, quote, why, day):
        q = self.open_quote(quote)
        found = self.ask(f"SELECT Reason_Name FROM CASCADE_Quote_Reasons WHERE Quote_Reason_ID = {why} AND Active = 1")
        if not found:
            raise Refused("Say why, from the list")
        if day < q["day"]:
            raise Refused(f"They cannot say no on {day}, before the quote of {q['day']}")
        self.dated(day)
        self.data.write([(f"UPDATE CASCADE_Quotes SET Status = 'DECLINED', Closed_Date = '{day}', Quote_Reason_ID = {why} WHERE Quote_ID = {quote} AND Status = 'OPEN'", 1)])
        return [f"{q['name']} said no to {q['no']}: {found[0][0]}"]
