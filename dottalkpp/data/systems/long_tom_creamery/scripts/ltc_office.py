"""The creamery's daily work, step by step: what the app's input screens do.

The kit's office.py has the steps any company has: order parts, take them in, book and pay the bill, work through a run. A creamery also has to
    milk_in         take in a farm's milk, in a batch of its own
    start_vat       open the vat sheet of a yogurt or a cheese, when there is milk and all else for a whole vat
    lab             write down what the lab found. A batch that failed is thrown out the same day
    throw_out       throw out what is past its last good day
    take_order      a store's order: its standing order, or what it asks for. The credit check is done here
    load            put an order on the truck: whole cases of what is there, the oldest batch first
    invoice         ask for what was sent, not for what was ordered
    collect         the store pays
    credit          the store's tubs expired on its shelf: money off an invoice it has not paid yet
    recall          from one tub back to the milk, and on to every store that has something made from that milk. Changes nothing
Each is one transaction, written whole or not at all, and says what it did. Postings are the ones generate_ltc.py makes for the year.
The app calls this through app/work/work.py; ltc_office_test.py runs the year's checks after each step.

Fictional company. Not affiliated with or endorsed by SAP SE, or by any real creamery.
"""
from __future__ import annotations

import datetime as dt
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ltc_schema import T  # noqa: E402  (also puts the kit on the path)
from company_kit import office  # noqa: E402
from company_kit.office import OWED_TO_US, THROWN_OUT, Entry  # noqa: E402
from company_kit.steps import Refused, as_day, literal  # noqa: E402
from company_kit.workdays import Calendar  # noqa: E402
import ltc_company as co  # noqa: E402
import ltc_people  # noqa: E402
from generate_s4style import d, money  # noqa: E402

SALES, CREDITS_GIVEN, COST_OF_SALES = "400000", "410000", "500000"
FIRST_DAY = dt.date(2026, 1, 1)         # the generated year is before it. An order it did not send was dropped
DAYS = ("Monday", "Tuesday", "Wednesday", "Thursday", "Friday")


def key10(number):
    """An order's, invoice's or batch's number as the tables keep it."""
    return f"{int(number or 0):010d}"


