#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: which bin and which lot Cascade V2's goods are in, and which ones leave when goods leave
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: cascade_supply.py; cascade_purchasing.py; cascade_sales.py; cascade_production.py; cascade_materials.py
"""Bins and lots, under the stock of every module. Stock_Levels (V1's) says how many of an item a warehouse has. Stock_Places says where they are.

  A PLACE         an item in a warehouse, in a bin, of a lot. The bin or the lot may be empty, not both.
  NOT PUT AWAY    what Stock_Levels has more than the places add up to. Goods that come in start here, until somebody puts them away.
  WHAT LEAVES     when a step takes goods off a shelf, whatever module it is of, they come out of the lot that expires first, then bins without a
                  lot, which are the oldest, then lots that do not expire, the oldest first, and last what is not put away. That is a rule: nobody scanned it.
  ON HOLD         a lot that is on hold, or that expired before the day of the step, does not leave. It counts as if it were not there.
  WAITS FOR A TEST    a lot of goods that have to pass a test first (cascade_quality.py) does not leave either, and nor does one with an open fault.
  WHAT IS MADE    is a lot by itself, with the number of its work order. Nobody types it. So are goods that come in and have to pass a test.
  COMES BACK    what a customer sends back goes into the lot it left from (cascade_returns.py).
  THE TRAIL       every movement into or out of a place is a row of Stock_Trail, with the paper it was for. So a lot can be followed to the
                  work order it went into, to the lot that was made of it, and on to the customers who have it: went().

That a movement of stock names its lot and its place, and that a difference has a reason, we learned from Apache OFBiz (see CREDITS.md). None of its code is used.
"""
from __future__ import annotations

import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit.steps import Refused  # noqa: E402

SMALL = 0.0000005                           # half of the last decimal a quantity has


def num(text):
    return float(text or 0)


def whole(text):
    return None if text in (None, "") else int(float(text))


