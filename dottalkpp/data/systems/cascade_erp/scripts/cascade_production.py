#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's production: parts for a work order, the work on it, and what it made
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_production_test.py
"""Cascade V2's production. It works on the app's own copy, beside cascade_sales.py. A production run is a work order. The rules:

  RUN         starts one: what, how many and when, for a customer's order or for stock. A supply plan makes the same kind of work order
              (cascade_supply.py). It gets the parts of the item's bill of material and the steps of its routing. Parts that are not on the shelves
              today are named, and the run is written all the same.
  PARTS       the parts a work order still needs, from the warehouse its materials name or another one, never from the quality hold. What is not on
              the shelf stays on the list. A planned order is released by it.
  WORKED      somebody's hours on one step of a work order, and how many pieces came out good and how many were scrapped. No more than the step
              before passed on. It writes a time card too. What of it is overtime, the whole week decides, in Payroll. A step is done when all that can come to it has come.
  MADE        what passed the last step goes on the shelf, and what was scrapped is written off. What a run makes is a lot with the run's number. Only pieces whose parts were given to the order.
              When every piece ordered is good or scrapped, the work order is completed.

  THE BOOKS   two steps write in the ledger, each in the same commit as its papers, through GLPOST (cascade_erp_gl.dts). Everything is at standard cost:
                parts       Work In Process / Inventory             the parts
                made        Inventory, and Materials Expense for scrap / Work In Process
                            The parts of a piece cost less than the piece. The rest is the work on it, and is credited to Manufacturing Overhead,
                            as in the made-up year (cascade_year_rules.py). Hours are not posted one by one.
              So Work In Process is at any time the parts that were given to work orders and are not in a finished or scrapped piece yet.
              The accounts are rows of Posting_Rules, not in this file. A step dated in a closed month is refused, papers and all.
"""
from __future__ import annotations

import datetime as dt

from cascade_books import Step, write_step
from cascade_sales import Seller
from cascade_supply import HOLD, SALE_DONE, SMALL, WO_DONE, as_day, num, whole
from company_kit.steps import Refused


def pieces(n, kind=""):
    return f"{n:g} {kind}piece" + ("" if n == 1 else "s")


