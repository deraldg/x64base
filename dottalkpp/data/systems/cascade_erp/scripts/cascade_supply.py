#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's supply chain: the plan, orders made from it, and goods moved between warehouses
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_supply_test.py
"""Cascade V2's supply chain. It works on the app's own copy; V1's sealed tables are never opened here.

make_plan() is the planning itself, with no database in it. Supply reads the tables, writes what a step decides, and says
what it did. Every rule, in order:

  WHAT WE HAVE    stock on hand in every warehouse but the quality hold (code QA), without the lots that are on hold or have
                  expired (cascade_places.py). Qty_Committed and Qty_OnOrder of
                  Stock_Levels are not used: in V1's rows they do not agree with its own orders.
  WHAT IS COMING  the rest of each open purchase order and work order, and goods on the road between warehouses. One that
                  arrives after it is needed still counts, and the plan says to ask for it sooner.
  WHAT IS NEEDED  the rest of each open sales order on its required date; material a work order still waits for; and the
                  forecast. A month's orders use up that month's forecast, so nothing is counted twice. What is left of it is
                  needed in four parts, on day 1, 8, 15 and 22.
  WHEN TO ORDER   when what is left would fall below the item's reorder point.
  HOW MANY        enough to be back at the reorder point, and at least the item's reorder quantity and the vendor's minimum.
  MAKE OR BUY     an item with an active bill of material, or of type WIP or FINISHED, is made; the others are bought.
  WHEN TO START   lead days (calendar days) before it is needed, never before the plan's first day. If that is too late, the
                  order says by how many days. What goes into a made item is needed on the day its order starts.

A late part does not push its parent's date back, and no work center's hours are counted.
The idea of planning from needs, stock, orders and lead times is the trade's own (MRP, Joseph Orlicky, 1975).
"""
from __future__ import annotations

import datetime as dt
import itertools
import math
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from cascade_money import Money, rounded  # noqa: E402
from cascade_places import SMALL, Places, num, whole  # noqa: E402
from company_kit.steps import Refused, as_day, literal  # noqa: E402

TABLES = ("Items", "Warehouses", "Stock_Levels", "Inventory_Movements", "BOM_Headers", "BOM_Details", "Routings", "Vendors", "Vendor_Items",
          "Sales_Orders", "SO_Lines", "Purchase_Orders", "PO_Lines", "Work_Orders", "WO_Materials", "WO_Operations",
          "Forecasts", "Forecast_Lines", "Supply_Plans", "Planned_Orders", "Stock_Transfers", "Transfer_Lines", "Carriers", "Loads")
HOLD = "QA"                                 # the warehouse whose stock may not be used
WEEKS = (1, 8, 15, 22)
SALE_DONE, PO_DONE, WO_DONE = ("SHIPPED", "CLOSED", "CANCELLED"), ("RECEIVED", "CLOSED", "CANCELLED"), ("COMPLETED", "CLOSED", "CANCELLED")


def days(n):
    return f"{n} day" + ("" if n == 1 else "s")


# ------------------------------------------------------------------ the planning, with no database in it
def parents_first(items, recipes):
    """Items in an order where whatever is made comes before what goes into it."""
    out, state = [], {}

    def visit(i, above):
        if state.get(i) == 2:
            return
        if state.get(i) == 1:
            raise Refused("A bill of material goes round in a circle: " + " > ".join(items[x]["sku"] for x in [*above[above.index(i):], i]))
        state[i] = 1
        for part, _per in recipes.get(i, ()):
            visit(part, [*above, i])
        state[i] = 2
        out.append(i)
    for i in sorted(items):
        visit(i, [])
    return out[::-1]


