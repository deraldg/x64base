#!/usr/bin/env python3
"""Draw Long Tom Creamery as a set of sheets: the company, its people, its trade, one bad tub, and every table with its links.

    python -I ltc_diagrams.py                 write diagrams/index.html
    python -I ltc_diagrams.py --check         say if it is out of date, or if a link does not hold in the data
    python -I ltc_diagrams.py --single FILE   also write one HTML file with the fonts inside it
    python -I ltc_diagrams.py --pdf FILE      also print a PDF, one 11 by 17 inch sheet a page, with Chromium

The tables, fields and links come from ltc_schema.py, the company from ltc_company.py and ltc_people.py, and the counts and dollars from the year in y2025,
so run generate_ltc.py or ltc_x64base.py first. Only the places of the boxes are typed in here. A table that is new or renamed stops the script until it has a place.
"""
from __future__ import annotations

import sqlite3
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit import Problem, company_drawing as kit  # noqa: E402
from company_kit.company_drawing import BLUE, GRAY, NUMBERS, band, card, fork, money  # noqa: E402
from company_kit.table_drawing import FIR, INK, SOFT, line, rect, text  # noqa: E402
import ltc_company as co  # noqa: E402
import ltc_people as pe  # noqa: E402
import ltc_recall  # noqa: E402
from ltc_schema import T  # noqa: E402

HOME = Path(__file__).resolve().parents[1]
YEAR = 2025
TUB = "0000000749"          # the one in recall.dts
DAYS = "Monday Tuesday Wednesday Thursday Friday".split()

# title, what it shows, columns of tables from left to right
AREAS = [
    ("Company, plant and cost centers", "One company with one plant. Each part of it that costs money has its own cost center.",
     [["COMPANY", "PLANTS"], ["PLACES", "COSTCENTERS"], ["EQUIPMENT"]]),
    ("Customers, prices and standing orders", "A store tells us once what it sells in a usual week. That is its standing order, and each week's order is made from it.",
     [["SALESTAX", "CUSTOMERS"], ["STANDING_ORDERS", "OUTLETS", "CHANNELS"], ["STANDING_LINES", "PRICES"]]),
    ("Parts, batches and tests", "Everything we buy, make or sell is a part. Whatever comes in or is made together is a batch, with a last good day and a lab test.",
     [["PARTS", "BATCHES"], ["STOCK", "TESTS"], ["MOVES"]]),
    ("Making it", "A BOM is the recipe for one tub, step by step, from Erg to Erg. A run is one vat that follows it, and whey also comes out.",
     [["RUN_PARTS", "RUN_STEPS"], ["RUNS", "BOMS", "ALSO_MADE"], ["BOM_LINES", "BOM_STEPS", "ERGS"]]),
    ("Forecasts", "Empty at the creamery: the milk decides how much is made. The company kit has them for companies that plan ahead.",
     [["FORECASTS"], ["FORECAST_LINES"]]),
    ("Buying", "A farm or a supplier has an offer, the offer becomes a purchase, the purchase becomes moves into the tank or onto the shelf, and a bill follows.",
     [["OFFERS", "PURCH_LINES"], ["SUPPLIERS", "PURCHASES"], ["BILLS", "BILL_LINES"]]),
    ("Orders, invoices and credits", "The truck leaves, one invoice bills the whole order, and a store that finds old tubs gets a credit off a bill it has not paid.",
     [["ORDERS"], ["ORDER_LINES", "INVOICES"], ["CREDITS", "CREDIT_LINES"]]),
    ("The books", "Every event with a dollar in it becomes one journal entry with two or more lines.",
     [["ACCOUNTS"], ["ENTRY_LINES"], ["ENTRIES"]]),
    ("People and pay", "Hours become pay slips. Two tables are private: only the person, the bookkeeper and the general manager see them.",
     [["PAYRUNS", "PAYLINES", "PAYRULES"], ["PEOPLE", "PAYRATES"], ["RUN_CREW", "SKILLS", "TIMECARDS"]]),
]
# The heart of the data: from a farm's milk to a store's bill, by everyday names, and only the fields that link them.
HEART = [["SUPPLIERS", "PURCHASES", "PURCH_LINES", "BOMS", "BOM_LINES"], ["PARTS", "STOCK", "BOM_STEPS", "ERGS"], ["BATCHES", "MOVES", "RUNS", "TESTS"],
         ["CUSTOMERS", "STANDING_ORDERS", "ORDERS", "ORDER_LINES"], ["INVOICES", "CREDITS", "CREDIT_LINES"], ["ENTRIES", "ENTRY_LINES", "ACCOUNTS"]]
