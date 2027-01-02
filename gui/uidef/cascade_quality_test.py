#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's quality tests and faults keep their rules, that nothing leaves that should wait, and that stock and books agree
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's quality (systems/cascade_erp/scripts/cascade_quality.py), without a window.

    python cascade_quality_test.py <dottalkpp>   every input form of it: what is tested, results, faults, what somebody decides and what is done after, through the app's own work.py, on a copy in a temporary folder
Nothing is written in the tree. The amounts were worked by hand from V1's standard costs.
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
from company_kit.app_desk import AppEngine  # noqa: E402
from cascade_rights import Keyholder  # noqa: E402
from cascade_signed_in import EVERYBODY, sign, signed_in  # noqa: E402

QUALITY = ("TESTPLAN", "TESTED", "FAULT", "DECIDE", "FOLLOW", "FOLLOWED")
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
            by = fields.pop("BY", 0)
            fields = signed_in(home, name, fields)
            if by:
                sign(home, by)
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

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Quality_Results", "Inventory_Movements", "Stock_Trail", "GL_Journal", "GL_Entries", "Step_Log")] + [
            "SELECT Lot_ID, Lot_Number, Status FROM CASCADE_Lots ORDER BY Lot_ID", "SELECT * FROM CASCADE_Faults ORDER BY Fault_ID", "SELECT * FROM CASCADE_Follow_Ups ORDER BY Follow_Up_ID", "SELECT * FROM CASCADE_Quality_Tests ORDER BY Test_ID",
            "SELECT SUM(Counts) FROM CASCADE_Quality_Results", "SELECT SUM(Qty_OnHand) FROM CASCADE_Stock_Levels", "SELECT Place_ID, Qty_Here FROM CASCADE_Stock_Places ORDER BY Place_ID"]

        def refuses(why, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, **fields)
            check(first == "NO" and says in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: refused, {why}", first + " " + rest)

        def tries(what, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, 1, **fields)
            check(first == "OK" and "Only tried" in rest and says in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: {what} can be tried, and nothing is written", first + " " + rest)

        flat = lambda rows: [[float(x) if re.fullmatch(r"-?\d+\.\d+", x or "") else x for x in r] for r in rows]  # noqa: E731
        view = lambda name: flat(ask(g.VIEWS[name][2])[0])  # noqa: E731
        one = lambda q: ask(q)[0][0][0]  # noqa: E731

        def entry(ref, company, *lines):
            """An entry of a company: (account code, debit less credit)."""
            got = flat(ask("SELECT a.Account_Code, j.Debit - j.Credit AS Q, e.Company_ID FROM CASCADE_GL_Journal j JOIN CASCADE_GL_Entries e ON e.Source_Module = j.Source_Module AND e.Source_Ref = j.Source_Ref "
                           f"JOIN CASCADE_GL_Accounts a ON a.Account_ID = j.Account_ID WHERE j.Source_Ref = '{ref}' ORDER BY Account_Code")[0])
            check([[a, round(float(q), 2), c] for a, q, c in got] == [[a, q, str(company)] for a, q in sorted(lines)], f"{ref} is in the books of company {company} as by hand", got)

        def agrees(when):
            rows = view("v_Books_Match")
            check(len(rows) >= 11 and not [r for r in rows if abs(r[5]) > .004], f"books and papers agree {when}, in every company", rows)
            sums = {}
            for r in view("v_Company_Books"):
                sums[r[0]] = sums.get(r[0], 0) + r[3] - r[4]
            check(all(abs(v) < .005 for v in sums.values()), f"the books of each company balance {when}", sums)

        agrees("at the start")
        newest = lambda table, key: one(f"SELECT MAX({key}) FROM CASCADE_{table}")  # noqa: E731
        lot_of = lambda no: one(f"SELECT Lot_ID FROM CASCADE_Lots WHERE Lot_Number = '{no}'")  # noqa: E731
        state = lambda no: one(f"SELECT Status FROM CASCADE_Lots WHERE Lot_Number = '{no}'")  # noqa: E731
        fault_of = lambda n: flat(ask(f"SELECT Fault_Number, Status, Decision, Qty_Affected, Qty_Scrapped, Books_Value, Employee_ID, By_Employee_ID FROM CASCADE_Faults WHERE Fault_ID = {n}")[0])[0]  # noqa: E731
        here = lambda no: {w: q for w, q in flat(ask(f"SELECT p.Warehouse_ID, SUM(p.Qty_Here) AS Q FROM CASCADE_Stock_Places p JOIN CASCADE_Lots l ON l.Lot_ID = p.Lot_ID WHERE l.Lot_Number = '{no}' AND p.Qty_Here > 0 GROUP BY p.Warehouse_ID")[0])}  # noqa: E731
        shelf = lambda item: dict(flat(ask(f"SELECT Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item} ORDER BY Warehouse_ID")[0]))  # noqa: E731
        usable = lambda sku: next(r[2] for r in view("v_Supply_Outlook") if r[0] == sku)  # noqa: E731
        offered = set()
        BEARING, PUMP, VALVE, MAIN, HOLD = 4, 15, 16, 1, 2

        def look():
            """Notes which boxes of the forms have something to offer now."""
            names = sorted({b[3] for f in QUALITY for b in g.FORMS[f][5] if b[3]} - offered)
            offered.update(n for n, rows in zip(names, ask(*(g.CHOICES[n] for n in names))) if rows)

        # ---- 60 bearings come, 40 and 20. Each delivery is a lot, and waits
        sku = one("SELECT SKU FROM CASCADE_Items WHERE Item_ID = 4")
        old = usable(sku)
        does("sixty bearings", "REQUEST", "", WHO=16, PART1=BEARING, QTY1=60, DAY="2026-04-01")
        does("sixty bearings", "APPROVE", "", REQUEST=newest("Purchase_Requests", "Request_ID"), WHO=3)
        line, no = newest("PO_Lines", "POLine_ID"), one(f"SELECT PO_Number FROM CASCADE_Purchase_Orders WHERE PO_ID = {newest('Purchase_Orders', 'PO_ID')}")
        tries("forty", "RECEIVE", f"Nothing of lot {no}-R1 leaves until it has passed: Incoming Bearing OD", LINE=line, QTY=40, PLACE=MAIN, DAY="2026-04-10")
        does("forty", "RECEIVE", f"Nothing of lot {no}-R1 leaves until it has passed: Incoming Bearing OD", LINE=line, QTY=40, PLACE=MAIN, DAY="2026-04-10")
        does("twenty", "RECEIVE", f"lot {no}-R2", LINE=line, QTY=20, PLACE=MAIN, DAY="2026-04-12")
        r1, r2 = f"{no}-R1", f"{no}-R2"
        check((state(r1), state(r2), here(r1), here(r2)) == ("TEST", "TEST", {"1": 40.0}, {"1": 20.0}), "two lots wait")
        check(usable(sku) == old, "the supply outlook leaves them out", (usable(sku), old))
        check([[r[2], r[6], r[7]] for r in view("v_To_Test")] == [[r1, 40.0, "Incoming Bearing OD"], [r2, 20.0, "Incoming Bearing OD"]], "the list says which lots wait for what", view("v_To_Test"))
        there = shelf(BEARING)["1"]
        refuses("not tested yet", "SEND", "still has to pass a test", FROM=MAIN, TO=3, PART1=BEARING, QTY1=there, DAY="2026-04-13")
        refuses("a hand does not take the place of a test", "HOLD", "It still has to pass: Incoming Bearing OD", LOT=lot_of(r1), RELEASE=1)
        look()

        # ---- results. The limits say what is good: 51.95 to 52.05
        refuses("a test of something else", "TESTED", "that test is of", LOT=lot_of(r1), TEST=2, VALUE=20, DAY="2026-04-13")
        refuses("before it came", "TESTED", "before the lot was there", LOT=lot_of(r1), TEST=1, VALUE=52, DAY="2026-04-09")
        refuses("which lot", "TESTED", "say which lot", TEST=1, VALUE=52, DAY="2026-04-13")
        refuses("nothing measured", "TESTED", "Say how much", LOT=lot_of(r1), TEST=1, DAY="2026-04-13")
        tries("a good lot", "TESTED", "has passed all it has to, and can leave", LOT=lot_of(r1), TEST=1, VALUE=52, DAY="2026-04-13")
        does("a good lot", "TESTED", "has passed all it has to, and can leave", LOT=lot_of(r1), TEST=1, VALUE=52, DAY="2026-04-13")
        check(state(r1) == "GOOD" and usable(sku) == old + 40, "it can leave")
        does("a lot that is too wide", "TESTED", "FAILED", LOT=lot_of(r2), TEST=1, VALUE=52.08, NOTE="five of them", DAY="2026-04-13")
        bad = newest("Faults", "Fault_ID")
        check(fault_of(bad) == ["FT-260003", "OPEN", "", 20.0, 0.0, 0.0, "10", "0"], "a fault is open for all twenty", fault_of(bad))
        refuses("it has to leave", "SEND", "has a fault, FT-260003", FROM=MAIN, TO=3, PART1=BEARING, QTY1=there, DAY="2026-04-14")
        refuses("another try does not make it good", "TESTED", "failed this test already", LOT=lot_of(r2), TEST=1, VALUE=52, DAY="2026-04-14")
        refuses("a hand does not make it good", "HOLD", "has an open fault, FT-260003", LOT=lot_of(r2), RELEASE=1)
        refuses("one fault at a time", "FAULT", "has an open fault already", LOT=lot_of(r2), KIND=4, WHAT="Rust", DAY="2026-04-14")
        check("It is not the first of this kind: FT-260001" in form("FOLLOW", 1, FAULT=bad, WHAT="x", WHO=10, DUE="2026-05-01", DAY="2026-04-14")[1], "it says that it happened before, and what did not help")
        check("Measure five bearings" in form("FOLLOW", 1, FAULT=bad, WHAT="x", WHO=10, DUE="2026-05-01", DAY="2026-04-14")[1], "and what was done then")

        # ---- somebody else decides: five are scrapped, fifteen are good. 5 x 8.25
        refuses("who found it decides", "DECIDE", "somebody else must decide", BY=10, FAULT=bad, WHAT="USE", DAY="2026-04-14")
        refuses("before it was found", "DECIDE", "before it was found", FAULT=bad, WHAT="USE", DAY="2026-04-12")
        refuses("more than are here", "DECIDE", "are here, not 21", FAULT=bad, WHAT="SCRAP", QTY=21, DAY="2026-04-14")
        refuses("they are here", "DECIDE", "Say what happens with them", FAULT=bad, WHAT="NONE", DAY="2026-04-14")
        refuses("a number beside something else", "DECIDE", "only for scrap", FAULT=bad, WHAT="USE", QTY=3, DAY="2026-04-14")
        refuses("nothing said", "DECIDE", "Say what happens", FAULT=bad, DAY="2026-04-14")
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'CLOSED' WHERE Period = '2026-04'", 1)])
        refuses("the month is closed", "DECIDE", "books of 2026-04 are closed", FAULT=bad, WHAT="SCRAP", QTY=5, DAY="2026-04-14")
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'OPEN' WHERE Period = '2026-04'", 1)])
        tries("five to scrap", "DECIDE", "The other 15 are good", FAULT=bad, WHAT="SCRAP", QTY=5, DAY="2026-04-14")
        does("five to scrap", "DECIDE", "Nobody has said yet what is done", FAULT=bad, WHAT="SCRAP", QTY=5, DAY="2026-04-14")
        entry("FS-260001", 1, ("1200", -41.25), ("5200", 41.25))
        check(fault_of(bad)[1:] == ["DONE", "SCRAP", 20.0, 5.0, 41.25, "10", "1"] and state(r2) == "GOOD" and here(r2) == {"1": 15.0} and shelf(BEARING)["1"] == there - 5, "fifteen are left, and can leave", (fault_of(bad), here(r2)))
        refuses("twice", "DECIDE", "decided about FT-260003 already", FAULT=bad, WHAT="USE", DAY="2026-04-14")
        agrees("after scrap")

        # ---- so that it does not happen again
        refuses("due before today", "FOLLOW", "before today", FAULT=bad, WHAT="Ask the vendor", WHO=10, DUE="2026-04-01", DAY="2026-04-14")
        does("somebody asks the vendor", "FOLLOW", "Victor Chen does this by 2026-04-20", FAULT=bad, WHAT="Ask the vendor for their own measurements", WHO=10, DUE="2026-04-20", DAY="2026-04-14")
        look()
        does("it waits for Victor", "WAITS", "due 2026-04-20: Ask the vendor", BY=10, DAY="2026-04-15")
        after = newest("Follow_Ups", "Follow_Up_ID")
        does("it is done", "FOLLOWED", "Done on 2026-04-16", FOLLOWUP=after, DAY="2026-04-16", BY=10)
        refuses("twice", "FOLLOWED", "was done on 2026-04-16", FOLLOWUP=after, DAY="2026-04-17")
        check([r[8] for r in view("v_Follow_Ups")] == ["It did not come again so far", "not done yet", "No, it came again"], "the list says which of them helped", view("v_Follow_Ups"))

        # ---- six pumps: parts, work, and a lot that waits. 18 to 22 gallons a minute
        def pumps(many, day):
            does(f"{many} pumps", "RUN", "", ITEM=PUMP, QTY=many, DAY=day)
            wo = newest("Work_Orders", "WO_ID")
            does("their parts", "PARTS", "", ORDER=wo, DAY=day)
            for op, in ask(f"SELECT WO_Op_ID FROM CASCADE_WO_Operations WHERE WO_ID = {wo} ORDER BY Step_Number")[0]:
                form("WORKED", STEP=op, WHO=6, HOURS=1, GOOD=many, DAY=day)
            does("they are made", "MADE", "leaves until it has passed: Pump Flow Test", ORDER=wo, PLACE=MAIN, DAY=day)
            return one(f"SELECT WO_Number FROM CASCADE_Work_Orders WHERE WO_ID = {wo}")
        one_lot = pumps(2, "2026-05-04")
        does("by hand on hold", "HOLD", "on hold", LOT=lot_of(one_lot))
        does("and off it, but it still waits", "HOLD", "still has to pass: Pump Flow Test", LOT=lot_of(one_lot), RELEASE=1)
        check(state(one_lot) == "TEST", "it waits for its test again")
        does("good, and higher than the last", "TESTED", "can leave", LOT=lot_of(one_lot), TEST=2, VALUE=20.9, DAY="2026-05-04")
        two_lot = pumps(1, "2026-05-05")
        said = form("TESTED", LOT=lot_of(two_lot), TEST=2, VALUE=21.7, DAY="2026-05-05")
        check(said[0] == "OK" and "near the limit of 22" in said[1] and "the last three were 20.2, 20.9 and 21.7" in said[1], "one that passed is looked at: near a limit, and the third on its way there", said)

        # ---- somebody finds something later, when one is at a customer
        loose = sum(q for q, lot in flat(ask("SELECT Qty_Here, Lot_ID FROM CASCADE_Stock_Places WHERE Item_ID = 15 AND Warehouse_ID = 1")[0]) if not lot or float(lot) == 0)
        does("old pumps, and one of the new lot", "SELL", "", CUSTOMER=2, PART1=PUMP, QTY1=loose + 1, DAY="2026-05-06", ANYWAY=1)
        order = newest("Sales_Orders", "SO_ID")
        does("they go", "SHIP", "", ORDER=order, DAY="2026-05-06", PLACE=MAIN)
        check(here(one_lot) == {"1": 1.0}, "one of the lot is left", here(one_lot))
        refuses("what is wrong", "FAULT", "Say what is wrong", LOT=lot_of(one_lot), KIND=6, DAY="2026-05-07")
        refuses("no goods", "FAULT", "which item it is, or which lot", KIND=6, WHAT="Leaks", DAY="2026-05-07")
        refuses("of another item", "FAULT", "not of what you chose", LOT=lot_of(one_lot), ITEM=BEARING, KIND=6, WHAT="Leaks", DAY="2026-05-07")
        said = form("FAULT", LOT=lot_of(one_lot), KIND=6, WHAT="Leaks at the shaft", DAY="2026-05-07")
        check(said[0] == "OK" and "1 of it are here" in said[1] and "1 to " in said[1] and one(f"SELECT SO_Number FROM CASCADE_Sales_Orders WHERE SO_ID = {order}") in said[1], "a fault says which customer has the rest", said)
        leaks = newest("Faults", "Fault_ID")
        check(next(r[8] for r in view("v_Lots") if r[2] == one_lot) == fault_of(leaks)[0], "the list of lots shows it")
        refuses("we made it", "DECIDE", "We never bought RP-200", FAULT=leaks, WHAT="BACK", DAY="2026-05-07")
        does("test it again", "DECIDE", "The results so far do not count", FAULT=leaks, WHAT="TEST", DAY="2026-05-07")
        check(state(one_lot) == "TEST", "it waits for its test once more")
        does("now it fails", "TESTED", "Where the rest of it went", LOT=lot_of(one_lot), TEST=2, VALUE=12, DAY="2026-05-08")
        does("it can be used all the same", "DECIDE", "can be used as they are", FAULT=newest("Faults", "Fault_ID"), WHAT="USE", DAY="2026-05-08")
        check(state(one_lot) == "GOOD" and not ask("SELECT * FROM CASCADE_GL_Journal WHERE Source_Ref = 'FS-260002'")[0], "it can leave, and nothing is posted")

        # ---- two come back from the customer, one of the lot, and go to the quality hold
        sold = one(f"SELECT SOLine_ID FROM CASCADE_SO_Lines WHERE SO_ID = {order}")
        does("two", "AGREE", "", PART1=sold, QTY1=2, WHY=1, DAY="2026-05-10")
        back = newest("Return_Lines", "Return_Line_ID")
        does("one of the lot", "BACK", "until somebody decides about fault", LINE=back, QTY=1, LOT=lot_of(one_lot), WHO=11, DAY="2026-05-12")
        does("one of no lot", "BACK", "until somebody decides about fault", LINE=back, QTY=1, WHO=11, DAY="2026-05-12")
        first = one("SELECT MAX(Fault_ID) FROM CASCADE_Faults WHERE Lot_ID > 0 AND Warehouse_ID > 0")
        check(here(one_lot) == {"1": 1.0, "2": 1.0}, "one is on hold, and the other of its lot is not", here(one_lot))
        before = shelf(PUMP)
        does("it is good", "DECIDE", "1 go from the quality hold to Main Inventory", FAULT=first, WHAT="USE", DAY="2026-05-13")
        check(here(one_lot) == {"1": 2.0} and shelf(PUMP)["1"] == before["1"] + 1 and shelf(PUMP)["2"] == before["2"] - 1, "it is in the main warehouse, still of its lot", (here(one_lot), before, shelf(PUMP)))
        agrees("after goods left the hold")
        left = [r[0] for r in ask("SELECT Fault_ID FROM CASCADE_Faults WHERE Status = 'OPEN' AND Warehouse_ID > 0")[0]]
        for n in left:
            does("the other is not", "DECIDE", "1 are scrapped", FAULT=n, WHAT="SCRAP", DAY="2026-05-13")
            entry("FS-260002", 1, ("1200", -340.0), ("5200", 340.0))

        # ---- goods in the quality hold that nobody wrote down
        does("a valve goes on hold", "SEND", "", FROM=3, TO=HOLD, PART1=VALVE, QTY1=1, DAY="2026-05-13")
        does("it is there", "ARRIVED", "", TRANSFER=newest("Stock_Transfers", "Transfer_ID"))
        does("its seal is wrong", "FAULT", "stay in the quality hold", ITEM=VALVE, HELD=1, QTY=1, KIND=3, WHAT="Seal too small", DAY="2026-05-14")
        does("back to where they can leave from", "DECIDE", "can be put away", FAULT=newest("Faults", "Fault_ID"), WHAT="USE", DAY="2026-05-15")
        does("a fault of goods without a lot", "FAULT", "No goods are held for it", ITEM=VALVE, KIND=7, WHAT="Scratched, at a fair", DAY="2026-05-15")
        refuses("there is nothing to use", "DECIDE", "No goods are here", FAULT=newest("Faults", "Fault_ID"), WHAT="USE", DAY="2026-05-15")
        does("none are here", "DECIDE", "None are here", FAULT=newest("Faults", "Fault_ID"), WHAT="NONE", DAY="2026-05-15")

        # ---- back to the vendor
        does("the other bearings rust", "FAULT", "40 of it are here", LOT=lot_of(r1), KIND=4, WHAT="Rust", DAY="2026-05-15")
        does("they go back", "DECIDE", "go back to the vendor", FAULT=newest("Faults", "Fault_ID"), WHAT="BACK", DAY="2026-05-16")
        refuses("nobody may use them", "HOLD", "goes back to the vendor", LOT=lot_of(r1), RELEASE=1)
        spot = one(f"SELECT Place_ID FROM CASCADE_Stock_Places WHERE Lot_ID = {lot_of(r1)} AND Qty_Here > 0")
        does("they leave", "SENDBACK", r1, LINE=line, QTY=40, SPOT=spot, WHY=1, DAY="2026-05-17")
        agrees("after they went back")
        vendor = one(f"SELECT v.Vendor_Name FROM CASCADE_Purchase_Orders o JOIN CASCADE_Vendors v ON v.Vendor_ID = o.Vendor_ID WHERE o.PO_Number = '{no}'")
        check([r[3:5] for r in view("v_Vendor_Quality") if r[0] == vendor] == [[40.0, "2"]], "the report of vendors has both", view("v_Vendor_Quality"))

        # ---- what is tested
        refuses("no limits", "TESTPLAN", "A new test needs", ITEM=VALVE, NAME="Weight", WHEN="FINAL")
        refuses("the wrong way round", "TESTPLAN", "is more than the most", ITEM=VALVE, NAME="Weight", WHEN="FINAL", LEAST=5, MOST=4)
        refuses("a name twice", "TESTPLAN", "already", ITEM=VALVE, NAME="Valve Leak Test", WHEN="FINAL", LEAST=1, MOST=4)
        refuses("now and then, and each lot", "TESTPLAN", "holds no goods", ITEM=VALVE, NAME="Weight", WHEN="AUDIT", LEAST=1, MOST=4, MUST=1)
        does("a new one", "TESTPLAN", "Each lot waits from now on", ITEM=BEARING, NAME="Turns by hand", WHEN="INCOMING", LEAST=1, MOST=1, MUST=1)
        does("bearings", "REQUEST", "", WHO=16, PART1=BEARING, QTY1=50, DAY="2026-05-18")
        does("bearings", "APPROVE", "", REQUEST=newest("Purchase_Requests", "Request_ID"), WHO=3)
        does("they have to pass both", "RECEIVE", "Incoming Bearing OD, Turns by hand", LINE=newest("PO_Lines", "POLine_ID"), PLACE=MAIN, DAY="2026-05-20")
        r3, turns = newest("Lots", "Lot_ID"), newest("Quality_Tests", "Test_ID")
        refuses("a lot waits for it", "TESTPLAN", "still waits for this test", TEST=turns, MUST="")
        does("one of two", "TESTED", "still has to pass: Turns by hand", LOT=r3, TEST=1, VALUE=52, DAY="2026-05-20")
        rest = form("WAITS", BY=5, DAY="2026-05-20")[1]
        check("to be tested: Turns by hand" in rest, "what waits names the lot", rest)
        does("the other", "TESTED", "has passed all it has to", LOT=r3, TEST=turns, VALUE=1, DAY="2026-05-20")
        does("no lot waits for it any more", "TESTPLAN", "No goods wait for it", TEST=turns, MUST="")
        does("a look now and then", "TESTED", "passed", TEST=5, VALUE=20, DAY="2026-05-20")

        agrees("at the end")
        placed = ask("SELECT Item_ID, Warehouse_ID, SUM(Qty_Here) AS Q FROM CASCADE_Stock_Places GROUP BY Item_ID, Warehouse_ID")[0]
        levels = {(i, w): float(q) for i, w, q in ask("SELECT Item_ID, Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels")[0]}
        check(all(float(q) <= levels[i, w] + 1e-6 for i, w, q in placed), "no bin or lot holds more than its warehouse", placed)
        check(all(float(q) >= 0 for (q,) in ask("SELECT Qty_Here FROM CASCADE_Stock_Places")[0]), "no place holds less than nothing")
        trail = {i: float(q) for i, q in ask("SELECT Lot_ID, SUM(Qty) AS Q FROM CASCADE_Stock_Trail WHERE Lot_ID > 0 GROUP BY Lot_ID")[0]}
        check(all(abs(trail[i] - float(q)) < 1e-6 for i, q in ask("SELECT Lot_ID, SUM(Qty_Here) AS Q FROM CASCADE_Stock_Places WHERE Lot_ID > 0 GROUP BY Lot_ID")[0]), "each lot has what its trail says")
        for name in ("v_Quality_Tests", "v_Quality_Results", "v_Faults", "v_Follow_Ups", "v_Vendor_Quality", "v_Stock_Trail", "v_Lots", "v_Where_Stock_Is"):
            rows = view(name)
            check(bool(rows) and not any("UNMATCHED" in str(c) for r in rows for c in r), f"the list {name} has rows, each with all its names", rows[:3])
        check(all(r[10] for r in view("v_Stock_Trail") if r[5] in ("CAME IN", "SCRAPPED")), "the trail names the paper of each", view("v_Stock_Trail")[:5])

        (home / "check.dts").write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES")] + [
            f"SET PATH LMDB {(home / 'data').as_posix()}", "DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", "? GLCHECK()"]) + "\n", encoding="utf-8")
        said = subprocess.run([str(program), "--script", str(home / "check.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120).stdout
        check("OK:" in said and "REFUSED" not in said, "the ledger's own check finds nothing wrong", said[-400:])

        names = sorted({b[3] for f in QUALITY for b in g.FORMS[f][5] if b[3]})
        check(offered == set(names), "every box offered something when there was something to do", set(names) - offered)

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
