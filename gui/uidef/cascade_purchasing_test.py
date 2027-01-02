#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's purchasing keeps its rules, and that its forms write whole steps or nothing
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's purchasing (systems/cascade_erp/scripts/cascade_purchasing.py), without a window.

    python cascade_purchasing_test.py               the forms and the steps behind them have the same names
    python cascade_purchasing_test.py <dottalkpp>   also every input form, through the app's own work.py, on a copy in a temporary folder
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


work = (g.V2 / "work/work.py").read_text(encoding="utf-8")
steps = {m[1]: set(re.findall(r'"([A-Z]+\d?)"', m[2])) for m in re.finditer(r'^ {12}"([A-Z]+)": lambda: (.*(?:\n {13,}.*)*)', work, re.M)}
check(set(steps) == set(g.FORMS), "every form has a step", set(steps) ^ set(g.FORMS))
unused = [(f, b[0]) for f, form in g.FORMS.items() for b in form[5] if b[2] != "secret" and b[0] not in steps.get(f, ()) and not re.fullmatch(r"(PART|QTY|PRICE|TAKE)\d", b[0])]
check(not unused and not [(f, n) for f, names in steps.items() for n in names if n not in [b[0] for b in g.FORMS[f][5]]], "every box of a form is read, and no other", unused)

