"""Runs a company's year, one workday at a time, and writes every table to SQLite.

make_year() takes the facts and nothing else about the company: README.md lists what a facts file must have. The same facts and the
same seed give the same rows. The order of the random draws is part of that: a draw added in the middle changes the whole year.

How a year goes. The year runs forward from a counted opening stock. A run starts only when its parts are on the shelf, so a late
delivery makes an order late instead of stock going below zero.
  * a product is made for one line of one order. Most start from a base (LINES: base), made one at a time to stock, at a steady pace
    that a forecast sets. The first forecast is last year's sales; some months of the year it is made again from the orders so far;
    a product without a base is built from the first cut for its order, and each of its steps is done on its own day;
  * other made parts are built in batches, to stock, when the shelf runs low, and a weekly truck takes some to the other plants;
  * parts and goods are bought once a week, against the forecast and the supplier's lead time;
  * an order carries its options as lines under the product, and a deposit, which stays a debt to the customer until the invoice;
    no run opens before the deposit is in;
  * goods are resold as bought: with a product, over the counter, or online, where they are paid first and sent by parcel;
  * wholesale orders get a trade price and days to pay. An order that would take the customer over the credit limit is blocked, and goes
    ahead once enough of the older invoices are paid;
  * what spoils (KEEPS) is kept in batches, each with a last good day. The oldest goes first, and what is past its day is thrown out
    in the morning, before anyone can use or send it;
  * some goods come on fixed days whether anyone needs them or not (PICKUPS), and a run starts as soon as there is enough for one
    (MADE_FROM). One kind can be made only from what the others leave (LEFTOVER). A run can give something else beside what it is
    for (ALSO_MAKES), which carries its own planned cost, and the main thing carries the rest. A batch may have to age before it is
    sold (AGES). A run can lose some of what it makes (LOSES), and a batch can wait for a test before it may be sold (TESTED);
  * a customer can want the same each week (STANDING), and a company can send what it has and drop the rest (SENDS_WHAT_IT_HAS);
  * a customer can get money off the next bill for what went bad on their own shelf (TAKES_BACK). Nothing comes back to ours;
  * labor is posted to the run, and each finished run settles its variance. A run still open at a month end is on the books as unfinished;
  * sales tax is paid over to each state when that state wants it, equipment wears out, a loan is paid back with interest, and part of
    each product's price is set aside for warranty repairs. The state's business tax is worked out on the last day;
  * pay comes from time cards and rates, twice a month (pay.py).
"""
from __future__ import annotations

import argparse
import calendar
import datetime as dt
import json
import random
import sqlite3
from collections import Counter, defaultdict
from pathlib import Path

from .pay import Payroll
from .tables import ddl
from .workdays import DAY, Calendar, by_season
from generate_s4style import FIRST, LAST, STREETS, SLOC_FG, SLOC_RAW, Ranges, Writer, d, money  # (tables.py puts the bicycle scripts on the path)

GENERATOR_VERSION = "3.5"
DIRECT, ONLINE, WHOLESALE = "DIRECT", "ONLINE", "WHOLESALE"      # the channels
TERMS = {"NT00": 0, "NT15": 15, "NT30": 30, "NT45": 45}

ACCOUNTS = {  # account: (kind, name). A company's own names for some of them: ACCOUNT_NAMES
    "110000": ("OWN", "Bank account"),
    "121000": ("OWN", "Customers owe us"),
    "140000": ("OWN", "Parts to build with"),
    "141000": ("OWN", "Parts we made ourselves"),
    "142000": ("OWN", "Finished products and options"),
    "143000": ("OWN", "Goods to resell"),
    "144000": ("OWN", "Unfinished work"),
    "160000": ("OWN", "Equipment"),
    "161000": ("OWN", "Equipment, worn off so far"),
    "212000": ("OWE", "Customer deposits on orders not delivered"),
    "211000": ("OWE", "Owed to suppliers"),
    "219000": ("OWE", "Received, supplier's bill not in yet"),
    "220000": ("OWE", "Sales tax owed to the states"),
    "221000": ("OWE", "Payroll taxes and benefits owed"),
    "213000": ("OWE", "Warranty repairs we may have to do"),
    "222000": ("OWE", "Business tax owed"),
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
    "545000": ("COST", "Change in unfinished work"),
    "610000": ("COST", "Rent, power, insurance"),
    "620000": ("COST", "Pay for hours worked"),
    "621000": ("COST", "Payroll taxes and required insurance"),
    "622000": ("COST", "Health insurance"),
    "623000": ("COST", "Paid days off"),
    "630000": ("COST", "Parcel carrier"),
    "640000": ("COST", "Wear on equipment"),
    "650000": ("COST", "Interest on the loan"),
    "660000": ("COST", "Business tax"),
    "670000": ("COST", "Set aside for warranty repairs"),
    "680000": ("COST", "ERP service (PSAP)"),
    "940000": ("INSIDE", "Shop hours moved from Ergs to runs"),
}
THROWN_OUT = {"550000": ("COST", "Thrown out past its day")}      # only for a company whose goods spoil


CREDITED = {"410000": ("COST", "Credits for goods gone bad at a customer")}      # only for a company that gives them (TAKES_BACK)


def price_in(co, m, channel):
    """The price of one piece in a channel: list, or the wholesale price."""
    group = next(what[m][1] for what in (co.MADE, co.BOUGHT, co.BYPRODUCTS) if m in what)
    return money(co.PRICES[m] * (1 - co.TRADE_DISCOUNT[group] / 100)) if channel == WHOLESALE else co.PRICES[m]


def add_up(co, o):
    """What an order comes to, from its lines."""
    o["net"] = money(sum(money(price_in(co, m, o["channel"]) * q) for _line, m, q in o["items"]) + o["shipping"])
    o["tax"] = 0.0 if o["channel"] == WHOLESALE else money(o["net"] * o["cust"]["tax"] / 100)     # sold on, so untaxed
    o["gross"] = money(o["net"] + o["tax"])


