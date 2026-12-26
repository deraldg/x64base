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

import argparse
import base64
import re
import sqlite3
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402
import orf_people as pe  # noqa: E402
from orf_drawing import (FIR, FLAG, G, INK, KINDS, LINE, PAPER, SOFT, Box, Problem, Router, esc, line, link_svg, place, rect, text,  # noqa: E402
                         up, wide, wrap)
from orf_schema import ORDER, T  # noqa: E402

HOME = Path(__file__).resolve().parents[1]
DB = HOME / "y2025" / "sqlite" / "s4style_erp.sqlite"
OUT = HOME / "diagrams" / "index.html"
YEAR = 2025
DATA_SHEET = 4              # the sheet with the heart of the data; the areas follow it

# title, what it shows, columns of tables from left to right
AREAS = [
    ("Company, plants and cost centers", "One company, one sales organization, two plants. Each Erg and each office team has its own cost center.",
     [["T001", "PLANTS"], ["TVKO", "CSKS", "PLACES"], ["TVTWT", "EQUIPMENT", "TVKBT"]]),
    ("Customers and suppliers", "A customer and a supplier are both business partners. What we agreed with each one hangs off it.",
     [["KNVV", "KNA1", "KNB1"], ["BUT000", "UKMBP_CMS_SGM"], ["LFB1", "LFA1", "LFM1"]]),
    ("Parts, stock and hull numbers", "Everything we buy, make or sell is a part. Every change on a shelf is a move.",
     [["PARTS", "STOCK"], ["OBJK", "MOVES"], ["SER05", "SER01"]]),
    ("Production", "A BOM says how one thing is made, step by step, from Erg to Erg. A run is one job that follows it.",
     [["RUN_PARTS", "RUN_STEPS"], ["RUNS", "BOMS"], ["BOM_LINES", "BOM_STEPS", "ERGS"]]),
    ("Buying", "From a request, to a purchase order, to goods on the shelf and the supplier's invoice.",
     [["EBAN", "EKKO"], ["EKPO", "EINA"], ["EKBE", "RSEG", "EKET"], ["RBKP", "EINE"]]),
    ("Sales, delivery and invoices", "One order line leads to a delivery line and then to an invoice line.",
     [["VBAK", "VBEP", "KONH"], ["VBAP", "VBFA", "KONP"], ["LIPS", "LIKP"], ["VBRP", "VBRK"]]),
    ("The books", "Every event with a dollar in it becomes one journal entry with two or more lines.",
     [["SKB1", "SKAT"], ["SKA1"], ["ACDOCA"], ["BKPF"]]),
    ("People and pay", "Hours become pay slips. Two tables are private: only the person, the controller and the general manager see them.",
     [["PAYRUNS", "PAYLINES", "PAYRULES"], ["PEOPLE", "PAYRATES"], ["RUN_CREW", "SKILLS", "TIMECARDS"]]),
]
# The heart of the data: the tables an order touches on its way, by their everyday names, and only the fields that link them.
HEART = [["LFA1", "EKKO", "EKPO", "BOMS", "BOM_LINES"], ["PARTS", "STOCK", "BOM_STEPS", "ERGS"], ["MOVES", "RUNS", "RUN_STEPS", "RUN_CREW"],
         ["KNA1", "VBAK", "VBAP", "PEOPLE"], ["LIKP", "LIPS", "VBRP", "VBRK"], ["BKPF", "ACDOCA", "SKA1"]]
EVERYDAY = {"LFA1": "Suppliers", "EKKO": "Purchase orders", "EKPO": "Purchase lines", "PARTS": "Parts", "STOCK": "Stock", "BOMS": "BOMs",
            "BOM_LINES": "BOM lines", "BOM_STEPS": "BOM steps", "ERGS": "Ergs", "MOVES": "Stock moves", "RUNS": "Runs",
            "RUN_STEPS": "Run steps", "RUN_CREW": "Who did it", "KNA1": "Customers", "VBAK": "Sales orders", "VBAP": "Order lines",
            "PEOPLE": "People", "LIKP": "Deliveries", "LIPS": "Delivery lines", "VBRK": "Invoices", "VBRP": "Invoice lines",
            "BKPF": "Journal entries", "ACDOCA": "Journal lines", "SKA1": "Accounts"}

