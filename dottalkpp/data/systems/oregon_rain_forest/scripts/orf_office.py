#!/usr/bin/env python3
"""The rest of the company's daily work, on top of the running loop (orf_loop.py): what the app's input screens do.

The loop takes one boat from order to payment. A shop also has to
    add_customer    write down who is buying
    buy             order parts from who sells them, a purchase for each supplier
    buy_missing     order what an order's boat still needs and nobody has ordered
    take_bill       book the bill for a purchase that arrived
    pay_bill        pay it
    make            make hulls, seats, kits and options for the shelf
    work_run        do the next step of any traveler, for an order or for the shelf
    send_truck      send seats, benches and options from Medford to Portland
Like the loop's own steps, each is one transaction, written whole or not at all, and says what it did.
Postings are the ones generate_orf.py makes for the year. The app calls this through app/work/work.py;
orf_office_test.py runs the year's checks after each step.

Fictional company. Not affiliated with or endorsed by SAP SE.
"""
from __future__ import annotations

import datetime as dt
from collections import defaultdict

import orf_company as co
from generate_s4style import d, money
from orf_loop import CAL, CASH, NOT_BILLED_YET, TRAVELER, Entry, Refused, Shop, as_day, literal

OWED_TO_SUPPLIERS = "211000"
WAY = "AND NOT EXISTS (SELECT m.MOVE FROM MOVES AS m WHERE m.PURCHASE = l.PURCHASE AND m.PURCH_LINE = l.LINE)"     # not here yet
# what goes with a boat, by the word on the order form: its trailer and its motor
GOES_WITH = {boat: {family: next((g for g in line["goods"] if co.BOUGHT[g][1] == family), None) for family in ("TRAILERS", "MOTORS")}
             for line in co.LINES.values() for boat in line["builds"]}
FITS = {boat: list(line["options"]) for line in co.LINES.values() for boat in line["builds"]}


