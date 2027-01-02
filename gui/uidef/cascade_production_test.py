#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's production keeps its rules, and that its forms write whole steps or nothing
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's production (systems/cascade_erp/scripts/cascade_production.py), without a window.

    python cascade_production_test.py <dottalkpp>   every input form of production, through the app's own work.py, on a copy in a temporary folder
Nothing is written in the tree. The amounts were worked by hand from V1's rows.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "dottalkpp/data"
ERP = DATA / "systems/cascade_erp"
sys.path[:0] = [str(ROOT / "tools/cascade_erp"), str(ERP / "scripts")]
import generate_modules as g  # noqa: E402
from cascade_payroll import Paymaster  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from cascade_rights import Keyholder  # noqa: E402
from cascade_signed_in import EVERYBODY, by_hand, signed_in  # noqa: E402

failures = 0


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


if len(sys.argv) < 2:
    print("Name the dottalkpp program. Without one there is nothing to test")
else:
    program = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        home = Path(tmp)
        dbf = home / "data/dbf"
        for d in (dbf, home / "data/schemas"):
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
            request, answer = home / "request.txt", home / "answer.txt"
            request.write_text("".join(f"{k}={v}\n" for k, v in {"form": name, "try": only_try, "dbf": dbf.as_posix(), "lmdb": (home / "data").as_posix(), **known, **fields}.items()), encoding="utf-8")
            answer.unlink(missing_ok=True)
            subprocess.run([sys.executable, "-I", str(g.V2 / "work/work.py"), str(request), str(answer)], capture_output=True, timeout=120)
            first, _nl, rest = answer.read_text(encoding="utf-8").partition("\n") if answer.is_file() else ("no answer", "", "")
            return first, rest

        def does(what, name, says="", **fields):
            first, rest = form(name, **fields)
            check(first == "OK" and says in rest, f"{g.FORMS[name][0]}: {what}", first + " " + rest)

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Work_Orders", "WO_Materials", "WO_Operations", "Inventory_Movements", "Time_Cards", "GL_Journal", "GL_Entries")] + [
            "SELECT SUM(Qty_OnHand) FROM CASCADE_Stock_Levels", "SELECT SUM(Qty_Issued) FROM CASCADE_WO_Materials", "SELECT SUM(Actual_Hours), SUM(Qty_Good) FROM CASCADE_WO_Operations", "SELECT SUM(Debit) FROM CASCADE_GL_Journal",
            "SELECT WO_ID, Status, Qty_Completed, Qty_Scrapped FROM CASCADE_Work_Orders ORDER BY WO_ID"]

        def refuses(why, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, **fields)
            check(first == "NO" and says in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: refused, {why}", first + " " + rest)

        flat = lambda rows: [[float(x) if re.fullmatch(r"-?\d+\.\d+", x or "") else x for x in r] for r in rows]  # noqa: E731
        entry = lambda ref: flat(ask(f"SELECT Account_ID, Debit, Credit, Entry_Date, Period, Source_Module FROM CASCADE_GL_Journal WHERE Source_Ref = '{ref}' ORDER BY Journal_ID")[0])  # noqa: E731

        shelf = lambda item: flat(ask(f"SELECT Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item} AND Warehouse_ID <> 2 ORDER BY Warehouse_ID")[0])  # noqa: E731

        lines = lambda ref: [[r[0], round(r[1] - r[2], 2)] for r in entry(ref)]  # noqa: E731

        def agrees(when, want):
            """Work In Process, in the books and by the papers."""
            got = [[round(x, 2) for x in r[3:6]] for r in flat(ask(g.VIEWS["v_Books_Match"][2])[0]) if r[0] == "1300"]
            check(got == [[want, want, 0]], f"books and papers agree {when}", got)

        # Parts in no finished piece: order 1 2 x 260 + 185 + 2 x 6.50 = 718; order 2 one of each, 130 + 62 + 14.50 = 206.50; order 4 one core, 260; order 6 none
        agrees("at the start", 1184.5)

        # ---- a run. 2 pumps: 2 rotors 130, 2 housings 62, 2.02 seal kits 14.50 (one in a hundred is lost), 2 cartons 3.25 = 419.79
        refuses("something nobody has a recipe for", "RUN", "no active bill", ITEM=13, QTY=1, DAY="2026-05-04")
        refuses("half a pump", "RUN", "whole number", ITEM=15, QTY=1.5, DAY="2026-05-04")
        refuses("ready before it starts", "RUN", "before it starts", ITEM=15, QTY=1, DAY="2026-05-04", READY="2026-05-01")
        refuses("for a customer who wants something else", "RUN", "No RP-200 is still to go", ITEM=15, QTY=1, DAY="2026-05-04", SALE=3)
        before = ask(*watched)
        first, rest = form("RUN", 1, ITEM=15, QTY=2, DAY="2026-05-04")
        check(first == "OK" and ask(*watched) == before, "a run can be tried, and nothing is written", first + " " + rest)
        does("more than there are parts for", "RUN", "45 of RAW-MOTOR-1HP", ITEM=14, QTY=100, DAY="2026-05-04")
        does("two pumps for a customer", "RUN", "4 parts and 4 steps, for SO-260002", ITEM=15, QTY=2, DAY="2026-05-04", SALE=2)
        [[wo, state, sale, due]], needs, ops = ask("SELECT WO_ID, Status, SO_ID, Due_Date FROM CASCADE_Work_Orders WHERE WO_Number = 'WO-260008'", "SELECT WO_ID, Item_ID, Qty_Required FROM CASCADE_WO_Materials WHERE WO_Material_ID > 18 ORDER BY WO_Material_ID",
                                                   "SELECT WO_Op_ID, WO_ID, Step_Number, Center_ID FROM CASCADE_WO_Operations WHERE WO_Op_ID > 16 ORDER BY WO_Op_ID")
        check([state, sale, due] == ["PLANNED", "2", "2026-05-14"] and flat(needs) == [[wo, "12", 2], [wo, "2", 2], [wo, "3", 2.02], [wo, "10", 2]] and [o[1:] for o in ops] == [[wo, "10", "1"], [wo, "20", "2"], [wo, "30", "3"], [wo, "40", "5"]],
              "it has the parts and the steps of its item", (state, sale, due, needs, ops))
        ops = [o[0] for o in ops]

        # ---- its parts
        refuses("it has no parts yet", "WORKED", "Give it its parts first", STEP=ops[0], WHO=6, HOURS=1, DAY="2026-05-05")
        refuses("it has not started", "MADE", "has not started", ORDER=wo)
        refuses("parts on hold", "PARTS", "may not be used", ORDER=wo, PLACE=2)
        refuses("none of them are there", "PARTS", "None of the parts", ORDER=wo, PLACE=3)
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'CLOSED' WHERE Period = '2026-05'", 1)])
        refuses("the month is closed", "PARTS", "books of 2026-05 are closed", ORDER=wo)
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'OPEN' WHERE Period = '2026-05'", 1)])
        ask(change=[("UPDATE CASCADE_Stock_Levels SET Qty_OnHand = 1 WHERE Item_ID = 10 AND Warehouse_ID = 1", 1)])
        before = ask(*watched)
        first, rest = form("PARTS", 1, ORDER=wo)
        check(first == "OK" and "debit  1300 Work In Process: $416.54" in rest and ask(*watched) == before, "giving parts can be tried: it shows the entry, and nothing is written", first + " " + rest)
        does("all but one carton", "PARTS", "1 of PKG-CARTON", ORDER=wo)
        check(lines("WP-260001") == [["4", 416.54], ["3", -416.54]] and shelf(12) == [["1", 74]] and ask(f"SELECT Status FROM CASCADE_Work_Orders WHERE WO_ID = {wo}")[0] == [["RELEASED"]], "the parts are off the shelf and in the books", (lines("WP-260001"), shelf(12)))
        agrees("with the parts of a run", 1184.5 + 416.54)

        # ---- the work
        refuses("more than were ordered", "WORKED", "2 pieces can still come out", STEP=ops[0], WHO=6, HOURS=1, GOOD=3, DAY="2026-05-05")
        refuses("before the step before it", "WORKED", "0 pieces can still come out", STEP=ops[1], WHO=7, HOURS=1, GOOD=1, DAY="2026-05-05")
        refuses("before the run started", "WORKED", "before the order started", STEP=ops[0], WHO=6, HOURS=1, DAY="2026-05-01")
        refuses("no hours", "WORKED", "how many hours", STEP=ops[0], WHO=6, GOOD=1, DAY="2026-05-05")
        does("two rotors in nine hours", "WORKED", "2 good, 0 scrapped", STEP=ops[0], WHO=6, HOURS=9, GOOD=2, DAY="2026-05-05")
        refuses("a day has 24 hours", "WORKED", "has 9 hours", STEP=ops[1], WHO=6, HOURS=16, DAY="2026-05-05")
        refuses("the step is done", "WORKED", "is done", STEP=ops[0], WHO=6, HOURS=1, DAY="2026-05-06")
        card = ask("SELECT Employee_ID, Hours_Regular, Hours_OT, WO_ID, Center_ID, Cost_Center, Approved FROM CASCADE_Time_Cards WHERE Work_Date = '2026-05-05'")[0]
        check(flat(card) == [["6", 9, 0, wo, "1", "300", "0"]], "the time card is there, to be approved", card)
        does("one pump", "WORKED", "1 piece still to come out", STEP=ops[1], WHO=7, HOURS=2, GOOD=1, DAY="2026-05-06")
        for op in ops[2:]:
            does("on to the next step", "WORKED", "0 pieces still to come out", STEP=op, WHO=8, HOURS=1, GOOD=1, DAY="2026-05-06")

        # ---- what it made. One pump took half of the parts: 130 + 62 + 14.645 + 3.25, and is worth 340. The seal kits left cost 1.01 x 14.50 = 14.65
        refuses("more than passed the last step", "MADE", "1 good piece of", ORDER=wo, GOOD=2)
        does("the first pump", "MADE", "1 piece still to be made", ORDER=wo, DAY="2026-05-07")
        check(shelf(15) == [["1", 4], ["3", 3]] and sum(x[1] for x in lines("WF-260001")) == 0 and lines("WF-260001")[0] == ["3", 340], "it is on the shelf at standard cost, and the entry balances", (shelf(15), lines("WF-260001")))
        agrees("after the first pump", 1184.5 + 130 + 62 + 14.65)
        does("the other is scrapped", "WORKED", "This step is done", STEP=ops[1], WHO=7, HOURS=1, SCRAP=1, DAY="2026-05-07")
        refuses("a carton is missing", "MADE", "2 pieces need 2 of PKG-CARTON", ORDER=wo, DAY="2026-05-08")
        ask(change=[("UPDATE CASCADE_Stock_Levels SET Qty_OnHand = 50 WHERE Item_ID = 10 AND Warehouse_ID = 1", 1)])
        does("the last carton", "PARTS", "It has all its parts", ORDER=wo, DAY="2026-05-08")
        refuses("it has them all", "PARTS", "has all its parts", ORDER=wo)
        does("the scrapped pump", "MADE", "The work order is completed", ORDER=wo, DAY="2026-05-08")
        check(lines("WF-260002")[0] == ["11", 340] and shelf(15) == [["1", 4], ["3", 3]], "it is written off, and the shelf is as it was", (lines("WF-260002"), shelf(15)))
        refuses("it is completed", "MADE", "is COMPLETED", ORDER=wo)
        agrees("after the run", 1184.5)
        row = next(r for r in flat(ask(g.VIEWS["v_Production_Runs"][2])[0]) if r[0] == "WO-260008")
        # 9 h x 85 + 3 h x 62 + 1 h x 70 + 1 h x 42 = 1063
        check(row == ["WO-260008", "RP-200", "COMPLETED", "2026-05-14", 2, 1, 1, 14, 1063, 419.79, 340, 340], "the report has the run as by hand", row)

        # V1's order 6 was given parts for 3 valves and made 4. Of 3 more of each, one is for a valve that is done: 2 x 153 waits, and 153 does not
        refuses("parts were not given", "MADE", "Give it its parts first", ORDER=6)
        does("V1's valves", "PARTS", "It has all its parts", ORDER=6, DAY="2026-05-09")
        check(lines("WP-260003") == [["4", 306], ["12", 153], ["3", -459]], "a part of a finished piece does not wait in process", lines("WP-260003"))
        does("the scrap nobody had written off", "MADE", "1 scrapped", ORDER=6, DAY="2026-05-09")
        agrees("at the end", 1184.5 + 153)
        (home / "check.dts").write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES")] + [
            f"SET PATH LMDB {(home / 'data').as_posix()}", "DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", "? GLCHECK()"]) + "\n", encoding="utf-8")
        said = subprocess.run([str(program), "--script", str(home / "check.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120).stdout
        check("OK: 20 entries" in said, "the ledger's own check finds nothing wrong", said[-400:])

        # GLPOST itself says no: a line of the next entry is there already, without a head. The parts must not be gone
        ask(change=[("INSERT INTO CASCADE_GL_Journal (Entry_Date, Account_ID, Debit, Credit, Source_Module, Source_Ref, Period) VALUES ('2026-05-20', 3, 1, 0, 'MANUFACTURING', 'WP-260004', '2026-05')", 1)])
        refuses("the ledger refuses the entry", "PARTS", "no header", ORDER=1, DAY="2026-05-20")

        names = sorted({b[3] for f in dict(g.MENUS)["P&roduction"] for b in g.FORMS[f][5] if b[3]})
        boxes = dict(zip(names, ask(*(g.CHOICES[n] for n in names))))
        check(all(boxes.values()), "every box offers something", [n for n in names if not boxes[n]])
        check([r[0] for r in boxes["C_Making"]] == ["1", "2", "4", "6"] and [r[0] for r in boxes["C_Made"]] == ["14", "16", "15", "11", "12"] and wo not in [r[0] for r in boxes["C_Need_Parts"]], "the boxes offer only what can be done", boxes)

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
