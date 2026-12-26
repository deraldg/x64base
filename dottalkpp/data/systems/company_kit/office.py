"""What a company does in a day, one step at a time: order parts, take them in, book and pay the bill, work through a run, take the money.

Each step is one transaction over all its tables (steps.py): written whole or not at all, and it says what it did in words. Prices, costs and
entries follow the same rules as generate.py, so the year's checks hold on what a step wrote. What a company sells, and how, is its own: it makes
a class from Office and adds those steps. The boats' are in orf_loop.py and orf_office.py, the creamery's in ltc_office.py.

A company whose goods spoil (KEEPS) gets a batch number for whatever comes onto its shelf. What leaves is taken from the oldest batch first, never
from one that waits for the lab or is too young, and has a line for each batch it came from.
"""
from __future__ import annotations

import datetime as dt
from collections import defaultdict

from . import tables  # noqa: F401  (puts the bicycle scripts on the path)
from .steps import Refused, as_day, literal
from generate_s4style import d, money

CASH, OWED_TO_US, OWED_TO_SUPPLIERS, NOT_BILLED_YET, OFF_PRICE = "110000", "121000", "211000", "219000", "530000"
PARTS_USED, OUTPUT, OFF_PLAN, HOURS_USED = "510000", "520000", "540000", "940000"
UNFINISHED, UNFINISHED_MOVED, THROWN_OUT = "144000", "545000", "550000"


