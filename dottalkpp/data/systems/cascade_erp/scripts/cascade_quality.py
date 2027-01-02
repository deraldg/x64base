#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's quality: tests that goods have to pass before they leave, faults, who decides about them, and what is done so that they do not come again
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: cascade_rights.py; systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_quality_test.py
"""Cascade V2's quality. It works on the app's own copy. That goods wait is in cascade_places.py, so every module keeps to it. The rules:

  A TEST      is of one item, with the least and the most that may be measured, and a moment: INCOMING when goods come in, FINAL when we made them, AUDIT
              for a look in between. When each lot has to pass it, what comes in or is made waits: it is on the shelf and in the books, and nothing of it leaves.
  TESTED      somebody writes down what they measured, and not whether it is good: the limits say that. The last test that a lot waited for lets it go, in the
              same commit. One that passed is looked at too: near a limit, or the third in a row on its way to one.
  A FAULT     is opened by a test that failed, by goods from a customer that went to the quality hold, or by anybody who sees one. A fault of a lot holds all of
              it at once, and says where the rest of it has gone. A second try does not make a failed test good.
  DECIDE      somebody else than who found it says what happens, up to their limit at standard cost: USE them as they are, SCRAP all or some (the others are
              good then), send them BACK to the vendor, TEST again, which forgets the results before, or NONE, when none are here.
  FOLLOW UP   is what somebody does by a day, so that it does not happen again. Nobody says whether it helped: the same fault of the same item after that day
              says that it did not.

  THE BOOKS   only scrap posts, in the same commit, through GLPOST (cascade_erp_gl.dts): Materials Expense / Inventory, at standard cost.
              The accounts are rows of Posting_Rules, not in this file.
"""
from __future__ import annotations

from collections import defaultdict

from cascade_books import Step, typed, write_step
from cascade_places import SMALL, num, whole
from cascade_quotes import Quoter
from cascade_supply import HOLD, as_day, literal
from company_kit.steps import Refused

WHENS = {"INCOMING": "when they come in", "FINAL": "when they are made", "AUDIT": "now and then"}
NEAR = 0.1                                  # of the way between the limits: this near to one is worth a word


