"""A made-up 2026 for Cascade: what the shop, the buyers and the customers do, one working day at a time. cascade_year.py writes it down.

V1 gives the customers, vendors, items, prices, bills of material, routings and people. Everything else here is a guess, listed in year/README.md.
Money is counted in cents and hours in hundredths, so nothing is lost in rounding. The same seed gives the same year.
Status: review-needed.
"""
from __future__ import annotations

import datetime as dt
import random
from collections import defaultdict

from company_kit.workdays import Calendar

SEED, FIRST, LAST, ONE = 2026, dt.date(2026, 1, 1), dt.date(2026, 12, 31), dt.timedelta(days=1)
MAIN, SHIP = 1, 3
CASH, AR, STOCK, WIP, ASSETS, AP, EQUITY, SALES, COGS, PAYROLL, MATERIALS, OVERHEAD = range(1, 13)      # V1's account numbers
MOTOR, CASTING, CALIBRATION, COOLANT, BEARING, FASTENER = 5, 7, 18, 17, 4, 8

# Three people V1 does not have. V1's shop cannot make enough to pay V1's salaries.
HIRES = [dict(Employee_Code="E207", First_Name="Dale", Last_Name="Foster", Dept_ID=3, Position="Machinist", Hourly_Rate=33),
         dict(Employee_Code="E208", First_Name="Ines", Last_Name="Duarte", Dept_ID=3, Position="Assembler", Hourly_Rate=28),
         dict(Employee_Code="E209", First_Name="Wes", Last_Name="Calder", Dept_ID=3, Position="Subassembly Tech", Hourly_Rate=27)]
CREW = {1: (6, 17), 2: (7, 18), 3: (8,), 4: (19,), 5: (9,)}         # who works at each work center
SUBASSEMBLY = {11: (4, 35), 12: (4, 25), 13: (4, 30)}               # V1 has no routing for these: center, and hundredths of an hour each
# item: (keep at least, order or make this many, on the shelf on January 1). V1's own levels are for a few orders a month.
LEVELS = {1: (110, 100, 130), 2: (150, 120, 170), 3: (60, 100, 90), 4: (110, 200, 220), 5: (135, 60, 150), 6: (130, 100, 150), 7: (100, 80, 120), 8: (60, 150, 110), 9: (80, 120, 110),
          10: (150, 250, 260), 11: (30, 30, 40), 12: (30, 30, 40), 13: (30, 30, 40), 14: (12, 15, 30), 15: (14, 20, 30), 16: (14, 20, 30), 17: (3, 6, 5)}
BUY_FROM = {1: 1, 2: 2, 3: 3, 4: 3, 5: 4, 6: 4, 7: 2, 8: 1, 9: 6, 10: 5, 17: 6}
# customer: (orders a year, {item: (weight, least, most)}, pays this many days around the due date)
BUYERS = {1: (98, {14: (8, 3, 11), 15: (1, 2, 5)}, (-2, 3)), 2: (86, {15: (8, 4, 13), 14: (1, 2, 4)}, (0, 12)), 3: (102, {16: (5, 5, 18), 15: (4, 4, 12)}, (-3, 4)),
          4: (82, {14: (6, 2, 9), 15: (2, 2, 6), 16: (1, 3, 8)}, (0, 6)), 5: (70, {16: (7, 5, 16), 15: (1, 2, 5)}, (5, 20)), 6: (12, {}, (0, 0))}
SEASON = [7, 7, 9, 10, 10, 9, 7, 7, 8, 9, 9, 8]                    # percent of the year's orders; pumps and valves go out before summer
CARRIERS = [("UPS Freight", "1Z"), ("FedEx Freight", "FDX"), ("Oak Harbor", "OAK")]
MADE_FOR_ORDER = 9                                                  # a line of this many gets a work order of its own
# What goes wrong in this year.
MOTORS_LATE = (dt.date(2026, 5, 4), dt.date(2026, 6, 5), 24)        # motors expected between these days come this many workdays late
BAD_CASTINGS = (dt.date(2026, 8, 3), dt.date(2026, 9, 11), .45)     # valve bodies received between these days: this share is turned away, once
CNC_DOWN = (dt.date(2026, 10, 12), dt.date(2026, 10, 20))           # the machining center stands still
STOPS_PAYING = (5, dt.date(2026, 9, 8), dt.date(2026, 11, 16))      # this customer pays nothing between these days