# ------------------------------------------------------------------ what one step writes
class Entry:
    """The rows one step adds and changes, written together or not at all."""

    def __init__(self, shop, day):
        self.shop, self.day, self.rows, self.changes, self.said = shop, day, defaultdict(list), [], []
        shop.entry = self       # what the last step wrote, for whoever wants to show it
        self.numbers = {}
        self.new_batch = {}     # part -> the number of the batch this step made of it

    def add(self, table, **row):
        columns = self.shop.T[table]["cols"]
        if wrong := set(row) - {c[0] for c in columns}:
            raise KeyError(f"{table} has no {wrong}")
        if missing := [c[0] for c in columns if not c[2] and row.get(c[0]) is None]:
            raise ValueError(f"{table} needs {missing}")
        self.rows[table].append([row.get(c[0]) for c in columns])

    def change(self, table, values, where, rows=1):
        self.changes.append((f"UPDATE {table} SET {', '.join(f'{k} = {v}' for k, v in values.items())} WHERE {where}", rows))

    def number(self, table, column, low, high=None, width=10):
        """The next free number of a series: one after the highest in use."""
        key = (table, column, low)
        if key not in self.numbers:
            top = self.shop.ask(f"SELECT MAX({column}) FROM {table} WHERE {column} >= '{low:0{width}d}'"
                                + (f" AND {column} <= '{high:0{width}d}'" if high else ""))
            self.numbers[key] = int(top[0][0]) if top and top[0][0] else low - 1
        self.numbers[key] += 1
        return f"{self.numbers[key]:0{width}d}"

    def enter(self, kind, series, source, lines, number=None):
        """One entry in the books. A plus is a debit, a minus a credit, and the lines add up to zero."""
        if round(sum(line["amt"] for line in lines), 2):
            raise ValueError(f"the entry {kind} does not add up to zero: {lines}")
        number = number or self.number("ENTRIES", "ENTRY", series, series + 99_999_999)
        self.add("ENTRIES", ENTRY=number, DAY=d(self.day), KIND=kind, SOURCE=source, MADE_BY=self.shop.made_by)
        for i, line in enumerate(lines, 1):
            line = dict(line)
            self.add("ENTRY_LINES", ENTRY=number, LINE=i, AMOUNT=money(line.pop("amt")), ACCOUNT=line.pop("acct"), **line)
        return number

    def settle(self, by, items):
        """Mark lines of entries as settled. Lines of this same entry are changed before they are written."""
        where = {c[0]: i for i, c in enumerate(self.shop.T["ENTRY_LINES"]["cols"])}
        for number, line in items:
            mine = [r for r in self.rows["ENTRY_LINES"] if (r[where["ENTRY"]], r[where["LINE"]]) == (number, line)]
            if mine:
                mine[0][where["SETTLED_BY"]] = by
            else:
                self.change("ENTRY_LINES", {"SETTLED_BY": literal(by)}, f"ENTRY = '{number}' AND LINE = {line} AND SETTLED_BY IS NULL")

    def move(self, kind, plant, goods, sign, number=None, first=1, pieces=None, **links):
        """Goods onto the shelf (+1) or off it (-1): [(part, quantity)]. Returns the document and each of the goods' value.
        pieces: {part: [(batch, quantity)]}, for goods that leave from these batches and not from the oldest ones."""
        number, values, line = number or self.number("MOVES", "MOVE", 4900000001, 4999999999), [], first
        for i, (part, qty) in enumerate(goods):
            p = self.shop.part(part, plant)
            if sign < 0 and p["shelf"] < qty - 0.0005:
                raise Refused(f"{p['text']}: {qty:g} {p['unit']} needed and {p['shelf']:g} on the shelf")
            values.append(money(qty * p["cost"]))
            batches = [(None, qty)]
            if part in self.shop.co.KEEPS:
                batches = [(self.batch(part), qty)] if sign > 0 else (pieces or {}).get(part) or self.shop.oldest(part, qty, self.day)
            so_far = 0.0
            for batch, some in batches:     # each line's value is the step in a running total, so the lines add up to the whole
                before, so_far = money(so_far * p["cost"]), round(so_far + some, 3)
                self.add("MOVES", MOVE=number, LINE=line, DAY=d(self.day), KIND=kind, PART=part, PLANT=plant, PLACE=p["place"],
                         QTY=sign * some, VALUE=sign * money(money(so_far * p["cost"]) - before),
                         **{k: v[i] if isinstance(v, list) else v for k, v in links.items()}, **({"BATCH": batch} if batch else {}))
                line += 1
            self.change("STOCK", {"ON_HAND": f"ON_HAND {'+' if sign > 0 else '-'} {qty!r}"}, f"PART = '{part}' AND PLANT = '{plant}'")
        return number, values

    def batch(self, part):
        """A new batch, made or come in today. What needs a test is sampled the same day."""
        co = self.shop.co
        number = self.new_batch[part] = self.number("BATCHES", "BATCH", 1)
        self.add("BATCHES", BATCH=number, PART=part, MADE=d(self.day), USE_BY=d(self.day + dt.timedelta(days=co.KEEPS[part])))
        if part in co.TESTED:
            self.add("TESTS", BATCH=number, TAKEN=d(self.day))
        return number

    def write(self):
        statements = []
        for table, rows in self.rows.items():
            columns = ", ".join(c[0] for c in self.shop.T[table]["cols"])
            for i in range(0, len(rows), 8):
                some = rows[i:i + 8]
                values = ", ".join("(" + ", ".join(map(literal, r)) + ")" for r in some)
                statements.append((f"INSERT INTO {table} ({columns}) VALUES {values}", len(some)))
        self.shop.data.write(statements + self.changes)
        self.said.append("wrote " + ", ".join(f"{t} {len(r)}" for t, r in self.rows.items())
                         + (f"; changed {len(self.changes)} more rows" if self.changes else ""))
        return self.said


