#!/usr/bin/env python3
"""Generate one business year of Oregon Rain Forest LLC (SQLite carrier): three boats, two plants.

Deterministic: the same --seed always gives the same rows. Python standard library only.

    python -I generate_orf.py --out <bundle>/y2025

Writes <out>/sqlite/s4style_erp.sqlite: the file name the shared pseudo-SAP feed and oracle
scripts look for. The company's facts are in orf_company.py, the tables in orf_schema.py.

How it differs from the bicycle generator: the year runs forward, one workday at a time, from
a counted opening stock. A run starts only when its parts are on the shelf, so a late delivery
makes a boat late instead of stock going below zero.
  * hulls are welded one at a time, at a steady pace, to stock;
  * seats, benches and kits are made in batches, to stock, when the shelf runs low;
  * Medford makes the seats and benches for both plants, and a weekly truck takes them to Portland;
  * each boat is built for one sales order item (AFPO.KDAUF, KDPOS);
  * parts and trading goods are bought once a week, against the season and the supplier's lead time;
  * life vests, bottles and other gear are resold as bought: with a boat, or over the counter;
  * a boat order carries its options as sub-items (VBAP.UEPOS) and a 30% deposit, which stays a debt
    to the customer until the invoice; no run opens before the deposit is in;
  * online orders are paid in full first, then shipped by parcel;
  * wholesale orders get a trade price and 30 or 45 days to pay. An order that would take the customer over
    the credit limit is blocked, and goes ahead once enough of the older invoices are paid;
  * every finished boat gets its hull number, which follows it to the customer;
  * labor is posted to the run, and each finished run settles its variance;
  * a run still open at a month end is put on the books as an unfinished boat, and taken off when it is done;
  * sales tax is paid over to each state when that state wants it;
  * equipment wears out month by month, a bank loan is paid back with interest, PSAP gets its fee, and part of each
    boat's price is set aside for warranty repairs;
  * Oregon's business tax is worked out on the last day, and owed until April;
  * pay comes from time cards and rates, twice a month (orf_pay.py).

Fictional company. Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks
of SAP SE.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import random
import sqlite3
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402
import orf_pay  # noqa: E402
from orf_company import BOATS, BOUGHT, HULLS, LINES, MADE, MADE_AT, MEDFORD, OPTIONS, PORTLAND  # noqa: E402
from orf_schema import ORDER, T, base  # noqa: E402  (also puts the bicycle scripts on the path)
from generate_s4style import (FIRST, LAST, STREETS, SLOC_FG, SLOC_RAW,  # noqa: E402
                              Ranges, Writer, d, money)

GENERATOR_VERSION = "3.0"
DIRECT, ONLINE, WHOLESALE = "DIRECT", "ONLINE", "WHOLESALE"      # the channels
TERMS = {"NT00": 0, "NT30": 30, "NT45": 45}
DAY = dt.timedelta(days=1)

GL = {  # account: (kind, name)
    "110000": ("OWN", "Bank account"),
    "121000": ("OWN", "Customers owe us"),
    "140000": ("OWN", "Parts to build with"),
    "141000": ("OWN", "Hulls, seats and kits"),
    "142000": ("OWN", "Finished boats and options"),
    "143000": ("OWN", "Goods to resell"),
    "144000": ("OWN", "Unfinished boats"),
    "160000": ("OWN", "Equipment"),
    "161000": ("OWN", "Equipment, worn off so far"),
    "212000": ("OWE", "Customer deposits on boats not delivered"),
    "211000": ("OWE", "Owed to suppliers"),
    "219000": ("OWE", "Received, supplier's bill not in yet"),
    "220000": ("OWE", "Sales tax owed to the states"),
    "221000": ("OWE", "Payroll taxes and benefits owed"),
    "213000": ("OWE", "Warranty repairs we may have to do"),
    "222000": ("OWE", "Oregon business tax owed"),
    "230000": ("OWE", "Bank loan"),
    "300000": ("OWNERS", "What the owners put in"),
    "301000": ("OWNERS", "Profit kept from earlier years"),
    "400000": ("INCOME", "Sales"),
    "401000": ("INCOME", "Shipping paid by customers"),
    "500000": ("COST", "Cost of what we sold"),
    "510000": ("COST", "Parts used in builds"),
    "520000": ("COST", "Builds put on the shelf"),
    "530000": ("COST", "Paid above or below the planned part price"),
    "540000": ("COST", "Built above or below the planned cost"),
    "545000": ("COST", "Change in unfinished boats"),
    "610000": ("COST", "Rent, power, insurance"),
    "620000": ("COST", "Pay for hours worked"),
    "621000": ("COST", "Payroll taxes and required insurance"),
    "622000": ("COST", "Health insurance"),
    "623000": ("COST", "Paid days off"),
    "630000": ("COST", "Parcel carrier"),
    "640000": ("COST", "Wear on equipment"),
    "650000": ("COST", "Interest on the loan"),
    "660000": ("COST", "Oregon business tax"),
    "670000": ("COST", "Set aside for warranty repairs"),
    "680000": ("COST", "ERP service (PSAP)"),
    "940000": ("INSIDE", "Shop hours moved from Ergs to runs"),
}


def holidays(year):
    """New Year, Independence Day, Thanksgiving (fourth Thursday of November), Christmas."""
    nov1 = dt.date(year, 11, 1)
    thanks = nov1 + dt.timedelta(days=(3 - nov1.weekday()) % 7 + 21)
    return {dt.date(year, 1, 1), dt.date(year, 7, 4), thanks, dt.date(year, 12, 25)}


class Calendar:
    def __init__(self, first, last):
        off = set().union(*(holidays(y) for y in range(first.year, last.year + 1)))
        self.days = []
        day = first
        while day <= last:
            if day.weekday() < 5 and day not in off:
                self.days.append(day)
            day += DAY
        self.index = {day: i for i, day in enumerate(self.days)}

    def on_or_after(self, day):
        while day not in self.index:
            day += DAY
        return day

    def add(self, day, n):
        return self.days[max(0, self.index[self.on_or_after(day)] + n)]


def trade_price(m, channel):
    """The price of one piece in a channel: list, or the wholesale price."""
    group = MADE[m][1] if m in MADE else BOUGHT[m][1]
    return money(co.PRICES[m] * (1 - co.TRADE_DISCOUNT[group] / 100)) if channel == WHOLESALE else co.PRICES[m]


def by_season(n, season):
    """n orders or boats spread over 12 months by a season table, largest remainders first."""
    exact = [n * s / 100 for s in season]
    out = [int(x) for x in exact]
    for m in sorted(range(12), key=lambda m: (out[m] - exact[m], m))[:n - sum(out)]:
        out[m] += 1
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--seed", type=int, default=1959)
    ap.add_argument("--year", type=int, default=2025)
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    rnd, year = random.Random(a.seed), a.year
    y0, y1 = dt.date(year, 1, 1), dt.date(year, 12, 31)
    cal = Calendar(y0 - dt.timedelta(days=120), y1 + dt.timedelta(days=200))
    workdays = [x for x in cal.days if y0 <= x <= y1]

    (a.out / "sqlite").mkdir(parents=True, exist_ok=True)
    dbp = a.out / "sqlite" / "s4style_erp.sqlite"
    dbp.unlink(missing_ok=True)
    conn = sqlite3.connect(dbp)
    base_tables, base.T = base.T, T     # base.ddl() reads the table set from its own module
    for t in ORDER:
        conn.execute(base.ddl(t))
    base.T = base_tables
    W, R = Writer(conn), Ranges()
    W.cols = {t: [c[0] for c in T[t]["cols"]] for t in T}

    # ------------------------------------------------------------ company, accounts, shop
    W.add("COMPANY", NAME=co.COMPANY, CITY=co.HQ, STATE="OR", MONEY="USD", HULLCODE=co.BUILDER_CODE)
    for w, name, city, st in co.PLANTS:
        W.add("PLANTS", PLANT=w, NAME=name, CITY=city, STATE=st)
        W.add("PLACES", PLANT=w, PLACE=SLOC_RAW, NAME="Parts and hulls")
        W.add("PLACES", PLANT=w, PLACE=SLOC_FG, NAME="Boats, trailers")
    for code, text in co.CHANNELS.items():
        W.add("CHANNELS", CHANNEL=code, NAME=text, SHIPPING=co.SHIPPING if code == ONLINE else 0.0)
    for code, (text, channel) in co.OUTLETS.items():
        W.add("OUTLETS", OUTLET=code, NAME=text, CHANNEL=channel)
    for acct, (kind, text) in GL.items():
        W.add("ACCOUNTS", ACCOUNT=acct, NAME=text, KIND=kind)
    kostl = [f"{1000 + i * 10:010d}" for i in range(len(co.COST_CENTERS))]
    for k, (text, lead, _plant, _over) in zip(kostl, co.COST_CENTERS):
        W.add("COSTCENTERS", COSTCENTER=k, NAME=text, LEAD=lead)
    wc_kostl = {}
    for code, w, text, cc in co.WORK_CENTERS:
        wc_kostl[code, w] = kostl[cc]
        kind, skill, tools = co.ERG_KINDS[code]
        W.add("ERGS", ERG=co.erg_name(code, w), NAME=f"{text}, {'Medford' if w == MEDFORD else 'Portland'}", PLANT=w, KIND=kind,
              SPOTS=co.ERG_SPOTS.get((code, w), 1), HOURS=co.ERG_HOURS, SKILL=skill, TOOLS=tools, COSTCENTER=kostl[cc])

    # ------------------------------------------------------------ suppliers
    before = y0 - dt.timedelta(days=30)     # master data is loaded ahead of go-live
    supplier = {}
    for i, (key, (name, city, st, zipc, lead, zterm, factor)) in enumerate(co.SUPPLIERS.items()):
        k = f"{20000001 + i:010d}"
        supplier[key] = dict(lifnr=k, lead=lead, zterm=zterm, factor=factor)
        W.add("SUPPLIERS", SUPPLIER=k, NAME=name, STREET=f"{rnd.randint(10, 9999)} {rnd.choice(STREETS)}", CITY=city, STATE=st, ZIP=zipc,
              PAY_DAYS=TERMS[zterm], ADDED=d(before))

    # ------------------------------------------------------------ materials, bills of material, work steps
    mat = {}    # material -> type, unit, standard price in cents, price unit, planned hours for one
    for m, (typ, grp, unit, _wt, text, _sup, std, per, _lot) in BOUGHT.items():
        mat[m] = dict(typ=typ, grp=grp, unit=unit, text=text, std=std, per=per)
    for m, (typ, grp, text, _days, parts, steps) in MADE.items():    # parts are listed before what uses them
        cost = sum(money(q * (1 + s / 100) * mat[p]["std"] / mat[p]["per"]) for p, q, s in parts)
        hours = sum(h for _w, _t, h in steps)
        mat[m] = dict(typ=typ, grp=grp, unit="EA", text=text, std=money(cost + hours * co.LABOR_RATE), per=1)

    def sloc_of(m):
        return SLOC_FG if mat[m]["typ"] in ("PRODUCT", "GOODS") else SLOC_RAW

    def value(m, qty):
        return money(qty * mat[m]["std"] / mat[m]["per"])

    # ---- where each material is kept, and how much of it one boat uses there
    # use[(material, plant)][line] = [pieces that follow the season, pieces that follow the steady welding of hulls]
    use = defaultdict(lambda: defaultdict(lambda: [0.0, 0.0]))

    def add_use(m, w, line, qty, steady=False):
        use[m, w][line][steady] += qty if LINES[line]["hull"] else 0        # what a wooden boat needs is bought for its order
        if m in MADE:
            made_in = w if w in MADE_AT[m] else MEDFORD
            if made_in != w:
                use[m, made_in][line][steady] += qty
            for part, q, scrap in MADE[m][4]:
                add_use(part, made_in, line, qty * q * (1 + scrap / 100), steady or m in HULLS)
    for key, line in LINES.items():
        direct = 1 - line["dealers"]
        for m, share in line["builds"].items():
            add_use(m, line["plant"], key, share)
        for m, share in [*line["options"].items(), *line["goods"].items()]:
            add_use(m, line["plant"], key, share * direct)
        for m, (chance, each, _taken) in co.GEAR.items():
            add_use(m, line["plant"], key, chance * each * direct)
    kept = [(m, w) for m in mat for w in (MEDFORD, PORTLAND) if (m, w) in use]

    bom_of = {}     # (material, plant) -> its BOM
    for m, v in mat.items():
        W.add("PARTS", PART=m, NAME=v["text"], KIND=v["typ"], FAMILY=v["grp"], UNIT=v["unit"], WEIGHT=round(co.weight(m), 3),
              ADDED=d(before))
    for m, w in kept:
        if m in MADE and w in MADE_AT[m]:
            bom_of[m, w] = b = f"B{len(bom_of) + 1:03d}"
            W.add("BOMS", BOM=b, PART=m, PLANT=w, VERSION=1, FROM_DAY=d(before))
            for i, (code, text, hours) in enumerate(MADE[m][5]):
                W.add("BOM_STEPS", BOM=b, STEP=i + 1, ERG=co.erg_name(code, w), WORK=text, MINUTES=hours * 60,
                      MAKES=co.step_makes(m, i))
            for i, (part, q, scrap) in enumerate(MADE[m][4], 1):
                W.add("BOM_LINES", BOM=b, LINE=i, PART=part, QTY=float(q), OFFCUT=float(scrap), STEP=co.takes_at(m, part) + 1)
    po_price = {}
    for m in BOUGHT:
        s = supplier[BOUGHT[m][5]]
        po_price[m] = money(mat[m]["std"] * s["factor"])
        W.add("OFFERS", SUPPLIER=s["lifnr"], PART=m, PRICE=po_price[m], PRICE_PER=mat[m]["per"], DAYS=s["lead"])

    for m, price in co.PRICES.items():
        channels = [DIRECT] + [ONLINE] * (m in co.GEAR) + [WHOLESALE] * (mat[m]["grp"] in co.TRADE_DISCOUNT)
        for channel in channels:
            W.add("PRICES", CHANNEL=channel, PART=m, PRICE=trade_price(m, channel), FROM_DAY=d(before))
    for st, pct in co.TAX_PERCENT.items():
        W.add("SALESTAX", STATE=st, PERCENT=pct, FROM_DAY=d(before))

    # ================================================================== the order book
    # A season table gives the boats wanted in each month of this year; the first two months of next year fill
    # the book at year end. Boat orders arrive 5 to 9 weeks ahead. Those already on the books at go-live are
    # loaded on January 1.
    wanted = {key: by_season(line["a_year"], line["season"]) for key, line in LINES.items()}
    book = []
    for key, line in LINES.items():
        ahead, openings = line.get("ahead", co.AHEAD), dict(co.OPENINGS.get(key, []))
        months = list(enumerate(wanted[key])) + [(12 + m, wanted[key][m]) for m in range(6 if openings else 2)]
        for mth, boats in months:
            days = [x for x in cal.days if (x.year - year) * 12 + x.month - 1 == mth and x >= y0 + dt.timedelta(days=13)]
            if openings and boats:
                days = [cal.on_or_after(dt.date(year + mth // 12, mth % 12 + 1, openings[mth % 12 + 1]))]
            while boats:
                vdatu = rnd.choice(days)
                erdat = max(y0, cal.on_or_after(vdatu - dt.timedelta(days=rnd.randint(*ahead))))
                build = rnd.choices(list(line["builds"]), weights=list(line["builds"].values()))[0]
                o = dict(erdat=erdat, vdatu=vdatu, line=key, plant=line["plant"])
                # a dealer order brings 2 or 3 boats, so fewer orders than boats are a dealer's
                if rnd.random() < line["dealers"] / (2.2 - 1.2 * line["dealers"]):
                    qty = min(boats, rnd.choice([1, 2, 2, 3, 3]))
                    o.update(buyer="marina", channel=WHOLESALE, outlet=co.TRADE_DESK, goods=[(build, qty)])
                else:
                    guide = rnd.random() < line["guides"]
                    qty = min(boats, rnd.choice([1, 1, 2])) if guide else 1
                    with_boat = [(m, sum(rnd.random() < share for _ in range(qty))) for m, share in line["goods"].items()]
                    options = [(m, qty) for m, share in line["options"].items() if rnd.random() < share]
                    gear = [(m, n * qty) for m, (chance, n, _c) in co.GEAR.items() if rnd.random() < chance]
                    outlets = co.OUTLET_MIX[0 if erdat > y0 and erdat.month <= 5 else 1]
                    outlet = rnd.choices(list(outlets), weights=list(outlets.values()))[0]
                    o.update(buyer="guide" if guide else "family", channel=DIRECT,
                             outlet=co.COUNTER_OUTLET[line["plant"]] if outlet == "plant" else outlet,
                             goods=[(build, qty), *options, *with_boat, *gear])
                boats -= qty
                book.append(o)
    plant_season = {}       # a plant's counter is busy when its boats are wanted
    for w in co.COUNTER_SALES:
        lines = [k for k, line in LINES.items() if line["plant"] == w]
        total = sum(LINES[k]["a_year"] for k in lines)
        plant_season[w] = [100 * sum(wanted[k][m] for k in lines) / total for m in range(12)]
        for mth, sales in enumerate(by_season(co.COUNTER_SALES[w], plant_season[w])):
            days = [x for x in workdays if x.month - 1 == mth]
            for _ in range(sales):
                day = rnd.choice(days)
                picks = rnd.sample(list(co.GEAR), k=rnd.choice([1, 1, 2]))
                book.append(dict(erdat=day, vdatu=day, buyer="guide" if rnd.random() < 0.2 else "counter", plant=w,
                                 channel=DIRECT, outlet=co.COUNTER_OUTLET[w], goods=[(m, co.GEAR[m][2]) for m in picks]))
    for kind, (_group, orders, season, goods) in co.TRADE_KINDS.items():       # goods by the case
        for mth, n in enumerate(by_season(orders, season)):
            days = [x for x in workdays if x.month - 1 == mth]
            for _ in range(n):
                day = rnd.choice(days)
                picks = [(m, rnd.choice(sizes)) for m, (chance, sizes) in goods.items() if rnd.random() < chance]
                picks = picks or [(m, sizes[0]) for m, (_chance, sizes) in list(goods.items())[:1]]
                book.append(dict(erdat=day, vdatu=cal.add(day, rnd.randint(3, 10)), buyer=kind, channel=WHOLESALE,
                                 outlet=co.TRADE_DESK, plant=MEDFORD, goods=picks))
    for mth, orders in enumerate(by_season(co.ONLINE_ORDERS, co.ONLINE_SEASON)):    # any day, weekends too
        days = [y0 + i * DAY for i in range(1, (workdays[-1] - y0).days + 1) if (y0 + i * DAY).month - 1 == mth]
        for _ in range(orders):
            day = rnd.choice(days)
            picks = rnd.sample(list(co.GEAR), k=rnd.choice([1, 1, 2, 3]))
            book.append(dict(erdat=day, vdatu=cal.add(day, 1 if day in cal.index else 0), buyer="web", channel=ONLINE,
                             plant=MEDFORD, outlet=co.WEB, goods=[(m, rnd.choice([1, 1, 2])) for m in picks]))
    book = [o for o in book if o["erdat"] <= y1]
    book.sort(key=lambda o: (o["erdat"], o["vdatu"]))

    names = [f"{f} {l}" for f in FIRST + co.MORE_FIRST for l in LAST + co.MORE_LAST]
    rnd.shuffle(names)
    guides, trade = {}, defaultdict(list)
    n_cust = 0

    def customer(name, kind, city, st, zipc, day, terms=None):
        """terms, for who can buy wholesale: days to pay, the credit limit, and how many days late this customer can be."""
        nonlocal n_cust
        k = f"{10000001 + n_cust:010d}"
        n_cust += 1
        pay_days, limit, late = (TERMS[terms[0]], *terms[1:]) if terms else (None, None, None)
        W.add("CUSTOMERS", CUSTOMER=k, NAME=name, KIND=kind, STREET=f"{rnd.randint(10, 9999)} {rnd.choice(STREETS)}", CITY=city, STATE=st,
              ZIP=zipc, PAY_DAYS=pay_days, CREDITLIMIT=terms and float(limit), ADDED=d(day))
        return dict(kunnr=k, state=st, tax=co.TAX_PERCENT[st], pay_days=pay_days, limit=limit, late=late, owes=0.0)

    for name, city, st, zipc in co.GUIDES:
        guides[name] = customer(name, "GUIDE", city, st, zipc, before, co.GUIDE_TRADE)
        trade["guide"].append(guides[name])
    for name, (kind, city, st, zipc, *terms) in co.TRADE_BUYERS.items():
        trade[kind].append(customer(name, co.TRADE_KINDS[kind][0], city, st, zipc, before, terms))
    counters = {w: customer(c[0], "COUNTER", *c[1:], before) for w, c in co.COUNTERS.items()}
    shoppers = []
    for i, o in enumerate(book):
        if o["channel"] == WHOLESALE:
            o["cust"] = rnd.choice(trade[o["buyer"]])
        elif o["buyer"] == "counter":
            o["cust"] = counters[o["plant"]]
        elif o["buyer"] == "guide":
            o["cust"] = guides[rnd.choice(list(guides))]
        elif o["buyer"] == "web" and shoppers and rnd.random() < co.REPEAT_BUYERS:
            o["cust"] = rnd.choice(shoppers)
        else:
            web = o["buyer"] == "web"
            towns = co.SHOPPER_TOWNS if web else co.TOWNS
            city, st, zipc, _w = rnd.choices(towns, weights=[t[3] for t in towns])[0]
            o["cust"] = customer(names.pop(), "WEB" if web else "FAMILY", city, st, zipc, o["erdat"])
            if web:
                shoppers.append(o["cust"])
        o["vbeln"] = f"{1 + i:010d}"
        goods = [(m, q) for m, q in o["goods"] if q]
        o["items"] = [(n, m, q) for n, (m, q) in enumerate(goods, 1)]
        o["shipping"] = co.SHIPPING if o["channel"] == ONLINE else 0.0
        o["net"] = money(sum(money(trade_price(m, o["channel"]) * q) for m, q in goods) + o["shipping"])
        o["tax"] = 0.0 if o["channel"] == WHOLESALE else money(o["net"] * o["cust"]["tax"] / 100)     # sold on, so untaxed
        o["gross"] = money(o["net"] + o["tax"])
        o["boats"] = sum(q for m, q in goods if m in BOATS)
        # a deposit on a boat sold direct, the whole amount online, nothing at the counter or from a wholesale buyer
        o["ahead"] = money(o["net"] * co.DEPOSIT_PERCENT / 100) if o["boats"] and o["channel"] == DIRECT \
            else o["gross"] if o["shipping"] else 0.0
        o["paid_ahead"] = None      # (document, line, year) of the payment, once it is in

    # ================================================================== postings
    stock, on_order = defaultdict(float), defaultdict(float)
    clear_updates = []
    parcels = defaultdict(int)      # month -> parcels sent
    totals = defaultdict(float)     # account -> what was posted to it
    sold_in = defaultdict(float)    # state -> what was invoiced there, before tax
    collected = defaultdict(float)  # (state, month) -> sales tax on its invoices

    def enter(day, kind, series, start, source, lines, number=None):
        """One entry in the books. A plus is a debit, a minus a credit, and the lines add up to zero."""
        if off := round(sum(l["amt"] for l in lines), 2):
            raise AssertionError(f"unbalanced {kind} {source}: {off}")
        number = number or R.take(series, start)
        W.add("ENTRIES", ENTRY=number, DAY=d(day), KIND=kind, SOURCE=source, MADE_BY="ORFGEN")
        for i, l in enumerate(lines, 1):
            amt, acct = l.pop("amt"), l.pop("acct")
            totals[acct] += amt
            W.add("ENTRY_LINES", ENTRY=number, LINE=i, ACCOUNT=acct, AMOUNT=amt, **l)
        return number

    def move_goods(day, w, kind, entries, sign, number=("MOVE", 4900000001), move_no=None, first=1, **ref):
        """entries: [(material, quantity)] at plant w. Moves stock and returns the document and each line's value."""
        move_no, vals = move_no or R.take(*number), []
        for i, (m, qty) in enumerate(entries, 1):
            stock[m, w] = round(stock[m, w] + sign * qty, 3)
            if stock[m, w] < 0:
                raise AssertionError(f"{day}: {m} went below zero in {w}")
            vals.append(value(m, qty))
            row = dict(MOVE=move_no, LINE=first + i - 1, DAY=d(day), KIND=kind, PART=m, PLANT=w, PLACE=sloc_of(m),
                       QTY=sign * qty, VALUE=sign * vals[-1])
            row.update({k: v[i - 1] if isinstance(v, list) else v for k, v in ref.items()})
            W.add("MOVES", **row)
        return move_no, vals

    def inv(m):
        return co.STOCK_ACCOUNT[mat[m]["typ"]]

    # ------------------------------------------------------------ demand the planner expects
    hull_day = defaultdict(list)        # a steady pace for each hull
    for line in LINES.values():
        for i in range(line["a_year"] if line["hull"] else 0):
            hull_day[workdays[int((i + 0.5) * len(workdays) / line["a_year"])]].append((line["hull"], line["plant"]))

    def month_share(season, day, span):
        """The part of a year's demand that falls in the next `span` days, by a season table."""
        return sum(season[(day + dt.timedelta(days=i)).month - 1] for i in range(span)) / 100 / 30.4

    def expected(m, w, day, span):
        """Units of a material plant w will use, send or sell in the next `span` days."""
        out = 0.0
        for key, (seasonal, steady) in use[m, w].items():
            line = LINES[key]
            out += line["a_year"] * (seasonal * month_share(line["season"], day, span) + steady * span / 365)
        if m in co.GEAR:
            # an average counter sale has 4/3 different goods; an online order 7/4, each 4/3 pieces
            out += co.COUNTER_SALES[w] * month_share(plant_season[w], day, span) * co.GEAR[m][2] * 4 / 3 / len(co.GEAR)
            if w == MEDFORD:
                out += co.ONLINE_ORDERS * month_share(co.ONLINE_SEASON, day, span) * 7 / 3 / len(co.GEAR)
                for _group, orders, season, goods in co.TRADE_KINDS.values():
                    chance, sizes = goods.get(m, (0, (0,)))
                    out += orders * month_share(season, day, span) * chance * sum(sizes) / len(sizes)
        return out

    def to_order(m, w):
        """Is this part only for wooden boats? Then it is bought for each order, never for stock."""
        return m not in co.GEAR and not any(map(any, use[m, w].values()))

    def in_lots(m, qty):
        lot = BOUGHT[m][8]
        return float(max(1, -(-qty // lot)) * lot)

    # ------------------------------------------------------------ opening balances
    lines = []
    first_boat = min((o for o in book if LINES.get(o.get("line"), {"hull": 1})["hull"] is None), key=lambda o: o["vdatu"])["goods"][0][0]
    in_the_bay = {(p, MEDFORD): q * (1 + s / 100) for p, q, s in MADE[first_boat][4]}      # its wood was bought in December

    def opening_stock(m, w):
        if (m, w) in co.OPENING_STOCK:
            return float(co.OPENING_STOCK[m, w])
        if to_order(m, w):
            return round(in_the_bay.get((m, w), 0.0), 3)
        return in_lots(m, expected(m, w, y0, supplier[BOUGHT[m][5]]["lead"] + 28))
    move_no, first = None, 1
    for w in (MEDFORD, PORTLAND):
        opening = [(m, opening_stock(m, w)) for m, x in kept if x == w and (m in BOUGHT or (m, w) in co.OPENING_STOCK)]
        opening = [(m, q) for m, q in opening if q]
        move_no, vals = move_goods(y0, w, "OPENING", opening, +1, number=("MOVE0", 4800000001), move_no=move_no, first=first)
        first += len(opening)
        lines += [dict(acct=inv(m), amt=v, PART=m, PLANT=w, QTY=q) for (m, q), v in zip(opening, vals)]
    enter(y0, "MOVE", "FIMM0", 4990000001, move_no,
           lines + [dict(acct="301000", amt=-money(sum(l["amt"] for l in lines)))])
    center = {text: k for k, (text, *_x) in zip(kostl, co.COST_CENTERS)}
    for i, (name, where, value_then) in enumerate(co.EQUIPMENT, 1):
        W.add("EQUIPMENT", ITEM=f"EQ{i:04d}", NAME=name, COSTCENTER=center[where], FROM_DAY=d(y0), WORTH=float(value_then),
              YEARS=co.EQUIPMENT_YEARS)
    worth = money(sum(x[2] for x in co.EQUIPMENT))
    # Orders already on the books come with the deposits their customers have paid.
    moved_in = [o for o in book if o["erdat"] == y0 and o["ahead"]]
    owed = money(sum(o["ahead"] for o in moved_in))
    doc = enter(y0, "OPENING", "SA0", 100000000, None, [
        dict(acct="110000", amt=co.OPENING_CASH), dict(acct="300000", amt=-co.OWNERS_PUT_IN),
        dict(acct="301000", amt=-money(co.OPENING_CASH + worth - co.LOAN - owed - co.OWNERS_PUT_IN)),
        *(dict(acct="212000", amt=-o["ahead"], SALESORDER=o["vbeln"]) for o in moved_in),
        dict(acct="160000", amt=worth), dict(acct="230000", amt=-co.LOAN)])
    for i, o in enumerate(moved_in, 4):
        o["paid_ahead"] = (doc, i)

    # ------------------------------------------------------------ production
    runs = []

    def create_run(day, w, m, qty, start, so=None, line=None):
        """A production run. so/line: the line of the order a boat is built for."""
        run = dict(aufnr=R.take("AUFNR", 1000001, 12), plant=w, mat=m, qty=float(qty), start=start, created=day,
                   finish=None, done=None, so=so, line=line, reports=[],
                   parts=[(p, round(q * (1 + s / 100) * qty, 3)) for p, q, s in MADE[m][4]])
        runs.append(run)
        return run

    def start_run(day, run):
        w = run["plant"]
        if any(stock[p, w] < q for p, q in run["parts"]):
            return False        # a part is missing: try again tomorrow
        run["began"], run["finish"] = day, cal.add(day, MADE[run["mat"]][3])
        move_no, vals = move_goods(day, w, "USED", run["parts"], -1, RUN=run["aufnr"])
        lines = []
        for (p, q), v in zip(run["parts"], vals):
            lines.append(dict(acct="510000", amt=v, PART=p, PLANT=w, QTY=q, RUN=run["aufnr"]))
            lines.append(dict(acct=inv(p), amt=-v, PART=p, PLANT=w, QTY=-q))
        enter(day, "MOVE", "FIMM", 5000000001, move_no, lines)
        run["cost"] = sum(vals)
        steps = MADE[run["mat"]][5]
        run["report_on"] = [run["finish"]] * len(steps)
        if run["mat"] in co.WOODEN:     # weeks of work: each step is reported when it is done, not all of them on the last day
            days, whole, so_far, dry = MADE[run["mat"]][3], sum(h for *_x, h in steps), 0, 0
            for i, (_erg, text, hours) in enumerate(steps[:-1]):
                so_far, dry = so_far + hours, dry + co.DRYING.get(text, 0)      # and two days at least for the small steps at the end
                due = round((days - sum(co.DRYING.values())) * so_far / whole) + dry
                run["report_on"][i] = cal.add(day, min(due, days - 2 * (len(steps) - 1 - i)))
        return True

    def unfinished_lines(run, amount):
        ref = dict(PART=run["mat"], PLANT=run["plant"], RUN=run["aufnr"])
        return [dict(acct="144000", amt=amount, **ref), dict(acct="545000", amt=-amount, **ref)]

    def count_unfinished(day):
        """Month end: what went into the runs that are not done is not used up. It is an unfinished boat we own."""
        lines = []
        for run in runs:
            if run["finish"] and not run["done"] and (more := money(money(run["cost"]) - run.get("unfinished", 0))):
                run["unfinished"] = money(run["cost"])
                lines += unfinished_lines(run, more)
        if lines:
            enter(day, "UNFINISHED", "SA", 100000001, f"{day:%Y-%m}", lines)

    def report_steps(day, run):
        """Report the steps that are done today, and put their hours on the run."""
        w, qty, ref = run["plant"], run["qty"], dict(RUN=run["aufnr"])
        for (wc, _text, hours), on in zip(MADE[run["mat"]][5], run["report_on"]):
            if on != day:
                continue
            minutes = round(hours * 60 * qty * rnd.uniform(0.92, 1.10), 1)
            rueck, labor = R.take("RUECK", 1), money(minutes / 60 * co.LABOR_RATE)
            run["reports"].append(dict(DONE_DAY=d(day), MINUTES=minutes, GOOD=qty, SCRAP=0.0, REPORT=rueck))
            enter(day, "HOURS", "CO", 200000001, rueck, [
                dict(acct="940000", amt=labor, PLANT=w, **ref),
                dict(acct="940000", amt=-labor, PLANT=w, COSTCENTER=wc_kostl[wc, w])])
            run["cost"] += labor

    def finish_run(day, run):
        m, w, qty, ref = run["mat"], run["plant"], run["qty"], dict(RUN=run["aufnr"])
        move_no, (val,) = move_goods(day, w, "BUILT", [(m, qty)], +1, RUN=run["aufnr"])
        enter(day, "MOVE", "FIMM", 5000000001, move_no, [
            dict(acct=inv(m), amt=val, PART=m, PLANT=w, QTY=qty, **ref),
            dict(acct="520000", amt=-val, PART=m, PLANT=w, QTY=-qty, **ref)])
        variance = money(run["cost"]) - val
        if abs(variance) >= 0.005:
            variance = round(variance, 2)
            enter(day, "OFFPLAN", "SA", 100000001, run["aufnr"], [
                dict(acct="540000", amt=variance, PART=m, PLANT=w, **ref),
                dict(acct="520000", amt=-variance, PART=m, PLANT=w, **ref)])
        if run.get("unfinished"):       # it was on the books as an unfinished boat
            enter(day, "UNFINISHED", "SA", 100000001, run["aufnr"], unfinished_lines(run, -run["unfinished"]))
        run["done"] = day
        if m in BOATS:     # twelve characters: builder, serial, month and year built, model year
            hull_no = f"{co.BUILDER_CODE}{R.take('HULLNO', 1, 5)}{'ABCDEFGHIJKL'[day.month - 1]}{day.year % 10}{day.year % 100:02d}"
            W.add("HULLS", HULL=hull_no, RUN=run["aufnr"])

    def truck(day):
        """The weekly truck: benches and storage seats from Medford to Portland. One document, a line out and a line in."""
        load = []
        for m in co.SENT_TO_PORTLAND:
            short = -(-portland_needs(day, m) // 1) - stock[m, PORTLAND]
            if (qty := min(float(short), stock[m, MEDFORD])) >= 1:
                load.append((m, float(int(qty))))
        if load:
            move_no, vals = move_goods(day, MEDFORD, "TRUCKED", load, -1)
            move_goods(day, PORTLAND, "TRUCKED", load, +1, move_no=move_no, first=len(load) + 1)
            enter(day, "MOVE", "FIMM", 5000000001, move_no, [
                dict(acct=inv(m), amt=sign * v, PART=m, PLANT=w, QTY=sign * q)
                for w, sign in ((MEDFORD, -1), (PORTLAND, 1)) for (m, q), v in zip(load, vals)])

    def portland_needs(day, m):
        """What Portland should have on its shelf: its boats of the next weeks, or its waiting runs and orders."""
        waiting = sum(q for r in runs if r["plant"] == PORTLAND and not r["finish"] for p, q in r["parts"] if p == m)
        waiting += sum(q for o in open_orders if o["plant"] == PORTLAND and o["vdatu"] <= cal.add(day, 15)
                       for _p, x, q in o["items"] if x == m)
        return max(expected(m, PORTLAND, day, co.TRUCK_COVER), waiting)

    # ------------------------------------------------------------ purchasing
    purchase_orders = []

    def buy(day):
        """Monday: compare each part with what the shop will use until the next chance to buy."""
        need, waiting = defaultdict(list), defaultdict(float)
        for run in runs:
            if not run["finish"]:
                for p, q in run["parts"]:
                    waiting[p, run["plant"]] += q     # a batch can need more than the season alone would call for
        for m, w in kept:
            if m not in BOUGHT:
                continue
            cover = supplier[BOUGHT[m][5]]["lead"] + 7 + 10       # lead time, a week to the next run, 10 days spare
            by = day + dt.timedelta(days=cover)
            ordered = waiting[m, w] + sum(q for o in open_orders if o["plant"] == w and o["vdatu"] <= by
                                          for _p, x, q in o["items"] if x == m)
            have = stock[m, w] + on_order[m, w]
            if to_order(m, w):
                if (qty := round(ordered - have, 3)) > 0:
                    need[BOUGHT[m][5], w].append((m, qty))
                    on_order[m, w] += qty
            elif have < max(expected(m, w, day, cover), ordered):
                qty = in_lots(m, max(expected(m, w, day, cover + 30), ordered) - have)
                need[BOUGHT[m][5], w].append((m, qty))
                on_order[m, w] += qty
        for (key, w), items in need.items():
            s = supplier[key]
            po = dict(sup=s, plant=w, items=items, pr_day=day, day=cal.add(day, 1), ebeln=None, received=None,
                      due=cal.on_or_after(day + dt.timedelta(days=1 + s["lead"])))
            po["gr"] = cal.add(po["due"], rnd.choice([-2, -1, 0, 0, 0, 0, 1, 2, 4]))
            purchase_orders.append(po)

    def receive(day, po):
        w = po["plant"]
        move_no, vals = move_goods(day, w, "BOUGHT", po["items"], +1, PURCHASE=po["ebeln"],
                                   PURCH_LINE=list(range(1, len(po["items"]) + 1)))
        lines = []
        for line, ((m, qty), val) in enumerate(zip(po["items"], vals), 1):
            on_order[m, w] -= qty
            ref = dict(PART=m, PLANT=w, PURCHASE=po["ebeln"], PURCH_LINE=line)
            net = money(qty * po_price[m] / mat[m]["per"])
            lines.append(dict(acct=inv(m), amt=val, QTY=qty, **ref))
            lines.append(dict(acct="219000", amt=-net, **ref))
            if abs(net - val) >= 0.005:
                lines.append(dict(acct="530000", amt=round(net - val, 2), **ref))
        enter(day, "MOVE", "FIMM", 5000000001, move_no, lines)
        po["received"] = day
        at(cal.add(day, rnd.randint(1, 5)), supplier_invoice, po)

    def supplier_invoice(day, po):
        belnr_mm, lifnr = R.take("BILLS", 5105600001), po["sup"]["lifnr"]
        nets = [money(q * po_price[m] / mat[m]["per"]) for m, q in po["items"]]
        gross = money(sum(nets))        # parts bought to build with carry no sales tax
        W.add("BILLS", BILL=belnr_mm, SUPPLIER=lifnr, DAY=d(day))
        lines = [dict(acct="211000", amt=-gross, BILL=belnr_mm)]
        for i, ((m, qty), net) in enumerate(zip(po["items"], nets), 1):
            ref = dict(PURCHASE=po["ebeln"], PURCH_LINE=i)
            W.add("BILL_LINES", BILL=belnr_mm, LINE=i, PURCHASE=po["ebeln"], PURCH_LINE=i, QTY=qty, AMOUNT=net)
            lines.append(dict(acct="219000", amt=net, PART=m, **ref))
        entry = enter(day, "BILL", "RE", 5100000001, belnr_mm, lines)
        at(cal.on_or_after(day + dt.timedelta(days=TERMS[po["sup"]["zterm"]])), pay_supplier,
           dict(bill=belnr_mm, gross=gross, entry=entry))

    def pay_supplier(day, p):
        kz = enter(day, "PAID", "KZ", 1500000001, None, [
            dict(acct="211000", amt=p["gross"], BILL=p["bill"]), dict(acct="110000", amt=-p["gross"])])
        clear(kz, [(p["entry"], 1), (kz, 1)])

    # ------------------------------------------------------------ sales
    def item_values(o):
        """Each line of an order with what its goods cost, before tax and shipping."""
        for line, m, qty in o["items"]:
            yield line, m, float(qty), money(trade_price(m, o["channel"]) * qty)

    def credit_check(o):
        """A wholesale order passes when what the customer owes, counting orders on the way, stays within the limit."""
        c = o["cust"]
        if c["owes"] + o["gross"] > c["limit"]:
            return False
        c["owes"] = round(c["owes"] + o["gross"], 2)
        return True

    def enter_order(day, o):
        boat_item = o["items"][0][0] if o["boats"] else None
        for line, m, qty, _net in item_values(o):
            W.add("ORDER_LINES", SALESORDER=o["vbeln"], LINE=line, PART=m, QTY=qty, PRICE=trade_price(m, o["channel"]),
                  FOR_LINE=boat_item if m in OPTIONS else None)
        number = f"PO-{rnd.randint(10000, 99999)}"      # drawn for every order, so that the year stays the same
        o["ref"] = None if o["buyer"] in ("family", "counter", "web") else number
        o["check"] = ("PASSED" if credit_check(o) else "BLOCKED") if o["channel"] == WHOLESALE else None
        entered.append(o)
        if o["ahead"] and not o["paid_ahead"]:
            if o["channel"] == ONLINE:
                pay_ahead(day, o)       # the store takes the money before it takes the order
            else:
                at(cal.add(day, rnd.randint(0, 3)), pay_ahead, o)

    entered = []        # orders as they came in; the headers are written at the end, with the last credit status

    def pay_ahead(day, o):
        """A deposit, or an online payment: money in, and a debt to the customer until the invoice."""
        dz = enter(day, "RECEIVED", "DZ", 1400000001, None, [
            dict(acct="110000", amt=o["ahead"]),
            dict(acct="212000", amt=-o["ahead"], SALESORDER=o["vbeln"])])
        o["paid_ahead"] = (dz, 2)

    def deliver(day, o):
        w = o["plant"]
        entries = [(m, float(q)) for _line, m, q in o["items"]]
        move_no, vals = move_goods(day, w, "SHIPPED", entries, -1, SALESORDER=o["vbeln"], ORDERLINE=[line for line, _m, _q in o["items"]])
        lines = []
        for (m, qty), val in zip(entries, vals):
            lines.append(dict(acct="500000", amt=val, PART=m, PLANT=w, QTY=qty, SALESORDER=o["vbeln"]))
            lines.append(dict(acct=inv(m), amt=-val, PART=m, PLANT=w, QTY=-qty))
        enter(day, "MOVE", "FIMM", 5000000001, move_no, lines)
        parcels[day.month] += o["channel"] == ONLINE
        at(cal.add(day, rnd.randint(0, 1)), bill, o)

    def bill(day, o):
        vb = R.take("INVOICES", 90000001)
        lines = []
        for _line, m, qty, net in item_values(o):
            lines.append(dict(acct="400000", amt=-net, PART=m, PLANT=o["plant"], QTY=-qty, SALESORDER=o["vbeln"]))
        if o["shipping"]:
            lines.append(dict(acct="401000", amt=-o["shipping"], SALESORDER=o["vbeln"]))
        if o["tax"]:
            lines.append(dict(acct="220000", amt=-o["tax"]))
            collected[o["cust"]["state"], day.month] += o["tax"]
        sold_in[o["cust"]["state"]] += o["net"]
        enter(day, "INVOICE", "RV", 0, vb, [dict(acct="121000", amt=o["gross"], SALESORDER=o["vbeln"])] + lines, number=vb)
        W.add("INVOICES", INVOICE=vb, SALESORDER=o["vbeln"], DAY=d(day), TAX=o["tax"])
        lines = []
        for _line, m, _qty, net in item_values(o):
            if m in BOATS:
                aside = money(net * co.WARRANTY_PERCENT / 100)
                lines += [dict(acct="670000", amt=aside, PART=m, PLANT=o["plant"], SALESORDER=o["vbeln"]),
                          dict(acct="213000", amt=-aside, PART=m, PLANT=o["plant"], SALESORDER=o["vbeln"])]
        if lines:
            enter(day, "WARRANTY", "SA", 100000001, vb, lines)
        open_items = [(vb, 1)]
        if o["ahead"]:      # the deposit now pays part of the invoice, or all of it
            da = enter(day, "APPLIED", "DA", 1600000001, None, [
                dict(acct="212000", amt=o["ahead"], SALESORDER=o["vbeln"]),
                dict(acct="121000", amt=-o["ahead"], SALESORDER=o["vbeln"])])
            clear(da, [o["paid_ahead"], (da, 1)])
            open_items.append((da, 2))
            if o["ahead"] == o["gross"]:
                clear(da, open_items)
                return
        if o["channel"] == WHOLESALE:       # 30 or 45 days, and some pay late
            c = o["cust"]
            at(cal.on_or_after(day + dt.timedelta(days=c["pay_days"] + rnd.randint(0, c["late"]))), customer_pays,
               dict(order=o["vbeln"], rest=o["gross"], open_items=open_items, trade=c))
            return
        # The rest is due at delivery. Families pay at once; a guide in season can take up to two weeks.
        at(cal.add(day, rnd.randint(*{"guide": (0, 10), "family": (0, 1), "counter": (0, 0)}[o["buyer"]])), customer_pays,
           dict(order=o["vbeln"], rest=money(o["gross"] - o["ahead"]), open_items=open_items))

    def clear(by, items):
        clear_updates.extend((by, number, line) for number, line in items)

    def customer_pays(day, p):
        dz = enter(day, "RECEIVED", "DZ", 1400000001, None, [
            dict(acct="110000", amt=p["rest"]), dict(acct="121000", amt=-p["rest"], SALESORDER=p["order"])])
        clear(dz, p["open_items"] + [(dz, 2)])
        if "trade" in p:
            p["trade"]["owes"] = round(p["trade"]["owes"] - p["rest"], 2)

    def month_end(day):
        lines = []
        for k, (_t, _l, _plant, over) in zip(kostl, co.COST_CENTERS):       # pay is posted by orf_pay.py
            lines.append(dict(acct="610000", amt=money(over * co.OVERHEAD / 12 * rnd.uniform(0.9, 1.1)), COSTCENTER=k))
        if parcels[day.month]:
            lines.append(dict(acct="630000", amt=money(parcels[day.month] * co.PARCEL_COST), COSTCENTER=kostl[4]))
        lines.append(dict(acct="680000", amt=co.ERP_FEE, COSTCENTER=center["Finance"]))
        lines.append(dict(acct="110000", amt=-money(sum(l["amt"] for l in lines))))
        enter(day, "COSTS", "SA", 100000001, None, lines)
        interest, back = co.loan_payments()[day.month - 1]
        enter(day, "LOAN", "SA", 100000001, f"{day:%Y-%m}", [
            dict(acct="650000", amt=interest, COSTCENTER=center["Finance"]), dict(acct="230000", amt=back),
            dict(acct="110000", amt=-money(interest + back))])
        wear = [dict(acct="640000", amt=money(co.worn_off(x, co.EQUIPMENT_YEARS, day.month) - co.worn_off(x, co.EQUIPMENT_YEARS, day.month - 1)),
                     COSTCENTER=center[where]) for _name, where, x in co.EQUIPMENT]
        enter(day, "WEAR", "SA", 100000001, f"{day:%Y-%m}", wear + [dict(acct="161000", amt=-money(sum(l["amt"] for l in wear)))])
        count_unfinished(day)
        for state, (months, due) in co.TAX_RETURNS.items():
            if day.month % months == 0 and day.month < 12:      # what December closes is due next year
                following = dt.date(year, day.month + 1, 1)
                last = (following + dt.timedelta(days=31)).replace(day=1) - DAY
                at(cal.on_or_after(min(following + dt.timedelta(days=due - 1), last)), pay_sales_tax,
                   (state, range(day.month - months + 1, day.month + 1)))

    def pay_sales_tax(day, what):
        state, months = what
        if amount := money(sum(collected[state, m] for m in months)):
            enter(day, "SALESTAX", "SA", 100000001, f"{state}{year}-{months[-1]:02d}",
                   [dict(acct="220000", amt=amount), dict(acct="110000", amt=-amount)])

    # ================================================================== the year, one workday at a time
    todo = defaultdict(list)    # day -> [(function, argument)] in the order they were booked

    def at(day, what, arg):
        todo[day].append((what, arg))

    waiting_book, open_orders = list(book), []
    for day in [y0] + workdays:
        while waiting_book and waiting_book[0]["erdat"] <= day:     # weekend orders keep their own date
            o = waiting_book.pop(0)
            enter_order(o["erdat"], o)
            open_orders.append(o)
        if day == y0:
            continue        # January 1: opening balances and the open order book, then the shop opens
        for po in purchase_orders:
            if po["day"] == day:
                po["ebeln"] = R.take("EBELN", 4500000001)
            elif po["ebeln"] and not po["received"] and po["gr"] <= day:
                receive(day, po)
        for run in [r for r in runs if day in r.get("report_on", ())]:
            report_steps(day, run)
            if run["finish"] == day:
                finish_run(day, run)
        for o in open_orders:       # money has come in since: does a blocked order fit now?
            if o["check"] == "BLOCKED" and credit_check(o):
                o["check"] = "RELEASED"
        for o in open_orders:       # a boat run is opened about two weeks before the customer wants the boat; a wooden one long before
            if not o["boats"]:
                o["runs"] = []
                continue
            start = LINES[o["line"]].get("start", co.START)
            opens = start + LINES[o["line"]].get("open", co.OPEN)
            if "runs" not in o and (o["paid_ahead"] or o["check"] in ("PASSED", "RELEASED")) and cal.add(o["vdatu"], -opens) <= day:
                o["runs"] = [create_run(day, o["plant"], o["items"][0][1], 1, max(day, cal.add(o["vdatu"], -start)), o["vbeln"], o["items"][0][0])
                             for _ in range(o["boats"])]
        for hull, w in hull_day[day]:
            create_run(day, w, hull, 1, day)
        for (m, w), (lot, low) in co.RUN_LOT.items():
            coming = sum(r["qty"] for r in runs if r["mat"] == m and r["plant"] == w and not r["done"])
            # wanted by boat runs not started yet, by orders going out in the next 15 workdays, and by Portland
            promised = sum(q for r in runs if r["plant"] == w and not r["finish"] for p, q in r["parts"] if p == m)
            promised += sum(q for o in open_orders if o["plant"] == w and o["vdatu"] <= cal.add(day, 15)
                            for _p, x, q in o["items"] if x == m)
            if m in co.SENT_TO_PORTLAND:
                promised += max(0.0, portland_needs(day, m) - stock[m, PORTLAND])
            if stock[m, w] + coming - promised < low:
                create_run(day, w, m, lot, cal.add(day, 1))
        if day.weekday() == 0 or cal.add(day, -1).isocalendar()[1] != day.isocalendar()[1]:
            truck(day)              # the first workday of the week
            buy(day)
        for run in sorted((r for r in runs if not r["finish"] and r["start"] <= day),
                          key=lambda r: (r["start"], r["aufnr"])):
            start_run(day, run)
        for o in sorted(open_orders, key=lambda o: (o["vdatu"], o["vbeln"])):
            ready = o["vdatu"] <= day and o["check"] != "BLOCKED" and "runs" in o and all(r["done"] for r in o["runs"])
            if ready and all(stock[m, o["plant"]] >= q for _p, m, q in o["items"]):
                deliver(day, o)
                open_orders.remove(o)
        while todo[day]:
            what, arg = todo[day].pop(0)
            what(day, arg)
        if cal.add(day, 1).month != day.month:
            month_end(day)

    # ================================================================== people: who did the work, time cards, pay
    orf_pay.build(W, runs, cal, year, a.seed, wc_kostl, kostl,
                  lambda day, kind, key, lines: enter(day, kind, "PY", 300000001, key, lines))

    labor = sum(totals[a] for a in ("620000", "621000", "622000", "623000"))
    if tax := co.business_tax(sold_in["OR"], sum(sold_in.values()), totals["500000"], labor):
        enter(workdays[-1], "OURTAX", "SA", 100000001, str(year), [
            dict(acct="660000", amt=tax, COSTCENTER=center["Finance"]), dict(acct="222000", amt=-tax)])

    # ================================================================== documents whose rows carry their final state
    for o in entered:
        W.add("ORDERS", SALESORDER=o["vbeln"], CUSTOMER=o["cust"]["kunnr"], OUTLET=o["outlet"], PLANT=o["plant"], DAY=d(o["erdat"]),
              WANTED=d(o["vdatu"]), THEIR_NO=o["ref"], SHIPPING=o["shipping"], CREDIT=o["check"])
    for po in purchase_orders:
        number = po["ebeln"] or R.take("EBELN", 4500000001)     # asked for, not ordered yet: it has its number already
        W.add("PURCHASES", PURCHASE=number, SUPPLIER=po["sup"]["lifnr"], PLANT=po["plant"], ASKED=d(po["pr_day"]),
              ORDERED=d(po["day"]) if po["ebeln"] else None, DUE=d(po["due"]))
        for i, (m, qty) in enumerate(po["items"], 1):
            W.add("PURCH_LINES", PURCHASE=number, LINE=i, PART=m, QTY=qty, PRICE=po_price[m], PRICE_PER=mat[m]["per"])
    for r in runs:
        m, w = r["mat"], r["plant"]
        W.add("RUNS", RUN=r["aufnr"], BOM=bom_of[m, w], QTY=r["qty"], OPENED=d(r["created"]), START_DAY=d(r["start"]),
              DUE_DAY=d(cal.add(r["start"], MADE[m][3])), SALESORDER=r["so"], ORDERLINE=r["line"])
        for i, (p, q) in enumerate(r["parts"], 1):
            W.add("RUN_PARTS", RUN=r["aufnr"], LINE=i, PART=p, QTY=q, STEP=co.takes_at(m, p) + 1)
        for i in range(len(MADE[m][5])):
            W.add("RUN_STEPS", RUN=r["aufnr"], STEP=i + 1, **(r["reports"][i] if i < len(r["reports"]) else {}))
    for (m, w), qty in stock.items():
        made = m in MADE and w in MADE_AT[m]
        W.add("STOCK", PART=m, PLANT=w, PLACE=sloc_of(m), ON_HAND=qty, KEEP_MIN=co.RUN_LOT.get((m, w), (0, None))[1],
              SOURCE=("ORDER" if to_order(m, w) else "BUY") if m in BOUGHT else "MAKE" if made else "TRUCK",
              MAKE_DAYS=MADE[m][3] if made else None, COST=mat[m]["std"], COST_PER=mat[m]["per"])
    W.flush()
    conn.executemany("UPDATE ENTRY_LINES SET SETTLED_BY = ? WHERE ENTRY = ? AND LINE = ?", clear_updates)
    conn.execute("CREATE TABLE s4style_meta (key TEXT PRIMARY KEY, value TEXT)")    # the shared feed script reads it
    meta = {"generator": "generate_orf.py", "generator_version": GENERATOR_VERSION, "company": co.COMPANY,
            "sf": "1", "seed": str(a.seed), "year": str(year), "sqlite_version": sqlite3.sqlite_version}
    conn.executemany("INSERT INTO s4style_meta VALUES (?,?)", sorted(meta.items()))
    conn.commit()
    counts = {t: conn.execute(f'SELECT COUNT(*) FROM "{t}"').fetchone()[0] for t in ORDER}
    conn.close()
    print(json.dumps({"seed": a.seed, "rows": counts, "total": sum(counts.values())}))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
