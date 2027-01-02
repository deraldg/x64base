#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's material management keeps its rules, and that its forms write whole steps or nothing
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's material management (systems/cascade_erp/scripts/cascade_materials.py and cascade_places.py), without a window.

    python cascade_materials_test.py <dottalkpp>   every input form of material management, and what the other modules take out of bins and lots, through the app's own work.py, on a copy in a temporary folder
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
from cascade_signed_in import EVERYBODY, signed_in  # noqa: E402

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
            data = AppEngine(Keyholder.T, DATA, program, dbf.as_posix(), (home / "data").as_posix(), False)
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

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Lots", "Stock_Counts", "Inventory_Movements", "Stock_Trail", "GL_Journal", "GL_Entries")] + [
            "SELECT SUM(Qty_OnHand) FROM CASCADE_Stock_Levels", "SELECT Place_ID, Qty_Here FROM CASCADE_Stock_Places ORDER BY Place_ID", "SELECT Lot_ID, Status FROM CASCADE_Lots ORDER BY Lot_ID",
            "SELECT Count_ID, Status FROM CASCADE_Stock_Counts ORDER BY Count_ID", "SELECT Count_Line_ID, Qty_Counted, Counted_Date FROM CASCADE_Count_Lines ORDER BY Count_Line_ID"]

        def refuses(why, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, **fields)
            check(first == "NO" and says in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: refused, {why}", first + " " + rest)

        flat = lambda rows: [[float(x) if re.fullmatch(r"-?\d+\.\d+", x or "") else x or "" for x in r] for r in rows]  # noqa: E731
        lines = lambda ref: [[r[0], round(r[1] - r[2], 2)] for r in flat(ask(f"SELECT Account_ID, Debit, Credit FROM CASCADE_GL_Journal WHERE Source_Ref = '{ref}' ORDER BY Journal_ID")[0])]  # noqa: E731
        shelf = lambda item: {r[0]: r[1] for r in flat(ask(f"SELECT Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item}")[0])}  # noqa: E731
        view = lambda name: flat(ask(g.VIEWS[name][2])[0])  # noqa: E731

        def places(item):
            """{(warehouse, bin code, lot): how many}, and what is not put away"""
            return {(r[0], r[1], r[2]): r[3] for r in flat(ask("SELECT p.Warehouse_ID, COALESCE(b.Bin_Code, '') AS Bin, COALESCE(l.Lot_Number, '') AS Lot, p.Qty_Here FROM CASCADE_Stock_Places p LEFT JOIN CASCADE_Bins b ON b.Bin_ID = p.Bin_ID "
                                                               f"LEFT JOIN CASCADE_Lots l ON l.Lot_ID = p.Lot_ID WHERE p.Item_ID = {item} AND p.Qty_Here > 0")[0])}

        def agrees(when, want):
            """Stock Differences, in the books and by the trail."""
            got = [[round(x, 2) for x in r[3:6]] for r in view("v_Books_Match") if r[0] == "5400"]
            check(got == [[want, want, 0]], f"books and papers agree {when}", got)

        MOTOR, MAIN, SHIP = 5, 1, 3
        where = view("v_Where_Stock_Is")
        check(len(where) == 26 and all(r[3] == r[4] and r[5] == 0 for r in where), "at the start all goods are in the bins V1 names", where)
        agrees("at the start", 0)

        # ---- goods come in, and are put away: 10 motors, 6 of lot M-1 and 4 of lot M-2, which expires first
        refuses("nothing waits", "PUTAWAY", "is put away", ITEM=MOTOR, BIN=5, DAY="2026-04-02")
        does("ten motors", "RECEIVE", LINE=7)
        refuses("a bin of another warehouse", "PUTAWAY", "in another warehouse", ITEM=MOTOR, BIN=20, DAY="2026-04-02")
        refuses("no bin and no lot", "PUTAWAY", "which bin, which lot", ITEM=MOTOR, DAY="2026-04-02")
        refuses("more than came", "PUTAWAY", "10 of RAW-MOTOR-1HP are not put away", ITEM=MOTOR, QTY=11, BIN=5, DAY="2026-04-02")
        refuses("it expires before it was made", "PUTAWAY", "before it was made", ITEM=MOTOR, NUMBER="M-1", MADE="2026-03-01", EXPIRES="2026-02-01", DAY="2026-04-02")
        before = ask(*watched)
        first, rest = form("PUTAWAY", 1, ITEM=MOTOR, QTY=6, BIN=5, NUMBER="M-1", DAY="2026-04-02")
        check(first == "OK" and ask(*watched) == before, "putting away can be tried, and nothing is written", first + " " + rest)
        does("six in a bin, of a new lot", "PUTAWAY", "4 are still not put away", ITEM=MOTOR, QTY=6, BIN=5, NUMBER="M-1", EXPIRES="2026-12-31", DAY="2026-04-02")
        refuses("the lot is there already", "PUTAWAY", "has a lot M-1 already", ITEM=MOTOR, NUMBER="m-1", DAY="2026-04-02")
        does("the rest, of a lot in no bin", "PUTAWAY", "All of it is put away", ITEM=MOTOR, NUMBER="M-2", EXPIRES="2026-06-30", DAY="2026-04-02")
        check(places(MOTOR) == {("1", "A-05", ""): 55, ("1", "A-05", "M-1"): 6, ("1", "", "M-2"): 4} and shelf(MOTOR) == {"1": 65}, "the bins and lots add up to the shelf", (places(MOTOR), shelf(MOTOR)))

        # ---- what leaves: never from a lot on hold, else from the lot that expires first
        does("lot M-2", "HOLD", "is on hold: 4 of it are here", LOT=2)
        refuses("it is on hold", "HOLD", "on hold already", LOT=2)
        check([r[2] for r in view("v_Supply_Outlook") if r[0] == "RAW-MOTOR-1HP"] == [61], "the supply outlook leaves out the lot on hold")
        refuses("four are on hold", "SEND", "61 of RAW-MOTOR-1HP may leave, not 62: lot M-2 is on hold", FROM=MAIN, TO=SHIP, PART1=MOTOR, QTY1=62, DAY="2026-04-03")
        does("five motors to the dock", "SEND", FROM=MAIN, TO=SHIP, PART1=MOTOR, QTY1=5, DAY="2026-04-03")
        check(places(MOTOR) == {("1", "A-05", ""): 55, ("1", "A-05", "M-1"): 1, ("1", "", "M-2"): 4}, "they are of lot M-1", places(MOTOR))
        transfer = ask("SELECT MAX(Transfer_ID) FROM CASCADE_Stock_Transfers")[0][0][0]
        does("the five", "ARRIVED", TRANSFER=transfer)
        check(places(MOTOR).get(("3", "", "M-1")) == 5 and shelf(MOTOR) == {"1": 60, "3": 5}, "they still are, in no bin yet", (places(MOTOR), shelf(MOTOR)))
        does("lot M-2", "HOLD", "is good again", LOT=2, RELEASE=1)
        does("three drive units", "RUN", ITEM=14, QTY=3, DAY="2026-05-04")
        wo = ask("SELECT MAX(WO_ID) FROM CASCADE_Work_Orders")[0][0][0]
        does("their parts", "PARTS", "It has all its parts", ORDER=wo)
        check(places(MOTOR)["1", "", "M-2"] == 1 and places(MOTOR)["1", "A-05", "M-1"] == 1, "its motors are of the lot that expires first", places(MOTOR))
        # the three are finished, and a customer takes the dock's five old ones and one of them. Nobody types a lot, and the motor is found at the customer
        for op, in ask(f"SELECT WO_Op_ID FROM CASCADE_WO_Operations WHERE WO_ID = {wo} ORDER BY Step_Number")[0]:
            does("three through a step", "WORKED", STEP=op, WHO=6, HOURS=1, GOOD=3, DAY="2026-05-04")
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'CLOSED' WHERE Period = '2026-05'", 1)])
        refuses("the month is closed, and its lot is not left behind", "MADE", "books of 2026-05 are closed", ORDER=wo, PLACE=SHIP, DAY="2026-05-04")
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'OPEN' WHERE Period = '2026-05'", 1)])
        does("all three", "MADE", "on the shelf of Shipping Staging, lot WO-", ORDER=wo, PLACE=SHIP, DAY="2026-05-04")
        check(places(14)["3", "", "WO-260007"] == 3, "what a run made is a lot with its number", places(14))
        refuses("nobody tested it", "SEND", "lot WO-260007 still has to pass a test", FROM=SHIP, TO=MAIN, PART1=14, QTY1=6, DAY="2026-05-04")
        does("the lot of drive units", "TESTED", "has passed all it has to, and can leave", LOT=ask("SELECT Lot_ID FROM CASCADE_Lots WHERE Lot_Number = 'WO-260007'")[0][0][0], TEST=4, VALUE=7.5, DAY="2026-05-04")
        does("six to a customer", "SELL", CUSTOMER=3, PART1=14, QTY1=6, DAY="2026-05-04", ANYWAY=1)
        does("they leave", "SHIP", ORDER=ask("SELECT MAX(SO_ID) FROM CASCADE_Sales_Orders")[0][0][0], DAY="2026-05-04")
        first, rest = form("HOLD", LOT=2)
        check(first == "OK" and "3 into WO-260007" in rest and "which made lot WO-260007 of PDU-100: 2 are here" in rest and "1 to " in rest and "SO-2600" in rest, "a bad lot of motors is followed through what was made of it to the customer", first + " " + rest)
        does("and good again", "HOLD", LOT=2, RELEASE=1)
        # 52 + 5 (an order for the run above does not take more) : on 2026-07-02 the last one of M-2 has expired
        refuses("a lot that expired", "SEND", "56 of RAW-MOTOR-1HP may leave, not 57: lot M-2 expired on 2026-06-30", FROM=MAIN, TO=SHIP, PART1=MOTOR, QTY1=57, DAY="2026-07-02")

        # ---- bins
        motors = ask("SELECT Place_ID FROM CASCADE_Stock_Places WHERE Lot_ID = 1 AND Warehouse_ID = 3")[0][0][0]
        refuses("a bin of another warehouse", "MOVE", "in another warehouse", SPOT=motors, BIN=5, DAY="2026-05-05")
        refuses("more than are there", "MOVE", "5 of RAW-MOTOR-1HP are there", SPOT=motors, BIN=24, QTY=6, DAY="2026-05-05")
        does("into a bin of the dock", "MOVE", "lot M-1 to bin S-14, lot M-1", SPOT=motors, BIN=24, DAY="2026-05-05")
        check(places(MOTOR).get(("3", "S-14", "M-1")) == 5 and ("3", "", "M-1") not in places(MOTOR), "the lot went with them", places(MOTOR))

        # ---- an adjustment. 2 motors at 185
        refuses("no change", "ADJUST", "cannot be 0", ITEM=MOTOR, PLACE=MAIN, CHANGE=0, WHY=2, WHO=9, DAY="2026-05-06")
        refuses("they are in bins", "ADJUST", "Say which bin or lot", ITEM=MOTOR, PLACE=MAIN, CHANGE=-2, WHY=2, WHO=9, DAY="2026-05-06")
        refuses("the bin is of something else", "ADJUST", "is in that bin or lot", ITEM=MOTOR, PLACE=MAIN, SPOT=1, CHANGE=-2, WHY=2, WHO=9, DAY="2026-05-06")
        refuses("more than are there", "ADJUST", "55 are there now", ITEM=MOTOR, PLACE=MAIN, SPOT=5, CHANGE=-56, WHY=2, WHO=9, DAY="2026-05-06")
        refuses("a service", "ADJUST", "is a service", ITEM=18, PLACE=MAIN, CHANGE=1, WHY=4, WHO=9, DAY="2026-05-06")
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'CLOSED' WHERE Period = '2026-05'", 1)])
        refuses("the month is closed", "ADJUST", "books of 2026-05 are closed", ITEM=MOTOR, PLACE=MAIN, SPOT=5, CHANGE=-2, WHY=2, WHO=9, DAY="2026-05-06")
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'OPEN' WHERE Period = '2026-05'", 1)])
        before = ask(*watched)
        first, rest = form("ADJUST", 1, ITEM=MOTOR, PLACE=MAIN, SPOT=5, CHANGE=-2, WHY=2, WHO=9, DAY="2026-05-06")
        check(first == "OK" and "debit  5400 Stock Differences: $370.00" in rest and ask(*watched) == before, "an adjustment can be tried: it shows the entry, and nothing is written", first + " " + rest)
        does("two damaged motors", "ADJUST", "Damaged, says June Rivera", ITEM=MOTOR, SPOT=5, CHANGE=-2, WHY=2, WHO=9, DAY="2026-05-06")
        check(lines("SD-260001") == [["3", -370], ["14", 370]] and shelf(MOTOR)["1"] == 55, "they are off the shelf and in the books", (lines("SD-260001"), shelf(MOTOR)))
        agrees("after it", 370)

        # ---- a count of the dock: 2 drive units, 3 pumps, 4 valves, 5 motors
        does("the dock", "COUNT", "4 lines to count", PLACE=SHIP, DAY="2026-05-10")
        refuses("one at a time", "COUNT", "being counted already", PLACE=SHIP, DAY="2026-05-10")
        count = ask("SELECT Count_ID FROM CASCADE_Stock_Counts")[0][0][0]
        at = {r[1]: r[0] for r in ask(f"SELECT Count_Line_ID, Item_ID FROM CASCADE_Count_Lines WHERE Count_ID = {count}")[0]}
        refuses("nobody says why", "COUNTED", "The books say 3 of RP-200, and you counted 2", COUNT=count, LINE=at["15"], QTY=2, WHO=9)
        refuses("a line and something else", "COUNTED", "not both", COUNT=count, LINE=at["15"], ITEM=10, QTY=2, WHO=9)
        refuses("before it began", "COUNTED", "before the count began", COUNT=count, LINE=at["14"], QTY=5, WHO=9, DAY="2026-05-09")
        does("drive units", "COUNTED", "As the books say", COUNT=count, LINE=at["14"], QTY=2, WHO=9)
        does("pumps", "COUNTED", "1 fewer than the books say: Lost", COUNT=count, LINE=at["15"], QTY=2, WHO=9, WHY=3)
        does("a drive unit goes to the main warehouse", "SEND", FROM=SHIP, TO=MAIN, PART1=14, QTY1=1, DAY="2026-05-10")
        does("three valves leave for a customer", "SHIP", ORDER=3, DAY="2026-05-10")
        does("the valves that are left", "COUNTED", "As the books say", COUNT=count, LINE=at["16"], QTY=1, WHO=9)
        refuses("a line is not counted", "FINISH", "1 of its 4 lines are not counted", COUNT=count, WHO=5)
        does("motors", "COUNTED", "1 more than the books say: Found again", COUNT=count, LINE=at["5"], QTY=6, WHO=9, WHY=4)
        does("cartons nobody knew of", "COUNTED", "Every line is counted", COUNT=count, ITEM=10, QTY=12, WHO=9, WHY=4)
        check(shelf(15)["3"] == 3 and "3" not in shelf(10), "no stock has changed yet", (shelf(15), shelf(10)))
        refuses("who counted approves", "FINISH", "somebody else must approve", COUNT=count, WHO=9)
        does("somebody else", "FINISH", "5 lines counted, 3 with a difference", COUNT=count, WHO=5)
        # 1 pump 340 less, 1 motor 185 more, 12 cartons 3.25 more: 116 less
        check(lines("SD-260002") == [["3", -116], ["14", 116]], "one entry for all of it", lines("SD-260002"))
        check([shelf(i)["3"] for i in (14, 15, 16, 5, 10)] == [1, 2, 1, 6, 12] and places(MOTOR)["3", "S-14", "M-1"] == 6, "the differences are on the shelf, and what moved while it was counted stays right", [shelf(i) for i in (14, 15, 16, 5, 10)])
        check(ask("SELECT COUNT(*) FROM CASCADE_Stock_Levels WHERE Warehouse_ID = 3 AND Last_Count_Date = '2026-05-10'")[0] == [["4"]], "the shelf says when it was counted")
        agrees("after the count", 486)
        refuses("it is done", "FINISH", "is DONE", COUNT=count, WHO=5)
        does("the quality hold", "COUNT", "6 lines to count", PLACE=2, DAY="2026-05-11")
        does("nobody counted", "FINISH", "is cancelled", COUNT=int(count) + 1, WHO=5, LEAVE=1)

        # ---- the lists and reports
        trail = [r[4:] for r in view("v_Stock_Trail")]
        check(["2026-05-10", "TAKEN", "PV-300", "", "S-16", -3, "SO-260003"] in [r[:7] for r in trail] and any(r[2] == "RAW-MOTOR-1HP" and r[3] == "M-2" and r[5] == -3 and r[6].startswith("WO-") for r in trail), "the trail says which bin and lot went to which order", trail)
        where = view("v_Where_Stock_Is")
        check(all(abs(r[3] - r[4] - r[5]) < 1e-6 and r[5] >= 0 for r in where) and [r[5] for r in where if r[0] == "PKG-CARTON" and r[2] == "Shipping Staging"] == [12], "every shelf is its bins, its lots and what is not put away", where)
        check(len(view("v_Count_Lines")) == 11 and [r[7] for r in view("v_Lots")] == [7, 1, 1] and view("v_Stock_Places"), "the lists of counts, lots and places", (view("v_Count_Lines"), view("v_Lots")))
        (home / "check.dts").write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES")] + [
            f"SET PATH LMDB {(home / 'data').as_posix()}", "DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", "? GLCHECK()"]) + "\n", encoding="utf-8")
        said = subprocess.run([str(program), "--script", str(home / "check.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120).stdout
        check("OK:" in said and "REFUSED" not in said, "the ledger's own check finds nothing wrong", said[-400:])

        # GLPOST itself says no: a line of the next entry is there already, without a head. The stock must not change
        ask(change=[("INSERT INTO CASCADE_GL_Journal (Entry_Date, Account_ID, Debit, Credit, Source_Module, Source_Ref, Period) VALUES ('2026-05-20', 3, 1, 0, 'MATERIALS', 'SD-260003', '2026-05')", 1)])
        refuses("the ledger refuses the entry", "ADJUST", "no header", ITEM=MOTOR, PLACE=MAIN, SPOT=5, CHANGE=-1, WHY=2, WHO=9, DAY="2026-05-20")

        does("the main warehouse", "COUNT", PLACE=MAIN, DAY="2026-05-21")
        names = sorted({b[3] for f in dict(g.MENUS)["Ma&terial management"] for b in g.FORMS[f][5] if b[3]})
        boxes = dict(zip(names, ask(*(g.CHOICES[n] for n in names))))
        check(all(boxes.values()), "every box offers something", [n for n in names if not boxes[n]])

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