# Links that the data follows and the schema does not declare. Each is checked against the year; the last item limits it to some rows.
FOLLOWED = [(t, tuple(a.split()), p, tuple(b.split()), *w) for t, a, p, b, *w in [
    ("ERGS", "COSTCENTER", "CSKS", "KOSTL"), ("PEOPLE", "COSTCENTER", "CSKS", "KOSTL"), ("EQUIPMENT", "COSTCENTER", "CSKS", "KOSTL"),
    ("ACDOCA", "RCNTR", "CSKS", "KOSTL"), ("PEOPLE", "PLANT", "PLANTS", "PLANT"), ("EINE", "WERKS", "PLANTS", "PLANT"),
    ("EBAN", "WERKS", "PLANTS", "PLANT"), ("EKPO", "WERKS", "PLANTS", "PLANT"), ("LIPS", "WERKS", "PLANTS", "PLANT"),
    ("ACDOCA", "WERKS", "PLANTS", "PLANT"), ("SER05", "PPWERK", "PLANTS", "PLANT"), ("MOVES", "PLANT PLACE", "PLACES", "PLANT PLACE"),
    ("KNVV", "VTWEG", "TVTWT", "VTWEG"), ("VBAK", "VTWEG", "TVTWT", "VTWEG"), ("VBAK", "VKBUR", "TVKBT", "VKBUR"),
    ("LIPS", "MATNR", "PARTS", "PART"), ("VBRP", "MATNR", "PARTS", "PART"), ("RSEG", "MATNR", "PARTS", "PART"), ("ACDOCA", "MATNR", "PARTS", "PART"),
    ("MOVES", "SUPPLIER", "LFA1", "LIFNR"), ("MOVES", "CUSTOMER", "KNA1", "KUNNR"), ("ACDOCA", "KUNNR", "KNA1", "KUNNR"),
    ("ACDOCA", "LIFNR", "LFA1", "LIFNR"), ("ACDOCA", "AUFNR", "RUNS", "RUN"), ("ACDOCA", "EBELN EBELP", "EKPO", "EBELN EBELP"),
    ("ACDOCA", "KDAUF", "VBAK", "VBELN"), ("VBRK", "BELNR", "BKPF", "BELNR"), ("RBKP", "BUKRS", "T001", "BUKRS"), ("VBRK", "BUKRS", "T001", "BUKRS"),
    ("SKB1", "SAKNR", "SKA1", "SAKNR"), ("EKPO", "BANFN BNFPO", "EBAN", "BANFN BNFPO"), ("EBAN", "EBELN EBELP", "EKPO", "EBELN EBELP"),
    ("VBAP", "VBELN UEPOS", "VBAP", "VBELN POSNR"),
    ("RUN_PARTS", "RUN STEP", "RUN_STEPS", "RUN STEP"), ("OBJK", "OBKNR", "SER05", "OBKNR", "TASER = 'SER05'"),
    ("OBJK", "OBKNR", "SER01", "OBKNR", "TASER = 'SER01'"), ("VBFA", "VBELV POSNV", "VBAP", "VBELN POSNR", "VBTYP_V = 'C'"),
    ("VBFA", "VBELV POSNV", "LIPS", "VBELN POSNR", "VBTYP_V = 'J'"),
]]


def links():
    """Every link: (table, fields, table it points to, its key, declared?)."""
    out = [(t, tuple(a), p, tuple(b), True) for t in ORDER for a, p, b in T[t]["fks"]]
    return out + [(*f[:4], False) for f in FOLLOWED]


SHEET_OF = {t: DATA_SHEET + 1 + i for i, (_n, _s, cols) in enumerate(AREAS) for c in cols for t in c}


class Year:
    """The generated year, read only."""

    def __init__(self):
        if not DB.exists():
            raise Problem(f"{DB} is missing: run generate_orf.py first")
        self.db = sqlite3.connect(DB.as_uri() + "?mode=ro", uri=True)
        self.rows = {t: self.ask(f'SELECT COUNT(*) FROM "{t}"')[0][0] for t in ORDER}

    def ask(self, sql, *args):
        return self.db.execute(sql, args).fetchall()

    def broken(self):
        """Tables without one place on the sheets, and links that point at nothing."""
        placed = [t for _n, _s, cols in AREAS for c in cols for t in c]
        bad = [f"{t} is not on exactly one sheet: give it a place in AREAS" for t in ORDER if placed.count(t) != 1]
        bad += [f"{t} is on a sheet but not in the schema" for t in {*placed, *EVERYDAY} - set(ORDER)]
        if bad:
            return bad
        for t, a, p, b, *where in [(*x[:4],) for x in links() if x[4]] + FOLLOWED:
            some = " AND ".join([f"c.\"{f}\" IS NOT NULL AND c.\"{f}\" <> ''" for f in a] + [f"c.{w}" for w in where])
            same = " AND ".join(f'p."{y}" = c."{x}"' for x, y in zip(a, b))
            n, lost = self.ask(f'SELECT COUNT(*), SUM(NOT EXISTS (SELECT 1 FROM "{p}" p WHERE {same})) FROM "{t}" c WHERE {some}')[0]
            if not n or lost:
                bad.append(f"{t} ({', '.join(a)}) -> {p}: {lost or 0} of {n} rows point at nothing" + ("" if n else "; no row uses it"))
        return bad


def money(x):
    return f"${x:,.0f}"