def make_plan(items, stock, needs, coming, recipes, start):
    """items {id: sku, lead, floor, lot, make}; stock {id: qty}; needs and coming [(id, day, qty, why)]; recipes {id: [(part, qty for one)]}.
    Returns (orders, sooner): orders to start, and [(id, why, its day, the day it is needed)] for what should come sooner."""
    wanted, due_in, orders, sooner = defaultdict(list), defaultdict(list), [], []
    for i, day, qty, why in needs:
        wanted[i].append((max(day, start), qty, why))
    for i, day, qty, why in coming:
        due_in[i].append((max(day, start), qty, why))
    for i in parents_first(items, recipes):
        it = items[i]
        left, arriving = stock.get(i, 0.0), sorted(due_in[i])
        for day, qty, why in sorted([(start, 0.0, "Reorder point"), *wanted[i]], key=lambda n: n[0]):
            left -= qty
            while arriving and (arriving[0][0] <= day or left < it["floor"] - SMALL):
                when, more, what = arriving.pop(0)
                if when > day and left < -SMALL:
                    sooner.append((i, what, when, day))
                left += more
            if left < it["floor"] - SMALL:
                make = math.ceil(max(it["floor"] - left, it["lot"]) - SMALL)
                begin = max(start, day - dt.timedelta(it["lead"]))
                due = begin + dt.timedelta(it["lead"])
                orders.append(dict(item=i, make=it["make"], qty=make, start=begin, due=due, needed=day, late=(due - day).days, why=why))
                left += make
                for part, per in recipes.get(i, ()):
                    wanted[part].append((begin, make * per, it["sku"]))
    return sorted(orders, key=lambda o: (o["start"], o["item"], o["due"])), sooner


def forecast_needs(lines, ordered, start, end):
    """[(item, day, qty, why)] of a forecast, less what customers already ordered for the same month."""
    out = []
    for item, period, qty in lines:
        try:
            first = as_day(period + "-01")
        except ValueError:
            raise Refused(f"A line of the forecast has the month {period or '(empty)'}. Write it as 2026-04") from None
        left, done = max(0.0, qty - ordered.get((item, period), 0.0)), 0
        for n, d in enumerate(WEEKS, 1):
            part = math.ceil(left * n / len(WEEKS) - SMALL) if n < len(WEEKS) else left
            day = first.replace(day=d)
            if part > done and start <= day <= end:
                out.append((item, day, part - done, f"Forecast {period}"))
            done = part
    return out


# ------------------------------------------------------------------ the steps, on the app's tables
class Entry:
    """What a form's answer needs to know of a step: its day, and that no step here writes in the books."""

    def __init__(self, day):
        self.day, self.rows = day, defaultdict(list)