class Places:
    """What every module needs of bins and lots. It needs self.ask."""
    T = [f"CASCADE_{t}" for t in ("Bins", "Lots", "Stock_Places", "Stock_Trail", "Returns", "Vendor_Returns", "Quality_Tests", "Quality_Results", "Faults", "Fault_Kinds")]

    def places_of(self, where=""):
        """Every place that has goods in it, or had them once."""
        # a LEFT JOIN that finds nothing would print as <UNMATCHED>
        names = ("id", "item", "wh", "bin", "lot", "qty", "bin_code", "lot_no", "state", "expires")
        rows = self.ask("SELECT p.Place_ID, p.Item_ID, p.Warehouse_ID, p.Bin_ID, p.Lot_ID, p.Qty_Here, COALESCE(b.Bin_Code, '') AS Bin, COALESCE(l.Lot_Number, '') AS Lot, COALESCE(l.Status, '') AS State, COALESCE(l.Expiry_Date, '') AS Expires FROM CASCADE_Stock_Places p "
                        f"LEFT JOIN CASCADE_Bins b ON b.Bin_ID = p.Bin_ID LEFT JOIN CASCADE_Lots l ON l.Lot_ID = p.Lot_ID {where} ORDER BY Place_ID")
        out = [dict(zip(names, (whole(r[0]), whole(r[1]), whole(r[2]), whole(r[3]) or None, whole(r[4]) or None, num(r[5]), *(x or "" for x in r[6:])))) for r in rows]
        faults = self.open_faults() if any(p["lot"] for p in out) else {}
        return [dict(p, fault=faults.get(p["lot"], "")) for p in out]

    def open_faults(self):
        """{lot: the number of a fault of all of it that nobody decided yet}"""
        return {whole(lot): no for lot, no in self.ask("SELECT Lot_ID, Fault_Number FROM CASCADE_Faults WHERE Status = 'OPEN' AND Lot_ID > 0 AND Warehouse_ID = 0 ORDER BY Fault_ID DESC")}

    @staticmethod
    def blocked(place, day=None):
        """Why nothing may leave from a place, or nothing."""
        if place["fault"]:
            return f"lot {place['lot_no']} has a fault, {place['fault']}, and nobody has decided yet"
        if why := {"HOLD": "is on hold", "TEST": "still has to pass a test", "BACK": "is to go back to the vendor", "SCRAPPED": "was scrapped"}.get(place["state"]):
            return f"lot {place['lot_no']} {why}"
        if day and place["expires"] and place["expires"] < str(day):
            return f"lot {place['lot_no']} expired on {place['expires']}"
        return ""

    def held(self, day=None):
        """{(item, warehouse): how many may not leave}"""
        out = defaultdict(float)
        for p in self.places_of("WHERE p.Lot_ID > 0"):
            if self.blocked(p, day):
                out[p["item"], p["wh"]] += p["qty"]
        return out

    def taken(self, outs, day):
        """Goods leave: outs is [(item, warehouse, how many, unit cost, the kind of paper, its key)]. Returns ([(place, had, has)], [rows of Stock_Trail])."""
        if not outs:
            return [], []
        mine, trail = defaultdict(list), []
        for p in self.places_of():
            mine[p["item"], p["wh"]].append(dict(p, had=p["qty"]))
        shelf = {(whole(i), whole(w)): num(q) for i, w, q in self.ask("SELECT Item_ID, Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels")}
        free = {}
        for key in {(o[0], o[1]) for o in outs}:
            stuck = [p for p in mine[key] if self.blocked(p, day) and p["qty"] > SMALL]
            free[key] = (shelf.get(key, 0.0) - sum(p["qty"] for p in stuck), stuck)
            mine[key] = sorted((p for p in mine[key] if not self.blocked(p, day)), key=lambda p: (p["expires"] or "9999", p["lot"] or 0, p["id"]))
        for item, wh, qty, cost, paper, ref in outs:
            left, stuck = free[item, wh]
            if qty > left + SMALL and stuck:
                sku = self.ask(f"SELECT SKU FROM CASCADE_Items WHERE Item_ID = {item}")[0][0]
                raise Refused(f"{max(0.0, left):g} of {sku} may leave, not {qty:g}: " + ", ".join(dict.fromkeys(self.blocked(p, day) for p in stuck)))
            free[item, wh] = (left - qty, stuck)
            for p in mine[item, wh]:
                part = round(min(qty, p["qty"]), 6)
                if part > SMALL:
                    p["qty"], qty = round(p["qty"] - part, 6), round(qty - part, 6)
                    trail.append(self.track(p, -part, cost, day, "TAKEN", paper, ref))
        return [(p["id"], p["had"], p["qty"]) for ps in mine.values() for p in ps if p["had"] != p["qty"]], trail

    def went(self, lot, deep="  ", seen=()):
        """Where a lot has gone, in lines: to customers, and into what was made of it, and where that has gone."""
        out = []
        for paper, ref, qty in self.ask(f"SELECT Reference_Type, Reference_ID, SUM(Qty) AS Q FROM CASCADE_Stock_Trail WHERE Lot_ID = {lot} AND What = 'TAKEN' GROUP BY Reference_Type, Reference_ID ORDER BY Reference_Type, Reference_ID"):
            if paper == "SO":
                no, name = self.ask(f"SELECT o.SO_Number, c.Customer_Name FROM CASCADE_Sales_Orders o JOIN CASCADE_Customers c ON c.Customer_ID = o.Customer_ID WHERE o.SO_ID = {whole(ref)}")[0]
                back = num(self.ask(f"SELECT SUM(t.Qty) AS Q FROM CASCADE_Stock_Trail t JOIN CASCADE_Returns r ON r.Return_ID = t.Reference_ID WHERE t.Lot_ID = {lot} AND t.What = 'RETURNED' AND t.Reference_Type = 'RT' AND r.SO_ID = {whole(ref)}")[0][0])
                out.append(f"{deep}{-num(qty):g} to {name}, {no}" + (f". {back:g} came back" if back else ""))
            elif paper == "VR":
                out.append(f"{deep}{-num(qty):g} back to the vendor, {self.ask(f'SELECT Return_Number FROM CASCADE_Vendor_Returns WHERE Vendor_Return_ID = {whole(ref)}')[0][0]}")
            elif paper == "WO":
                out.append(f"{deep}{-num(qty):g} into {self.ask(f'SELECT WO_Number FROM CASCADE_Work_Orders WHERE WO_ID = {whole(ref)}')[0][0]}")
                for n, no, sku in self.ask(f"SELECT DISTINCT l.Lot_ID, l.Lot_Number, i.SKU FROM CASCADE_Stock_Trail t JOIN CASCADE_Lots l ON l.Lot_ID = t.Lot_ID JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE t.What = 'MADE' AND t.Reference_Type = 'WO' AND t.Reference_ID = {whole(ref)}"):
                    if (n := whole(n)) not in (lot, *seen):
                        here = sum(p["qty"] for p in self.places_of(f"WHERE p.Lot_ID = {n}"))
                        out += [f"{deep}  which made lot {no} of {sku}: {here:g} are here", *self.went(n, deep + "    ", (*seen, lot))]
        return out

    # ---- goods that have to pass a test, and faults. What is done about both is in cascade_quality.py
    def must_pass(self, item, when):
        """[(test, its name)] that each lot of an item has to pass: INCOMING when it was bought, FINAL when we made it"""
        return [(whole(n), name) for n, name in self.ask(f"SELECT Test_ID, Test_Name FROM CASCADE_Quality_Tests WHERE Item_ID = {item} AND Test_Type = '{when}' AND Must_Pass = 1 ORDER BY Test_ID")]

    def in_a_lot(self, step, post, item, there, qty, cost, day, no, when, what, paper, ref):
        """Goods go into a lot with a number that nobody types, and post() saves the step. The lot's key is given when it is saved. So it is saved first, as DRAFT, and gets its
        Status in the same commit as the goods. Refused after that, the DRAFT is taken away again. Returns (what post() said, the lot's number, the tests it waits for)."""
        tests, new, row = self.must_pass(item, when), 0, dict(Item_ID=item, Made_Date=str(day), Status="DRAFT")
        found = [(whole(n), name, state) for n, name, state in self.ask(f"SELECT Lot_ID, Lot_Number, Status FROM CASCADE_Lots WHERE Item_ID = {item} AND (Lot_Number = '{no}' OR Lot_Number LIKE '{no}-%') AND Status <> 'DRAFT' ORDER BY Lot_ID")]
        if found:                           # more of a lot that somebody tested already is a lot of its own
            n, _name, state = found[-1]
            if state not in (("TEST",) if tests else ("GOOD", "HOLD")) or tests and (n in self.open_faults() or self.ask(f"SELECT Result_ID FROM CASCADE_Quality_Results WHERE Lot_ID = {n}")):
                found, no = [], f"{no}-{len(found) + 1}"
        row["Lot_Number"] = no
        if found:
            lot, no, _state = found[-1]
        elif self.data.only_try:
            self.data._transaction(self.rows("Lots", [row]), "ROLLBACK")
            lot = 1                         # the rehearsal, with any key
        else:
            self.data.write(self.rows("Lots", [row]))
            lot = new = whole(self.ask(f"SELECT MAX(Lot_ID) FROM CASCADE_Lots WHERE Lot_Number = '{no}' AND Status = 'DRAFT'")[0][0])
            step.change("Lots", "Lot_ID", lot, Status=("DRAFT", "TEST" if tests else "GOOD"))
        at = dict(item=item, wh=there, bin=None, lot=lot)
        if old := [p for p in self.places_of(f"WHERE p.Lot_ID = {lot} AND p.Warehouse_ID = {there}") if p["bin"] is None]:
            step.change("Stock_Places", "Place_ID", old[0]["id"], Qty_Here=(old[0]["qty"], round(old[0]["qty"] + qty, 6)))
        else:
            step.add("Stock_Places", Item_ID=item, Warehouse_ID=there, Lot_ID=lot, Qty_Here=qty)
        step.add("Stock_Trail", **self.track(at, qty, cost, day, what, paper, ref))
        try:
            return post(), no, [name for _n, name in tests]
        except Refused:
            if new:
                self.data.write([(f"DELETE FROM CASCADE_Lots WHERE Lot_ID = {new} AND Status = 'DRAFT'", 1)])
                self.data.wrote = False
            raise

    def waits_for(self, lot, tests):
        """A line about a lot that may not leave yet, or none"""
        return [f"Nothing of lot {lot} leaves until it has passed: " + ", ".join(tests)] if tests else []

    def new_fault(self, step, kind, item, qty, what, day, who, lot=None, warehouse=None, test=0):
        """A fault, in the same commit as the step that found it. With a lot and no warehouse it is of all of the lot, and nothing of it leaves. With a warehouse, a quality
        hold, it is of those that are there. Returns its number."""
        no = self.number("Faults", "Fault_Number", "FT", day)
        step.add("Faults", Fault_Number=no, Item_ID=item, Lot_ID=lot or 0, Warehouse_ID=warehouse or 0, Qty_Affected=qty, Fault_Kind_ID=whole(self.ask(f"SELECT Fault_Kind_ID FROM CASCADE_Fault_Kinds WHERE Kind_Code = '{kind}'")[0][0]),
                 Test_ID=test, Description=what[:60], Found_Date=str(day), Employee_ID=who, Status="OPEN", By_Employee_ID=0, Qty_Scrapped=0, Books_Value=0)
        return no

    @staticmethod
    def track(p, qty, cost, day, what, paper=None, ref=None, why=None, who=None):
        """A row of Stock_Trail. p: item, wh, bin and lot."""
        return dict(Item_ID=p["item"], Warehouse_ID=p["wh"], Bin_ID=p["bin"], Lot_ID=p["lot"], Qty=qty, Unit_Cost=cost, Trail_Date=str(day), What=what, Reference_Type=paper, Reference_ID=ref, Reason_ID=why, Employee_ID=who)
