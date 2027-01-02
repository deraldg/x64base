#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's companies and currencies keep their rules in every module, and that its forms write whole steps or nothing
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's company setup (systems/cascade_erp/scripts/cascade_company.py and cascade_money.py), without a window.

    python cascade_company_test.py <dottalkpp>   every input form of it, and buying, selling and sending goods in other currencies and for another company, through the app's own work.py, on a copy in a temporary folder
Nothing is written in the tree. The amounts were worked by hand from V1's costs and prices and the sample rates.
"""
import os
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "dottalkpp/data"
ERP = DATA / "systems/cascade_erp"
sys.path[:0] = [str(ROOT / "tools/cascade_erp"), str(ERP / "scripts")]
import generate_modules as g  # noqa: E402
from cascade_company import Group  # noqa: E402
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

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Companies", "Sites", "Warehouses", "Exchange_Rates", "Sales_Orders", "Shipments", "Purchase_Orders", "Stock_Transfers", "Transfer_Lines", "Loads", "Inventory_Movements", "AR_Invoices", "AR_Payments", "AP_Invoices", "GL_Journal", "GL_Entries")] + [
            "SELECT SUM(Qty_OnHand) FROM CASCADE_Stock_Levels", "SELECT SUM(Qty_Here) FROM CASCADE_Stock_Places", "SELECT SUM(Exchange_Rate) FROM CASCADE_Exchange_Rates", "SELECT SUM(Books_Paid) FROM CASCADE_AR_Invoices", "SELECT SUM(Unit_Price) FROM CASCADE_Vendor_Items",
            "SELECT Transfer_ID, Status FROM CASCADE_Stock_Transfers ORDER BY Transfer_ID"]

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

        check([r[1:5] for r in view("v_Companies")] == [["CASCADE", "Cascade", "USD", ""], ["CANADA", "Cascade Canada", "CAD", ""]], "two companies, each with its own money", view("v_Companies"))
        agrees("at the start")

        # ---- a customer in Hamburg, in euros. 1 EUR is 1.145 dollars on May 1, 1.155 on May 8, 1.16 on May 15 and 1.17 on May 22. A pump is 640 dollars, and cost 340
        refuses("no rate for that day", "SELL", "is of 2026-06-26, and that is too old", CUSTOMER=8, PART1=15, QTY1=1, DAY="2026-07-10")
        does("two pumps for euros", "SELL", "2 of RP-200 at EUR 558.95", CUSTOMER=8, PART1=15, QTY1=2, DAY="2026-05-01")
        order = one("SELECT MAX(SO_ID) FROM CASCADE_Sales_Orders")
        check(flat(ask(f"SELECT Total_Amount, Company_ID, Currency_ID, Exchange_Rate FROM CASCADE_Sales_Orders WHERE SO_ID = {order}")[0]) == [[1117.9, "1", "3", 1.145]], "the order is in euros, and keeps the rate")
        refuses("over the limit of 60000 dollars", "SELL", "the credit limit is $60,000.00", CUSTOMER=8, PART1=15, QTY1=93, DAY="2026-05-01")
        does("they leave", "SHIP", "debit  5000 Cost of Goods Sold: $680.00", ORDER=order, DAY="2026-05-05")
        does("in euros", "BILL", "EUR 1,117.90", ORDER=order, DAY="2026-05-08")
        entry("SI-260001", 1, ("1100", 1291.17), ("4000", -1291.17))
        bill = one(f"SELECT AR_Invoice_ID FROM CASCADE_AR_Invoices WHERE SO_ID = {order}")
        check(any(r[1:7] == ["They owe us", "AR-260007", "Nordwind Antriebe", "2026-06-07", 1117.9, "EUR"] and r[7] == 1291.17 and r[8] == round(1117.9 * 1.155, 2) for r in view("v_Other_Money")), "what is open in euros is listed", view("v_Other_Money"))
        tries("a part", "PAID", "credit 5500 Exchange Differences: $2.50", INVOICE=bill, AMOUNT=500, DAY="2026-05-15")
        does("a part", "PAID", "EUR 617.90 is left", INVOICE=bill, AMOUNT=500, DAY="2026-05-15")
        entry("CP-260001", 1, ("1000", 580.0), ("1100", -577.5), ("5500", -2.5))
        refuses("more than is left", "PAID", "EUR 617.90 is left", INVOICE=bill, AMOUNT=618, DAY="2026-05-22")
        does("the rest", "PAID", "paid in full", INVOICE=bill, DAY="2026-05-22")
        entry("CP-260002", 1, ("1000", 722.94), ("1100", -713.67), ("5500", -9.27))
        agrees("after euros came in")

        # ---- goods for our company in Canada. 1 CAD is 0.7175 dollars on May 1 and 0.7225 on May 8, so a dollar is 1.384083 there
        goods = dict(FROM=1, TO=4, PART1=15, QTY1=2, DAY="2026-05-01", ARRIVE="2026-05-08", CARRIER=1, FREIGHT=50)
        tries("goods for another company", "SEND", "debit  1150 Owed by Our Companies: $680.00", **goods)
        ask(change=[("INSERT INTO CASCADE_GL_Journal (Entry_Date, Account_ID, Debit, Credit, Source_Module, Source_Ref, Period) VALUES ('2026-05-01', 3, 1, 0, 'SUPPLY', 'TS-260001', '2026-05')", 1)])
        refuses("the ledger refuses the entry", "SEND", "no header", **goods)
        ask(change=[("DELETE FROM CASCADE_GL_Journal WHERE Source_Ref = 'TS-260001'", 1)])
        does("two pumps to Vancouver", "SEND", "sells them to Cascade Canada at what they cost: $680.00", **goods)
        entry("TS-260001", 1, ("1150", 680.0), ("1200", -680.0))
        way = one("SELECT MAX(Transfer_ID) FROM CASCADE_Stock_Transfers")
        agrees("with goods on the road")
        does("in Vancouver", "ARRIVED", "In the books of Cascade Canada", TRANSFER=way)
        entry("TA-260001", 2, ("1200", 941.18), ("2150", -941.18))
        refuses("twice", "ARRIVED", "cannot arrive now", TRANSFER=way)
        check(view("v_Between_Companies") == [["TR-260001", "Cascade", 680.0, "USD", "Cascade Canada", 941.18, "CAD", "ARRIVED", "2026-05-01", "2026-05-08"]], "the list between companies says both sides", view("v_Between_Companies"))
        check(flat(ask("SELECT Item_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Warehouse_ID = 4")[0]) == [["15", 2.0]] and ask("SELECT Status FROM CASCADE_Loads WHERE Transfer_ID > 0")[0] == [["DELIVERED"]], "they are on its shelf, and the load is delivered")

        # ---- a lot keeps its number on the way to the other company
        does("motors come in", "RECEIVE", LINE=7, DAY="2026-05-04")
        does("motors become a lot", "PUTAWAY", "All of it is put away", ITEM=5, NUMBER="M-1", EXPIRES="2026-12-31", DAY="2026-05-04")
        does("one of them to Vancouver", "SEND", FROM=1, TO=4, PART1=5, QTY1=1, DAY="2026-05-04", ARRIVE="2026-05-08")
        does("it is there", "ARRIVED", TRANSFER=one("SELECT MAX(Transfer_ID) FROM CASCADE_Stock_Transfers"))
        lots = ask("SELECT p.Warehouse_ID, l.Lot_Number, p.Qty_Here FROM CASCADE_Stock_Places p JOIN CASCADE_Lots l ON l.Lot_ID = p.Lot_ID WHERE p.Item_ID = 5 AND p.Warehouse_ID = 4 AND p.Qty_Here > 0")[0]
        check(flat(lots) == [["4", "M-1", 1.0]], "it is still of lot M-1", lots)
        agrees("after a lot went over")

        # ---- Canada sells one
        does("sold by Canada", "SELL", "CAD 885.81", CUSTOMER=7, PART1=15, QTY1=1, DAY="2026-05-08", FIRM=2)
        order = one("SELECT MAX(SO_ID) FROM CASCADE_Sales_Orders")
        refuses("from another company's shelf", "SHIP", "is a warehouse of Cascade, and SO-260008 is Cascade Canada's", ORDER=order, PLACE=1)
        does("from its own, and nobody has to say so", "SHIP", "debit  5000 Cost of Goods Sold: CAD 470.59", ORDER=order)
        does("in its own money", "BILL", "CAD 885.81", ORDER=order)
        does("all of it", "PAID", "is closed", INVOICE=one("SELECT MAX(AR_Invoice_ID) FROM CASCADE_AR_Invoices"), DAY="2026-06-05")
        entry("CP-260003", 2, ("1000", 885.81), ("1100", -885.81))

        # ---- and it comes back to Canada, which has no quality hold
        does("the customer sends it back", "AGREE", "CAD 885.81", PART1=one(f"SELECT SOLine_ID FROM CASCADE_SO_Lines WHERE SO_ID = {order}"), QTY1=1, WHY=1, DAY="2026-06-06")
        line = one("SELECT MAX(Return_Line_ID) FROM CASCADE_Return_Lines")
        refuses("there is nowhere to hold it", "BACK", "Cascade Canada has no quality hold", LINE=line, WHO=11)
        does("a good one", "BACK", "1 good, in Vancouver", LINE=line, GOOD=1, WHO=11)
        entry("SR-260001", 2, ("1200", 470.59), ("5000", -470.59))
        does("in its own money", "CREDIT", "CAD 885.81 is left", RETURN=one("SELECT MAX(Return_ID) FROM CASCADE_Returns"), WHO=3)
        entry("SC-260001", 2, ("4100", 885.81), ("1100", -885.81))

        # ---- and buys for itself, in euros. Coolant is 95 dollars, so 82.97 EUR on May 1. A euro is 1.595819 CAD then, 1.598616 on May 8 and 1.6 on May 15
        refuses("both", "MONEY", "one of them", CUSTOMER=1, VENDOR=6, CURRENCY=3, DAY="2026-05-01")
        refuses("it is so already", "MONEY", "already", CUSTOMER=8, CURRENCY=3, DAY="2026-05-01")
        tries("a vendor", "MONEY", "EUR 82.97", VENDOR=6, CURRENCY=3, DAY="2026-05-01")
        does("a vendor, with their prices", "MONEY", "EUR 82.97, was $95.00", VENDOR=6, CURRENCY=3, DAY="2026-05-01")
        does("coolant for Canada", "REQUEST", "for Cascade Canada", WHO=16, PART1=17, QTY1=2, DAY="2026-05-01", FIRM=2)
        does("in the vendor's euros", "APPROVE", "EUR 165.94", REQUEST=one("SELECT MAX(Request_ID) FROM CASCADE_Purchase_Requests"), WHO=3)
        buy, line = one("SELECT MAX(PO_ID) FROM CASCADE_Purchase_Orders"), one("SELECT MAX(POLine_ID) FROM CASCADE_PO_Lines")
        refuses("in another company's warehouse", "RECEIVE", "Send the goods from one to the other first", LINE=line, PLACE=1, DAY="2026-05-08")
        does("in its own warehouse, and nobody has to say so", "RECEIVE", "on the shelf of Vancouver", LINE=line, DAY="2026-05-08")
        entry("RC-260002", 2, ("1200", 264.81), ("2050", -264.81))
        does("in euros", "INVOICE", "It asks for what we accepted", PO=buy, NUMBER="E-1", AMOUNT=165.94, DAY="2026-05-08")
        entry("VI-260001", 2, ("2050", 264.81), ("2000", -265.27), ("5500", .46))
        does("all", "PAY", "paid in full", INVOICE=one("SELECT MAX(AP_Invoice_ID) FROM CASCADE_AP_Invoices"), DAY="2026-05-15")
        entry("VP-260001", 2, ("2000", 265.27), ("1000", -265.5), ("5500", .23))
        does("one is gone", "ADJUST", "In the books of Cascade Canada", ITEM=17, PLACE=4, CHANGE=-1, WHY=3, WHO=9, DAY="2026-05-15")
        refuses("production is the first company's", "PARTS", "is a warehouse of Cascade Canada", ORDER=one("SELECT MIN(WO_ID) FROM CASCADE_WO_Materials WHERE Qty_Required > Qty_Issued"), PLACE=4)
        agrees("after both companies worked")
        group = view("v_Group_Books")
        check(abs(sum(r[2] - r[3] for r in group)) < .02 and [r[4] for r in group if r[0] == "1200"] == ["2"], "all companies together balance, to the cent a rate leaves", group)

        # ---- rates
        refuses("the wrong way round", "RATE", "the wrong way round", CURRENCY=2, RATE=1.38, DAY="2026-07-03")
        refuses("our own money", "RATE", "all rates are in", CURRENCY=1, RATE=1, DAY="2026-07-03")
        does("a day later than the others", "RATE", "1 CAD are worth 0.73 USD", CURRENCY=2, RATE=.73, DAY="2026-07-03")
        does("the same day again", "RATE", "It was 0.73 before", CURRENCY=2, RATE=.731, DAY="2026-07-03")
        check(one("SELECT COUNT(*) FROM CASCADE_Exchange_Rates WHERE Rate_Date = '2026-07-03'") == "1" and flat(ask(f"SELECT Exchange_Rate FROM CASCADE_Purchase_Orders WHERE PO_ID = {buy}")[0]) == [[1.595819]], "there is one rate for a day, and papers keep theirs")
        long = home / "eurofxref-hist.csv"
        long.write_text("Date,USD,JPY,CAD,XYZ,\n2026-07-10,1.16,172.0,1.58,N/A,\n2026-07-09,1.158,171.5,1.579,3,\n2026-07-08,1.157,171.0,1.578,3,\n", encoding="utf-8")
        day = home / "eurofxref.csv"
        day.write_text("Date, USD, JPY, CAD, \n13 July 2026, 1.1650, 172.50, 1.5850, \n", encoding="utf-8")
        with zipfile.ZipFile(home / "eurofxref.zip", "w") as z:
            z.write(day, "eurofxref.csv")
        refuses("no file", "RATES", "There is no file", FILE=home / "none.csv")
        (home / "other.csv").write_text("a,b\n1,2\n", encoding="utf-8")
        refuses("another list", "RATES", "not a list of the European Central Bank", FILE=home / "other.csv")
        does("the days since July 9", "RATES", "2026-07-09 to 2026-07-10: 6 new rates", FILE=long, DAY="2026-07-09")
        does("one day, still in its zip", "RATES", "100 JPY: 0.675362", FILE=home / "eurofxref.zip")
        refuses("the same again", "RATES", "here already", FILE=home / "eurofxref.zip")
        check(flat(ask("SELECT Currency_ID, Exchange_Rate FROM CASCADE_Exchange_Rates WHERE Rate_Date = '2026-07-13' ORDER BY Currency_ID")[0]) == [["2", .735016], ["3", 1.165], ["5", .675362]], "each went through the euro to dollars")

        # ---- a third company, and yen, which have no cents
        refuses("books without cents", "COMPANY", "kept with cents", CODE="JAPAN", NAME="Cascade Japan", CURRENCY=5)
        refuses("a short name we have", "COMPANY", "here already", CODE="canada", NAME="Again", CURRENCY=2)
        tries("one in Europe", "COMPANY", "Its books are in Euro", CODE="EU", NAME="Cascade Europe", CURRENCY=3)
        does("one in Europe", "COMPANY", "Its books are in Euro", CODE="EU", NAME="Cascade Europe", CURRENCY=3, TAXNO="DE-1")
        refuses("it has no warehouse yet", "SHIP", "has no warehouse", ORDER=(form("SELL", CUSTOMER=8, PART1=15, QTY1=1, DAY="2026-07-13", FIRM=3), one("SELECT MAX(SO_ID) FROM CASCADE_Sales_Orders"))[1])
        does("its site", "SITE", "is a site of Cascade Europe", FIRM=3, CODE="HAM", NAME="Hamburg", CITY="Hamburg")
        refuses("a long short name", "STORE", "4 letters", SITE=3, CODE="HAMBURG", NAME="Hamburg")
        does("its warehouse", "STORE", "What is in it is Cascade Europe's", SITE=3, CODE="HAM", NAME="Hamburg")
        does("a customer who pays in yen", "MONEY", "Japanese yen", CUSTOMER=5, CURRENCY=5, DAY="2026-07-13")
        # 640 dollars at 0.675362 for 100 yen
        does("in whole yen", "SELL", "JPY 94,764", CUSTOMER=5, PART1=15, QTY1=1, DAY="2026-07-13")

        # ---- an entry of Canada's that is reversed stays in its books
        def dots(*lines):
            (home / "check.dts").write_text("\n".join([f"SET PATH DATA {(home / 'data/members').as_posix()}", "USER LOGIN member.derald FROM ENV UIDEF_SECRET", "USER AS member.cascade.e1", f"SET PATH DATA {DATA.as_posix()}"] + [
                f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES")] + [f"SET PATH LMDB {(home / 'data').as_posix()}",
                "DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", *lines]) + "\n", encoding="utf-8")
            return subprocess.run([str(program), "--script", str(home / "check.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120).stdout
        said = dots("? GLCHECK()")
        check("OK:" in said and "REFUSED" not in said, "the ledger's own check finds nothing wrong", said[-400:])
        said = dots("? GLREVERSE(" + one("SELECT Entry_ID FROM CASCADE_GL_Entries WHERE Source_Ref = 'VP-260001'") + ', "2026-06-01")')
        check("POSTED" in said and ask("SELECT Company_ID FROM CASCADE_GL_Entries WHERE Source_Module = 'GL' AND Source_Ref LIKE 'REV-%'")[0] == [["2"]], "a reversed entry stays in the books of its company", said[-400:])

        names = sorted({b[3] for f in dict(g.MENUS)["&Company setup"] for b in g.FORMS[f][5] if b[3]})
        boxes = dict(zip(names, ask(*(g.CHOICES[n] for n in names))))
        check(all(boxes.values()), "every box offers something", [n for n in names if not boxes[n]])

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
