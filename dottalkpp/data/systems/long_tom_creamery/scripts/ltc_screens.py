#!/usr/bin/env python3
"""Long Tom Creamery's screens on PSAP: writes the data that screens/index.html shows.

    python -I ltc_screens.py                  write screens/data.js from the year's x64base tables
    python -I ltc_screens.py --check          say if it is out of date
    python -I ltc_screens.py --single FILE    also write everything as one HTML file, to send to someone
    add --engine <dottalkpp> to name the program that reads the tables; without it, the one datarun.ps1 put in dottalkpp/bin
    add --year <folder> to read another year; its folder must be under dottalkpp/data

It reads the company's x64base tables, so build them first (ltc_x64base.py). SQLite is asked the same questions, and must give the same
answers. The page gets a saved copy of the year, not a live link.
Every batch comes with all of its moves, so the page can say for any day what was in the cold room, and where a batch went.
Nobody's pay is exported. Before it writes, it adds up what stores owe and what is in the cold room, and compares both with the books and the shelf.
"""
from __future__ import annotations

import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ltc_company as co  # noqa: E402
from ltc_schema import LINES, T  # noqa: E402  (also puts the kit on the path)
from company_kit import Problem, screens as kit  # noqa: E402
from company_kit.screens import cents, num, short  # noqa: E402

BUNDLE = Path(__file__).resolve().parents[1]
SCREENS, YEAR = BUNDLE / "screens", BUNDLE / "y2025"
WORDS = {co.YOGURT: "Plain yogurt", co.HONEY_TUB: "Honey yogurt", co.BERRY_CUP: "Berry cups", co.STRAINED: "Strained yogurt", co.CHEESE: "Aged cheese", co.WHEY: "Whey", co.MILK: "Milk"}
TRACED = tuple(WORDS)
KINDS = {"OPENING": "start", "BOUGHT": "in", "BUILT": "in", "USED": "used", "SHIPPED": "sent", "THROWN": "thrown"}