class Shop(Seller):
    """Production's steps, beside the others'."""
    T = [*Seller.T, "CASCADE_Time_Cards", "CASCADE_Departments", "CASCADE_Work_Centers"]

    def job(self, order):
        found = self.ask("SELECT w.WO_Number, w.Item_ID, w.Qty_Ordered, w.Qty_Completed, w.Qty_Scrapped, w.Status, w.Start_Date, w.Due_Date, i.SKU, i.Standard_Cost FROM CASCADE_Work_Orders w "
                         f"JOIN CASCADE_Items i ON i.Item_ID = w.Item_ID WHERE w.WO_ID = {order}")
        if not found:
            raise Refused(f"There is no work order {order}")
        no, item, qty, good, bad, state, start, due, sku, cost = found[0]
        if state in WO_DONE or state == "DRAFT":
            raise Refused(f"Work order {no} is {state}")
        return dict(no=no, item=whole(item), qty=num(qty), good=num(good), bad=num(bad), state=state, start=start or "", due=due, sku=sku, cost=num(cost))

    def parts(self, order):
        return [dict(id=whole(n), item=whole(i), sku=sku, cost=num(cost), need=num(need), got=num(got), place=whole(w)) for n, i, sku, cost, need, got, w in self.ask(
            "SELECT m.WO_Material_ID, m.Item_ID, i.SKU, i.Standard_Cost, m.Qty_Required, m.Qty_Issued, m.Warehouse_ID FROM CASCADE_WO_Materials m "
            f"JOIN CASCADE_Items i ON i.Item_ID = m.Item_ID WHERE m.WO_ID = {order} ORDER BY m.WO_Material_ID")]

    def steps_of(self, order):
        return [dict(id=whole(n), at=whole(s), center=whole(c), state=state, hours=num(h), good=num(g), bad=num(b)) for n, s, c, state, h, g, b in self.ask(
            f"SELECT WO_Op_ID, Step_Number, Center_ID, Status, Actual_Hours, Qty_Good, Qty_Scrap FROM CASCADE_WO_Operations WHERE WO_ID = {order} ORDER BY Step_Number")]

    @staticmethod
    def in_process(job, parts, done):
        """What the parts cost that an order was given and that are not in a finished or scrapped piece. v_Books_Match works it out in the same way."""
        return sum(round(max(0.0, p["got"] - p["need"] * done / job["qty"]) * p["cost"] + 1e-9, 2) for p in parts)

    def places(self, warehouse=None):
        found = {whole(w): (code, name) for w, code, name in self.ask("SELECT Warehouse_ID, Warehouse_Code, Warehouse_Name FROM CASCADE_Warehouses")}
        if warehouse is not None and warehouse not in found:
            raise Refused("There is no such warehouse")
        return found

    def ours(self, warehouse, name, no):
        """Production is the first company's: its books have the parts, the work and the pieces."""
        if warehouse is not None:
            self.own(self.firm(), warehouse, name, no)

    # ---- a run
    def run(self, item, qty, day, ready=None, sale=None):
        found = self.ask(f"SELECT SKU, Lead_Days FROM CASCADE_Items WHERE Item_ID = {item} AND Active = 1")
        if not found:
            raise Refused(f"There is no item {item}")
        (sku, lead), day = found[0], self.dated(day)
        if not 0 < qty < 1e9 or qty != int(qty):
            raise Refused("A run makes a whole number of pieces, more than 0")
        ready = ready or day + dt.timedelta(whole(lead) or 0)
        if ready < day:
            raise Refused(f"It cannot be ready on {ready}, before it starts on {day}")
        if sale is not None:
            order = self.sale(sale)
            if order["state"] in SALE_DONE or item not in [x["item"] for x in self.lines(sale) if x["left"] > SMALL]:
                raise Refused(f"No {sku} is still to go on {order['no']}")
        no, parts, steps = self.work_order(item, sku, qty, day, ready, "", sale=sale)
        have, names = self.stock(day), dict((whole(i), s) for i, s in self.ask("SELECT Item_ID, SKU FROM CASCADE_Items"))
        short = [f"  {per * qty - have.get(p, 0.0):g} of {names[p]}" for p, per in self.recipe(item)[1] if per * qty - have.get(p, 0.0) > SMALL]
        return [f"Production run {no}: {qty:g} of {sku}, {parts} parts and {steps} steps" + (f", for {order['no']}" if sale is not None else ", for stock"), f"Starts {day}, due {ready}",
                *(["Not enough on the shelves today. Still needed:", *short] if short else ["All its parts are on the shelves"])]

    # ---- parts
    def give(self, order, warehouse=None, day=None):
        job, parts, places = self.job(order), self.parts(order), self.places(warehouse)
        no = job["no"]
        if not any(p["need"] - p["got"] > SMALL for p in parts):
            raise Refused(f"{no} has all its parts")
        if warehouse is not None and places[warehouse][0] == HOLD:
            raise Refused(f"What is in {places[warehouse][1]} may not be used")
        self.ours(warehouse, warehouse and places[warehouse][1], no)
        if not (day or job["start"] or job["due"]):
            raise Refused(f"{no} has no days, so say which day")
        day, step, said, short, cost = self.dated(day or as_day(job["start"] or job["due"])), Step(), [], [], 0.0
        main = next((w for w, (code, _n) in places.items() if code == "MAIN"), None)
        held = self.held(day)               # lots that may not be used
        shelf = {(whole(i), whole(w)): [whole(s), num(q), num(q), held.get((whole(i), whole(w)), 0.0)] for s, i, w, q in self.ask("SELECT Stock_ID, Item_ID, Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels")}
        done = job["good"] + job["bad"]
        before = self.in_process(job, parts, done)
        for p in parts:
            left, there = max(0.0, p["need"] - p["got"]), warehouse or p["place"] or main
            row = shelf.get((p["item"], there)) if places.get(there, (HOLD,))[0] != HOLD else None
            take = round(min(left, max(0.0, row[2] - row[3])), 6) if row else 0.0
            if take > SMALL:
                row[2] -= take
                step.change("WO_Materials", "WO_Material_ID", p["id"], Qty_Issued=(p["got"], round(p["got"] + take, 6)))
                step.add("Inventory_Movements", Item_ID=p["item"], Warehouse_ID=there, Movement_Type="ISSUE", Qty=-take, Unit_Cost=p["cost"], Reference_Type="WO", Reference_ID=order, Movement_Date=str(day))
                said.append(f"  {take:g} of {p['sku']}")
                cost += round(take * p["cost"] + 1e-9, 2)
                p["got"] += take
            if left - take > SMALL:
                short.append(f"  {left - take:g} of {p['sku']}")
        if not said:
            raise Refused(f"None of the parts {no} still needs is on the shelf:{', '.join(s[1:] for s in short)}")
        for stock, had, now, _held in shelf.values():
            if had != now:
                step.change("Stock_Levels", "Stock_ID", stock, Qty_OnHand=(had, round(now, 6)))
        step.change("Work_Orders", "WO_ID", order, Status=(job["state"], "RELEASED" if job["state"] == "PLANNED" else job["state"]), Start_Date=(job["start"], job["start"] or str(day)))
        # parts for pieces that are done already never wait in process: V1 has an order like that
        wait = round(self.in_process(job, parts, done) - before, 2)
        books = self.post_all(step, day, "MANUFACTURING", "WP", f"Parts for {no}", [("PROCESS", wait), ("WORK", cost - wait), ("STOCK", -cost)])
        return [f"{no}, {job['qty']:g} of {job['sku']}, has been given:", *said, *(["Still missing:", *short] if short else ["It has all its parts"]), *books]

    # ---- the work
    def worked(self, op, who, hours, good=0.0, bad=0.0, day=None):
        found = self.ask(f"SELECT WO_ID FROM CASCADE_WO_Operations WHERE WO_Op_ID = {op}")
        if not found:
            raise Refused(f"There is no step {op}")
        order = whole(found[0][0])
        job, steps, name = self.job(order), self.steps_of(order), self.person(who, "Whoever did the work")
        k = next(k for k, s in enumerate(steps) if s["id"] == op)
        here, before = steps[k], steps[k - 1] if k else None
        no, day = f"step {here['at']} of {job['no']}", self.dated(day)
        if job["state"] == "PLANNED":
            raise Refused(f"{job['no']} has not started. Give it its parts first")
        if here["state"] == "COMPLETED":
            raise Refused(f"{no[:1].upper()}{no[1:]} is done")
        if job["start"] and day < as_day(job["start"]):
            raise Refused(f"It cannot be done on {day}, before the order started on {job['start']}")
        if not 0 < hours <= 24 or min(good, bad) < 0:
            raise Refused("Say how many hours, more than 0 and at most 24, and no pieces less than 0")
        came = before["good"] if before else job["qty"]
        left = came - here["good"] - here["bad"]
        if good + bad > left + SMALL:
            raise Refused(f"{pieces(max(0.0, left))} can still come out of {no}, not {good + bad:g}")
        cards = self.ask(f"SELECT Hours_Regular, Hours_OT FROM CASCADE_Time_Cards WHERE Employee_ID = {who} AND Work_Date = '{day}'")
        had, over = sum(num(r) for r, _o in cards), sum(num(o) for _r, o in cards)
        if had + over + hours > 24 + SMALL:
            raise Refused(f"{name} has {had + over:g} hours on {day} already")
        place = self.ask(f"SELECT d.Cost_Center FROM CASCADE_Employees e JOIN CASCADE_Departments d ON d.Dept_ID = e.Dept_ID WHERE e.Employee_ID = {who}")
        done = left - good - bad <= SMALL and (before is None or before["state"] == "COMPLETED")
        step = Step()
        step.add("Time_Cards", Employee_ID=who, Work_Date=str(day), Hours_Regular=hours, Hours_OT=0, WO_ID=order, Center_ID=here["center"], Cost_Center=(place[0][0] or None) if place else None, Approved=0)
        step.change("WO_Operations", "WO_Op_ID", op, Actual_Hours=(here["hours"], round(here["hours"] + hours, 6)), Qty_Good=(here["good"], here["good"] + good), Qty_Scrap=(here["bad"], here["bad"] + bad),
                    Status=(here["state"], "COMPLETED" if done else "IN_PROGRESS"))
        step.change("Work_Orders", "WO_ID", order, Status=(job["state"], "IN_PROGRESS"))
        write_step(self.data, step, day)
        said = [f"{name} worked {hours:g} hours on {no}: {good:g} good, {bad:g} scrapped"]
        return [*said, "This step is done" if done else f"{pieces(left - good - bad)} still to come out of it", "The time card still has to be approved"]

    # ---- what it made
    def batch(self, step, post, job, order, there, good, day):
        """What a run made is a lot with the run's own number, so a lot of parts can be followed through it to the customer. The lot's key is given when it is
        saved. So it is saved first, as DRAFT, and gets its Status in the same commit as the goods. Refused after that, the DRAFT is taken away again."""
        if not good:
            return post()
        found, new, row = self.ask(f"SELECT Lot_ID FROM CASCADE_Lots WHERE Lot_Number = '{job['no']}' AND Item_ID = {job['item']} AND Status <> 'DRAFT'"), 0, dict(Lot_Number=job["no"], Item_ID=job["item"], Made_Date=str(day), Status="DRAFT")
        if found:
            lot = whole(found[0][0])
        elif self.data.only_try:
            self.data._transaction(self.rows("Lots", [row]), "ROLLBACK")
            lot = 1                         # the rehearsal, with any key
        else:
            self.data.write(self.rows("Lots", [row]))
            lot = new = whole(self.ask(f"SELECT MAX(Lot_ID) FROM CASCADE_Lots WHERE Lot_Number = '{job['no']}' AND Status = 'DRAFT'")[0][0])
            step.change("Lots", "Lot_ID", lot, Status=("DRAFT", "GOOD"))
        at = dict(item=job["item"], wh=there, bin=None, lot=lot)
        if old := [p for p in self.places_of(f"WHERE p.Lot_ID = {lot} AND p.Warehouse_ID = {there}") if p["bin"] is None]:
            step.change("Stock_Places", "Place_ID", old[0]["id"], Qty_Here=(old[0]["qty"], round(old[0]["qty"] + good, 6)))
        else:
            step.add("Stock_Places", Item_ID=job["item"], Warehouse_ID=there, Lot_ID=lot, Qty_Here=good)
        step.add("Stock_Trail", **{k: v for k, v in self.track(at, good, job["cost"], day, "MADE", "WO", order).items() if v is not None})
        try:
            return post()
        except Refused:
            if new:
                self.data.write([(f"DELETE FROM CASCADE_Lots WHERE Lot_ID = {new} AND Status = 'DRAFT'", 1)])
                self.data.wrote = False
            raise

    def made(self, order, good=None, bad=None, warehouse=None, day=None):
        job, parts, steps, places = self.job(order), self.parts(order), self.steps_of(order), self.places(warehouse)
        no, done = job["no"], job["good"] + job["bad"]
        if job["state"] == "PLANNED":
            raise Refused(f"{no} has not started. Give it its parts first")
        can = max(0.0, (steps[-1]["good"] if steps else job["qty"] - job["bad"]) - job["good"])
        lost = max(0.0, (sum(s["bad"] for s in steps) if steps else job["qty"] - job["good"]) - job["bad"])
        good = can if good is None else good
        bad = (lost if steps else 0.0) if bad is None else bad
        if not 0 <= good <= can + SMALL:
            raise Refused(f"{pieces(can, 'good ')} of {no} can go on the shelf now, not {good:g}")
        if not 0 <= bad <= lost + SMALL:
            raise Refused(f"{pieces(lost, 'scrapped ')} of {no} can be written off now, not {bad:g}")
        if good + bad <= SMALL:
            raise Refused(f"Nothing of {no} has passed its last step since the last time")
        now = done + good + bad
        if now > job["qty"] + SMALL:
            raise Refused(f"{no} is for {pieces(job['qty'])}, and that would make {now:g}")
        for p in parts:
            if (need := p["need"] * now / job["qty"]) > p["got"] + SMALL:
                raise Refused(f"{pieces(now)} need {need:g} of {p['sku']}, and {no} was given {p['got']:g}. Give it its parts first")
        there = warehouse or next((w for w, (code, _n) in places.items() if code == "MAIN"), None)
        if there is None:
            raise Refused("Say which warehouse they go to")
        self.ours(there, places[there][1], no)
        if not (day or job["due"]):
            raise Refused(f"{no} has no days, so say which day")
        day, step, whole_order = self.dated(day or as_day(job["due"])), Step(), now >= job["qty"] - SMALL
        if job["start"] and day < as_day(job["start"]):
            raise Refused(f"It cannot be made on {day}, before the order started on {job['start']}")
        if good:
            if row := self.ask(f"SELECT Stock_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {job['item']} AND Warehouse_ID = {there}"):
                step.change("Stock_Levels", "Stock_ID", whole(row[0][0]), Qty_OnHand=(num(row[0][1]), round(num(row[0][1]) + good, 6)))
            else:
                step.add("Stock_Levels", Item_ID=job["item"], Warehouse_ID=there, Qty_OnHand=good, Qty_Committed=0, Qty_OnOrder=0)
            step.add("Inventory_Movements", Item_ID=job["item"], Warehouse_ID=there, Movement_Type="RECEIPT", Qty=good, Unit_Cost=job["cost"], Reference_Type="WO", Reference_ID=order, Movement_Date=str(day))
        step.change("Work_Orders", "WO_ID", order, Qty_Completed=(job["good"], job["good"] + good), Qty_Scrapped=(job["bad"], job["bad"] + bad), Status=(job["state"], "COMPLETED" if whole_order else "IN_PROGRESS"),
                    **(dict(Completion_Date=("", str(day))) if whole_order else {}))
        used = round(self.in_process(job, parts, done) - self.in_process(job, parts, now), 2)
        shelf, scrap = round(good * job["cost"], 2), round(bad * job["cost"], 2)
        amounts = [("STOCK", shelf), ("SCRAP", scrap), ("PROCESS", -used), ("WORK", round(used - shelf - scrap, 2))]
        books = self.batch(step, lambda: self.post_all(step, day, "MANUFACTURING", "WF", f"Made on {no}", amounts), job, order, there, good, day)
        return [f"{no}: {good:g} of {job['sku']} on the shelf of {places[there][1]}" + (f", lot {no}" if good else ""), *([f"{bad:g} scrapped"] if bad else []),
                "The work order is completed" if whole_order else f"{pieces(job['qty'] - now)} still to be made", *books]