class Dairy(office.Office):
    co, T, cal, made_by, may_not_check = co, T, Calendar(dt.date(2024, 12, 1), dt.date(2035, 12, 31)), "LTCAPP", ltc_people.MAY_NOT_CHECK
    traveler, place = "vat sheet", "creamery"

    def name(self, part):
        return self.ask(f"SELECT NAME FROM PARTS WHERE PART = '{part}'")[0][0]

    # ---- milk, and what is made from it
    def milk_in(self, day, farm, pounds=None):
        """A farm's milk comes in. pounds: what the scale said; without it, what was asked for, or else that farm's usual pickup."""
        found = self.ask(f"SELECT s.NAME, o.PRICE, o.PRICE_PER FROM SUPPLIERS AS s JOIN OFFERS AS o ON o.SUPPLIER = s.SUPPLIER WHERE s.SUPPLIER = '{farm}' AND o.PART = '{co.MILK}'")
        if not found:
            raise Refused(f"{farm} is not a farm that sells us milk")
        name, price, per = found[0][0], float(found[0][1]), int(found[0][2])
        if pounds is not None and pounds <= 0:
            raise Refused("A pickup is more than zero pounds")
        came = {r[0] for r in self.ask(f"SELECT DISTINCT PURCHASE FROM MOVES WHERE PART = '{co.MILK}' AND KIND = 'BOUGHT'")}
        asked = sorted((as_day(due), number, ordered, float(qty)) for number, ordered, due, qty in self.ask(
            f"SELECT h.PURCHASE, h.ORDERED, h.DUE, l.QTY FROM PURCHASES AS h JOIN PURCH_LINES AS l ON l.PURCHASE = h.PURCHASE WHERE h.SUPPLIER = '{farm}' AND l.PART = '{co.MILK}'")
            if number not in came)
        if asked:       # the pickup was arranged already: it comes on its day, or later
            due, number, ordered, qty = asked[0]
            e, qty = Entry(self, max(day, due)), pounds or qty
            if not ordered:
                e.change("PURCHASES", {"ORDERED": literal(d(self.cal.add(e.day, -1)))}, f"PURCHASE = '{number}'")
            if qty != asked[0][3]:
                e.change("PURCH_LINES", {"QTY": literal(float(qty))}, f"PURCHASE = '{number}' AND LINE = 1")
        else:
            qty = pounds
            if not qty:
                key = next(k for k, s in co.SUPPLIERS.items() if s[0] == name)
                usual = {weekday: about for weekday, who, _part, about in co.PICKUPS if who == key}
                had = {as_day(r[0]) for r in self.ask(f"SELECT m.DAY FROM MOVES AS m JOIN PURCHASES AS h ON h.PURCHASE = m.PURCHASE WHERE h.SUPPLIER = '{farm}'")}
                while day.weekday() not in usual or day in had:
                    day = self.cal.add(day, 1)
                qty = usual[day.weekday()]
            e = Entry(self, day)
            number = e.number("PURCHASES", "PURCHASE", 4500000001)
            e.add("PURCHASES", PURCHASE=number, SUPPLIER=farm, PLANT=co.PLANT, ASKED=d(self.cal.add(day, -2)), ORDERED=d(self.cal.add(day, -1)), DUE=d(day))
            e.add("PURCH_LINES", PURCHASE=number, LINE=1, PART=co.MILK, QTY=float(qty), PRICE=price, PRICE_PER=per)
        e.said.append(f"Milk from {name}, purchase {number}:")
        self.arrive(e, number, co.PLANT, [(1, co.MILK, float(qty), price, per)])
        return e.write()

    def spoken_for(self):
        """What the open vat sheets still have to take."""
        out = defaultdict(float)
        for (run,) in self.ask("SELECT DISTINCT RUN FROM RUN_STEPS WHERE REPORT IS NULL"):
            for part, qty, _step in self.still_needed(run):
                out[part] += qty
        return out

    def start_vat(self, day, product):
        """A vat of one product. A vat is made full, so there must be enough of everything for the whole of it."""
        if product not in co.VATS:
            raise Refused(f"{product} is not something we make")
        qty, promised, short = co.VATS[product], self.spoken_for(), []
        for part, one, offcut in co.MADE[product][4]:
            need = round(one * (1 + offcut / 100) * qty, 3)
            there = round((self.free(part, day) if part in co.KEEPS else self.part(part, co.PLANT)["shelf"]) - promised[part], 3)
            if there < need - 0.0005:
                short.append(f"{self.name(part)}: {need:,g} needed, {max(there, 0):,g} free")
        if short:
            raise Refused("There is not enough for a whole vat. " + "; ".join(short))
        e = Entry(self, day)
        run = self.start_run(e, day, product, co.PLANT, float(qty))
        e.said.insert(0, f"{qty:,} x {self.name(product)}")
        e.run = run
        return e.write()

    def what_came_out(self, e, day, run, out):
        said = []
        for part, qty in out:
            batch = f", batch {int(e.new_batch[part])}, good until {day + dt.timedelta(days=co.KEEPS[part])}" if part in e.new_batch else ""
            said.append(f"{qty:,g} x {self.name(part)}{batch}")
        return "; ".join(said) + (". The lab has a sample, so nothing of it may leave yet" if out[0][0] in co.TESTED else "")

    # ---- the lab, and what has to go
    def lab(self, day, batch, passed):
        batch = key10(batch)
        found = self.ask(f"SELECT t.TAKEN, t.RESULT, b.PART FROM TESTS AS t JOIN BATCHES AS b ON b.BATCH = t.BATCH WHERE t.BATCH = '{batch}'")
        if not found:
            raise Refused(f"The lab has no sample of batch {int(batch)}")
        taken, result, part = found[0]
        if result:
            raise Refused(f"The lab answered already: {result.lower()}")
        e = Entry(self, max(day, self.cal.add(as_day(taken), co.TESTED[part][0])))      # an answer takes its days
        e.change("TESTS", {"ANSWERED": literal(d(e.day)), "RESULT": literal("PASSED" if passed else "FAILED")}, f"BATCH = '{batch}' AND ANSWERED IS NULL")
        e.said.append(f"Batch {int(batch)}, {self.name(part)}: {'passed, and may leave' if passed else 'failed'}")
        if not passed:
            self.throw(e, {part: [(b, left) for _by, b, _made, left in self.batches(part) if b == batch]})
        return e.write()

    def throw_out(self, day):
        """Everything past its last good day leaves the cold room and the tank, at a cost."""
        old = {}
        for part in co.KEEPS:
            if pieces := [(batch, left) for use_by, batch, _made, left in self.batches(part) if use_by < day]:
                old[part] = pieces
        if not old:
            raise Refused(f"On {day} nothing is past its last good day")
        e = Entry(self, day)
        self.throw(e, old)
        return e.write()

    def throw(self, e, pieces):
        """pieces: {part: [(batch, how many)]}"""
        goods = [(part, round(sum(q for _b, q in some), 3)) for part, some in pieces.items()]
        moved, values = e.move("THROWN", co.PLANT, goods, -1, pieces=pieces)
        e.enter("MOVE", 5000000001, moved, [line for (part, qty), value in zip(goods, values) for line in (
            dict(acct=THROWN_OUT, amt=value, PART=part, PLANT=co.PLANT, QTY=qty),
            dict(acct=self.part(part, co.PLANT)["stock"], amt=-value, PART=part, PLANT=co.PLANT, QTY=-qty))])
        for (part, qty), value in zip(goods, values):
            e.said.append(f"Thrown out: {qty:,g} {self.part(part, co.PLANT)['unit']} of {self.name(part)}, batch {', '.join(str(int(b)) for b, _q in pieces[part])}, ${value:,.2f}")

    # ---- selling
    def owes(self, customer):
        """What a store has not paid, and what it asked for and we have not sent."""
        due = self.ask(f"SELECT SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN ORDERS AS o ON o.SALESORDER = l.SALESORDER WHERE o.CUSTOMER = '{customer}' AND l.ACCOUNT = '{OWED_TO_US}' AND l.SETTLED_BY IS NULL")
        orders = {r[0] for r in self.ask(f"SELECT SALESORDER FROM ORDERS WHERE CUSTOMER = '{customer}' AND WANTED >= '{FIRST_DAY}' AND CREDIT <> 'BLOCKED'")}
        orders -= {r[0] for r in self.ask(f"SELECT i.SALESORDER FROM INVOICES AS i JOIN ORDERS AS o ON o.SALESORDER = i.SALESORDER WHERE o.CUSTOMER = '{customer}'")}
        coming = sum(self.worth(order) for order in orders)
        return money(float(due[0][0] or 0) + coming)

    def worth(self, order):
        """What an order is worth: what was sent of it, and before that, what was asked."""
        lines, sent = self.lines(order), self.sent(order)
        return money(sum(money(price * (sent.get(line, 0) if sent else qty)) for line, _part, qty, price in lines))

    def lines(self, order):
        return sorted((int(line), part, float(qty), float(price)) for line, part, qty, price in self.ask(f"SELECT LINE, PART, QTY, PRICE FROM ORDER_LINES WHERE SALESORDER = '{order}'"))

    def sent(self, order):
        """{line of the order: how many were sent}"""
        out = defaultdict(float)
        for line, qty in self.ask(f"SELECT ORDERLINE, QTY FROM MOVES WHERE SALESORDER = '{order}' AND KIND = 'SHIPPED'"):
            out[int(line)] = round(out[int(line)] - float(qty), 3)
        return dict(out)

    def order(self, number):
        found = self.ask("SELECT o.SALESORDER, o.CUSTOMER, c.NAME, o.DAY, o.WANTED, o.CREDIT, c.CREDITLIMIT, c.PAY_DAYS FROM ORDERS AS o JOIN CUSTOMERS AS c ON c.CUSTOMER = o.CUSTOMER "
                         f"WHERE o.SALESORDER = '{key10(number)}'")
        if not found:
            raise Refused(f"There is no order {number}")
        return dict(zip(("key", "customer", "name", "day", "wanted", "credit", "limit", "pay_days"), found[0]))

    def take_order(self, day, customer, goods=(), wanted=None, their_no=None):
        """goods: [(what, how many)]; none means what is on the store's standing order, for the season."""
        customer = key10(customer)
        store = self.ask(f"SELECT NAME, CREDITLIMIT FROM CUSTOMERS WHERE CUSTOMER = '{customer}'")
        if not store:
            raise Refused(f"There is no customer {customer}")
        name, limit, standing, first = store[0][0], float(store[0][1]), None, self.cal.add(day, co.STANDING_AHEAD)
        if wanted and self.cal.on_or_after(wanted) != wanted:
            raise Refused(f"The truck does not drive on {wanted}")
        if wanted and wanted <= day:
            raise Refused(f"It cannot be wanted by {wanted}: today is {day}")
        if not goods:
            usual = self.ask(f"SELECT STANDING, WEEKDAY FROM STANDING_ORDERS WHERE CUSTOMER = '{customer}'")
            if not usual:
                raise Refused(f"{name} has no standing order, so say what they want")
            standing, weekday = usual[0][0], int(usual[0][1]) - 1
            taken = {as_day(r[0]) for r in self.ask(f"SELECT WANTED FROM ORDERS WHERE STANDING = '{standing}' AND WANTED >= '{FIRST_DAY}'")}
            meant = first + dt.timedelta(days=(weekday - first.weekday()) % 7)
            while self.cal.on_or_after(meant) in taken:
                meant += dt.timedelta(days=7)
            if wanted and wanted != self.cal.on_or_after(meant):
                raise Refused(f"The truck brings their standing order on a {DAYS[weekday]}. The next one is {self.cal.on_or_after(meant)}")
            wanted, share = self.cal.on_or_after(meant), co.STANDING_SEASON[meant.month - 1] / 100 * 12
            goods = [(part, max(1, round(float(qty) * share / co.STANDING_PACK)) * co.STANDING_PACK) for part, qty, begins in self.ask(
                f"SELECT PART, QTY, FROM_DAY FROM STANDING_LINES WHERE STANDING = '{standing}' ORDER BY LINE") if as_day(begins) <= wanted]
        wanted, prices, total = wanted or first, {}, 0.0
        for part, qty in goods:
            price = self.ask(f"SELECT PRICE FROM PRICES WHERE CHANNEL = 'WHOLESALE' AND PART = '{part}'")
            if not price:
                raise Refused(f"{part} has no price for stores")
            if qty <= 0 or qty % co.STANDING_PACK:
                raise Refused(f"{self.name(part)} goes out in cases of {co.STANDING_PACK}, so {qty:g} can't be packed")
            prices[part] = float(price[0][0])
            total = money(total + money(qty * prices[part]))
        owes = self.owes(customer)
        passed = owes + total <= limit
        e = Entry(self, day)
        key = e.number("ORDERS", "SALESORDER", 1)
        e.add("ORDERS", SALESORDER=key, CUSTOMER=customer, OUTLET=co.TRADE_DESK, PLANT=co.PLANT, DAY=d(day), WANTED=d(wanted), THEIR_NO=their_no or None, SHIPPING=0.0,
              CREDIT="PASSED" if passed else "BLOCKED", STANDING=standing)
        e.said.append(f"Order {int(key)} for {name}, wanted on {wanted}, ${total:,.2f}")
        for i, (part, qty) in enumerate(goods, 1):
            e.add("ORDER_LINES", SALESORDER=key, LINE=i, PART=part, QTY=float(qty), PRICE=prices[part])
            e.said.append(f"  {qty:,g} x {self.name(part)}, ${money(qty * prices[part]):,.2f}")
        if not passed:
            e.said.append(f"BLOCKED: with this order they would owe ${owes + total:,.2f}, and we agreed on ${limit:,.0f}. It stays here until they pay")
        return key, e.write()

    def load(self, day, number):
        """An order goes on the truck, on the day it is wanted. What is not there is dropped, for next week's order brings more."""
        o = self.order(number)
        if self.sent(o["key"]):
            raise Refused("It has left already")
        if as_day(o["wanted"]) < FIRST_DAY:
            raise Refused(f"It was wanted on {as_day(o['wanted'])}, and dropped then")
        e = Entry(self, max(day, as_day(o["wanted"])))
        if o["credit"] == "BLOCKED":
            owes, total = self.owes(o["customer"]), self.worth(o["key"])
            if owes + total > float(o["limit"]):
                raise Refused(f"{o['name']} would owe ${owes + total:,.2f}, and we agreed on ${float(o['limit']):,.0f}. They have to pay something first")
            e.change("ORDERS", {"CREDIT": literal("RELEASED")}, f"SALESORDER = '{o['key']}' AND CREDIT = 'BLOCKED'")
        going, dropped = [], []
        for line, part, asked, _price in self.lines(o["key"]):
            qty = min(asked, self.free(part, e.day) // co.STANDING_PACK * co.STANDING_PACK)
            if qty > 0:
                going.append((line, part, float(qty)))
            if qty < asked:
                dropped.append(f"{asked - qty:,g} x {self.name(part)}")
        if not going:
            raise Refused(f"There is nothing of this order that may leave on {e.day}")
        # each batch that goes, for whoever drives and for a recall
        moved, values = e.move("SHIPPED", co.PLANT, [(part, qty) for _line, part, qty in going], -1, SALESORDER=o["key"], ORDERLINE=[x[0] for x in going])
        entry, at = [], {c[0]: i for i, c in enumerate(T["MOVES"]["cols"])}
        for (_line, part, qty), value in zip(going, values):
            entry += [dict(acct=COST_OF_SALES, amt=value, PART=part, PLANT=co.PLANT, QTY=qty, SALESORDER=o["key"]),
                      dict(acct=self.part(part, co.PLANT)["stock"], amt=-value, PART=part, PLANT=co.PLANT, QTY=-qty)]
            of = [f"{-r[at['QTY']]:,g} of batch {int(r[at['BATCH']])}" for r in e.rows["MOVES"] if r[at["PART"]] == part]
            e.said.append(f"  {qty:,g} x {self.name(part)}: {', '.join(of)}")
        e.enter("MOVE", 5000000001, moved, entry)
        e.said.insert(0, f"On the truck to {o['name']}:")
        if dropped:
            e.said.append("Not there, so dropped: " + "; ".join(dropped))
        return e.write()

    def invoice(self, day, number):
        o = self.order(number)
        if done := self.ask(f"SELECT INVOICE FROM INVOICES WHERE SALESORDER = '{o['key']}'"):
            raise Refused(f"It was already invoiced: {int(done[0][0])}")
        if not (sent := self.sent(o["key"])):
            raise Refused("Nothing was sent yet")
        left = max(as_day(r[0]) for r in self.ask(f"SELECT DAY FROM MOVES WHERE SALESORDER = '{o['key']}' AND KIND = 'SHIPPED'"))
        e, who = Entry(self, max(day, left)), dict(SALESORDER=o["key"])
        key = e.number("INVOICES", "INVOICE", 90000001)
        lines = [dict(acct=SALES, amt=-money(price * sent[line]), PART=part, PLANT=co.PLANT, QTY=-sent[line], **who) for line, part, _asked, price in self.lines(o["key"]) if sent.get(line)]
        gross = money(-sum(x["amt"] for x in lines))
        e.add("INVOICES", INVOICE=key, SALESORDER=o["key"], DAY=d(e.day), TAX=0.0)
        e.enter("INVOICE", 0, key, [dict(acct=OWED_TO_US, amt=gross, **who), *lines], number=key)
        e.said.append(f"Invoice {int(key)} to {o['name']}: ${gross:,.2f} for what was sent, to pay by {self.cal.on_or_after(e.day + dt.timedelta(days=int(o['pay_days'])))}")
        return e.write()

    def collect(self, day, number):
        o = self.order(number)
        if not self.ask(f"SELECT INVOICE FROM INVOICES WHERE SALESORDER = '{o['key']}'"):
            raise Refused("There is no invoice yet")
        e, rest = self.take_payment(day, o["key"])
        e.said.append(f"${rest:,.2f} from {o['name']} in the bank")
        return e.write()

    def credit(self, day, number, part, qty):
        """Tubs of this order expired on the store's shelf. The money comes off the oldest invoice the store has not paid, if it is large enough."""
        o = self.order(number)
        line, price = next(((x[0], x[3]) for x in self.lines(o["key"]) if x[1] == part), (None, 0))
        got = sorted((batch, -float(q)) for batch, q in self.ask(f"SELECT BATCH, QTY FROM MOVES WHERE SALESORDER = '{o['key']}' AND KIND = 'SHIPPED' AND PART = '{part}'"))
        if part not in co.TAKES_BACK or not got:
            raise Refused(f"No yogurt called {part} was sent with order {int(o['key'])}")
        if qty != int(qty) or not 0 < qty <= got[0][1]:
            raise Refused(f"They got {got[0][1]:g} of batch {int(got[0][0])}, so {qty:g} can't have expired")
        gone = self.ask(f"SELECT DAY FROM MOVES WHERE SALESORDER = '{o['key']}' AND KIND = 'SHIPPED'")[0][0]
        after = self.cal.on_or_after(as_day(gone) + dt.timedelta(days=co.TAKES_BACK[part][0]))
        if day < after:
            raise Refused(f"It left on {as_day(gone)}. A store has {co.TAKES_BACK[part][0]} days to sell it, so ask again from {after}")
        if self.ask(f"SELECT c.CREDIT FROM CREDITS AS c JOIN CREDIT_LINES AS l ON l.CREDIT = c.CREDIT WHERE c.SALESORDER = '{o['key']}' AND l.ORDERLINE = {line}"):
            raise Refused("They had credit for that already")
        amount, open_ = money(price * qty), defaultdict(float)
        for order, amt in self.ask(f"SELECT l.SALESORDER, l.AMOUNT FROM ENTRY_LINES AS l JOIN ORDERS AS o ON o.SALESORDER = l.SALESORDER WHERE o.CUSTOMER = '{o['customer']}' AND l.ACCOUNT = '{OWED_TO_US}' AND l.SETTLED_BY IS NULL"):
            open_[order] += float(amt)
        invoices = sorted((r[0], order) for order, rest in open_.items() if rest > amount + 0.004 for r in self.ask(f"SELECT INVOICE FROM INVOICES WHERE SALESORDER = '{order}'"))
        if not invoices:
            raise Refused(f"{o['name']} has no unpaid invoice of more than ${amount:,.2f}, so there is nothing to take it off. Wait for the next one")
        (off, off_order), e = invoices[0], Entry(self, day)
        key = e.number("CREDITS", "CREDIT", 1)
        e.add("CREDITS", CREDIT=key, SALESORDER=o["key"], DAY=d(day), OFF_INVOICE=off)
        e.add("CREDIT_LINES", CREDIT=key, LINE=1, ORDERLINE=line, BATCH=got[0][0], QTY=float(qty))
        e.enter("CREDIT", 100000001, key, [dict(acct=CREDITS_GIVEN, amt=amount, PART=part, PLANT=co.PLANT, QTY=float(qty), SALESORDER=o["key"]),
                                           dict(acct=OWED_TO_US, amt=-amount, SALESORDER=off_order)])
        e.said.append(f"${amount:,.2f} off invoice {int(off)} for {o['name']}: {qty:g} x {self.name(part)} of batch {int(got[0][0])} expired on their shelf")
        return e.write()

    # ---- one bad tub
    def recall(self, batch):
        """What recall.dts answers, for the app: {tub, milk, batches, stores}. Changes nothing."""
        batch = key10(batch)
        found = self.ask(f"SELECT m.RUN, p.NAME, b.MADE, b.USE_BY FROM MOVES AS m JOIN BATCHES AS b ON b.BATCH = m.BATCH JOIN PARTS AS p ON p.PART = b.PART WHERE m.BATCH = '{batch}' AND m.KIND = 'BUILT'")
        if not found:
            raise Refused(f"Batch {int(batch)} was not made here in a vat, so it can't be followed from a tub")
        run, name, made, use_by = found[0]
        any_of = lambda column, keys: "(" + " OR ".join(f"{column} = '{k}'" for k in sorted(keys)) + ")"  # noqa: E731
        milk = {r[0] for r in self.ask(f"SELECT BATCH FROM MOVES WHERE RUN = '{run}' AND KIND = 'USED' AND PART = '{co.MILK}'")}
        runs = {r[0] for r in self.ask(f"SELECT RUN FROM MOVES WHERE KIND = 'USED' AND {any_of('BATCH', milk)}")} if milk else {run}
        sisters = sorted(self.ask(f"SELECT m.BATCH, p.NAME, m.DAY, m.QTY FROM MOVES AS m JOIN PARTS AS p ON p.PART = m.PART WHERE m.KIND = 'BUILT' AND {any_of('m.RUN', runs)}"))
        here, stores = defaultdict(float), defaultdict(float)
        for b, qty in self.ask(f"SELECT BATCH, QTY FROM MOVES WHERE {any_of('BATCH', [s[0] for s in sisters])}"):
            here[b] += float(qty)
        for store, city, b, qty in self.ask("SELECT c.NAME, c.CITY, m.BATCH, m.QTY FROM MOVES AS m JOIN ORDERS AS o ON o.SALESORDER = m.SALESORDER JOIN CUSTOMERS AS c ON c.CUSTOMER = o.CUSTOMER "
                                            f"WHERE m.KIND = 'SHIPPED' AND {any_of('m.BATCH', [s[0] for s in sisters])}"):
            stores[store, city, b] -= float(qty)
        farms = self.ask("SELECT m.BATCH, s.NAME, m.DAY, m.QTY FROM MOVES AS m JOIN PURCHASES AS h ON h.PURCHASE = m.PURCHASE JOIN SUPPLIERS AS s ON s.SUPPLIER = h.SUPPLIER "
                         f"WHERE m.KIND = 'BOUGHT' AND {any_of('m.BATCH', milk)}") if milk else []
        return dict(batch=int(batch), name=name, made=as_day(made), use_by=as_day(use_by),
                    milk=[(int(b), farm, as_day(day), float(qty)) for b, farm, day, qty in sorted(farms)],
                    batches=[(int(b), what, as_day(day), float(qty), round(here[b], 3)) for b, what, day, qty in sisters],
                    stores=[(store, city, next(s[1] for s in sisters if s[0] == b), int(b), qty) for (store, city, b), qty in sorted(stores.items())])