class Year:
    def __init__(self, v1, seed=SEED, last=LAST):
        self.last = last                                            # an earlier day leaves that day's work undone: cascade_today.py
        self.r, self.v1, self.cal = random.Random(seed), v1, Calendar(FIRST - 30 * ONE, LAST + 200 * ONE)
        self.T = defaultdict(list)
        self.items = {r["Item_ID"]: r for r in v1["Items"]}
        self.cost = {i: round(r["Standard_Cost"] * 100) for i, r in self.items.items()}
        self.parts = defaultdict(list)
        makes = {r["BOM_ID"]: r["Item_ID"] for r in v1["BOM_Headers"]}
        self.bom = {item: b for b, item in makes.items()}
        for r in v1["BOM_Details"]:
            self.parts[makes[r["BOM_ID"]]].append((r["Component_Item_ID"], int(r["Qty_Per"])))
        self.steps = defaultdict(list)
        for r in v1["Routings"]:
            self.steps[r["Item_ID"]].append((r["Routing_ID"], r["Step_Number"], r["Center_ID"], round(r["Setup_Hours"] * 100), round(r["Run_Hours_Per"] * 100)))
        for item, (center, run) in SUBASSEMBLY.items():
            self.steps[item] = [(None, 10, center, 30, run)]
        self.customers, self.vendors = {r["Customer_ID"]: r for r in v1["Customers"]}, {r["Vendor_ID"]: r for r in v1["Vendors"]}
        self.price, self.lead = {(r["Vendor_ID"], r["Item_ID"]): round(r["Unit_Price"] * 100) for r in v1["Vendor_Items"]}, {r["Item_ID"]: 0 for r in v1["Items"]}
        for r in v1["Vendor_Items"]:
            if BUY_FROM.get(r["Item_ID"]) == r["Vendor_ID"]:
                self.lead[r["Item_ID"]] = r["Lead_Days"]
        self.people = [dict(r) for r in v1["Employees"]]
        for n, h in enumerate(HIRES, 17):
            self.people.append(dict(h, Employee_ID=n, Hire_Date="2025-11-03", Annual_Salary=None, Pay_Type="HOURLY", Status="ACTIVE", Reports_To=3,
                                    Email=f"{h['First_Name']}.{h['Last_Name']}@cascade.example".lower(), Phone=f"541-555-01{n - 1:02d}"))
        self.hand = defaultdict(int)
        self.arrivals, self.cash_in, self.delivered, self.to_invoice = defaultdict(list), defaultdict(list), defaultdict(list), []
        self.orders, self.works, self.buys, self.bills = [], [], [], []
        self.owes, self.bad_done = defaultdict(int), False
        self.hours = defaultdict(lambda: [0, 0])                    # person: regular and extra hours since the last pay day

    # -- writing things down
    def add(self, table, key, **row):
        row = {key: len(self.T[table]) + 1, **row}
        self.T[table].append(row)
        return row

    def log(self, paper, row_id, status, day):
        self.add("Status_Log", "Log_ID", Paper=paper, Paper_ID=row_id, Status=status, Changed_On=day.isoformat())

    def post(self, day, module, ref, about, *lines):
        """lines: (account, cents); a debit is plus, a credit is minus."""
        lines = [(a, c) for a, c in lines if c]
        assert lines and sum(c for _a, c in lines) == 0, (ref, lines)
        for account, c in lines:
            self.add("GL_Journal", "Journal_ID", Entry_Date=day.isoformat(), Account_ID=account, Description=about, Debit=max(c, 0) / 100, Credit=max(-c, 0) / 100,
                     Source_Module=module, Source_Ref=ref, Period=day.isoformat()[:7], Posted=1)
        self.add("GL_Entries", "Entry_ID", Entry_Date=day.isoformat(), Period=day.isoformat()[:7], Source_Module=module, Source_Ref=ref, Description=about,
                 Total=sum(c for _a, c in lines if c > 0) / 100, Line_Count=len(lines), Reversal_Of=0)

    def move(self, day, item, kind, qty, why, why_id, who):
        """Plus comes in, minus goes out. Finished goods lie in Shipping, the rest in Main."""
        self.hand[item] += qty
        assert self.hand[item] >= 0, (day, item, kind, qty)
        self.add("Inventory_Movements", "Movement_ID", Item_ID=item, Warehouse_ID=self.home(item), Movement_Type=kind, Qty=qty, Unit_Cost=self.cost[item] / 100,
                 Reference_Type=why, Reference_ID=why_id, Movement_Date=day.isoformat(), Created_By=who)

    @staticmethod
    def home(item):
        return SHIP if item in (14, 15, 16) else MAIN

    # -- the year
    def run(self):
        opening = 0
        for item, (_least, _lot, start) in LEVELS.items():
            self.move(FIRST, item, "ADJUST", start, "OB", 0, 2)
            opening += start * self.cost[item]
        self.post(FIRST, "FINANCE", "OPEN-2026", "Opening balances", (CASH, 42000000), (STOCK, opening), (ASSETS, 38000000), (EQUITY, -80000000 - opening))
        self.plan_orders()
        day = FIRST
        while day <= self.last:
            for ship in self.delivered.pop(day, ()):
                ship["Status"] = "DELIVERED"
                self.log("SHIP", ship["Shipment_ID"], "DELIVERED", day)
            if day in self.cal.index:
                self.workday(day)
            day += ONE
        self.finish()
        return self.T

    def workday(self, day):
        for delivery in self.arrivals.pop(day, ()):
            self.receive(day, *delivery)
        for ship in self.to_invoice:
            self.invoice(day, *ship)
        self.to_invoice = []
        for payment in self.cash_in.pop(day, ()):
            self.collect(day, *payment)
        for o in self.coming.pop(day, ()):
            self.take(day, **o)
        self.credit(day)
        self.release(day)
        self.shop(day)
        self.allocate(day)
        self.ship(day)
        self.plan_work(day)
        self.plan_buying(day)
        if day.weekday() == 3:
            self.pay_vendors(day)
        self.month(day)

    # -- orders
    def plan_orders(self):
        self.coming = defaultdict(list)
        for c, (n, wants, _pays) in BUYERS.items():
            for k in range(n):
                month = self.r.choices(range(1, 13), SEASON)[0] if wants else k + 1
                day = self.cal.on_or_after(dt.date(2026, month, self.r.randint(1, 28)))
                if day > LAST:
                    continue
                lines = []
                if not wants:
                    lines.append((CALIBRATION, self.r.randint(2, 6)))
                else:
                    for item in sorted({self.r.choices(list(wants), [w[0] for w in wants.values()])[0] for _ in range(1 if self.r.random() < .72 else 2)}):
                        lines.append((item, self.r.randint(*wants[item][1:])))
                    if self.r.random() < .14:
                        lines.append((CALIBRATION, self.r.randint(1, 4)))
                self.coming[day].append(dict(customer=c, lines=lines, wanted=day + self.r.randint(5, 9) * ONE if not wants else day + self.r.randint(10, 28) * ONE))

    def priced(self, customer, item, qty):
        best = [p for p in self.v1["Price_Lists"] if p["Item_ID"] == item and p["Customer_ID"] in (None, customer) and p["Min_Qty"] <= qty]
        return round(min(p["Price"] for p in best) * 100)

    def take(self, day, customer, lines, wanted):
        c, wanted, n = self.customers[customer], self.cal.on_or_after(wanted), len(self.orders) + 1
        rep = {1: 12, 2: 12, 3: 13, 4: 13, 5: 12, 6: 13}[customer]
        o = self.add("Sales_Orders", "SO_ID", SO_Number=f"SO-26{n:04d}", Customer_ID=customer, Order_Date=day.isoformat(), Required_Date=wanted.isoformat(), Ship_Date=None,
                     Status="NEW", Subtotal=0, Tax_Amount=0, Total_Amount=0, Sales_Rep_ID=rep, Ship_To_Address=f"{c['City']} dock", Notes=None)
        o = dict(row=o, customer=customer, day=day, wanted=wanted, lines=[], state="NEW")
        for k, (item, qty) in enumerate(lines, 1):
            price = self.priced(customer, item, qty)
            row = self.add("SO_Lines", "SOLine_ID", SO_ID=o["row"]["SO_ID"], Item_ID=item, Line_Number=k, Qty_Ordered=qty, Qty_Shipped=0, Qty_Backordered=0, Unit_Price=price / 100, Discount_Pct=0, Line_Total=qty * price / 100)
            o["lines"].append(dict(row=row, item=item, qty=qty, price=price, sent=0, held=0, making=0))
        o["total"] = sum(x["qty"] * x["price"] for x in o["lines"])
        o["row"]["Subtotal"] = o["row"]["Total_Amount"] = o["total"] / 100
        self.orders.append(o)
        self.log("SO", o["row"]["SO_ID"], "NEW", day)

    def status(self, o, status, day):
        if o["state"] != status:
            o["state"] = o["row"]["Status"] = status
            self.log("SO", o["row"]["SO_ID"], status, day)

    def credit(self, day):
        """A new order waits until the customer owes less than its limit."""
        for o in self.orders:
            if o["state"] == "NEW" and o["day"] < day and (self.owes[o["customer"]] <= round(self.customers[o["customer"]]["Credit_Limit"] * 100) or o["customer"] == 6):
                self.status(o, "CONFIRMED", day)
                for line in o["lines"]:
                    if line["qty"] >= MADE_FOR_ORDER and line["item"] in self.bom:
                        line["making"] = line["qty"]
                        self.new_work(day, line["item"], line["qty"], min(max(self.cal.add(o["wanted"], -3), self.cal.add(day, 6)), LAST + 40 * ONE), o)

    def open_orders(self):
        return sorted((o for o in self.orders if o["state"] in ("CONFIRMED", "PICKING")), key=lambda o: (o["wanted"], o["row"]["SO_ID"]))

    def free(self, item):
        return self.hand[item] - sum(x["held"] for o in self.open_orders() for x in o["lines"] if x["item"] == item)

    def allocate(self, day):
        free = {item: self.free(item) for item in (14, 15, 16)}
        for o in self.open_orders():
            if o["wanted"] > day + 12 * ONE:
                break
            for x in o["lines"]:
                if x["item"] in free:
                    take = min(free[x["item"]], x["qty"] - x["sent"] - x["held"] - x["making"])
                    x["held"] += take
                    free[x["item"]] -= take

    def ship(self, day):
        for o in self.open_orders():
            if o["wanted"] > day + 7 * ONE:
                break
            goods = [x for x in o["lines"] if x["item"] != CALIBRATION]
            need, held = sum(x["qty"] - x["sent"] for x in goods), sum(x["held"] for x in goods)
            if held < need and not (day >= o["wanted"] and held * 2 >= need):
                if day > o["wanted"] + 45 * ONE and not any(x["sent"] for x in goods) and not held and not any(x["making"] for x in goods):
                    self.status(o, "CANCELLED", day)
                continue
            if o["state"] != "PICKING":
                self.status(o, "PICKING", day)
                continue                                            # packed one workday, gone the next
            whole, n = held == need, len(self.T["Shipments"]) + 1
            carrier, mark = ("Internal", "INT") if o["customer"] == 6 else self.r.choice(CARRIERS)
            s = self.add("Shipments", "Shipment_ID", SO_ID=o["row"]["SO_ID"], Ship_Date=day.isoformat(), Carrier=carrier, Tracking_No=f"{mark}-26{n:05d}", Warehouse_ID=SHIP, Status="SHIPPED")
            self.log("SHIP", n, "SHIPPED", day)
            cost, bill = 0, 0
            for x in o["lines"]:
                qty = x["held"] if x["item"] != CALIBRATION else (x["qty"] - x["sent"] if whole else 0)
                if not qty:
                    continue
                self.add("Shipment_Lines", "Ship_Line_ID", Shipment_ID=n, SOLine_ID=x["row"]["SOLine_ID"], Qty_Shipped=qty)
                if x["item"] != CALIBRATION:
                    self.move(day, x["item"], "ISSUE", -qty, "SO", o["row"]["SO_ID"], 9)
                    cost += qty * self.cost[x["item"]]
                x["sent"] += qty
                x["held"] = 0
                x["row"]["Qty_Shipped"] = x["sent"]
                bill += qty * x["price"]
            if cost:
                self.post(day, "SALES", f"SH-26{n:04d}", f"Cost shipped {o['row']['SO_Number']}", (COGS, cost), (STOCK, -cost))
            self.to_invoice.append((o, bill))
            self.delivered[day + self.r.randint(1, 5) * ONE].append(s)
            if whole:
                o["row"]["Ship_Date"] = day.isoformat()
                self.status(o, "SHIPPED", day)
            for x in o["lines"]:
                x["row"]["Qty_Backordered"] = x["qty"] - x["sent"]

    # -- money from customers
    def invoice(self, day, o, amount):
        c, n = self.customers[o["customer"]], len(self.T["AR_Invoices"]) + 1
        due = day + int(c["Payment_Terms"][3:]) * ONE
        row = self.add("AR_Invoices", "AR_Invoice_ID", Customer_ID=o["customer"], Invoice_Number=f"AR-26{n:04d}", Invoice_Date=day.isoformat(), Due_Date=due.isoformat(),
                       Total_Amount=amount / 100, Amount_Paid=0, Status="OPEN", SO_ID=o["row"]["SO_ID"])
        bill = dict(row=row, o=o, total=amount, paid=0, times=0)
        self.bills.append(bill)
        self.owes[o["customer"]] += amount
        self.post(day, "SALES", row["Invoice_Number"], f"Invoice {o['row']['SO_Number']}", (AR, amount), (SALES, -amount))
        if o["state"] == "SHIPPED":
            self.status(o, "INVOICED", day)
        if o["customer"] == 6:
            return self.collect(day, bill, amount)
        least, most = BUYERS[o["customer"]][2]
        when = self.cal.on_or_after(max(due + self.r.randint(least, most) * ONE, day + ONE))
        if self.r.random() < .06:
            part = round(amount * self.r.choice((.4, .5, .6)) / 100) * 100
            self.expect(o["customer"], when, bill, part)
            self.expect(o["customer"], self.cal.add(when, 10), bill, amount - part)
        else:
            self.expect(o["customer"], when, bill, amount)

    def expect(self, customer, when, bill, amount):
        who, stops, starts = STOPS_PAYING
        if customer == who and stops <= when < starts:
            when = self.cal.add(starts, self.r.randint(0, 4))
        self.cash_in[when].append((bill, amount))

    def collect(self, day, bill, amount):
        row, o = bill["row"], bill["o"]
        bill["paid"] += amount
        bill["times"] += 1
        self.owes[o["customer"]] -= amount
        row["Amount_Paid"], row["Status"] = bill["paid"] / 100, "PAID" if bill["paid"] == bill["total"] else "PARTIAL"
        how = "CREDIT_CARD" if o["customer"] == 6 else {1: "ACH", 2: "CHECK", 3: "ACH", 4: "WIRE", 5: "CHECK"}[o["customer"]]
        n = len(self.T["AR_Payments"]) + 1
        self.add("AR_Payments", "Payment_ID", AR_Invoice_ID=row["AR_Invoice_ID"], Payment_Date=day.isoformat(), Amount=amount / 100, Method=how, Reference=f"RCT-26{n:04d}")
        ref = row["Invoice_Number"] + (f"-{bill['times']}" if bill["times"] > 1 else "")
        self.post(day, "FINANCE", ref, f"Cash received {row['Invoice_Number']}", (CASH, amount), (AR, -amount))
        mine = [b for b in self.bills if b["o"] is o]
        if o["state"] == "INVOICED" and all(b["paid"] == b["total"] for b in mine):
            self.status(o, "CLOSED", day)

    # -- making
    def new_work(self, day, item, qty, due, o=None):
        n = len(self.works) + 1
        note = f"For {o['row']['SO_Number']}" if o else ("Subassembly for stock" if item in SUBASSEMBLY else "For stock")
        row = self.add("Work_Orders", "WO_ID", WO_Number=f"WO-26{n:04d}", Item_ID=item, BOM_ID=self.bom.get(item), Qty_Ordered=qty, Qty_Completed=0, Qty_Scrapped=0, Status="PLANNED",
                       Priority=3 if o else 5, Start_Date=None, Due_Date=due.isoformat(), Completion_Date=None, SO_ID=o["row"]["SO_ID"] if o else None, Notes=note)
        w = dict(row=row, item=item, qty=qty, due=due, o=o, state="PLANNED", at=0, scrap=0, spent=0, mats=[], ops=[], moved=None)
        for part, per in self.parts[item]:
            w["mats"].append((part, per * qty, self.add("WO_Materials", "WO_Material_ID", WO_ID=n, Item_ID=part, Qty_Required=per * qty, Qty_Issued=0, Warehouse_ID=MAIN)))
        for routing, step, center, setup, run in self.steps[item]:
            op = self.add("WO_Operations", "WO_Op_ID", WO_ID=n, Routing_ID=routing, Step_Number=step, Center_ID=center, Status="PENDING", Actual_Hours=0, Qty_Good=0, Qty_Scrap=0)
            w["ops"].append(dict(row=op, center=center, left=round((setup + run * qty) * self.r.uniform(.93, 1.1)), hours=0))
        self.works.append(w)
        self.log("WO", n, "PLANNED", day)

    def set_work(self, w, status, day):
        w["state"] = w["row"]["Status"] = status
        self.log("WO", w["row"]["WO_ID"], status, day)

    def waiting(self):
        return sorted((w for w in self.works if w["state"] == "PLANNED"), key=lambda w: (w["due"], w["row"]["WO_ID"]))

    def release(self, day):
        """Work starts when every part for it is on the shelf. Parts go to the most urgent work first."""
        for w in self.waiting():
            if w["due"] > self.cal.add(day, 14) or any(self.hand[part] < qty for part, qty, _row in w["mats"]):
                continue
            n, cost = w["row"]["WO_ID"], 0
            for part, qty, row in w["mats"]:
                self.move(day, part, "ISSUE", -qty, "WO", n, 9)
                row["Qty_Issued"] = qty
                cost += qty * self.cost[part]
            w["spent"] = cost
            if cost:
                self.post(day, "MANUFACTURING", w["row"]["WO_Number"], "Parts issued to work order", (WIP, cost), (STOCK, -cost))
            self.set_work(w, "RELEASED", day)

    def shop(self, day):
        """Each center works its most urgent order that has come that far. An order does one step a day at most."""
        busy, moved = defaultdict(int), set()
        for center, crew in CREW.items():
            queue = sorted((w for w in self.works if w["state"] in ("RELEASED", "IN_PROGRESS") and w["ops"][w["at"]]["center"] == center),
                           key=lambda w: (w["due"], w["row"]["WO_ID"]))
            queue = [w for w in queue if w["row"]["WO_ID"] not in moved]
            waiting = sum(w["ops"][w["at"]]["left"] for w in queue)
            extra = 200 if waiting > 3 * 800 * len(crew) else 0
            left = {p: 800 + extra for p in crew}
            if center == 1 and CNC_DOWN[0] <= day <= CNC_DOWN[1]:
                left = {p: 0 for p in crew}
            for w in queue:
                op = w["ops"][w["at"]]
                for p in crew:
                    hours = min(left[p], op["left"])
                    if not hours:
                        continue
                    if w["state"] == "RELEASED":
                        w["row"]["Start_Date"] = day.isoformat()
                        self.set_work(w, "IN_PROGRESS", day)
                    op["row"]["Status"] = "IN_PROGRESS"
                    self.card(day, p, hours, busy[p], w["row"]["WO_ID"], center)
                    busy[p] += hours
                    left[p] -= hours
                    op["left"] -= hours
                    op["hours"] += hours
                if op["left"] == 0:
                    moved.add(w["row"]["WO_ID"])
                    self.step_done(day, w, op)
        for p in self.people:
            n = p["Employee_ID"]
            if p["Pay_Type"] == "HOURLY" and busy[n] < 800:
                self.card(day, n, 800 - busy[n], busy[n], None, None)

    def card(self, day, person, hours, before, wo, center):
        regular = min(hours, max(0, 800 - before))
        self.hours[person][0] += regular
        self.hours[person][1] += hours - regular
        dept = self.people[person - 1]["Dept_ID"]
        self.add("Time_Cards", "TimeCard_ID", Employee_ID=person, Work_Date=day.isoformat(), Hours_Regular=regular / 100, Hours_OT=(hours - regular) / 100, WO_ID=wo, Center_ID=center,
                 Cost_Center=self.v1["Departments"][dept - 1]["Cost_Center"], Approved=1)

    def step_done(self, day, w, op):
        if w["at"] == 0 and self.r.random() < .09:
            w["scrap"] = 1
            op["row"]["Qty_Scrap"] = 1
        op["row"].update(Status="COMPLETED", Actual_Hours=op["hours"] / 100, Qty_Good=w["qty"] - w["scrap"])
        n = w["row"]["WO_ID"]
        if op["center"] == 3:
            test, least, most, ok = {14: (4, 6, 9.5, (6.6, 9)), 15: (2, 18, 22, (18.5, 21.6)), 16: (3, 0, .5, (.05, .45))}[w["item"]]
            if self.r.random() < .06 and not w.get("held"):         # the first try fails: two more hours, tomorrow
                w["held"] = True
                self.quality(day, test, "WO", n, most + .1 * most, "HOLD", "Retest tomorrow")
                op["left"] = 200
                op["row"]["Status"] = "IN_PROGRESS"
                return
            self.quality(day, test, "WO", n, self.r.uniform(*ok), "PASS", "Within limits")
        w["at"] += 1
        if w["at"] < len(w["ops"]):
            return
        good = w["qty"] - w["scrap"]
        w["row"].update(Qty_Completed=good, Qty_Scrapped=w["scrap"], Completion_Date=day.isoformat())
        self.move(day, w["item"], "RECEIPT", good, "WO", n, 9)
        made = w["qty"] * self.cost[w["item"]]
        self.post(day, "MANUFACTURING", w["row"]["WO_Number"] + "-F", "Work order finished", (STOCK, good * self.cost[w["item"]]), (MATERIALS, w["scrap"] * self.cost[w["item"]]),
                  (WIP, -w["spent"]), (OVERHEAD, w["spent"] - made))
        self.set_work(w, "COMPLETED", day)
        if w["o"]:                                                  # goods made for an order are kept for it
            line = next(x for x in w["o"]["lines"] if x["item"] == w["item"])
            line["making"], line["held"] = 0, line["held"] + min(good, line["qty"] - line["sent"] - line["held"])

    def quality(self, day, test, why, why_id, value, result, note):
        self.add("Quality_Results", "Result_ID", Test_ID=test, Reference_Type=why, Reference_ID=why_id, Test_Date=day.isoformat(), Measured_Value=round(value, 2), Pass_Fail=result,
                 Inspector_ID=self.r.choice((10, 11)), Notes=note)

    def plan_work(self, day):
        for item in (14, 15, 16, 11, 12, 13):
            least, lot, _start = LEVELS[item]
            coming = sum(w["qty"] for w in self.works if w["item"] == item and w["state"] not in ("COMPLETED",) and not w["o"])
            if item in SUBASSEMBLY:
                have = self.hand[item] + coming - sum(q for w in self.waiting() for part, q, _r in w["mats"] if part == item)
            else:
                have = self.free(item) + coming - sum(x["qty"] - x["sent"] - x["held"] - x["making"] for o in self.open_orders() for x in o["lines"] if x["item"] == item)
            while have < least:
                self.new_work(day, item, lot, self.cal.add(day, 5 if item in SUBASSEMBLY else 9))
                have += lot

    # -- buying
    def plan_buying(self, day):
        basket = defaultdict(list)
        for item, vendor in BUY_FROM.items():
            least, lot, _start = LEVELS[item]
            have = self.hand[item] + sum(x["qty"] - x["came"] for b in self.buys for x in b["lines"] if x["item"] == item and b["open"]) - sum(
                q for w in self.waiting() for part, q, _r in w["mats"] if part == item)
            lots = 0
            while have + lots * lot < least:
                lots += 1
            if lots:
                basket[vendor].append((item, lots * lot))
        for vendor, lines in sorted(basket.items()):
            n, lead = len(self.buys) + 1, max(self.lead[i] for i, _q in lines)
            expected = self.cal.on_or_after(day + lead * ONE)
            total = sum(q * self.price[vendor, i] for i, q in lines)
            row = self.add("Purchase_Orders", "PO_ID", PO_Number=f"PO-26{n:04d}", Vendor_ID=vendor, Order_Date=day.isoformat(), Expected_Date=expected.isoformat(), Status="SENT",
                           Total_Amount=total / 100, Approved_By=3, Notes=None)
            b = dict(row=row, vendor=vendor, lines=[], open=True, due=0)
            for k, (item, qty) in enumerate(lines, 1):
                line = self.add("PO_Lines", "POLine_ID", PO_ID=n, Item_ID=item, Line_Number=k, Qty_Ordered=qty, Qty_Received=0, Unit_Price=self.price[vendor, item] / 100, Line_Total=qty * self.price[vendor, item] / 100)
                b["lines"].append(dict(row=line, item=item, qty=qty, came=0))
            self.buys.append(b)
            self.log("PO", n, "SENT", day)
            slip = self.r.choices((-1, 0, 1, 2, 4), {"A": (2, 7, 2, 1, 0), "B": (1, 5, 3, 2, 1), "C": (0, 4, 3, 2, 2)}[self.vendors[vendor]["Rating"]])[0]
            if any(i == MOTOR for i, _q in lines) and MOTORS_LATE[0] <= expected <= MOTORS_LATE[1]:
                slip = MOTORS_LATE[2]
            when = max(self.cal.add(expected, slip), self.cal.add(day, 1))
            for x in b["lines"]:
                if x["qty"] >= 100 and self.r.random() < .12:       # some come in two deliveries
                    half = x["qty"] // 2
                    self.arrivals[when].append((b, x, half))
                    self.arrivals[self.cal.add(when, 4)].append((b, x, x["qty"] - half))
                else:
                    self.arrivals[when].append((b, x, x["qty"]))

    def receive(self, day, b, x, qty):
        bad = max(1, round(qty * self.r.uniform(.01, .04))) if self.r.random() < .07 and qty >= 20 else 0
        if x["item"] == CASTING and not self.bad_done and BAD_CASTINGS[0] <= day <= BAD_CASTINGS[1]:
            bad, self.bad_done = round(qty * BAD_CASTINGS[2]), True
        good, po, item, who = qty - bad, b["row"], x["item"], self.r.choice((10, 11))
        row = self.add("Receiving", "Receipt_ID", PO_ID=po["PO_ID"], POLine_ID=x["row"]["POLine_ID"], Receipt_Date=day.isoformat(), Qty_Received=qty, Qty_Accepted=good, Qty_Rejected=bad, Inspector_ID=who,
                       Warehouse_ID=MAIN, Status="PARTIAL" if bad else "ACCEPTED")
        if item == BEARING:
            self.quality(day, 1, "RECEIPT", row["Receipt_ID"], 52.08 if bad else self.r.uniform(51.96, 52.04), "FAIL" if bad else "PASS", "Some turned away" if bad else "Bearing lot accepted")
        x["came"] += good
        x["row"]["Qty_Received"] = x["came"]
        amount = good * self.price[b["vendor"], item]
        b["due"] += amount
        self.move(day, item, "RECEIPT", good, "PO", po["PO_ID"], 9)
        self.post(day, "PROCUREMENT", f"RC-26{row['Receipt_ID']:04d}", f"Received {po['PO_Number']}", (STOCK, amount), (AP, -amount))
        if bad:                                                     # the vendor sends new ones
            self.arrivals[self.cal.add(day, max(4, self.lead[item] * 5 // 7 - 4))].append((b, x, bad))
        if all(y["came"] == y["qty"] for y in b["lines"]):
            b["open"], po["Status"] = False, "RECEIVED"
            self.log("PO", po["PO_ID"], "RECEIVED", day)
            n = len(self.T["AP_Invoices"]) + 1
            due = day + int(self.vendors[b["vendor"]]["Payment_Terms"][3:]) * ONE
            b["bill"] = self.add("AP_Invoices", "AP_Invoice_ID", Vendor_ID=b["vendor"], Invoice_Number=f"VB-26{n:04d}", Invoice_Date=day.isoformat(), Due_Date=due.isoformat(), Total_Amount=b["due"] / 100,
                                 Amount_Paid=0, Status="OPEN", PO_ID=po["PO_ID"])
        elif po["Status"] == "SENT":
            po["Status"] = "PARTIAL"
            self.log("PO", po["PO_ID"], "PARTIAL", day)

    def pay_vendors(self, day):
        for b in self.buys:
            bill = b.get("bill")
            if bill and bill["Status"] == "OPEN" and bill["Due_Date"] < (day + 7 * ONE).isoformat():
                n = len(self.T["AP_Payments"]) + 1
                check = b["vendor"] in (3, 6)
                self.add("AP_Payments", "Payment_ID", AP_Invoice_ID=bill["AP_Invoice_ID"], Payment_Date=day.isoformat(), Amount=b["due"] / 100, Method="CHECK" if check else "ACH", Check_Number=str(10250 + n) if check else f"ACH-26{n:04d}")
                bill.update(Amount_Paid=b["due"] / 100, Status="PAID")
                b["row"]["Status"] = "CLOSED"
                self.log("PO", b["row"]["PO_ID"], "CLOSED", day)
                self.post(day, "FINANCE", bill["Invoice_Number"], f"Paid {bill['Invoice_Number']}", (AP, b["due"]), (CASH, -b["due"]))

    # -- pay, rent, counting
    def month(self, day):
        after = self.cal.add(day, 1)
        ends = after.month != day.month
        if ends or day.day <= 15 < after.day:
            self.payroll(day, ends)
        if not ends:
            return
        mark = f"{day:%y%m}"
        self.post(day, "FINANCE", f"MOH-{mark}", "Rent, power and insurance", (OVERHEAD, 780000), (CASH, -780000))
        self.post(day, "FINANCE", f"DEP-{mark}", "Wear of machines", (OVERHEAD, 420000), (ASSETS, -420000))
        if self.hand[COOLANT]:
            self.move(day, COOLANT, "ISSUE", -1, "OH", 300, 16)
            self.post(day, "MANUFACTURING", f"CLT-{mark}", "Coolant used", (OVERHEAD, self.cost[COOLANT]), (STOCK, -self.cost[COOLANT]))
        if day.month % 3 == 0:                                      # four times a year the small parts are counted
            diff = 0
            for item in (3, 4, 8, 9, 10):
                off = self.r.choice((-4, -3, -2, -1, 0, 0, 1))
                if off and self.hand[item] + off >= 0:
                    self.move(day, item, "ADJUST", off, "CT", day.month // 3, 9)
                    diff += off * self.cost[item]
            if diff:
                self.post(day, "MANUFACTURING", f"CNT-{mark}", "Count of small parts", (STOCK, diff), (MATERIALS, -diff))

    def payroll(self, day, ends):
        start = day.replace(day=16 if ends else 1)
        stop = (day.replace(day=28) + 4 * ONE).replace(day=1) - ONE if ends else day.replace(day=15)
        total = 0
        for p in self.people:
            if p["Pay_Type"] == "HOURLY":
                regular, extra = self.hours.pop(p["Employee_ID"], [0, 0])
                rate = round(p["Hourly_Rate"] * 100)
                gross = round((regular + extra * 1.5) * rate / 100)
            else:
                regular, extra, gross = None, None, round(p["Annual_Salary"] * 100 / 24)
            federal, state, fica, other = round(gross * .12), round(gross * .06), round(gross * .0765), 5000
            n = len(self.T["Payroll_Runs"]) + 1
            self.add("Payroll_Runs", "Payroll_ID", Employee_ID=p["Employee_ID"], Period_Start=start.isoformat(), Period_End=stop.isoformat(), Hours_Regular=None if regular is None else regular / 100,
                     Hours_OT=None if extra is None else extra / 100, Gross_Pay=gross / 100, Tax_Federal=federal / 100, Tax_State=state / 100, Tax_FICA=fica / 100, Deductions=other / 100,
                     Net_Pay=(gross - federal - state - fica - other) / 100, Run_Date=day.isoformat(), Check_Number=f"PR-26-{n:05d}")
            total += gross
        self.post(day, "HR", f"PR-{day:%y%m}{'B' if ends else 'A'}", "Pay and what is withheld", (PAYROLL, total), (CASH, -total))

    def finish(self):
        """What the shelf says on the last day, and what V1 gave."""
        for w in self.works:
            for op in w["ops"]:
                op["row"]["Actual_Hours"] = op["hours"] / 100
        for item in LEVELS:
            promised = sum(x["qty"] - x["sent"] for o in self.open_orders() for x in o["lines"] if x["item"] == item) + sum(q for w in self.waiting() for part, q, _r in w["mats"] if part == item)
            coming = sum(x["qty"] - x["came"] for b in self.buys if b["open"] for x in b["lines"] if x["item"] == item) + sum(
                w["qty"] - w["scrap"] for w in self.works if w["item"] == item and w["state"] != "COMPLETED")
            self.add("Stock_Levels", "Stock_ID", Item_ID=item, Warehouse_ID=self.home(item), Bin_Location=f"{'S' if self.home(item) == SHIP else 'A'}-{item:02d}", Qty_OnHand=self.hand[item], Qty_Committed=promised,
                     Qty_OnOrder=coming, Last_Count_Date="2026-12-31" if self.last == LAST and item in (3, 4, 8, 9, 10) else None)
        for t in ("Departments", "Warehouses", "Work_Centers", "GL_Accounts", "Customers", "Vendors", "Vendor_Items", "Price_Lists", "BOM_Headers", "BOM_Details", "Routings", "Quality_Tests"):
            self.T[t] = [dict(r) for r in self.v1[t]]
        self.T["Employees"] = self.people
        self.T["Items"] = [dict(r, Reorder_Point=LEVELS[r["Item_ID"]][0], Reorder_Qty=LEVELS[r["Item_ID"]][1]) if r["Item_ID"] in LEVELS else dict(r) for r in self.v1["Items"]]
        for m in range(1, 13):
            end = (dt.date(2026, m, 28) + 4 * ONE).replace(day=1) - ONE
            closed = m < self.last.month
            self.T["GL_Periods"].append(dict(Period=f"2026-{m:02d}", Start_Date=f"2026-{m:02d}-01", End_Date=end.isoformat(), Status="CLOSED" if closed else "OPEN",
                                             Closed_Date=self.cal.add(end + ONE, 4).isoformat() if closed else None, Closed_By="caleb.norris" if closed else None))