class Supply(Places, Money):
    T = [*(f"CASCADE_{t}" for t in TABLES), *Places.T, *Money.T]

    def __init__(self, data):
        self.data, self.ask = data, data.ask

    # ---- who may do a step. cascade_rights.py fills these in. Without it, everybody may
    def allowed(self, right, day, asks=(), paper="", but=()):
        pass

    def two_people(self, forms, paper, did, right, day, party=""):
        pass

    def note(self, paper="", party="", amount=0.0, right="", note=""):
        pass

    def may_approve(self, by, who, day):
        return True

    def dated(self, day):
        self.entry = Entry(day)
        return day

    # ---- writing. The engine gives a new row its key when it is saved, and nobody can know it before
    @staticmethod
    def rows(table, rows):
        """Statements of up to 8 rows. An empty value is left out of its row: these tables do not take NULL."""
        out, rows = [], [{k: v for k, v in r.items() if v is not None} for r in rows]
        while rows:
            some = [r for r, _n in zip(itertools.takewhile(lambda r: list(r) == list(rows[0]), rows), range(8))]
            rows = rows[len(some):]
            out.append((f"INSERT INTO CASCADE_{table} ({', '.join(some[0])}) VALUES " + ", ".join("(" + ", ".join(map(literal, r.values())) + ")" for r in some), len(some)))
        return out

    def write(self, *new):
        """New rows, and everything that carries their keys. Each of new is (table, its key, the row, a column nobody else has the value of, rest),
        and rest(key) gives the statements that go with it. The new rows are saved first, as DRAFT, and get their Status in the same transaction as
        all the rest. So a step that is cut off leaves a DRAFT with nothing under it, which nothing here counts."""
        drafts = [q for table, _key, row, _name, _rest in new for q in self.rows(table, [{**row, "Status": "DRAFT"}])]
        self.data._transaction([*drafts, *(q for *_, rest in new for q in rest(1))], "ROLLBACK")         # the rehearsal, with any key
        if self.data.only_try:
            return
        self.data.write(drafts)
        keys = [whole(self.ask(f"SELECT MAX({key}) FROM CASCADE_{table} WHERE {name} = {literal(row[name])} AND Status = 'DRAFT'")[0][0]) for table, key, row, name, _rest in new]
        try:
            self.data.write([q for n, (table, key, row, _name, rest) in zip(keys, new)
                             for q in [*rest(n), (f"UPDATE CASCADE_{table} SET Status = {literal(row['Status'])} WHERE {key} = {n}", 1)]])
        except RuntimeError:
            self.data.write([(f"DELETE FROM CASCADE_{table} WHERE {key} = {n}", 1) for n, (table, key, *_) in zip(keys, new)])
            raise

    def number(self, table, column, letters, day, skip=0):
        """The next number of a series, such as PO-260007. skip: how many of them this step took already."""
        start = f"{letters}-{day:%y}"
        used = [r[0] for r in self.ask(f"SELECT {column} FROM CASCADE_{table}") if (r[0] or "").startswith(start)]
        return f"{start}{max([int(u[len(start):]) for u in used if u[len(start):].isdigit()], default=0) + 1 + skip:04d}"

    # ---- reading
    def items(self):
        makes = {whole(r[0]) for r in self.ask("SELECT Item_ID FROM CASCADE_BOM_Headers WHERE Status = 'ACTIVE'")}
        out = {}
        for i, sku, text, kind, lead, floor, lot in self.ask("SELECT Item_ID, SKU, Description, Item_Type, Lead_Days, Reorder_Point, Reorder_Qty FROM CASCADE_Items WHERE Item_Type <> 'SERVICE'"):
            i = whole(i)
            out[i] = dict(sku=sku, text=text, lead=whole(lead) or 0, floor=num(floor), lot=num(lot), make=i in makes or kind in ("WIP", "FINISHED"), vendor=None, price=0.0, least=0.0)
        # the vendor we prefer, else the cheapest. A price is in the vendor's own money, and the newest rate is good enough to compare
        money = {whole(v): whole(c) for v, c in self.ask("SELECT Vendor_ID, Currency_ID FROM CASCADE_Vendors")}
        newest = {whole(c): num(r) for c, r, _d in self.ask("SELECT Currency_ID, Exchange_Rate, Rate_Date FROM CASCADE_Exchange_Rates ORDER BY Rate_Date")}
        about = lambda v, price: self.worth(num(price), money.get(whole(v)), newest.get(money.get(whole(v))))  # noqa: E731
        for i, v, price, lead, least, _first in sorted(self.ask("SELECT Item_ID, Vendor_ID, Unit_Price, Lead_Days, Min_Order_Qty, Is_Preferred FROM CASCADE_Vendor_Items"),
                                                        key=lambda r: (-num(r[5]), about(r[1], r[2]))):
            it = out.get(whole(i))
            if it and not it["make"] and it["vendor"] is None:
                it.update(vendor=whole(v), money=money.get(whole(v)), price=num(price), least=num(least), lead=whole(lead) or 0, lot=max(it["lot"], num(least)))
        return out

    def recipe(self, item):
        """(the number of the item's active bill of material, [(part, how many for one, scrap included)]). The newest one counts."""
        found = self.ask(f"SELECT BOM_ID FROM CASCADE_BOM_Headers WHERE Item_ID = {item} AND Status = 'ACTIVE' ORDER BY Effective_Date DESC, BOM_ID DESC")
        if not found:
            return None, []
        bom = whole(found[0][0])
        return bom, [(whole(p), num(q) * (1 + num(s) / 100)) for p, q, s in self.ask(
            f"SELECT Component_Item_ID, Qty_Per, Scrap_Pct FROM CASCADE_BOM_Details WHERE BOM_ID = {bom} ORDER BY Sequence")]

    def stock(self, day=None):
        out, held = defaultdict(float), self.held(day)
        for i, w, q in self.ask(f"SELECT s.Item_ID, s.Warehouse_ID, s.Qty_OnHand FROM CASCADE_Stock_Levels s JOIN CASCADE_Warehouses w ON w.Warehouse_ID = s.Warehouse_ID WHERE w.Warehouse_Code <> '{HOLD}'"):
            out[whole(i)] += num(q) - held.get((whole(i), whole(w)), 0.0)
        return out

    def open_work(self, items, start, end):
        """(what is needed, what is coming, {(item, month): what customers ordered}), from the orders there are."""
        needs, coming, ordered = [], [], defaultdict(float)
        day = lambda text, otherwise: as_day(text) if text else otherwise  # noqa: E731
        for i, no, want, state, qty, sent in self.ask("SELECT l.Item_ID, o.SO_Number, o.Required_Date, o.Status, l.Qty_Ordered, l.Qty_Shipped "
                                                      "FROM CASCADE_SO_Lines l JOIN CASCADE_Sales_Orders o ON o.SO_ID = l.SO_ID"):
            i = whole(i)
            if state == "CANCELLED" or i not in items:
                continue
            ordered[i, (want or "")[:7]] += num(qty)
            if state not in SALE_DONE and num(qty) > num(sent) and day(want, start) <= end:
                needs.append((i, day(want, start), num(qty) - num(sent), no))
        for i, no, due, state, qty, came in self.ask("SELECT l.Item_ID, o.PO_Number, o.Expected_Date, o.Status, l.Qty_Ordered, l.Qty_Received "
                                                     "FROM CASCADE_PO_Lines l JOIN CASCADE_Purchase_Orders o ON o.PO_ID = l.PO_ID"):
            if state not in PO_DONE and num(qty) > num(came):
                coming.append((whole(i), day(due, start), num(qty) - num(came), no))
        begins = {}
        for w, i, no, state, qty, done, lost, begin, due in self.ask("SELECT WO_ID, Item_ID, WO_Number, Status, Qty_Ordered, Qty_Completed, Qty_Scrapped, Start_Date, Due_Date FROM CASCADE_Work_Orders"):
            left, i = num(qty) - num(done) - num(lost), whole(i)
            if state in WO_DONE or state == "DRAFT" or i not in items:
                continue
            ready = day(due, start)
            begins[w] = (day(begin, ready - dt.timedelta(items[i]["lead"])), no)
            if left > 0:
                coming.append((i, ready, left, no))
        for w, i, need, got in self.ask("SELECT WO_ID, Item_ID, Qty_Required, Qty_Issued FROM CASCADE_WO_Materials"):
            if w in begins and num(need) > num(got) and begins[w][0] <= end:
                needs.append((whole(i), begins[w][0], num(need) - num(got), begins[w][1]))
        for i, no, due, qty in self.ask("SELECT l.Item_ID, t.Transfer_Number, t.Arrive_Date, l.Qty_Sent FROM CASCADE_Transfer_Lines l JOIN CASCADE_Stock_Transfers t ON t.Transfer_ID = l.Transfer_ID "
                                        f"JOIN CASCADE_Warehouses w ON w.Warehouse_ID = t.To_Warehouse_ID WHERE t.Status = 'SENT' AND w.Warehouse_Code <> '{HOLD}'"):
            coming.append((whole(i), day(due, start), num(qty), no))
        return needs, coming, ordered

    # ---- a plan
    def plan(self, forecast, start=None, ahead=None, name=""):
        found = self.ask(f"SELECT Forecast_Name, From_Date, To_Date FROM CASCADE_Forecasts WHERE Forecast_ID = {forecast}")
        if not found:
            raise Refused(f"There is no forecast {forecast}")
        title, first, last = found[0]
        if not (start or first):
            raise Refused(f"{title} has no first day, so say which day the plan starts")
        start = self.dated(start or as_day(first))
        if ahead is None:
            ahead = (as_day(last) - start).days if last else 90
        if ahead != int(ahead) or not 1 <= ahead <= 730:
            raise Refused(f"A plan looks 1 to 730 whole days ahead, not {ahead:g}")
        ahead = int(ahead)
        end, items = start + dt.timedelta(ahead), self.items()
        recipes = {i: self.recipe(i)[1] for i, it in items.items() if it["make"]}
        recipes = {i: [p for p in parts if p[0] in items] for i, parts in recipes.items()}
        needs, coming, ordered = self.open_work(items, start, end)
        lines = [(whole(i), period, num(q)) for i, period, q in self.ask(f"SELECT Item_ID, Period, Qty_Forecast FROM CASCADE_Forecast_Lines WHERE Forecast_ID = {forecast}")]
        orders, sooner = make_plan(items, self.stock(start), needs + forecast_needs([x for x in lines if x[0] in items], ordered, start, end), coming, recipes, start)
        name = name.strip() or f"Plan of {start}"
        if len(name.encode()) > 40:
            raise Refused("The name of a plan can be 40 letters long")
        old = [whole(r[0]) for r in self.ask("SELECT Plan_ID FROM CASCADE_Supply_Plans WHERE Status = 'CURRENT'")]

        def rest(n):
            return [*self.rows("Planned_Orders", [dict(
                Plan_ID=n, Item_ID=o["item"], Make_Or_Buy="MAKE" if o["make"] else "BUY", Qty_Planned=o["qty"], Start_Date=str(o["start"]), Due_Date=str(o["due"]), Needed_By=str(o["needed"]),
                Days_Late=o["late"], Needed_For=o["why"], Vendor_ID=items[o["item"]]["vendor"], Status="PLANNED") for o in orders]),
                *[(f"UPDATE CASCADE_Supply_Plans SET Status = 'REPLACED' WHERE Plan_ID = {p}", 1) for p in old]]
        self.write(("Supply_Plans", "Plan_ID", dict(Plan_Name=name, Forecast_ID=forecast, Run_Date=str(start), Days_Ahead=ahead, Status="CURRENT"), "Plan_Name", rest))
        late, made = [o for o in orders if o["late"]], sum(o["make"] for o in orders)
        said = [f"{name}: {start} to {end}, for {title}", f"{len(orders)} orders to start: {made} to make and {len(orders) - made} to buy"]
        if late:
            said += ["", f"{len(late)} of them cannot be there in time:"] + [f"  {items[o['item']]['sku']}: {o['qty']} needed {o['needed']}, there {o['due']}, {days(o['late'])} late" for o in late]
        if sooner:
            said += ["", "Ask for these sooner:"] + [f"  {what}: {items[i]['sku']} comes {when}, needed {need}" for i, what, when, need in sooner]
        lost = sorted({items[o["item"]]["sku"] for o in orders if not (recipes.get(o["item"]) if o["make"] else items[o["item"]]["vendor"])})
        if lost:
            said += ["", "Planned, but nobody can order them yet. No bill of material or no vendor: " + ", ".join(lost)]
        if old:
            said += ["", "The plan before this one is now marked REPLACED"]
        return said

    def order(self, planned, day=None):
        """A planned order becomes a purchase order or a work order."""
        found = self.ask("SELECT o.Plan_ID, o.Item_ID, o.Make_Or_Buy, o.Qty_Planned, o.Start_Date, o.Due_Date, o.Status, p.Status, o.Order_Number FROM CASCADE_Planned_Orders o "
                         f"JOIN CASCADE_Supply_Plans p ON p.Plan_ID = o.Plan_ID WHERE o.Planned_Order_ID = {planned}")
        if not found:
            raise Refused(f"There is no planned order {planned}")
        plan, item, way, qty, start, due, state, plan_state, made = found[0]
        if state != "PLANNED":
            raise Refused(f"Planned order {planned} is already {made or state}")
        if plan_state != "CURRENT":
            raise Refused(f"Planned order {planned} is of an older plan. Use the newest one")
        item, qty, day, items = whole(item), num(qty), self.dated(day or as_day(start)), self.items()
        it, note = items[item], f"Plan {whole(plan)}, order {planned}"
        ready = day + dt.timedelta(it["lead"])
        done = lambda no: (f"UPDATE CASCADE_Planned_Orders SET Status = 'ORDERED', Order_Number = '{no}' WHERE Planned_Order_ID = {planned} AND Status = 'PLANNED'", 1)  # noqa: E731
        if way == "BUY":
            if it["vendor"] is None:
                raise Refused(f"No vendor sells us {it['sku']}. Add one under Purchasing, Vendors, Vendor items")
            no, total = self.number("Purchase_Orders", "PO_Number", "PO", day), round(qty * it["price"], 2)
            firm, coin = self.firm(), self.coin(it["money"])
            rate = self.rate(coin["id"], firm, day)
            total = rounded(total, coin["decimals"])
            self.allowed("ORDER", day, [(f"V{it['vendor']}", total, coin["id"])], no)
            self.write(("Purchase_Orders", "PO_ID", dict(Company_ID=firm["id"], Currency_ID=coin["id"], Exchange_Rate=rate, PO_Number=no, Vendor_ID=it["vendor"], Order_Date=str(day), Expected_Date=str(ready), Status="SENT", Total_Amount=total, Notes=note[:21]),
                       "PO_Number", lambda n: [*self.rows("PO_Lines", [dict(PO_ID=n, Item_ID=item, Line_Number=1, Qty_Ordered=qty, Qty_Received=0, Unit_Price=it["price"], Line_Total=total)]), done(no)]))
            vendor = self.ask(f"SELECT Vendor_Name FROM CASCADE_Vendors WHERE Vendor_ID = {it['vendor']}")[0][0]
            said = [f"Purchase order {no}: {qty:g} of {it['sku']} from {vendor}, {self.show(total, coin['id'])}", *self.said_rate(coin["id"], firm, rate), f"Expected {ready}"]
        else:
            no, parts, steps = self.work_order(item, it["sku"], qty, day, ready, note, lambda n, no: [done(no)])
            said = [f"Work order {no}: make {qty:g} of {it['sku']}, {parts} materials and {steps} operations", f"Starts {day}, due {ready}"]
        if ready > as_day(due):
            said.append(f"That is {days((ready - as_day(due)).days)} later than the plan says")
        return said

    def work_order(self, item, sku, qty, day, ready, note="", also=lambda n, no: [], sale=None):
        """A new work order with its materials and operations. also: what else is written with it. Returns (its number, how many materials, how many operations)."""
        bom, parts = self.recipe(item)
        if not parts:
            raise Refused(f"{sku} has no active bill of material with parts in it, so nobody knows what to make it from")
        main = whole(self.ask("SELECT MIN(Warehouse_ID) FROM CASCADE_Warehouses WHERE Warehouse_Code = 'MAIN'")[0][0])
        steps = [(whole(r), whole(s), whole(c)) for r, s, c in self.ask(f"SELECT Routing_ID, Step_Number, Center_ID FROM CASCADE_Routings WHERE Item_ID = {item} ORDER BY Step_Number")]
        no = self.number("Work_Orders", "WO_Number", "WO", day)
        self.write(("Work_Orders", "WO_ID", dict(WO_Number=no, Item_ID=item, BOM_ID=bom, Qty_Ordered=qty, Qty_Completed=0, Qty_Scrapped=0, Status="PLANNED", Priority=5,
                                                Start_Date=str(day), Due_Date=str(ready), SO_ID=sale, Notes=note[:31] or None), "WO_Number", lambda n: [
            *self.rows("WO_Materials", [dict(WO_ID=n, Item_ID=p, Qty_Required=round(per * qty, 6), Qty_Issued=0, Warehouse_ID=main) for p, per in parts]),
            *self.rows("WO_Operations", [dict(WO_ID=n, Routing_ID=r, Step_Number=s, Center_ID=c, Status="PENDING", Actual_Hours=0, Qty_Good=0, Qty_Scrap=0) for r, s, c in steps]), *also(n, no)]))
        return no, len(parts), len(steps)

    # ---- goods between warehouses
    def send(self, here, there, goods, day, arrive=None, carrier=None, freight=None):
        """Goods leave a warehouse. They are in neither until they arrive."""
        names = {whole(r[0]): r[1] for r in self.ask("SELECT Warehouse_ID, Warehouse_Name FROM CASCADE_Warehouses")}
        if here not in names or there not in names:
            raise Refused("There is no such warehouse")
        if here == there:
            raise Refused("The goods are there already: both warehouses are the same")
        if not goods:
            raise Refused("Say what to send")
        self.dated(day)
        if arrive and arrive < day:
            raise Refused(f"They cannot arrive on {arrive}, before they leave on {day}")
        if freight is not None and carrier is None:
            raise Refused("Say who carries it, so the freight has a load to go on")
        if freight is not None and not 0 <= freight < 1e9:
            raise Refused("The freight must be 0 or more")
        arrive, skus, lines, off = arrive or day + dt.timedelta(1), {}, [], []
        for i, qty in goods:
            found = self.ask(f"SELECT i.SKU, i.Standard_Cost, s.Stock_ID, s.Qty_OnHand FROM CASCADE_Items i LEFT JOIN CASCADE_Stock_Levels s ON s.Item_ID = i.Item_ID AND s.Warehouse_ID = {here} WHERE i.Item_ID = {i}")
            if not found:
                raise Refused(f"There is no item {i}")
            sku, cost, stock, have = found[0]
            if not 0 < qty < 1e9:
                raise Refused(f"How many of {sku}? It must be more than 0")
            if num(have) < qty - SMALL:
                raise Refused(f"{sku}: {qty:g} to send and {num(have):g} in {names[here]}")
            skus[sku] = qty
            lines.append((i, qty, num(cost)))
            off.append((f"UPDATE CASCADE_Stock_Levels SET Qty_OnHand = Qty_OnHand - {qty!r} WHERE Stock_ID = {whole(stock)}", 1))
        outs = lambda n: [(i, here, q, c, "TR", n) for i, q, c in lines]  # noqa: E731
        self.taken(outs(1), day)            # refused here, before anything is saved
        whose = self.firms_of()
        if whose[here] != whose[there]:     # the goods change hands, so both companies' books say it (cascade_company.py)
            return self.send_over(here, there, names, lines, skus, day, arrive, carrier, freight)
        no = self.number("Stock_Transfers", "Transfer_Number", "TR", day)
        load = self.number("Loads", "Load_Number", "LD", day) if carrier is not None else None

        def rest(n):
            out = [*self.rows("Transfer_Lines", [dict(Transfer_ID=n, Line_Number=k, Item_ID=i, Qty_Sent=q, Qty_Arrived=0) for k, (i, q, _c) in enumerate(lines, 1)]), *off,
                   *self.moves(n, day, here, [(i, -q, c) for i, q, c in lines])]
            places, trail = self.taken(outs(n), day)
            out += [(f"UPDATE CASCADE_Stock_Places SET Qty_Here = {now!r} WHERE Place_ID = {p}", 1) for p, _had, now in places] + self.rows("Stock_Trail", trail)
            if load:
                out += self.rows("Loads", [dict(Load_Number=load, Carrier_ID=carrier, Transfer_ID=n, Pickup_Date=str(day), Delivery_Date=str(arrive), Freight_Cost=freight, Status="ON THE WAY")])
            return out
        self.write(("Stock_Transfers", "Transfer_ID", dict(Transfer_Number=no, From_Warehouse_ID=here, To_Warehouse_ID=there, Ship_Date=str(day), Arrive_Date=str(arrive), Status="SENT"), "Transfer_Number", rest))
        return [f"Transfer {no}: from {names[here]} to {names[there]}, there on {arrive}", *(f"  {q:g} of {s}" for s, q in skus.items()), *([f"Load {load}"] if load else [])]

    def put(self, there, goods):
        """Goods onto the shelf of a warehouse, also when it never had them before."""
        shelf = {whole(i): whole(s) for i, s in self.ask(f"SELECT Item_ID, Stock_ID FROM CASCADE_Stock_Levels WHERE Warehouse_ID = {there}")}
        return [*((f"UPDATE CASCADE_Stock_Levels SET Qty_OnHand = Qty_OnHand + {q!r} WHERE Stock_ID = {shelf[i]}", 1) for i, q in goods if i in shelf),
                *self.rows("Stock_Levels", [dict(Item_ID=i, Warehouse_ID=there, Qty_OnHand=q, Qty_Committed=0, Qty_OnOrder=0) for i, q in goods if i not in shelf])]

    def into(self, goods, day, what, paper=None, ref=None):
        """Goods into places, also new ones: [(a place's item, wh, bin and lot, how many, unit cost)]. The shelf is not changed here."""
        there, more = {(p["item"], p["wh"], p["bin"], p["lot"]): p["id"] for p in self.places_of()}, defaultdict(float)
        for p, qty, _cost in goods:
            more[p["item"], p["wh"], p["bin"], p["lot"]] += qty
        return [*((f"UPDATE CASCADE_Stock_Places SET Qty_Here = Qty_Here + {q!r} WHERE Place_ID = {there[k]}", 1) for k, q in more.items() if k in there),
                *self.rows("Stock_Places", [dict(Item_ID=i, Warehouse_ID=w, Bin_ID=b, Lot_ID=lot, Qty_Here=q) for (i, w, b, lot), q in more.items() if (i, w, b, lot) not in there]),
                *self.rows("Stock_Trail", [self.track(p, qty, cost, day, what, paper, ref) for p, qty, cost in goods])]

    def moves(self, transfer, day, warehouse, goods):
        return self.rows("Inventory_Movements", [dict(Item_ID=i, Warehouse_ID=warehouse, Movement_Type="TRANSFER", Qty=q, Unit_Cost=c, Reference_Type="TR", Reference_ID=transfer, Movement_Date=str(day))
                                                 for i, q, c in goods])

    def arrived(self, transfer, day=None):
        """All of a transfer is put on the shelves it was sent to."""
        found = self.ask(f"SELECT Transfer_Number, Status, Ship_Date, Arrive_Date, To_Warehouse_ID, From_Company_ID FROM CASCADE_Stock_Transfers WHERE Transfer_ID = {transfer}")
        if not found:
            raise Refused(f"There is no transfer {transfer}")
        no, state, sent, expected, there, seller = found[0]
        if state != "SENT":
            raise Refused(f"Transfer {no} is {state}, so it cannot arrive now")
        there, day = whole(there), self.dated(day or as_day(expected))
        if day < as_day(sent):
            raise Refused(f"It cannot arrive on {day}, before it left on {sent}")
        goods = [(whole(i), num(q), num(c), sku) for i, q, c, sku in self.ask(
            f"SELECT l.Item_ID, l.Qty_Sent, i.Standard_Cost, i.SKU FROM CASCADE_Transfer_Lines l JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID WHERE l.Transfer_ID = {transfer} ORDER BY l.Line_Number")]
        if whole(seller):
            return self.arrived_over(transfer, no, whole(seller), there, goods, day)
        todo = self.put(there, [(i, q) for i, q, _c, _s in goods])
        todo += self.moves(transfer, day, there, [(i, q, c) for i, q, c, _s in goods])
        # a lot keeps its number on the road. It is in no bin until it is put away
        todo += self.into([(dict(item=whole(i), wh=there, bin=None, lot=whole(lot)), -num(q), num(c)) for i, lot, q, c in self.ask(
            f"SELECT Item_ID, Lot_ID, Qty, Unit_Cost FROM CASCADE_Stock_Trail WHERE Reference_Type = 'TR' AND Reference_ID = {transfer} AND What = 'TAKEN' AND Lot_ID > 0 ORDER BY Trail_ID")], day, "ARRIVED", "TR", transfer)
        todo.append((f"UPDATE CASCADE_Transfer_Lines SET Qty_Arrived = Qty_Sent WHERE Transfer_ID = {transfer}", len(goods)))
        todo.append((f"UPDATE CASCADE_Stock_Transfers SET Status = 'ARRIVED', Arrive_Date = '{day}' WHERE Transfer_ID = {transfer}", 1))
        if loads := self.ask(f"SELECT Load_ID FROM CASCADE_Loads WHERE Transfer_ID = {transfer}"):
            todo.append((f"UPDATE CASCADE_Loads SET Status = 'DELIVERED', Delivery_Date = '{day}' WHERE Transfer_ID = {transfer}", len(loads)))
        self.data.write(todo)
        return [f"Transfer {no} has arrived", *(f"  {q:g} of {s}" for _i, q, _c, s in goods)]