def make_year(co, people, tables, made_by, argv=None) -> int:
    """Run one year. co: the company's facts. people: the facts about its people. tables: from tables.for_company(). made_by: the
    name of the script that asked, kept in the data. argv: --out FOLDER, --seed N, --year N."""
    BOUGHT, MADE, MADE_AT, LINES = co.BOUGHT, co.MADE, co.MADE_AT, co.LINES
    PRODUCTS = [m for line in LINES.values() for m in line["builds"]]
    BASES = [line["base"] for line in LINES.values() if line["base"]]
    TO_ORDER = [m for line in LINES.values() if not line["base"] for m in line["builds"]]       # built from the first cut for one order
    OPTIONS = list(dict.fromkeys(m for line in LINES.values() for m in line["options"]))
    KEEPS = co.KEEPS        # what spoils -> how many days after the one it came in or was made it is still good
    if bool(KEEPS) != ("BATCHES" in tables):
        raise SystemExit("STOP: a company whose goods spoil (KEEPS) needs its tables from with_batches(), and no other company does.")
    if odd := set(KEEPS) - set(BOUGHT) - set(MADE) - set(co.BYPRODUCTS) or set(KEEPS) & set(PRODUCTS):
        raise SystemExit(f"STOP: KEEPS can only name what we buy or make to stock. A product made for one order would be thrown out and never made again: {sorted(odd)}")
    for fact, on, there in (("TESTED", co.TESTED, "TESTS" in tables), ("STANDING", co.STANDING, "STANDING_ORDERS" in tables),
                            ("TAKES_BACK", co.TAKES_BACK, "CREDITS" in tables), ("ALSO_MAKES", co.ALSO_MAKES, "ALSO_MADE" in tables)):
        if bool(on) != there:
            raise SystemExit(f"STOP: {fact} needs its tables, and they need {fact}: see tables.py.")
    if odd := set(co.TESTED) - set(KEEPS):
        raise SystemExit(f"STOP: only what is kept in batches can wait for a test: {sorted(odd)}")
    if odd := set(co.AGES) - set(KEEPS):
        raise SystemExit(f"STOP: only what is kept in batches can age: {sorted(odd)}")
    if odd := {part for also in co.ALSO_MAKES.values() for part in also} ^ set(co.BYPRODUCTS):
        raise SystemExit(f"STOP: ALSO_MAKES and BYPRODUCTS must name the same things: {sorted(odd)}")
    if odd := set(co.TAKES_BACK) - set(KEEPS):
        raise SystemExit(f"STOP: a credit names the batch, so only what is kept in batches can have one: {sorted(odd)}")
    PICKED_UP = {part for _weekday, _key, part, _qty in co.PICKUPS}
    MAIN, PLANTS = co.MAIN_PLANT, [plant for plant, *_x in co.PLANTS]
    TOWN = {plant: town for plant, _name, town, _state in co.PLANTS}

    ap = argparse.ArgumentParser()
    ap.add_argument("--seed", type=int, default=1959)
    ap.add_argument("--year", type=int, default=2025)
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args(argv)
    rnd, year = random.Random(a.seed), a.year
    back = random.Random(f"{a.seed} credits")       # draws of its own, so that credits change nothing else in the year
    y0, y1 = dt.date(year, 1, 1), dt.date(year, 12, 31)
    cal = Calendar(y0 - dt.timedelta(days=120), y1 + dt.timedelta(days=200))
    workdays = [x for x in cal.days if y0 <= x <= y1]

    (a.out / "sqlite").mkdir(parents=True, exist_ok=True)
    dbp = a.out / "sqlite" / "s4style_erp.sqlite"
    dbp.unlink(missing_ok=True)
    conn = sqlite3.connect(dbp)
    for t in tables:
        conn.execute(ddl(tables, t))
    W, R = Writer(conn), Ranges()
    W.cols = {t: [c[0] for c in tables[t]["cols"]] for t in tables}

    # ------------------------------------------------------------ company, accounts, shop
    W.add("COMPANY", NAME=co.COMPANY, CITY=co.HQ, STATE=co.STATE, MONEY="USD", **co.COMPANY_FIELDS)
    for w, name, city, st in co.PLANTS:
        W.add("PLANTS", PLANT=w, NAME=name, CITY=city, STATE=st)
        W.add("PLACES", PLANT=w, PLACE=SLOC_RAW, NAME=co.PLACES[0])
        W.add("PLACES", PLANT=w, PLACE=SLOC_FG, NAME=co.PLACES[1])
    for code, text in co.CHANNELS.items():
        W.add("CHANNELS", CHANNEL=code, NAME=text, SHIPPING=co.SHIPPING if code == ONLINE else 0.0)
    for code, (text, channel) in co.OUTLETS.items():
        W.add("OUTLETS", OUTLET=code, NAME=text, CHANNEL=channel)
    for acct, (kind, text) in {**ACCOUNTS, **(THROWN_OUT if KEEPS else {}), **(CREDITED if co.TAKES_BACK else {})}.items():
        W.add("ACCOUNTS", ACCOUNT=acct, NAME=co.ACCOUNT_NAMES.get(acct, text), KIND=kind)
    kostl = [f"{1000 + i * 10:010d}" for i in range(len(co.COST_CENTERS))]
    for k, (text, lead, _plant, _over) in zip(kostl, co.COST_CENTERS):
        W.add("COSTCENTERS", COSTCENTER=k, NAME=text, LEAD=lead)
    wc_kostl = {}
    for code, w, text, cc in co.WORK_CENTERS:
        wc_kostl[code, w] = kostl[cc]
        kind, skill, tools = co.ERG_KINDS[code]
        W.add("ERGS", ERG=co.erg_name(code, w), NAME=f"{text}, {TOWN[w]}", PLANT=w, KIND=kind,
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
    for m, (typ, grp, unit, _wt, text, std, per) in co.BYPRODUCTS.items():
        mat[m] = dict(typ=typ, grp=grp, unit=unit, text=text, std=std, per=per)
    for m, (typ, grp, text, _days, parts, steps) in MADE.items():    # parts are listed before what uses them
        cost = sum(money(q * (1 + s / 100) * mat[p]["std"] / mat[p]["per"]) for p, q, s in parts)
        cost -= sum(q * mat[p]["std"] / mat[p]["per"] for p, q in co.ALSO_MAKES.get(m, {}).items())       # carried by what else comes out
        hours = sum(h for _w, _t, h in steps)
        mat[m] = dict(typ=typ, grp=grp, unit="EA", text=text, std=money(cost + hours * co.LABOR_RATE), per=1)

    def sloc_of(m):
        return SLOC_FG if mat[m]["typ"] in ("PRODUCT", "GOODS") else SLOC_RAW

    def value(m, qty):
        return money(qty * mat[m]["std"] / mat[m]["per"])

    # ---- where each material is kept, and how much of it one product uses there
    # use[(material, plant)][line] = [pieces that follow the season, pieces that follow the steady making of its base]
    use = defaultdict(lambda: defaultdict(lambda: [0.0, 0.0]))

    def add_use(m, w, line, qty, steady=False):
        use[m, w][line][steady] += qty if LINES[line]["base"] else 0        # what is built from the first cut has its parts bought for its order
        if m in MADE:
            made_in = w if w in MADE_AT[m] else MADE_AT[m][0]
            if made_in != w:
                use[m, made_in][line][steady] += qty
            for part, q, scrap in MADE[m][4]:
                add_use(part, made_in, line, qty * q * (1 + scrap / 100), steady or m in BASES)
    for key, line in LINES.items():
        direct = 1 - line["dealers"]
        for m, share in line["builds"].items():
            add_use(m, line["plant"], key, share)
        for m, share in [*line["options"].items(), *line["goods"].items()]:
            add_use(m, line["plant"], key, share * direct)
        for m, (chance, each, _taken) in co.GEAR.items():
            add_use(m, line["plant"], key, chance * each * direct)
    # what is made as fast as its main input comes in: how much of everything a day needs, weekends counted
    a_day, made_of = defaultdict(float), defaultdict(list)      # made_of: (main input, plant) -> what is made from it
    for (m, w), (main_input, lot) in co.MADE_FROM.items():
        made_of[main_input, w].append((m, lot, next(q * (1 + scrap / 100) for part, q, scrap in MADE[m][4] if part == main_input)))
    a_week = Counter()      # what the standing orders ask for in a usual week. It says how what we have is shared
    for _weekday, usual in co.STANDING.values():
        a_week.update(usual)
    for (m, w), (main_input, _lot) in co.MADE_FROM.items():
        needs, together = {part: q * (1 + scrap / 100) for part, q, scrap in MADE[m][4]}, made_of[main_input, w]
        if len(together) > 1 and (odd := [x for x, *_ in together if not a_week[x]]):
            raise SystemExit(f"STOP: goods made from the same {main_input} share it by their standing orders (STANDING), and there are none for {odd}.")
        share = needs[main_input] * a_week[m] / sum(each * a_week[x] for x, _lot, each in together) if len(together) > 1 else 1
        made_a_day = share * sum(qty for _weekday, _key, part, qty in co.PICKUPS if part == main_input) / 7 / needs[main_input]
        for part, q in [(m, 0.0), *needs.items()]:
            a_day[part, w] += made_a_day * q
            use[part, w].update({})
        for part in co.ALSO_MAKES.get(m, {}):
            use[part, w].update({})
    kept = [(m, w) for m in mat for w in PLANTS if (m, w) in use]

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
            for i, (part, q) in enumerate(co.ALSO_MAKES.get(m, {}).items(), 1):
                W.add("ALSO_MADE", BOM=b, LINE=i, PART=part, QTY=float(q))
    po_price = {}
    for m in BOUGHT:
        s = supplier[BOUGHT[m][5]]
        po_price[m] = money(mat[m]["std"] * s["factor"])
        W.add("OFFERS", SUPPLIER=s["lifnr"], PART=m, PRICE=po_price[m], PRICE_PER=mat[m]["per"], DAYS=s["lead"])
        for key in dict.fromkeys(k for _weekday, k, part, _qty in co.PICKUPS if part == m and k != BOUGHT[m][5]):       # others who bring the same
            W.add("OFFERS", SUPPLIER=supplier[key]["lifnr"], PART=m, PRICE=po_price[m], PRICE_PER=mat[m]["per"], DAYS=supplier[key]["lead"])

    for m, price in co.PRICES.items():
        channels = [DIRECT] + [ONLINE] * (m in co.GEAR) + [WHOLESALE] * (mat[m]["grp"] in co.TRADE_DISCOUNT)
        for channel in channels:
            W.add("PRICES", CHANNEL=channel, PART=m, PRICE=price_in(co, m, channel), FROM_DAY=d(before))
    for st, pct in co.TAX_PERCENT.items():
        W.add("SALESTAX", STATE=st, PERCENT=pct, FROM_DAY=d(before))

    # ================================================================== the order book
    # A season table gives the products wanted in each month of this year; the first two months of next year fill
    # the book at year end. Orders for a product arrive weeks ahead (AHEAD). Those already on the books at go-live are
    # loaded on January 1.
    wanted = {key: by_season(line["a_year"], line["season"]) for key, line in LINES.items()}
    book = []
    for key, line in LINES.items():
        ahead, openings = line.get("ahead", co.AHEAD), dict(line.get("openings", []))
        months = list(enumerate(wanted[key])) + [(12 + m, wanted[key][m]) for m in range(6 if openings else 2)]
        for mth, left in months:
            days = [x for x in cal.days if (x.year - year) * 12 + x.month - 1 == mth and x >= y0 + dt.timedelta(days=13)]
            if openings and left:
                days = [cal.on_or_after(dt.date(year + mth // 12, mth % 12 + 1, openings[mth % 12 + 1]))]
            while left:
                vdatu = rnd.choice(days)
                erdat = max(y0, cal.on_or_after(vdatu - dt.timedelta(days=rnd.randint(*ahead))))
                build = rnd.choices(list(line["builds"]), weights=list(line["builds"].values()))[0]
                o = dict(erdat=erdat, vdatu=vdatu, line=key, plant=line["plant"])
                # a dealer's order brings 2 or 3, so fewer orders than products are a dealer's
                if rnd.random() < line["dealers"] / (2.2 - 1.2 * line["dealers"]):
                    qty = min(left, rnd.choice([1, 2, 2, 3, 3]))
                    o.update(buyer=co.DEALER, channel=WHOLESALE, outlet=co.TRADE_DESK, goods=[(build, qty)])
                else:
                    regular = rnd.random() < line["regulars"]
                    qty = min(left, rnd.choice([1, 1, 2])) if regular else 1
                    with_it = [(m, sum(rnd.random() < share for _ in range(qty))) for m, share in line["goods"].items()]
                    options = [(m, qty) for m, share in line["options"].items() if rnd.random() < share]
                    gear = [(m, n * qty) for m, (chance, n, _c) in co.GEAR.items() if rnd.random() < chance]
                    outlets = co.OUTLET_MIX[0 if erdat > y0 and erdat.month <= 5 else 1]
                    outlet = rnd.choices(list(outlets), weights=list(outlets.values()))[0]
                    o.update(buyer="regular" if regular else "family", channel=DIRECT,
                             outlet=co.COUNTER_OUTLET[line["plant"]] if outlet == "plant" else outlet,
                             goods=[(build, qty), *options, *with_it, *gear])
                left -= qty
                book.append(o)
    plant_season = {}       # a plant's counter is busy when its products are wanted
    for w in co.COUNTER_SALES:
        lines = [k for k, line in LINES.items() if line["plant"] == w]
        total = sum(LINES[k]["a_year"] for k in lines)
        plant_season[w] = [100 * sum(wanted[k][m] for k in lines) / total for m in range(12)]
        for mth, sales in enumerate(by_season(co.COUNTER_SALES[w], plant_season[w])):
            days = [x for x in workdays if x.month - 1 == mth]
            for _ in range(sales):
                day = rnd.choice(days)
                picks = rnd.sample(list(co.GEAR), k=rnd.choice([1, 1, 2]))
                book.append(dict(erdat=day, vdatu=day, buyer="regular" if rnd.random() < co.REGULARS_AT_COUNTER else "counter", plant=w,
                                 channel=DIRECT, outlet=co.COUNTER_OUTLET[w], goods=[(m, co.GEAR[m][2]) for m in picks]))
    for kind, (_group, orders, season, goods) in co.TRADE_KINDS.items():       # goods by the case
        for mth, n in enumerate(by_season(orders, season)):
            days = [x for x in workdays if x.month - 1 == mth]
            for _ in range(n):
                day = rnd.choice(days)
                picks = [(m, rnd.choice(sizes)) for m, (chance, sizes) in goods.items() if rnd.random() < chance]
                picks = picks or [(m, sizes[0]) for m, (_chance, sizes) in list(goods.items())[:1]]
                book.append(dict(erdat=day, vdatu=cal.add(day, rnd.randint(3, 10)), buyer=kind, channel=WHOLESALE,
                                 outlet=co.TRADE_DESK, plant=MAIN, goods=picks))
    for mth, orders in enumerate(by_season(co.ONLINE_ORDERS, co.ONLINE_SEASON)):    # any day, weekends too
        days = [y0 + i * DAY for i in range(1, (workdays[-1] - y0).days + 1) if (y0 + i * DAY).month - 1 == mth]
        for _ in range(orders):
            day = rnd.choice(days)
            picks = rnd.sample(list(co.GEAR), k=rnd.choice([1, 1, 2, 3]))
            book.append(dict(erdat=day, vdatu=cal.add(day, 1 if day in cal.index else 0), buyer="web", channel=ONLINE,
                             plant=MAIN, outlet=co.WEB, goods=[(m, rnd.choice([1, 1, 2])) for m in picks]))
    standing = {name: f"S{i:05d}" for i, name in enumerate(co.STANDING, 1)}
    starts = {m: dt.date(year, *when) for m, when in co.STANDING_FROM.items()}       # what customers want only from some day on
    for name, (weekday, usual) in co.STANDING.items():
        first = y0 + dt.timedelta(days=(weekday - y0.weekday()) % 7)
        for day in (first + dt.timedelta(days=7 * i) for i in range(55)):
            swing = co.STANDING_SEASON[day.month - 1] / 100 * 12
            picks = [(m, co.STANDING_PACK * round(q / co.STANDING_PACK * swing * rnd.uniform(1 - co.STANDING_SWING, 1 + co.STANDING_SWING))) for m, q in usual.items()]
            wanted_on = cal.on_or_after(day)
            picks = [(m, q) for m, q in picks if wanted_on >= starts.get(m, y0)]
            if wanted_on.year >= year and cal.on_or_after(y0) < wanted_on and any(q for _m, q in picks):
                book.append(dict(erdat=max(y0, cal.add(wanted_on, -co.STANDING_AHEAD)), vdatu=wanted_on, buyer=co.TRADE_BUYERS[name][0], who=name,
                                 channel=WHOLESALE, plant=MAIN, outlet=co.TRADE_DESK, goods=picks))
    book = [o for o in book if o["erdat"] <= y1]
    book.sort(key=lambda o: (o["erdat"], o["vdatu"]))

    names = [f"{f} {l}" for f in FIRST + co.MORE_FIRST for l in LAST + co.MORE_LAST]
    rnd.shuffle(names)
    regulars, trade, by_name = {}, defaultdict(list), {}
    n_cust = 0

    def customer(name, kind, city, st, zipc, day, terms=None):
        """terms, for who can buy wholesale: days to pay, the credit limit, and how many days late this customer can be."""
        nonlocal n_cust
        k = f"{10000001 + n_cust:010d}"
        n_cust += 1
        pay_days, limit, late = (TERMS[terms[0]], *terms[1:]) if terms else (None, None, None)
        W.add("CUSTOMERS", CUSTOMER=k, NAME=name, KIND=kind, STREET=f"{rnd.randint(10, 9999)} {rnd.choice(STREETS)}", CITY=city, STATE=st,
              ZIP=zipc, PAY_DAYS=pay_days, CREDITLIMIT=terms and float(limit), ADDED=d(day))
        return dict(kunnr=k, state=st, tax=co.TAX_PERCENT[st], pay_days=pay_days, limit=limit, late=late, owes=0.0, unpaid=[])

    for name, city, st, zipc in co.REGULARS:
        regulars[name] = customer(name, co.TRADE_KINDS[co.REGULAR_KIND][0], city, st, zipc, before, co.REGULAR_TERMS)
        trade[co.REGULAR_KIND].append(regulars[name])
    for name, (kind, city, st, zipc, *terms) in co.TRADE_BUYERS.items():
        by_name[name] = customer(name, co.TRADE_KINDS[kind][0], city, st, zipc, before, terms)
        trade[kind].append(by_name[name])
    for name, (weekday, usual) in co.STANDING.items():
        W.add("STANDING_ORDERS", STANDING=standing[name], CUSTOMER=by_name[name]["kunnr"], WEEKDAY=weekday + 1, FROM_DAY=d(before))
        for i, (m, q) in enumerate(usual.items(), 1):
            W.add("STANDING_LINES", STANDING=standing[name], LINE=i, PART=m, QTY=float(q), FROM_DAY=d(starts.get(m, before)))
    counters = {w: customer(c[0], "COUNTER", *c[1:], before) for w, c in co.COUNTERS.items()}
    shoppers = []
    for i, o in enumerate(book):
        if "who" in o:
            o["cust"] = by_name[o["who"]]
        elif o["channel"] == WHOLESALE:
            o["cust"] = rnd.choice(trade[o["buyer"]])
        elif o["buyer"] == "counter":
            o["cust"] = counters[o["plant"]]
        elif o["buyer"] == "regular":
            o["cust"] = regulars[rnd.choice(list(regulars))]
        elif o["buyer"] == "web" and shoppers and rnd.random() < co.REPEAT_BUYERS:
            o["cust"] = rnd.choice(shoppers)
        else:
            web = o["buyer"] == "web"
            towns = co.SHOPPER_TOWNS if web else co.TOWNS
            city, st, zipc, _w = rnd.choices(towns, weights=[t[3] for t in towns])[0]
            if not names:
                raise SystemExit("STOP: more buyers than names. Add some to MORE_FIRST and MORE_LAST.")
            o["cust"] = customer(names.pop(), "WEB" if web else "FAMILY", city, st, zipc, o["erdat"])
            if web:
                shoppers.append(o["cust"])
        o["vbeln"] = f"{1 + i:010d}"
        goods = [(m, q) for m, q in o["goods"] if q]
        o["items"] = [(n, m, q) for n, (m, q) in enumerate(goods, 1)]
        o["shipping"] = co.SHIPPING if o["channel"] == ONLINE else 0.0
        add_up(co, o)
        o["made"] = sum(q for m, q in goods if m in PRODUCTS)
        # a deposit on a product sold direct, the whole amount online, nothing at the counter or from a wholesale buyer
        o["ahead"] = money(o["net"] * co.DEPOSIT_PERCENT / 100) if o["made"] and o["channel"] == DIRECT \
            else o["gross"] if o["shipping"] else 0.0
        o["paid_ahead"] = None      # (document, line, year) of the payment, once it is in

    # ================================================================== postings
    stock, on_order = defaultdict(float), defaultdict(float)
    batches = defaultdict(dict)     # (material, plant) -> {(last good day, batch): how many are left}, for what spoils
    old_enough, now = {}, [y0]           # batch -> the first day it is old enough, for what has to age; and today
    tests = {}                      # batch -> {taken, due, fails, and its answer once it is in}
    last_line = defaultdict(int)    # move number -> its last line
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
        W.add("ENTRIES", ENTRY=number, DAY=d(day), KIND=kind, SOURCE=source, MADE_BY=co.MADE_BY)
        for i, l in enumerate(lines, 1):
            amt, acct = l.pop("amt"), l.pop("acct")
            totals[acct] += amt
            W.add("ENTRY_LINES", ENTRY=number, LINE=i, ACCOUNT=acct, AMOUNT=amt, **l)
        return number

    def move_goods(day, w, kind, entries, sign, number=("MOVE", 4900000001), move_no=None, aboard=None, **ref):
        """entries: [(material, quantity)] at plant w. Moves stock and returns the document and each entry's value. An entry of what
        spoils gets a line for each batch. aboard: {material: [(batch, quantity)]}: the batches to move, when they are not the oldest ones.
        For a truck it is filled going out and read coming in."""
        move_no, vals = move_no or R.take(*number), []
        for i, (m, qty) in enumerate(entries, 1):
            stock[m, w] = round(stock[m, w] + sign * qty, 3)
            if stock[m, w] < 0:
                raise AssertionError(f"{day}: {m} went below zero in {w}")
            vals.append(value(m, qty))
            more = {k: v[i - 1] if isinstance(v, list) else v for k, v in ref.items()}
            pieces = [(None, qty)]
            if m in KEEPS:
                pieces = put_away(day, m, w, qty, (aboard or {}).get(m)) if sign > 0 else take(m, w, (aboard or {}).get(m) or oldest(m, w, qty))
                if aboard is not None:
                    aboard[m] = pieces
            so_far = 0.0
            for batch, part_of in pieces:       # each line's value is the step in a running total, so the lines add up to the entry's
                before_it, so_far = value(m, so_far), round(so_far + part_of, 3)
                last_line[move_no] += 1
                row = dict(MOVE=move_no, LINE=last_line[move_no], DAY=d(day), KIND=kind, PART=m, PLANT=w, PLACE=sloc_of(m),
                           QTY=sign * part_of, VALUE=sign * money(value(m, so_far) - before_it), **more)
                if batch:
                    row["BATCH"] = batch[1]
                W.add("MOVES", **row)
        return move_no, vals

    def put_away(day, m, w, qty, brought=None):
        """What spoils goes on the shelf: as a new batch, or as the batches a truck brought."""
        if not brought:
            batch = (day + dt.timedelta(days=KEEPS[m]), R.take("BATCH", 1))
            W.add("BATCHES", BATCH=batch[1], PART=m, MADE=d(day), USE_BY=d(batch[0]))
            if m in co.TESTED and day > y0:     # the opening stock was tested before
                workdays_, percent = co.TESTED[m]
                tests[batch] = dict(taken=day, due=cal.add(day, workdays_), fails=rnd.random() < percent / 100, answer=None)
            if m in co.AGES:
                old_enough[batch] = day + dt.timedelta(days=co.AGES[m])
            brought = [(batch, qty)]
        for batch, q in brought:
            batches[m, w][batch] = round(batches[m, w].get(batch, 0.0) + q, 3)
        return brought

    def waits(batch):
        return batch in tests and not tests[batch]["answer"] or batch in old_enough and old_enough[batch] > now[0]

    def free(m, w):
        """How many may be used or sent: what is on the shelf, less the batches that wait for their test or are too young."""
        return round(stock[m, w] - sum(q for batch, q in batches[m, w].items() if waits(batch)), 3) if m in co.TESTED or m in co.AGES else stock[m, w]

    def oldest(m, w, qty):
        """[(batch, how many)]: the batch whose last good day comes first goes first."""
        pieces = []
        for batch in sorted(b for b in batches[m, w] if not waits(b)):
            if qty <= 0:
                break
            pieces.append((batch, min(qty, batches[m, w][batch])))
            qty = round(qty - pieces[-1][1], 3)
        return pieces

    def take(m, w, pieces):
        shelf = batches[m, w]
        for batch, q in pieces:
            shelf[batch] = round(shelf[batch] - q, 3)
            if not shelf[batch]:
                del shelf[batch]
        return pieces

    def throw_out(day):
        """In the morning: the tests' answers come in. What failed, or was last good before today, leaves the shelf at a cost."""
        for test in tests.values():
            if not test["answer"] and test["due"] <= day:
                test["answer"], test["on"] = "FAILED" if test["fails"] else "PASSED", day
        for w in PLANTS:
            bad = {m: [(batch, q) for batch, q in sorted(shelf.items()) if batch[0] < day or tests.get(batch, {}).get("answer") == "FAILED"]
                   for (m, x), shelf in batches.items() if x == w}
            if old := [(m, round(sum(q for _batch, q in pieces), 3)) for m, pieces in bad.items() if pieces]:
                move_no, vals = move_goods(day, w, "THROWN", old, -1, aboard=bad)
                enter(day, "MOVE", "FIMM", 5000000001, move_no, [line for (m, q), v in zip(old, vals) for line in (
                    dict(acct="550000", amt=v, PART=m, PLANT=w, QTY=q), dict(acct=inv(m), amt=-v, PART=m, PLANT=w, QTY=-q))])

    def inv(m):
        return co.STOCK_ACCOUNT[mat[m]["typ"]]

    # ------------------------------------------------------------ demand the planner expects
    # The shop does not know this year's orders. It has a forecast: products wanted in each month. Every base is then made at a
    # steady pace that covers the months ahead and ends the year with as many on the shelf as it began with.
    base_day = defaultdict(list)        # day -> the bases to start
    guess = {key: list(line["last_year"]) for key, line in LINES.items() if line["base"]}      # the latest forecast, by month
    first_guess = {key: list(months) for key, months in guess.items()}
    to_make = {key: [0] * 12 for key in guess}      # bases to start in each month, by the latest forecast

    def plan_ahead(made_on, first, basis):
        """Make a forecast on this day for the months from `first` (1 to 12) on, and set the pace of the bases by it."""
        number, ahead = R.take("FORECAST", 1, 6), range(first - 1, 12)
        days = [x for x in workdays if x.month >= first]
        for day in days:
            base_day[day] = []
        W.add("FORECASTS", FORECAST=number, MADE_ON=d(made_on), FIRST_DAY=d(dt.date(year, first, 1)), BASIS=basis)
        for key in guess:
            base, w, wanted_in, begun = LINES[key]["base"], LINES[key]["plant"], [0] * 12, [0] * 12
            for o in entered:
                if o.get("line") == key and o["vdatu"].year == year:
                    wanted_in[o["vdatu"].month - 1] += o["made"]
                    begun[o["vdatu"].month - 1] += sum(r["finish"] is not None for r in o.get("runs", []))
            if first > 1:       # halfway from the first forecast to what the orders say, and never fewer than are ordered already
                so_far = (1 + sum(wanted_in[:first - 1]) / max(1, sum(first_guess[key][:first - 1]))) / 2
                for m in ahead:
                    guess[key][m] = max(round(first_guess[key][m] * so_far), wanted_in[m])
            behind = sum(wanted_in[:first - 1]) - sum(begun[:first - 1])       # wanted by now, and still without a base
            need = sum(guess[key][m] - begun[m] for m in ahead) + behind
            keep = co.OPENING_STOCK.get((base, w), 0)
            there = stock[base, w] + sum(r["qty"] for r in runs if r["mat"] == base and r["plant"] == w and not r["done"]) if first > 1 else keep
            n = max(0, int(need + keep - there))
            to_make[key][first - 1:] = [0] * len(ahead)
            for i in range(n):
                day = days[int((i + 0.5) * len(days) / n)]
                base_day[day].append((base, w))
                to_make[key][day.month - 1] += 1
            for m in ahead:
                W.add("FORECAST_LINES", FORECAST=number, PART=base, PLANT=w, FOR_MONTH=d(dt.date(year, m + 1, 1)),
                      WANTED=guess[key][m], TO_MAKE=to_make[key][m])

    def month_share(season, day, span):
        """The part of a year's demand that falls in the next `span` days, by a season table."""
        return sum(season[(day + dt.timedelta(days=i)).month - 1] for i in range(span)) / 100 / 30.4

    def expected(m, w, day, span):
        """Units of a material plant w will use, send or sell in the next `span` days."""
        out = a_day.get((m, w), 0.0) * span
        for key, (seasonal, steady) in use[m, w].items():
            for i in range(span if key in guess else 0):        # what is not in a forecast has its parts bought for its order
                x = day + dt.timedelta(days=i)
                out += (seasonal * guess[key][x.month - 1] + steady * to_make[key][x.month - 1]) / calendar.monthrange(x.year, x.month)[1]
        if m in co.GEAR:
            # an average counter sale has 4/3 different goods; an online order 7/4, each 4/3 pieces
            out += co.COUNTER_SALES[w] * month_share(plant_season[w], day, span) * co.GEAR[m][2] * 4 / 3 / len(co.GEAR)
            if w == MAIN:
                out += co.ONLINE_ORDERS * month_share(co.ONLINE_SEASON, day, span) * 7 / 3 / len(co.GEAR)
                for _group, orders, season, goods in co.TRADE_KINDS.values():
                    chance, sizes = goods.get(m, (0, (0,)))
                    out += orders * month_share(season, day, span) * chance * sum(sizes) / len(sizes)
        return out

    def to_order(m, w):
        """Is this part only for what is built from the first cut? Then it is bought for each order, never for stock."""
        return m not in co.GEAR and (m, w) not in a_day and not any(map(any, use[m, w].values()))

    def in_lots(m, qty):
        lot = BOUGHT[m][8]
        return float(max(1, -(-qty // lot)) * lot)

    runs, entered = [], []      # entered: orders as they came in; the headers are written at the end, with the last credit status
    if guess:
        plan_ahead(cal.on_or_after(dt.date(year - 1, *co.PLANNED_ON)), 1, "Last year's sales, month by month")

    # ------------------------------------------------------------ opening balances
    lines = []
    in_the_shop, from_nothing = {}, [o for o in book if "line" in o and not LINES[o["line"]]["base"]]
    if from_nothing:        # what the first of them needs was bought in December
        first_one = min(from_nothing, key=lambda o: o["vdatu"])
        in_the_shop = {(p, first_one["plant"]): q * (1 + s / 100) for p, q, s in MADE[first_one["goods"][0][0]][4]}

    def opening_stock(m, w):
        if (m, w) in co.OPENING_STOCK:
            return float(co.OPENING_STOCK[m, w])
        if to_order(m, w):
            return round(in_the_shop.get((m, w), 0.0), 3)
        return in_lots(m, expected(m, w, y0, min(supplier[BOUGHT[m][5]]["lead"] + 28, KEEPS.get(m, 999))))
    move_no = None
    for w in PLANTS:
        opening = [(m, opening_stock(m, w)) for m, x in kept if x == w and (m in BOUGHT or (m, w) in co.OPENING_STOCK)]
        opening = [(m, q) for m, q in opening if q]
        move_no, vals = move_goods(y0, w, "OPENING", opening, +1, number=("MOVE0", 4800000001), move_no=move_no)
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
    def create_run(day, w, m, qty, start, so=None, line=None):
        """A production run. so/line: the line of the order it is made for."""
        run = dict(aufnr=R.take("AUFNR", 1000001, 12), plant=w, mat=m, qty=float(qty), start=start, created=day,
                   finish=None, done=None, so=so, line=line, reports=[],
                   parts=[(p, round(q * (1 + s / 100) * qty, 3)) for p, q, s in MADE[m][4]])
        runs.append(run)
        return run

    def runs_out_first(together, w):
        """Of what can be made from the same main input: the one with the least on the shelf and on its way, against a usual week. It must have its
        other parts here; if none has, it is the same choice and the run waits. What is only made from leftovers (LEFTOVER) gets its turn when
        that one still has enough. together: [(what, how many in a run, main input for one)]"""
        wanted = Counter()
        for r in runs:
            if r["plant"] == w and not r["finish"]:
                wanted.update(dict(r["parts"]))
        here = [x for x in together if all(free(p, w) - wanted[p] >= q * (1 + s / 100) * x[1] - 0.0005 for p, q, s in MADE[x[0]][4][1:])]
        on_its_way = Counter()
        for r in runs:
            if r["plant"] == w and not r["done"]:
                on_its_way[r["mat"]] += r["qty"]
        def weeks(x):
            return (stock[x[0], w] + on_its_way[x[0]]) / a_week[x[0]]
        usual = [x for x in together if x[0] not in co.LEFTOVER]
        first = min([x for x in here if x in usual] or usual, key=weeks)
        return next((x for x in here if x[0] in co.LEFTOVER and weeks(first) >= co.LEFTOVER[x[0]]), first)

    def start_run(day, run):
        w = run["plant"]
        if any(free(p, w) < q for p, q in run["parts"]):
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
        if run["mat"] in TO_ORDER:     # weeks of work: each step is reported when it is done, not all of them on the last day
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
        """Month end: what went into the runs that are not done is not used up. It is unfinished work we own."""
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
            lost = 0.0
            if run["mat"] in co.LOSES and len(run["reports"]) == len(run["report_on"]) - 1:      # counted at the last step
                lost = float(round(qty * rnd.uniform(*co.LOSES[run["mat"]]) / 100))
            run["good"] = qty - lost
            rueck, labor = R.take("RUECK", 1), money(minutes / 60 * co.LABOR_RATE)
            run["reports"].append(dict(DONE_DAY=d(day), MINUTES=minutes, GOOD=run["good"], SCRAP=lost, REPORT=rueck))
            enter(day, "HOURS", "CO", 200000001, rueck, [
                dict(acct="940000", amt=labor, PLANT=w, **ref),
                dict(acct="940000", amt=-labor, PLANT=w, COSTCENTER=wc_kostl[wc, w])])
            run["cost"] += labor

    def finish_run(day, run):
        m, w, qty, ref = run["mat"], run["plant"], run["good"], dict(RUN=run["aufnr"])
        out = [(m, qty), *((part, round(q * run["qty"], 3)) for part, q in co.ALSO_MAKES.get(m, {}).items())]
        move_no, vals = move_goods(day, w, "BUILT", out, +1, RUN=run["aufnr"])
        enter(day, "MOVE", "FIMM", 5000000001, move_no, [line for (x, q), val in zip(out, vals) for line in (
            dict(acct=inv(x), amt=val, PART=x, PLANT=w, QTY=q, **ref),
            dict(acct="520000", amt=-val, PART=x, PLANT=w, QTY=-q, **ref))])
        variance = money(run["cost"]) - sum(vals)
        if abs(variance) >= 0.005:
            variance = round(variance, 2)
            enter(day, "OFFPLAN", "SA", 100000001, run["aufnr"], [
                dict(acct="540000", amt=variance, PART=m, PLANT=w, **ref),
                dict(acct="520000", amt=-variance, PART=m, PLANT=w, **ref)])
        if run.get("unfinished"):       # it was on the books as unfinished work
            enter(day, "UNFINISHED", "SA", 100000001, run["aufnr"], unfinished_lines(run, -run["unfinished"]))
        run["done"] = day
        if m in PRODUCTS and co.SERIALS:
            table, column = co.SERIALS
            W.add(table, **{column: co.serial_number(int(R.take("SERIAL", 1)), day), "RUN": run["aufnr"]})

    def truck(day):
        """The weekly truck from the main plant to each other one. One document, a line out and a line in."""
        for there, parts in co.SENT_BY_TRUCK.items():
            load = []
            for m in parts:
                short = -(-needed_there(day, m, there) // 1) - stock[m, there]
                if (qty := min(float(short), free(m, MAIN))) >= 1:
                    load.append((m, float(int(qty))))
            if load:
                move_no, vals = move_goods(day, MAIN, "TRUCKED", load, -1, aboard=(aboard := {}))
                move_goods(day, there, "TRUCKED", load, +1, move_no=move_no, aboard=aboard)
                enter(day, "MOVE", "FIMM", 5000000001, move_no, [
                    dict(acct=inv(m), amt=sign * v, PART=m, PLANT=w, QTY=sign * q)
                    for w, sign in ((MAIN, -1), (there, 1)) for (m, q), v in zip(load, vals)])

    def needed_there(day, m, w):
        """What a plant should have on its shelf of a part the truck brings: for the next weeks, or its waiting runs and orders."""
        waiting = sum(q for r in runs if r["plant"] == w and not r["finish"] for p, q in r["parts"] if p == m)
        waiting += sum(q for o in open_orders if o["plant"] == w and o["vdatu"] <= cal.add(day, 15)
                       for _p, x, q in o["items"] if x == m)
        return max(expected(m, w, day, co.TRUCK_COVER), waiting)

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
            if m not in BOUGHT or m in PICKED_UP:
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
                good_for = supplier[BOUGHT[m][5]]["lead"] + KEEPS.get(m, 999)       # no more than we can use before its last good day
                qty = in_lots(m, max(expected(m, w, day, min(cover + 30, good_for)), ordered) - have)
                need[BOUGHT[m][5], w].append((m, qty))
                on_order[m, w] += qty
        for (key, w), items in need.items():
            s = supplier[key]
            po = dict(sup=s, plant=w, items=items, pr_day=day, day=cal.add(day, 1), ebeln=None, received=None,
                      due=cal.on_or_after(day + dt.timedelta(days=1 + s["lead"])))
            po["gr"] = cal.add(po["due"], rnd.choice([-2, -1, 0, 0, 0, 0, 1, 2, 4]))
            purchase_orders.append(po)

    pickups = defaultdict(list)     # the day the shop asks -> [(day it comes, supplier, what, about how many)]
    for weekday, key, part, qty in co.PICKUPS:
        for day in (y0 + i * DAY for i in range(380)):
            if day.weekday() == weekday and (comes := cal.on_or_after(day)):        # on a holiday it comes the workday after
                pickups[cal.add(comes, -2)].append((comes, key, part, qty))

    def ask_for_pickups(day):
        for comes, key, part, about in pickups[day]:
            po = dict(sup=supplier[key], plant=MAIN, items=[(part, float(round(about * rnd.uniform(1 - co.PICKUP_SWING, 1 + co.PICKUP_SWING))))],
                      pr_day=day, day=cal.add(day, 1), ebeln=None, received=None, due=comes, gr=comes)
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
            yield line, m, float(qty), money(price_in(co, m, o["channel"]) * qty)

    def credit_check(o):
        """A wholesale order passes when what the customer owes, counting orders on the way, stays within the limit."""
        c = o["cust"]
        if c["owes"] + o["gross"] > c["limit"]:
            return False
        c["owes"] = round(c["owes"] + o["gross"], 2)
        return True

    def enter_order(day, o):
        main_item = o["items"][0][0] if o["made"] else None
        for line, m, qty, _net in item_values(o):
            W.add("ORDER_LINES", SALESORDER=o["vbeln"], LINE=line, PART=m, QTY=qty, PRICE=price_in(co, m, o["channel"]),
                  FOR_LINE=main_item if m in OPTIONS else None)
        number = f"PO-{rnd.randint(10000, 99999)}"      # drawn for every order, so that the year stays the same
        o["ref"] = None if o["buyer"] in ("family", "counter", "web") else number
        o["check"] = ("PASSED" if credit_check(o) else "BLOCKED") if o["channel"] == WHOLESALE else None
        entered.append(o)
        if o["ahead"] and not o["paid_ahead"]:
            if o["channel"] == ONLINE:
                pay_ahead(day, o)       # the store takes the money before it takes the order
            else:
                at(cal.add(day, rnd.randint(0, 3)), pay_ahead, o)

    def pay_ahead(day, o):
        """A deposit, or an online payment: money in, and a debt to the customer until the invoice."""
        dz = enter(day, "RECEIVED", "DZ", 1400000001, None, [
            dict(acct="110000", amt=o["ahead"]),
            dict(acct="212000", amt=-o["ahead"], SALESORDER=o["vbeln"])])
        o["paid_ahead"] = (dz, 2)

    def deliver(day, o):
        w = o["plant"]
        entries = [(m, float(q)) for _line, m, q in o["items"]]
        sent = {}
        move_no, vals = move_goods(day, w, "SHIPPED", entries, -1, aboard=sent, SALESORDER=o["vbeln"], ORDERLINE=[line for line, _m, _q in o["items"]])
        lines = []
        for (m, qty), val in zip(entries, vals):
            lines.append(dict(acct="500000", amt=val, PART=m, PLANT=w, QTY=qty, SALESORDER=o["vbeln"]))
            lines.append(dict(acct=inv(m), amt=-val, PART=m, PLANT=w, QTY=-qty))
        enter(day, "MOVE", "FIMM", 5000000001, move_no, lines)
        parcels[day.month] += o["channel"] == ONLINE
        if co.TAKES_BACK and o["channel"] == WHOLESALE:
            find_old_ones(day, o, sent)
        at(cal.add(day, rnd.randint(0, 1)), bill, o)

    def find_old_ones(day, o, sent):
        """Some of what was sent will go bad on the customer's shelf. Each kind has its own days until they ask, so its own credit."""
        for line, m, qty in o["items"]:
            if m in co.TAKES_BACK:
                days, percent, (low, high) = co.TAKES_BACK[m]
                batch, q = sent[m][0]       # the oldest one they got
                asks, share = back.random() < percent / 100, back.uniform(low, high) / 100
                if asks:
                    at(cal.on_or_after(day + dt.timedelta(days=days)), give_credit, dict(o=o, line=line, m=m, batch=batch[1], qty=min(q, max(1, round(share * qty)))))

    def give_credit(day, c):
        """Off the customer's oldest invoice that is not paid yet and is large enough. If there is none, the next workday."""
        o, amount = c["o"], money(price_in(co, c["m"], c["o"]["channel"]) * c["qty"])
        off = next((p for p in o["cust"]["unpaid"] if p["rest"] > amount), None)
        if not off:
            at(cal.add(day, 1), give_credit, c)
            return
        number = R.take("CREDITS", 1)
        W.add("CREDITS", CREDIT=number, SALESORDER=o["vbeln"], DAY=d(day), OFF_INVOICE=off["invoice"])
        W.add("CREDIT_LINES", CREDIT=number, LINE=1, ORDERLINE=c["line"], BATCH=c["batch"], QTY=float(c["qty"]))
        entry = enter(day, "CREDIT", "SA", 100000001, number, [
            dict(acct="410000", amt=amount, PART=c["m"], PLANT=o["plant"], QTY=c["qty"], SALESORDER=o["vbeln"]),
            dict(acct="121000", amt=-amount, SALESORDER=off["order"])])
        off["rest"] = money(off["rest"] - amount)
        off["open_items"].append((entry, 2))
        o["cust"]["owes"] = round(o["cust"]["owes"] - amount, 2)

    def send_what_there_is(day, o, ready):
        """The day they want it: full packs of what is there, and the rest is dropped. A blocked order is dropped whole."""
        there, before_ = [], o["gross"]
        for line, m, q in o["items"]:
            q = min(q, int(free(m, o["plant"]) // co.STANDING_PACK) * co.STANDING_PACK) if ready else 0
            there += [(line, m, q)] if q else []
        o["items"] = there
        add_up(co, o)
        if ready:
            o["cust"]["owes"] = round(o["cust"]["owes"] - before_ + o["gross"], 2)
        if there:
            deliver(day, o)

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
            if m in PRODUCTS:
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
            owed = dict(order=o["vbeln"], invoice=vb, rest=o["gross"], open_items=open_items, trade=c)
            c["unpaid"].append(owed)
            at(cal.on_or_after(day + dt.timedelta(days=c["pay_days"] + rnd.randint(0, c["late"]))), customer_pays, owed)
            return
        # The rest is due at delivery. Families pay at once; a regular customer can take up to two weeks.
        at(cal.add(day, rnd.randint(*{"regular": (0, 10), "family": (0, 1), "counter": (0, 0)}[o["buyer"]])), customer_pays,
           dict(order=o["vbeln"], rest=money(o["gross"] - o["ahead"]), open_items=open_items))

    def clear(by, items):
        clear_updates.extend((by, number, line) for number, line in items)

    def customer_pays(day, p):
        dz = enter(day, "RECEIVED", "DZ", 1400000001, None, [
            dict(acct="110000", amt=p["rest"]), dict(acct="121000", amt=-p["rest"], SALESORDER=p["order"])])
        clear(dz, p["open_items"] + [(dz, 2)])
        if "trade" in p:
            p["trade"]["owes"] = round(p["trade"]["owes"] - p["rest"], 2)
            p["trade"]["unpaid"].remove(p)

    def month_end(day):
        lines = []
        for k, (_t, _l, _plant, over) in zip(kostl, co.COST_CENTERS):       # pay is posted by pay.py
            lines.append(dict(acct="610000", amt=money(over * co.OVERHEAD / 12 * rnd.uniform(0.9, 1.1)), COSTCENTER=k))
        if parcels[day.month]:
            lines.append(dict(acct="630000", amt=money(parcels[day.month] * co.PARCEL_COST), COSTCENTER=center[co.PARCEL_CENTER]))
        lines.append(dict(acct="680000", amt=co.ERP_FEE, COSTCENTER=center[co.BOOKS_CENTER]))
        lines.append(dict(acct="110000", amt=-money(sum(l["amt"] for l in lines))))
        enter(day, "COSTS", "SA", 100000001, None, lines)
        interest, back = co.loan_payments()[day.month - 1]
        enter(day, "LOAN", "SA", 100000001, f"{day:%Y-%m}", [
            dict(acct="650000", amt=interest, COSTCENTER=center[co.BOOKS_CENTER]), dict(acct="230000", amt=back),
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
        now[0] = day
        throw_out(day)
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
        for o in open_orders:       # a product's run is opened some days before the customer wants it: START and OPEN, or what its line says
            if not o["made"]:
                o["runs"] = []
                continue
            start = LINES[o["line"]].get("start", co.START)
            opens = start + LINES[o["line"]].get("open", co.OPEN)
            if "runs" not in o and (o["paid_ahead"] or o["check"] in ("PASSED", "RELEASED")) and cal.add(o["vdatu"], -opens) <= day:
                o["runs"] = [create_run(day, o["plant"], o["items"][0][1], 1, max(day, cal.add(o["vdatu"], -start)), o["vbeln"], o["items"][0][0])
                             for _ in range(o["made"])]
        if guess and day.month in co.PLAN_AGAIN and cal.add(day, -1).month != day.month:
            plan_ahead(day, day.month, "First forecast, moved halfway to this year's orders")
        for m, w in base_day[day]:
            create_run(day, w, m, 1, day)
        ask_for_pickups(day)
        for (main_input, w), together in made_of.items():       # as many runs as there is enough for
            left = free(main_input, w) - sum(q for r in runs if r["plant"] == w and not r["finish"] for p, q in r["parts"] if p == main_input)
            while True:
                m, lot, each = together[0] if len(together) == 1 else runs_out_first(together, w)
                if left < each * lot - 0.0005:
                    break
                create_run(day, w, m, lot, day)
                left -= each * lot
        for (m, w), (lot, low) in co.RUN_LOT.items():
            coming = sum(r["qty"] for r in runs if r["mat"] == m and r["plant"] == w and not r["done"])
            # wanted by runs not started yet, by orders going out in the next 15 workdays, and by the plants the truck goes to
            promised = sum(q for r in runs if r["plant"] == w and not r["finish"] for p, q in r["parts"] if p == m)
            promised += sum(q for o in open_orders if o["plant"] == w and o["vdatu"] <= cal.add(day, 15)
                            for _p, x, q in o["items"] if x == m)
            for there, parts in co.SENT_BY_TRUCK.items():
                if m in parts and w == MAIN:
                    promised += max(0.0, needed_there(day, m, there) - stock[m, there])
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
            if co.SENDS_WHAT_IT_HAS and o["channel"] == WHOLESALE and o["vdatu"] <= day:
                send_what_there_is(day, o, ready)
                open_orders.remove(o)
            elif ready and all(free(m, o["plant"]) >= q for _p, m, q in o["items"]):
                deliver(day, o)
                open_orders.remove(o)
        while todo[day]:
            what, arg = todo[day].pop(0)
            what(day, arg)
        if cal.add(day, 1).month != day.month:
            month_end(day)

    # ================================================================== people: who did the work, time cards, pay
    Payroll(co, people).build(W, runs, cal, year, a.seed, wc_kostl, kostl,
                  lambda day, kind, key, lines: enter(day, kind, "PY", 300000001, key, lines))

    labor = sum(totals[a] for a in ("620000", "621000", "622000", "623000"))
    if tax := co.business_tax(sold_in[co.STATE], sum(sold_in.values()), totals["500000"], labor):
        enter(workdays[-1], "OURTAX", "SA", 100000001, str(year), [
            dict(acct="660000", amt=tax, COSTCENTER=center[co.BOOKS_CENTER]), dict(acct="222000", amt=-tax)])

    # ================================================================== documents whose rows carry their final state
    for o in entered:
        W.add("ORDERS", SALESORDER=o["vbeln"], CUSTOMER=o["cust"]["kunnr"], OUTLET=o["outlet"], PLANT=o["plant"], DAY=d(o["erdat"]),
              WANTED=d(o["vdatu"]), THEIR_NO=o["ref"], SHIPPING=o["shipping"], CREDIT=o["check"], **({"STANDING": standing[o["who"]]} if "who" in o else {}))
    for (_use_by, batch), test in tests.items():
        W.add("TESTS", BATCH=batch, TAKEN=d(test["taken"]), ANSWERED=d(test["on"]) if test["answer"] else None, RESULT=test["answer"])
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
              SOURCE=("ORDER" if to_order(m, w) else "BUY") if m in BOUGHT else "MAKE" if made else "WITH" if m in co.BYPRODUCTS else "TRUCK",
              MAKE_DAYS=MADE[m][3] if made else None, COST=mat[m]["std"], COST_PER=mat[m]["per"])
    W.flush()
    conn.executemany("UPDATE ENTRY_LINES SET SETTLED_BY = ? WHERE ENTRY = ? AND LINE = ?", clear_updates)
    conn.execute("CREATE TABLE s4style_meta (key TEXT PRIMARY KEY, value TEXT)")    # the shared feed script reads it
    meta = {"generator": made_by, "generator_version": GENERATOR_VERSION, "company": co.COMPANY,
            "sf": "1", "seed": str(a.seed), "year": str(year), "sqlite_version": sqlite3.sqlite_version}
    conn.executemany("INSERT INTO s4style_meta VALUES (?,?)", sorted(meta.items()))
    conn.commit()
    counts = {t: conn.execute(f'SELECT COUNT(*) FROM "{t}"').fetchone()[0] for t in tables}
    conn.close()
    print(json.dumps({"seed": a.seed, "rows": counts, "total": sum(counts.values())}))
    return 0