EVERYDAY = {"SUPPLIERS": "Farms and suppliers", "PURCHASES": "Purchases", "PURCH_LINES": "Purchase lines", "PARTS": "Parts", "STOCK": "Stock", "BOMS": "Recipes (BOMs)",
            "BOM_LINES": "Recipe lines", "BOM_STEPS": "Recipe steps", "ERGS": "Ergs", "BATCHES": "Batches", "TESTS": "Lab tests", "MOVES": "Stock moves", "RUNS": "Vats (runs)",
            "CUSTOMERS": "Customers", "STANDING_ORDERS": "Standing orders", "ORDERS": "Sales orders", "ORDER_LINES": "Order lines", "INVOICES": "Invoices",
            "CREDITS": "Credits", "CREDIT_LINES": "Credit lines", "ENTRIES": "Book entries", "ENTRY_LINES": "Entry lines", "ACCOUNTS": "Accounts"}
# Links that the data follows and the schema does not declare. Each is checked against the year.
FOLLOWED = [("MOVES", ("PLANT", "PLACE"), "PLACES", ("PLANT", "PLACE")), ("INVOICES", ("INVOICE",), "ENTRIES", ("ENTRY",)),
            ("RUN_PARTS", ("RUN", "STEP"), "RUN_STEPS", ("RUN", "STEP"))]
# Links that the kit's tables have and nothing at the creamery uses.
UNUSED = [("ORDER_LINES", ("FOR_LINE", "SALESORDER")), ("FORECAST_LINES", ("FORECAST",)), ("FORECAST_LINES", ("PART", "PLANT")), ("RUNS", ("SALESORDER", "ORDERLINE"))]


def short(name):
    """Plain whole-milk yogurt, organic, 32 oz -> Plain yogurt"""
    first = name.split(",")[0]
    return first.replace(" whole-milk", "").replace(" organic", "")


def company_sheet(y):
    made = dict(y.ask("SELECT PART, SUM(QTY) FROM MOVES WHERE KIND = 'BUILT' GROUP BY PART"))
    milk = y.ask("SELECT s.NAME, s.CITY, SUM(m.QTY) FROM MOVES m JOIN PURCHASES p USING (PURCHASE) JOIN SUPPLIERS s USING (SUPPLIER) WHERE m.PART = ? AND m.KIND = 'BOUGHT' "
                 "GROUP BY s.SUPPLIER ORDER BY 3 DESC", co.MILK)
    ergs = y.ask("SELECT NAME, SPOTS, SKILL FROM ERGS")
    centers = [c[0] for c in co.COST_CENTERS]
    W, o, wide_col, gap, x0, top = 1840, [], 400, 30, 75, 380
    col = [x0 + i * (wide_col + gap) for i in range(4)]
    s, h = card(W / 2 - 230, 160, 460, co.COMPANY, ["Makes organic yogurt and an aged cheese, and brings them to stores once a week", f"One set of books, in {y.ask('SELECT MONEY FROM COMPANY')[0][0]}"],
                sub=f"{co.HQ}, Oregon, by the Long Tom River")
    o += [fork(W / 2, 160 + h, [c + wide_col / 2 for c in col], top), s]
    owner = next(p for p in pe.PEOPLE.values() if p[5] is None)
    s, _ = card(75, 160, 330, "The owner", [f"{owner[0]} put in {money(co.OWNERS_PUT_IN)} (our estimate)"], GRAY)
    o += [line([(405, 190), (W / 2 - 230, 190)], GRAY, 2), s]
    s, _ = card(W - 405, 160, 330, "PSAP", [f"Runs the ERP system for {money(co.ERP_FEE)} a month", "A separate company, also fictional"], GRAY, sub="Eugene, Oregon")
    o += [line([(W / 2 + 230, 190), (W - 405, 190)], GRAY, 2, ' stroke-dasharray="7 5"'), s]

    def column(x, title, sub, rows, cards):
        s, h = card(x, top, wide_col, title, rows, sub=sub)
        o.append(s)
        foot, yy = h, top + h + 34
        for name, more in cards:
            s, h = card(x + 24, yy, wide_col - 24, name, more, BLUE)
            o.extend([line([(x + 8, top + foot), (x + 8, yy + 18), (x + 24, yy + 18)], FIR, 2), s])
            yy += h + 16
        return yy
    pickups = sorted({d for d, *_ in co.PICKUPS})
    office = [p for p in pe.PEOPLE.values() if p[2] == "OFFICE"]
    towns = {}
    for who, (day, goods) in co.STANDING.items():
        if co.WHEY not in goods:
            towns.setdefault(day, set()).add(co.TRADE_BUYERS[who][1])
    low = [
        column(col[0], "The office", "Runs the company, buys and bills", [f"{len(office)} people"], [(p[1], [p[0]]) for p in office]),
        column(col[1], "Milk comes in", f"{NUMBERS[len(milk) - 1]} farms, " + " and ".join([", ".join(DAYS[d] for d in pickups[:-1]), DAYS[pickups[-1]]]),
               [f"{sum(m[2] for m in milk):,.0f} pounds in {YEAR}, whether or not anyone ordered"], [(f"{n}, {city}", [f"{q:,.0f} pounds"]) for n, city, q in milk]),
        column(col[2], co.PLANTS[0][1], f"{NUMBERS[len(ergs) - 1]} Ergs, and a lab outside", [f"{short(co.MADE[m][2])}: {made[m]:,.0f}" for m in co.MAKES],
               [(n, [f"{skill}" + (f", {spots} at once" if spots > 1 else "")]) for n, spots, skill in ergs]),
        column(col[3], "The truck goes out", "One truck, five days a week", [f"{len(co.TRADE_BUYERS) - 1} stores, cafes and school kitchens", "A pig farm fetches the whey on Fridays"],
               [(DAYS[d], [", ".join(sorted(t))]) for d, t in sorted(towns.items())])]
    y0 = max(low) + 24
    o.append(text(x0, y0, f"Each part of it that costs money is a cost center: {', '.join(c.lower() for c in centers)}. An Erg is a place where a crew turns inputs into an output.", 14, SOFT))
    return W, y0 + 14, "".join(o)


