#!/usr/bin/env python3
"""Generate the S/4-style ERP test database (SQLite carrier) at a chosen scale factor.

Deterministic: the same --sf and --seed always give byte-identical row content.
Standard library only (Python 3.10+), so any student can reproduce it.

    python -I generate_s4style.py --sf 0.01 --out <bundle>/sf0_01

Writes <out>/sqlite/s4style_erp.sqlite. A second step (s4style_feeds.py) turns the
SQLite file into IMPORTSQL feeds, schema JSON and the x64 build script.

The business year is simulated day by day: sales orders, deliveries (goods issue),
billing, customer payments; requisitions, purchase orders, goods receipts, supplier
invoices, vendor payments; production orders (component issue, finished receipt);
monthly cost-center expenses. Every movement and every invoice posts a balanced
journal entry (BKPF + ACDOCA) at standard price, so the books reconcile exactly:
  * each BKPF document sums to zero in ACDOCA;
  * MARD stock equals the signed sum of MATDOC per material/plant/location;
  * inventory G/L balances equal stock x standard price.

Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.
"""
from __future__ import annotations

import argparse
import datetime as dt
import heapq
import json
import random
import sqlite3
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from s4style_schema import T, ORDER, ddl  # noqa: E402

GENERATOR_VERSION = "1.0"
BUKRS, KTOPL, KOKRS, WAERS = "1000", "S4CA", "A000", "USD"
VKORG, VTWEG, SPART, EKORG = "1000", "10", "00", "1000"
PLANTS = [("1000", "Dallas Plant", "Dallas", "TX"), ("1100", "Seattle Plant", "Seattle", "WA")]
SLOC_RAW, SLOC_FG = "0001", "0002"
TAX = 0.08

GL = {  # account: (group, balance-sheet?, type, text)
    "110000": ("ASST", "X", "X", "Bank account"),
    "121000": ("ASST", "X", "X", "Receivables domestic (reconciliation)"),
    "140000": ("ASST", "X", "X", "Inventory raw materials"),
    "141000": ("ASST", "X", "X", "Inventory semi-finished goods"),
    "142000": ("ASST", "X", "X", "Inventory finished goods"),
    "143000": ("ASST", "X", "X", "Inventory trading goods"),
    "154000": ("ASST", "X", "X", "Input tax"),
    "211000": ("LIAB", "X", "X", "Payables domestic (reconciliation)"),
    "219000": ("LIAB", "X", "X", "GR/IR clearing"),
    "220000": ("LIAB", "X", "X", "Output tax payable"),
    "300000": ("EQTY", "X", "X", "Retained earnings / opening balance"),
    "399999": ("EQTY", "X", "X", "Initial stock entry offset"),
    "400000": ("PL", None, "P", "Revenue product sales"),
    "500000": ("PL", None, "P", "Cost of goods sold"),
    "510000": ("PL", None, "P", "Consumption raw materials (production)"),
    "520000": ("PL", None, "P", "Production output (inventory change)"),
    "530000": ("PL", None, "P", "Purchase price variance"),
    "610000": ("PL", None, "P", "Utilities"),
    "620000": ("PL", None, "P", "Salaries and wages"),
}
INV_ACCT = {"ROH": "140000", "HALB": "141000", "FERT": "142000", "HAWA": "143000"}
BKLAS = {"ROH": "3000", "HALB": "7900", "FERT": "7920", "HAWA": "3100"}
TERMS = {"NT14": 14, "NT30": 30, "NT45": 45}

CITIES = [("Austin", "TX", "787"), ("Dallas", "TX", "752"), ("Houston", "TX", "770"),
          ("Phoenix", "AZ", "850"), ("Denver", "CO", "802"), ("Seattle", "WA", "981"),
          ("Portland", "OR", "972"), ("Boise", "ID", "837"), ("Chicago", "IL", "606"),
          ("Detroit", "MI", "482"), ("Columbus", "OH", "432"), ("Atlanta", "GA", "303"),
          ("Miami", "FL", "331"), ("Charlotte", "NC", "282"), ("Nashville", "TN", "372"),
          ("Boston", "MA", "021"), ("Albany", "NY", "122"), ("Newark", "NJ", "071"),
          ("Omaha", "NE", "681"), ("Wichita", "KS", "672"), ("Tulsa", "OK", "741"),
          ("Reno", "NV", "895"), ("Sacramento", "CA", "958"), ("Fresno", "CA", "937")]
SYL = ["Alder", "Birch", "Cedar", "Delta", "Ember", "Falcon", "Granite", "Harbor", "Iron", "Juniper",
       "Keystone", "Lumen", "Maple", "North", "Orion", "Pioneer", "Quarry", "Ridge", "Summit", "Timber",
       "Union", "Valley", "Willow", "Yarrow", "Zenith", "Beacon", "Canyon", "Prairie", "Sterling", "Vista"]
SUF_C = ["Cycles", "Outfitters", "Sports", "Retail", "Supply", "Distributors", "Bike Shop", "Trading"]
SUF_V = ["Metals", "Components", "Plastics", "Fasteners", "Industries", "Materials", "Logistics", "Parts"]
STREETS = ["Main St", "Oak Ave", "Elm St", "Industrial Blvd", "Commerce Dr", "Market St", "Lake Rd", "Hill St"]
FIRST = ["Ana", "Ben", "Chen", "Dara", "Eli", "Fatima", "Gus", "Hana", "Ivan", "Jo", "Kofi", "Lena", "Mia", "Noor"]
LAST = ["Alvarez", "Brooks", "Chang", "Diaz", "Evans", "Fischer", "Garcia", "Hughes", "Ito", "Jensen", "Khan", "Lopez"]
NOUN_FERT = ["Road Bike", "Mountain Bike", "Touring Bike", "Kids Bike", "E-Bike", "Cargo Bike", "Gravel Bike"]
NOUN_HALB = ["Frame Assembly", "Wheel Assembly", "Drivetrain Kit", "Brake Assembly", "Fork Assembly"]
NOUN_ROH = ["Aluminum Tube", "Steel Tube", "Spoke Set", "Rim", "Tire", "Inner Tube", "Chain", "Cassette",
            "Brake Pad", "Cable Set", "Saddle", "Grip Set", "Pedal Set", "Bearing", "Bolt Kit", "Paint"]
