#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's returns and credits keep their rules, and that stock, papers and books agree after each of them
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's returns and credits (systems/cascade_erp/scripts/cascade_returns.py), without a window.

    python cascade_returns_test.py <dottalkpp>   every input form of it: what customers send back, what we send back, and the credits for both, through the app's own work.py, on a copy in a temporary folder
Nothing is written in the tree. The amounts were worked by hand from V1's costs and prices and the sample rates.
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
from cascade_returns import Returner  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from cascade_rights import Keyholder  # noqa: E402
from cascade_signed_in import EVERYBODY, by_hand, signed_in  # noqa: E402

RETURNS = ("AGREE", "BACK", "CREDIT", "USECREDIT", "SENDBACK", "VCREDIT", "VUSE")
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

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Returns", "Return_Lines", "Customer_Credits", "Credit_Uses", "Vendor_Returns", "Vendor_Credits", "Inventory_Movements", "Stock_Trail", "GL_Journal", "GL_Entries")] + [
            "SELECT SUM(Qty_OnHand) FROM CASCADE_Stock_Levels", "SELECT SUM(Qty_Here) FROM CASCADE_Stock_Places", "SELECT SUM(Qty_Shipped - Qty_Returned) FROM CASCADE_SO_Lines", "SELECT SUM(Qty_Received) FROM CASCADE_PO_Lines", "SELECT SUM(Qty_Back) FROM CASCADE_Return_Lines",
            "SELECT SUM(Amount_Paid) FROM CASCADE_AR_Invoices", "SELECT SUM(Amount_Paid) FROM CASCADE_AP_Invoices", "SELECT SUM(Amount_Used) FROM CASCADE_Customer_Credits", "SELECT SUM(Amount_Used) FROM CASCADE_Vendor_Credits",
            "SELECT SO_ID, Status FROM CASCADE_Sales_Orders ORDER BY SO_ID", "SELECT PO_ID, Status FROM CASCADE_Purchase_Orders ORDER BY PO_ID", "SELECT Return_ID, Status FROM CASCADE_Returns ORDER BY Return_ID"]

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

        # V1's own papers, and the books, before anything comes back
        agrees("at the start")
        shelf = lambda item: {whole: qty for whole, qty in flat(ask(f"SELECT Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels WHERE Item_ID = {item} ORDER BY Warehouse_ID")[0])}  # noqa: E731
        sale = lambda no: next(r for r in view("v_Sales_Match") if r[0] == no)[2:10]  # noqa: E731    status, ordered, shipped, invoiced, paid, to invoice, came back, credited
        order_of = lambda no: one(f"SELECT SO_ID FROM CASCADE_Sales_Orders WHERE SO_Number = '{no}'")  # noqa: E731
        line_of = lambda order, item: one(f"SELECT SOLine_ID FROM CASCADE_SO_Lines WHERE SO_ID = {order} AND Item_ID = {item}")  # noqa: E731
        offered = set()

        def look():
            """Notes which boxes of the forms have something to offer now."""
            names = sorted({b[3] for f in RETURNS for b in g.FORMS[f][5] if b[3]} - offered)
            offered.update(n for n, rows in zip(names, ask(*(g.CHOICES[n] for n in names))) if rows)

        newest = lambda table, key: one(f"SELECT MAX({key}) FROM CASCADE_{table}")  # noqa: E731

        # ---- three pumps of one lot, at 620 dollars each, that cost 340, and two hours. The customer needs none of them: we keep 15 %
        spot = one("SELECT Place_ID FROM CASCADE_Stock_Places WHERE Item_ID = 15 AND Warehouse_ID = 1 AND Qty_Here > 0")
        does("three pumps without a lot go", "ADJUST", "", ITEM=15, PLACE=1, SPOT=spot, CHANGE=-3, WHY=1, WHO=9, DAY="2026-05-01")
        does("three of a lot come", "ADJUST", "", ITEM=15, PLACE=1, CHANGE=3, WHY=4, WHO=9, DAY="2026-05-01")
        does("pumps get a lot", "PUTAWAY", "", ITEM=15, NUMBER="P-1", DAY="2026-05-01")
        does("three pumps and two hours", "SELL", "$2,110.00", CUSTOMER=2, PART1=15, QTY1=3, PART2=18, QTY2=2, DAY="2026-05-01")
        order = order_of("SO-260007")
        pumps, hours = line_of(order, 15), line_of(order, 18)
        refuses("nothing left yet", "AGREE", "They have 0 of RP-200", PART1=pumps, QTY1=1, WHY=4, DAY="2026-05-02")
        does("all of it goes out", "SHIP", "All of the order has gone", ORDER=order, DAY="2026-05-05", PLACE=1)
        does("2110 dollars", "BILL", "$2,110.00", ORDER=order, DAY="2026-05-06")
        bill, before = newest("AR_Invoices", "AR_Invoice_ID"), shelf(15)
        refuses("an hour cannot come back", "AGREE", "is a service", PART1=hours, QTY1=1, WHY=4, DAY="2026-05-10")
        refuses("more than they have", "AGREE", "They have 3 of RP-200", PART1=pumps, QTY1=4, WHY=4, DAY="2026-05-10")
        refuses("before they had it", "AGREE", "before the goods left", PART1=pumps, QTY1=1, WHY=4, DAY="2026-05-04")
        refuses("of two orders", "AGREE", "several orders", PART1=pumps, QTY1=1, PART2=3, QTY2=1, WHY=4, DAY="2026-05-10")
        refuses("no reason", "AGREE", "reason", PART1=pumps, QTY1=1, DAY="2026-05-10")
        tries("three pumps", "AGREE", "we keep 15 %: $279.00", PART1=pumps, QTY1=3, WHY=4, DAY="2026-05-10")
        does("three pumps", "AGREE", "we keep 15 %: $279.00", PART1=pumps, QTY1=3, WHY=4, DAY="2026-05-10")
        refuses("they come back already", "AGREE", "beside 3 that should come back already", PART1=pumps, QTY1=1, WHY=4, DAY="2026-05-10")
        back, line = newest("Returns", "Return_ID"), newest("Return_Lines", "Return_Line_ID")
        look()
        refuses("nothing is here yet", "CREDIT", "waits for a credit", RETURN=back, WHO=3)
        refuses("more than was agreed", "BACK", "3 of RP-200 should still come back", LINE=line, QTY=4, WHO=11, DAY="2026-05-12")
        refuses("more good ones than came", "BACK", "cannot be right", LINE=line, QTY=2, GOOD=2, SCRAP=1, WHO=11, DAY="2026-05-12")
        refuses("before it was agreed", "BACK", "before it was agreed", LINE=line, GOOD=3, WHO=11, DAY="2026-05-09")
        refuses("good ones on hold", "BACK", "quality hold", LINE=line, GOOD=3, WHO=11, DAY="2026-05-12", PLACE=2)
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'CLOSED' WHERE Period = '2026-05'", 1)])
        refuses("the month is closed", "BACK", "books of 2026-05 are closed", LINE=line, GOOD=3, WHO=11, DAY="2026-05-12")
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'OPEN' WHERE Period = '2026-05'", 1)])
        tries("a good one and a broken one", "BACK", "credit 5000 Cost of Goods Sold: $680.00", LINE=line, QTY=2, GOOD=1, SCRAP=1, WHO=11, DAY="2026-05-12")
        does("a good one and a broken one", "BACK", "They are of lot P-1", LINE=line, QTY=2, GOOD=1, SCRAP=1, WHO=11, DAY="2026-05-12")
        entry("SR-260001", 1, ("1200", 340.0), ("5200", 340.0), ("5000", -680.0))
        does("the last one, that nobody is sure of", "BACK", "$1,860.00 of goods", LINE=line, WHO=11, DAY="2026-05-13")
        after = shelf(15)
        check((after.get("1", 0) - before.get("1", 0), after.get("2", 0) - before.get("2", 0)) == (1, 1), "one is on the shelf and one on hold", (before, after))
        check(flat(ask("SELECT p.Warehouse_ID, p.Qty_Here FROM CASCADE_Stock_Places p JOIN CASCADE_Lots l ON l.Lot_ID = p.Lot_ID WHERE l.Lot_Number = 'P-1' AND p.Qty_Here > 0 ORDER BY Warehouse_ID")[0]) == [["1", 1.0], ["2", 1.0]], "both are in lot P-1 again")
        look()
        refuses("all of it is here", "BACK", "still to come back", LINE=line, WHO=11)
        agrees("with goods here and no credit yet")
        check([r[0:4:3] for r in view("v_Open_Returns")] == [["RT-260001", "Give the customer their credit"]], "the list says who waits for a credit", view("v_Open_Returns"))
        refuses("by who looked at them", "CREDIT", "somebody else must approve", RETURN=back, WHO=11)
        refuses("keeping more than the goods", "CREDIT", "cannot keep", RETURN=back, FEE=1861, WHO=3)
        refuses("before they came", "CREDIT", "before the goods came back", RETURN=back, WHO=3, DAY="2026-05-12")
        tries("the price less 15 %", "CREDIT", "debit  4100 Returns and Credits: $1,581.00", RETURN=back, WHO=3)
        ask(change=[("INSERT INTO CASCADE_GL_Journal (Entry_Date, Account_ID, Debit, Credit, Source_Module, Source_Ref, Period) VALUES ('2026-05-13', 3, 1, 0, 'SALES', 'SC-260001', '2026-05')", 1)])
        refuses("the ledger refuses the entry", "CREDIT", "no header", RETURN=back, WHO=3)
        ask(change=[("DELETE FROM CASCADE_GL_Journal WHERE Source_Ref = 'SC-260001'", 1)])
        does("the price less 15 %", "CREDIT", "$529.00 is left to pay there", RETURN=back, WHO=3)
        entry("SC-260001", 1, ("4100", 1581.0), ("1100", -1581.0))
        check(sale("SO-260007") == ["SHIPPED", 2110, 2110, 2110, 1581, 0, 1860, 1581], "the order says what came back and what we gave for it", sale("SO-260007"))
        refuses("twice", "CREDIT", "waits for a credit", RETURN=back, WHO=3)
        does("the hours and what we keep", "PAID", "Order SO-260007 is closed", INVOICE=bill, DAY="2026-05-20")
        agrees("after the first credit")

        # ---- a credit without goods, after the invoice was paid: part of it for another invoice, and the rest back
        does("a pump", "SELL", "$640.00", CUSTOMER=2, PART1=15, QTY1=1, DAY="2026-05-01")
        order = order_of("SO-260008")
        does("it goes out", "SHIP", "", ORDER=order, DAY="2026-05-05", PLACE=3)
        does("640 dollars", "BILL", "", ORDER=order, DAY="2026-05-06")
        does("all of it", "PAID", "is closed", INVOICE=newest("AR_Invoices", "AR_Invoice_ID"), DAY="2026-05-07")
        refuses("no reason", "CREDIT", "how much and why", ORDER=order, AMOUNT=100, WHO=3, DAY="2026-05-08")
        refuses("more than was invoiced", "CREDIT", "is too much", ORDER=order, AMOUNT=641, WHY="Late", WHO=3, DAY="2026-05-08")
        refuses("a return and an order", "CREDIT", "not both", ORDER=order, RETURN=back, AMOUNT=1, WHY="Late", WHO=3, DAY="2026-05-08")
        does("it came late", "CREDIT", "$100.00 is left for another invoice", ORDER=order, AMOUNT=100, WHY="Came late", WHO=3, DAY="2026-05-08")
        credit = newest("Customer_Credits", "Credit_ID")
        look()
        # Blue River still owes 786.50 on one of V1's invoices
        other = one("SELECT AR_Invoice_ID FROM CASCADE_AR_Invoices WHERE Customer_ID = 2 AND Status <> 'PAID'")
        refuses("another customer's invoice", "USECREDIT", "of another customer", CREDIT=credit, INVOICE=one("SELECT AR_Invoice_ID FROM CASCADE_AR_Invoices WHERE Customer_ID <> 2 AND Status <> 'PAID' ORDER BY AR_Invoice_ID"), DAY="2026-05-20")
        refuses("more than is left of it", "USECREDIT", "$100.00 is left", CREDIT=credit, INVOICE=other, AMOUNT=101, DAY="2026-05-20")
        refuses("before we gave it", "USECREDIT", "before the credit", CREDIT=credit, INVOICE=other, DAY="2026-05-07")
        does("40 for another invoice", "USECREDIT", "$60.00 of the credit is left", CREDIT=credit, INVOICE=other, AMOUNT=40, DAY="2026-05-20")
        check(ask("SELECT COUNT(*) FROM CASCADE_GL_Entries WHERE Source_Ref LIKE 'CU-%'")[0] == [["0"]], "dollars against dollars change nothing in the books")
        tries("the rest back", "USECREDIT", "credit 1000", CREDIT=credit, DAY="2026-05-21")
        does("the rest back", "USECREDIT", "All of the credit is used", CREDIT=credit, METHOD="CHECK", DAY="2026-05-21")
        entry("CU-260001", 1, ("1100", 60.0), ("1000", -60.0))
        refuses("it is used up", "USECREDIT", "is used", CREDIT=credit, DAY="2026-05-22")
        agrees("after a credit went two ways")

        # ---- goods that come back before they are invoiced are left out of the invoice
        does("two coils", "SELL", "", CUSTOMER=3, PART1=16, QTY1=2, DAY="2026-05-01")
        order = order_of("SO-260009")
        price = flat(ask(f"SELECT Unit_Price FROM CASCADE_SO_Lines WHERE SO_ID = {order}")[0])[0][0]
        does("they go out", "SHIP", "", ORDER=order, DAY="2026-05-05")
        does("one is not what they ordered", "AGREE", "", PART1=line_of(order, 16), QTY1=1, WHY=3, DAY="2026-05-06")
        does("and it is back before the invoice", "BACK", "There is nothing to give back", LINE=newest("Return_Lines", "Return_Line_ID"), GOOD=1, WHO=11)
        refuses("there is no credit for it", "CREDIT", "waits for a credit", RETURN=newest("Returns", "Return_ID"), WHO=3)
        does("the other one", "BILL", f"${price:,.2f}", ORDER=order, DAY="2026-05-08")
        does("that is all", "PAID", "is closed", INVOICE=newest("AR_Invoices", "AR_Invoice_ID"), DAY="2026-05-09")
        refuses("twice", "BILL", "", ORDER=order, DAY="2026-05-10")
        agrees("after goods that were never invoiced came back")

        # ---- faulty, and the customer gets a new one: no credit, and no second invoice
        does("a pump", "SELL", "", CUSTOMER=3, PART1=15, QTY1=1, DAY="2026-05-01")
        order = order_of("SO-260010")
        pump = line_of(order, 15)
        does("it goes out", "SHIP", "", ORDER=order, DAY="2026-05-15", PLACE=1)
        does("640 dollars", "BILL", "", ORDER=order, DAY="2026-05-15")
        was = sale("SO-260010")
        does("a new one for it", "AGREE", "New ones go out on the same order", PART1=pump, QTY1=1, WHY=1, INSTEAD="Y", DAY="2026-05-16")
        does("the bad one is here", "BACK", "New ones to go on SO-260010: 1", LINE=newest("Return_Lines", "Return_Line_ID"), SCRAP=1, WHO=11, DAY="2026-05-17")
        check(sale("SO-260010")[0] == "PICKING", "the order waits for the new one", sale("SO-260010"))
        does("the new one", "SHIP", "All of the order has gone", ORDER=order, DAY="2026-05-18", PLACE=3)
        refuses("it was invoiced already", "BILL", "", ORDER=order, DAY="2026-05-18")
        check(sale("SO-260010") == was, "the order is as it was before", (was, sale("SO-260010")))
        agrees("after a new one went out")

        # ---- a customer in Hamburg: 558.95 euros for a pump. A euro is 1.155 dollars at the invoice and 1.17 when we pay it back
        does("two pumps for euros", "SELL", "EUR 1,117.90", CUSTOMER=8, PART1=15, QTY1=2, DAY="2026-05-01")
        order = order_of("SO-260011")
        more = form("ADJUST", ITEM=15, PLACE=1, CHANGE=9, WHY=4, WHO=9, DAY="2026-05-01")
        check(more[0] == "OK", "more pumps are found", more)
        does("they go out", "SHIP", "", ORDER=order, DAY="2026-05-05", PLACE=1)
        does("in euros", "BILL", "", ORDER=order, DAY="2026-05-08")
        does("all of it", "PAID", "is closed", INVOICE=newest("AR_Invoices", "AR_Invoice_ID"), DAY="2026-05-15")
        does("one came damaged", "AGREE", "EUR 558.95", PART1=line_of(order, 15), QTY1=1, WHY=2, DAY="2026-05-18")
        does("here", "BACK", "EUR 558.95 of goods", LINE=newest("Return_Lines", "Return_Line_ID"), SCRAP=1, WHO=11)
        does("in euros", "CREDIT", "EUR 558.95 is left", RETURN=newest("Returns", "Return_ID"), WHO=3)
        entry("SC-260003", 1, ("4100", 645.59), ("1100", -645.59))
        check(any(r[1:3] == ["Our credit", "CN-260003"] and r[5:7] == [558.95, "EUR"] for r in view("v_Other_Money")) or [r for r in view("v_Other_Money") if r[2] == "CN-260003"], "a credit in euros is listed with what the rate does", view("v_Other_Money"))
        does("paid back", "USECREDIT", "All of the credit is used", CREDIT=newest("Customer_Credits", "Credit_ID"), DAY="2026-05-22")
        entry("CU-260002", 1, ("1100", 645.59), ("1000", -653.97), ("5500", 8.38))
        agrees("after euros went back")

        # ---- less usual ones. Of four pumps in euros, two come one by one and the third never does; part of the price was given back before
        does("four pumps for euros", "SELL", "", CUSTOMER=8, PART1=15, QTY1=4, DAY="2026-05-15")
        order = order_of("SO-260012")
        does("they go out", "SHIP", "All of the order has gone", ORDER=order, DAY="2026-05-15", PLACE=1)
        does("in euros", "BILL", "", ORDER=order, DAY="2026-05-15")
        each = flat(ask(f"SELECT Unit_Price FROM CASCADE_SO_Lines WHERE SO_ID = {order}")[0])[0][0]
        does("three should come back", "AGREE", "", PART1=line_of(order, 15), QTY1=3, WHY=4, DAY="2026-05-18")
        back, line = newest("Returns", "Return_ID"), newest("Return_Lines", "Return_Line_ID")
        does("the first", "BACK", "More of this return", LINE=line, QTY=1, GOOD=1, WHO=11, DAY="2026-05-18")
        does("credit for the first, and we keep nothing", "CREDIT", f"EUR {each:,.2f}", RETURN=back, FEE=0, WHO=3)
        does("the second", "BACK", "More of this return", LINE=line, QTY=1, GOOD=1, WHO=11, DAY="2026-05-19")
        does("no more will come", "BACK", "no more of RP-200 will come", LINE=line, QTY=0, LAST="Y", WHO=11, DAY="2026-05-20")
        check(one(f"SELECT Status FROM CASCADE_Returns WHERE Return_ID = {back}") == "HERE", "the return waits for its second credit")
        does("we keep all of the second", "CREDIT", "EUR 0.00", RETURN=back, FEE=each, WHO=3)
        check(one(f"SELECT Status FROM CASCADE_Returns WHERE Return_ID = {back}") == "DONE", "the return is done")
        does("an amount off the others", "CREDIT", "approved by", ORDER=order, AMOUNT=round(each + 100, 2), WHY="Scratches", WHO=3, DAY="2026-05-20")
        agrees("after credits in parts")
        does("the last two should come back", "AGREE", "", PART1=line_of(order, 15), QTY1=2, WHY=1, DAY="2026-05-21")
        back, line = newest("Returns", "Return_ID"), newest("Return_Lines", "Return_Line_ID")
        does("they are here", "BACK", "", LINE=line, GOOD=2, WHO=11)
        does("no more than was invoiced", "CREDIT", "EUR 100.00 of it was given back already", RETURN=back, WHO=3)
        given = flat(ask(f"SELECT SUM(Total_Amount) AS T, SUM(Goods_Amount) AS G FROM CASCADE_Customer_Credits WHERE SO_ID = {order}")[0])[0]
        check(given == [round(4 * each, 2)] * 2, "the credits are as much as the invoice, and no more", (given, each))
        does("a return nobody sends", "AGREE", "", PART1=3, QTY1=1, WHY=4, DAY="2026-05-21")
        does("none came", "BACK", "no more of RP-200 will come", LINE=newest("Return_Lines", "Return_Line_ID"), QTY=0, LAST="Y", WHO=11)
        check(one(f"SELECT Status FROM CASCADE_Returns WHERE Return_ID = {newest('Returns', 'Return_ID')}") == "CANCELLED", "that return is cancelled")
        agrees("after the less usual ones")

        # ---- we send goods back. 12 shafts at 48 dollars came, 2 of them rejected at the door, and all 12 were invoiced
        does("shafts", "REQUEST", "", WHO=16, PART1=1, QTY1=12, DAY="2026-04-01")
        does("576 dollars", "APPROVE", "", REQUEST=newest("Purchase_Requests", "Request_ID"), WHO=3)
        buy, line = newest("Purchase_Orders", "PO_ID"), newest("PO_Lines", "POLine_ID")
        refuses("nothing came", "SENDBACK", "0 of", LINE=line, QTY=1, WHY=1, DAY="2026-04-16")
        does("ten good ones", "RECEIVE", "2 rejected", LINE=line, REJECTED=2, PLACE=1, DAY="2026-04-15")
        does("all twelve", "INVOICE", "Look at it", PO=buy, NUMBER="S-1", AMOUNT=576, DAY="2026-04-16")
        bill, before = newest("AP_Invoices", "AP_Invoice_ID"), shelf(1)
        match = lambda: next(r for r in view("v_Order_Match") if r[0] == one(f"SELECT PO_Number FROM CASCADE_Purchase_Orders WHERE PO_ID = {buy}"))[2:10]  # noqa: E731    status, ordered, accepted, invoiced, paid, over, sent back, credited
        refuses("more than we have of it", "SENDBACK", "10 of", LINE=line, QTY=11, WHY=1, DAY="2026-04-17")
        refuses("how many", "SENDBACK", "How many go back", LINE=line, WHY=1, DAY="2026-04-17")
        refuses("before they came", "SENDBACK", "before they came", LINE=line, QTY=1, WHY=1, DAY="2026-04-14")
        refuses("rejected, from a shelf", "SENDBACK", "no warehouse of ours", LINE=line, REJECTED="Y", PLACE=1, WHY=2, DAY="2026-04-17")
        does("the two that were rejected", "SENDBACK", "Enter their credit when it comes", LINE=line, REJECTED="Y", WHY=2, DAY="2026-04-17")
        check(ask("SELECT COUNT(*) FROM CASCADE_GL_Entries WHERE Source_Ref LIKE 'VR-%'")[0] == [["0"]] and shelf(1) == before, "they never were in our stock or books, so nothing changes there")
        refuses("the same two again", "SENDBACK", "0 of", LINE=line, REJECTED="Y", WHY=2, DAY="2026-04-18")
        tries("three from the shelf", "SENDBACK", "credit 1200 Inventory: $144.00", LINE=line, QTY=3, WHY=1, DAY="2026-04-18")
        ask(change=[("INSERT INTO CASCADE_GL_Journal (Entry_Date, Account_ID, Debit, Credit, Source_Module, Source_Ref, Period) VALUES ('2026-04-18', 3, 1, 0, 'PROCUREMENT', 'VR-260001', '2026-04')", 1)])
        refuses("the ledger refuses the entry", "SENDBACK", "no header", LINE=line, QTY=3, WHY=1, DAY="2026-04-18")
        ask(change=[("DELETE FROM CASCADE_GL_Journal WHERE Source_Ref = 'VR-260001'", 1)])
        does("three from the shelf", "SENDBACK", "worth $336.00", LINE=line, QTY=3, WHY=1, PLACE=1, DAY="2026-04-18")
        entry("VR-260001", 1, ("2050", 144.0), ("1200", -144.0))
        check(before["1"] - shelf(1)["1"] == 3, "three are off the shelf", (before, shelf(1)))
        look()
        refuses("more than what we kept is worth", "PAY", "worth $336.00", INVOICE=bill, DAY="2026-04-20")
        refuses("more than they invoiced", "VCREDIT", "is too much", PO=buy, NUMBER="C-1", AMOUNT=577, DAY="2026-04-20")
        refuses("before the goods went", "VCREDIT", "before the goods went back", PO=buy, NUMBER="C-1", AMOUNT=240, DAY="2026-04-17")
        tries("too little", "VCREDIT", "it should be $240.00", PO=buy, NUMBER="C-1", AMOUNT=200, DAY="2026-04-20")
        does("for both", "VCREDIT", "as much as it should be", PO=buy, NUMBER="C-1", AMOUNT=240, DAY="2026-04-20")
        entry("VC-260001", 1, ("2000", 240.0), ("2050", -240.0))
        check(match() == ["RECEIVED", 576, 480, 576, 240, 0, 144, 240], "order, goods, invoice and credit agree", match())
        refuses("their number is here", "VCREDIT", "here already", PO=buy, NUMBER="c-1", AMOUNT=1, DAY="2026-04-20")
        does("what is left", "PAY", "paid in full", INVOICE=bill, DAY="2026-04-21")
        agrees("after a vendor's credit")

        # two more, after we paid: 50 of the 96 dollars for another invoice of theirs, and 46 back. And one for which they send a new one
        does("two more", "SENDBACK", "", LINE=line, QTY=2, WHY=1, PLACE=1, DAY="2026-04-22")
        does("96 dollars", "VCREDIT", "$96.00 is left", PO=buy, NUMBER="C-2", AMOUNT=96, DAY="2026-04-23")
        credit = newest("Vendor_Credits", "Vendor_Credit_ID")
        look()
        vendor = one(f"SELECT Vendor_ID FROM CASCADE_Purchase_Orders WHERE PO_ID = {buy}")
        does("three more shafts", "REQUEST", "", WHO=16, PART1=1, QTY1=10, DAY="2026-04-01")
        does("of another order", "APPROVE", "", REQUEST=newest("Purchase_Requests", "Request_ID"), WHO=3)
        does("they come", "RECEIVE", "", LINE=newest("PO_Lines", "POLine_ID"), PLACE=1, DAY="2026-04-22")
        does("with an invoice", "INVOICE", "It asks for what we accepted", PO=newest("Purchase_Orders", "PO_ID"), NUMBER="S-2", AMOUNT=480, DAY="2026-04-23")
        other = one(f"SELECT AP_Invoice_ID FROM CASCADE_AP_Invoices WHERE Vendor_ID = {vendor} AND Status <> 'PAID'")
        does("50 for another invoice", "VUSE", "$46.00 of the credit is left", CREDIT=credit, INVOICE=other, AMOUNT=50, DAY="2026-04-24")
        check("They still owe us a credit: C-2, $46.00" in form("PAY", 1, INVOICE=other, AMOUNT=10, DAY="2026-04-24", ANYWAY="Y")[1], "who pays that vendor is told about the rest", form("PAY", 1, INVOICE=other, AMOUNT=10, DAY="2026-04-24", ANYWAY="Y"))
        does("the rest came back", "VUSE", "They paid $46.00", CREDIT=credit, METHOD="CHECK", NUMBER="7781", DAY="2026-04-25")
        entry("VU-260001", 1, ("1000", 46.0), ("2000", -46.0))
        does("one, for a new one", "SENDBACK", "New ones to come on", LINE=line, QTY=1, WHY=1, INSTEAD="Y", PLACE=1, DAY="2026-04-26")
        check(match()[0] == "PARTIAL", "the order waits for it", match())
        does("the new one", "RECEIVE", "All of the order is here", LINE=line, PLACE=1, DAY="2026-04-28")
        check(match()[5] == 0, "and nothing is owed for it", match())
        agrees("after new ones came")

        # ---- a lot that is on hold goes back, out of its own place
        does("motors come in", "RECEIVE", "", LINE=7, DAY="2026-05-04")
        does("they are a lot", "PUTAWAY", "", ITEM=5, NUMBER="M-1", DAY="2026-05-04")
        lot = one("SELECT Lot_ID FROM CASCADE_Lots WHERE Lot_Number = 'M-1'")
        does("nobody may use it", "HOLD", "", LOT=lot)
        spot = one(f"SELECT Place_ID FROM CASCADE_Stock_Places WHERE Lot_ID = {lot} AND Qty_Here > 0")
        many = flat(ask(f"SELECT Qty_Here FROM CASCADE_Stock_Places WHERE Place_ID = {spot}")[0])[0][0]
        does("two of it", "SENDBACK", "M-1", LINE=7, QTY=2, SPOT=spot, WHY=1, DAY="2026-05-20")
        check(flat(ask(f"SELECT Qty_Here FROM CASCADE_Stock_Places WHERE Place_ID = {spot}")[0])[0][0] == many - 2 and flat(ask(f"SELECT Qty FROM CASCADE_Stock_Trail WHERE Lot_ID = {lot} AND Reference_Type = 'VR'")[0]) == [[-2.0]], "they left the lot, and its trail says so")
        agrees("at the end")
        placed = ask("SELECT Item_ID, Warehouse_ID, SUM(Qty_Here) AS Q FROM CASCADE_Stock_Places GROUP BY Item_ID, Warehouse_ID")[0]
        levels = {(i, w): float(q) for i, w, q in ask("SELECT Item_ID, Warehouse_ID, Qty_OnHand FROM CASCADE_Stock_Levels")[0]}
        check(all(float(q) <= levels[i, w] + 1e-6 for i, w, q in placed), "no bin or lot holds more than its warehouse", placed)
        for name in g.VIEWS:
            if "RETURN" in name.upper() or "CREDIT" in name.upper() or name in ("v_Why_It_Came_Back", "v_Stock_Trail"):
                rows = view(name)
                check(bool(rows) and not any("UNMATCHED" in str(c) for r in rows for c in r), f"the list {name} has rows, each with all its names", rows[:3])

        (home / "check.dts").write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES")] + [
            f"SET PATH LMDB {(home / 'data').as_posix()}", "DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", "? GLCHECK()"]) + "\n", encoding="utf-8")
        said = subprocess.run([str(program), "--script", str(home / "check.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120).stdout
        check("OK:" in said and "REFUSED" not in said, "the ledger's own check finds nothing wrong", said[-400:])

        names = sorted({b[3] for f in RETURNS for b in g.FORMS[f][5] if b[3]})
        check(offered == set(names), "every box offered something when there was something to do", set(names) - offered)

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