def people_sheet():
    names = {"MAKE": "the vats", "FILL": "filling", "PACK": "packing", "CHECK": "quality checks"}
    return kit.people_sheet(co, pe, {None: GRAY, co.PLANT: FIR}, {None: "Office", co.PLANT: "Creamery and truck"}, names,
                            "Nobody checks a batch they made in the vat. That is why several people are trained for more than one Erg. All of them are made up, and based on no one.")


def trade_sheet(y):
    bought = y.ask("SELECT s.SUPPLIER, s.NAME, s.CITY, s.STATE, SUM(l.AMOUNT) FROM BILL_LINES l JOIN BILLS b USING (BILL) JOIN SUPPLIERS s USING (SUPPLIER) GROUP BY s.SUPPLIER ORDER BY 5 DESC")
    sold = y.ask("SELECT c.KIND, COUNT(DISTINCT c.CUSTOMER), SUM(l.GOODS) FROM INVOICES i JOIN ORDERS o USING (SALESORDER) JOIN CUSTOMERS c USING (CUSTOMER) JOIN "
                 "(SELECT m.SALESORDER, SUM(-m.QTY * l.PRICE) GOODS FROM MOVES m JOIN ORDER_LINES l ON l.SALESORDER = m.SALESORDER AND l.LINE = m.ORDERLINE WHERE m.KIND = 'SHIPPED' GROUP BY 1) l "
                 "USING (SALESORDER) GROUP BY 1 ORDER BY 3 DESC")
    booked = -y.ask("SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT IN ('400000', '401000') AND ENTRY IN (SELECT INVOICE FROM INVOICES)")[0][0]
    if abs(sum(r[2] for r in sold) - booked) > 1:
        raise Problem(f"the sales by kind of customer, {sum(r[2] for r in sold):.2f}, are not the sales in the books, {booked:.2f}")
    good = {"MILK": "organic milk", "CULTURE": "cultures and rennet", "PACKING": "tubs, cups, lids and wrap"}
    sells = {}
    for key, part in y.ask("SELECT DISTINCT p.SUPPLIER, l.PART FROM PURCH_LINES l JOIN PURCHASES p USING (PURCHASE)"):
        sells.setdefault(key, set()).add(good.get(co.BOUGHT[part][1]) or ("honey" if part == co.HONEY else "organic blueberries"))
    kinds = {"GROCER": ("Grocers", "stores"), "COOP": ("Food co-ops", "co-ops"), "SCHOOL": ("School kitchens", "kitchens"), "CAFE": ("Cafes", "cafes"), "FARM": ("The pig farm", "farm, for the whey")}
    left = [(f"{name}, {city} {st}", ", ".join(sorted(sells[key])).capitalize(), amount) for key, name, city, st, amount in bought]
    right = [(kinds[k][0], [f"{n} {kinds[k][1]}"], amount) for k, n, amount in sold]
    inside = (f"{co.HQ}, Oregon", f"{len(pe.PEOPLE)} people, {y.rows['ERGS']} Ergs, one truck", "Four yogurts, one cheese", "and the whey that is left")
    return kit.trade_sheet(co.COMPANY, inside, left, right, f"Bands are drawn to scale, from the bills and invoices of {YEAR}, before credits for old tubs. The gap between the two sides is not profit: pay, rent, power, equipment and taxes come out of it.")