NOUN_HAWA = ["Helmet", "Water Bottle", "Bike Lock", "Repair Kit", "Pump", "Light Set", "Jersey", "Gloves"]
GRADES = ["Basic", "Sport", "Pro", "Elite", "Comp", "Plus"]
COLORS = ["Red", "Black", "Blue", "Silver", "Green", "White", "Orange"]


def d(x: dt.date) -> str:
    return x.isoformat()


def money(x: float) -> float:
    return round(x + 1e-9, 2)


class Writer:
    """Buffered inserts, table by table."""

    def __init__(self, conn: sqlite3.Connection):
        self.conn, self.buf, self.count = conn, defaultdict(list), defaultdict(int)
        self.cols = {t: [c[0] for c in T[t]["cols"]] for t in T}

    def add(self, table: str, **row):
        cols = self.cols[table]
        extra = set(row) - set(cols)
        if extra:
            raise KeyError(f"{table}: unknown columns {extra}")
        self.buf[table].append(tuple(row.get(c) for c in cols))
        if len(self.buf[table]) >= 5000:
            self.flush(table)

    def flush(self, table=None):
        for t in ([table] if table else list(self.buf)):
            rows = self.buf[t]
            if rows:
                cols = self.cols[t]
                self.conn.executemany(
                    f'INSERT INTO "{t}" ({",".join(cols)}) VALUES ({",".join("?" * len(cols))})', rows)
                self.count[t] += len(rows)
                rows.clear()


class Ranges:
    """SAP-like number ranges."""

    def __init__(self):
        self.next = {}

    def take(self, key: str, start: int, width: int = 10) -> str:
        n = self.next.get(key, start)
        self.next[key] = n + 1
        return str(n).zfill(width)