if len(sys.argv) > 1:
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

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Purchase_Requests", "Request_Lines", "Purchase_Orders", "PO_Lines", "Receiving", "Stock_Levels", "Inventory_Movements", "AP_Invoices", "AP_Payments", "GL_Journal", "GL_Entries")] + [
            "SELECT SUM(Qty_OnHand) FROM CASCADE_Stock_Levels", "SELECT SUM(Qty_Received) FROM CASCADE_PO_Lines", "SELECT SUM(Amount_Paid) FROM CASCADE_AP_Invoices", "SELECT SUM(Debit) FROM CASCADE_GL_Journal"]

        def refuses(why, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, **fields)
            check(first == "NO" and says in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: refused, {why}", first + " " + rest)

        flat = lambda rows: [[float(x) if re.fullmatch(r"-?\d+\.\d+", x or "") else x for x in r] for r in rows]  # noqa: E731
        match = lambda no: next(r for r in flat(ask(g.VIEWS["v_Order_Match"][2])[0]) if r[0] == no)[2:8]  # noqa: E731

        entry = lambda ref: flat(ask(f"SELECT Account_ID, Debit, Credit, Entry_Date, Period, Source_Module FROM CASCADE_GL_Journal WHERE Source_Ref = '{ref}' ORDER BY Journal_ID")[0])  # noqa: E731

        def agrees(when, payable, wait):
            """Accounts Payable and Goods Not Yet Invoiced, in the books and by the papers."""
            got = [r[:2] + r[3:6] for r in flat(ask(g.VIEWS["v_Books_Match"][2])[0]) if r[0] in ("2000", "2050")]
            want = [["2000", "Accounts Payable", payable, payable, 0], ["2050", "Goods Not Yet Invoiced", round(wait, 2), round(wait, 2), 0]]
            check([r[:2] + [round(x, 2) for x in r[2:]] for r in got] == want, f"books and papers agree {when}", got)

        # V1: 1530 + 912.5 + 3700 is not paid. Accepted 2586.4 + 852 + 1912.5 + 812.5 + 570 = 6733.4, and 11727.5 was asked
        agrees("at the start", 6142.5, -4994.1)

        # ---- asking, and ordering
        asked = dict(WHO=16, PART1=17, QTY1=2, PART2=9, QTY2=4, PART3=1, QTY3=12, DAY="2026-04-01", NEEDED="2026-04-10")
        before = ask(*watched)
        first, rest = form("REQUEST", 1, **asked)
        check(first == "OK" and ask(*watched) == before, "a request can be tried, and nothing is written", first + " " + rest)
        refuses("we make pumps ourselves", "REQUEST", "make it ourselves", WHO=16, PART1=14, QTY1=1, DAY="2026-04-01")
        refuses("none of it", "REQUEST", "more than 0", WHO=16, PART1=17, QTY1=0, DAY="2026-04-01")
        refuses("needed before it is asked for", "REQUEST", "before it is asked for", WHO=16, PART1=17, QTY1=1, DAY="2026-04-01", NEEDED="2026-03-01")
        refuses("by nobody we know", "REQUEST", "works here", WHO=99, PART1=17, QTY1=1, DAY="2026-04-01")
        # a deleted last row makes the engine skip a number. What belongs to a row must still carry that row's own key
        ask(change=[("INSERT INTO CASCADE_Purchase_Requests (Request_Number, Status) VALUES ('X', 'CLOSED')", 1), ("INSERT INTO CASCADE_Purchase_Orders (PO_Number, Vendor_ID, Status) VALUES ('X', 1, 'CLOSED')", 1)])
        ask(change=[("DELETE FROM CASCADE_Purchase_Requests WHERE Request_Number = 'X'", 1), ("DELETE FROM CASCADE_Purchase_Orders WHERE PO_Number = 'X'", 1)])
        does("coolant, fittings and shafts", "REQUEST", "PQ-260001", **asked)
        [[req, state]], lines = ask("SELECT Request_ID, Status FROM CASCADE_Purchase_Requests", "SELECT Request_ID, Item_ID FROM CASCADE_Request_Lines ORDER BY Line_Number")
        check(state == "OPEN" and lines == [[req, "17"], [req, "9"], [req, "1"]], "its lines belong to it", (req, state, lines))
        refuses("by the one who asked", "APPROVE", "somebody else", REQUEST=req, WHO=16)
        refuses("before it was asked for", "APPROVE", "before it was asked", REQUEST=req, WHO=3, DAY="2026-03-31")
        # coolant and fittings come from vendor 6: 2 x 95 + 10 (its minimum, 4 asked) x 22 = 410. Shafts from vendor 1: 12 x 48 = 576, 14 days
        does("two vendors, two orders", "APPROVE", "no fewer", REQUEST=req, WHO=3)
        orders, lines, linked, [[state]] = ask(
            "SELECT PO_ID, PO_Number, Vendor_ID, Total_Amount, Expected_Date, Status, Approved_By FROM CASCADE_Purchase_Orders WHERE PO_ID > 6 ORDER BY PO_ID",
            "SELECT PO_ID, Item_ID, Qty_Ordered, Line_Total FROM CASCADE_PO_Lines WHERE POLine_ID > 12 ORDER BY POLine_ID", "SELECT Item_ID, PO_ID FROM CASCADE_Request_Lines ORDER BY Line_Number",
            "SELECT Status FROM CASCADE_Purchase_Requests")
        check(flat(orders) == [["8", "PO-260007", "6", 410, "2026-04-11", "SENT", "3"], ["9", "PO-260008", "1", 576, "2026-04-15", "SENT", "3"]], "the orders are as by hand", orders)
        check(flat(lines) == [["8", "17", 2, 190], ["8", "9", 10, 220], ["9", "1", 12, 576]] and linked == [["17", "8"], ["9", "8"], ["1", "9"]] and state == "ORDERED",
              "each line is on its own order, and the request says which", (lines, linked, state))
        refuses("it is ordered already", "APPROVE", "is ORDERED", REQUEST=req, WHO=3)

        # ---- goods coming in. Line 4: 15 valve bodies ordered, 5 came; line 3: 20 castings, 10 came
        refuses("more than is still to come", "RECEIVE", "10 of RAW-VALVEBODY are still to come", LINE=4, QTY=11)
        refuses("more rejected than came", "RECEIVE", "cannot be rejected", LINE=4, QTY=3, REJECTED=4)
        refuses("less than nothing", "RECEIVE", "still to come", LINE=4, QTY=-1)
        refuses("before it was ordered", "RECEIVE", "before it was ordered", LINE=4, DAY="2026-01-01")
        refuses("all of it is here", "RECEIVE", "Nothing of", LINE=1)
        before = ask(*watched)
        first, rest = form("RECEIVE", 1, LINE=4, QTY=6, REJECTED=1, DAY="2026-04-02")
        check(first == "OK" and "Only tried" in rest and "debit  1200 Inventory: $290.00" in rest and ask(*watched) == before, "receiving can be tried: it shows the entry, and nothing is written", first + " " + rest)
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'CLOSED' WHERE Period = '2026-04'", 1)])
        refuses("the month is closed", "RECEIVE", "books of 2026-04 are closed", LINE=4, QTY=6, DAY="2026-04-02")
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'OPEN' WHERE Period = '2026-04'", 1)])
        refuses("the books do not go that far", "RECEIVE", "no month 2031-04", LINE=4, QTY=6, DAY="2031-04-02")
        ask(change=[("UPDATE CASCADE_Posting_Rules SET Account_ID = 99 WHERE Rule_Code = 'TO_INVOICE'", 1)])
        refuses("a posting rule names no account", "RECEIVE", "active account for TO_INVOICE", LINE=4, QTY=6, DAY="2026-04-02")
        ask(change=[("UPDATE CASCADE_Posting_Rules SET Account_ID = 13 WHERE Rule_Code = 'TO_INVOICE'", 1)])
        does("six valve bodies, one of them bad", "RECEIVE", "5 on the shelf", LINE=4, QTY=6, REJECTED=1, INSPECTOR=11, PLACE=2, DAY="2026-04-02")
        [[came]], got, shelf, moved, [[state]] = ask(
            "SELECT Qty_Received FROM CASCADE_PO_Lines WHERE POLine_ID = 4",
            "SELECT PO_ID, POLine_ID, Receipt_Date, Qty_Received, Qty_Accepted, Qty_Rejected, Inspector_ID, Warehouse_ID, Status FROM CASCADE_Receiving WHERE Receipt_Date = '2026-04-02'",
            "SELECT Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = 7 AND Warehouse_ID = 2", "SELECT Item_ID, Warehouse_ID, Movement_Type, Qty, Unit_Cost, Reference_Type, Reference_ID FROM CASCADE_Inventory_Movements WHERE Movement_Date = '2026-04-02'",
            "SELECT Status FROM CASCADE_Purchase_Orders WHERE PO_ID = 2")
        check(float(came) == 11 and flat(got) == [["2", "4", "2026-04-02", 6, 5, 1, "11", "2", "PARTIAL"]] and float(shelf[0][0]) == 17
              and flat(moved) == [["7", "2", "RECEIPT", 5, 58, "PO", "2"]] and state == "PARTIAL", "five are on the shelf, six count as received, and the order waits for more", (came, got, shelf, moved, state))
        check(entry("RC-260001") == [["3", 290, 0, "2026-04-02", "2026-04", "PROCUREMENT"], ["13", 0, 290, "2026-04-02", "2026-04", "PROCUREMENT"]], "five at 58 dollars are in the books, and the bad one is not", entry("RC-260001"))
        does("the rest of them", "RECEIVE", "10 pieces of the order", LINE=4, DAY="2026-04-03")
        does("the castings, and that is all", "RECEIVE", "All of the order is here", LINE=3, DAY="2026-04-03")
        does("ten motors, all bad", "RECEIVE", "10 rejected", LINE=7, REJECTED=10, DAY="2026-04-04")
        does("shafts where there were none", "RECEIVE", "All of the order is here", LINE=15, PLACE=3, DAY="2026-04-15")
        states, shelf, bad = ask("SELECT PO_ID, Status FROM CASCADE_Purchase_Orders WHERE PO_ID IN (2, 4, 9) ORDER BY PO_ID", "SELECT Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = 1 AND Warehouse_ID = 3",
                                 "SELECT Status FROM CASCADE_Receiving WHERE POLine_ID = 7")
        check(states == [["2", "RECEIVED"], ["4", "PARTIAL"], ["9", "RECEIVED"]] and flat(shelf) == [[12.0]] and bad == [["REJECTED"]], "each order says how far it is, and a new shelf was made", (states, shelf, bad))
        heads = ask("SELECT COUNT(*) FROM CASCADE_GL_Entries WHERE Source_Ref LIKE 'RC-%'")[0]
        check(heads == [["4"]], "goods that were all rejected have no entry", heads)
        agrees("after the goods", 6142.5, -4994.1 + 290 + 232 + 620 + 576)
        # accepted on PO 2: castings 10 + 10 = 20 x 62 = 1240, valve bodies 4 + 5 + 4 = 13 x 58 = 754. Together 1994. V1's invoice asks 1530
        check(match("PO-260002") == ["RECEIVED", 2110, 1994, 1530, 0, -464], "orders and invoices compare as by hand", match("PO-260002"))

        # ---- the vendor's invoice, and paying it. Vendor 1 is NET30, PO 9 is worth 576
        refuses("no number on it", "INVOICE", "1 to 14", PO=9, AMOUNT=576, DAY="2026-04-16")
        refuses("for nothing", "INVOICE", "more than 0", PO=9, NUMBER="A-1", AMOUNT=0, DAY="2026-04-16")
        refuses("half a cent", "INVOICE", "two decimals", PO=9, NUMBER="A-1", AMOUNT=576.005, DAY="2026-04-16")
        refuses("a number the books cannot hold", "INVOICE", "can have letters", PO=9, NUMBER='A"1', AMOUNT=576, DAY="2026-04-16")
        refuses("one we have", "INVOICE", "here already", PO=9, NUMBER="inv-stl-2601", AMOUNT=576, DAY="2026-04-16")
        does("40 dollars too many", "INVOICE", "Look at it before you pay", PO=9, NUMBER="O'Neil-1", AMOUNT=616, DAY="2026-04-16")
        [[inv, due, state]] = ask("SELECT AP_Invoice_ID, Due_Date, Status FROM CASCADE_AP_Invoices WHERE PO_ID = 9")[0]
        check(due == "2026-05-16" and state == "OPEN", "it is due by the vendor's terms", (due, state))
        refuses("more than the goods are worth", "PAY", "worth $576.00", INVOICE=inv)
        refuses("more than is left", "PAY", "is left to pay", INVOICE=inv, AMOUNT=617, ANYWAY="Y")
        refuses("before the invoice", "PAY", "before the invoice", INVOICE=inv, AMOUNT=10, DAY="2026-04-01")
        refuses("a check number used before", "PAY", "used already", INVOICE=inv, AMOUNT=10, NUMBER=10245)
        does("what the goods are worth", "PAY", "$40.00 is left", INVOICE=inv, AMOUNT=576)
        does("the rest all the same", "PAY", "paid in full", INVOICE=inv, METHOD="ACH", ANYWAY="Y")
        refuses("it is paid", "PAY", "is paid", INVOICE=inv)
        paid, [[sum_paid, state]] = ask(f"SELECT Payment_Date, Amount, Method, Check_Number FROM CASCADE_AP_Payments WHERE AP_Invoice_ID = {inv} ORDER BY Check_Number",
                                        f"SELECT Amount_Paid, Status FROM CASCADE_AP_Invoices WHERE AP_Invoice_ID = {inv}")
        check(flat(paid) == [["2026-05-16", 576, "CHECK", "10246"], ["2026-05-16", 40, "ACH", "ACH-260006"]] and float(sum_paid) == 616 and state == "PAID", "both payments are there, with the next numbers", (paid, sum_paid, state))
        check(match("PO-260008") == ["RECEIVED", 576, 576, 616, 616, 40], "and the 40 dollars show", match("PO-260008"))

        check([r[:3] for r in entry("VI-260001")] == [["13", 616, 0], ["6", 0, 616]] and [r[:3] for r in entry("VP-260001") + entry("VP-260002")] == [["6", 576, 0], ["1", 0, 576], ["6", 40, 0], ["1", 0, 40]],
              "the invoice and both payments are in the books", (entry("VI-260001"), entry("VP-260001"), entry("VP-260002")))
        # one of V1's own invoices: seals, 912.50 left
        does("an old invoice of V1's", "PAY", "paid in full", INVOICE=3)
        agrees("at the end", 6142.5 - 912.5, -4994.1 + 290 + 232 + 620 + 576 - 616)
        (home / "check.dts").write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES")] + [
            f"SET PATH LMDB {(home / 'data').as_posix()}", "DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", "? GLCHECK()"]) + "\n", encoding="utf-8")
        said = subprocess.run([str(program), "--script", str(home / "check.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120).stdout
        check("OK: 22 entries" in said, "the ledger's own check finds nothing wrong", said[-400:])

        # GLPOST itself says no: a line of the next entry is there already, without a head. The goods must not stay behind
        ask(change=[("INSERT INTO CASCADE_GL_Journal (Entry_Date, Account_ID, Debit, Credit, Source_Module, Source_Ref, Period) VALUES ('2026-04-20', 3, 1, 0, 'PROCUREMENT', 'RC-260005', '2026-04')", 1)])
        refuses("the ledger refuses the entry", "RECEIVE", "no header", LINE=8, QTY=5, DAY="2026-04-20")

        shown = ask(*(v[2] for v in g.VIEWS.values()), *(q for n, q in g.CHOICES.items() if n in {b[3] for f in dict(g.MENUS)["&Purchasing"] for b in g.FORMS[f][5]}))
        check(all(not r or len(r[0]) == len(v[1]) for r, v in zip(shown, g.VIEWS.values())), "every list has its columns")
        left = ask(g.CHOICES["C_To_Come"])[0]
        check([r[0] for r in left] == ["8", "13", "14"], "the box offers only what is still to come", left)

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
