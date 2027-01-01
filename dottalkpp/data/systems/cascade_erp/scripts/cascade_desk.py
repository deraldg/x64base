"""What is to be done at Cascade today, and what each button writes. No database is opened here: cascade_today.py reads the tables and writes the steps.

look() turns the tables into tasks. A task is ready, or it waits and says for what. step() turns a task and the worker's answers into one Step: the
rows that change, the new rows, and the entry for the ledger. The same Step is shown before the button is pressed and written after it.

  WHO         WHAT                     WHEN IT SHOWS                                                  IN THE LEDGER
  Warehouse   receive a delivery       expected today or before, and not all here                     Inventory / Accounts Payable
  Warehouse   ship an order            wanted within 7 days; goods go to the earliest date first       Cost of Goods Sold / Inventory
  Shop        start a work order       due within 14 workdays, and every part is on the shelf         Work In Process / Inventory
  Shop        finish a work order      every step but its last is done                                Inventory, scrap / Work In Process, overhead
  Office      send an invoice          more was shipped than invoiced                                 Accounts Receivable / Sales Revenue
  Office      take in a payment        due today or before                                            Cash / Accounts Receivable
  Office      pay a bill               due within 10 days                                             Accounts Payable / Cash

The accounts, references and states are those of cascade_year_rules.py, so the year and the work of today read the same. Money is counted in cents.
Status: review-needed.
"""
from __future__ import annotations

import datetime as dt
import hashlib
import json
from collections import defaultdict

from cascade_year_rules import AP, AR, CARRIERS, CASH, COGS, MATERIALS, OVERHEAD, SALES, STOCK, WIP
from company_kit.steps import Refused

READS = ("Customers", "Items", "Vendors", "GL_Accounts", "GL_Entries", "Stock_Levels", "Sales_Orders", "SO_Lines", "Shipments", "Shipment_Lines", "AR_Invoices", "AR_Payments",
         "Work_Orders", "WO_Materials", "WO_Operations", "Purchase_Orders", "PO_Lines", "Receiving", "AP_Invoices", "AP_Payments")
KEY = dict(Customers="Customer_ID", Items="Item_ID", Vendors="Vendor_ID", GL_Accounts="Account_ID", GL_Entries="Entry_ID", Stock_Levels="Stock_ID", Sales_Orders="SO_ID",
           SO_Lines="SOLine_ID", Shipments="Shipment_ID", Shipment_Lines="Ship_Line_ID", AR_Invoices="AR_Invoice_ID", AR_Payments="Payment_ID", Work_Orders="WO_ID", WO_Materials="WO_Material_ID",
           WO_Operations="WO_Op_ID", Purchase_Orders="PO_ID", PO_Lines="POLine_ID", Receiving="Receipt_ID", AP_Invoices="AP_Invoice_ID", AP_Payments="Payment_ID")
WHO = dict(receive="Warehouse", ship="Warehouse", start="Shop", finish="Shop", invoice="Office", payment="Office", bill="Office")
VERB = dict(receive="Put on the shelf", ship="Ship it", start="Start it", finish="Finish it", invoice="Send the invoice", payment="Take it in", bill="Pay it")
CLERK = dict(Warehouse=9, Shop=9, Office=16)                        # V1's people: Created_By of a stock movement
ACH, CHECK, INSPECTOR = "ACH", (3, 6), 10
PAYS_BY = {1: "ACH", 2: "CHECK", 3: "ACH", 4: "WIRE", 5: "CHECK", 6: "CREDIT_CARD"}


def cents(x):
    return round((x or 0) * 100)


def many(n, one):
    return f"{n:g} {one}" + ("" if n == 1 else "s")


def usd(c):
    return f"${c / 100:,.2f}"


