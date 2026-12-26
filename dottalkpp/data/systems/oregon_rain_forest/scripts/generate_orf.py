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
from generate_s4style import (BKLAS, FIRST, INV_ACCT, LAST, STREETS, SLOC_FG, SLOC_RAW,  # noqa: E402
                              Ranges, Writer, d, money)

GENERATOR_VERSION = "2.3"
BUKRS, KTOPL, KOKRS, WAERS = "1000", "ORF1", "A000", "USD"
VKORG, SPART, EKORG = "1000", "00", "1000"
DIRECT, ONLINE, WHOLESALE = "10", "20", "30"     # distribution channels
TERMS = {"NT00": 0, "NT30": 30, "NT45": 45}
DAY = dt.timedelta(days=1)

GL = {  # account: (group, balance sheet?, type, text)
    "110000": ("ASST", "X", "X", "Bank account"),
    "121000": ("ASST", "X", "X", "Receivables domestic (reconciliation)"),
    "140000": ("ASST", "X", "X", "Inventory raw materials"),
    "141000": ("ASST", "X", "X", "Inventory hulls and seats"),
    "142000": ("ASST", "X", "X", "Inventory boats and options"),
    "143000": ("ASST", "X", "X", "Inventory trading goods"),
    "144000": ("ASST", "X", "X", "Unfinished boats"),
    "160000": ("ASST", "X", "X", "Equipment"),
    "161000": ("ASST", "X", "X", "Equipment, worn off so far"),
    "212000": ("LIAB", "X", "X", "Customer deposits and prepayments"),
    "211000": ("LIAB", "X", "X", "Payables domestic (reconciliation)"),
    "219000": ("LIAB", "X", "X", "GR/IR clearing"),
    "220000": ("LIAB", "X", "X", "Sales tax payable"),
    "221000": ("LIAB", "X", "X", "Payroll taxes and benefits owed"),
    "213000": ("LIAB", "X", "X", "Set aside for warranty repairs"),
    "222000": ("LIAB", "X", "X", "Oregon business tax owed"),
    "230000": ("LIAB", "X", "X", "Bank loan"),
    "300000": ("EQTY", "X", "X", "What the owners put in"),
    "301000": ("EQTY", "X", "X", "Profit kept from earlier years"),
    "400000": ("PL", None, "P", "Revenue product sales"),
    "401000": ("PL", None, "P", "Shipping charged to customers"),
    "500000": ("PL", None, "P", "Cost of goods sold"),
    "510000": ("PL", None, "P", "Consumption of parts (production)"),
    "520000": ("PL", None, "P", "Production output (inventory change)"),
    "530000": ("PL", None, "P", "Purchase price variance"),
    "540000": ("PL", None, "P", "Production variance (settled runs)"),
    "545000": ("PL", None, "P", "Change in unfinished boats"),
    "610000": ("PL", None, "P", "Rent, power, insurance"),
    "620000": ("PL", None, "P", "Pay for hours worked"),
    "621000": ("PL", None, "P", "Payroll taxes and required insurance"),
    "622000": ("PL", None, "P", "Health insurance"),
    "623000": ("PL", None, "P", "Paid days off"),
    "630000": ("PL", None, "P", "Parcel carrier"),
    "640000": ("PL", None, "P", "Wear on equipment"),
    "650000": ("PL", None, "P", "Interest on the loan"),
    "660000": ("PL", None, "P", "Oregon Corporate Activity Tax"),
    "670000": ("PL", None, "P", "Warranty repairs"),
    "680000": ("PL", None, "P", "ERP service (PSAP)"),
    "940000": ("SECC", None, "S", "Labor charged to production runs"),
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
    W.add("T001", BUKRS=BUKRS, BUTXT=co.COMPANY, ORT01=co.HQ, LAND1="US", WAERS=WAERS, KTOPL=KTOPL)
    for w, name, city, st in co.PLANTS:
        W.add("T001W", WERKS=w, NAME1=name, BWKEY=w, BUKRS=BUKRS, ORT01=city, REGIO=st, LAND1="US")
        W.add("T001L", WERKS=w, LGORT=SLOC_RAW, LGOBE="Parts and hulls")
        W.add("T001L", WERKS=w, LGORT=SLOC_FG, LGOBE="Boats, trailers")
    W.add("TVKO", VKORG=VKORG, VTEXT="Boat sales", BUKRS=BUKRS, WAERS=WAERS)
    for code, text in co.CHANNELS.items():
        W.add("TVTWT", SPRAS="E", VTWEG=code, VTEXT=text)
    for code, text in co.OFFICES.items():
        W.add("TVKBT", SPRAS="E", VKBUR=code, BEZEI=text)
    for acct, (grp, bs, typ, text) in GL.items():
        W.add("SKA1", KTOPL=KTOPL, SAKNR=acct.zfill(10), KTOKS=grp, XBILK=bs, GLACCOUNT_TYPE=typ)
        W.add("SKAT", SPRAS="E", KTOPL=KTOPL, SAKNR=acct.zfill(10), TXT50=text)
        W.add("SKB1", BUKRS=BUKRS, SAKNR=acct.zfill(10), WAERS=WAERS,
              MITKZ={"121000": "D", "211000": "K"}.get(acct),
              XOPVW="X" if acct in ("110000", "121000", "211000", "219000") else None, XKRES="X")
    kostl = [f"{1000 + i * 10:010d}" for i in range(len(co.COST_CENTERS))]
    shop = {kostl[i] for *_x, i in co.WORK_CENTERS}      # cost centers with an Erg
    for k, (text, lead, _plant, _over) in zip(kostl, co.COST_CENTERS):
        W.add("CSKS", KOKRS=KOKRS, KOSTL=k, DATBI="9999-12-31", BUKRS=BUKRS, KOSAR="F" if k in shop else "H", KTEXT=text, VERAK=lead)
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
        W.add("BUT000", PARTNER=k, BU_TYPE="2", NAME_ORG1=name, BU_SORT1=key, BPROLE="FLVN01", CRDAT=d(before))
        W.add("LFA1", LIFNR=k, NAME1=name, STRAS=f"{rnd.randint(10, 9999)} {rnd.choice(STREETS)}", ORT01=city,
              PSTLZ=zipc, REGIO=st, LAND1="US", KTOKK="SUPL", ERDAT=d(before))
        W.add("LFB1", LIFNR=k, BUKRS=BUKRS, AKONT="0000211000", ZTERM=zterm)
        W.add("LFM1", LIFNR=k, EKORG=EKORG, WAERS=WAERS, ZTERM=zterm, WEBRE="X")

    # ------------------------------------------------------------ materials, bills of material, work steps
    mat = {}    # material -> type, unit, standard price in cents, price unit, planned hours for one
    for m, (typ, grp, unit, wt, text, sup, std, per, lot) in BOUGHT.items():
        mat[m] = dict(typ=typ, grp=grp, unit=unit, wt=wt, text=text, std=std, per=per)
    for m, (typ, grp, wt, text, _days, parts, steps) in MADE.items():    # parts are listed before what uses them
        cost = sum(money(q * (1 + s / 100) * mat[p]["std"] / mat[p]["per"]) for p, q, s in parts)
        hours = sum(h for _w, _t, h in steps)
        mat[m] = dict(typ=typ, grp=grp, unit="EA", wt=wt, text=text, std=money(cost + hours * co.LABOR_RATE), per=1)

    def sloc_of(m):
        return SLOC_FG if mat[m]["typ"] in ("FERT", "HAWA") else SLOC_RAW

    def value(m, qty):
        return money(qty * mat[m]["std"] / mat[m]["per"])

    # ---- where each material is kept, and how much of it one boat uses there
    # use[(material, plant)][line] = [pieces that follow the season, pieces that follow the steady welding of hulls]
    use = defaultdict(lambda: defaultdict(lambda: [0.0, 0.0]))

    def add_use(m, w, line, qty, steady=False):
        use[m, w][line][steady] += qty
        if m in MADE:
            made_in = w if w in MADE_AT[m] else MEDFORD
            if made_in != w:
                use[m, made_in][line][steady] += qty
            for part, q, scrap in MADE[m][5]:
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
        W.add("MARA", MATNR=m, MTART=v["typ"], MATKL=v["grp"], MEINS=v["unit"], BRGEW=v["wt"], NTGEW=v["wt"],
              GEWEI="LB", ERSDA=d(before))
        W.add("MAKT", MATNR=m, SPRAS="E", MAKTX=v["text"])
    for m, w in kept:
        v, made = mat[m], m in MADE and w in MADE_AT[m]
        sup = None if m in MADE else supplier[BOUGHT[m][5]]
        W.add("MARC", MATNR=m, WERKS=w, BESKZ="E" if made else "F", DISMM="PD", EISBE=0.0,
              PLIFZ=sup["lead"] if sup else 0, DZEIT=MADE[m][4] if made else 0, EKGRP="001" if sup else None)
        W.add("MBEW", MATNR=m, BWKEY=w, BKLAS=BKLAS[v["typ"]], VPRSV="S", STPRS=v["std"], PEINH=v["per"], VERPR=v["std"])
        if made:
            bom_of[m, w] = b = f"B{len(bom_of) + 1:03d}"
            W.add("BOMS", BOM=b, PART=m, PLANT=w, VERSION=1, FROM_DAY=d(before))
            for i, (code, text, hours) in enumerate(MADE[m][6]):
                W.add("BOM_STEPS", BOM=b, STEP=i + 1, ERG=co.erg_name(code, w), WORK=text, MINUTES=hours * 60,
                      MAKES=co.step_makes(m, i))
            for i, (part, q, scrap) in enumerate(MADE[m][5], 1):
                W.add("BOM_LINES", BOM=b, LINE=i, PART=part, QTY=float(q), OFFCUT=float(scrap), STEP=co.takes_at(m, part) + 1)
    po_price = {}
    for i, m in enumerate(BOUGHT, 1):
        s = supplier[BOUGHT[m][5]]
        po_price[m] = money(mat[m]["std"] * s["factor"])
        W.add("EINA", INFNR=f"{5300000000 + i}", MATNR=m, LIFNR=s["lifnr"])
        for w in (MEDFORD, PORTLAND):
            if (m, w) in use:
                W.add("EINE", INFNR=f"{5300000000 + i}", EKORG=EKORG, WERKS=w, NETPR=po_price[m],
                      PEINH=mat[m]["per"], APLFZ=s["lead"])

    def condition(kschl, table, vakey, rate, unit):
        kn = R.take("KNUMH", 1)
        W.add("KONH", KNUMH=kn, KSCHL=kschl, KOTABNR=table, VAKEY=vakey, DATAB=d(before), DATBI="9999-12-31")
        W.add("KONP", KNUMH=kn, KOPOS="01", KSCHL=kschl, KBETR=rate, KONWA=unit, KPEIN=1)
    for m, price in co.PRICES.items():
        condition("PR00", "304", f"{VKORG}{DIRECT}{m}", price, WAERS)
        if m in co.GEAR:
            condition("PR00", "304", f"{VKORG}{ONLINE}{m}", price, WAERS)
        if mat[m]["grp"] in co.TRADE_DISCOUNT:
            condition("PR00", "304", f"{VKORG}{WHOLESALE}{m}", trade_price(m, WHOLESALE), WAERS)
    condition("HD00", "303", f"{VKORG}{ONLINE}", co.SHIPPING, WAERS)
    for st, pct in co.TAX_PERCENT.items():
        condition("MWST", "078", f"US{st}", pct, "%")

    # ================================================================== the order book
    # A season table gives the boats wanted in each month of this year; the first two months of next year fill
    # the book at year end. Boat orders arrive 5 to 9 weeks ahead. Those already on the books at go-live are
    # loaded on January 1.
    wanted = {key: by_season(line["a_year"], line["season"]) for key, line in LINES.items()}
    book = []
    for key, line in LINES.items():
        months = [(m, n) for m, n in enumerate(wanted[key])] + [(12, wanted[key][0]), (13, wanted[key][1])]
        for mth, boats in months:
            days = [x for x in cal.days if (x.year - year) * 12 + x.month - 1 == mth and x >= y0 + dt.timedelta(days=13)]
            while boats:
                vdatu = rnd.choice(days)
                erdat = max(y0, cal.on_or_after(vdatu - dt.timedelta(days=rnd.randint(35, 63))))
                build = rnd.choices(list(line["builds"]), weights=list(line["builds"].values()))[0]
                o = dict(erdat=erdat, vdatu=vdatu, line=key, plant=line["plant"])
                # a dealer order brings 2 or 3 boats, so fewer orders than boats are a dealer's
                if rnd.random() < line["dealers"] / (2.2 - 1.2 * line["dealers"]):
                    qty = min(boats, rnd.choice([1, 2, 2, 3, 3]))
                    o.update(buyer="marina", channel=WHOLESALE, office=co.TRADE_DESK, goods=[(build, qty)])
                else:
                    guide = rnd.random() < line["guides"]
                    qty = min(boats, rnd.choice([1, 1, 2])) if guide else 1
                    with_boat = [(m, sum(rnd.random() < share for _ in range(qty))) for m, share in line["goods"].items()]
                    options = [(m, qty) for m, share in line["options"].items() if rnd.random() < share]
                    gear = [(m, n * qty) for m, (chance, n, _c) in co.GEAR.items() if rnd.random() < chance]
                    offices = co.OFFICE_MIX[0 if erdat > y0 and erdat.month <= 5 else 1]
                    office = rnd.choices(list(offices), weights=list(offices.values()))[0]
                    o.update(buyer="guide" if guide else "family", channel=DIRECT,
                             office=co.COUNTER_OFFICE[line["plant"]] if office == "plant" else office,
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
                                 channel=DIRECT, office=co.COUNTER_OFFICE[w], goods=[(m, co.GEAR[m][2]) for m in picks]))
    for kind, (_group, orders, season, goods) in co.TRADE_KINDS.items():       # goods by the case
        for mth, n in enumerate(by_season(orders, season)):
            days = [x for x in workdays if x.month - 1 == mth]
            for _ in range(n):
                day = rnd.choice(days)
                picks = [(m, rnd.choice(sizes)) for m, (chance, sizes) in goods.items() if rnd.random() < chance]
                picks = picks or [(m, sizes[0]) for m, (_chance, sizes) in list(goods.items())[:1]]
                book.append(dict(erdat=day, vdatu=cal.add(day, rnd.randint(3, 10)), buyer=kind, channel=WHOLESALE,
                                 office=co.TRADE_DESK, plant=MEDFORD, goods=picks))
    for mth, orders in enumerate(by_season(co.ONLINE_ORDERS, co.ONLINE_SEASON)):    # any day, weekends too
        days = [y0 + i * DAY for i in range(1, (workdays[-1] - y0).days + 1) if (y0 + i * DAY).month - 1 == mth]
        for _ in range(orders):
            day = rnd.choice(days)
            picks = rnd.sample(list(co.GEAR), k=rnd.choice([1, 1, 2, 3]))
            book.append(dict(erdat=day, vdatu=cal.add(day, 1 if day in cal.index else 0), buyer="web", channel=ONLINE,
                             plant=MEDFORD, office=co.WEB, goods=[(m, rnd.choice([1, 1, 2])) for m in picks]))
    book = [o for o in book if o["erdat"] <= y1]
    book.sort(key=lambda o: (o["erdat"], o["vdatu"]))

    names = [f"{f} {l}" for f in FIRST + co.MORE_FIRST for l in LAST + co.MORE_LAST]
    rnd.shuffle(names)
    guides, trade = {}, defaultdict(list)
    n_cust = 0

    def sales_area(k, channel, group, zterm):
        W.add("KNVV", KUNNR=k, VKORG=VKORG, VTWEG=channel, SPART=SPART, KDGRP=group, WAERS=WAERS, ZTERM=zterm, KONDA="00")

    def credit(cust, zterm, limit, late):
        """Wholesale terms: days to pay, the credit limit, and how many days late this customer can be."""
        W.add("UKMBP_CMS_SGM", PARTNER=cust["kunnr"], CREDIT_SGMNT=co.CREDIT_SEGMENT, CREDIT_LIMIT=float(limit))
        cust.update(zterm=zterm, limit=limit, late=late, owes=0.0)
        return cust

    def customer(name, person, city, st, zipc, day, group, channel=DIRECT, zterm="NT00"):
        nonlocal n_cust
        k = f"{10000001 + n_cust:010d}"
        n_cust += 1
        first, last = name.split(" ", 1) if person else (None, None)
        W.add("BUT000", PARTNER=k, BU_TYPE="1" if person else "2", NAME_ORG1=None if person else name,
              NAME_FIRST=first, NAME_LAST=last, BU_SORT1=(last or name.split()[0]).upper()[:20], BPROLE="FLCU01",
              CRDAT=d(day))
        W.add("KNA1", KUNNR=k, NAME1=name, STRAS=f"{rnd.randint(10, 9999)} {rnd.choice(STREETS)}", ORT01=city,
              PSTLZ=zipc, REGIO=st, LAND1="US", KTOKD="CUST", ERDAT=d(day))
        W.add("KNB1", KUNNR=k, BUKRS=BUKRS, AKONT="0000121000", ZTERM=zterm)
        sales_area(k, channel, group, zterm)
        return dict(kunnr=k, state=st, tax=co.TAX_PERCENT[st])

    for name, city, st, zipc in co.GUIDES:
        guides[name] = customer(name, False, city, st, zipc, before, "01")
        sales_area(guides[name]["kunnr"], WHOLESALE, "01", co.GUIDE_TRADE[0])
        trade["guide"].append(credit(guides[name], *co.GUIDE_TRADE))
    for name, (kind, city, st, zipc, zterm, limit, late) in co.TRADE_BUYERS.items():
        trade[kind].append(credit(customer(name, False, city, st, zipc, before, co.TRADE_KINDS[kind][0], WHOLESALE, zterm),
                                  zterm, limit, late))
    counters = {w: customer(c[0], False, *c[1:], before, "04") for w, c in co.COUNTERS.items()}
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
            o["cust"] = customer(names.pop(), True, city, st, zipc, o["erdat"], "03" if web else "02", o["channel"])
            if web:
                shoppers.append(o["cust"])
        o["vbeln"] = f"{1 + i:010d}"
        goods = [(m, q) for m, q in o["goods"] if q]
        o["items"] = [(f"{n * 10:06d}", m, q) for n, (m, q) in enumerate(goods, 1)]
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

    def fi_doc(blart, day, rng_key, start, awtyp, awkey, lines, belnr=None):
        tot = round(sum(l["amt"] for l in lines), 2)
        if tot:
            raise AssertionError(f"unbalanced {blart} {awkey}: {tot}")
        belnr, gj = belnr or R.take(rng_key, start), str(day.year)
        W.add("BKPF", BUKRS=BUKRS, BELNR=belnr, GJAHR=gj, BLART=blart, BLDAT=d(day), BUDAT=d(day),
              MONAT=f"{day.month:02d}", WAERS=WAERS, AWTYP=awtyp, AWKEY=(awkey + gj)[:20], USNAM="ORFGEN")
        for i, l in enumerate(lines, 1):
            amt, acct = l.pop("amt"), l.pop("acct")
            totals[acct] += amt
            W.add("ACDOCA", RLDNR="0L", RBUKRS=BUKRS, GJAHR=gj, BELNR=belnr, DOCLN=f"{i:06d}",
                  RACCT=acct.zfill(10), DRCRK="S" if amt >= 0 else "H", HSL=amt, RHCUR=WAERS, BUDAT=d(day),
                  POPER=f"{day.month:03d}", BLART=blart, **l)
        return belnr

    def matdoc(day, w, bwart, entries, sign, number=("MATDOC", 4900000001), mblnr=None, first=1, **ref):
        """entries: [(material, quantity)] at plant w. Moves stock and returns the document and each line's value."""
        mblnr, vals = mblnr or R.take(*number), []
        for i, (m, qty) in enumerate(entries, 1):
            stock[m, w] = round(stock[m, w] + sign * qty, 3)
            if stock[m, w] < 0:
                raise AssertionError(f"{day}: {m} went below zero in {w}")
            vals.append(value(m, qty))
            row = dict(MBLNR=mblnr, MJAHR=str(day.year), ZEILE=f"{first + i - 1:04d}", BWART=bwart, MATNR=m, WERKS=w,
                       LGORT=sloc_of(m), SHKZG="S" if sign > 0 else "H", MENGE=qty, MEINS=mat[m]["unit"],
                       DMBTR=vals[-1], BUDAT=d(day))
            row.update({k: v[i - 1] if isinstance(v, list) else v for k, v in ref.items()})
            W.add("MATDOC", **row)
        return mblnr, vals

    def inv(m):
        return INV_ACCT[mat[m]["typ"]]

    # ------------------------------------------------------------ demand the planner expects
    hull_day = defaultdict(list)        # a steady pace for each hull
    for line in LINES.values():
        for i in range(line["a_year"]):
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

    def in_lots(m, qty):
        lot = BOUGHT[m][8]
        return float(max(1, -(-qty // lot)) * lot)

    # ------------------------------------------------------------ opening balances
    lines = []
    mblnr, first = None, 1
    for w in (MEDFORD, PORTLAND):
        opening = [(m, float(co.OPENING_STOCK.get((m, w), 0)) or
                    in_lots(m, expected(m, w, y0, supplier[BOUGHT[m][5]]["lead"] + 28)))
                   for m, x in kept if x == w and (m in BOUGHT or (m, w) in co.OPENING_STOCK)]
        mblnr, vals = matdoc(y0, w, "561", opening, +1, number=("MATDOC0", 4800000001), mblnr=mblnr, first=first)
        first += len(opening)
        lines += [dict(acct=inv(m), amt=v, MATNR=m, WERKS=w, MSL=q) for (m, q), v in zip(opening, vals)]
    fi_doc("WA", y0, "FIMM0", 4990000001, "MKPF", mblnr,
           lines + [dict(acct="301000", amt=-money(sum(l["amt"] for l in lines)))])
    center = {text: k for k, (text, *_x) in zip(kostl, co.COST_CENTERS)}
    for i, (name, where, value_then) in enumerate(co.EQUIPMENT, 1):
        W.add("EQUIPMENT", ITEM=f"EQ{i:04d}", NAME=name, COSTCENTER=center[where], FROM_DAY=d(y0), WORTH=float(value_then),
              YEARS=co.EQUIPMENT_YEARS)
    worth = money(sum(x[2] for x in co.EQUIPMENT))
    # Orders already on the books come with the deposits their customers have paid.
    moved_in = [o for o in book if o["erdat"] == y0 and o["ahead"]]
    owed = money(sum(o["ahead"] for o in moved_in))
    doc = fi_doc("SA", y0, "SA0", 100000000, "BKPF", "", [
        dict(acct="110000", amt=co.OPENING_CASH), dict(acct="300000", amt=-co.OWNERS_PUT_IN),
        dict(acct="301000", amt=-money(co.OPENING_CASH + worth - co.LOAN - owed - co.OWNERS_PUT_IN)),
        *(dict(acct="212000", amt=-o["ahead"], KUNNR=o["cust"]["kunnr"], KDAUF=o["vbeln"]) for o in moved_in),
        dict(acct="160000", amt=worth), dict(acct="230000", amt=-co.LOAN)])
    for i, o in enumerate(moved_in, 4):
        o["paid_ahead"] = (doc, f"{i:06d}", str(year))

    # ------------------------------------------------------------ production
    runs = []

    def create_run(day, w, m, qty, start, so=None, posnr=None):
        """A production order. so/posnr: the sales order item a boat is built for."""
        run = dict(aufnr=R.take("AUFNR", 1000001, 12), plant=w, mat=m, qty=float(qty), start=start, created=day,
                   finish=None, done=None, so=so, posnr=posnr, reports=[],
                   parts=[(p, round(q * (1 + s / 100) * qty, 3)) for p, q, s in MADE[m][5]])
        runs.append(run)
        return run

    def start_run(day, run):
        w = run["plant"]
        if any(stock[p, w] < q for p, q in run["parts"]):
            return False        # a part is missing: try again tomorrow
        run["began"], run["finish"] = day, cal.add(day, MADE[run["mat"]][4])
        mblnr, vals = matdoc(day, w, "261", run["parts"], -1, AUFNR=run["aufnr"])
        lines = []
        for (p, q), v in zip(run["parts"], vals):
            lines.append(dict(acct="510000", amt=v, MATNR=p, WERKS=w, MSL=q, AUFNR=run["aufnr"]))
            lines.append(dict(acct=inv(p), amt=-v, MATNR=p, WERKS=w, MSL=-q))
        fi_doc("WA", day, "FIMM", 5000000001, "MKPF", mblnr, lines)
        run["cost"] = sum(vals)
        return True

    def unfinished_lines(run, amount):
        ref = dict(MATNR=run["mat"], WERKS=run["plant"], AUFNR=run["aufnr"])
        return [dict(acct="144000", amt=amount, **ref), dict(acct="545000", amt=-amount, **ref)]

    def count_unfinished(day):
        """Month end: what went into the runs that are not done is not used up. It is an unfinished boat we own."""
        lines = []
        for run in runs:
            if run["finish"] and not run["done"] and not run.get("unfinished"):
                run["unfinished"] = money(run["cost"])
                lines += unfinished_lines(run, run["unfinished"])
        if lines:
            fi_doc("SA", day, "SA", 100000001, "WIP", f"{day:%Y-%m}", lines)

    def finish_run(day, run):
        m, w, qty, ref = run["mat"], run["plant"], run["qty"], dict(AUFNR=run["aufnr"])
        for i, (wc, _text, hours) in enumerate(MADE[m][6], 1):
            minutes = round(hours * 60 * qty * rnd.uniform(0.92, 1.10), 1)
            rueck, labor = R.take("RUECK", 1), money(minutes / 60 * co.LABOR_RATE)
            run["reports"].append(dict(DONE_DAY=d(day), MINUTES=minutes, GOOD=qty, SCRAP=0.0, REPORT=rueck))
            fi_doc("CO", day, "CO", 200000001, "AFRU", rueck, [
                dict(acct="940000", amt=labor, WERKS=w, **ref),
                dict(acct="940000", amt=-labor, WERKS=w, RCNTR=wc_kostl[wc, w])])
            run["cost"] += labor
        mblnr, (val,) = matdoc(day, w, "101", [(m, qty)], +1, **ref)
        fi_doc("WE", day, "FIMM", 5000000001, "MKPF", mblnr, [
            dict(acct=inv(m), amt=val, MATNR=m, WERKS=w, MSL=qty, **ref),
            dict(acct="520000", amt=-val, MATNR=m, WERKS=w, MSL=-qty, **ref)])
        variance = money(run["cost"]) - val
        if abs(variance) >= 0.005:
            variance = round(variance, 2)
            fi_doc("SA", day, "SA", 100000001, "AUAK", run["aufnr"], [
                dict(acct="540000", amt=variance, MATNR=m, WERKS=w, **ref),
                dict(acct="520000", amt=-variance, MATNR=m, WERKS=w, **ref)])
        if run.get("unfinished"):       # it was on the books as an unfinished boat
            fi_doc("SA", day, "SA", 100000001, "WIP", run["aufnr"], unfinished_lines(run, -run["unfinished"]))
        run["done"] = day
        if m in BOATS:     # twelve characters: builder, serial, month and year built, model year
            run["hull_no"] = f"{co.BUILDER_CODE}{R.take('HULLNO', 1, 5)}{'ABCDEFGHIJKL'[day.month - 1]}{day.year % 10}{day.year % 100:02d}"
            obknr = R.take("OBKNR", 1)
            W.add("SER05", OBKNR=obknr, PPAUFNR=run["aufnr"], PPPOSNR="0001", PPWERK=w)
            W.add("OBJK", OBKNR=obknr, OBZAE=1, MATNR=m, SERNR=run["hull_no"], TASER="SER05")

    def truck(day):
        """The weekly truck: benches and storage seats from Medford to Portland. One document, a line out and a line in."""
        load = []
        for m in co.SENT_TO_PORTLAND:
            short = -(-portland_needs(day, m) // 1) - stock[m, PORTLAND]
            if (qty := min(float(short), stock[m, MEDFORD])) >= 1:
                load.append((m, float(int(qty))))
        if load:
            mblnr, vals = matdoc(day, MEDFORD, "301", load, -1)
            matdoc(day, PORTLAND, "301", load, +1, mblnr=mblnr, first=len(load) + 1)
            fi_doc("WA", day, "FIMM", 5000000001, "MKPF", mblnr, [
                dict(acct=inv(m), amt=sign * v, MATNR=m, WERKS=w, MSL=sign * q)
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
            if have < max(expected(m, w, day, cover), ordered):
                qty = in_lots(m, max(expected(m, w, day, cover + 30), ordered) - have)
                need[BOUGHT[m][5], w].append((m, qty))
                on_order[m, w] += qty
        for (key, w), items in need.items():
            s, banfn = supplier[key], R.take("BANFN", 10000001)
            po = dict(sup=s, plant=w, items=items, banfn=banfn, pr_day=day, day=cal.add(day, 1), ebeln=None, received=None,
                      due=cal.on_or_after(day + dt.timedelta(days=1 + s["lead"])))
            po["gr"] = cal.add(po["due"], rnd.choice([-2, -1, 0, 0, 0, 0, 1, 2, 4]))
            purchase_orders.append(po)

    def receive(day, po):
        w = po["plant"]
        ebelps = [f"{i * 10:05d}" for i in range(1, len(po["items"]) + 1)]
        mblnr, vals = matdoc(day, w, "101", po["items"], +1, EBELN=po["ebeln"], EBELP=ebelps, LIFNR=po["sup"]["lifnr"])
        lines = []
        for i, ((m, qty), ebelp, val) in enumerate(zip(po["items"], ebelps, vals), 1):
            on_order[m, w] -= qty
            ref = dict(MATNR=m, WERKS=w, EBELN=po["ebeln"], EBELP=ebelp)
            net = money(qty * po_price[m] / mat[m]["per"])
            lines.append(dict(acct=inv(m), amt=val, MSL=qty, **ref))
            lines.append(dict(acct="219000", amt=-net, LIFNR=po["sup"]["lifnr"], **ref))
            if abs(net - val) >= 0.005:
                lines.append(dict(acct="530000", amt=round(net - val, 2), **ref))
            W.add("EKBE", EBELN=po["ebeln"], EBELP=ebelp, VGABE="1", GJAHR=str(day.year), BELNR=mblnr,
                  BUZEI=f"{i:06d}", BEWTP="E", BWART="101", BUDAT=d(day), MENGE=qty, DMBTR=net, SHKZG="S")
        fi_doc("WE", day, "FIMM", 5000000001, "MKPF", mblnr, lines)
        po["received"] = day
        at(cal.add(day, rnd.randint(1, 5)), supplier_invoice, po)

    def supplier_invoice(day, po):
        belnr_mm, gj, lifnr = R.take("RBKP", 5105600001), str(day.year), po["sup"]["lifnr"]
        nets = [money(q * po_price[m] / mat[m]["per"]) for m, q in po["items"]]
        gross = money(sum(nets))        # parts bought to build with carry no sales tax
        W.add("RBKP", BELNR=belnr_mm, GJAHR=gj, BUKRS=BUKRS, BLDAT=d(day), BUDAT=d(day), LIFNR=lifnr, RMWWR=gross,
              WMWST1=0.0, WAERS=WAERS)
        lines = [dict(acct="211000", amt=-gross, LIFNR=lifnr)]
        for i, ((m, qty), net) in enumerate(zip(po["items"], nets), 1):
            ref = dict(EBELN=po["ebeln"], EBELP=f"{i * 10:05d}")
            W.add("RSEG", BELNR=belnr_mm, GJAHR=gj, BUZEI=f"{i:06d}", MATNR=m, MENGE=qty, WRBTR=net, **ref)
            W.add("EKBE", VGABE="2", GJAHR=gj, BELNR=belnr_mm, BUZEI=f"{i:06d}", BEWTP="Q", BUDAT=d(day), MENGE=qty,
                  DMBTR=net, SHKZG="S", **ref)
            lines.append(dict(acct="219000", amt=net, MATNR=m, LIFNR=lifnr, **ref))
        belnr = fi_doc("RE", day, "RE", 5100000001, "RMRP", belnr_mm, lines)
        at(cal.on_or_after(day + dt.timedelta(days=TERMS[po["sup"]["zterm"]])), pay_supplier,
           dict(lifnr=lifnr, gross=gross, belnr=belnr, gj=gj))

    def pay_supplier(day, p):
        kz = fi_doc("KZ", day, "KZ", 1500000001, "BKPF", "", [
            dict(acct="211000", amt=p["gross"], LIFNR=p["lifnr"]), dict(acct="110000", amt=-p["gross"])])
        clear_updates.extend([(kz, d(day), p["gj"], p["belnr"], "000001"), (kz, d(day), str(day.year), kz, "000001")])

    # ------------------------------------------------------------ sales
    def item_values(o):
        """Each item with its net value. The first item of an online order carries the shipping charge."""
        for i, (posnr, m, qty) in enumerate(o["items"]):
            yield posnr, m, float(qty), money(trade_price(m, o["channel"]) * qty + (0.0 if i else o["shipping"]))

    def credit_check(o):
        """A wholesale order passes when what the customer owes, counting orders on the way, stays within the limit."""
        c = o["cust"]
        if c["owes"] + o["gross"] > c["limit"]:
            return False
        c["owes"] = round(c["owes"] + o["gross"], 2)
        return True

    def enter_order(day, o):
        boat_item = o["items"][0][0] if o["boats"] else None
        for posnr, m, qty, net in item_values(o):
            W.add("VBAP", VBELN=o["vbeln"], POSNR=posnr, MATNR=m, WERKS=o["plant"], KWMENG=qty, VRKME="EA",
                  NETPR=trade_price(m, o["channel"]), NETWR=net, UEPOS=boat_item if m in OPTIONS else None)
            W.add("VBEP", VBELN=o["vbeln"], POSNR=posnr, ETENR="0001", EDATU=d(o["vdatu"]), WMENG=qty, BMENG=qty)
        o["ref"] = {"family": "BOAT ORDER", "counter": "COUNTER", "web": f"WEB-{o['vbeln'][-5:]}"}.get(
            o["buyer"], f"PO-{rnd.randint(10000, 99999)}")
        o["check"] = ("A" if credit_check(o) else "B") if o["channel"] == WHOLESALE else None
        entered.append(o)
        if o["ahead"] and not o["paid_ahead"]:
            if o["channel"] == ONLINE:
                pay_ahead(day, o)       # the store takes the money before it takes the order
            else:
                at(cal.add(day, rnd.randint(0, 3)), pay_ahead, o)

    entered = []        # orders as they came in; the headers are written at the end, with the last credit status

    def pay_ahead(day, o):
        """A deposit, or an online payment: money in, and a debt to the customer until the invoice."""
        dz = fi_doc("DZ", day, "DZ", 1400000001, "BKPF", "", [
            dict(acct="110000", amt=o["ahead"]),
            dict(acct="212000", amt=-o["ahead"], KUNNR=o["cust"]["kunnr"], KDAUF=o["vbeln"])])
        o["paid_ahead"] = (dz, "000002", str(day.year))

    def deliver(day, o):
        dl, kunnr, w = R.take("LIKP", 80000001), o["cust"]["kunnr"], o["plant"]
        W.add("LIKP", VBELN=dl, LFART="LF", ERDAT=d(day), VSTEL=w, KUNNR=kunnr, WADAT_IST=d(day))
        entries = [(m, float(q)) for _p, m, q in o["items"]]
        posnrs = [p for p, _m, _q in o["items"]]
        mblnr, vals = matdoc(day, w, "601", entries, -1, VBELN_IM=dl, VBELP_IM=posnrs, KUNNR=kunnr)
        lines = []
        for i, (posnr, (m, qty), val) in enumerate(zip(posnrs, entries, vals), 1):
            W.add("LIPS", VBELN=dl, POSNR=posnr, MATNR=m, WERKS=w, LGORT=sloc_of(m), LFIMG=qty,
                  VGBEL=o["vbeln"], VGPOS=posnr)
            W.add("VBFA", VBELV=o["vbeln"], POSNV=posnr, VBELN=dl, POSNN=posnr, VBTYP_V="C", VBTYP_N="J", RFMNG=qty,
                  ERDAT=d(day))
            W.add("VBFA", VBELV=dl, POSNV=posnr, VBELN=mblnr, POSNN=f"{i:06d}", VBTYP_V="J", VBTYP_N="R", RFMNG=qty,
                  ERDAT=d(day))
            lines.append(dict(acct="500000", amt=val, MATNR=m, WERKS=w, MSL=qty, KDAUF=o["vbeln"]))
            lines.append(dict(acct=inv(m), amt=-val, MATNR=m, WERKS=w, MSL=-qty))
            if m in BOATS:
                obknr = R.take("OBKNR", 1)
                W.add("SER01", OBKNR=obknr, LIEF_NR=dl, POSNR=posnr, DATUM=d(day), KUNDE=kunnr, ANZSN=len(o["runs"]))
                for n, run in enumerate(o["runs"], 1):
                    W.add("OBJK", OBKNR=obknr, OBZAE=n, MATNR=m, SERNR=run["hull_no"], TASER="SER01")
        fi_doc("WA", day, "FIMM", 5000000001, "MKPF", mblnr, lines)
        o["delivery"] = dl
        parcels[day.month] += o["channel"] == ONLINE
        at(cal.add(day, rnd.randint(0, 1)), bill, o)

    def bill(day, o):
        vb, kunnr, dl = R.take("VBRK", 90000001), o["cust"]["kunnr"], o["delivery"]
        lines = []
        for posnr, m, qty, net in item_values(o):
            W.add("VBRP", VBELN=vb, POSNR=posnr, MATNR=m, FKIMG=qty, NETWR=net, VGBEL=dl, VGPOS=posnr,
                  AUBEL=o["vbeln"], AUPOS=posnr)
            W.add("VBFA", VBELV=dl, POSNV=posnr, VBELN=vb, POSNN=posnr, VBTYP_V="J", VBTYP_N="M", RFMNG=qty,
                  ERDAT=d(day))
            lines.append(dict(acct="400000", amt=-money(trade_price(m, o["channel"]) * qty), MATNR=m, WERKS=o["plant"], MSL=-qty,
                              KDAUF=o["vbeln"], KUNNR=kunnr))
        if o["shipping"]:
            lines.append(dict(acct="401000", amt=-o["shipping"], KDAUF=o["vbeln"], KUNNR=kunnr))
        if o["tax"]:
            lines.append(dict(acct="220000", amt=-o["tax"]))
            collected[o["cust"]["state"], day.month] += o["tax"]
        sold_in[o["cust"]["state"]] += o["net"]
        gj = str(day.year)
        belnr = fi_doc("RV", day, "RV", 0, "VBRK", vb,
                       [dict(acct="121000", amt=o["gross"], KUNNR=kunnr, KDAUF=o["vbeln"])] + lines, belnr=vb)
        W.add("VBRK", VBELN=vb, FKART="F2", FKDAT=d(day), KUNRG=kunnr, NETWR=o["net"], MWSBK=o["tax"], WAERK=WAERS,
              BUKRS=BUKRS, BELNR=belnr)
        lines = []
        for _posnr, m, _qty, net in item_values(o):
            if m in BOATS:
                aside = money(net * co.WARRANTY_PERCENT / 100)
                lines += [dict(acct="670000", amt=aside, MATNR=m, WERKS=o["plant"], KDAUF=o["vbeln"]),
                          dict(acct="213000", amt=-aside, MATNR=m, WERKS=o["plant"], KDAUF=o["vbeln"])]
        if lines:
            fi_doc("SA", day, "SA", 100000001, "WARTY", vb, lines)
        open_items = [(gj, belnr, "000001")]
        if o["ahead"]:      # the deposit now pays part of the invoice, or all of it
            da = fi_doc("DA", day, "DA", 1600000001, "BKPF", "", [
                dict(acct="212000", amt=o["ahead"], KUNNR=kunnr, KDAUF=o["vbeln"]),
                dict(acct="121000", amt=-o["ahead"], KUNNR=kunnr, KDAUF=o["vbeln"])])
            doc, line, doc_year = o["paid_ahead"]
            clear(da, day, [(doc_year, doc, line), (gj, da, "000001")])
            open_items.append((gj, da, "000002"))
            if o["ahead"] == o["gross"]:
                clear(da, day, open_items)
                return
        if o["channel"] == WHOLESALE:       # 30 or 45 days, and some pay late
            c = o["cust"]
            at(cal.on_or_after(day + dt.timedelta(days=TERMS[c["zterm"]] + rnd.randint(0, c["late"]))), customer_pays,
               dict(kunnr=kunnr, rest=o["gross"], open_items=open_items, trade=c))
            return
        # The rest is due at delivery. Families pay at once; a guide in season can take up to two weeks.
        at(cal.add(day, rnd.randint(*{"guide": (0, 10), "family": (0, 1), "counter": (0, 0)}[o["buyer"]])), customer_pays,
           dict(kunnr=kunnr, rest=money(o["gross"] - o["ahead"]), open_items=open_items))

    def clear(by, day, items):
        clear_updates.extend((by, d(day), gj, belnr, line) for gj, belnr, line in items)

    def customer_pays(day, p):
        dz = fi_doc("DZ", day, "DZ", 1400000001, "BKPF", "", [
            dict(acct="110000", amt=p["rest"]), dict(acct="121000", amt=-p["rest"], KUNNR=p["kunnr"])])
        clear(dz, day, p["open_items"] + [(str(day.year), dz, "000002")])
        if "trade" in p:
            p["trade"]["owes"] = round(p["trade"]["owes"] - p["rest"], 2)

    def month_end(day):
        lines = []
        for k, (_t, _l, _plant, over) in zip(kostl, co.COST_CENTERS):       # pay is posted by orf_pay.py
            lines.append(dict(acct="610000", amt=money(over * co.OVERHEAD / 12 * rnd.uniform(0.9, 1.1)), RCNTR=k))
        if parcels[day.month]:
            lines.append(dict(acct="630000", amt=money(parcels[day.month] * co.PARCEL_COST), RCNTR=kostl[4]))
        lines.append(dict(acct="680000", amt=co.ERP_FEE, RCNTR=center["Finance"]))
        lines.append(dict(acct="110000", amt=-money(sum(l["amt"] for l in lines))))
        fi_doc("SA", day, "SA", 100000001, "BKPF", "", lines)
        interest, back = co.loan_payments()[day.month - 1]
        fi_doc("SA", day, "SA", 100000001, "LOAN", f"{day:%Y-%m}", [
            dict(acct="650000", amt=interest, RCNTR=center["Finance"]), dict(acct="230000", amt=back),
            dict(acct="110000", amt=-money(interest + back))])
        wear = [dict(acct="640000", amt=money(co.worn_off(x, co.EQUIPMENT_YEARS, day.month) - co.worn_off(x, co.EQUIPMENT_YEARS, day.month - 1)),
                     RCNTR=center[where]) for _name, where, x in co.EQUIPMENT]
        fi_doc("SA", day, "SA", 100000001, "WEAR", f"{day:%Y-%m}", wear + [dict(acct="161000", amt=-money(sum(l["amt"] for l in wear)))])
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
            fi_doc("SA", day, "SA", 100000001, "SALTX", f"{state}{year}-{months[-1]:02d}",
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
        for run in [r for r in runs if r["finish"] == day]:
            finish_run(day, run)
        for o in open_orders:       # money has come in since: does a blocked order fit now?
            if o["check"] == "B" and credit_check(o):
                o["check"] = "D"
        for o in open_orders:       # a boat run is opened two weeks before the customer wants the boat
            if not o["boats"]:
                o["runs"] = []
            elif "runs" not in o and (o["paid_ahead"] or o["check"] in ("A", "D")) and cal.add(o["vdatu"], -13) <= day:
                o["runs"] = [create_run(day, o["plant"], o["items"][0][1], 1, max(day, cal.add(o["vdatu"], -8)), o["vbeln"], o["items"][0][0])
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
            ready = o["vdatu"] <= day and o["check"] != "B" and "runs" in o and all(r["done"] for r in o["runs"])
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
                  lambda day, kind, key, lines: fi_doc("PY", day, "PY", 300000001, kind, key, lines))

    labor = sum(totals[a] for a in ("620000", "621000", "622000", "623000"))
    if tax := co.business_tax(sold_in["OR"], sum(sold_in.values()), totals["500000"], labor):
        fi_doc("SA", workdays[-1], "SA", 100000001, "CATAX", str(year), [
            dict(acct="660000", amt=tax, RCNTR=center["Finance"]), dict(acct="222000", amt=-tax)])

    # ================================================================== documents whose rows carry their final state
    for o in entered:
        W.add("VBAK", VBELN=o["vbeln"], AUART="OR", ERDAT=d(o["erdat"]), VKORG=VKORG, VTWEG=o["channel"], SPART=SPART,
              VKBUR=o["office"], KUNNR=o["cust"]["kunnr"], BSTNK=o["ref"], VDATU=d(o["vdatu"]), NETWR=o["net"],
              WAERK=WAERS, CMGST=o["check"])
    for po in purchase_orders:
        s, w = po["sup"], po["plant"]
        if po["ebeln"]:
            W.add("EKKO", EBELN=po["ebeln"], BUKRS=BUKRS, BSART="NB", LIFNR=s["lifnr"], EKORG=EKORG, EKGRP="001",
                  BEDAT=d(po["day"]), WAERS=WAERS, ZTERM=s["zterm"])
        for i, (m, qty) in enumerate(po["items"], 1):
            item = f"{i * 10:05d}"
            W.add("EBAN", BANFN=po["banfn"], BNFPO=item, MATNR=m, WERKS=w, MENGE=qty, BADAT=d(po["pr_day"]),
                  LFDAT=d(po["due"]), EBELN=po["ebeln"], EBELP=item if po["ebeln"] else None)
            if po["ebeln"]:
                W.add("EKPO", EBELN=po["ebeln"], EBELP=item, MATNR=m, WERKS=w, LGORT=sloc_of(m), MENGE=qty,
                      MEINS=mat[m]["unit"], NETPR=po_price[m], PEINH=mat[m]["per"],
                      NETWR=money(qty * po_price[m] / mat[m]["per"]), BANFN=po["banfn"], BNFPO=item)
                W.add("EKET", EBELN=po["ebeln"], EBELP=item, ETENR="0001", EINDT=d(po["due"]), MENGE=qty,
                      WEMNG=qty if po["received"] else 0.0)
    for r in runs:
        m, w = r["mat"], r["plant"]
        W.add("RUNS", RUN=r["aufnr"], BOM=bom_of[m, w], QTY=r["qty"], OPENED=d(r["created"]), START_DAY=d(r["start"]),
              DUE_DAY=d(cal.add(r["start"], MADE[m][4])), SALESORDER=r["so"], ORDERLINE=r["posnr"])
        for i, (p, q) in enumerate(r["parts"], 1):
            W.add("RUN_PARTS", RUN=r["aufnr"], LINE=i, PART=p, QTY=q, STEP=co.takes_at(m, p) + 1)
        for i in range(len(MADE[m][6])):
            W.add("RUN_STEPS", RUN=r["aufnr"], STEP=i + 1, **(r["reports"][i] if r["reports"] else {}))
    for (m, w), qty in stock.items():
        W.add("MARD", MATNR=m, WERKS=w, LGORT=sloc_of(m), LABST=qty)
    W.flush()
    conn.executemany("UPDATE ACDOCA SET AUGBL=?, AUGDT=? WHERE RLDNR='0L' AND RBUKRS='1000' AND GJAHR=? "
                     "AND BELNR=? AND DOCLN=?", clear_updates)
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
