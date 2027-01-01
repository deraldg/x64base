#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's company setup: our companies, sites and warehouses, exchange rates, and goods that go from one company to another
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_company_test.py
"""Cascade V2's company setup. It works on the app's own copy. Whose step it is and how money is changed is in cascade_money.py. The rules here:

  COMPANY     a company whose books we keep, in its own money. All companies share the items, the customers, the vendors and one chart of accounts.
              Each entry in the books is of one company and balances, so the books of each balance too.
  SITE        a place where a company works. WAREHOUSE: a place for goods at a site. Its stock is that company's.
  RATE        what a currency was worth on a day, in our money. One that is more than a tenth away from the one before it is most often a slip of the
              pen, or the wrong way round, so it is refused unless a box is ticked. The same day again replaces it.
  RATES       from a file of the European Central Bank, which has all currencies of a day, free: eurofxref.csv, or eurofxref-hist.csv for the days before.
              It is in euros, so each rate goes through the euro to our money. This program does not go on the network: somebody downloads the file.
  MONEY       the currency a customer or a vendor does business in, from now on. Papers that are there keep theirs. A vendor's prices are put into it.

  BETWEEN OUR COMPANIES   goods sent to another company's warehouse are sold to it, at standard cost, without a profit. In the books, each in the same
              commit as the goods, through GLPOST (cascade_erp_gl.dts):
                they leave      Owed by Our Companies / Inventory       in the sender's books and money
                they arrive     Inventory / Owed to Our Companies       in the receiver's books and money
              Both are at the rate of their own day. What is on the road is in the first and not yet in the second. That one company pays the other has
              no step yet.
"""
from __future__ import annotations

import csv
import datetime as dt
import io
import re
import zipfile
from pathlib import Path

from cascade_books import Step, typed
from cascade_money import OURS, rounded
from cascade_places import SMALL, num, whole
from cascade_scheduling import Scheduler
from company_kit.steps import Refused, literal

FAR = 0.10                                  # how much of a rate may change before somebody must say that it is right
MOST_DAYS = 800                             # days of rates in one go