def recall_sheet(y):
    """One tub, back to its milk and on to every store: bands as wide as the number of tubs."""
    y.db.row_factory = sqlite3.Row
    answers = ltc_recall.Year(y.db).recall(TUB)
    y.db.row_factory = None
    [(tub, day, good)], milk, batches, stores = answers[:4]
    W, o, top = 1840, [], 250
    x1, x2, x3, x4 = 75, 560, 1010, 1330
    whey = {b[0] for b in batches if b[1] == co.BYPRODUCTS[co.WHEY][4]}       # counted in pounds, so its band is a thin one and not to scale
    totals = {}
    for _c, name, city, _what, batch, _day, n in stores:
        totals.setdefault((name, city), {}).setdefault(batch, 0)
        totals[name, city][batch] += n
    order = sorted(totals, key=lambda k: (bool(whey & set(totals[k])), -sum(totals[k].values())))
    sent = sum(b[6] for b in batches if b[0] not in whey)
    scale = 560 / sent

    def thick(batch, n):
        return 16 if batch in whey else n * scale
    tint = dict(zip([b[0] for b in batches], (FIR, "#7a2252", "#8a5600", "#1c5c4a", BLUE, GRAY)))
    boxes = [max(thick(b[0], b[6]) if b[6] else 0, 82) for b in batches]
    ends = [max(sum(thick(b, n) for b, n in totals[k].items()), 24) for k in order]
    height = max(sum(boxes) + 24 * (len(boxes) - 1), sum(ends) + 14 * (len(ends) - 1))
    for x, words in ((x1, "The milk in it"), (x2, "Everything made from that milk"), (x4, "Everyone to call")):
        o.append(text(x, top - 34, words, 19, FIR, 800))
    # the batches, each as high as what was sent of it
    room, at, yy, out = (height - sum(boxes)) / max(len(boxes) - 1, 1), {}, top, {}
    for (b, name, made, _use, result, filled, gone, thrown, here), h in zip(batches, boxes):
        at[b], out[b] = (yy, h), yy + (h - thick(b, gone)) / 2 if gone else yy
        o.append(rect(x2, yy, x3 - x2, h, tint[b]))
        mid, unit = yy + h / 2, " pounds" if b in whey else ""
        tested = "Not tested" if result in (None, "", "NONE") else f"The lab: {str(result).lower()}"
        o += [text(x2 + 16, mid - 16, f"Batch {int(b)}: {short(name).lower()}", 17, "#fff", 800), text(x2 + 16, mid + 6, f"Made {filled:,.0f}{unit} on {made}, sent {gone:,.0f}", 13.5, "#fff"),
              text(x2 + 16, mid + 26, ("Here is the tub we started from" if b == tub else tested) + (f". {here:,.0f} still here" if here else "") + (f". {thrown:,.0f} thrown out" if thrown else ""), 13.5, "#fff")]
        yy += h + room
    # the milk, with a line to each batch that has some of it
    used = y.ask("SELECT DISTINCT u.BATCH, b.BATCH FROM MOVES u JOIN MOVES b ON b.RUN = u.RUN AND b.KIND = 'BUILT' WHERE u.KIND = 'USED' AND u.BATCH IN (%s)" % ", ".join("?" * len(milk)), *[m[0] for m in milk])
    each = min(150, height / len(milk))
    y0 = top + (height - each * len(milk)) / 2
    for i, (m, came, farm, pounds, _here) in enumerate(milk):
        s, h = card(x1, y0 + i * each, 330, farm or "Here on opening day", [f"Milk batch {int(m)}: {pounds:,.0f} pounds, {came}"], GRAY)
        for n, (_m, b) in enumerate(sorted(u for u in used if u[0] == m and u[1] in at)):
            ya, yb = y0 + i * each + 22 + 12 * n, at[b][0] + 20 + 14 * i
            o.append(f'<path d="M405 {ya:g}C480 {ya:g} 480 {yb:g} {x2} {yb:g}" fill="none" stroke="{tint[b]}" stroke-width="2.5"/>')
        o.append(s)
    # the stores
    yy, room = top, (height - sum(ends)) / max(len(ends) - 1, 1)
    for key, h in zip(order, ends):
        own = {b: thick(b, n) for b, n in sorted(totals[key].items())}
        ys = yy + (h - sum(own.values())) / 2
        for b, wide in own.items():
            o += [band(x3, out[b], x4 - 24, ys, wide, tint[b]), rect(x4 - 24, ys, 12, max(wide, 1.5), tint[b])]
            out[b] += wide
            ys += wide
        o += [text(x4, yy + h / 2 + 5, f"{key[0]}, {key[1]}", 15, INK, 600),
              text(W - 60, yy + h / 2 + 5, f"{sum(totals[key].values()):,.0f}" + (" pounds of whey" if whey & set(own) else ""), 15, INK, 800, "end")]
        yy += h + room
    low = top + height + 50
    o.append(text(x1, low, f"Somebody reads us the number {int(tub)} from a tub made on {day}, good until {good}. Nobody knows yet what is wrong, and it may be the milk. So everything made from that milk has to come back:", 14, SOFT))
    o.append(text(x1, low + 21, f"{len(batches)} batches, {sent:,.0f} tubs and cups, and {len(order)} customers. The bands of tubs and cups are drawn to scale; the whey is not. recall.dts asks x64base the same questions, and ltc_recall.py checks its answers.", 14, SOFT))
    return W, low + 34, "".join(o)