def count(n):
    return f"{n:,} row" + ("" if n == 1 else "s")


# ---- the tables

def in_heart(x):
    """The declared links between the tables of HEART, and the one that takes an invoice to the books."""
    return x[0] in EVERYDAY and x[2] in EVERYDAY and (x[4] or x[0] == "VBRK")


def table_box(t, y, on_sheet, full):
    held = {}
    mine = [x for x in links() if x[0] == t and (full or in_heart(x))]
    for _t, a, p, _b, _d in mine:
        held.setdefault(a[0], []).append(p)
    linked = {f for x in mine for f in x[1]}
    rows = []
    for name, typ, _null, desc in T[t]["cols"]:
        if not full and name not in T[t]["pk"] and name not in linked:
            continue
        away = [] if not full else [p for p in held.get(name, []) if p not in on_sheet]
        note = "to " + ", ".join(f"{p} ({SHEET_OF[p]})" for p in away) if away else ""
        rows.append((name, typ if full else "", desc if full else "", name in T[t]["pk"], name in linked, note))
    foot = []
    if full:
        users = {}
        for x in links():
            if x[2] == t and x[0] not in on_sheet:
                users.setdefault(SHEET_OF[x[0]], set()).add(x[0])
        if users:
            foot = ["Used by " + "; ".join(f"{', '.join(sorted(v))} ({k})" for k, v in sorted(users.items()))]
    title = T[t]["desc"].replace("PRIVATE: ", "")
    title = title[0].upper() + title[1:]
    if not full:
        return Box(t, t, T[t]["kind"], rows, count(y.rows[t]))
    return Box(t, title, T[t]["kind"], rows, count(y.rows[t]), foot, T[t]["desc"].startswith("PRIVATE"))