# ------------------------------------------------------------------ the steps every company has
class Office:
    """A company makes a class of its own from this one and gives it the first five."""
    co = T = cal = None             # its facts, its tables, and a Calendar that starts before its year
    made_by = ""                    # the name its entries carry
    may_not_check = ()              # kinds of Erg: whoever worked there on a run does not check that run
    traveler, place = "traveler", "shop"        # what people call the paper of a run, and where they work

    def __init__(self, data):
        self.data, self.ask = data, data.ask

    def today(self, wanted=None):
        """The day a step is dated. Never before the last day in the books, nor in days whose hours are already paid."""
        last = max(as_day(self.ask(f"SELECT MAX({c}) FROM {t}")[0][0]) for t, c in (("ENTRIES", "DAY"), ("ORDERS", "DAY")))
        paid = as_day(self.ask("SELECT MAX(LAST_DAY) FROM PAYRUNS")[0][0])
        first = self.cal.on_or_after(max(last, paid + dt.timedelta(days=1)))
        if wanted is None:
            return first
        if wanted < first:
            raise Refused(f"The books are closed before {first}, so nothing can be dated {wanted}")
        if self.cal.on_or_after(wanted) != wanted:
            raise Refused(f"The {self.place} is closed on {wanted}")
        return wanted

    def part(self, m, plant):
        (kind, unit, text), = self.ask(f"SELECT KIND, UNIT, NAME FROM PARTS WHERE PART = '{m}'")
        shelf = self.ask(f"SELECT PLACE, ON_HAND, COST, COST_PER FROM STOCK WHERE PART = '{m}' AND PLANT = '{plant}'")
        if not shelf:
            raise Refused(f"{text} is not kept in plant {plant}")
        place, on_hand, cost, per = shelf[0]
        return dict(text=text, unit=unit, place=place, shelf=float(on_hand), cost=float(cost) / float(per), stock=self.co.STOCK_ACCOUNT[kind])

    # ---- batches
    def batches(self, part):
        """What is left of each batch of a part, the one to use first on top: [(last good day, batch, day it was made, how many)]."""
        return sorted((as_day(use_by), batch, as_day(made), float(left)) for batch, use_by, made, left in self.ask(
            "SELECT b.BATCH, b.USE_BY, b.MADE, SUM(m.QTY) FROM BATCHES AS b JOIN MOVES AS m ON m.BATCH = b.BATCH "
            f"WHERE b.PART = '{part}' GROUP BY b.BATCH, b.USE_BY, b.MADE HAVING SUM(m.QTY) > 0.0005"))

    def free_batches(self, part, day):
        """The batches that may be used or sent on a day: tested, old enough and still good."""
        waits = {r[0] for r in self.ask("SELECT BATCH FROM TESTS WHERE ANSWERED IS NULL")} if part in self.co.TESTED else ()
        age = dt.timedelta(days=self.co.AGES.get(part, 0))
        return [(batch, left) for use_by, batch, made, left in self.batches(part) if batch not in waits and made + age <= day <= use_by]

    def free(self, part, day):
        return round(sum(left for _batch, left in self.free_batches(part, day)), 3)

    def oldest(self, part, qty, day):
        """[(batch, how many)]: the batch whose last good day comes first goes first."""
        pieces, left = [], qty
        for batch, there in self.free_batches(part, day):
            if left > 0.0005:
                pieces.append((batch, min(left, there)))
                left = round(left - there, 3)
        if left > 0.0005:
            name, unit = self.ask(f"SELECT NAME, UNIT FROM PARTS WHERE PART = '{part}'")[0]
            raise Refused(f"{name}: {qty:g} {unit} needed, and {qty - left:g} may be used on {day}. The rest is too old, too young or waits for the lab")
        return pieces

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
                raise Refused(f"Nobody sells us {part}. If we make it, open a {self.traveler} for the shelf")
            supplier, price, per, days, name, unit = min(offer, key=lambda o: float(o[1]) / float(o[2]))
            by_supplier[supplier].append((part, float(qty), float(price), int(per), int(days), name, unit))
        e, numbers = Entry(self, day), []
        for supplier, lines in by_supplier.items():
            number, due = e.number("PURCHASES", "PURCHASE", 4500000001), self.cal.on_or_after(day + dt.timedelta(days=1 + max(x[4] for x in lines)))
            numbers.append(number)
            e.add("PURCHASES", PURCHASE=number, SUPPLIER=supplier, PLANT=plant, ASKED=d(day), ORDERED=d(self.cal.add(day, 1)), DUE=d(due))
            e.said.append(f"Purchase {number} from {self.ask(f'''SELECT NAME FROM SUPPLIERS WHERE SUPPLIER = '{supplier}' ''')[0][0]}, due {due}:")
            for i, (part, qty, price, per, _days, name, unit) in enumerate(lines, 1):
                e.add("PURCH_LINES", PURCHASE=number, LINE=i, PART=part, QTY=qty, PRICE=price, PRICE_PER=per)
                e.said.append(f"  {qty:g} {unit} of {name}, ${money(qty * price / per):,.2f}")
        return numbers, e.write()

    def receive(self, day, number):
        """A purchase arrives, whole. Never on the day it was ordered: it arrives the workday after, at the soonest."""
        lines = sorted(self.ask("SELECT l.LINE, l.PART, h.PLANT, l.QTY, l.PRICE, l.PRICE_PER, h.ORDERED FROM PURCH_LINES AS l "
                                f"JOIN PURCHASES AS h ON h.PURCHASE = l.PURCHASE WHERE l.PURCHASE = '{number}'"), key=lambda x: int(x[0]))
        if not lines:
            raise Refused(f"There is no purchase {number}")
        if not lines[0][6]:
            raise Refused("The shop asked for it, but it is not ordered yet")
        if self.ask(f"SELECT MOVE FROM MOVES WHERE PURCHASE = '{number}'"):
            raise Refused("It already arrived")
        e = Entry(self, max(day, self.cal.add(as_day(lines[0][6]), 1)))
        self.arrive(e, number, lines[0][2], [(int(x[0]), x[1], float(x[3]), float(x[4]), float(x[5])) for x in lines])
        return e.write()

    def arrive(self, e, number, plant, lines):
        """Onto the shelf at planned cost, owed to the supplier at the price agreed: [(line, part, quantity, price, for this many)]."""
        entry = []
        moved, values = e.move("BOUGHT", plant, [(x[1], x[2]) for x in lines], +1, PURCHASE=number, PURCH_LINE=[x[0] for x in lines])
        for (item, part, qty, price, per), value in zip(lines, values):
            p, price = self.part(part, plant), money(qty * price / per)
            ref = dict(PART=part, PLANT=plant, PURCHASE=number, PURCH_LINE=item)
            entry += [dict(acct=p["stock"], amt=value, QTY=qty, **ref), dict(acct=NOT_BILLED_YET, amt=-price, **ref)]
            if off := round(price - value, 2):
                entry.append(dict(acct=OFF_PRICE, amt=off, **ref))
            e.said.append(f"{qty:g} {p['unit']} of {p['text']} on the shelf" + (f", batch {e.new_batch[part]}, good until {e.day + dt.timedelta(days=self.co.KEEPS[part])}" if part in e.new_batch else ""))
        e.enter("MOVE", 5000000001, moved, entry)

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
        day = max(day, self.cal.add(as_day(came[0][0]), 1))       # the mail takes a day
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
        e.said.append(f"Bill {bill} from {name}: ${total:,.2f}, to pay by {self.cal.on_or_after(day + dt.timedelta(days=int(days)))}")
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

    # ---- the money of an order
    def take_payment(self, day, order):
        """What is left on an order's invoice goes into the bank. Returns (what was written, how much)."""
        due = self.ask(f"SELECT ENTRY, LINE, AMOUNT FROM ENTRY_LINES WHERE SALESORDER = '{order}' AND ACCOUNT = '{OWED_TO_US}' AND SETTLED_BY IS NULL")
        if not due:
            raise Refused("It is already paid")
        rest, e = money(sum(float(r[2]) for r in due)), Entry(self, day)
        paid = e.enter("RECEIVED", 1400000001, None, [dict(acct=CASH, amt=rest), dict(acct=OWED_TO_US, amt=-rest, SALESORDER=order)])
        e.settle(paid, [(r[0], int(r[1])) for r in due] + [(paid, 2)])
        return e, rest

    # ---- a run
    def steps(self, run):
        """A run's steps, each with its Erg: (step, erg, work, planned minutes for one, makes, report, cost center, kind)."""
        rows = self.ask("SELECT s.STEP, b.ERG, b.WORK, b.MINUTES, b.MAKES, s.REPORT, e.COSTCENTER, e.KIND FROM RUN_STEPS AS s JOIN RUNS AS r "
                        "ON r.RUN = s.RUN JOIN BOM_STEPS AS b ON b.BOM = r.BOM AND b.STEP = s.STEP JOIN ERGS AS e ON e.ERG = b.ERG "
                        f"WHERE s.RUN = '{run}'")
        return sorted(([int(r[0]), r[1], r[2], float(r[3]), r[4], r[5], r[6], r[7]] for r in rows))

    def still_needed(self, run):
        """What a run has not taken yet: (part, quantity, step)."""
        used = {p: -float(q) for p, q in self.ask(f"SELECT PART, SUM(QTY) FROM MOVES WHERE RUN = '{run}' AND KIND = 'USED' GROUP BY PART")}
        rows = self.ask(f"SELECT PART, QTY, STEP FROM RUN_PARTS WHERE RUN = '{run}'")
        return [(p, left, int(step)) for p, q, step in rows if (left := round(float(q) - used.get(p, 0.0), 3)) > 0.0005]

    def run_of(self, run):
        found = self.ask("SELECT r.QTY, b.PART, b.PLANT, r.SALESORDER FROM RUNS AS r JOIN BOMS AS b ON b.BOM = r.BOM "
                         f"WHERE r.RUN = '{run}'")
        if not found:
            raise Refused(f"There is no {self.traveler} {run}")
        return found[0]

    def start_run(self, e, day, part, plant, qty, **order):
        """A run: the recipe's steps, still to do, and the parts it will take. order: the line it is made for."""
        bom = [b for b in self.ask(f"SELECT BOM, VERSION, FROM_DAY FROM BOMS WHERE PART = '{part}' AND PLANT = '{plant}'") if as_day(b[2]) <= day]
        if not bom:
            raise Refused(f"There is no recipe for {part} in plant {plant}")
        bom, version, _from = max(bom, key=lambda b: int(b[1]))
        parts = self.ask(f"SELECT LINE, PART, QTY, OFFCUT, STEP FROM BOM_LINES WHERE BOM = '{bom}'")
        steps = self.ask(f"SELECT STEP, ERG FROM BOM_STEPS WHERE BOM = '{bom}'")
        run = e.number("RUNS", "RUN", 1000001, width=12)
        e.add("RUNS", RUN=run, BOM=bom, QTY=float(qty), OPENED=d(day), START_DAY=d(day), DUE_DAY=d(self.cal.add(day, self.co.MADE[part][3])), **order)
        for n, _erg in steps:
            e.add("RUN_STEPS", RUN=run, STEP=int(n))
        for n, p, q, offcut, step in parts:
            e.add("RUN_PARTS", RUN=run, LINE=int(n), PART=p, QTY=round(float(q) * (1 + float(offcut) / 100) * qty, 3), STEP=int(step))
        e.said.append(f"{self.traveler.capitalize()} {int(run)}, from recipe {bom} version {version}: "
                      + " -> ".join(erg for _n, erg in sorted(steps, key=lambda s: int(s[0]))))
        return run

    def work_run(self, day, run, minutes=None, person=None, lost=0):
        """The next step of one run."""
        qty, part, plant, _order = self.run_of(run)
        if not (todo := [s for s in self.steps(run) if s[5] is None]):
            raise Refused("Every step is done")
        return self.work_on(day, run, part, plant, float(qty), todo, minutes, person, lost)

    def work_on(self, day, run, part, plant, qty, todo, minutes=None, person=None, lost=0):
        """The first of a run's steps that are left, todo: parts in, hours reported, and at the last one, what it makes.
        lost: how many of what it makes were lost. They are counted at the last step."""
        step, erg, text, planned, makes, _report, cost_center, kind = todo[0]
        minutes = round(float(planned * qty if minutes is None else minutes), 3)
        if minutes <= 0:
            raise Refused("A step takes more than zero minutes")
        if lost and len(todo) > 1:
            raise Refused("What was lost is counted at the last step")
        if lost < 0 or lost != int(lost) or lost >= qty:
            raise Refused(f"{lost:g} of {qty:g} can't be lost")
        person, name = self.builder(day, run, plant, kind, cost_center, person)
        e, ref = Entry(self, day), dict(RUN=run)
        goods = [(p, q) for p, q, at in self.still_needed(run) if at == step]
        cost = 0.0
        if goods:
            number, values = e.move("USED", plant, goods, -1, RUN=run)
            lines = []
            for (p, q), v in zip(goods, values):
                lines += [dict(acct=PARTS_USED, amt=v, PART=p, PLANT=plant, QTY=q, **ref),
                          dict(acct=self.part(p, plant)["stock"], amt=-v, PART=p, PLANT=plant, QTY=-q)]
            e.enter("MOVE", 5000000001, number, lines)
            cost += sum(values)
        report, labor = e.number("RUN_STEPS", "REPORT", 1), money(minutes / 60 * self.co.LABOR_RATE)
        e.change("RUN_STEPS", {"DONE_DAY": literal(d(day)), "MINUTES": literal(minutes), "GOOD": literal(qty - lost), "SCRAP": literal(float(lost)),
                               "REPORT": literal(report)}, f"RUN = '{run}' AND STEP = {step} AND REPORT IS NULL")
        e.add("RUN_CREW", RUN=run, STEP=step, PERSON=person)
        e.enter("HOURS", 200000001, report, [dict(acct=HOURS_USED, amt=labor, PLANT=plant, **ref),
                                             dict(acct=HOURS_USED, amt=-labor, PLANT=plant, COSTCENTER=cost_center)])
        cost += labor
        e.said.append(f"{erg}: {text.lower()}, by {name}, labor {minutes / 60:.3g} h. "
                      + (f"Took in ${cost - labor:,.2f} of parts" if goods else "Took in no parts") + f". Hands on: {makes[0].lower() + makes[1:]}")
        if len(todo) == 1:
            self.finish(e, day, run, part, plant, qty, qty - lost, cost)
        return e.write()

    def builder(self, day, run, plant, kind, cost_center, person=None):
        """Who does a step: works in that plant, is trained for that kind of Erg, and never checks their own work."""
        able = {p: (name, home) for p, name, home, at, last, signed in self.ask(
            "SELECT p.PERSON, p.NAME, p.COSTCENTER, p.PLANT, p.LAST_DAY, k.SIGNED_OFF FROM PEOPLE AS p JOIN SKILLS AS k "
            f"ON k.PERSON = p.PERSON WHERE k.KIND = '{kind}'")
            if at == plant and as_day(signed) <= day and (last is None or as_day(last) >= day)}
        if kind == "CHECK":
            own = {p for p, k in self.ask("SELECT c.PERSON, e.KIND FROM RUN_CREW AS c JOIN RUNS AS r ON r.RUN = c.RUN JOIN BOM_STEPS AS b "
                                          f"ON b.BOM = r.BOM AND b.STEP = c.STEP JOIN ERGS AS e ON e.ERG = b.ERG WHERE c.RUN = '{run}'")
                   if k in self.may_not_check}
            if person in own:
                raise Refused("Nobody checks their own work")
            able = {p: v for p, v in able.items() if p not in own}
        if person and person not in able:
            raise Refused(f"{person} does not work here, or is not trained for this step")
        if not able:
            raise Refused("Nobody here is trained for this step")
        person = person or min(able, key=lambda p: (able[p][1] != cost_center, p))      # the Erg's own people first
        return person, able[person][0]

    def finish(self, e, day, run, part, plant, qty, good, cost):
        """The last step: the good ones go on the shelf at their planned cost, with what else came out, and the difference is booked."""
        ref = dict(RUN=run)
        before = self.ask(f"SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE RUN = '{run}' AND ACCOUNT IN ('{PARTS_USED}', '{HOURS_USED}')")[0][0]
        cost += float(before or 0)
        out = [(part, good), *((p, round(q * qty, 3)) for p, q in self.co.ALSO_MAKES.get(part, {}).items())]
        number, values = e.move("BUILT", plant, out, +1, RUN=run)
        e.enter("MOVE", 5000000001, number, [line for (p, q), value in zip(out, values) for line in (
            dict(acct=self.part(p, plant)["stock"], amt=value, PART=p, PLANT=plant, QTY=q, **ref),
            dict(acct=OUTPUT, amt=-value, PART=p, PLANT=plant, QTY=-q, **ref))])
        value = money(sum(values))
        off = round(money(cost) - value, 2)
        if off:
            e.enter("OFFPLAN", 100000001, run, [dict(acct=OFF_PLAN, amt=off, PART=part, PLANT=plant, **ref),
                                                dict(acct=OUTPUT, amt=-off, PART=part, PLANT=plant, **ref)])
        waiting = float(self.ask(f"SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE RUN = '{run}' AND ACCOUNT = '{UNFINISHED}'")[0][0] or 0)
        if waiting:     # it was open at a month end, and stood on the books as unfinished work
            e.enter("UNFINISHED", 100000001, run, [dict(acct=UNFINISHED, amt=-waiting, PART=part, PLANT=plant, **ref),
                                                   dict(acct=UNFINISHED_MOVED, amt=waiting, PART=part, PLANT=plant, **ref)])
        e.said.append(f"Finished: {self.what_came_out(e, day, run, out)}. It cost ${cost:,.2f}, planned ${value:,.2f}")

    def what_came_out(self, e, day, run, out):
        """What a finished run put on the shelf, in words: out is [(part, how many)], the main thing first. A company can add rows here."""
        return f"{out[0][1]:g} on the shelf"
