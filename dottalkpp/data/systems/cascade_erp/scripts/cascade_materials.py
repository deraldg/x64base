#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's material management: counting stock, adjusting it with a reason, putting goods in bins and lots, and holding a lot
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_materials_test.py
"""Cascade V2's material management. It works on the app's own copy, beside cascade_production.py. Where goods are is in cascade_places.py. The rules:

  COUNT       a count is of one warehouse: a line for each bin and lot with goods in it, and one for what is not put away. One count of a warehouse
              at a time. Goods may go on moving while it is open.
  COUNTED     somebody writes down how many there are of one line, or of something that is not on the list. It is compared with what the books say at
              that moment. A difference needs a reason. Counting a line again replaces what was written.
  FINISH      somebody else than who counted a difference approves it. The differences, and not the counted numbers, go on the shelf, so what moved
              after the counting stays right. Lines nobody counted stop it, unless the box for that is ticked: then they stay as they are.
  ADJUST      a change of one item outside a count: more or less, why, and who says so.
  PUT AWAY    goods that are in no bin and no lot get one or both. A new lot number makes the lot.
  MOVE        goods go to another bin of the same warehouse. Their lot goes with them.
  HOLD        nothing leaves from a lot that is on hold: no sale, no work order and no transfer. An adjustment still can. It says where the lot
              has gone already, through everything that was made of it, to the customers.

  THE BOOKS   FINISH and ADJUST post in the same commit as the stock, through GLPOST (cascade_erp_gl.dts), at standard cost:
                less than the books say     Stock Differences / Inventory
                more than the books say     Inventory / Stock Differences
              The accounts are rows of Posting_Rules, not in this file. A step dated in a closed month is refused, papers and all.
"""
from __future__ import annotations

from collections import defaultdict

from cascade_books import Step, typed
from cascade_places import SMALL, num, whole
from cascade_production import Shop
from cascade_purchasing import usd
from cascade_supply import as_day
from company_kit.steps import Refused