def scale(sf: float, base: int, floor: int) -> int:
    return max(floor, int(round(base * sf)))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sf", type=float, default=0.01)
    ap.add_argument("--seed", type=int, default=3250)
    ap.add_argument("--year", type=int, default=2025)
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    rnd = random.Random(a.seed)
    year = a.year
    y0, y1 = dt.date(year, 1, 1), dt.date(year, 12, 31)
    days = (y1 - y0).days + 1

    out_sqlite = a.out / "sqlite"
    out_sqlite.mkdir(parents=True, exist_ok=True)
    dbp = out_sqlite / "s4style_erp.sqlite"
    if dbp.exists():
        dbp.unlink()
    conn = sqlite3.connect(dbp)
    conn.execute("PRAGMA journal_mode=OFF")
    conn.execute("PRAGMA synchronous=OFF")
    for t in ORDER:
        conn.execute(ddl(t))
    W = Writer(conn)
    R = Ranges()

    n_cust = scale(a.sf, 2000, 20)
    n_vend = scale(a.sf, 500, 10)
    n_fert, n_halb = scale(a.sf, 1000, 10), scale(a.sf, 500, 5)
    n_roh, n_hawa = scale(a.sf, 3000, 30), scale(a.sf, 500, 5)
    n_so = scale(a.sf, 50000, 500)
    n_cc = 12

    # ------------------------------------------------------------ org units
    W.add("T001", BUKRS=BUKRS, BUTXT="S4 Style Cycles Inc.", ORT01="Dallas", LAND1="US", WAERS=WAERS, KTOPL=KTOPL)
    for w, name, city, st in PLANTS:
        W.add("T001W", WERKS=w, NAME1=name, BWKEY=w, BUKRS=BUKRS, ORT01=city, REGIO=st, LAND1="US")
        W.add("T001L", WERKS=w, LGORT=SLOC_RAW, LGOBE="Raw and semi")
        W.add("T001L", WERKS=w, LGORT=SLOC_FG, LGOBE="Finished goods")
    W.add("TVKO", VKORG=VKORG, VTEXT="US Sales", BUKRS=BUKRS, WAERS=WAERS)

    # ------------------------------------------------------------ G/L, cost centers, work centers
    for acct, (grp, bs, typ, text) in GL.items():
        W.add("SKA1", KTOPL=KTOPL, SAKNR=acct.zfill(10), KTOKS=grp, XBILK=bs, GLACCOUNT_TYPE=typ)
        W.add("SKAT", SPRAS="E", KTOPL=KTOPL, SAKNR=acct.zfill(10), TXT50=text)
        W.add("SKB1", BUKRS=BUKRS, SAKNR=acct.zfill(10), WAERS=WAERS,
              MITKZ={"121000": "D", "211000": "K"}.get(acct),
              XOPVW="X" if acct in ("110000", "121000", "211000", "219000") else None,
              XKRES="X")
    ccs = []
    cc_names = ["Executive", "Finance", "Sales East", "Sales West", "Purchasing", "Warehouse",
                "Assembly", "Machining", "Paint Shop", "Quality", "IT", "Maintenance"]
    for i in range(n_cc):
        k = f"{1000 + i * 10:010d}"
        ccs.append(k)
        W.add("CSKS", KOKRS=KOKRS, KOSTL=k, DATBI="9999-12-31", BUKRS=BUKRS, KOSAR="F" if i < 6 else "H",
              KTEXT=cc_names[i], VERAK=f"{rnd.choice(FIRST)} {rnd.choice(LAST)}")
    wcs = {}
    for w, *_ in PLANTS:
        wcs[w] = []
        for j, (code, text, cc) in enumerate([("ASSY", "Assembly line", 6), ("MACH", "Machining cell", 7),
                                              ("PAINT", "Paint booth", 8), ("QC", "Quality check", 9)]):
            arbpl = f"{code}{w[:2]}"
            wcs[w].append(arbpl)
            W.add("CRHD", ARBPL=arbpl, WERKS=w, VERWE="0001", KTEXT=f"{text} {w}", KOSTL=ccs[cc])

    # ------------------------------------------------------------ business partners
    def address():
        city, st, z = rnd.choice(CITIES)
        return dict(STRAS=f"{rnd.randint(10, 9999)} {rnd.choice(STREETS)}", ORT01=city, REGIO=st,
                    PSTLZ=f"{z}{rnd.randint(0, 99):02d}", LAND1="US")

    custs = []
    for i in range(n_cust):
        k = f"{10000001 + i:010d}"
        person = rnd.random() < 0.1
        if person:
            fn, ln = rnd.choice(FIRST), rnd.choice(LAST)
            name = f"{fn} {ln}"
        else:
            name = f"{rnd.choice(SYL)} {rnd.choice(SYL)} {rnd.choice(SUF_C)}"
        cr = y0 - dt.timedelta(days=rnd.randint(30, 3000))
        W.add("BUT000", PARTNER=k, BU_TYPE="1" if person else "2", NAME_ORG1=None if person else name,
              NAME_FIRST=fn if person else None, NAME_LAST=ln if person else None,
              BU_SORT1=name.split()[0].upper()[:20], BPROLE="FLCU01", CRDAT=d(cr))
        W.add("KNA1", KUNNR=k, NAME1=name[:35], KTOKD="CUST", ERDAT=d(cr), **address())
        zterm = rnd.choice(["NT14", "NT30", "NT30", "NT45"])
        W.add("KNB1", KUNNR=k, BUKRS=BUKRS, AKONT="0000121000", ZTERM=zterm)
        konda = rnd.choice(["00", "00", "05", "10"])
        W.add("KNVV", KUNNR=k, VKORG=VKORG, VTWEG=VTWEG, SPART=SPART, KDGRP=rnd.choice(["01", "02", "03"]),
              WAERS=WAERS, ZTERM=zterm, KONDA=konda)
        # weight: a few large customers order often (Pareto-like)
        custs.append((k, TERMS[zterm], int(konda), rnd.paretovariate(1.2), rnd.random() < 0.03))
    vends = []
    for i in range(n_vend):
        k = f"{20000001 + i:010d}"
        name = f"{rnd.choice(SYL)} {rnd.choice(SUF_V)}"
        cr = y0 - dt.timedelta(days=rnd.randint(30, 3000))
        W.add("BUT000", PARTNER=k, BU_TYPE="2", NAME_ORG1=name, NAME_FIRST=None, NAME_LAST=None,
              BU_SORT1=name.split()[0].upper()[:20], BPROLE="FLVN01", CRDAT=d(cr))
        W.add("LFA1", LIFNR=k, NAME1=name[:35], KTOKK="SUPL", ERDAT=d(cr), **address())
        zterm = rnd.choice(["NT30", "NT30", "NT45"])
        W.add("LFB1", LIFNR=k, BUKRS=BUKRS, AKONT="0000211000", ZTERM=zterm)
        W.add("LFM1", LIFNR=k, EKORG=EKORG, WAERS=WAERS, ZTERM=zterm, WEBRE="X")
        vends.append((k, TERMS[zterm], zterm))

    # ------------------------------------------------------------ materials
    mats = {}  # matnr -> dict(mtart, std, price)
    def add_mat(prefix, n, mtart, nouns, matkl):
        out = []
        for i in range(n):
            m = f"{prefix}{1001 + i}"
            text = f"{rnd.choice(GRADES)} {rnd.choice(nouns)} {rnd.choice(COLORS)}"
            w = round(rnd.uniform(0.1, 15.0), 3)
            W.add("MARA", MATNR=m, MTART=mtart, MATKL=matkl, MEINS="EA", BRGEW=round(w * 1.1, 3), NTGEW=w,
                  GEWEI="KG", ERSDA=d(y0 - dt.timedelta(days=rnd.randint(60, 2000))), LVORM=None)
            W.add("MAKT", MATNR=m, SPRAS="E", MAKTX=text[:40])
            mats[m] = dict(mtart=mtart, std=0.0, price=0.0)
            out.append(m)
        return out
    fert = add_mat("FG", n_fert, "FERT", NOUN_FERT, "BIKES")
    halb = add_mat("SF", n_halb, "HALB", NOUN_HALB, "ASSEMBLY")
    roh = add_mat("RM", n_roh, "ROH", NOUN_ROH, "PARTS")
    hawa = add_mat("TG", n_hawa, "HAWA", NOUN_HAWA, "ACCESSORY")
    for m in roh:
        mats[m]["std"] = round(rnd.uniform(1, 120), 2)
    for m in hawa:
        mats[m]["std"] = round(rnd.uniform(5, 150), 2)

    # BOMs and routings: HALB from ROH, FERT from HALB+ROH (one BOM per material, plant-independent content)
    bom = {}
    def make_bom(m, comps_from_halb):
        comps = []
        if comps_from_halb:
            comps += [(h, rnd.randint(1, 2)) for h in rnd.sample(halb, k=min(len(halb), rnd.randint(1, 2)))]
        comps += [(r, rnd.randint(1, 4)) for r in rnd.sample(roh, k=rnd.randint(2, 4))]
        bom[m] = comps
    for m in halb:
        make_bom(m, False)
    for m in fert:
        make_bom(m, True)
    for m in halb + fert:
        labor = round(rnd.uniform(5, 40), 2)
        mats[m]["labor"] = labor
    for m in halb:
        mats[m]["std"] = round(sum(mats[c]["std"] * q for c, q in bom[m]) + mats[m]["labor"], 2)
    for m in fert:
        mats[m]["std"] = round(sum(mats[c]["std"] * q for c, q in bom[m]) + mats[m]["labor"], 2)
    for m, v in mats.items():
        if v["mtart"] in ("FERT", "HAWA"):
            v["price"] = round(v["std"] * rnd.uniform(1.35, 1.8), 2)

    stlnr, plnnr, routing = {}, {}, {}
    bom_seq = 0
    for w, *_ in PLANTS:
        for m, v in mats.items():
            mt = v["mtart"]
            ext = mt in ("ROH", "HAWA")
            W.add("MARC", MATNR=m, WERKS=w, BESKZ="F" if ext else "E", DISMM="PD",
                  EISBE=float(rnd.choice([0, 0, 5, 10, 20])), PLIFZ=rnd.randint(3, 21) if ext else 0,
                  DZEIT=0 if ext else rnd.randint(1, 5), EKGRP=rnd.choice(["001", "002", "003"]) if ext else None)
            W.add("MBEW", MATNR=m, BWKEY=w, BKLAS=BKLAS[mt], VPRSV="S", STPRS=v["std"], PEINH=1,
                  VERPR=v["std"])
            if not ext:
                bom_seq += 1
                sn = f"{bom_seq:08d}"
                stlnr[(m, w)] = sn
                W.add("STKO", STLTY="M", STLNR=sn, STLAL="01", BMENG=1.0, STLST="01",
                      DATUV=d(y0 - dt.timedelta(days=365)))
                W.add("MAST", MATNR=m, WERKS=w, STLAN="1", STLNR=sn, STLAL="01")
                for i, (comp, q) in enumerate(bom[m], 1):
                    W.add("STPO", STLNR=sn, POSNR=f"{i * 10:04d}", IDNRK=comp, MENGE=float(q), MEINS="EA")
                pn = f"5{bom_seq:07d}"
                plnnr[(m, w)] = pn
                W.add("PLKO", PLNTY="N", PLNNR=pn, PLNAL="01", WERKS=w, KTEXT=f"Routing {m}")
                W.add("MAPL", MATNR=m, WERKS=w, PLNTY="N", PLNNR=pn, PLNAL="01")
                ops = rnd.sample(wcs[w], k=rnd.randint(2, 4))
                routing[(m, w)] = []
                for i, arbpl in enumerate(ops, 1):
                    vgw01, vgw02 = float(rnd.choice([10, 15, 30])), round(rnd.uniform(2, 45), 3)
                    W.add("PLPO", PLNNR=pn, VORNR=f"{i * 10:04d}", ARBPL=arbpl, WERKS=w,
                          LTXA1=f"Operation {i} at {arbpl}", VGW01=vgw01, VGW02=vgw02, BMSCH=1.0)
                    routing[(m, w)].append((f"{i * 10:04d}", arbpl, f"Operation {i} at {arbpl}", vgw01, vgw02))

    # info records: each purchased material has 1-2 vendors
    src = {}
    inf = 0
    for m, v in mats.items():
        if v["mtart"] not in ("ROH", "HAWA"):
            continue
        src[m] = []
        for vend in rnd.sample(vends, k=1 if rnd.random() < 0.7 else 2):
            inf += 1
            infnr = f"{5300000000 + inf}"
            W.add("EINA", INFNR=infnr, MATNR=m, LIFNR=vend[0])
            lead = rnd.randint(3, 21)
            price = round(v["std"] * rnd.uniform(0.9, 1.1), 2)
            for w, *_ in PLANTS:
                W.add("EINE", INFNR=infnr, EKORG=EKORG, WERKS=w, NETPR=price, PEINH=1, APLFZ=lead)
            src[m].append((vend, price, lead))
    knumh = 0
    def condition(kschl, kotab, vakey, rate, unit):
        nonlocal knumh
        knumh += 1
        kn = f"{knumh:010d}"
        W.add("KONH", KNUMH=kn, KSCHL=kschl, KOTABNR=kotab, VAKEY=vakey, DATAB=d(y0 - dt.timedelta(days=365)),
              DATBI="9999-12-31")
        W.add("KONP", KNUMH=kn, KOPOS="01", KSCHL=kschl, KBETR=rate, KONWA=unit, KPEIN=1)
    for m, v in mats.items():
        if v["price"]:
            condition("PR00", "304", f"{VKORG}{VTWEG}{m}", v["price"], WAERS)
    for cu in custs:
        if cu[2]:
            condition("K007", "007", f"{VKORG}{VTWEG}{SPART}{cu[0]}", -float(cu[2]), "%")
    W.flush()

    # ================================================================== plan
    # Sales orders: dates over the year, customers weighted, 1-8 items of FERT/HAWA.
    sell = fert + hawa
    cw = [c[3] for c in custs]
    so_dates = sorted(y0 + dt.timedelta(days=int(rnd.random() * (days - 1))) for _ in range(n_so))
    events = []  # heap of (date, prio, seq, kind, payload)
    seq = 0
    def at(day, prio, kind, payload):
        nonlocal seq
        seq += 1
        heapq.heappush(events, (day, prio, seq, kind, payload))

    demand = defaultdict(float)  # (matnr, werks) -> qty issued in year (for planning)
    sos = []
    for day in so_dates:
        cust = rnd.choices(custs, weights=cw)[0]
        items = []
        for mat in rnd.sample(sell, k=min(len(sell), rnd.choices([1, 2, 3, 4, 5, 6, 8], [20, 20, 18, 15, 12, 10, 5])[0])):
            w = rnd.choice(PLANTS)[0]
            qty = float(rnd.choice([1, 1, 2, 2, 3, 4, 5, 10, 20]))
            rejected = rnd.random() < 0.02
            items.append((mat, w, qty, rejected))
        sos.append((day, cust, items))
    for i, (day, cust, items) in enumerate(sos):
        so = dict(vbeln=f"{1 + i:010d}", day=day, cust=cust, items=items)
        at(day, 1, "SO", so)
        gi = day + dt.timedelta(days=rnd.randint(2, 10))
        if gi <= y1 and any(not r for *_, r in items):
            at(gi, 3, "DELIVERY", so)
            for mat, w, qty, rej in items:
                if not rej:
                    demand[(mat, w)] += qty

    # Production orders: cover FERT demand + 10%, then HALB from the FERT orders' BOMs.
    prod = []
    def plan_prod(mlist):
        for mat in mlist:
            for w, *_ in PLANTS:
                need = demand.get((mat, w), 0.0)
                if need <= 0:
                    continue
                need *= rnd.uniform(1.0, 1.15)
                lots = max(1, int(need // rnd.choice([10, 20, 25, 50])) or 1)
                lots = min(lots, 24)
                per = max(1.0, round(need / lots))
                for _ in range(lots):
                    start = y0 + dt.timedelta(days=rnd.randint(0, days - 2))
                    fin = start + dt.timedelta(days=rnd.randint(1, 8))
                    prod.append((start, fin, mat, w, per))
                    for comp, q in bom[mat]:
                        demand[(comp, w)] += per * q
    plan_prod(fert)
    plan_prod(halb)
    prod.sort(key=lambda p: (p[0], p[2], p[3]))
    for i, (start, fin, mat, w, qty) in enumerate(prod):
        po = dict(aufnr=f"{1000001 + i:012d}", start=start, fin=fin, mat=mat, w=w, qty=qty)
        at(start - dt.timedelta(days=3) if start - dt.timedelta(days=3) >= y0 else start, 0, "PRODCREATE", po)
        at(start, 4, "PRODGI", po)
        if fin <= y1:
            at(fin, 5, "PRODGR", po)

    # Purchasing: buy ROH/HAWA demand x (0.9-1.1) in 2-10 deliveries; group items by vendor and date.
    buys = defaultdict(list)  # (vendor, date, werks) -> items
    for mat in roh + hawa:
        for w, *_ in PLANTS:
            need = demand.get((mat, w), 0.0) * rnd.uniform(0.9, 1.1)
            if need <= 0:
                continue
            k = rnd.randint(2, 10)
            per = max(1.0, round(need / k))
            for _ in range(k):
                vend, price, lead = rnd.choice(src[mat])
                bedat = y0 + dt.timedelta(days=rnd.randint(0, days - 1))
                bedat = bedat - dt.timedelta(days=bedat.toordinal() % 3)  # cluster on fewer days
                if bedat < y0:
                    bedat = y0
                buys[(vend[0], bedat, w)].append((mat, per, price, lead))
    pos = []
    for (lifnr, bedat, w), items in sorted(buys.items(), key=lambda kv: (kv[0][1], kv[0][0], kv[0][2])):
        for j in range(0, len(items), 8):
            pos.append((bedat, lifnr, w, items[j:j + 8]))
    vend_by = {v[0]: v for v in vends}
    for i, (bedat, lifnr, w, items) in enumerate(pos):
        p = dict(ebeln=f"{4500000001 + i}", bedat=bedat, vend=vend_by[lifnr], w=w, items=items,
                 from_pr=rnd.random() < 0.7)
        if p["from_pr"]:
            at(max(y0, bedat - dt.timedelta(days=rnd.randint(1, 7))), 0, "PR", p)
        at(bedat, 1, "PO", p)
        lead = max(it[3] for it in items)
        gr = bedat + dt.timedelta(days=lead + rnd.randint(-2, 4))
        p["gr"] = gr
        if gr <= y1:
            at(gr, 2, "GR", p)
    # open requisitions (no PO yet)
    for i in range(max(3, len(pos) // 10)):
        mat = rnd.choice(roh + hawa)
        p = dict(ebeln=None, bedat=y1 - dt.timedelta(days=rnd.randint(0, 20)), w=rnd.choice(PLANTS)[0],
                 items=[(mat, float(rnd.randint(5, 50)), 0, 7)], from_pr=True)
        at(p["bedat"], 0, "PR", p)

    # monthly expenses per cost center
    for mth in range(1, 13):
        at(dt.date(year, mth, 28), 6, "EXPENSE", mth)

    # ================================================================== simulate
    stock = defaultdict(float)   # (mat, w, sloc) -> qty, before opening stock
    low = defaultdict(float)     # running minimum -> opening stock needed
    def sloc_of(mat):
        return SLOC_FG if mats[mat]["mtart"] in ("FERT", "HAWA") else SLOC_RAW

    fi_lines = []   # deferred: ACDOCA rows are written immediately; clearing updates are deferred
    clear_updates = []
    open_ar, open_ap = [], []  # payments scheduled through events

    def fi_doc(blart, day, rng_key, start, awtyp, awkey, lines, belnr=None):
        """lines: list of dict(acct, amt, **acdoca extras). Returns belnr."""
        tot = round(sum(l["amt"] for l in lines), 2)
        if abs(tot) > 0.005:
            raise AssertionError(f"unbalanced {blart} {awkey}: {tot}")
        belnr = belnr or R.take(rng_key, start)
        gj = str(day.year)
        W.add("BKPF", BUKRS=BUKRS, BELNR=belnr, GJAHR=gj, BLART=blart, BLDAT=d(day), BUDAT=d(day),
              MONAT=f"{day.month:02d}", WAERS=WAERS, AWTYP=awtyp, AWKEY=(awkey + gj)[:20], USNAM="S4GEN")
        for i, l in enumerate(lines, 1):
            amt = money(l.pop("amt"))
            acct = l.pop("acct")
            W.add("ACDOCA", RLDNR="0L", RBUKRS=BUKRS, GJAHR=gj, BELNR=belnr, DOCLN=f"{i:06d}",
                  RACCT=acct.zfill(10), DRCRK="S" if amt >= 0 else "H", HSL=amt, RHCUR=WAERS,
                  BUDAT=d(day), POPER=f"{day.month:03d}", BLART=blart, **l)
        return belnr

    def balance_last(lines):
        """Put rounding residue on the last line so the document balances to the cent."""
        tot = round(sum(money(l["amt"]) for l in lines), 2)
        lines[-1]["amt"] = money(lines[-1]["amt"]) - tot
        return lines

    def matdoc(day, bwart, entries, **ref):
        """entries: (mat, w, sloc, qty, sign). Returns (mblnr, line list with values)."""
        mblnr = R.take("MATDOC", 4900000001)
        out = []
        for i, (mat, w, sl, qty, sign) in enumerate(entries, 1):
            val = money(qty * mats[mat]["std"])
            row = dict(MBLNR=mblnr, MJAHR=str(day.year), ZEILE=f"{i:04d}", BWART=bwart, MATNR=mat, WERKS=w,
                       LGORT=sl, SHKZG="S" if sign > 0 else "H", MENGE=qty, MEINS="EA", DMBTR=val, BUDAT=d(day))
            row.update({k: v[i - 1] if isinstance(v, list) else v for k, v in ref.items()})
            W.add("MATDOC", **row)
            key = (mat, w, sl)
            stock[key] += sign * qty
            if stock[key] < low[key]:
                low[key] = stock[key]
            out.append((mat, w, qty, val, sign))
        return mblnr, out

    deliv_no = billing_no = 0
    pr_no = 0
    while events:
        day, _prio, _s, kind, p = heapq.heappop(events)
        if kind == "SO":
            cust = p["cust"]
            net_total = 0.0
            for i, (mat, w, qty, rej) in enumerate(p["items"], 1):
                price = money(mats[mat]["price"] * (1 - cust[2] / 100))
                net = money(price * qty)
                if not rej:
                    net_total += net
                W.add("VBAP", VBELN=p["vbeln"], POSNR=f"{i * 10:06d}", MATNR=mat, WERKS=w, KWMENG=qty,
                      VRKME="EA", NETPR=price, NETWR=net, ABGRU="02" if rej else None)
                W.add("VBEP", VBELN=p["vbeln"], POSNR=f"{i * 10:06d}", ETENR="0001",
                      EDATU=d(day + dt.timedelta(days=7)), WMENG=qty, BMENG=0.0 if rej else qty)
            W.add("VBAK", VBELN=p["vbeln"], AUART="OR", ERDAT=d(day), VKORG=VKORG, VTWEG=VTWEG, SPART=SPART,
                  KUNNR=cust[0], BSTNK=f"PO-{rnd.randint(10000, 99999)}", VDATU=d(day + dt.timedelta(days=7)),
                  NETWR=money(net_total), WAERK=WAERS)
        elif kind == "DELIVERY":
            deliv_no += 1
            dl = f"{80000000 + deliv_no:010d}"
            cust = p["cust"]
            W.add("LIKP", VBELN=dl, LFART="LF", ERDAT=d(day - dt.timedelta(days=1)), VSTEL=p["items"][0][1],
                  KUNNR=cust[0], WADAT_IST=d(day))
            entries, refs, dpos = [], [], []
            for i, (mat, w, qty, rej) in enumerate(p["items"], 1):
                if rej:
                    continue
                posnr = f"{len(dpos) * 10 + 10:06d}"
                sopos = f"{i * 10:06d}"
                W.add("LIPS", VBELN=dl, POSNR=posnr, MATNR=mat, WERKS=w, LGORT=sloc_of(mat), LFIMG=qty,
                      VGBEL=p["vbeln"], VGPOS=sopos)
                W.add("VBFA", VBELV=p["vbeln"], POSNV=sopos, VBELN=dl, POSNN=posnr, VBTYP_V="C", VBTYP_N="J",
                      RFMNG=qty, ERDAT=d(day))
                entries.append((mat, w, sloc_of(mat), qty, -1))
                dpos.append((posnr, sopos, mat, w, qty))
            mblnr, mv = matdoc(day, "601", entries, VBELN_IM=dl, VBELP_IM=[x[0] for x in dpos], KUNNR=cust[0])
            for zeile, ((posnr, *_), (mat, w, qty, val, _sg)) in enumerate(zip(dpos, mv), 1):
                W.add("VBFA", VBELV=dl, POSNV=posnr, VBELN=mblnr, POSNN=f"{zeile:06d}",
                      VBTYP_V="J", VBTYP_N="R", RFMNG=qty, ERDAT=d(day))
            lines = []
            for (mat, w, qty, val, _sg) in mv:
                lines.append(dict(acct="500000", amt=val, MATNR=mat, WERKS=w, MSL=qty, KDAUF=p["vbeln"]))
                lines.append(dict(acct=INV_ACCT[mats[mat]["mtart"]], amt=-val, MATNR=mat, WERKS=w, MSL=-qty))
            fi_doc("WA", day, "FIMM", 5000000001, "MKPF", mblnr, lines)
            bill = day + dt.timedelta(days=rnd.randint(0, 2))
            if bill <= y1:
                at(bill, 4, "BILLING", dict(so=p, dl=dl, dpos=dpos))
        elif kind == "BILLING":
            billing_no += 1
            vb = f"{90000000 + billing_no:010d}"
            so, cust = p["so"], p["so"]["cust"]
            lines, net_total = [], 0.0
            for i, (dposnr, sopos, mat, w, qty) in enumerate(p["dpos"], 1):
                price = money(mats[mat]["price"] * (1 - cust[2] / 100))
                net = money(price * qty)
                net_total += net
                W.add("VBRP", VBELN=vb, POSNR=f"{i * 10:06d}", MATNR=mat, FKIMG=qty, NETWR=net,
                      VGBEL=p["dl"], VGPOS=dposnr, AUBEL=so["vbeln"], AUPOS=sopos)
                W.add("VBFA", VBELV=p["dl"], POSNV=dposnr, VBELN=vb, POSNN=f"{i * 10:06d}", VBTYP_V="J",
                      VBTYP_N="M", RFMNG=qty, ERDAT=d(day))
                lines.append(dict(acct="400000", amt=-net, MATNR=mat, WERKS=w, MSL=-qty, KDAUF=so["vbeln"],
                                  KUNNR=cust[0]))
            net_total = money(net_total)
            tax = money(net_total * TAX)
            gross = money(net_total + tax)
            lines = [dict(acct="121000", amt=gross, KUNNR=cust[0], KDAUF=so["vbeln"])] + lines + \
                    [dict(acct="220000", amt=-tax)]
            belnr = fi_doc("RV", day, "RV", 0, "VBRK", vb, lines, belnr=vb)
            W.add("VBRK", VBELN=vb, FKART="F2", FKDAT=d(day), KUNRG=cust[0], NETWR=net_total, MWSBK=tax,
                  WAERK=WAERS, BUKRS=BUKRS, BELNR=belnr)
            if not cust[4]:  # 3% of customers never pay
                pay = day + dt.timedelta(days=max(0, cust[1] + int(rnd.gauss(0, 6))))
                if pay <= y1:
                    at(pay, 6, "CUSTPAY", dict(cust=cust[0], gross=gross, belnr=belnr, gj=str(day.year)))
        elif kind == "CUSTPAY":
            dz = fi_doc("DZ", day, "DZ", 1400000001, "BKPF", "", [
                dict(acct="110000", amt=p["gross"]),
                dict(acct="121000", amt=-p["gross"], KUNNR=p["cust"], AUGBL=None, AUGDT=None)])
            clear_updates.append((dz, d(day), p["gj"], p["belnr"], "000001"))
            clear_updates.append((dz, d(day), str(day.year), dz, "000002"))
        elif kind == "PR":
            pr_no += 1
            banfn = f"{10000000 + pr_no:010d}"
            p["banfn"] = banfn
            for i, (mat, qty, _price, lead) in enumerate(p["items"], 1):
                W.add("EBAN", BANFN=banfn, BNFPO=f"{i * 10:05d}", MATNR=mat, WERKS=p["w"], MENGE=qty, BADAT=d(day),
                      LFDAT=d(day + dt.timedelta(days=lead + 7)), EBELN=p["ebeln"],
                      EBELP=f"{i * 10:05d}" if p["ebeln"] else None)
        elif kind == "PO":
            vend = p["vend"]
            W.add("EKKO", EBELN=p["ebeln"], BUKRS=BUKRS, BSART="NB", LIFNR=vend[0], EKORG=EKORG,
                  EKGRP=rnd.choice(["001", "002", "003"]), BEDAT=d(day), WAERS=WAERS, ZTERM=vend[2])
            for i, (mat, qty, price, _lead) in enumerate(p["items"], 1):
                W.add("EKPO", EBELN=p["ebeln"], EBELP=f"{i * 10:05d}", MATNR=mat, WERKS=p["w"], LGORT=sloc_of(mat),
                      MENGE=qty, MEINS="EA", NETPR=price, NETWR=money(price * qty),
                      BANFN=p.get("banfn"), BNFPO=f"{i * 10:05d}" if p.get("banfn") else None)
                W.add("EKET", EBELN=p["ebeln"], EBELP=f"{i * 10:05d}", ETENR="0001",
                      EINDT=d(day + dt.timedelta(days=_lead)), MENGE=qty,
                      WEMNG=qty if p["gr"] <= y1 else 0.0)
        elif kind == "GR":
            vend = p["vend"]
            entries = [(mat, p["w"], sloc_of(mat), qty, +1) for mat, qty, _pr, _l in p["items"]]
            ebelps = [f"{i * 10:05d}" for i in range(1, len(p["items"]) + 1)]
            mblnr, mv = matdoc(day, "101", entries, EBELN=p["ebeln"], EBELP=ebelps, LIFNR=vend[0])
            lines = []
            for (mat, qty, price, _l), ebelp, (_m, w, _q, val, _sg) in zip(p["items"], ebelps, mv):
                po_val = money(price * qty)
                lines.append(dict(acct=INV_ACCT[mats[mat]["mtart"]], amt=val, MATNR=mat, WERKS=w, MSL=qty,
                                  EBELN=p["ebeln"], EBELP=ebelp))
                lines.append(dict(acct="219000", amt=-po_val, MATNR=mat, WERKS=w, EBELN=p["ebeln"], EBELP=ebelp,
                                  LIFNR=vend[0]))
                W.add("EKBE", EBELN=p["ebeln"], EBELP=ebelp, VGABE="1", GJAHR=str(day.year), BELNR=mblnr,
                      BUZEI=f"{ebelps.index(ebelp) + 1:06d}", BEWTP="E", BWART="101", BUDAT=d(day), MENGE=qty,
                      DMBTR=po_val, SHKZG="S")
                if abs(po_val - val) >= 0.005:
                    lines.append(dict(acct="530000", amt=money(po_val - val), MATNR=mat, WERKS=w,
                                      EBELN=p["ebeln"], EBELP=ebelp))
            fi_doc("WE", day, "FIMM", 5000000001, "MKPF", mblnr, lines)
            inv = day + dt.timedelta(days=rnd.randint(0, 10))
            if inv <= y1:
                at(inv, 3, "INVOICE", p)
        elif kind == "INVOICE":
            vend = p["vend"]
            belnr_mm = R.take("RBKP", 5105600001)
            net = money(sum(money(price * qty) for _m, qty, price, _l in p["items"]))
            tax = money(net * TAX)
            gross = money(net + tax)
            W.add("RBKP", BELNR=belnr_mm, GJAHR=str(day.year), BUKRS=BUKRS, BLDAT=d(day - dt.timedelta(days=1)),
                  BUDAT=d(day), LIFNR=vend[0], RMWWR=gross, WMWST1=tax, WAERS=WAERS)
            lines = [dict(acct="211000", amt=-gross, LIFNR=vend[0])]
            for i, (mat, qty, price, _l) in enumerate(p["items"], 1):
                ebelp = f"{i * 10:05d}"
                W.add("RSEG", BELNR=belnr_mm, GJAHR=str(day.year), BUZEI=f"{i:06d}", EBELN=p["ebeln"], EBELP=ebelp,
                      MATNR=mat, MENGE=qty, WRBTR=money(price * qty))
                W.add("EKBE", EBELN=p["ebeln"], EBELP=ebelp, VGABE="2", GJAHR=str(day.year), BELNR=belnr_mm,
                      BUZEI=f"{i:06d}", BEWTP="Q", BWART=None, BUDAT=d(day), MENGE=qty,
                      DMBTR=money(price * qty), SHKZG="S")
                lines.append(dict(acct="219000", amt=money(price * qty), MATNR=mat, EBELN=p["ebeln"],
                                  EBELP=ebelp, LIFNR=vend[0]))
            lines.append(dict(acct="154000", amt=tax))
            belnr = fi_doc("RE", day, "RE", 5100000001, "RMRP", belnr_mm, lines)
            pay = day + dt.timedelta(days=vend[1])
            if pay <= y1:
                at(pay, 6, "VENDPAY", dict(vend=vend[0], gross=gross, belnr=belnr, gj=str(day.year)))
        elif kind == "VENDPAY":
            kz = fi_doc("KZ", day, "KZ", 1500000001, "BKPF", "", [
                dict(acct="211000", amt=p["gross"], LIFNR=p["vend"]),
                dict(acct="110000", amt=-p["gross"])])
            clear_updates.append((kz, d(day), p["gj"], p["belnr"], "000001"))
            clear_updates.append((kz, d(day), str(day.year), kz, "000001"))
        elif kind == "PRODCREATE":
            W.add("AUFK", AUFNR=p["aufnr"], AUART="PP01", AUTYP="10", BUKRS=BUKRS, WERKS=p["w"], ERDAT=d(day),
                  KTEXT=f"Produce {p['mat']}")
            rsnum = R.take("RSNUM", 1)
            aufpl = R.take("AUFPL", 1)
            W.add("AFKO", AUFNR=p["aufnr"], GSTRP=d(p["start"]), GLTRP=d(p["fin"]), GAMNG=p["qty"],
                  PLNNR=plnnr[(p["mat"], p["w"])], STLNR=stlnr[(p["mat"], p["w"])], RSNUM=rsnum, AUFPL=aufpl)
            for i, (comp, q) in enumerate(bom[p["mat"]], 1):
                W.add("RESB", RSNUM=rsnum, RSPOS=f"{i:04d}", RSART="R", MATNR=comp, WERKS=p["w"],
                      LGORT=SLOC_RAW, BDTER=d(p["start"]), BDMNG=float(q) * p["qty"], ENMNG=float(q) * p["qty"],
                      AUFNR=p["aufnr"])
            for i, (vornr, arbpl, text, vgw01, vgw02) in enumerate(routing[(p["mat"], p["w"])], 1):
                W.add("AFVC", AUFPL=aufpl, APLZL=f"{i:08d}", VORNR=vornr, ARBPL=arbpl, WERKS=p["w"], LTXA1=text,
                      AUFNR=p["aufnr"])
            p["ops"] = routing[(p["mat"], p["w"])]
            W.add("AFPO", AUFNR=p["aufnr"], POSNR="0001", MATNR=p["mat"], PSMNG=p["qty"],
                  WEMNG=p["qty"] if p["fin"] <= y1 else 0.0, LGORT=sloc_of(p["mat"]))
        elif kind == "PRODGI":
            entries = [(c, p["w"], SLOC_RAW, float(q) * p["qty"], -1) for c, q in bom[p["mat"]]]
            mblnr, mv = matdoc(day, "261", entries, AUFNR=p["aufnr"])
            lines = []
            for mat, w, qty, val, _sg in mv:
                lines.append(dict(acct="510000", amt=val, MATNR=mat, WERKS=w, MSL=qty, AUFNR=p["aufnr"]))
                lines.append(dict(acct=INV_ACCT[mats[mat]["mtart"]], amt=-val, MATNR=mat, WERKS=w, MSL=-qty))
            fi_doc("WA", day, "FIMM", 5000000001, "MKPF", mblnr, lines)
        elif kind == "PRODGR":
            mblnr, mv = matdoc(day, "101", [(p["mat"], p["w"], sloc_of(p["mat"]), p["qty"], +1)], AUFNR=p["aufnr"])
            mat, w, qty, val, _sg = mv[0]
            for vornr, arbpl, _t, vgw01, vgw02 in p["ops"]:
                rueck = R.take("RUECK", 1)
                W.add("AFRU", RUECK=rueck, RMZHL="00000001", AUFNR=p["aufnr"], VORNR=vornr, ARBPL=arbpl, WERKS=w,
                      BUDAT=d(day), LMNGA=qty, XMNGA=0.0,
                      ISM01=round(vgw01 * rnd.uniform(0.8, 1.3), 3),
                      ISM02=round(vgw02 * qty * rnd.uniform(0.85, 1.25), 3))
            fi_doc("WE", day, "FIMM", 5000000001, "MKPF", mblnr, [
                dict(acct=INV_ACCT[mats[mat]["mtart"]], amt=val, MATNR=mat, WERKS=w, MSL=qty, AUFNR=p["aufnr"]),
                dict(acct="520000", amt=-val, MATNR=mat, WERKS=w, MSL=-qty, AUFNR=p["aufnr"])])
        elif kind == "EXPENSE":
            lines = []
            for i, k in enumerate(ccs):
                sal = money(rnd.uniform(18000, 60000) * max(a.sf, 0.05) ** 0.5)
                util = money(rnd.uniform(800, 4000) * max(a.sf, 0.05) ** 0.5)
                lines.append(dict(acct="620000", amt=sal, RCNTR=k))
                lines.append(dict(acct="610000", amt=util, RCNTR=k))
            lines.append(dict(acct="110000", amt=-money(sum(l["amt"] for l in lines))))
            fi_doc("SA", day, "SA", 100000001, "BKPF", "", balance_last(lines))
    W.flush()

    # ================================================================== opening balances
    # Initial stock (561) on Jan 1 covers the lowest point each stock key reached, plus a buffer,
    # so stock never goes negative during the year. Written now, numbered from their own range.
    init = []
    for key in sorted(set(stock) | set(low)):
        need = -low[key] if low[key] < 0 else 0.0
        buf = float(rnd.choice([0, 5, 10, 20]))
        if need + buf > 0:
            init.append((key, round(need + buf, 3)))
    inv_total = 0.0
    for j in range(0, len(init), 50):
        chunk = init[j:j + 50]
        mblnr = R.take("MATDOC0", 4800000001)
        lines = []
        for i, ((mat, w, sl), qty) in enumerate(chunk, 1):
            val = money(qty * mats[mat]["std"])
            W.add("MATDOC", MBLNR=mblnr, MJAHR=str(year), ZEILE=f"{i:04d}", BWART="561", MATNR=mat, WERKS=w,
                  LGORT=sl, SHKZG="S", MENGE=qty, MEINS="EA", DMBTR=val, BUDAT=d(y0))
            stock[(mat, w, sl)] += qty
            lines.append(dict(acct=INV_ACCT[mats[mat]["mtart"]], amt=val, MATNR=mat, WERKS=w, MSL=qty))
            inv_total += val
        lines.append(dict(acct="399999", amt=-money(sum(l["amt"] for l in lines))))
        fi_doc("WA", y0, "FIMM0", 4990000001, "MKPF", mblnr, lines)
    opening_cash = money(5_000_000 * max(a.sf, 0.01))
    fi_doc("SA", y0, "SA0", 100000000, "BKPF", "", [
        dict(acct="110000", amt=opening_cash), dict(acct="300000", amt=-opening_cash)])
    for (mat, w, sl), qty in sorted(stock.items()):
        W.add("MARD", MATNR=mat, WERKS=w, LGORT=sl, LABST=round(qty, 3))
    # make sure every MARC has both locations' stock rows referenced by MATDOC (already) -- others get 0 rows
    W.flush()

    conn.executemany("UPDATE ACDOCA SET AUGBL=?, AUGDT=? WHERE RLDNR='0L' AND RBUKRS='1000' AND GJAHR=? "
                     "AND BELNR=? AND DOCLN=?", clear_updates)
    conn.commit()

    # indexes for the oracle/benchmark on the SQLite side (FK columns)
    for t in ORDER:
        for i, (cols, _p, _pc) in enumerate(T[t]["fks"]):
            conn.execute(f'CREATE INDEX "ix_{t}_{i}" ON "{t}" ({",".join(cols)})')
    conn.execute("CREATE TABLE s4style_meta (key TEXT PRIMARY KEY, value TEXT)")
    meta = {"generator": "generate_s4style.py", "generator_version": GENERATOR_VERSION, "sf": str(a.sf),
            "seed": str(a.seed), "year": str(year), "sqlite_version": sqlite3.sqlite_version}
    conn.executemany("INSERT INTO s4style_meta VALUES (?,?)", sorted(meta.items()))
    conn.commit()
    counts = {t: conn.execute(f'SELECT COUNT(*) FROM "{t}"').fetchone()[0] for t in ORDER}
    conn.execute("VACUUM")
    conn.close()
    print(json.dumps({"sf": a.sf, "seed": a.seed, "rows": counts, "total": sum(counts.values())}))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