LETTERS = """@font-face{font-family:"Caprasimo";src:url("../catalog/fonts/caprasimo-latin.ttf") format("truetype")}
@font-face{font-family:"Hanken Grotesk";font-weight:300 800;src:url("../catalog/fonts/hanken-grotesk-latin.ttf") format("truetype")}
h1,h2,svg text[font-size="38"]{font-family:"Caprasimo","Cooper Black",serif!important;font-weight:400!important}"""
# the kit's colors, and the creamery's
COLORS = {"#17392f": "#2f3c8c", "#235a78": "#7a2252", "#66736d": "#6a708c", "#1d2925": "#20243c", "#51625b": "#565c78", "#b3beb9": "#cbd0de", "#b8430f": "#a34a00",
          "#c9d1cd": "#bfc9e2", "#e9efec": "#e9edf7", "#e4ebe8": "#e6eaf8", "#f6f8f7": "#fbfcfb"}
SET = kit.Drawings(
    co.COMPANY, T, HOME / "y2025" / "sqlite" / "s4style_erp.sqlite", HOME / "diagrams" / "index.html", YEAR, 4, AREAS, HEART, EVERYDAY, FOLLOWED, "scripts/ltc_diagrams.py",
    {"name": "Long Tom Creamery",
     "about": "A set of {total} drawing sheets for Long Tom Creamery, a fictional yogurt creamery used for teaching ERP. It has the company structure, an organization chart, a money flow between suppliers and customers, the recall of one bad tub, and entity relationship diagrams (ERD) of all {tables} database tables in crow's foot notation. Each sheet can be opened at full size.",
     "intro": "The company on three sheets, one bad tub on a fourth, then all {tables} of its tables: {rows} rows for {year}, joined by {links} links. Everything is drawn from the company's own files, and every link was checked in every row that uses it.",
     "heart": "The tables the milk touches on its way, from the farm to a store's bill and the books. Only the fields that link them.",
     "credit": "Long Tom Creamery, PSAP, and all their people, farms and stores are made up, and have nothing to do with any real creamery. Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE. Drawn by Claude (Anthropic) with scripts/ltc_diagrams.py; the company, its name, the Erg and the plain names are Derald's. Lettering: Caprasimo and Hanken Grotesk, SIL Open Font License."},
    colors=COLORS, fonts=LETTERS, family='"Hanken Grotesk","Segoe UI",sans-serif', extra_heart=("INVOICES",), unused=UNUSED)


def own():
    return [("How the creamery is put together", "Milk comes in on fixed days, a crew turns it into yogurt and cheese, and one truck takes it to the stores.", *company_sheet(SET)),
            ("Who works here, and who they answer to", f"The {len(pe.PEOPLE)} people of {YEAR}, and what each of them is trained to do.", *people_sheet()),
            ("Who we buy from and sell to", f"{NUMBERS[len(co.SUPPLIERS) - 1]} suppliers, five kinds of customers, and the dollars of {YEAR}.", *trade_sheet(SET)),
            ("One bad tub", "From the number on a tub back to its milk, and on to everyone who has something made from it.", *recall_sheet(SET))]


if __name__ == "__main__":
    sys.exit(SET.main(__doc__, own))
