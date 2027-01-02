#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's sales keep their rules, and that its forms write whole steps or nothing
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's sales (systems/cascade_erp/scripts/cascade_sales.py), without a window.

    python cascade_sales_test.py <dottalkpp>   every input form of sales, through the app's own work.py, on a copy in a temporary folder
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
from cascade_quotes import Quoter  # noqa: E402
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

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Sales_Orders", "SO_Lines", "Shipments", "Shipment_Lines", "Inventory_Movements", "AR_Invoices", "AR_Payments", "GL_Journal", "GL_Entries")] + [
            "SELECT SUM(Qty_OnHand) FROM CASCADE_Stock_Levels", "SELECT SUM(Qty_Shipped) FROM CASCADE_SO_Lines", "SELECT SUM(Amount_Paid) FROM CASCADE_AR_Invoices", "SELECT SUM(Debit) FROM CASCADE_GL_Journal",
            "SELECT SO_ID, Status FROM CASCADE_Sales_Orders ORDER BY SO_ID", "SELECT Shipment_ID, Status FROM CASCADE_Shipments ORDER BY Shipment_ID"]

        def refuses(why, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, **fields)
            check(first == "NO" and says in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: refused, {why}", first + " " + rest)

        flat = lambda rows: [[float(x) if re.fullmatch(r"-?\d+\.\d+", x or "") else x for x in r] for r in rows]  # noqa: E731
        match = lambda no: next(r for r in flat(ask(g.VIEWS["v_Sales_Match"][2])[0]) if r[0] == no)[2:8]  # noqa: E731

        entry = lambda ref: flat(ask(f"SELECT Account_ID, Debit, Credit, Entry_Date, Period, Source_Module FROM CASCADE_GL_Journal WHERE Source_Ref = '{ref}' ORDER BY Journal_ID")[0])  # noqa: E731

        shelf = lambda item: flat(ask(f"SELECT Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item} AND Warehouse_ID <> 2 ORDER BY Warehouse_ID")[0])  # noqa: E731

        def agrees(when, owed, sold):
            """Accounts Receivable and Sales Revenue, in the books and by the papers."""
            got = [r[:2] + [round(x, 2) for x in r[3:6]] for r in flat(ask(g.VIEWS["v_Books_Match"][2])[0]) if r[0] in ("1100", "4000")]
            check(got == [["1100", "Accounts Receivable", owed, owed, 0], ["4000", "Sales Revenue", sold, sold, 0]], f"books and papers agree {when}", got)
            [[book]], papers = ask("SELECT SUM(Debit - Credit) FROM CASCADE_GL_Journal WHERE Account_ID = 9", "SELECT l.Qty_Shipped, i.Standard_Cost FROM CASCADE_SO_Lines l JOIN CASCADE_Items i ON i.Item_ID = l.Item_ID")
            check(abs(float(book) - sum(float(q) * float(c) for q, c in papers)) < .005, f"the cost of what was shipped is in the books {when}", book)

        # V1: 1640 + 786.5 + 1760 + 965 is not paid, and 7206.25 was invoiced
        agrees("at the start", 5151.5, 7206.25)

        # ---- an order. Blue River pays 620 for a pump from 3 on, and 640 for fewer; Alpha pays 895 for a drive unit, and 870 from 5 on
        sale = dict(CUSTOMER=2, PART1=15, QTY1=3, PART2=18, QTY2=2, DAY="2026-05-01", WANTED="2026-05-10", REP=12)
        before = ask(*watched)
        first, rest = form("SELL", 1, **sale)
        check(first == "OK" and "$2,110.00" in rest and ask(*watched) == before, "an order can be tried, and nothing is written", first + " " + rest)
        refuses("a part we do not sell", "SELL", "has no price", CUSTOMER=2, PART1=1, QTY1=1, DAY="2026-05-01")
        refuses("none of it", "SELL", "more than 0", CUSTOMER=2, PART1=15, QTY1=0, DAY="2026-05-01")
        refuses("wanted before it is ordered", "SELL", "before it is ordered", CUSTOMER=2, PART1=15, QTY1=1, DAY="2026-05-01", WANTED="2026-04-01")
        refuses("nobody we know", "SELL", "Choose a customer", CUSTOMER=99, PART1=15, QTY1=1, DAY="2026-05-01")
        # Blue River owes 786.50 and its one order is invoiced in full, so 55000 - 786.5 is free: 87 pumps at 620 are 53940, 88 are 54560
        refuses("over the credit limit", "SELL", "$55,346.50", CUSTOMER=2, PART1=15, QTY1=88, DAY="2026-05-01")
        ask(change=[("INSERT INTO CASCADE_Sales_Orders (SO_Number, Customer_ID, Status) VALUES ('X', 2, 'DRAFT')", 1), ("INSERT INTO CASCADE_Shipments (SO_ID, Status) VALUES (4, 'DRAFT')", 1)])
        ask(change=[("DELETE FROM CASCADE_Sales_Orders WHERE SO_Number = 'X'", 1), ("DELETE FROM CASCADE_Shipments WHERE Status = 'DRAFT'", 1)])      # so the engine skips a key of each
        does("three pumps and two hours", "SELL", "SO-260007", **sale)
        [[order, total, state, rep]], lines = ask("SELECT SO_ID, Total_Amount, Status, Sales_Rep_ID FROM CASCADE_Sales_Orders WHERE SO_Number = 'SO-260007'", "SELECT SO_ID, Item_ID, Qty_Ordered, Unit_Price, Line_Total FROM CASCADE_SO_Lines WHERE SOLine_ID > 12 ORDER BY Line_Number")
        check(float(total) == 2110 and [state, rep] == ["CONFIRMED", "12"] and flat(lines) == [[order, "15", 3, 620, 1860], [order, "18", 2, 125, 250]], "the order and its lines are as by hand", (order, total, state, lines))
        does("the same over the limit, when that is right", "SELL", "SO-260008", CUSTOMER=6, PART1=18, QTY1=1, DAY="2026-05-01", ANYWAY="Y")

        # ---- goods going out. Pumps: 3 in the main warehouse, 3 on the dock
        refuses("before it was ordered", "SHIP", "before it was ordered", ORDER=order, DAY="2026-04-01")
        refuses("how many, and not of what", "SHIP", "Say which line", ORDER=order, QTY=1)
        refuses("goods on hold", "SHIP", "may not be sold", ORDER=order, PLACE=2)
        refuses("a line of another order", "SHIP", "not on SO-260007", ORDER=order, LINE=1)
        pumps = ask(f"SELECT SOLine_ID FROM CASCADE_SO_Lines WHERE SO_ID = {order} AND Item_ID = 15")[0][0][0]
        refuses("more than is to go", "SHIP", "3 of RP-200 are still to go", ORDER=order, LINE=pumps, QTY=4)
        refuses("nothing was shipped yet", "BILL", "nothing to invoice", ORDER=order)
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'CLOSED' WHERE Period = '2026-05'", 1)])
        refuses("the month is closed", "SHIP", "books of 2026-05 are closed", ORDER=order)
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'OPEN' WHERE Period = '2026-05'", 1)])
        before = ask(*watched)
        first, rest = form("SHIP", 1, ORDER=order)
        check(first == "OK" and "Only tried" in rest and "debit  5000 Cost of Goods Sold: $1,020.00" in rest and ask(*watched) == before, "shipping can be tried: it shows the entry, and nothing is written", first + " " + rest)
        does("two pumps first", "SHIP", "1 of RP-200", ORDER=order, LINE=pumps, QTY=2, CARRIER=1, NUMBER="1Z-7", DAY="2026-05-09")
        box, sent, moved, [[state, left]] = ask(
            "SELECT Shipment_ID, SO_ID, Ship_Date, Carrier, Tracking_No, Warehouse_ID, Status FROM CASCADE_Shipments WHERE Shipment_ID > 4", "SELECT Shipment_ID, SOLine_ID, Qty_Shipped FROM CASCADE_Shipment_Lines WHERE Ship_Line_ID > 8",
            "SELECT Item_ID, Warehouse_ID, Movement_Type, Qty, Unit_Cost, Reference_Type, Reference_ID FROM CASCADE_Inventory_Movements WHERE Movement_Date = '2026-05-09'", f"SELECT Status, Ship_Date FROM CASCADE_Sales_Orders WHERE SO_ID = {order}")
        check([b[1:] for b in box] == [[order, "2026-05-09", "UPS Freight", "1Z-7", "3", "SHIPPED"]] and flat(sent) == [[box[0][0], pumps, 2]] and flat(moved) == [["15", "3", "ISSUE", -2, 340, "SO", order]] and state == "PICKING" and not left
              and shelf(15) == [["1", 3], ["3", 1]], "the shipment, its line, the shelf and the order agree", (box, sent, moved, state, left, shelf(15)))
        check(entry("SH-260001") == [["9", 680, 0, "2026-05-09", "2026-05", "SALES"], ["3", 0, 680, "2026-05-09", "2026-05", "SALES"]], "two at 340 dollars are in the books", entry("SH-260001"))
        does("what was shipped, and no more", "BILL", "$1,240.00, due 2026-06-08", ORDER=order)
        does("the last pump, and the hours with it", "SHIP", "All of the order has gone", ORDER=order)
        check(match("SO-260007") == ["SHIPPED", 2110, 2110, 1240, 0, 870], "orders, shipments and invoices compare as by hand", match("SO-260007"))
        refuses("it is all gone", "SHIP", "still to go", ORDER=order)
        refuses("before the goods left", "BILL", "before the goods left", ORDER=order, DAY="2026-05-09")
        does("the rest", "BILL", "$870.00", ORDER=order)
        refuses("twice", "BILL", "nothing to invoice", ORDER=order)
        check([r[:3] for r in entry("SI-260001") + entry("SI-260002")] == [["2", 1240, 0], ["8", 0, 1240], ["2", 870, 0], ["8", 0, 870]], "both invoices are in the books")
        agrees("after the invoices", 5151.5 + 2110, 7206.25 + 2110)

        # V1's first order: one unit is packed and another is not, and all of it was invoiced before anything left
        refuses("another box is packed already", "SHIP", "is packed already", ORDER=1, LINE=1)
        does("the box that is packed", "SHIP", "shipment 4 has left", ORDER=1)
        [[state, carrier]], boxes = ask("SELECT Status, Carrier FROM CASCADE_Shipments WHERE Shipment_ID = 4", "SELECT COUNT(*) FROM CASCADE_Shipment_Lines WHERE Shipment_ID = 4")
        check([state, carrier] == ["SHIPPED", "UPS Freight"] and boxes == [["2"]] and shelf(14) == [["1", 3], ["3", 4]], "it is V1's own shipment, one unit from the dock", (state, carrier, boxes, shelf(14)))
        refuses("it was invoiced before it left", "BILL", "$2,040.00 is invoiced", ORDER=1)
        # valves: 3 in the main warehouse, 4 on the dock. Order 3 takes 3, and 5 more are asked for than are left
        does("valves", "SHIP", "All of the order has gone", ORDER=3)
        does("eight valves", "SELL", "SO-260009", CUSTOMER=3, PART1=16, QTY1=8, DAY="2026-05-02")
        [[big]] = ask("SELECT SO_ID FROM CASCADE_Sales_Orders WHERE SO_Number = 'SO-260009'")[0]
        line = ask(f"SELECT SOLine_ID FROM CASCADE_SO_Lines WHERE SO_ID = {big}")[0][0][0]
        refuses("more than is on the shelves", "SHIP", "5 to send and 4 in", ORDER=big, LINE=line, QTY=5)
        does("what there is, from both places", "SHIP", "4 of PV-300", ORDER=big)
        check(shelf(16) == [["1", 0], ["3", 0]] and match("SO-260009")[0] == "PICKING", "both shelves are empty, and four stay on the order", (shelf(16), match("SO-260009")))
        refuses("the shelves are empty", "SHIP", "Nothing of SO-260009 is in", ORDER=big)

        # ---- paying
        bills = [r[0] for r in ask(f"SELECT AR_Invoice_ID FROM CASCADE_AR_Invoices WHERE SO_ID = {order} ORDER BY AR_Invoice_ID")[0]]
        refuses("more than is left", "PAID", "is left to pay", INVOICE=bills[0], AMOUNT=1241)
        refuses("before the invoice", "PAID", "before the invoice", INVOICE=bills[0], DAY="2026-05-01")
        refuses("in shells", "PAID", "It is paid by", INVOICE=bills[0], METHOD="SHELLS")
        refuses("a reference we have", "PAID", "here already", INVOICE=bills[0], NUMBER="BRP-ACH-0405")
        does("a part", "PAID", "$240.00 is left", INVOICE=bills[0], AMOUNT=1000, METHOD="CHECK", NUMBER="881")
        does("the rest of it", "PAID", "paid in full", INVOICE=bills[0])
        check(match("SO-260007")[0] == "SHIPPED", "the order waits for its other invoice")
        does("the other invoice", "PAID", "Order SO-260007 is closed", INVOICE=bills[1])
        refuses("it is paid", "PAID", "is paid", INVOICE=bills[1])
        check([r[:3] for r in entry("CP-260001") + entry("CP-260002")] == [["1", 1000, 0], ["2", 0, 1000], ["1", 240, 0], ["2", 0, 240]] and match("SO-260007") == ["CLOSED", 2110, 2110, 2110, 2110, 0], "both payments are in the books, and the order is done", match("SO-260007"))
        does("one of V1's own, before its goods left", "PAID", "paid in full", INVOICE=5)
        does("the goods of it", "SHIP", "1 of SERV-CAL", ORDER=5, LINE=10)
        agrees("at the end", 5151.5 - 965, 7206.25 + 2110)
        (home / "check.dts").write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES")] + [
            f"SET PATH LMDB {(home / 'data').as_posix()}", "DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", "? GLCHECK()"]) + "\n", encoding="utf-8")
        said = subprocess.run([str(program), "--script", str(home / "check.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120).stdout
        check("OK: 25 entries" in said, "the ledger's own check finds nothing wrong", said[-400:])

        # GLPOST itself says no: a line of the next entry is there already, without a head. Neither the goods nor the shipment's own row may stay behind
        ask(change=[("INSERT INTO CASCADE_GL_Journal (Entry_Date, Account_ID, Debit, Credit, Source_Module, Source_Ref, Period) VALUES ('2026-05-20', 3, 1, 0, 'SALES', 'SH-260006', '2026-05')", 1)])
        refuses("the ledger refuses the entry", "SHIP", "no header", ORDER=1, DAY="2026-05-20")

        names = sorted({b[3] for f in dict(g.MENUS)["Sa&les"] for b in g.FORMS[f][5] if b[3]})
        boxes = dict(zip(names, ask(*(g.CHOICES[n] for n in names))))
        check([n for n in names if not boxes[n]] == ["C_Coming_Back", "C_Kept", "C_Lots", "C_Our_Credits", "C_Returns_Here"], "every box offers something, but for those of returns and of kept money, where there are none", [n for n in names if not boxes[n]])
        check([r[0] for r in boxes["C_To_Invoice"]] == [big] and sorted(r[0] for r in boxes["C_Paid_By"]) == ["ACH", "CHECK", "CREDIT_CARD", "WIRE"] and order not in [r[0] for r in boxes["C_To_Ship"]], "the boxes offer only what can be done", (boxes["C_To_Invoice"], boxes["C_Paid_By"], boxes["C_To_Ship"]))

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