class Office(Shop):
    # ---- selling
    def add_customer(self, day, name, street, city, state, zip_code, kind="FAMILY"):
        for what, text, most in (("name", name, 40), ("street", street, 35), ("city", city, 25), ("ZIP code", zip_code, 10)):
            if not text:
                raise Refused(f"A customer needs a {what}")
            if len(text) > most:
                raise Refused(f"The {what} is longer than {most} letters")
        if kind not in ("FAMILY", "GUIDE"):
            raise Refused(f"{kind} is not a kind of customer who buys direct")
        if not self.ask(f"SELECT STATE FROM SALESTAX WHERE STATE = {literal(state)}"):
            raise Refused(f"We do not sell in {state}: there is no sales tax set up for it")
        if same := self.ask(f"SELECT CUSTOMER FROM CUSTOMERS WHERE NAME = {literal(name)} AND ZIP = {literal(zip_code)}"):
            raise Refused(f"{name} is customer {int(same[0][0])} already")
        e = Entry(self, day)
        key = e.number("CUSTOMERS", "CUSTOMER", 10000001)
        e.add("CUSTOMERS", CUSTOMER=key, NAME=name, KIND=kind, STREET=street, CITY=city, STATE=state, ZIP=zip_code, ADDED=d(day))
        e.said.append(f"{name} is customer {int(key)}")
        return key, e.write()

    def order_boat(self, day, boat, customer, wanted=None, outlet=None, trailer=False, motor=False, options=(), gear=()):
        """The order form: a boat, what goes with it, and gear. options: parts; gear: [(part, how many)]."""
        with_it = []
        for asked, family, word in ((trailer, "TRAILERS", "trailer"), (motor, "MOTORS", "motor")):
            if asked:
                if not (goods := GOES_WITH.get(boat, {}).get(family)):
                    raise Refused(f"We sell no {word} for this boat")
                with_it.append((goods, 1))
        for option in options:
            if option not in FITS.get(boat, []):
                fits = ", ".join(self.ask(f"SELECT NAME FROM PARTS WHERE PART = '{p}'")[0][0].lower() for p in FITS.get(boat, []))
                raise Refused("That option does not fit this boat. " + (f"What fits: {fits}" if fits else "It takes no options"))
            if (option, 1) in with_it:
                raise Refused("The same option is on the order twice")
            with_it.append((option, 1))
        return self.take_order(day, boat, customer, wanted, [*with_it, *gear], outlet)

    # ---- buying
    def buy(self, day, plant, goods):
        """Order parts, a purchase for each supplier: [(part, quantity)]. Asked for today, and sent to the supplier the next workday."""
        by_supplier = defaultdict(list)
        for part, qty in goods:
            if qty <= 0:
                raise Refused("Order more than nothing")
            self.part(part, plant)      # refused when that plant does not keep it
            offer = self.ask(f"SELECT o.SUPPLIER, o.PRICE, o.PRICE_PER, o.DAYS, p.NAME, p.UNIT FROM OFFERS AS o JOIN PARTS AS p ON p.PART = o.PART WHERE o.PART = '{part}'")
            if not offer:
                raise Refused(f"Nobody sells us {part}. If we make it, open a {TRAVELER} for the shelf")
            supplier, price, per, days, name, unit = min(offer, key=lambda o: float(o[1]) / float(o[2]))
            by_supplier[supplier].append((part, float(qty), float(price), int(per), int(days), name, unit))
        e, numbers = Entry(self, day), []
        for supplier, lines in by_supplier.items():
            number, due = e.number("PURCHASES", "PURCHASE", 4500000001), CAL.on_or_after(day + dt.timedelta(days=1 + max(x[4] for x in lines)))
            numbers.append(number)
            e.add("PURCHASES", PURCHASE=number, SUPPLIER=supplier, PLANT=plant, ASKED=d(day), ORDERED=d(CAL.add(day, 1)), DUE=d(due))
            e.said.append(f"Purchase {number} from {self.ask(f'''SELECT NAME FROM SUPPLIERS WHERE SUPPLIER = '{supplier}' ''')[0][0]}, due {due}:")
            for i, (part, qty, price, per, _days, name, unit) in enumerate(lines, 1):
                e.add("PURCH_LINES", PURCHASE=number, LINE=i, PART=part, QTY=qty, PRICE=price, PRICE_PER=per)
                e.said.append(f"  {qty:g} {unit} of {name}, ${money(qty * price / per):,.2f}")
        return numbers, e.write()

    def buy_missing(self, day, number):
        """Order what this order still needs: beyond the shelf, what others were promised, and what is on its way."""
        need, promised = self.needs(self.order(number))
        goods, make, plant = [], [], None
        for (part, plant), qty in need.items():
            x = self.part(part, plant)
            coming = sum(float(q) for q, in self.ask("SELECT l.QTY FROM PURCH_LINES AS l JOIN PURCHASES AS h ON h.PURCHASE = l.PURCHASE "
                                                     f"WHERE l.PART = '{part}' AND h.PLANT = '{plant}' {WAY}"))
            if (short := round(qty + promised[part, plant] - x["shelf"] - coming, 3)) > 0:
                if part in co.BOUGHT:
                    lot = co.BOUGHT[part][8]
                    source = self.ask(f"SELECT SOURCE FROM STOCK WHERE PART = '{part}' AND PLANT = '{plant}'")[0][0]
                    goods.append((part, float(short if source == "ORDER" else -(-short // lot) * lot)))     # whole lots of what we keep
                else:
                    make.append(f"{short:g} {x['text']}")
        if not goods:
            raise Refused("Nothing needs to be bought" + (f", but these have to be made: {', '.join(make)}" if make else ": it is here, or on its way"))
        numbers, said = self.buy(day, plant, goods)
        return numbers, said + ([f"These have to be made, not bought: {', '.join(make)}"] if make else [])

    def receive(self, day, number):
        """As in the loop, but never on the day it was ordered: it arrives the workday after, at the soonest."""
        ordered = self.ask(f"SELECT ORDERED FROM PURCHASES WHERE PURCHASE = '{number}'")
        if ordered and ordered[0][0]:
            day = max(day, CAL.add(as_day(ordered[0][0]), 1))
        return super().receive(day, number)

    def take_bill(self, day, number):
        """The supplier's bill for a purchase that arrived, for what came, at the price agreed."""
        lines = sorted(self.ask("SELECT l.LINE, l.PART, l.QTY, l.PRICE, l.PRICE_PER, h.SUPPLIER FROM PURCH_LINES AS l "
                                f"JOIN PURCHASES AS h ON h.PURCHASE = l.PURCHASE WHERE l.PURCHASE = '{number}'"), key=lambda x: int(x[0]))
        if not lines:
            raise Refused(f"There is no purchase {number}")
        if not (came := self.ask(f"SELECT DAY FROM MOVES WHERE PURCHASE = '{number}'")):
            raise Refused("It has not arrived yet, so there is nothing to pay for")
        if got := self.ask(f"SELECT BILL FROM BILL_LINES WHERE PURCHASE = '{number}'"):
            raise Refused(f"Its bill is in already: {got[0][0]}")
        day = max(day, CAL.add(as_day(came[0][0]), 1))       # the mail takes a day
        e, supplier = Entry(self, day), lines[0][5]
        bill = e.number("BILLS", "BILL", 5105600001)
        e.add("BILLS", BILL=bill, SUPPLIER=supplier, DAY=d(day))
        entry, total = [], 0.0
        for i, (item, part, qty, price, per, _s) in enumerate(lines, 1):
            net = money(float(qty) * float(price) / float(per))
            total = money(total + net)
            e.add("BILL_LINES", BILL=bill, LINE=i, PURCHASE=number, PURCH_LINE=int(item), QTY=float(qty), AMOUNT=net)
            entry.append(dict(acct=NOT_BILLED_YET, amt=net, PART=part, PURCHASE=number, PURCH_LINE=int(item)))
        e.enter("BILL", 5100000001, bill, [dict(acct=OWED_TO_SUPPLIERS, amt=-total, BILL=bill), *entry])
        (name, days), = self.ask(f"SELECT NAME, PAY_DAYS FROM SUPPLIERS WHERE SUPPLIER = '{supplier}'")
        e.said.append(f"Bill {bill} from {name}: ${total:,.2f}, to pay by {CAL.on_or_after(day + dt.timedelta(days=int(days)))}")
        return bill, e.write()

    def pay_bill(self, day, bill):
        if not (dated := self.ask(f"SELECT DAY FROM BILLS WHERE BILL = '{bill}'")):
            raise Refused(f"There is no bill {bill}")
        day = max(day, as_day(dated[0][0]))
        due = self.ask(f"SELECT ENTRY, LINE, AMOUNT FROM ENTRY_LINES WHERE BILL = '{bill}' AND ACCOUNT = '{OWED_TO_SUPPLIERS}' AND SETTLED_BY IS NULL")
        if not due:
            raise Refused("It is already paid")
        total = money(-sum(float(r[2]) for r in due))
        e = Entry(self, day)
        paid = e.enter("PAID", 1500000001, None, [dict(acct=OWED_TO_SUPPLIERS, amt=total, BILL=bill), dict(acct=CASH, amt=-total)])
        e.settle(paid, [(r[0], int(r[1])) for r in due] + [(paid, 1)])
        e.said.append(f"${total:,.2f} left the bank for bill {bill}")
        return e.write()

    # ---- the shop
    def make(self, day, part, plant, qty=1):
        """Open a traveler for the shelf: a hull, seats, a kit or an option. Boats are made for an order."""
        if part in co.BOATS:
            raise Refused("A boat is made for an order. Take the order first")
        if part not in co.MADE:
            raise Refused(f"We buy {part}, we do not make it")
        if qty < 1 or qty != int(qty):
            raise Refused("Make one or more, whole")
        if qty > 1 and co.MADE[part][1] == "HULLS":
            raise Refused(f"One {TRAVELER} makes one hull")
        e = Entry(self, day)
        self.start_run(e, day, part, plant, float(qty))
        return e.write()

    def run_of(self, run):
        found = self.ask("SELECT r.QTY, b.PART, b.PLANT, r.SALESORDER FROM RUNS AS r JOIN BOMS AS b ON b.BOM = r.BOM "
                         f"WHERE r.RUN = '{run}'")
        if not found:
            raise Refused(f"There is no {TRAVELER} {run}")
        return found[0]

    def work_run(self, day, run, minutes=None, person=None):
        """The next step of one traveler."""
        qty, part, plant, _order = self.run_of(run)
        if not (todo := [s for s in self.steps(run) if s[5] is None]):
            raise Refused("Every step is done")
        return self.work_on(day, run, part, plant, float(qty), todo, minutes, person)

    def send_truck(self, day, load):
        """Medford to Portland, one document with a line out and a line in: [(part, quantity)]."""
        for part, qty in load:
            if part not in co.SENT_TO_PORTLAND:
                raise Refused("The truck takes " + ", ".join(self.part(p, co.MEDFORD)["text"].lower() for p in co.SENT_TO_PORTLAND))
            if qty < 1 or qty != int(qty):
                raise Refused("Send one or more, whole")
        e = Entry(self, day)
        load = [(p, float(q)) for p, q in load]
        number, values = e.move("TRUCKED", co.MEDFORD, load, -1)
        e.move("TRUCKED", co.PORTLAND, load, +1, number=number, first=len(load) + 1)
        e.enter("MOVE", 5000000001, number, [
            dict(acct=self.part(p, plant)["stock"], amt=sign * v, PART=p, PLANT=plant, QTY=sign * q)
            for plant, sign in ((co.MEDFORD, -1), (co.PORTLAND, 1)) for (p, q), v in zip(load, values)])
        e.said += [f"{q:g} {self.part(p, co.MEDFORD)['text']} on the shelf in Portland" for p, q in load]
        return e.write()