class Keeper(Shop):
    """Material management's steps, beside the others'."""
    T = [*Shop.T, "CASCADE_Stock_Counts", "CASCADE_Count_Lines", "CASCADE_Stock_Reasons"]

    # ---- reading
    def thing(self, item):
        found = self.ask(f"SELECT SKU, Standard_Cost, Item_Type FROM CASCADE_Items WHERE Item_ID = {item}")
        if not found:
            raise Refused(f"There is no item {item}")
        if found[0][2] == "SERVICE":
            raise Refused(f"{found[0][0]} is a service. It is on no shelf")
        return found[0][0], num(found[0][1])

    def bin_in(self, n, warehouse):
        found = self.ask(f"SELECT Bin_Code, Warehouse_ID, Active FROM CASCADE_Bins WHERE Bin_ID = {n}")
        if not found or not num(found[0][2]):
            raise Refused(f"There is no bin {n} in use")
        if whole(found[0][1]) != warehouse:
            raise Refused(f"Bin {found[0][0]} is in another warehouse")
        return found[0][0]

    def why(self, n):
        found = self.ask(f"SELECT Reason_Name FROM CASCADE_Stock_Reasons WHERE Reason_ID = {n} AND Active = 1")
        if not found:
            raise Refused("There is no such reason")
        return found[0][0]

    def on_shelf(self, warehouse):
        """({item: [stock row, on hand, last count]}, the places there, {item: how many are not put away})"""
        shelf = {whole(i): [whole(s), num(q), last or ""] for i, s, q, last in self.ask(f"SELECT Item_ID, Stock_ID, Qty_OnHand, Last_Count_Date FROM CASCADE_Stock_Levels WHERE Warehouse_ID = {warehouse}")}
        places, loose = self.places_of(f"WHERE p.Warehouse_ID = {warehouse}"), defaultdict(float)
        for i, row in shelf.items():
            loose[i] = row[1]
        for p in places:
            loose[p["item"]] = round(loose[p["item"]] - p["qty"], 6)
        return shelf, places, loose

    @staticmethod
    def spot(p):
        """A place, to be read."""
        return ", ".join([*([f"bin {p['bin_code']}"] if p["bin_code"] else []), *([f"lot {p['lot_no']}"] if p["lot_no"] else [])]) or "not put away"

    # ---- changing what the books say we have
    def shift(self, step, day, warehouse, goods, paper, ref=None):
        """goods: [(a place's item, bin and lot, how many more or less, reason, who)]. Changes the shelf, the place, and writes the movement and the trail.
        Returns what it is worth, in the money of the company whose warehouse it is."""
        firm = self.firm_at(warehouse)
        step.company = firm["id"]
        shelf, places, loose = self.on_shelf(warehouse)
        at, more, worth = {(p["item"], p["bin"], p["lot"]): p for p in places}, defaultdict(float), 0.0
        for p, diff, why, who in goods:
            sku, cost = self.thing(p["item"])
            cost = self.cost_in(cost, firm, day)
            key, place = (p["item"], p["bin"], p["lot"]), None
            if p["bin"] or p["lot"]:
                place = at.get(key)
            here = place["qty"] if place else 0.0 if p["bin"] or p["lot"] else loose[p["item"]]
            if here + diff < -SMALL:
                raise Refused(f"{sku}, {self.spot(place or dict(bin_code='', lot_no=''))}: {max(0.0, here):g} are there now, so {-diff:g} cannot go. Count it again")
            if place:
                step.change("Stock_Places", "Place_ID", place["id"], Qty_Here=(place["qty"], round(place["qty"] + diff, 6)))
            elif p["bin"] or p["lot"]:
                step.add("Stock_Places", Item_ID=p["item"], Warehouse_ID=warehouse, Bin_ID=p["bin"], Lot_ID=p["lot"], Qty_Here=diff)
            more[p["item"]] += diff
            worth += round(abs(diff) * cost + 1e-9, 2) * (1 if diff > 0 else -1)
            step.add("Inventory_Movements", Item_ID=p["item"], Warehouse_ID=warehouse, Movement_Type="ADJUST", Qty=diff, Unit_Cost=cost, Reference_Type=paper, Reference_ID=ref, Movement_Date=str(day), Created_By=who)
            step.add("Stock_Trail", **self.track(dict(p, wh=warehouse), diff, cost, day, "COUNTED" if paper == "CT" else "ADJUSTED", paper, ref, why, who))
        for i, diff in more.items():
            if i in shelf:
                if (now := round(shelf[i][1] + diff, 6)) < -SMALL:
                    raise Refused(f"{self.thing(i)[0]}: the warehouse has {shelf[i][1]:g}, so {-diff:g} cannot go")
                step.change("Stock_Levels", "Stock_ID", shelf[i][0], Qty_OnHand=(shelf[i][1], now))
            else:
                step.add("Stock_Levels", Item_ID=i, Warehouse_ID=warehouse, Qty_OnHand=round(diff, 6), Qty_Committed=0, Qty_OnOrder=0)
        step.placed = True
        return round(worth, 2)

    # ---- a count
    def count(self, warehouse, day):
        name = self.places(warehouse)[warehouse][1]
        self.dated(day)
        if found := self.ask(f"SELECT Count_Number FROM CASCADE_Stock_Counts WHERE Warehouse_ID = {warehouse} AND Status = 'COUNTING'"):
            raise Refused(f"{name} is being counted already, in {found[0][0]}. Finish that first")
        _shelf, places, loose = self.on_shelf(warehouse)
        services = {whole(i) for i, in self.ask("SELECT Item_ID FROM CASCADE_Items WHERE Item_Type = 'SERVICE'")}
        lines = [(p["item"], p["bin"], p["lot"], p["qty"]) for p in sorted(places, key=lambda p: (p["bin_code"] or "~", p["item"], p["lot_no"])) if p["qty"] > SMALL]
        lines += [(i, None, None, q) for i, q in sorted(loose.items()) if q > SMALL and i not in services]
        if not lines:
            raise Refused(f"The books say that nothing is in {name}. What you find there goes in with Adjust stock")
        no = self.number("Stock_Counts", "Count_Number", "CT", day)
        self.write(("Stock_Counts", "Count_ID", dict(Count_Number=no, Warehouse_ID=warehouse, Count_Date=str(day), Status="COUNTING"), "Count_Number",
                    lambda n: self.rows("Count_Lines", [dict(Count_ID=n, Item_ID=i, Bin_ID=b, Lot_ID=lot, Qty_Expected=q, Qty_Counted=0) for i, b, lot, q in lines])))
        return [f"Count {no} of {name}: {len(lines)} lines to count", "Write down each line, and then finish the count"]

    def counting(self, n):
        found = self.ask(f"SELECT Count_Number, Warehouse_ID, Count_Date, Status FROM CASCADE_Stock_Counts WHERE Count_ID = {n}")
        if not found:
            raise Refused(f"There is no count {n}")
        no, warehouse, day, state = found[0]
        if state != "COUNTING":
            raise Refused(f"Count {no} is {state}")
        lines = [dict(id=whole(r[0]), item=whole(r[1]), bin=whole(r[2]) or None, lot=whole(r[3]) or None, was=num(r[4]), found=num(r[5]), day=r[6] or "", who=whole(r[7]) or None, why=whole(r[8]) or None) for r in self.ask(
            f"SELECT Count_Line_ID, Item_ID, Bin_ID, Lot_ID, Qty_Expected, Qty_Counted, Counted_Date, Employee_ID, Reason_ID FROM CASCADE_Count_Lines WHERE Count_ID = {n} ORDER BY Count_Line_ID")]
        return no, whole(warehouse), as_day(day), lines

    def counted(self, count, line, item, place, qty, who, why=None, day=None):
        """How many there are of a line of the count, or of an item that is not on its list, in a bin or in none."""
        no, warehouse, began, lines = self.counting(count)
        if (line is None) == (item is None):
            raise Refused("Say which line you counted, or what you found that is not on the list, and not both")
        day, name = self.dated(day or began), self.person(who, "Whoever counted")
        self.note(no)
        if day < began:
            raise Refused(f"It cannot be counted on {day}, before the count began on {began}")
        if not 0 <= qty < 1e9:
            raise Refused("How many are there? 0 or more")
        if line is not None:
            if place is not None:
                raise Refused("The line says which bin. Leave the bin empty")
            at = next((x for x in lines if x["id"] == line), None)
            if at is None:
                raise Refused(f"That line is not of count {no}")
        else:
            if place is not None:
                self.bin_in(place, warehouse)
            at = next((x for x in lines if (x["item"], x["bin"], x["lot"]) == (item, place, None)), dict(id=None, item=item, bin=place, lot=None))
        sku, _cost = self.thing(at["item"])
        _shelf, places, loose = self.on_shelf(warehouse)
        here = next((p["qty"] for p in places if (p["item"], p["bin"], p["lot"]) == (at["item"], at["bin"], at["lot"])), 0.0) if at["bin"] or at["lot"] else loose[at["item"]]
        diff = round(qty - here, 6)
        if abs(diff) > SMALL:
            if why is None:
                raise Refused(f"The books say {here:g} of {sku}, and you counted {qty:g}. Count again, or say why")
            reason = self.why(why)
        else:
            why = None
        if at["id"] is None:
            todo = self.rows("Count_Lines", [dict(Count_ID=count, Item_ID=item, Bin_ID=place, Qty_Expected=here, Qty_Counted=qty, Counted_Date=str(day), Employee_ID=who, Reason_ID=why)])
        else:
            todo = [(f"UPDATE CASCADE_Count_Lines SET Qty_Expected = {here!r}, Qty_Counted = {qty!r}, Counted_Date = '{day}', Employee_ID = {who}, Reason_ID = {why or 0} WHERE Count_Line_ID = {at['id']}", 1)]
        self.data.write(todo)
        left = sum(not x["day"] and x["id"] != at["id"] for x in lines)
        return [f"{no}: {name} counted {qty:g} of {sku}", f"{abs(diff):g} {'more' if diff > 0 else 'fewer'} than the books say: {reason}" if why else "As the books say",
                f"{left} lines still to count" if left else "Every line is counted. Somebody can finish the count"]

    def finish(self, count, who, leave=False, day=None):
        no, warehouse, began, lines = self.counting(count)
        name, done = self.person(who, "Whoever approves it"), [x for x in lines if x["day"]]
        day = self.dated(day or max([began, *(as_day(x["day"]) for x in done)]))
        if late := [x for x in done if as_day(x["day"]) > day] or day < began:
            raise Refused(f"It cannot be finished on {day}, before " + ("it began" if late is True else "all of it was counted"))
        if len(done) < len(lines) and not leave:
            raise Refused(f"{len(lines) - len(done)} of its {len(lines)} lines are not counted. Tick \"Leave out what was not counted\" if they can stay as they are")
        step = Step()
        if not done:
            step.change("Stock_Counts", "Count_ID", count, Status=("COUNTING", "CANCELLED"))
            self.post_all(step, day, "MATERIALS", "SD", f"Count {no}", [])
            return [f"Nothing was counted, so {no} is cancelled. No stock has changed"]
        wrong = [(x, round(x["found"] - x["was"], 6)) for x in done if abs(x["found"] - x["was"]) > SMALL]
        if any(x["who"] == who for x, _d in wrong):
            raise Refused(f"{name} counted one of the differences, so somebody else must approve them")
        shelf = self.on_shelf(warehouse)[0]
        worth = self.shift(step, day, warehouse, [(x, d, x["why"], x["who"]) for x, d in wrong], "CT", count)
        if wrong:
            self.two_people(["COUNTED"], no, "wrote down lines of this count", "DIFFERENCE", day)
        self.allowed("DIFFERENCE", day, [("", sum(abs(d) * self.thing(x["item"])[1] for x, d in wrong), self.firm()["money"])], no)
        rest = {x["item"] for x in lines if not x["day"]}
        for i in {x["item"] for x in done} - rest:      # V1's column for it
            if i in shelf and shelf[i][2] < str(day):
                mine = next((s for s in step.sets if s[0] == "Stock_Levels" and s[2] == shelf[i][0]), None)
                if mine:
                    mine[3]["Last_Count_Date"] = (shelf[i][2], str(day))
                else:
                    step.change("Stock_Levels", "Stock_ID", shelf[i][0], Last_Count_Date=(shelf[i][2], str(day)))
        step.change("Stock_Counts", "Count_ID", count, Status=("COUNTING", "DONE"))
        books = self.post_all(step, day, "MATERIALS", "SD", f"Count {no}", [("STOCK", worth), ("DIFFERENCE", -worth)])
        said = [f"Count {no}, approved by {name}: {len(done)} lines counted, {len(wrong)} with a difference", *(f"  {d:+g} of {self.thing(x['item'])[0]}: {self.why_was(x['why'])}" for x, d in wrong)]
        if len(done) < len(lines):
            said.append(f"{len(lines) - len(done)} lines were not counted and stay as they are")
        return [*said, *books]

    def why_was(self, n):
        found = self.ask(f"SELECT Reason_Name FROM CASCADE_Stock_Reasons WHERE Reason_ID = {n or 0}")
        return found[0][0] if found else "no reason"

    # ---- one item, outside a count
    def adjust(self, item, warehouse, place, change, why, who, day):
        (sku, cost), name, reason = self.thing(item), self.person(who, "Whoever says so"), self.why(why)
        where = self.places(warehouse)
        self.dated(day)
        if warehouse is None and place is not None:      # the bin or the lot says where
            warehouse = next((p["wh"] for p in self.places_of(f"WHERE p.Place_ID = {place}")), None)
        warehouse = warehouse or next((w for w, (code, _n) in where.items() if code == "MAIN"), None)
        if warehouse is None:
            raise Refused("Say which warehouse")
        if not SMALL < abs(change) < 1e9:
            raise Refused("How many more or less? It cannot be 0")
        if place is not None:
            found = [p for p in self.places_of(f"WHERE p.Place_ID = {place}") if p["item"] == item and p["wh"] == warehouse]
            if not found:
                raise Refused(f"No {sku} is in that bin or lot of {where[warehouse][1]}")
            at = found[0]
        else:
            at = dict(item=item, bin=None, lot=None, bin_code="", lot_no="")
            _shelf, places, loose = self.on_shelf(warehouse)
            some = [p for p in places if p["item"] == item and p["qty"] > SMALL]
            if change < 0 and loose[item] + change < -SMALL and some:
                raise Refused(f"{max(0.0, loose[item]):g} of {sku} are not put away. Say which bin or lot the others are gone from: " + "; ".join(f"{self.spot(p)} has {p['qty']:g}" for p in some))
        step = Step()
        self.allowed("DIFFERENCE", day, [(f"I{item}", abs(change) * cost, self.firm()["money"])], sku)
        worth = self.shift(step, day, warehouse, [(at, change, why, who)], "AJ")
        books = self.post_all(step, day, "MATERIALS", "SD", f"Adjusted {sku}", [("STOCK", worth), ("DIFFERENCE", -worth)])
        return [f"{abs(change):g} {'more' if change > 0 else 'fewer'} of {sku} in {where[warehouse][1]}, {self.spot(at)}", f"{reason}, says {name}", *books]

    # ---- bins and lots
    def put_away(self, item, warehouse, qty, place, lot, number, made, expires, day):
        sku, cost = self.thing(item)
        where = self.places(warehouse)
        warehouse = warehouse or next((w for w, (code, _n) in where.items() if code == "MAIN"), None)
        if warehouse is None:
            raise Refused("Say which warehouse")
        self.dated(day)
        loose, number = max(0.0, self.on_shelf(warehouse)[2][item]), typed(number.strip(), "A lot number")
        qty = loose if qty is None else qty
        if loose <= SMALL:
            raise Refused(f"All of {sku} in {where[warehouse][1]} is put away")
        if not SMALL < qty <= loose + SMALL:
            raise Refused(f"{loose:g} of {sku} are not put away in {where[warehouse][1]}, not {qty:g}")
        if lot is not None and number:
            raise Refused("Choose a lot we have, or write the number of a new one, and not both")
        if (made or expires) and not number:
            raise Refused("Those days go with the number of a new lot")
        if place is None and lot is None and not number:
            raise Refused("Say which bin, which lot, or both")
        if made and expires and expires < made:
            raise Refused(f"It cannot expire on {expires}, before it was made on {made}")
        code = self.bin_in(place, warehouse) if place is not None else ""
        if lot is not None:
            found = self.ask(f"SELECT Item_ID, Lot_Number FROM CASCADE_Lots WHERE Lot_ID = {lot} AND Status <> 'DRAFT'")
            if not found or whole(found[0][0]) != item:
                raise Refused(f"That lot is not of {sku}")
        rest = lambda n: self.into([(dict(item=item, wh=warehouse, bin=place, lot=n), qty, cost)], day, "PUT AWAY")  # noqa: E731
        if number:
            if len(number) > 24:
                raise Refused("A lot number can be 24 letters long")
            if had := [no for no, in self.ask(f"SELECT Lot_Number FROM CASCADE_Lots WHERE Item_ID = {item}") if (no or "").upper() == number.upper()]:
                raise Refused(f"{sku} has a lot {had[0]} already. Choose it under Lot")
            self.write(("Lots", "Lot_ID", dict(Lot_Number=number, Item_ID=item, Made_Date=str(made) if made else None, Expiry_Date=str(expires) if expires else None, Status="GOOD"), "Lot_Number", rest))
        else:
            self.data.write(rest(lot))
        said = [f"{qty:g} of {sku} put away in {where[warehouse][1]}, " + self.spot(dict(bin_code=code, lot_no=number or (found[0][1] if lot is not None else "")))]
        if expires and expires < day:
            said.append(f"That lot expired on {expires}, so nothing will be taken from it")
        return [*said, f"{loose - qty:g} are still not put away" if loose - qty > SMALL else "All of it is put away"]

    def move(self, place, to, qty, day):
        found = self.places_of(f"WHERE p.Place_ID = {place}")
        if not found:
            raise Refused("Nothing is there")
        at = found[0]
        sku, cost = self.thing(at["item"])
        self.dated(day)
        qty, code = at["qty"] if qty is None else qty, self.bin_in(to, at["wh"])
        if to == at["bin"]:
            raise Refused(f"They are in bin {code} already")
        if at["qty"] <= SMALL or not SMALL < qty <= at["qty"] + SMALL:
            raise Refused(f"{at['qty']:g} of {sku} are there, not {qty:g}")
        self.data.write([(f"UPDATE CASCADE_Stock_Places SET Qty_Here = {round(at['qty'] - qty, 6)!r} WHERE Place_ID = {place}", 1),
                         *self.rows("Stock_Trail", [self.track(at, -qty, cost, day, "MOVED")]), *self.into([(dict(at, bin=to), qty, cost)], day, "MOVED")])
        return [f"{qty:g} of {sku}: from {self.spot(at)} to {self.spot(dict(at, bin_code=code))}"]

    def hold(self, lot, release=False):
        found = self.ask(f"SELECT l.Lot_Number, l.Status, i.SKU FROM CASCADE_Lots l JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE l.Lot_ID = {lot} AND l.Status <> 'DRAFT'")
        if not found:
            raise Refused("There is no such lot")
        (no, state, sku), new = found[0], "GOOD" if release else "HOLD"
        if state == new:
            raise Refused(f"Lot {no} is {'not on hold' if release else 'on hold already'}")
        self.dated(None)                    # so that a form that is only tried says so
        self.data.write([(f"UPDATE CASCADE_Lots SET Status = '{new}' WHERE Lot_ID = {lot}", 1)])
        there = sum(p["qty"] for p in self.places_of(f"WHERE p.Lot_ID = {lot}"))
        gone = self.went(lot)
        return [f"Lot {no} of {sku} is {'good again' if release else 'on hold'}: {there:g} of it are here", *(["Where the rest went:", *gone, "What was made of it is not on hold by itself"] if gone and not release else [])]