class Group(Scheduler):
    """The steps of company setup, beside the others'."""
    T = Scheduler.T

    # ---- companies, sites and warehouses
    def named(self, text, what, most, needed=True):
        text = typed(text.strip(), what)
        if needed and not text or len(text) > most:
            raise Refused(f"{what} must be {'1 to ' if needed else 'at most '}{most} letters long")
        return text

    def fresh(self, table, column, code, what):
        """A short code nobody has yet."""
        code = self.named(code, what, 12).upper()
        if any((c or "").upper() == code for c, in self.ask(f"SELECT {column} FROM CASCADE_{table}")):
            raise Refused(f"{code} is here already")
        return code

    def add_company(self, code, name, money, tax=""):
        code, name, tax = self.fresh("Companies", "Company_Code", code, "The short name"), self.named(name, "The name", 40), self.named(tax, "The tax number", 20, False)
        coin = self.coin(money)
        if coin["decimals"] != 2:
            raise Refused(f"Books are kept with cents here, and {coin['name']} has none")
        self.dated(None)
        self.data.write(self.rows("Companies", [dict(Company_Code=code, Company_Name=name, Currency_ID=coin["id"], Tax_Number=tax or None)]))
        return [f"{name} is a company of ours now. Its books are in {coin['name']}", "Give it a site, and a warehouse there, before it buys or sells goods"]

    def add_site(self, company, code, name, city):
        firm, code = self.firm(company), self.fresh("Sites", "Site_Code", code, "The short name")
        name, city = self.named(name, "The name", 40), self.named(city, "The city", 30)
        self.dated(None)
        self.data.write(self.rows("Sites", [dict(Company_ID=firm["id"], Site_Code=code, Site_Name=name, City=city, Active=1)]))
        return [f"{name}, in {city}, is a site of {firm['name']}"]

    def add_warehouse(self, site, code, name, manager=None):
        found = self.ask(f"SELECT Site_Name, City, Company_ID FROM CASCADE_Sites WHERE Site_ID = {site} AND Active = 1")
        if not found:
            raise Refused("There is no such site")
        code = self.fresh("Warehouses", "Warehouse_Code", code, "The short name")
        if len(code) > 4:
            raise Refused("The short name of a warehouse can be 4 letters long")
        name = self.named(name, "The name", 20)
        if manager is not None:
            self.person(manager, "Who looks after it")
        self.dated(None)
        self.data.write(self.rows("Warehouses", [dict(Warehouse_Code=code, Warehouse_Name=name, Location=found[0][0][:14], Manager_ID=manager, Site_ID=site)]))
        return [f"{name} is a warehouse at {found[0][0]}, in {found[0][1]}", f"What is in it is {self.firm(whole(found[0][2]))['name']}'s"]

    # ---- rates
    def near(self, coin, day, rate):
        """The newest rate before a day, when this one is far from it."""
        found = self.ask(f"SELECT Rate_Date, Exchange_Rate FROM CASCADE_Exchange_Rates WHERE Currency_ID = {coin['id']} AND Rate_Date < '{day}' ORDER BY Rate_Date DESC")
        return (found[0][0], num(found[0][1])) if found and abs(rate / num(found[0][1]) - 1) > FAR else None

    def keep(self, rates):
        """Statements for [(currency, day, rate)]. A day that is there gets the new rate."""
        there = {(whole(c), d): (whole(n), num(r)) for n, c, d, r in self.ask("SELECT Rate_ID, Currency_ID, Rate_Date, Exchange_Rate FROM CASCADE_Exchange_Rates")}
        new = [dict(Currency_ID=c, Rate_Date=str(d), Exchange_Rate=r) for c, d, r in rates if (c, str(d)) not in there]
        changed = [(*there[c, str(d)], r) for c, d, r in rates if (c, str(d)) in there and there[c, str(d)][1] != r]
        return [*self.rows("Exchange_Rates", new), *((f"UPDATE CASCADE_Exchange_Rates SET Exchange_Rate = {r!r} WHERE Rate_ID = {n}", 1) for n, _was, r in changed)], len(new), changed

    def add_rate(self, money, day, rate, anyway=False):
        coin, ours = self.coin(money), self.coin()
        if coin["id"] == ours["id"]:
            raise Refused(f"{coin['name']} is the money all rates are in")
        rate, day = round(rate, 6), self.dated(day)
        if not 0 < rate < 1e6:
            raise Refused("A rate must be more than 0")
        if (far := self.near(coin, day, rate)) and not anyway:
            raise Refused(f"{coin['per']} {coin['code']} were worth {far[1]:g} {ours['code']} on {far[0]}, and now {rate:g}? Is it the wrong way round? Tick \"Write it anyway\" if it is right")
        todo, _new, changed = self.keep([(coin["id"], day, rate)])
        if not todo:
            raise Refused("That rate is here already")
        self.data.write(todo)
        return [f"{coin['per']} {coin['code']} are worth {rate:g} {ours['code']} on {day}", *([f"It was {changed[0][1]:g} before. Papers that are there keep the rate they were written with"] if changed else [])]

    @staticmethod
    def read_bank(path):
        """[(day, {currency: how many of it one euro is)}], the newest first, from a file of the European Central Bank. The .zip it comes in can stay closed."""
        if not path.is_file():
            raise Refused(f"There is no file {path}")
        if path.stat().st_size > 20_000_000:
            raise Refused("That file is too large to be the bank's")
        try:
            if zipfile.is_zipfile(path):
                with zipfile.ZipFile(path) as z:
                    inside = [i for i in z.infolist() if i.filename.lower().endswith(".csv")]
                    if len(inside) != 1 or inside[0].file_size > 20_000_000:
                        raise Refused("That file does not have the bank's one list in it")
                    text = z.read(inside[0]).decode("utf-8-sig")
            else:
                text = path.read_text(encoding="utf-8-sig")
            names, *rows = [[x.strip() for x in r] for r in csv.reader(io.StringIO(text, newline="")) if any(x.strip() for x in r)] or [[]]
        except (UnicodeDecodeError, csv.Error, zipfile.BadZipFile, RuntimeError, NotImplementedError):
            raise Refused("That file is not a list with commas (CSV)") from None
        if not rows or names[0].lower() != "date" or "USD" not in names:
            raise Refused("That is not a list of the European Central Bank: it begins with Date, and has a column for each currency")
        out = []
        for k, r in enumerate(rows, 2):
            try:                            # 2026-04-10 in the long list, and 10 April 2026 in the one of a day
                day = dt.date.fromisoformat(r[0]) if re.fullmatch(r"\d{4}-\d\d-\d\d", r[0]) else dt.datetime.strptime(r[0], "%d %B %Y").date()
                out.append((day, {"EUR": 1.0, **{c: v for c, x in zip(names[1:], r[1:]) if re.fullmatch(r"[A-Z]{3}", c) and x not in ("", "N/A") and 0 < (v := float(x)) < 1e7}}))
            except ValueError:
                raise Refused(f"Line {k} of the file is not a day and its rates") from None
        return sorted(out, key=lambda d: d[0], reverse=True)

    def bring_rates(self, file, since=None, anyway=False):
        if not file.strip():
            raise Refused("Say where the file is")
        days, ours = self.read_bank(Path(file.strip().strip('"'))), self.coin()
        days = [d for d in days if d[0] >= since] if since else days[:1]
        if not days:
            raise Refused(f"The file has no day from {since} on")
        if len(days) > MOST_DAYS:
            raise Refused(f"That is {len(days)} days. Bring in at most {MOST_DAYS} at once, so say a later day")
        rates, far = [], []
        for coin in self.coins().values():
            before = None
            for day, of in reversed(days):
                if coin["id"] == ours["id"] or coin["code"] not in of or ours["code"] not in of:
                    continue
                rate = round(of[ours["code"]] / of[coin["code"]] * coin["per"], 6)
                if was := self.near(coin, day, rate) if before is None else (before if abs(rate / before[1] - 1) > FAR else None):
                    far.append(f"{coin['code']}, {was[1]:g} on {was[0]} and {rate:g} on {day}")
                rates.append((coin["id"], day, rate))
                before = (day, rate)
        if not rates:
            raise Refused(f"The file has none of our currencies, or no {ours['code']}")
        if far and not anyway:
            raise Refused(f"These are more than {FAR:.0%} from the rate before: " + "; ".join(far[:5]) + ". Tick \"Write it anyway\" if they are right")
        self.dated(days[0][0])
        todo, new, changed = self.keep(rates)
        if not todo:
            raise Refused("All of these rates are here already")
        self.data.write(todo)
        newest = {c: r for c, _d, r in rates}
        return [f"{days[-1][0]} to {days[0][0]}: {new} new rates, and {len(changed)} that were other before" if len(days) > 1 else f"The rates of {days[0][0]}: {new} new, and {len(changed)} that were other before",
                f"The newest, in {ours['code']}:", *(f"  {self.coin(c)['per']} {self.coin(c)['code']}: {r:g}" for c, r in newest.items())]

    # ---- whose money
    def use_money(self, customer, vendor, money, day):
        if (customer is None) == (vendor is None):
            raise Refused("Say which customer or which vendor, one of them")
        coin, (table, key, name, n) = self.coin(money), ("Customers", "Customer_ID", "Customer_Name", customer) if vendor is None else ("Vendors", "Vendor_ID", "Vendor_Name", vendor)
        found = self.ask(f"SELECT {name}, Currency_ID FROM CASCADE_{table} WHERE {key} = {n}")
        if not found:
            raise Refused(f"There is no such {'customer' if vendor is None else 'vendor'}")
        who, was = found[0][0], self.coin(whole(found[0][1]))
        if was["id"] == coin["id"]:
            raise Refused(f"{who} uses {coin['name']} already")
        self.dated(day)
        new, old = self.listed(coin["id"], day) / coin["per"], self.listed(was["id"], day) / was["per"]
        todo, said = [(f"UPDATE CASCADE_{table} SET Currency_ID = {coin['id']} WHERE {key} = {n}", 1)], []
        if vendor is not None:
            for k, sku, price in self.ask(f"SELECT x.Vendor_Item_ID, i.SKU, x.Unit_Price FROM CASCADE_Vendor_Items x JOIN CASCADE_Items i ON i.Item_ID = x.Item_ID WHERE x.Vendor_ID = {n} ORDER BY x.Vendor_Item_ID"):
                now = rounded(num(price) * old / new, coin["decimals"])
                todo.append((f"UPDATE CASCADE_Vendor_Items SET Unit_Price = {now!r} WHERE Vendor_Item_ID = {whole(k)}", 1))
                said.append(f"  {sku}: {self.show(now, coin['id'])}, was {self.show(num(price), was['id'])}")
        self.data.write(todo)
        return [f"{who} does business in {coin['name']} from now on. Orders and invoices that are there keep {was['code']}",
                *(["Their prices are put into it, at the rate of that day. Put in their own when you have them:", *said] if said else []),
                *(["Our prices are changed to it on the day of each order. The credit limit stays in " + self.coin()["code"]] if vendor is None else [])]

    # ---- goods from one of our companies to another
    def send_over(self, here, there, names, lines, skus, day, arrive, carrier, freight):
        whose, data = self.firms_of(), self.data
        seller, buyer = self.firm(whose[here]), self.firm(whose[there])
        no, step, worth, n = self.number("Stock_Transfers", "Transfer_Number", "TR", day), Step(), 0.0, 0
        load = self.number("Loads", "Load_Number", "LD", day) if carrier is not None else None
        shelf = {whole(i): (whole(s), num(q)) for s, i, q in self.ask(f"SELECT Stock_ID, Item_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Warehouse_ID = {here}")}
        if len({i for i, _q, _c in lines}) < len(lines):
            raise Refused("Each item can be there once")
        head = dict(Transfer_Number=no, From_Warehouse_ID=here, To_Warehouse_ID=there, Ship_Date=str(day), Arrive_Date=str(arrive), Status="DRAFT")
        # as a shipment is saved: its row first, as DRAFT, so its lines can carry its key. The Status comes in the same commit as all the rest
        if data.only_try:
            data._transaction(self.rows("Stock_Transfers", [head]), "ROLLBACK")
        else:
            data.write(self.rows("Stock_Transfers", [head]))
            n = whole(self.ask(f"SELECT MAX(Transfer_ID) FROM CASCADE_Stock_Transfers WHERE Transfer_Number = '{no}' AND Status = 'DRAFT'")[0][0])
        for k, (i, q, cost) in enumerate(lines, 1):
            each = self.cost_in(cost, seller, day)
            worth += rounded(q * each)
            step.add("Transfer_Lines", Transfer_ID=n or 1, Line_Number=k, Item_ID=i, Qty_Sent=q, Qty_Arrived=0)
            step.change("Stock_Levels", "Stock_ID", shelf[i][0], Qty_OnHand=(shelf[i][1], round(shelf[i][1] - q, 6)))
            step.add("Inventory_Movements", Item_ID=i, Warehouse_ID=here, Movement_Type="TRANSFER", Qty=-q, Unit_Cost=each, Reference_Type="TR", Reference_ID=n or 1, Movement_Date=str(day))
        worth, step.company = round(worth, 2), seller["id"]
        if n:
            step.change("Stock_Transfers", "Transfer_ID", n, Status=("DRAFT", "SENT"), From_Company_ID=(0, seller["id"]), To_Company_ID=(0, buyer["id"]), Sent_Value=(0, worth))
        if load:
            step.add("Loads", Load_Number=load, Carrier_ID=carrier, Transfer_ID=n or 1, Pickup_Date=str(day), Delivery_Date=str(arrive), Freight_Cost=freight, Status="ON THE WAY")
        try:
            books = self.post(step, day, "SUPPLY", "TS", f"Sent {no}", worth, "OWED_BY", "STOCK")
        except Refused:
            if n:
                data.write([(f"DELETE FROM CASCADE_Stock_Transfers WHERE Transfer_ID = {n} AND Status = 'DRAFT'", 1)])
                data.wrote = False
            raise
        return [f"Transfer {no}: from {names[here]} to {names[there]}, there on {arrive}", *(f"  {q:g} of {s}" for s, q in skus.items()), *([f"Load {load}"] if load else []),
                f"{seller['name']} sells them to {buyer['name']} at what they cost: {self.show(worth, seller['money'])}", *books]

    def arrived_over(self, transfer, no, seller, there, goods, day):
        buyer, step, worth = self.firm_at(there), Step(), 0.0
        step.company = buyer["id"]
        shelf = {whole(i): (whole(s), num(q)) for s, i, q in self.ask(f"SELECT Stock_ID, Item_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Warehouse_ID = {there}")}
        # what left is what arrives, at the cost it left with: a standard cost may have changed on the road
        left = {whole(i): num(c) for i, c in self.ask(f"SELECT Item_ID, Unit_Cost FROM CASCADE_Inventory_Movements WHERE Reference_Type = 'TR' AND Reference_ID = {transfer} AND Qty < 0")}
        money = self.firm(seller)["money"]
        rate = self.rate(money, buyer, day)
        each = {i: self.worth(left[i], money, rate) for i, _q, _c, _s in goods}
        for i, q, _c, _s in goods:
            worth += rounded(q * each[i])
            if i in shelf:
                step.change("Stock_Levels", "Stock_ID", shelf[i][0], Qty_OnHand=(shelf[i][1], round(shelf[i][1] + q, 6)))
            else:
                step.add("Stock_Levels", Item_ID=i, Warehouse_ID=there, Qty_OnHand=q, Qty_Committed=0, Qty_OnOrder=0)
            step.add("Inventory_Movements", Item_ID=i, Warehouse_ID=there, Movement_Type="TRANSFER", Qty=q, Unit_Cost=each[i], Reference_Type="TR", Reference_ID=transfer, Movement_Date=str(day))
        # a lot keeps its number on the road. It is in no bin until it is put away
        lots = {}
        for i, lot, q in self.ask(f"SELECT Item_ID, Lot_ID, Qty FROM CASCADE_Stock_Trail WHERE Reference_Type = 'TR' AND Reference_ID = {transfer} AND What = 'TAKEN' AND Lot_ID > 0 ORDER BY Trail_ID"):
            lots[whole(i), whole(lot)] = round(lots.get((whole(i), whole(lot)), 0.0) - num(q), 6)
        places = {(p["item"], p["lot"]): p for p in self.places_of(f"WHERE p.Warehouse_ID = {there}") if not p["bin"]}
        for (i, lot), q in lots.items():
            if p := places.get((i, lot)):
                step.change("Stock_Places", "Place_ID", p["id"], Qty_Here=(p["qty"], round(p["qty"] + q, 6)))
            else:
                step.add("Stock_Places", Item_ID=i, Warehouse_ID=there, Lot_ID=lot, Qty_Here=q)
            step.add("Stock_Trail", **{k: v for k, v in self.track(dict(item=i, wh=there, bin=None, lot=lot), q, each[i], day, "ARRIVED", "TR", transfer).items() if v is not None})
        for n, q in self.ask(f"SELECT Transfer_Line_ID, Qty_Sent FROM CASCADE_Transfer_Lines WHERE Transfer_ID = {transfer}"):
            step.change("Transfer_Lines", "Transfer_Line_ID", whole(n), Qty_Arrived=(0, num(q)))
        worth = round(worth, 2)
        was = self.ask(f"SELECT Arrive_Date FROM CASCADE_Stock_Transfers WHERE Transfer_ID = {transfer}")[0][0]
        step.change("Stock_Transfers", "Transfer_ID", transfer, Status=("SENT", "ARRIVED"), Arrive_Date=(was, str(day)), Arrived_Value=(0, worth))
        for n, state, when in self.ask(f"SELECT Load_ID, Status, Delivery_Date FROM CASCADE_Loads WHERE Transfer_ID = {transfer}"):
            step.change("Loads", "Load_ID", whole(n), Status=(state, "DELIVERED"), Delivery_Date=(when or "", str(day)))
        books = self.post(step, day, "SUPPLY", "TA", f"Arrived {no}", worth, "STOCK", "OWED_TO")
        return [f"Transfer {no} has arrived", *(f"  {q:g} of {s}" for _i, q, _c, s in goods), *self.said_rate(money, buyer, rate), *books]