def data_sheet(y, columns, full=True):
    here = {t for c in columns for t in c}
    boxes = {t: table_box(t, y, here, full) for c in columns for t in c}
    top = 190
    if not full:
        for t, b in boxes.items():
            b.name, b.title = EVERYDAY[t], t
            b.w = up(max(210, wide(b.name, 19) + wide(b.count, 12) + 50))
    w, bottom = place(columns, boxes, top)
    edges = [(t, a, p, b, d) for t, a, p, b, d in links() if t in here and p in here]
    if not full:
        edges = [e for e in edges if in_heart((*e,))]
    router = Router(boxes, w, bottom + 60, top - 40)
    nulls = {t: {c[0] for c in T[t]["cols"] if c[2]} for t in here}
    drawn = []

    def far(e):
        a, b = boxes[e[0]], boxes[e[2]]
        return abs(a.x - b.x) + abs(a.y - b.y), e[0], e[1]
    for t, a, p, b, declared in sorted(edges, key=far):
        way = router.route(boxes[t], (boxes[t].y + boxes[t].at[a[-1] if t == p else a[0]]) // G,
                           boxes[p], (boxes[p].y + boxes[p].at.get(b[0], 60)) // G)
        drawn.append(link_svg(*way, set(a) == set(T[t]["pk"]), any(f in nulls[t] for f in a), declared))
    return w, bottom + 40, "".join(drawn) + "".join(b.svg() for b in boxes.values()), len(edges)


def key_svg(x, y, dashed=True):
    """How to read the lines, in one row."""
    o = []
    for kind, (color, words) in KINDS.items():
        o += [rect(x, y - 11, 14, 14, color), text(x + 21, y + 1, words, 13, SOFT)]
        x += 44 + wide(words, 13)
    o.append(link_svg([(x, y - 4), (x + 90, y - 4)], 1, -1, False, False, True))
    o.append(text(x + 102, y + 1, "Many rows here, none or more, belong to exactly one there", 13, SOFT))
    x += 125 + wide("Many rows here, none or more, belong to exactly one there", 13)
    if dashed:
        o.append(line([(x, y - 4), (x + 50, y - 4)], INK, 1.5, ' stroke-dasharray="7 5"'))
        o.append(text(x + 60, y + 1, "Followed by the data, not declared", 13, SOFT))
        x += 60 + wide("Followed by the data, not declared", 13)
    return "".join(o), x


# ---- the company

def card(x, y, w, title, rows, color=FIR, dashed=False, sub="", h=0):
    """A box with a heading and lines of text. A line that starts with * is bold."""
    head = 52 if sub else 36
    lines = [(bit, r.startswith("*")) for r in rows for bit in wrap(r.lstrip("*"), int((w - 24) / 6.7))]
    h = max(h, head + (14 + 19 * len(lines) if lines else 0))
    dash = ' stroke-width="1.5"' + (' stroke-dasharray="7 5"' if dashed else "")
    o = [rect(x + 4, y + 5, w, h, "#c9d1cd") if not dashed else "", rect(x, y, w, h, "#fff" if not dashed else PAPER, color, dash)]
    o.append(rect(x, y, w, head, color) if not dashed else "")
    ink = "#fff" if not dashed else color
    o.append(text(x + 12, y + 24, title, 17, ink, 800))
    if sub:
        o.append(text(x + 12, y + 42, sub, 13, "#e4ebe8" if not dashed else SOFT))
    for i, (s, bold) in enumerate(lines):
        o.append(text(x + 12, y + head + 21 + 19 * i, s, 13.5, INK, 600 if bold else 400))
    return "".join(o), h


def fork(x, y, xs, to, color=FIR):
    """A line down from (x, y) that branches to each of xs at height `to`."""
    mid = (y + to) / 2
    return line([(x, y), (x, mid)], color, 2) + line([(min([x, *xs]), mid), (max([x, *xs]), mid)], color, 2) + "".join(
        line([(a, mid), (a, to)], color, 2) for a in xs)


def company_sheet(y):
    built = dict(y.ask("SELECT b.PART, SUM(r.QTY) FROM RUNS r JOIN BOMS b ON b.BOM = r.BOM GROUP BY b.PART"))
    ergs = y.ask("SELECT ERG, NAME, PLANT, SPOTS, SKILL FROM ERGS ORDER BY COSTCENTER")
    places = y.ask("SELECT PLANT, NAME FROM PLACES ORDER BY PLANT, PLACE")
    centers = [c[0] for c in co.COST_CENTERS]
    W, o = 1840, []
    wide_col, gap, x0 = 400, 30, 75
    col = [x0 + i * (wide_col + gap) for i in range(4)]
    mids = [c + wide_col / 2 for c in col]
    s, h = card(W / 2 - 230, 160, 460, co.COMPANY, ["Builds small specialty boats for Oregon's rivers, lakes, bays and ocean",
                f"One set of books, code {y.ask('SELECT BUKRS FROM T001')[0][0]}, in US dollars"], sub=f"{co.HQ}, Oregon")
    o.append(fork(W / 2, 160 + h, mids, 380))
    o.append(s)
    s, _ = card(75, 160, 330, "The owners", [f"Put in {money(co.OWNERS_PUT_IN)} (our estimate)"], "#66736d")
    o += [line([(405, 190), (W / 2 - 230, 190)], "#66736d", 2), s]
    s, _ = card(W - 405, 160, 330, "PSAP", [f"Runs the ERP system for {money(co.ERP_FEE)} a month", "A separate company, also fictional"], "#66736d",
                sub="Eugene, Oregon")
    o += [line([(W / 2 + 230, 190), (W - 405, 190)], "#66736d", 2, ' stroke-dasharray="7 5"'), s]
    top = 380
    office = [p for p in pe.PEOPLE.values() if p[2] == "OFFICE"]
    s, h = card(col[0], top, wide_col, f"{co.HQ} office", [f"{len(office)} people. The plan is an office of 7"], sub="Runs the company")
    o.append(s)
    foot, yy = h, top + h + 34
    for name in centers[:4]:
        lead = next(p for p in office if centers[p[4]] == name)
        s, h = card(col[0] + 24, yy, wide_col - 24, name, [f"{lead[1]}: {lead[0]}"], "#235a78")
        o += [line([(col[0] + 8, top + foot), (col[0] + 8, yy + 18), (col[0] + 24, yy + 18)], FIR, 2), s]
        yy += h + 16
    s, h = card(col[1], top, wide_col, "Boat sales", ["Three channels, six places to buy"], sub=f"Sales organization {y.ask('SELECT VKORG FROM TVKO')[0][0]}")
    o.append(s)
    foot, yy = h, top + h + 34
    where = {"10": [co.MEDFORD_COUNTER, co.PORTLAND_COUNTER, co.BEND, co.SHOWS], "20": [co.WEB], "30": [co.TRADE_DESK]}
    who = {"10": "Families, anglers and river guides", "20": "Anyone, gear only", "30": "Marinas, tackle shops, guides, camps"}
    assert sorted(sum(where.values(), [])) == sorted(co.OFFICES)
    for code, name in co.CHANNELS.items():
        s, h = card(col[1] + 24, yy, wide_col - 24, name, [who[code]] + (["*" + ", ".join(co.OFFICES[w] for w in where[code])] if code != "20" else []), "#235a78")
        o += [line([(col[1] + 8, top + foot), (col[1] + 8, yy + 18), (col[1] + 24, yy + 18)], FIR, 2), s]
        yy += h + 16
    for i, (plant, pname, _town, _st) in enumerate(co.PLANTS, 2):
        boats = [(co.MADE[m][2].split(",")[0], built[m]) for m in co.BOATS if co.MADE_AT[m] == [plant]]
        total = {}
        for b, n in boats:
            total[b] = total.get(b, 0) + n
        s, h = card(col[i], top, wide_col, pname, [f"{b[0].upper() + b[1:]}s built in {YEAR}: {int(n)}" for b, n in total.items()]
                    + ["Stock is kept in: " + "; ".join(n for p, n in places if p == plant)], sub=f"Plant {plant}")
        o.append(s)
        foot, yy = h, top + h + 34
        for erg, name, _p, spots, skill in [e for e in ergs if e[2] == plant]:
            s, h = card(col[i] + 24, yy, wide_col - 24, name.rsplit(",", 1)[0], [f"{erg}: {skill.lower()}" + (f", {spots} at once" if spots > 1 else "")], "#235a78")
            o += [line([(col[i] + 8, top + foot), (col[i] + 8, yy + 18), (col[i] + 24, yy + 18)], FIR, 2), s]
            yy += h + 16
    low = top + 560
    s, _ = card(col[0], low, 2 * wide_col + gap, "Planned, not in the data yet", [
        "A wood bay in Medford for two wooden boats, built to order: a river double-ender and a surf dory",
        "An 18 ft jet sled, built in Portland", "Four more people, three of them in the Bend office"], FLAG, True)
    o.append(s)
    o.append(text(col[0], low + 150, "An Erg is a place where a crew turns inputs into an output, and that output is what the next Erg takes in.", 14, SOFT))
    o.append(text(col[0], low + 171, "Under each plant, the blue boxes are its Ergs. Each one is also a cost center.", 14, SOFT))
    return W, max(yy, low + 180), "".join(o)


def people_sheet(_y):
    boss = {}
    for p, row in pe.PEOPLE.items():
        boss.setdefault(row[5], []).append(p)
    color = {None: "#66736d", co.MEDFORD: FIR, co.PORTLAND: "#235a78"}
    town = {None: co.HQ, **{p[0]: p[2] for p in co.PLANTS}}
    names = {"CUT": "cutting", "WELD": "welding", "SEAT": "seats", "COAT": "coating", "FIT": "assembly", "TEST": "water test", "CHECK": "inspection"}

    def month(d):
        return f"{'Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec'.split()[int(d[5:7]) - 1]} {int(d[8:])}"

    def person(p, x, y, w):
        name, job, _t, plant, _c, _b, first, last, skills = pe.PEOPLE[p]
        rows = [f"{town[plant]}, {month(first)} to {month(last)}" if last else town[plant]]
        if skills:
            rows.append("Trained for " + ", ".join(names[k] for k in skills))
        if not last:
            return card(x, y, w, name, rows, color[plant], sub=job)
        return card(x, y, w, name, rows, color[plant], True, job)
    [chief] = boss[None]
    heads = sorted(boss[chief], key=lambda p: (pe.PEOPLE[p][2] != "OFFICE", pe.PEOPLE[p][3] or "", p))
    w, gap, x0 = 262, 24, 60
    W = 2 * x0 + len(heads) * (w + gap) - gap
    s, h = person(chief, W / 2 - 150, 160, 300)
    top = 160 + h + 70
    xs = [x0 + i * (w + gap) for i in range(len(heads))]
    o, low = [fork(W / 2, 160 + h, [x + w / 2 for x in xs], top), s], top
    for x, p in zip(xs, heads):
        s, h = person(p, x, top, w)
        o.append(s)
        y0, yy = top + h, top + h + 40
        for q in boss.get(p, []):
            if q in boss:
                raise Problem(f"{q} has people of their own: people_sheet draws two levels under the general manager")
            s, h = person(q, x + 22, yy, w - 22)
            o += [line([(x + 8, y0), (x + 8, yy + 26), (x + 22, yy + 26)], color[pe.PEOPLE[p][3]], 2), s]
            yy += h + 20
        low = max(low, yy)
    n = len(pe.PEOPLE)
    season = sum(1 for p in pe.PEOPLE.values() if p[7])
    lx = x0
    for label, c in ((town[None], color[None]), *((town[p[0]], color[p[0]]) for p in co.PLANTS)):
        o += [rect(lx, low + 28, 14, 14, c), text(lx + 21, low + 40, label, 14, SOFT)]
        lx += 60 + wide(label, 14)
    o.append(rect(lx, low + 28, 24, 14, PAPER, FIR, ' stroke-dasharray="5 4" stroke-width="1.5"'))
    o.append(text(lx + 32, low + 40, f"Here for the busy season: {season} of the {n}", 14, SOFT))
    o.append(text(x0, low + 66, "Nobody checks a hull they welded or a boat they fitted. That is why several people are trained for more than one Erg.", 14, SOFT))
    return W, low + 80, "".join(o)


def trade_sheet(y):
    bought = y.ask("SELECT l.NAME1, l.ORT01, l.REGIO, SUM(r.RMWWR) FROM RBKP r JOIN LFA1 l ON l.LIFNR = r.LIFNR GROUP BY l.LIFNR ORDER BY 4 DESC")
    sold = y.ask("""SELECT k.VTWEG, v.KDGRP, COUNT(DISTINCT k.KUNNR), SUM(p.NETWR) FROM VBRP p JOIN VBAK k ON k.VBELN = p.AUBEL
                    JOIN KNVV v ON v.KUNNR = k.KUNNR AND v.VTWEG = k.VTWEG GROUP BY 1, 2 ORDER BY 1, 4 DESC""")
    whole = y.ask("SELECT SUM(NETWR) FROM VBRK")[0][0]
    if abs(sum(r[3] for r in sold) - whole) > .01:
        raise Problem("the sales by channel do not add up to the invoices")
    makes = {n: set() for n, *_ in bought}
    good = {"ALUMINUM": "aluminum", "WELDING": "welding supplies", "SEATING": "seat parts", "FASTENER": "fasteners", "FITTINGS": "fittings",
            "OPTIONS": "options", "GEAR": "gear", "MOTORS": "outboard motors", "TRAILERS": "trailers"}
    for _k, fam, _u, _w, _n, sup, *_ in co.BOUGHT.values():
        makes[co.SUPPLIERS[sup][0]].add(good[fam])
    group = {"01": "river guides", "02": "families and anglers", "03": "online buyers", "04": "", "05": "marinas and boat dealers",
             "06": "fly and tackle shops", "07": "camp and resort stores"}
    W, top, scale, o = 1840, 190, 640 / whole, []
    tb, x1, x2, x3 = sum(r[3] for r in bought), 420, 760, 1080
    x4 = 1400

    def band(xa, ya, xb, yb, h, c):
        m = (xa + xb) / 2
        return (f'<path d="M{xa:g} {ya:.1f}C{m:g} {ya:.1f} {m:g} {yb:.1f} {xb:g} {yb:.1f}V{yb + h:.1f}C{m:g} {yb + h:.1f} {m:g} {ya + h:.1f} {xa:g} {ya + h:.1f}Z" '
                f'fill="{c}" fill-opacity=".38"/>')
    height = whole * scale
    o += [text(x1, top - 24, f"Suppliers billed us {money(tb)}", 17, "#235a78", 800, "end"),
          text(x4, top - 24, f"Customers were billed {money(whole)}", 17, FIR, 800)]
    ya, yb = top + 30, top + (height - tb * scale) / 2
    for name, city, st, amount in bought:
        h = amount * scale
        slot = max(h, 60)
        at = ya + (slot - h) / 2
        o += [band(x1, at, x2, yb, h, "#235a78"), rect(x1 - 12, at, 12, max(h, 2), "#235a78"),
              text(x1 - 24, at + h / 2 - 8, f"{name}, {city} {st}", 15, INK, 800, "end"), text(x1 - 24, at + h / 2 + 10, ", ".join(sorted(makes[name])).capitalize(), 13.5, SOFT, 400, "end"),
              text(x1 - 24, at + h / 2 + 28, money(amount), 14, INK, 600, "end")]
        ya += slot + 28
        yb += h
    o += [rect(x2, top, x3 - x2, height, FIR), text((x2 + x3) / 2, top + height / 2 - 44, co.COMPANY, 21, "#fff", 800, "middle")]
    for i, s in enumerate((f"{co.HQ}: the office", "Medford: drift boats and lake boats", "Portland: bay skiffs",
                           f"{sum(1 for p in pe.PEOPLE.values())} people, {y.rows['ERGS']} Ergs")):
        o.append(text((x2 + x3) / 2, top + height / 2 - 12 + 24 * i, s, 15, "#e4ebe8", 400, "middle"))
    yb, ya = top, top
    for code, name in co.CHANNELS.items():
        rows = [r for r in sold if r[0] == code]
        amount = sum(r[3] for r in rows)
        h = amount * scale
        slot = max(h, 105)
        at = ya + (slot - h) / 2
        o += [band(x3, yb, x4 - 24, at, h, FIR), rect(x4 - 24, at, 12, max(h, 2), FIR)]
        parts = [f"{r[2]} {group[r[1]]}: {money(r[3])}" if r[1] != "04" else f"Walk-in buyers at the two counters: {money(r[3])}" for r in rows]
        if code == "20":
            parts = [f"{rows[0][2]} buyers, gear only"]
        ty = at + h / 2 - 9 * (len(parts) + 1) + 8
        o += [text(x4, ty, name, 18, INK, 800), text(x4, ty + 20, f"{money(amount)}, {100 * amount / whole:.0f}% of sales", 15, INK, 600)]
        o += [text(x4, ty + 41 + 19 * i, p, 14, SOFT) for i, p in enumerate(parts)]
        ya += slot + 26
        yb += h
    low = max(ya, top + height) + 34
    o.append(text(60, low, f"Bands are drawn to scale, from the invoices of {YEAR}, without sales tax. The gap between the two sides is not profit: pay, rent, equipment and taxes come out of it.", 14, SOFT))
    return W, low + 10, "".join(o)


# ---- the set

def sheets(y):
    n_links = len(links())
    out = [("How the company is put together", f"One company, an office in {co.HQ}, a sales organization, and two plants made of Ergs.", *company_sheet(y)),
           ("Who works here, and who they answer to", f"The {len(pe.PEOPLE)} people of {YEAR}, and what each builder is trained to do.", *people_sheet(y)),
           ("Who we buy from and sell to", f"Six suppliers, three ways to sell, and the dollars of {YEAR}.", *trade_sheet(y))]
    w, h, body, _n = data_sheet(y, HEART, False)
    out.append(("Entity relationships: the heart of the data", "The tables an order touches on its way, from the parts we buy to the books. Only the fields that link them.", w, h, body))
    for name, says, cols in AREAS:
        w, h, body, _n = data_sheet(y, cols)
        out.append((f"Entity relationships: {name[0].lower() + name[1:]}", says, w, h, body))
    return out, n_links


def frame(n, total, title, says, w, h, body):
    """The sheet's border, heading and title block, in the shape of 11 by 17 inch paper."""
    data = n >= DATA_SHEET
    key, need = key_svg(60, 0) if data else ("", 0)
    bw = 620
    w = max(w, need + 60, 60 + wide(title, 43) + 40 + bw)
    full = h + (60 if data else 50)
    H = full
    W = max(w, H * 17 / 11)            # never taller than the paper
    dx, dy = (W - w) / 2, (H - full) / 2.6
    o = [f'<svg viewBox="0 0 {W:.0f} {H:.0f}" role="img" aria-label="{esc(title)}. {esc(says)}" style="--w:{W:.0f}px">', rect(0, 0, W, H, PAPER),
         rect(18, 18, W - 36, H - 36, "none", FIR, ' stroke-width="2"'),
         text(60, 78, title, 38, FIR, 800), text(60, 110, says, 18, SOFT)]
    o.append(f'<g transform="translate({dx:.0f} {dy:.0f})">{body}</g>')
    if data:
        o.append(f'<g transform="translate(0 {H - 38:.0f})">{key}</g>')
    x, yy = W - 18 - bw, 18
    o += [rect(x, yy, bw, 62, "#fff", FIR, ' stroke-width="2"'), line([(x + 500, yy), (x + 500, yy + 62)], FIR, 1),
          text(x + 14, yy + 25, co.COMPANY, 17, FIR, 800), text(x + 14, yy + 47, f"Fictional teaching company. Year {YEAR}. Not affiliated with or endorsed by SAP SE.", 12, SOFT),
          text(x + 560, yy + 23, "Sheet", 12, SOFT, 400, "middle"), text(x + 560, yy + 48, f"{n} of {total}", 20, FIR, 800, "middle")]
    return "".join(o) + "</svg>"


CSS = """
@font-face{font-family:"National Park";font-weight:400;src:url("../catalog/fonts/national-park-latin-400-normal.woff2") format("woff2")}
@font-face{font-family:"National Park";font-weight:600;src:url("../catalog/fonts/national-park-latin-600-normal.woff2") format("woff2")}
@font-face{font-family:"National Park";font-weight:800;src:url("../catalog/fonts/national-park-latin-800-normal.woff2") format("woff2")}
:root{color-scheme:light}
*{box-sizing:border-box;min-width:0}
html{scroll-padding-top:16px}
body{margin:0;background:#c9d1cd;color:#1d2925;font:16px/1.55 "National Park","Segoe UI",sans-serif;overflow-x:clip}
header{background:#17392f;color:#fff;padding:36px max(3vw,16px) 28px}
h1{margin:0;font-size:clamp(32px,4.5vw,50px);line-height:1.05;font-weight:800;text-wrap:balance}
header p{max-width:68ch;margin:14px 0 0}
nav{display:flex;flex-wrap:wrap;gap:4px 22px;margin-top:18px}
nav a{color:#fff;padding:10px 0;font-weight:600;text-underline-offset:4px}
main{padding:24px max(3vw,16px) 40px}
section{margin-bottom:34px}
.bar{display:flex;justify-content:flex-end;margin-bottom:8px}
button{min-height:44px;padding:0 18px;border:2px solid #17392f;background:#f6f8f7;color:#17392f;font:600 16px "National Park","Segoe UI",sans-serif;cursor:pointer}
button:hover{background:#17392f;color:#fff}
:focus-visible{outline:3px solid #b8430f;outline-offset:2px}
.scroll{overflow-x:auto;background:#f6f8f7}
svg{display:block;width:100%;min-width:1100px;height:auto;font-family:"National Park","Segoe UI",sans-serif}
.big svg{width:var(--w);min-width:var(--w)}
footer{padding:0 max(3vw,16px) 48px;max-width:80ch}
footer h2{font-size:22px;line-height:1.2;margin:0 0 8px}
footer li{margin-bottom:6px}
@page{size:17in 11in;margin:0}
@media print{header,footer,.bar{display:none}body{background:#f6f8f7}main{padding:0}
section{margin:0;height:11in;break-after:page;break-inside:avoid;overflow:hidden}section:last-child{break-after:auto}
.scroll{overflow:visible}svg,.big svg{width:17in;min-width:0;height:11in}*{-webkit-print-color-adjust:exact;print-color-adjust:exact}}
""".strip()

SCRIPT = """{document.querySelectorAll('button').forEach(b=>b.addEventListener('click',()=>{const s=b.closest('section').querySelector('.scroll'),
v=s.querySelector('svg'),on=s.classList.toggle('big');b.textContent=on?'Fit to width':'Full size';b.setAttribute('aria-pressed',on);
v.style.setProperty('--w',v.viewBox.baseVal.width+'px')}))}"""


def build(y):
    bad = y.broken()
    if bad:
        raise Problem("\n".join(bad))
    done, n_links = sheets(y)
    total = len(done)
    svgs = [frame(i, total, *s) for i, s in enumerate(done, 1)]
    declared = sum(1 for x in links() if x[4])
    nav = "".join(f'<a href="#sheet-{i}">{i}. {esc(s[0].replace("Entity relationships: ", "").capitalize() if "Entity" in s[0] else s[0])}</a>' for i, s in enumerate(done, 1))
    body = "\n".join(f'<section id="sheet-{i}"><div class="bar"><button type="button" aria-pressed="false" id="size-{i}">Full size</button></div>'
                     f'<div class="scroll">{v}</div></section>' for i, v in enumerate(svgs, 1))
    return f"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>Oregon Rain Forest drawings</title>
<meta name="claude:search" content="A set of {total} drawing sheets for Oregon Rain Forest LLC, a fictional boat builder used for teaching ERP. It has the company structure, an organization chart, a money flow between suppliers and customers, and entity relationship diagrams (ERD) of all {len(ORDER)} database tables in crow's foot notation. Each sheet can be opened at full size.">
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
{CSS}
</style></head><body>
<header><h1>Oregon Rain Forest, drawn to its data</h1>
<p>The company on three sheets, then all {len(ORDER)} of its tables: {sum(y.rows.values()):,} rows for {YEAR}, joined by {n_links} links. Everything is drawn from the company's own files, and every link was checked in every row that uses it.</p>
<nav>{nav}</nav></header>
<main>
{body}
</main>
<footer><h2>Reading the drawings</h2><ul>
<li>PK marks the fields that name a row. FK marks a field that points to another table. An orange note such as "to PARTS (7)" means that table is on sheet 7.</li>
<li>The end that splits in three is the side with many rows. A circle means there may be none, and two bars mean exactly one.</li>
<li>{declared} links are declared in the schema, with solid lines. The other {n_links - declared} are not declared, but every row that uses one points at a real row. They have dashed lines.</li>
<li>One link is left out: PAYRULES.ACCOUNT holds account numbers with 6 digits, and SKA1 holds the same ones with 10. They match once zeros are put in front.</li>
<li>Tables with short codes, such as VBAK, still have SAP's names. They move to our own names one area at a time.</li></ul>
<p>Oregon Rain Forest, PSAP, and all their people, customers and suppliers are made up. Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE. Drawn by Claude (Anthropic) with scripts/orf_diagrams.py; the company, the Erg and the plain names are Derald's.</p></footer>
<script>{SCRIPT}</script></body></html>
"""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--single", metavar="FILE")
    ap.add_argument("--pdf", metavar="FILE")
    a = ap.parse_args()
    try:
        page = build(Year())
        if a.check:
            same = OUT.exists() and OUT.read_text(encoding="utf-8") == page
            print("drawings: up to date" if same else "STOP: diagrams/index.html is out of date: run orf_diagrams.py")
            return 0 if same else 1
        OUT.parent.mkdir(exist_ok=True)
        OUT.write_text(page, encoding="utf-8", newline="\n")
        print("wrote", OUT)
        if a.single:
            def font(m):
                return "url(data:font/woff2;base64," + base64.b64encode((OUT.parent / m[1]).resolve().read_bytes()).decode() + ")"
            Path(a.single).write_text(re.sub(r'url\("([^"]+)"\)', font, page), encoding="utf-8", newline="\n")
            print("wrote", a.single)
        if a.pdf:
            import orf_catalog
            orf_catalog.print_pdf(a.pdf, OUT)
            print("wrote", a.pdf)
    except Problem as e:
        print("STOP:", e)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
