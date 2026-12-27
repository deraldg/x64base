#!/usr/bin/env python3
"""Draw Oregon Rain Forest as a set of sheets: the company, its people, its trade, and every table with its links.

    python -I orf_diagrams.py                 write diagrams/index.html
    python -I orf_diagrams.py --check         say if it is out of date, or if a link does not hold in the data
    python -I orf_diagrams.py --single FILE   also write one HTML file with the fonts inside it
    python -I orf_diagrams.py --pdf FILE      also print a PDF, one 11 by 17 inch sheet a page, with Chromium

The tables, fields and links come from orf_schema.py, the company from orf_company.py and orf_people.py, and the counts and
dollars from the generated year, so run generate_orf.py first. Only the places of the boxes are typed in here (SHEETS).
A table that is new or renamed stops the script until it has a place.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit import Problem, company_drawing as kit  # noqa: E402
from company_kit.company_drawing import NUMBERS, card, fork, money  # noqa: E402
from company_kit.table_drawing import FIR, SOFT, line, text  # noqa: E402
import orf_company as co  # noqa: E402
import orf_people as pe  # noqa: E402
from orf_schema import T  # noqa: E402

HOME = Path(__file__).resolve().parents[1]
YEAR = 2025

# title, what it shows, columns of tables from left to right
AREAS = [
    ("Company, plants and cost centers", "One company, two plants. Each Erg and each office team has its own cost center.",
     [["COMPANY", "PLANTS"], ["PLACES", "COSTCENTERS"], ["EQUIPMENT"]]),
    ("Customers, prices and outlets", "Each outlet sells through one channel, and each channel has its own prices.",
     [["CUSTOMERS", "SALESTAX"], ["OUTLETS", "CHANNELS"], ["PRICES"]]),
    ("Parts, stock and hull numbers", "Everything we buy, make or sell is a part. Every change on a shelf is a move.",
     [["PARTS", "HULLS"], ["STOCK"], ["MOVES"]]),
    ("Production", "A BOM says how one thing is made, step by step, from Erg to Erg. A run is one job that follows it.",
     [["RUN_PARTS", "RUN_STEPS"], ["RUNS", "BOMS"], ["BOM_LINES", "BOM_STEPS", "ERGS"]]),
    ("Forecasts", "The planner guesses how many boats customers will want, and sets how many hulls to weld each month before their orders come.",
     [["FORECASTS"], ["FORECAST_LINES"]]),
    ("Buying", "A supplier's offer becomes a purchase, the purchase becomes moves onto the shelf, and the supplier sends a bill.",
     [["OFFERS", "PURCH_LINES"], ["SUPPLIERS", "PURCHASES"], ["BILLS", "BILL_LINES"]]),
    ("Orders and invoices", "A customer orders, the goods leave as moves that name the order, and one invoice bills the whole order.",
     [["ORDERS"], ["ORDER_LINES", "INVOICES"]]),
    ("The books", "Every event with a dollar in it becomes one journal entry with two or more lines.",
     [["ACCOUNTS"], ["ENTRY_LINES"], ["ENTRIES"]]),
    ("People and pay", "Hours become pay slips. Two tables are private: only the person, the controller and the general manager see them.",
     [["PAYRUNS", "PAYLINES", "PAYRULES"], ["PEOPLE", "PAYRATES"], ["RUN_CREW", "SKILLS", "TIMECARDS"]]),
]
# The heart of the data: the tables an order touches on its way, by their everyday names, and only the fields that link them.
HEART = [["SUPPLIERS", "PURCHASES", "PURCH_LINES", "BOMS", "BOM_LINES"], ["PARTS", "STOCK", "BOM_STEPS", "ERGS"], ["MOVES", "RUNS", "RUN_STEPS", "RUN_CREW"],
         ["CUSTOMERS", "ORDERS", "ORDER_LINES", "PEOPLE"], ["HULLS", "INVOICES"], ["ENTRIES", "ENTRY_LINES", "ACCOUNTS"]]
EVERYDAY = {"SUPPLIERS": "Suppliers", "PURCHASES": "Purchases", "PURCH_LINES": "Purchase lines", "PARTS": "Parts", "STOCK": "Stock", "BOMS": "BOMs",
            "BOM_LINES": "BOM lines", "BOM_STEPS": "BOM steps", "ERGS": "Ergs", "MOVES": "Stock moves", "RUNS": "Runs",
            "RUN_STEPS": "Run steps", "RUN_CREW": "Who did it", "CUSTOMERS": "Customers", "ORDERS": "Sales orders", "ORDER_LINES": "Order lines",
            "PEOPLE": "People", "HULLS": "Hull numbers", "INVOICES": "Invoices",
            "ENTRIES": "Book entries", "ENTRY_LINES": "Entry lines", "ACCOUNTS": "Accounts"}

# Links that the data follows and the schema does not declare. Each is checked against the year; the last item limits it to some rows.
FOLLOWED = [(t, tuple(a.split()), p, tuple(b.split()), *w) for t, a, p, b, *w in [
    ("MOVES", "PLANT PLACE", "PLACES", "PLANT PLACE"), ("INVOICES", "INVOICE", "ENTRIES", "ENTRY"),
    ("RUN_PARTS", "RUN STEP", "RUN_STEPS", "RUN STEP"),
]]


def company_sheet(y):
    built = dict(y.ask("SELECT PART, SUM(QTY) FROM MOVES WHERE KIND = 'BUILT' GROUP BY PART"))
    ergs = y.ask("SELECT ERG, NAME, PLANT, SPOTS, SKILL FROM ERGS ORDER BY COSTCENTER")
    places = y.ask("SELECT PLANT, NAME FROM PLACES ORDER BY PLANT, PLACE")
    centers = [c[0] for c in co.COST_CENTERS]
    W, o = 1840, []
    wide_col, gap, x0 = 400, 30, 75
    col = [x0 + i * (wide_col + gap) for i in range(4)]
    mids = [c + wide_col / 2 for c in col]
    s, h = card(W / 2 - 230, 160, 460, co.COMPANY, ["Builds small specialty boats for Oregon's rivers, lakes, bays and ocean",
                f"One set of books, in {y.ask('SELECT MONEY FROM COMPANY')[0][0]}"], sub=f"{co.HQ}, Oregon")
    o.append(fork(W / 2, 160 + h, mids, 380))
    o.append(s)
    s, _ = card(75, 160, 330, "The owners", [f"Put in {money(co.OWNERS_PUT_IN)} (our estimate)"], "#66736d")
    o += [line([(405, 190), (W / 2 - 230, 190)], "#66736d", 2), s]
    s, _ = card(W - 405, 160, 330, "PSAP", [f"Runs the ERP system for {money(co.ERP_FEE)} a month", "A separate company, also fictional"], "#66736d",
                sub="Eugene, Oregon")
    o += [line([(W / 2 + 230, 190), (W - 405, 190)], "#66736d", 2, ' stroke-dasharray="7 5"'), s]
    top = 380
    office = [p for p in pe.PEOPLE.values() if p[2] == "OFFICE"]
    s, h = card(col[0], top, wide_col, f"{co.HQ} office", [f"{len(office)} people"], sub="Runs the company")
    o.append(s)
    foot, yy = h, top + h + 34
    for name in centers[:4]:
        lead = next(p for p in office if centers[p[4]] == name)
        s, h = card(col[0] + 24, yy, wide_col - 24, name, [f"{lead[1]}: {lead[0]}"], "#235a78")
        o += [line([(col[0] + 8, top + foot), (col[0] + 8, yy + 18), (col[0] + 24, yy + 18)], FIR, 2), s]
        yy += h + 16
    s, h = card(col[1], top, wide_col, "Boat sales", ["Three channels, six places to buy"], sub="Sells what we build, and gear")
    o.append(s)
    foot, yy = h, top + h + 34
    who = {"DIRECT": "Families, anglers and river guides", "ONLINE": "Anyone, gear only", "WHOLESALE": "Marinas, tackle shops, guides, camps"}
    for code, name in co.CHANNELS.items():
        outlets = [n for n, channel in co.OUTLETS.values() if channel == code]
        s, h = card(col[1] + 24, yy, wide_col - 24, name, [who[code]] + (["*" + ", ".join(outlets)] if code != "ONLINE" else []), "#235a78")
        o += [line([(col[1] + 8, top + foot), (col[1] + 8, yy + 18), (col[1] + 24, yy + 18)], FIR, 2), s]
        yy += h + 16
    lowest = 0
    for i, (plant, pname, _town, _st) in enumerate(co.PLANTS, 2):
        boats = [(co.MADE[m][2].split(",")[0], built[m]) for m in co.BOATS if co.MADE_AT[m] == [plant]]
        total = {}
        for b, n in boats:
            total[b] = total.get(b, 0) + n
        s, h = card(col[i], top, wide_col, pname, [f"{b[0].upper() + (b[1:-1] + 'ies' if b[-1] == 'y' else b[1:] + 's')} built in {YEAR}: {int(n)}" for b, n in total.items()]
                    + ["Stock is kept in: " + "; ".join(n for p, n in places if p == plant)], sub=f"Plant {plant}")
        o.append(s)
        foot, yy = h, top + h + 34
        for erg, name, _p, spots, skill in [e for e in ergs if e[2] == plant]:
            s, h = card(col[i] + 24, yy, wide_col - 24, name.rsplit(",", 1)[0], [f"{erg}: {skill.lower()}" + (f", {spots} at once" if spots > 1 else "")], "#235a78")
            o += [line([(col[i] + 8, top + foot), (col[i] + 8, yy + 18), (col[i] + 24, yy + 18)], FIR, 2), s]
            yy += h + 16
        lowest = max(lowest, yy)
    low = top + 560
    o.append(text(col[0], low, "An Erg is a place where a crew turns inputs into an output, and that output is what the next Erg takes in.", 14, SOFT))
    o.append(text(col[0], low + 21, "Under each plant, the blue boxes are its Ergs. Each one is also a cost center.", 14, SOFT))
    return W, max(lowest, low + 30), "".join(o)


def people_sheet():
    names = {"CUT": "cutting", "WELD": "welding", "SEAT": "seats", "COAT": "coating", "FIT": "assembly", "TEST": "water test", "CHECK": "inspection", "WOOD": "wooden boats"}
    return kit.people_sheet(co, pe, {None: "#66736d", co.MEDFORD: FIR, co.PORTLAND: "#235a78"}, {None: co.HQ, **{p[0]: p[2] for p in co.PLANTS}}, names,
                            "Nobody checks a boat they welded, fitted or built of wood. That is why several people are trained for more than one Erg.")


def trade_sheet(y):
    bought = y.ask("SELECT s.NAME, s.CITY, s.STATE, SUM(l.AMOUNT) FROM BILL_LINES l JOIN BILLS b USING (BILL) JOIN SUPPLIERS s USING (SUPPLIER) GROUP BY s.SUPPLIER ORDER BY 4 DESC")
    lines = ("INVOICES i JOIN ORDERS o USING (SALESORDER) JOIN (SELECT SALESORDER, SUM(QTY * PRICE) GOODS FROM ORDER_LINES GROUP BY 1) l "
             "USING (SALESORDER)")
    sold = y.ask("SELECT t.CHANNEL, c.KIND, COUNT(DISTINCT c.CUSTOMER), SUM(l.GOODS + o.SHIPPING) FROM " + lines
                 + " JOIN OUTLETS t USING (OUTLET) JOIN CUSTOMERS c USING (CUSTOMER) GROUP BY 1, 2 ORDER BY 1, 4 DESC")
    whole = -y.ask("SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT IN ('400000', '401000')")[0][0]
    if abs(sum(r[3] for r in sold) - whole) > .01:
        raise Problem("the sales by channel do not add up to the sales in the books")
    makes = {n: set() for n, *_ in bought}
    good = {"ALUMINUM": "aluminum", "WELDING": "welding supplies", "SEATING": "seat parts", "FASTENER": "fasteners", "FITTINGS": "fittings", "WOOD": "wood, epoxy and paint",
            "OPTIONS": "options", "GEAR": "gear", "MOTORS": "outboard motors", "TRAILERS": "trailers"}
    for _k, fam, _u, _w, _n, sup, *_ in co.BOUGHT.values():
        makes[co.SUPPLIERS[sup][0]].add(good[fam])
    group = {"GUIDE": "river guides", "FAMILY": "families and anglers", "WEB": "online buyers", "COUNTER": "", "MARINA": "marinas and boat dealers",
             "SHOP": "fly and tackle shops", "CAMP": "camp and resort stores"}
    left = [(f"{name}, {city} {st}", ", ".join(sorted(makes[name])).capitalize(), amount) for name, city, st, amount in bought]
    inside = (f"{co.HQ}: the office", "Medford: drift, lake and wooden boats", "Portland: bay skiffs and jet sleds",
              f"{sum(1 for p in pe.PEOPLE.values())} people, {y.rows['ERGS']} Ergs")
    right = []
    for code, name in co.CHANNELS.items():
        rows = [r for r in sold if r[0] == code]
        parts = [f"{r[2]} {group[r[1]]}: {money(r[3])}" if r[1] != "COUNTER" else f"Walk-in buyers at the two counters: {money(r[3])}" for r in rows]
        if code == "ONLINE":
            parts = [f"{rows[0][2]} buyers, gear only"]
        right.append((name, parts, sum(r[3] for r in rows)))
    return kit.trade_sheet(co.COMPANY, inside, left, right, f"Bands are drawn to scale, from the invoices of {YEAR}, without sales tax. The gap between the two sides is not profit: pay, rent, equipment and taxes come out of it.")


FONTS = """@font-face{font-family:"National Park";font-weight:400;src:url("../catalog/fonts/national-park-latin-400-normal.woff2") format("woff2")}
@font-face{font-family:"National Park";font-weight:600;src:url("../catalog/fonts/national-park-latin-600-normal.woff2") format("woff2")}
@font-face{font-family:"National Park";font-weight:800;src:url("../catalog/fonts/national-park-latin-800-normal.woff2") format("woff2")}"""
SET = kit.Drawings(
    co.COMPANY, T, HOME / "y2025" / "sqlite" / "s4style_erp.sqlite", HOME / "diagrams" / "index.html", YEAR, 3, AREAS, HEART, EVERYDAY, FOLLOWED, "scripts/orf_diagrams.py",
    {"name": "Oregon Rain Forest",
     "about": "A set of {total} drawing sheets for Oregon Rain Forest LLC, a fictional boat builder used for teaching ERP. It has the company structure, an organization chart, a money flow between suppliers and customers, and entity relationship diagrams (ERD) of all {tables} database tables in crow's foot notation. Each sheet can be opened at full size.",
     "intro": "The company on three sheets, then all {tables} of its tables: {rows} rows for {year}, joined by {links} links. Everything is drawn from the company's own files, and every link was checked in every row that uses it.",
     "heart": "The tables an order touches on its way, from the parts we buy to the books. Only the fields that link them.",
     "credit": "Oregon Rain Forest, PSAP, and all their people, customers and suppliers are made up. Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE. Drawn by Claude (Anthropic) with scripts/orf_diagrams.py; the company, the Erg and the plain names are Derald's."},
    fonts=FONTS, family='"National Park","Segoe UI",sans-serif', extra_heart=("INVOICES",))


def own():
    return [("How the company is put together", f"One company, an office in {co.HQ}, a sales side, and two plants made of Ergs.", *company_sheet(SET)),
            ("Who works here, and who they answer to", f"The {len(pe.PEOPLE)} people of {YEAR}, and what each builder is trained to do.", *people_sheet()),
            ("Who we buy from and sell to", f"{NUMBERS[len(co.SUPPLIERS) - 1]} suppliers, three ways to sell, and the dollars of {YEAR}.", *trade_sheet(SET))]


if __name__ == "__main__":
    sys.exit(SET.main(__doc__, own))