class Step:
    """One press of a button: everything it writes, or nothing."""

    def __init__(self, title):
        self.title, self.sets, self.new, self.entry, self.papers, self.shelf = title, [], [], None, [], []

    def change(self, table, row, **to):
        """Each field with the value it has now, so a row somebody else changed in between is noticed."""
        self.sets.append((table, KEY[table], row[KEY[table]], {k: (row[k], v) for k, v in to.items() if row[k] != v}))

    def lines(self, names):
        return [dict(account=names[a]["Account_Code"], name=names[a]["Account_Name"], debit=max(c, 0) / 100, credit=max(-c, 0) / 100) for a, c in (self.entry or (0, 0, 0, []))[3]]

    def seal(self):
        """What the worker saw. The button sends it back, and nothing else is written."""
        return hashlib.sha256(json.dumps([self.sets, self.new, self.entry]).encode()).hexdigest()[:16]


class Desk:
    def __init__(self, T, today, calendar):
        """T: the rows of each table of READS. today: a date. calendar: the company's workdays."""
        self.T, self.today, self.day, self.cal = T, today, today.isoformat(), calendar
        self.by = {t: {r[KEY[t]]: r for r in rows} for t, rows in T.items()}
        self.of = {}
        for t, key in (("SO_Lines", "SO_ID"), ("Shipments", "SO_ID"), ("Shipment_Lines", "Shipment_ID"), ("AR_Invoices", "SO_ID"), ("AR_Payments", "AR_Invoice_ID"), ("WO_Materials", "WO_ID"), ("WO_Operations", "WO_ID"),
                       ("PO_Lines", "PO_ID"), ("Receiving", "POLine_ID")):
            self.of[t] = defaultdict(list)
            for r in T[t]:
                self.of[t][r[key]].append(r)
        self.shelf = {r["Item_ID"]: r for r in T["Stock_Levels"]}
        self.tasks = self.look()

    def next(self, table):
        return max(self.by[table], default=0) + 1

    def days(self, n):
        return (self.today + dt.timedelta(n)).isoformat()

    def item(self, i):
        return self.by["Items"][i]["Description"]

    def cost(self, i):
        return cents(self.by["Items"][i]["Standard_Cost"])

    def short(self, item, n, how, days):
        """What is missing, and when more should come."""
        day = dt.date.fromisoformat(min(days)) if days else None
        return f"{n:g} x {self.item(item)} short" + (f", more {how}, {'was ' if day < self.today else ''}due {day:%B} {day.day}" if day else ", and no more on the way")

    def customer(self, o):
        return self.by["Customers"][o["Customer_ID"]]["Customer_Name"]

    # ------------------------------------------------------------------ what is to be done
    def look(self):
        out = []

        def task(kind, key, due, title, about, wait="", ask=(), amount=0, **more):
            late = (self.today - dt.date.fromisoformat(due)).days
            out.append(dict(id=f"{kind}-{key}", kind=kind, who=WHO[kind], verb=VERB[kind], due=due, late=max(0, late), title=title, about=about, wait=wait, ask=list(ask), amount=amount, **more))
        number = lambda name, label, value, most, least=0: dict(name=name, label=label, value=value, least=least, most=most)  # noqa: E731

        for p in self.T["Purchase_Orders"]:
            if p["Status"] not in ("SENT", "PARTIAL") or p["Expected_Date"] > self.day:
                continue
            for x in self.of["PO_Lines"][p["PO_ID"]]:
                left = x["Qty_Ordered"] - x["Qty_Received"]
                if left > 0:
                    here = any(r["Receipt_Date"] == self.day for r in self.of["Receiving"][x["POLine_ID"]])
                    task("receive", x["POLine_ID"], p["Expected_Date"], f"{left:g} x {self.item(x['Item_ID'])}", f"{p['PO_Number']} from {self.by['Vendors'][p['Vendor_ID']]['Vendor_Name']}",
                         "The rest has not come yet" if here else "", [number("came", "How many came", left, left, 1), number("bad", "Turned away", 0, left)], round(left * cents(x["Unit_Price"])))

        free = {i: r["Qty_OnHand"] for i, r in self.shelf.items()}
        makes, comes = defaultdict(list), defaultdict(list)
        for w in self.T["Work_Orders"]:
            if w["Status"] in ("PLANNED", "RELEASED", "IN_PROGRESS"):
                makes[w["Item_ID"]].append(w["Due_Date"])
        for x in self.T["PO_Lines"]:
            if x["Qty_Received"] < x["Qty_Ordered"]:
                comes[x["Item_ID"]].append(self.by["Purchase_Orders"][x["PO_ID"]]["Expected_Date"])
        for o in sorted((o for o in self.T["Sales_Orders"] if o["Status"] in ("CONFIRMED", "PICKING") and o["Required_Date"] <= self.days(7)), key=lambda o: (o["Required_Date"], o["SO_ID"])):
            left = {x["SOLine_ID"]: x["Qty_Ordered"] - x["Qty_Shipped"] for x in self.of["SO_Lines"][o["SO_ID"]]}
            goods = [x for x in self.of["SO_Lines"][o["SO_ID"]] if x["Item_ID"] in self.shelf and left[x["SOLine_ID"]] > 0]
            short, ask = [], []
            for x in goods:
                n, have = left[x["SOLine_ID"]], max(0, free[x["Item_ID"]])
                free[x["Item_ID"]] = have - n                       # kept for this order, so a later one does not count on it
                ask.append(number(f"line{x['SOLine_ID']}", self.item(x["Item_ID"]), min(n, have), min(n, have)))
                if have < n:
                    short.append(self.short(x["Item_ID"], n - have, "being made", makes[x["Item_ID"]]))
            some = o["Required_Date"] <= self.day and sum(a["most"] for a in ask) * 2 >= sum(left[x["SOLine_ID"]] for x in goods)     # from the day it is wanted, half of it is better than nothing
            task("ship", o["SO_ID"], o["Required_Date"], f"{o['SO_Number']} to {self.customer(o)}", ", ".join(f"{left[x['SOLine_ID']]:g} x {self.item(x['Item_ID'])}" for x in self.of["SO_Lines"][o["SO_ID"]] if left[x["SOLine_ID"]] > 0),
                 "" if not short or some else "; ".join(short), [*ask, dict(name="carrier", label="Carrier", value="Internal" if o["Customer_ID"] == 6 else CARRIERS[o["SO_ID"] % 3][0],
                 choices=["Internal"] if o["Customer_ID"] == 6 else [c for c, _m in CARRIERS])], sum(round(left[x["SOLine_ID"]] * cents(x["Unit_Price"])) for x in self.of["SO_Lines"][o["SO_ID"]]), part=bool(short and some))

        # parts that ready orders need are finished goods, which no work order uses, so the two lists can share the shelf
        for w in sorted((w for w in self.T["Work_Orders"] if w["Status"] == "PLANNED" and w["Due_Date"] <= self.cal.add(self.today, 14).isoformat()), key=lambda w: (w["Due_Date"], w["WO_ID"])):
            short = [self.short(m["Item_ID"], m["Qty_Required"] - max(0, free[m["Item_ID"]]), "on order", comes[m["Item_ID"]] or makes[m["Item_ID"]]) for m in self.of["WO_Materials"][w["WO_ID"]] if free[m["Item_ID"]] < m["Qty_Required"]]
            if not short:
                for m in self.of["WO_Materials"][w["WO_ID"]]:
                    free[m["Item_ID"]] -= m["Qty_Required"]
            task("start", w["WO_ID"], w["Due_Date"], f"{w['Qty_Ordered']:g} x {self.item(w['Item_ID'])}", f"{w['WO_Number']}. {w['Notes'] or ''}".strip(), "; ".join(short), amount=sum(round(m["Qty_Required"] * self.cost(m["Item_ID"])) for m in self.of["WO_Materials"][w["WO_ID"]]))
        for w in self.T["Work_Orders"]:
            ops = self.of["WO_Operations"][w["WO_ID"]]
            if w["Status"] == "IN_PROGRESS" and ops and all(x["Status"] == "COMPLETED" for x in ops[:-1]):
                good = w["Qty_Ordered"] - sum(x["Qty_Scrap"] or 0 for x in ops)
                task("finish", w["WO_ID"], w["Due_Date"], f"{w['Qty_Ordered']:g} x {self.item(w['Item_ID'])}", f"{w['WO_Number']}. {w['Notes'] or ''}".strip(), ask=[number("good", "How many are good", good, good, 1)], amount=round(good * self.cost(w["Item_ID"])))

        for o in self.T["Sales_Orders"]:
            sent = self.of["Shipments"][o["SO_ID"]]
            if o["Status"] not in ("CLOSED", "CANCELLED") and sent and (owed := self.shipped(o) - sum(cents(i["Total_Amount"]) for i in self.of["AR_Invoices"][o["SO_ID"]])) > 0:
                task("invoice", o["SO_ID"], max(s["Ship_Date"] for s in sent), f"{o['SO_Number']} to {self.customer(o)}", "Shipped and not invoiced", amount=owed)
        for i in self.T["AR_Invoices"]:
            if i["Status"] != "PAID" and i["Due_Date"] <= self.day:
                owed = cents(i["Total_Amount"]) - cents(i["Amount_Paid"])
                task("payment", i["AR_Invoice_ID"], i["Due_Date"], f"{i['Invoice_Number']} from {self.by['Customers'][i['Customer_ID']]['Customer_Name']}", "Part of it is paid" if i["Amount_Paid"] else "Press it when the money is here", ask=[number("amount", "How much came, in dollars", owed / 100, owed / 100, .01)], amount=owed)
        for b in self.T["AP_Invoices"]:
            if b["Status"] == "OPEN" and b["Due_Date"] <= self.days(10):
                task("bill", b["AP_Invoice_ID"], b["Due_Date"], f"{b['Invoice_Number']} to {self.by['Vendors'][b['Vendor_ID']]['Vendor_Name']}", f"For {self.by['Purchase_Orders'][b['PO_ID']]['PO_Number']}", amount=cents(b["Total_Amount"]) - cents(b["Amount_Paid"]))
        return sorted(out, key=lambda t: (bool(t["wait"]), t["due"], t["id"]))

    def shipped(self, o):
        price = {x["SOLine_ID"]: cents(x["Unit_Price"]) for x in self.of["SO_Lines"][o["SO_ID"]]}
        return sum(round(x["Qty_Shipped"] * price[x["SOLine_ID"]]) for s in self.of["Shipments"][o["SO_ID"]] for x in self.of["Shipment_Lines"][s["Shipment_ID"]])

    # ------------------------------------------------------------------ what a button writes
    def step(self, task_id, answers):
        task = next((t for t in self.tasks if t["id"] == task_id), None)
        if not task:
            raise Refused("This is not on today's list any more. Somebody may have done it already")
        if task["wait"]:
            raise Refused(f"This has to wait. {task['wait']}")
        got = {}
        for a in task["ask"]:
            v = answers.get(a["name"], a["value"])
            if "choices" in a:
                if v not in a["choices"]:
                    raise Refused(f"{a['label']}: choose one from the list")
            else:
                try:
                    v = float(v)
                except (TypeError, ValueError):
                    raise Refused(f"{a['label']}: write a number") from None
                if not a["least"] <= v <= a["most"]:                # also refuses what is not a number, such as nan
                    raise Refused(f"{a['label']}: between {a['least']:g} and {a['most']:,.2f}".replace(".00", ""))
                if a["name"] == "amount":
                    if abs(v * 100 - round(v * 100)) > 1e-6:
                        raise Refused("There is nothing smaller than a cent")
                elif v != int(v):
                    raise Refused(f"{a['label']}: whole ones only")
            got[a["name"]] = v
        s = Step(f"{task['title']}")
        getattr(self, "do_" + task["kind"])(s, int(task_id.partition("-")[2]), got)
        return s

    def log(self, s, paper, row_id, status):
        s.new.append(("Status_Log", dict(Paper=paper, Paper_ID=row_id, Status=status, Changed_On=self.day)))

    def status(self, s, table, paper, row, to, **more):
        if row["Status"] != to:
            self.log(s, paper, row[KEY[table]], to)
            s.papers.append([row.get("SO_Number") or row.get("WO_Number") or row.get("PO_Number"), row["Status"], to])
        s.change(table, row, Status=to, **more)

    def move(self, s, item, kind, qty, why, why_id, who, **level):
        """Plus comes in, minus goes out. level: what else of the shelf's row changes, by how much."""
        row = self.shelf[item]
        if row["Qty_OnHand"] + qty < 0:
            raise Refused(f"{self.item(item)}: {-qty:g} to take and {row['Qty_OnHand']:g} on the shelf")
        s.change("Stock_Levels", row, Qty_OnHand=row["Qty_OnHand"] + qty, **{k: max(0, (row[k] or 0) + v) for k, v in level.items()})
        s.new.append(("Inventory_Movements", dict(Item_ID=item, Warehouse_ID=row["Warehouse_ID"], Movement_Type=kind, Qty=qty, Unit_Cost=self.cost(item) / 100, Reference_Type=why, Reference_ID=why_id,
                                                 Movement_Date=self.day, Created_By=CLERK[who])))
        s.shelf.append(dict(item=self.item(item), was=row["Qty_OnHand"], now=row["Qty_OnHand"] + qty, least=self.by["Items"][item]["Reorder_Point"]))

    @staticmethod
    def post(s, module, ref, about, *lines):
        """lines: (account, cents); a debit is plus, a credit is minus."""
        lines = [(a, c) for a, c in lines if c]
        if lines:
            assert sum(c for _a, c in lines) == 0, (ref, lines)
            s.entry = (module, ref, about, lines)

    def do_receive(self, s, key, got):
        x = self.by["PO_Lines"][key]
        p, n = self.by["Purchase_Orders"][x["PO_ID"]], self.next("Receiving")
        came, bad = got["came"], got["bad"]
        if bad > came:
            raise Refused("More turned away than came")
        good = came - bad
        s.new.append(("Receiving", dict(PO_ID=p["PO_ID"], POLine_ID=key, Receipt_Date=self.day, Qty_Received=came, Qty_Accepted=good, Qty_Rejected=bad, Inspector_ID=INSPECTOR,
                                        Warehouse_ID=self.shelf[x["Item_ID"]]["Warehouse_ID"], Status="PARTIAL" if bad else "ACCEPTED")))
        s.papers.append([f"Receipt {n}", None, f"{good:g} taken" + (f", {bad:g} turned away" if bad else "")])
        if good:
            s.change("PO_Lines", x, Qty_Received=x["Qty_Received"] + good)
            self.move(s, x["Item_ID"], "RECEIPT", good, "PO", p["PO_ID"], "Warehouse", Qty_OnOrder=-good)
            amount = round(good * cents(x["Unit_Price"]))
            self.post(s, "PROCUREMENT", f"RC-26{n:04d}", f"Received {p['PO_Number']}", (STOCK, amount), (AP, -amount))
        if all(y["Qty_Received"] + (good if y is x else 0) >= y["Qty_Ordered"] for y in self.of["PO_Lines"][p["PO_ID"]]):
            self.status(s, "Purchase_Orders", "PO", p, "RECEIVED")
            total = sum(round(r["Qty_Accepted"] * cents(y["Unit_Price"])) for y in self.of["PO_Lines"][p["PO_ID"]] for r in self.of["Receiving"][y["POLine_ID"]]) + amount
            due, no = self.days(int(self.by["Vendors"][p["Vendor_ID"]]["Payment_Terms"][3:])), f"VB-26{self.next('AP_Invoices'):04d}"
            s.new.append(("AP_Invoices", dict(Vendor_ID=p["Vendor_ID"], Invoice_Number=no, Invoice_Date=self.day, Due_Date=due, Total_Amount=total / 100, Amount_Paid=0, Status="OPEN", PO_ID=p["PO_ID"])))
            s.papers.append([f"Bill {no}", None, f"{usd(total)}, due {due}"])
        elif p["Status"] == "SENT" and good:
            self.status(s, "Purchase_Orders", "PO", p, "PARTIAL")

    def do_ship(self, s, key, got):
        o, n = self.by["Sales_Orders"][key], self.next("Shipments")
        lines = self.of["SO_Lines"][key]
        goods = {x["SOLine_ID"]: int(got[f"line{x['SOLine_ID']}"]) for x in lines if f"line{x['SOLine_ID']}" in got}
        left = {x["SOLine_ID"]: x["Qty_Ordered"] - x["Qty_Shipped"] for x in lines}
        whole = all(goods.get(k, v) == v for k, v in left.items())
        send = {k: goods.get(k, v if whole else 0) for k, v in left.items()}        # work with no goods in it goes with the last of the goods
        if not any(send.values()):
            raise Refused("Nothing to ship: every quantity is 0")
        carrier = got["carrier"]
        s.new.append(("Shipments", dict(SO_ID=key, Ship_Date=self.day, Carrier=carrier, Tracking_No=f"{dict(CARRIERS).get(carrier, 'INT')}-26{n:05d}", Warehouse_ID=3, Status="SHIPPED")))
        self.log(s, "SHIP", n, "SHIPPED")
        s.papers.append([f"Shipment {n}", None, f"Shipped with {carrier}"])
        cost = 0
        for x in lines:
            k, qty = x["SOLine_ID"], send[x["SOLine_ID"]]
            if qty:
                s.new.append(("Shipment_Lines", dict(Shipment_ID=n, SOLine_ID=k, Qty_Shipped=qty)))
                if k in goods:
                    self.move(s, x["Item_ID"], "ISSUE", -qty, "SO", key, "Warehouse", Qty_Committed=-qty)
                    cost += qty * self.cost(x["Item_ID"])
            s.change("SO_Lines", x, Qty_Shipped=x["Qty_Shipped"] + qty, Qty_Backordered=left[k] - qty)
        self.post(s, "SALES", f"SH-26{n:04d}", f"Cost shipped {o['SO_Number']}", (COGS, cost), (STOCK, -cost))
        if whole:
            self.status(s, "Sales_Orders", "SO", o, "SHIPPED", Ship_Date=self.day)
        else:
            self.status(s, "Sales_Orders", "SO", o, "PICKING")

    def do_start(self, s, key, _got):
        w, cost = self.by["Work_Orders"][key], 0
        for m in self.of["WO_Materials"][key]:
            qty = m["Qty_Required"]
            self.move(s, m["Item_ID"], "ISSUE", -qty, "WO", key, "Shop", Qty_Committed=-qty)
            s.change("WO_Materials", m, Qty_Issued=qty)
            cost += round(qty * self.cost(m["Item_ID"]))
        self.post(s, "MANUFACTURING", w["WO_Number"], "Parts issued to work order", (WIP, cost), (STOCK, -cost))
        self.status(s, "Work_Orders", "WO", w, "RELEASED")

    def do_finish(self, s, key, got):
        w, ops = self.by["Work_Orders"][key], self.of["WO_Operations"][key]
        good, qty, known = got["good"], w["Qty_Ordered"], sum(x["Qty_Scrap"] or 0 for x in ops)
        scrap, each = qty - good, self.cost(w["Item_ID"])
        spent = sum(round((m["Qty_Issued"] or 0) * self.cost(m["Item_ID"])) for m in self.of["WO_Materials"][key])
        s.change("WO_Operations", ops[-1], Status="COMPLETED", Qty_Good=good, Qty_Scrap=(ops[-1]["Qty_Scrap"] or 0) + scrap - known)
        self.move(s, w["Item_ID"], "RECEIPT", good, "WO", key, "Shop", Qty_OnOrder=-(qty - known))
        self.post(s, "MANUFACTURING", w["WO_Number"] + "-F", "Work order finished", (STOCK, round(good * each)), (MATERIALS, round(scrap * each)), (WIP, -spent), (OVERHEAD, spent - round(qty * each)))
        self.status(s, "Work_Orders", "WO", w, "COMPLETED", Qty_Completed=good, Qty_Scrapped=scrap, Completion_Date=self.day)

    def do_invoice(self, s, key, _got):
        o = self.by["Sales_Orders"][key]
        c = self.by["Customers"][o["Customer_ID"]]
        amount = self.shipped(o) - sum(cents(i["Total_Amount"]) for i in self.of["AR_Invoices"][key])
        no, due = f"AR-26{self.next('AR_Invoices'):04d}", self.days(int(c["Payment_Terms"][3:]))
        s.new.append(("AR_Invoices", dict(Customer_ID=o["Customer_ID"], Invoice_Number=no, Invoice_Date=self.day, Due_Date=due, Total_Amount=amount / 100, Amount_Paid=0, Status="OPEN", SO_ID=key)))
        s.papers.append([f"Invoice {no}", None, f"{usd(amount)}, due {due}"])
        self.post(s, "SALES", no, f"Invoice {o['SO_Number']}", (AR, amount), (SALES, -amount))
        if o["Status"] == "SHIPPED":
            self.status(s, "Sales_Orders", "SO", o, "INVOICED")

    def do_payment(self, s, key, got):
        i, amount = self.by["AR_Invoices"][key], cents(got["amount"])
        o, paid, times = self.by["Sales_Orders"][i["SO_ID"]], cents(i["Amount_Paid"]) + amount, len(self.of["AR_Payments"][key]) + 1
        whole = paid == cents(i["Total_Amount"])
        s.new.append(("AR_Payments", dict(AR_Invoice_ID=key, Payment_Date=self.day, Amount=amount / 100, Method=PAYS_BY[i["Customer_ID"]], Reference=f"RCT-26{self.next('AR_Payments'):04d}")))
        s.change("AR_Invoices", i, Amount_Paid=paid / 100, Status="PAID" if whole else "PARTIAL")
        s.papers.append([f"Invoice {i['Invoice_Number']}", i["Status"], "PAID" if whole else "PARTIAL"])
        self.post(s, "FINANCE", i["Invoice_Number"] + (f"-{times}" if times > 1 else ""), f"Cash received {i['Invoice_Number']}", (CASH, amount), (AR, -amount))
        if whole and o["Status"] == "INVOICED" and all(b is i or b["Status"] == "PAID" for b in self.of["AR_Invoices"][i["SO_ID"]]):
            self.status(s, "Sales_Orders", "SO", o, "CLOSED")

    def do_bill(self, s, key, _got):
        b, n = self.by["AP_Invoices"][key], self.next("AP_Payments")
        amount, check = cents(b["Total_Amount"]) - cents(b["Amount_Paid"]), b["Vendor_ID"] in CHECK
        s.new.append(("AP_Payments", dict(AP_Invoice_ID=key, Payment_Date=self.day, Amount=amount / 100, Method="CHECK" if check else ACH, Check_Number=str(10250 + n) if check else f"ACH-26{n:04d}")))
        s.change("AP_Invoices", b, Amount_Paid=b["Total_Amount"], Status="PAID")
        s.papers.append([f"Bill {b['Invoice_Number']}", "OPEN", "PAID"])
        self.post(s, "FINANCE", b["Invoice_Number"], f"Paid {b['Invoice_Number']}", (AP, amount), (CASH, -amount))
        self.status(s, "Purchase_Orders", "PO", self.by["Purchase_Orders"][b["PO_ID"]], "CLOSED")