def year_data(source):
    y = kit.Year(source, LINES)
    y.go_on(("ENTRIES", "DAY"), ("ORDERS", "DAY"), ("TESTS", "ANSWERED"))
    day, rows = y.day, y.rows
    marks = ", ".join(f"'{p}'" for p in TRACED)
    bill_of = {r["BATCH"]: r["NAME"] for r in rows("SELECT m.BATCH, s.NAME FROM MOVES AS m JOIN PURCHASES AS p ON p.PURCHASE = m.PURCHASE JOIN SUPPLIERS AS s ON s.SUPPLIER = p.SUPPLIER WHERE m.KIND = 'BOUGHT' AND m.BATCH IS NOT NULL")}
    tests = {r["BATCH"]: [day(r["TAKEN"]), day(r["ANSWERED"]), r["RESULT"]] for r in rows("SELECT * FROM TESTS")}
    moves, sent, left, run_of, milk_of, began, done = defaultdict(list), defaultdict(float), {}, {}, defaultdict(list), {}, {}
    for r in rows(f"SELECT * FROM MOVES WHERE PART IN ({marks}) ORDER BY DAY, MOVE, LINE"):
        if not r["BATCH"]:
            raise Problem(f"move {r['MOVE']} of {r['PART']} names no batch")
        about = short(r["SALESORDER"]) if r["SALESORDER"] else short(r["RUN"]) if r["RUN"] else 0
        moves[r["BATCH"]].append([day(r["DAY"]), KINDS[r["KIND"]], num(r["QTY"]), about])
        if r["KIND"] == "SHIPPED":
            sent[r["SALESORDER"], r["ORDERLINE"]] -= r["QTY"]
            if left.setdefault(r["SALESORDER"], day(r["DAY"])) != day(r["DAY"]):
                raise Problem(f"order {r['SALESORDER']} left on more than one day; the screens show one")
        elif r["KIND"] == "BUILT":
            run_of[r["BATCH"]], done[r["RUN"]] = short(r["RUN"]), day(r["DAY"])
        elif r["KIND"] == "USED":
            began[r["RUN"]] = day(r["DAY"])
            if short(r["BATCH"]) not in milk_of[r["RUN"]]:
                milk_of[r["RUN"]].append(short(r["BATCH"]))
    batches = [dict(id=short(r["BATCH"]), part=r["PART"], made=day(r["MADE"]), by=day(r["USE_BY"]), test=tests.get(r["BATCH"]), run=run_of.get(r["BATCH"]), farm=bill_of.get(r["BATCH"]), moves=moves[r["BATCH"]])
               for r in rows(f"SELECT * FROM BATCHES WHERE PART IN ({marks}) ORDER BY BATCH")]

    crew = defaultdict(lambda: defaultdict(list))
    for r in rows("SELECT * FROM RUN_CREW ORDER BY RUN, STEP, PERSON"):
        crew[r["RUN"]][r["STEP"]].append(r["PERSON"])
    made_by = {r["BOM"]: r["PART"] for r in rows("SELECT * FROM BOMS")}
    steps = defaultdict(list)
    for r in rows("SELECT * FROM BOM_STEPS ORDER BY BOM, STEP"):
        steps[made_by[r["BOM"]]].append([r["ERG"], r["WORK"]])
    runs = [dict(id=short(r["RUN"]), part=made_by[r["BOM"]], qty=num(r["QTY"]), began=began.get(r["RUN"]), done=done.get(r["RUN"]), milk=milk_of[r["RUN"]],
                 crew=[crew[r["RUN"]].get(i + 1, []) for i in range(len(steps[made_by[r["BOM"]]]))]) for r in rows("SELECT * FROM RUNS ORDER BY RUN")]

    lines, standing, owes = defaultdict(list), defaultdict(list), defaultdict(lambda: defaultdict(int))
    for r in rows("SELECT * FROM ORDER_LINES ORDER BY SALESORDER, LINE"):
        lines[r["SALESORDER"]].append([r["PART"], num(r["QTY"]), num(sent[r["SALESORDER"], r["LINE"]]), num(r["PRICE"])])
    for r in rows("SELECT s.CUSTOMER, l.PART, l.QTY, s.WEEKDAY, l.FROM_DAY FROM STANDING_LINES AS l JOIN STANDING_ORDERS AS s ON s.STANDING = l.STANDING ORDER BY s.STANDING, l.LINE"):
        standing[r["CUSTOMER"]].append([r["PART"], num(r["QTY"]), r["WEEKDAY"], day(r["FROM_DAY"])])
    owed = [a for a, of in LINES.OWN.items() if "121000" in of[0]][0]
    for r in rows("SELECT e.DAY, o.CUSTOMER, SUM(l.AMOUNT) AS SUM_AMOUNT FROM ENTRY_LINES AS l JOIN ENTRIES AS e ON e.ENTRY = l.ENTRY "
                  "JOIN ORDERS AS o ON o.SALESORDER = l.SALESORDER WHERE l.ACCOUNT = '121000' GROUP BY e.DAY, o.CUSTOMER"):
        owes[r["CUSTOMER"]][day(r["DAY"])] += cents(r["SUM_AMOUNT"])
    customers = [dict(id=short(r["CUSTOMER"]), name=r["NAME"], kind=r["KIND"], town=r["CITY"], pays=r["PAY_DAYS"], limit=num(r["CREDITLIMIT"]), truck=standing[r["CUSTOMER"]][0][2],
                      week=[[p, q, f] for p, q, _w, f in standing[r["CUSTOMER"]]], owes=[[d, c] for d, c in sorted(owes[r["CUSTOMER"]].items()) if c]) for r in rows("SELECT * FROM CUSTOMERS ORDER BY CUSTOMER")]
    orders = [dict(id=short(r["SALESORDER"]), who=short(r["CUSTOMER"]), ordered=day(r["DAY"]), wanted=day(r["WANTED"]), left=left.get(r["SALESORDER"]), credit=r["CREDIT"], lines=lines[r["SALESORDER"]])
              for r in rows("SELECT * FROM ORDERS ORDER BY SALESORDER")]
    credits = [[day(r["DAY"]), short(r["SALESORDER"]), short(r["BATCH"]), num(r["QTY"])] for r in rows("SELECT c.DAY, c.SALESORDER, l.BATCH, l.QTY FROM CREDITS AS c JOIN CREDIT_LINES AS l ON l.CREDIT = c.CREDIT ORDER BY c.CREDIT, l.LINE")]

    books, shelf = y.books(), y.shelf()
    if (a := sum(c for cust in customers for _d, c in cust["owes"])) != (b := sum(c for _d, c in books["days"][owed])):
        raise Problem(f"the stores owe {a} cents, and the books say {b}")
    for part in TRACED:
        a, b = sum(m[2] for x in batches if x["part"] == part for m in x["moves"]), sum(q for _d, q in shelf[f"{part}/{co.PLANT}"]["moves"])
        if abs(a - b) > 0.01:
            raise Problem(f"{part}: the batches hold {a}, and the shelf says {b}")
    return dict(year=y.year, days=y.days, words=WORDS, keeps={p: co.KEEPS[p] for p in TRACED}, ages=co.AGES[co.CHEESE], cost={p: shelf[f"{p}/{co.PLANT}"]["cost"] for p in TRACED}, owed=owed,
                steps=steps, batches=batches, runs=runs, customers=customers, orders=orders, credits=credits, books=books, ergs=y.ergs(), people=y.people(), read=y.read())


if __name__ == "__main__":
    sys.exit(kit.main(__doc__, YEAR, T, SCREENS, "ltc_screens.py", lambda source: {"data.js": kit.script("LTC", year_data(source), "the x64base tables in y2025/dbf", "ltc_screens.py")}))
