#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's supply chain plans by its rules, and that its forms write whole steps or nothing
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's supply chain (systems/cascade_erp/scripts/cascade_supply.py), without a window.

    python cascade_supply_test.py               the planning alone: cases worked by hand, and 300 made-up ones against its rules
    python cascade_supply_test.py <dottalkpp>   also every input form, through the app's own work.py, on a copy in a temporary folder
Nothing is written in the tree.
"""
import datetime as dt
import os
import random
import subprocess
import sys
import tempfile
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "dottalkpp/data"
ERP = DATA / "systems/cascade_erp"
sys.path[:0] = [str(ROOT / "tools/cascade_erp"), str(ERP / "scripts")]
import generate_modules as g  # noqa: E402
from cascade_supply import Supply, forecast_needs, make_plan  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from company_kit.steps import Refused  # noqa: E402
from cascade_rights import Keyholder  # noqa: E402
from cascade_signed_in import EVERYBODY, by_hand, signed_in  # noqa: E402

failures = 0
D = dt.date


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


def item(sku, lead, floor, lot, make=False):
    return dict(sku=sku, lead=lead, floor=floor, lot=lot, make=make)


# ---- worked by hand. 10 pumps are needed on May 20, 4 are here, 2 must stay: 8 short, made 12 at a time, 10 days.
# They start May 10 and take 24 seals. 5 seals are here and 10 must stay: 29 short, bought 20 at a time, 20 days. May 10 less 20 is April 20, before we start.
day = D(2026, 5, 1)
orders, sooner = make_plan({1: item("PUMP", 10, 2, 12, True), 2: item("SEAL", 20, 10, 20)}, {1: 4, 2: 5}, [(1, D(2026, 5, 20), 10, "SO-1")], [], {1: [(2, 2.0)]}, day)
got = [(o["item"], o["qty"], str(o["start"]), str(o["due"]), str(o["needed"]), o["late"], o["why"]) for o in orders]
check(got == [(2, 20, "2026-05-01", "2026-05-21", "2026-05-01", 20, "Reorder point"), (2, 20, "2026-05-01", "2026-05-21", "2026-05-10", 11, "PUMP"),
              (1, 12, "2026-05-10", "2026-05-20", "2026-05-20", 0, "SO-1")], "a pump and its seals are planned as by hand", got)
orders, sooner = make_plan({1: item("A", 5, 0, 1)}, {}, [(1, D(2026, 5, 3), 4, "SO-1")], [(1, D(2026, 5, 9), 4, "PO-1")], {}, day)
check(not orders and sooner == [(1, "PO-1", D(2026, 5, 9), D(2026, 5, 3))], "an order that comes too late is used and asked for sooner, not bought again", (orders, sooner))
try:
    make_plan({1: item("A", 0, 0, 1, True), 2: item("B", 0, 0, 1, True)}, {}, [], [], {1: [(2, 1)], 2: [(1, 1)]}, day)
    check(False, "a circle of bills is refused")
except Refused as no:
    check("A > B > A" in str(no), "a circle of bills is refused", no)
need = forecast_needs([(1, "2026-04", 10), (1, "2026-05", 7)], {(1, "2026-04"): 4, (1, "2026-05"): 9}, D(2026, 4, 1), D(2026, 6, 30))
check([(n[1].day, n[2]) for n in need] == [(1, 2), (8, 1), (15, 2), (22, 1)], "orders use up the forecast, and the rest is asked for in four parts", need)

rng, wrong = random.Random(105), []
for case in range(300):
    n = rng.randint(2, 7)
    items = {i: item(f"I{i}", rng.randint(0, 25), rng.randint(0, 9), rng.randint(0, 30), i < n) for i in range(1, n + 1)}
    recipes = {i: [(p, rng.choice((1, 2, 0.5, 1.02))) for p in range(i + 1, n + 1) if rng.random() < 0.6] for i in range(1, n)}
    when = lambda: day + dt.timedelta(rng.randint(-5, 80))  # noqa: E731
    stock = {i: rng.randint(0, 40) for i in items}
    needs = [(rng.randint(1, n), when(), rng.randint(1, 25), "need") for _ in range(rng.randint(0, 12))]
    coming = [(rng.randint(1, n), when(), rng.randint(1, 25), "PO") for _ in range(rng.randint(0, 5))]
    orders, _sooner = make_plan(items, stock, needs, coming, recipes, day)
    asked = defaultdict(list)
    for i, d, q, _w in needs:
        asked[i].append((max(d, day), q))
    for o in orders:
        for p, per in recipes.get(o["item"], ()):
            asked[p].append((o["start"], o["qty"] * per))
        it = items[o["item"]]
        if o["start"] < day or o["due"] != o["start"] + dt.timedelta(it["lead"]) or o["qty"] < it["lot"] or o["late"] != max(0, (o["due"] - o["needed"]).days):
            wrong.append((case, "an order breaks a rule", o))
    for i, it in items.items():
        mine, on_way = [o for o in orders if o["item"] == i], sum(c[2] for c in coming if c[0] == i)
        for d in {day, *(a[0] for a in asked[i])}:
            left = stock[i] + sum(o["qty"] for o in mine if o["needed"] <= d) - sum(q for a, q in asked[i] if a <= d)
            if left + on_way < it["floor"] - 1e-6:
                wrong.append((case, "falls below the reorder point", i, d, left))
        # never one order more than was needed: without the last one, somebody would be short
        if mine:
            last = max(mine, key=lambda o: o["needed"])
            if stock[i] + on_way + sum(o["qty"] for o in mine) - last["qty"] - sum(q for a, q in asked[i] if a <= last["needed"]) >= it["floor"] + 1e-6:
                wrong.append((case, "an order too many", i, last))
check(not wrong, "300 made-up cases: never below the reorder point, never an order too many, every lot and lead time kept", wrong[:2])

if len(sys.argv) > 1:
    program = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        home = Path(tmp)
        dbf, room = home / "data/dbf", home / "work"
        for d in (dbf, home / "data/schemas", room):
            d.mkdir(parents=True)
        (home / "build.dts").write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES", "TMP")] + [
            f"SET PATH LMDB {(home / 'data').as_posix()}", "DOTSCRIPT systems/cascade_erp/v2/tables/cascade_v2_tables.dts"]) + "\n", encoding="utf-8")
        subprocess.run([str(program), "--script", str(home / "build.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, timeout=180)
        os.environ["UIDEF_ENGINE"] = str(program)

        def ask(*questions, change=()):
            data = AppEngine(Keyholder.T, DATA, program, dbf.as_posix(), (home / "data").as_posix(), False, change and by_hand(home))
            try:
                if change:
                    data.write(list(change))
                return [data.ask(q) for q in questions]
            finally:
                data.close()

        ask(change=EVERYBODY)

        def form(name, only_try=0, **fields):
            known = {b[0]: "" for b in g.FORMS[name][5]}
            fields = signed_in(home, name, fields)
            assert set(fields) <= set(known), (name, fields)
            request, answer = room / "request.txt", room / "answer.txt"
            request.write_text("".join(f"{k}={v}\n" for k, v in {"form": name, "try": only_try, "dbf": dbf.as_posix(), "lmdb": (home / "data").as_posix(), **known, **fields}.items()), encoding="utf-8")
            answer.unlink(missing_ok=True)
            subprocess.run([sys.executable, "-I", str(g.V2 / "work/work.py"), str(request), str(answer)], capture_output=True, timeout=120)
            first, _nl, rest = answer.read_text(encoding="utf-8").partition("\n") if answer.is_file() else ("no answer", "", "")
            return first, rest

        def does(what, name, **fields):
            first, rest = form(name, **fields)
            check(first == "OK", f"{g.FORMS[name][0]}: {what}", first + " " + rest)
            return rest

        counts = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Supply_Plans", "Planned_Orders", "Purchase_Orders", "PO_Lines", "Work_Orders", "WO_Materials", "WO_Operations",
                                                               "Stock_Transfers", "Transfer_Lines", "Inventory_Movements", "Loads", "Stock_Levels")] + ["SELECT SUM(Qty_OnHand) FROM CASCADE_Stock_Levels"]

        def refuses(what, name, **fields):
            before = ask(*counts)
            first, rest = form(name, **fields)
            check(first == "NO" and ask(*counts) == before, f"{g.FORMS[name][0]}: refused, {what}", first + " " + rest)

        plans = "SELECT Plan_ID, Plan_Name, Run_Date, Days_Ahead, Status FROM CASCADE_Supply_Plans ORDER BY Plan_ID"
        mine = ("v_Supply_Plans", "v_Planned_Orders", "v_Supply_Outlook")
        lists = {n: g.VIEWS[n][2] for n in mine}
        before = ask(*counts)
        first, rest = form("PLAN", 1, FORECAST=1)
        check(first == "OK" and "orders to start" in rest and ask(*counts) == before, "a plan can be tried, and nothing is written", first + " " + rest)
        said = does("for the spring forecast", "PLAN", FORECAST=1, NAME="Derald's first")
        got, planned = ask(plans, lists["v_Planned_Orders"])
        check([r[1:] for r in got] == [["Derald's first", "2026-04-01", "90", "CURRENT"]] and f"{len(planned)} orders to start" in said and len(planned) == 17, "its 17 orders are in the list", (got, len(planned), said[:200]))
        print("     " + said.replace("\n", "\n     "))

        # a deleted last row makes the engine skip a number. What belongs to an order must still carry the order's own key
        ask("SELECT COUNT(*) FROM CASCADE_Items", change=[("INSERT INTO CASCADE_Purchase_Orders (PO_Number, Vendor_ID, Status) VALUES ('X', 1, 'CLOSED')", 1)])
        ask("SELECT COUNT(*) FROM CASCADE_Items", change=[("DELETE FROM CASCADE_Purchase_Orders WHERE PO_Number = 'X'", 1)])
        buy, make = next(r for r in planned if r[3] == "BUY"), next(r for r in planned if r[3] == "MAKE" and r[4] == "PDU-100")
        does("what we buy", "ORDER", PLANNED=buy[1])
        [[key, no, want, state, total]], lines = ask("SELECT PO_ID, PO_Number, Expected_Date, Status, Total_Amount FROM CASCADE_Purchase_Orders WHERE PO_ID > 6",
                                                     "SELECT PO_ID, Qty_Ordered, Unit_Price, Line_Total FROM CASCADE_PO_Lines WHERE POLine_ID > 12")
        check(key == "8" and no == "PO-260007" and state == "SENT" and want == buy[8] and len(lines) == 1 and lines[0][0] == key and float(lines[0][1]) == float(buy[6])
              and float(lines[0][3]) == float(total) == float(lines[0][1]) * float(lines[0][2]) > 0, "the purchase order and its line belong together", (key, no, want, state, total, lines))
        does("what we make", "ORDER", PLANNED=make[1])
        [[key, no, state]], parts, steps, [[now, became]] = ask(
            "SELECT WO_ID, WO_Number, Status FROM CASCADE_Work_Orders WHERE WO_ID > 6", "SELECT WO_ID, Item_ID, Qty_Required FROM CASCADE_WO_Materials WHERE WO_Material_ID > 14 ORDER BY WO_Material_ID",
            "SELECT WO_ID, Step_Number FROM CASCADE_WO_Operations WHERE WO_Op_ID > 12 ORDER BY Step_Number", f"SELECT Status, Order_Number FROM CASCADE_Planned_Orders WHERE Planned_Order_ID = {make[1]}")
        check(no == "WO-260007" == became and state == "PLANNED" and now == "ORDERED" and [(p[0], p[1], float(p[2])) for p in parts] == [(key, i, float(make[6])) for i in ("11", "5", "8", "10")]
              and steps == [[key, s] for s in ("10", "20", "30", "40")], "the work order has its bill's materials and its routing's operations", (no, state, now, became, parts, steps))
        refuses("it is ordered already", "ORDER", PLANNED=make[1])
        refuses("there is no such order", "ORDER", PLANNED=9999)

        again = does("again", "PLAN", FORECAST=1)
        got, second = ask(plans, lists["v_Planned_Orders"])
        total = lambda rows, plan, sku: sum(float(r[6]) for r in rows if r[0] == plan and r[4] == sku)  # noqa: E731
        check([r[4] for r in got] == ["REPLACED", "CURRENT"] and total(second, got[1][0], make[4]) == total(planned, got[0][0], make[4]) - float(make[6])
              and total(second, got[1][0], buy[4]) == total(planned, got[0][0], buy[4]) - float(buy[6]), "the new plan counts what was ordered, and does not ask for it again", (got, again))
        total_2 = sum(r[0] == got[1][0] for r in second)
        refuses("an older plan's order", "ORDER", PLANNED=next(r[1] for r in second if r[0] == got[0][0] and r[2] == "PLANNED"))
        refuses("a plan of no days", "PLAN", FORECAST=1, AHEAD=0)
        refuses("a forecast that is not there", "PLAN", FORECAST=7)
        ask("SELECT COUNT(*) FROM CASCADE_Items", change=[("INSERT INTO CASCADE_Forecast_Lines (Forecast_ID, Item_ID, Period, Qty_Forecast) VALUES (1, 14, 'April', 3)", 1)])
        refuses("a month written another way", "PLAN", FORECAST=1)
        ask("SELECT COUNT(*) FROM CASCADE_Items", change=[("DELETE FROM CASCADE_Forecast_Lines WHERE Period = 'April'", 1)])

        shelf = "SELECT Item_ID, Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID IN (3, 10) ORDER BY Item_ID, Warehouse_ID"
        refuses("more than there is", "SEND", FROM=1, TO=3, PART1=3, QTY1=50, DAY="2026-04-02")
        refuses("to where they are", "SEND", FROM=1, TO=1, PART1=3, QTY1=5, DAY="2026-04-02")
        refuses("less than nothing", "SEND", FROM=1, TO=3, PART1=3, QTY1=-5, DAY="2026-04-02")
        refuses("no day", "SEND", FROM=1, TO=3, PART1=3, QTY1=5)
        refuses("freight and nobody to carry it", "SEND", FROM=1, TO=3, PART1=3, QTY1=5, DAY="2026-04-02", FREIGHT=10)
        does("seals and cartons, by our own truck", "SEND", FROM=1, TO=2, PART1=3, QTY1=4, PART2=10, QTY2=20, DAY="2026-04-02", CARRIER=3, FREIGHT=12.5)
        sent, [[key]], load = ask(shelf, "SELECT Transfer_ID FROM CASCADE_Stock_Transfers WHERE Status = 'SENT'", "SELECT Transfer_ID, Status, Freight_Cost FROM CASCADE_Loads WHERE Load_ID > 4")
        as_numbers = lambda rows: [[int(r[0]), int(r[1]), float(r[2])] for r in rows]  # noqa: E731
        check(as_numbers(sent) == [[3, 1, 45], [3, 2, 8], [10, 1, 50]] and load[0][:2] == [key, "ON THE WAY"] and float(load[0][2]) == 12.5, "they are off the one shelf and on no other, with a load", (sent, load))
        refuses("they arrive before they left", "ARRIVED", TRANSFER=key, DAY="2026-04-01")
        does("all of it", "ARRIVED", TRANSFER=key)
        there, moved, state = ask(shelf, "SELECT Item_ID, Warehouse_ID, Qty FROM CASCADE_Inventory_Movements WHERE Reference_Type = 'TR' ORDER BY Movement_ID",
                                  "SELECT t.Status, l.Status, t.Arrive_Date FROM CASCADE_Stock_Transfers t JOIN CASCADE_Loads l ON l.Transfer_ID = t.Transfer_ID")
        check(as_numbers(there) == [[3, 1, 45], [3, 2, 12], [10, 1, 50], [10, 2, 20]] and as_numbers(moved) == [[3, 1, -4], [10, 1, -20], [3, 2, 4], [10, 2, 20]]
              and state == [["ARRIVED", "DELIVERED", "2026-04-03"]], "they are on the other shelf, and each way is in the movements", (there, moved, state))
        refuses("it has arrived already", "ARRIVED", TRANSFER=key)

        boxes = {b[3] for f in ("PLAN", "ORDER", "SEND", "ARRIVED") for b in g.FORMS[f][5] if b[3]}
        shown = ask(*lists.values(), *(q for n, q in g.CHOICES.items() if n in boxes))
        check([len(r[0]) for r in shown[:3]] == [len(g.VIEWS[n][1]) for n in mine] and len(shown[2]) == 17 and all(shown[3:-1]) and not shown[-1], "every list and every box of a form has its rows",
              [len(r) for r in shown])
        check([(r[2], float(r[7]), float(r[8])) for r in shown[0]] == [("CURRENT", total_2, total_2), ("REPLACED", 17, 15)], "the newest plan is on top, with how many of its orders are still open", shown[0])
        out = {r[0]: [float(x) for x in r[2:]] for r in shown[2]}
        check(out["PDU-100"][:4] == [8, 0, 4 + float(make[6]), 2] and out["RAW-MOTOR-1HP"][:2] == [55, 10 + (float(buy[6]) if buy[4] == "RAW-MOTOR-1HP" else 0)], "the outlook adds up for two items", (out["PDU-100"], out["RAW-MOTOR-1HP"]))

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