class Tester(Quoter):
    """Quality's steps, beside the others'."""
    T = [*Quoter.T, "CASCADE_Follow_Ups"]

    # ---- reading
    def test_of(self, n):
        found = self.ask(f"SELECT t.Test_Name, t.Test_Type, t.Item_ID, t.Min_Value, t.Max_Value, t.UOM, t.Must_Pass, i.SKU FROM CASCADE_Quality_Tests t JOIN CASCADE_Items i ON i.Item_ID = t.Item_ID WHERE t.Test_ID = {n}")
        if not found:
            raise Refused("There is no such test")
        name, when, item, least, most, unit, must, sku = found[0]
        return dict(id=n, name=name, when=when, item=whole(item), least=num(least), most=num(most), unit=unit or "", must=bool(num(must)), sku=sku)

    def lot_of(self, n):
        """A lot, with where it came from: what it was made or bought by, when a step said so."""
        found = self.ask(f"SELECT l.Lot_Number, l.Status, l.Item_ID, l.Made_Date, i.SKU, i.Standard_Cost FROM CASCADE_Lots l JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE l.Lot_ID = {n} AND l.Status <> 'DRAFT'")
        if not found:
            raise Refused("There is no such lot")
        no, state, item, made, sku, cost = found[0]
        came = self.ask(f"SELECT What, Reference_Type, Reference_ID, Trail_ID FROM CASCADE_Stock_Trail WHERE Lot_ID = {n} AND What IN ('MADE', 'CAME IN') ORDER BY Trail_ID")
        when, paper, ref = ({"MADE": "FINAL"}.get(came[0][0], "INCOMING"), came[0][1], whole(came[0][2])) if came else (None, "ITEM", whole(item))
        return dict(id=n, no=no, state=state, item=whole(item), made=made or "", sku=sku, cost=num(cost), when=when, paper=paper, ref=ref)

    def lot_results(self, lot):
        """{test: [PASS or FAIL]} of a lot, but for those from before it was decided to test again"""
        out = defaultdict(list)
        for test, said in self.ask(f"SELECT Test_ID, Pass_Fail FROM CASCADE_Quality_Results WHERE Lot_ID = {lot} AND Counts = 1"):
            out[whole(test)].append(said)
        return out

    def still_to_pass(self, lot, now=None):
        """The names of the tests a lot has no result of yet. now: one that gets its result in this step."""
        had = self.lot_results(lot["id"])
        return [name for n, name in self.must_pass(lot["item"], lot["when"]) if n not in had and n != now] if lot["when"] else []

    def here(self, item, lot=None, warehouse=None, loose=False):
        """Places with goods of an item: of a lot, or in a warehouse. loose: what is in no bin and no lot there too."""
        found = [p for p in self.places_of(f"WHERE p.Item_ID = {item}") if p["qty"] > SMALL and lot in (None, p["lot"]) and warehouse in (None, p["wh"])]
        if loose:
            there = sum(num(q) for q, in self.ask(f"SELECT Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item} AND Warehouse_ID = {warehouse}"))
            if (rest := round(there - sum(p["qty"] for p in found), 6)) > SMALL:
                found.append(dict(id=None, item=item, wh=warehouse, bin=None, lot=None, qty=rest, bin_code="", lot_no=""))
        return found

    def same_before(self, item, kind, test, day, but=""):
        """Earlier faults of the same kind of an item, and what was done about them that did not help."""
        had = self.ask(f"SELECT Fault_ID, Fault_Number FROM CASCADE_Faults WHERE Item_ID = {item} AND Fault_Kind_ID = {kind} AND Test_ID = {test} AND Found_Date <= '{day}' AND Fault_Number <> '{but}' ORDER BY Fault_ID")
        if not had:
            return []
        names = {whole(n): no for n, no in had}
        done = [(names[whole(f)], what, when) for f, what, when in self.ask(f"SELECT Fault_ID, What_To_Do, Done_Date FROM CASCADE_Follow_Ups WHERE Done_Date > '' AND Done_Date < '{day}' ORDER BY Follow_Up_ID") if whole(f) in names]
        return [f"It is not the first of this kind: {', '.join(names.values())}", *(f"  after {no}, this was done on {when}, and it did not help: {what}" for no, what, when in done)]

    # ---- what has to be tested
    def plan_test(self, test, item, name, when, least, most, unit, must):
        self.dated(None)
        name, unit, when = typed(name.strip(), "The name of a test"), typed(unit.strip(), "The unit"), when.strip().upper()
        if len(name) > 40 or len(unit) > 10:
            raise Refused("The name can be 40 letters long, and the unit 10")
        old = self.test_of(test) if test is not None else None
        if old and item not in (None, old["item"]):
            raise Refused(f"That test is of {old['sku']}. For another item, write a new one")
        if not old and (item is None or not name or not when or least is None or most is None):
            raise Refused("A new test needs an item, a name, when it is done, and the least and the most that is good")
        if not old:
            self.thing(item)
        now = old or dict(item=item, name="", when="", least=0.0, most=0.0, unit="")
        name, when, unit, least, most = name or now["name"], when or now["when"], unit or now["unit"], now["least"] if least is None else least, now["most"] if most is None else most
        if when not in WHENS:
            raise Refused("A test is INCOMING, FINAL or AUDIT")
        if when == "AUDIT" and must:
            raise Refused("A look now and then holds no goods. Choose INCOMING or FINAL when each lot has to pass")
        if not least <= most:
            raise Refused(f"The least, {least:g}, is more than the most, {most:g}")
        sku, item = self.thing(now["item"])[0], now["item"]
        if [n for n, in self.ask(f"SELECT Test_ID FROM CASCADE_Quality_Tests WHERE Item_ID = {item} AND Test_Name = {literal(name)}") if whole(n) != test]:
            raise Refused(f"{sku} has a test \"{name}\" already. Choose it above to change it")
        if old and old["must"] and not (must and when == old["when"]):       # a lot that waits for it only would wait for ever
            for n, in self.ask(f"SELECT Lot_ID FROM CASCADE_Lots WHERE Item_ID = {item} AND Status = 'TEST' ORDER BY Lot_ID"):
                if old["name"] in self.still_to_pass(lot := self.lot_of(whole(n))):
                    raise Refused(f"Lot {lot['no']} still waits for this test. Write down its result first")
        row = dict(Test_Name=name, Test_Type=when, Item_ID=item, Min_Value=float(least), Max_Value=float(most), UOM=unit, Must_Pass=int(must))
        self.data.write([(f"UPDATE CASCADE_Quality_Tests SET {', '.join(f'{f} = {literal(v)}' for f, v in row.items())} WHERE Test_ID = {test}", 1)] if old else self.rows("Quality_Tests", [row]))
        return [f"{sku}, {name}: {least:g} to {most:g} {unit}".rstrip() + f", {WHENS[when]}", f"Each lot waits from now on until it has passed. What is on the shelves already does not" if must else "No goods wait for it"]

    # ---- a result
    def on_its_way(self, t, value, day):
        """A word about a test that passed, and may not the next time."""
        wide = t["most"] - t["least"]
        said = [f"That is near the limit of {near:g}" for near in (t["least"], t["most"]) if wide > 0 and abs(value - near) <= NEAR * wide and not t["least"] == 0 == near][:1]
        before = [num(v) for v, _d, _n in self.ask(f"SELECT Measured_Value, Test_Date, Result_ID FROM CASCADE_Quality_Results WHERE Test_ID = {t['id']} AND Test_Date <= '{day}' ORDER BY Test_Date DESC, Result_ID DESC")[:2]]
        if len(before) == 2:
            a, b = before[1], before[0]
            if (a < b < value or a > b > value) and not t["least"] <= value + (value - a) / 2 <= t["most"]:
                said.append(f"Look at how they are made: the last three were {a:g}, {b:g} and {value:g}, and if that goes on the next one fails")
        return said

    def tested(self, lot, test, value, who, notes, day):
        t, name, day, notes = self.test_of(test), self.person(who, "Whoever tested"), self.dated(day), typed(notes.strip(), "The note")
        if len(notes) > 60:
            raise Refused("The note can be 60 letters long")
        step, unit = Step(), f" {t['unit']}" if t["unit"] else ""
        good = t["least"] <= value <= t["most"]
        said = [f"{t['sku']}, {t['name']}: {value:g}{unit}. It has to be {t['least']:g} to {t['most']:g}, so it {'passed' if good else 'FAILED'}"]
        at, fault, paper, ref = None, "", "ITEM", t["item"]
        if lot is not None:
            at = self.lot_of(lot)
            if at["item"] != t["item"]:
                raise Refused(f"Lot {at['no']} is of {at['sku']}, and that test is of {t['sku']}")
            if at["state"] in ("SCRAPPED", "BACK"):
                raise Refused(f"Lot {at['no']} {'was scrapped' if at['state'] == 'SCRAPPED' else 'is to go back to the vendor'}")
            if at["made"] and day < as_day(at["made"]):
                raise Refused(f"It cannot be tested on {day}, before the lot was there on {at['made']}")
            fault, paper, ref = self.open_faults().get(lot, ""), at["paper"], at["ref"]
            if "FAIL" in self.lot_results(lot).get(test, ()):
                raise Refused(f"Lot {at['no']} failed this test already. " + (f"Somebody has to decide about fault {fault}. They can say that it is tested again" if fault else "Somebody decided what happens with it"))
        elif t["must"]:
            raise Refused(f"Each lot has to pass this test, so say which lot of {t['sku']}")
        step.add("Quality_Results", Test_ID=test, Reference_Type=paper, Reference_ID=ref, Test_Date=str(day), Measured_Value=value, Pass_Fail="PASS" if good else "FAIL", Inspector_ID=who, Notes=notes, Lot_ID=lot or 0, Counts=1)
        if good:
            said += self.on_its_way(t, value, day)
            if at and at["state"] == "TEST" and not fault:
                if left := self.still_to_pass(at, test):
                    said.append(f"Lot {at['no']} still has to pass: {', '.join(left)}")
                else:
                    step.change("Lots", "Lot_ID", lot, Status=("TEST", "GOOD"))
                    said.append(f"Lot {at['no']} has passed all it has to, and can leave")
        elif fault:
            said.append(f"Lot {at['no']} has an open fault already, {fault}")
        else:
            many = sum(p["qty"] for p in self.here(at["item"], lot)) if at else 0.0
            fault = self.new_fault(step, "TEST", t["item"], many, f"{t['name']}: {value:g}{unit}", day, who, lot, None, test)
            kind = self.kind("TEST")[0]
            said += [f"Fault {fault} is open. " + (f"Nothing of lot {at['no']} leaves until somebody else decides: {many:g} of it are here" if at else "No goods are held for it, as no lot was named"), *self.gone(lot), *self.same_before(t["item"], kind, test, day, fault)]
        self.note(fault if not good else at["no"] if at else "", note=f"{t['name']}: {value:g}{unit}, {'passed' if good else 'failed'}")
        write_step(self.data, step, day)
        return [said[0], f"Tested by {name}", *said[1:]]

    def gone(self, lot):
        went = self.went(lot) if lot else []
        return ["Where the rest of it went:", *went] if went else []

    # ---- a fault
    def kind(self, code=None, n=None):
        found = self.ask(f"SELECT Fault_Kind_ID, Kind_Code, Kind_Name, Active FROM CASCADE_Fault_Kinds WHERE " + (f"Kind_Code = '{code}'" if code else f"Fault_Kind_ID = {n}"))
        if not found or not num(found[0][3]):
            raise Refused("There is no such kind of fault")
        return whole(found[0][0]), found[0][1], found[0][2]

    def in_hold(self, item, lot, warehouse):
        """Goods in a quality hold that no open fault is about yet: how many"""
        mine = sum(p["qty"] for p in self.here(item, lot, warehouse, loose=lot is None))
        return round(mine - sum(num(q) for q, of in self.ask(f"SELECT Qty_Affected, Lot_ID FROM CASCADE_Faults WHERE Status = 'OPEN' AND Item_ID = {item} AND Warehouse_ID = {warehouse}") if lot is None or whole(of) == lot), 6)

    def fault(self, item, lot, held, qty, kind, what, day, who):
        kind, code, called = self.kind(n=kind)
        what, day, name = typed(what.strip(), "What is wrong"), self.dated(day), self.person(who, "Whoever found it")
        if not 1 <= len(what) <= 60:
            raise Refused("Say what is wrong, in 1 to 60 letters")
        at = self.lot_of(lot) if lot is not None else None
        if at and item not in (None, at["item"]):
            raise Refused(f"Lot {at['no']} is of {at['sku']}, and not of what you chose")
        item = at["item"] if at else item
        if item is None:
            raise Refused("Say which item it is, or which lot")
        sku, there, step = self.thing(item)[0], None, Step()
        if qty is not None and not 0 < qty < 1e9:
            raise Refused("How many are there? More than 0")
        if held:
            whose = self.firms_of()
            there = next((w for w, (code, _n) in sorted(self.places().items()) if code == HOLD and whose[w] == self.firm()["id"]), None)
            free = self.in_hold(item, lot, there) if there else 0.0
            many = free if qty is None else qty
            if not SMALL < many <= free + SMALL:
                raise Refused(f"{max(0.0, free):g} of {sku} are in the quality hold and have no open fault yet" + (f", not {many:g}" if free > SMALL else ""))
        elif at:
            if old := self.open_faults().get(lot):
                raise Refused(f"Lot {at['no']} has an open fault already, {old}")
            if at["state"] in ("SCRAPPED", "BACK"):
                raise Refused(f"Somebody decided about lot {at['no']} already: it {'was scrapped' if at['state'] == 'SCRAPPED' else 'goes back to the vendor'}")
            many = qty or sum(p["qty"] for p in self.here(item, lot))
        else:
            many = qty or 0.0
        if at and at["made"] and day < as_day(at["made"]):
            raise Refused(f"It cannot be of {day}, before the lot was there on {at['made']}")
        no = self.new_fault(step, code, item, many, what, day, who, lot, there)
        self.note(no)
        write_step(self.data, step, day)
        said = [f"Fault {no}: {sku}" + (f", lot {at['no']}" if at else "") + f". {called}", what, f"Found by {name}"]
        if held:
            said.append(f"{many:g} stay in the quality hold until somebody else decides")
        elif at:
            said += [f"Nothing of lot {at['no']} leaves from now on, until somebody else decides: {sum(p['qty'] for p in self.here(item, lot)):g} of it are here", *self.gone(lot)]
        else:
            said.append("No goods are held for it. When they are of a lot, or in the quality hold, say so, and they are")
        return [*said, *self.same_before(item, kind, 0, day, no)]

    def fault_of(self, n):
        found = self.ask(f"SELECT f.Fault_Number, f.Item_ID, f.Lot_ID, f.Warehouse_ID, f.Qty_Affected, f.Found_Date, f.Employee_ID, f.Status, f.Description, i.SKU, i.Standard_Cost, f.Fault_Kind_ID, f.Test_ID FROM CASCADE_Faults f JOIN CASCADE_Items i ON i.Item_ID = f.Item_ID WHERE f.Fault_ID = {n}")
        if not found:
            raise Refused(f"There is no fault {n}")
        no, item, lot, there, many, day, who, state, what, sku, cost, kind, test = found[0]
        return dict(id=n, no=no, item=whole(item), lot=whole(lot) or None, wh=whole(there) or None, qty=num(many), day=as_day(day), who=whole(who), state=state, what=what, sku=sku, cost=num(cost), kind=whole(kind), test=whole(test) or 0)

    def about(self, f):
        """(the goods a fault is about that are here now, how many of them it is about)"""
        if f["wh"]:
            spots = self.here(f["item"], f["lot"], f["wh"], loose=f["lot"] is None)
            return spots, round(min(f["qty"], sum(p["qty"] for p in spots)), 6)
        spots = self.here(f["item"], f["lot"]) if f["lot"] else []
        return spots, round(sum(p["qty"] for p in spots), 6)

    def decide(self, fault, what, qty, day, who):
        f, what, name = self.fault_of(fault), what.strip().upper(), self.person(who, "Whoever decides")
        if f["state"] != "OPEN":
            raise Refused(f"Somebody decided about {f['no']} already")
        day = self.dated(day)
        if day < f["day"]:
            raise Refused(f"It cannot be decided on {day}, before it was found on {f['day']}")
        if who == f["who"]:
            raise Refused(f"{name} found this fault, so somebody else must decide")
        self.two_people(["FAULT", "TESTED", "BACK"], f["no"], "wrote this fault down", "FAULTS", day)
        (spots, many), at = self.about(f), self.lot_of(f["lot"]) if f["lot"] else None
        whole_lot, which = at is not None and not f["wh"], f"lot {at['no']} of {f['sku']}" if at else f["sku"]
        if what not in ("USE", "SCRAP", "BACK", "TEST", "NONE"):
            raise Refused("Say what happens: USE, SCRAP, BACK, TEST or NONE")
        if what == "NONE" and many > SMALL:
            raise Refused(f"{many:g} of {which} are here. Say what happens with them")
        if what != "NONE" and many <= SMALL:
            raise Refused(f"No goods are here for {f['no']}. Choose \"None are here\"")
        if qty is not None and what != "SCRAP":
            raise Refused("How many is only for scrap. The others are good then")
        self.allowed("FAULTS", day, [(f"I{f['item']}", many * f["cost"], self.firm()["money"])], f["no"])
        step, state, amounts, lost, worth = Step(), None, [], 0.0, 0.0
        said = [f"Fault {f['no']}, {which}: {f['what']}"]
        good = lambda: "TEST" if self.still_to_pass(at) else "HOLD" if at["state"] == "HOLD" else "GOOD"  # noqa: E731
        if what == "SCRAP":
            lost = many if qty is None else qty
            if not SMALL < lost <= many + SMALL:
                raise Refused(f"{many:g} of {which} are here, not {lost:g}")
            firm = self.owner_of(spots, f["no"])
            step.company = firm["id"]
            cost = self.cost_in(f["cost"], firm, day)
            self.off(step, self.some_of(spots, lost), cost, day, "SCRAPPED", "SCRAP", f, who)
            worth = round(lost * cost + 1e-9, 2)
            amounts = [("SCRAP", worth), ("STOCK", -worth)]
            said.append(f"{lost:g} are scrapped, says {name}")
            rest = round(many - lost, 6)
            if whole_lot:
                state = "SCRAPPED" if rest <= SMALL else good()
            if rest > SMALL:
                said.append(f"The other {rest:g} are good")
        if (what == "USE" or what == "SCRAP" and many - lost > SMALL) and f["wh"]:
            rest = round(many - lost, 6)
            self.out_of_hold(step, spots, lost, rest, f, day, who, said)
        if what == "USE":
            said.insert(1, f"{many:g} can be used as they are, says {name}")
            state = good() if whole_lot else None
        elif what == "BACK":
            if not self.ask(f"SELECT l.POLine_ID FROM CASCADE_PO_Lines l WHERE l.Item_ID = {f['item']} AND l.Qty_Received > 0"):
                raise Refused(f"We never bought {f['sku']}, so it cannot go back to a vendor")
            said += [f"{many:g} go back to the vendor, says {name}", "They stay where they are, and nobody can use them. Choose \"Send goods back to a vendor\" in Purchasing when they leave"]
            state = "BACK" if whole_lot else None
        elif what == "TEST":
            tests = self.must_pass(f["item"], at["when"]) if whole_lot and at["when"] else []
            if not tests:
                raise Refused(f"There is no test that a lot of {f['sku']} has to pass" if whole_lot else "Only all of a lot can be tested again. Use them, scrap them or send them back")
            for n, in self.ask(f"SELECT Result_ID FROM CASCADE_Quality_Results WHERE Lot_ID = {f['lot']} AND Counts = 1 ORDER BY Result_ID"):
                step.change("Quality_Results", "Result_ID", whole(n), Counts=(1, 0))
            state = "TEST"
            said.append(f"{name} says: test it again. The results so far do not count. It has to pass: {', '.join(t for _n, t in tests)}")
        elif what == "NONE":
            said.append(f"None are here, says {name}" + (". If some of this lot come back, they stay on hold" if whole_lot else ""))
            state = "HOLD" if whole_lot else None
        if state and state != at["state"]:
            step.change("Lots", "Lot_ID", f["lot"], Status=(at["state"], state))
        if what in ("USE", "SCRAP") and state in ("TEST", "HOLD"):
            said.append(f"Lot {at['no']} still has to pass: {', '.join(self.still_to_pass(at))}" if state == "TEST" else f"Lot {at['no']} is also on hold by hand. Release it in Material management")
        step.change("Faults", "Fault_ID", fault, Status=("OPEN", "DONE"), Decision=("", what), Decided_Date=("", str(day)), By_Employee_ID=(0, who), Qty_Scrapped=(0, lost), Books_Value=(0, worth))
        step.placed = True                  # it says itself which bins and lots
        books = self.post_all(step, day, "QUALITY", "FS", f"Fault {f['no']}", amounts)
        if not self.ask(f"SELECT Follow_Up_ID FROM CASCADE_Follow_Ups WHERE Fault_ID = {fault}"):
            said.append("Nobody has said yet what is done so that it does not happen again")
        return [*said, *books]

    # ---- changing where goods are
    def owner_of(self, spots, no):
        whose = self.firms_of()
        firms = {whose[p["wh"]] for p in spots}
        if len(firms) > 1:
            raise Refused(f"The goods of {no} are in warehouses of several companies, and each has its own books. Use Adjust stock for those of one of them first")
        return self.firm(firms.pop())

    @staticmethod
    def some_of(spots, qty, after=0.0):
        """[(place, how many)] of so many goods, in turn. after: how many of the first ones another part of the step takes."""
        out = []
        for p in spots:
            left = p["qty"]
            skip = min(left, after)
            after, left = round(after - skip, 6), round(left - skip, 6)
            part = round(min(qty, left), 6)
            if part > SMALL:
                out.append((p, part))
                qty = round(qty - part, 6)
        return out

    def more_of(self, step, table, key, n, field, had, more):
        """Changes a number of a row, also one that this step changed already."""
        mine = next((to for t, _k, k, to in step.sets if t == table and k == n and field in to), None)
        if mine:
            mine[field] = (mine[field][0], round(mine[field][1] + more, 6))
        else:
            step.change(table, key, n, **{field: (had, round(had + more, 6))})

    def level(self, step, item, warehouse, more):
        found = self.ask(f"SELECT Stock_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item} AND Warehouse_ID = {warehouse}")
        if found:
            self.more_of(step, "Stock_Levels", "Stock_ID", whole(found[0][0]), "Qty_OnHand", num(found[0][1]), more)
        else:
            step.add("Stock_Levels", Item_ID=item, Warehouse_ID=warehouse, Qty_OnHand=more, Qty_Committed=0, Qty_OnOrder=0)

    def off(self, step, some, cost, day, what, movement, f, who):
        out = defaultdict(float)
        for p, qty in some:
            if p["id"]:
                self.more_of(step, "Stock_Places", "Place_ID", p["id"], "Qty_Here", p["qty"], -qty)
            step.add("Stock_Trail", **self.track(p, -qty, cost, day, what, "FT", f["id"], None, who))
            out[p["wh"]] += qty
        for wh, qty in out.items():
            self.level(step, f["item"], wh, -qty)
            step.add("Inventory_Movements", Item_ID=f["item"], Warehouse_ID=wh, Movement_Type=movement, Qty=-qty, Unit_Cost=cost, Reference_Type="FT", Reference_ID=f["id"], Movement_Date=str(day), Created_By=who)

    def out_of_hold(self, step, spots, lost, qty, f, day, who, said):
        """Goods go from the quality hold to the main warehouse, where they can leave from. They keep their lot, and are in no bin yet."""
        firm = self.owner_of(spots, f["no"])
        places = self.places()
        to, cost, some = self.first_of(firm, places), self.cost_in(f["cost"], firm, day), self.some_of(spots, qty, lost)
        self.off(step, some, cost, day, "MOVED", "TRANSFER", f, who)
        self.level(step, f["item"], to, qty)
        step.add("Inventory_Movements", Item_ID=f["item"], Warehouse_ID=to, Movement_Type="TRANSFER", Qty=qty, Unit_Cost=cost, Reference_Type="FT", Reference_ID=f["id"], Movement_Date=str(day), Created_By=who)
        lots = defaultdict(float)
        for p, part in some:
            lots[p["lot"]] += part
        for lot, part in lots.items():
            if lot:
                at = dict(item=f["item"], wh=to, bin=None, lot=lot)
                if place := next((p for p in self.places_of(f"WHERE p.Warehouse_ID = {to} AND p.Lot_ID = {lot}") if p["bin"] is None), None):
                    step.change("Stock_Places", "Place_ID", place["id"], Qty_Here=(place["qty"], round(place["qty"] + part, 6)))
                else:
                    step.add("Stock_Places", Item_ID=f["item"], Warehouse_ID=to, Lot_ID=lot, Qty_Here=part)
                step.add("Stock_Trail", **self.track(at, part, cost, day, "MOVED", "FT", f["id"], None, who))
        said.append(f"{qty:g} go from the quality hold to {places[to][1]}, and can be put away")

    # ---- so that it does not happen again
    def follow(self, fault, what, who, due, day):
        f, what, name, day = self.fault_of(fault), typed(what.strip(), "What is done"), self.person(who, "Whoever does it"), self.dated(day)
        if not 1 <= len(what) <= 60:
            raise Refused("Say what is done, in 1 to 60 letters")
        if day < f["day"] or due < day:
            raise Refused(f"It cannot be {'done by ' + str(due) + ', before today, ' + str(day) if due < day else 'of ' + str(day) + ', before the fault was found on ' + str(f['day'])}")
        self.note(f["no"])
        self.data.write(self.rows("Follow_Ups", [dict(Fault_ID=fault, Employee_ID=who, What_To_Do=what, Due_Date=str(due), By_Employee_ID=0)]))
        return [f"{name} does this by {due}, after fault {f['no']} of {f['sku']}:", f"  {what}", *self.same_before(f["item"], f["kind"], f["test"], day, f["no"])]

    def followed(self, n, day, by):
        found = self.ask(f"SELECT Fault_ID, Employee_ID, What_To_Do, Due_Date, Done_Date FROM CASCADE_Follow_Ups WHERE Follow_Up_ID = {n}")
        if not found:
            raise Refused("There is no such follow-up")
        fault, who, what, due, done = found[0]
        f, who, day = self.fault_of(whole(fault)), whole(who), self.dated(day)
        if done:
            raise Refused(f"That was done on {done}")
        if day < f["day"]:
            raise Refused(f"It cannot be done on {day}, before the fault was found on {f['day']}")
        if by != who:
            self.allowed("QUALITY", day)
        self.note(f["no"])
        self.data.write([(f"UPDATE CASCADE_Follow_Ups SET Done_Date = '{day}', By_Employee_ID = {by} WHERE Follow_Up_ID = {n}", 1)])
        return [f"Done on {day}, after fault {f['no']} of {f['sku']}:" if str(day) <= due else f"Done on {day}, and it was due on {due}, after fault {f['no']} of {f['sku']}:", f"  {what}", "When the same fault comes again, the list of follow-ups says that this did not help"]

    # ---- what others ask
    def hold(self, lot, release=False):
        """By hand, in Material management. It does not take the place of a test, or of who decides about a fault."""
        at = self.lot_of(lot)
        if at["state"] in ("BACK", "SCRAPPED"):
            raise Refused(f"Somebody decided about lot {at['no']} already: it {'was scrapped' if at['state'] == 'SCRAPPED' else 'goes back to the vendor'}")
        if release:
            if no := self.open_faults().get(lot):
                raise Refused(f"Lot {at['no']} has an open fault, {no}. Somebody has to decide about that, in Quality")
            if left := self.still_to_pass(at) if at["state"] in ("TEST", "HOLD") else []:
                if at["state"] == "TEST":
                    raise Refused(f"Lot {at['no']} is not on hold by hand. It still has to pass: {', '.join(left)}")
                self.dated(None)
                self.data.write([(f"UPDATE CASCADE_Lots SET Status = 'TEST' WHERE Lot_ID = {lot}", 1)])
                return [f"Lot {at['no']} of {at['sku']} is not on hold by hand any more, and still has to pass: {', '.join(left)}"]
        return super().hold(lot, release)

    def quality_waits(self, day):
        """[(what, the right it needs, how much, who may not)]: lots to be tested, and faults to be decided"""
        found, faults = [], self.open_faults()
        for n, in self.ask("SELECT Lot_ID FROM CASCADE_Lots WHERE Status = 'TEST' ORDER BY Lot_ID"):
            lot = self.lot_of(whole(n))
            if lot["id"] not in faults and (lot["made"] or "") <= str(day) and (many := sum(p["qty"] for p in self.here(lot["item"], lot["id"]))):
                found.append((f"{many:g} of {lot['sku']}, lot {lot['no']}, to be tested: {', '.join(self.still_to_pass(lot))}", "QUALITY", 0.0, set()))
        for n, in self.ask(f"SELECT Fault_ID FROM CASCADE_Faults WHERE Status = 'OPEN' AND Found_Date <= '{day}' ORDER BY Fault_ID"):
            f = self.fault_of(whole(n))
            wrote = {whole(e) for e, in self.ask(f"SELECT Employee_ID FROM CASCADE_Step_Log WHERE Form_ID IN ('FAULT', 'TESTED', 'BACK') AND Paper = '{f['no']}'")}
            found.append((f"Fault {f['no']}, {f['sku']}: {f['what']}", "FAULTS", round(self.about(f)[1] * f["cost"], 2), {f["who"]} | wrote))
        return found

    def follow_waits(self, until):
        """[(who, a line)]: what somebody should have done by a day"""
        return [(whole(who), f"After fault {no}, due {due}: {what}") for who, no, due, what in self.ask("SELECT w.Employee_ID, f.Fault_Number, w.Due_Date, w.What_To_Do FROM CASCADE_Follow_Ups w JOIN CASCADE_Faults f ON f.Fault_ID = w.Fault_ID "
                f"WHERE (w.Done_Date = '' OR w.Done_Date IS NULL) AND w.Due_Date <= '{until}' ORDER BY w.Due_Date")]
