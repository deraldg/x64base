#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's quotes keep their rules, that an invoice keeps its lines, and that the printed papers say what the tables say
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's quotes and printed papers (cascade_quotes.py and cascade_papers.py in systems/cascade_erp/scripts), without a window.

    python cascade_quotes_test.py <dottalkpp>   every form of them, through the app's own work.py, on a copy in a temporary folder
Nothing is written in the tree. The amounts were worked by hand from V1's prices and stock, and the sample rates.
"""
import html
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
from cascade_papers import Papers  # noqa: E402
from cascade_quotes import Quoter  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from cascade_rights import Keyholder  # noqa: E402
from cascade_signed_in import EVERYBODY, by_hand, signed_in  # noqa: E402

FORMS = ("QUOTE", "QUOTEYES", "QUOTENO", "PRINT")
failures = 0


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


# The office is one long chain of classes, and a name used twice breaks the form of the other one without a word.
for c in (Quoter, Papers):
    twice = [(n, o.__name__) for n in vars(c) if n != "T" and not n.startswith("__") for o in Quoter.__mro__ if o is not c and n in vars(o)]
    check(not twice, f"{c.__name__} uses no name of another class", twice)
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
            subprocess.run([sys.executable, "-I", str(g.V2 / "work/work.py"), str(request), str(answer)], stdout=subprocess.DEVNULL, timeout=120)
            first, _nl, rest = answer.read_text(encoding="utf-8").partition("\n") if answer.is_file() else ("no answer", "", "")
            return first, rest

        def does(what, name, says="", **fields):
            first, rest = form(name, **fields)
            check(first == "OK" and says in rest, f"{g.FORMS[name][0]}: {what}", first + " " + rest)

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Quotes", "Quote_Lines", "Sales_Orders", "SO_Lines", "Shipments", "AR_Invoices", "Invoice_Lines", "GL_Journal")] + [
            "SELECT Quote_ID, Status, Quote_Reason_ID FROM CASCADE_Quotes ORDER BY Quote_ID", "SELECT SUM(Qty_Taken) FROM CASCADE_Quote_Lines"]

        def refuses(why, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, **fields)
            check(first == "NO" and says in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: refused, {why}", first + " " + rest)

        def tries(what, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, 1, **fields)
            check(first == "OK" and "Only tried" in rest and says in rest and "OPEN " not in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: {what} can be tried, and nothing is written or printed", first + " " + rest)

        flat = lambda rows: [[float(x) if re.fullmatch(r"-?\d+\.\d+", x or "") else x for x in r] for r in rows]  # noqa: E731
        one = lambda q: ask(q)[0][0][0]  # noqa: E731
        newest = lambda table, key: one(f"SELECT MAX({key}) FROM CASCADE_{table}")  # noqa: E731

        def paper(name):
            """A printed page as text, with | between its cells."""
            text = (home / "data/papers" / f"{name}.html").read_text(encoding="utf-8").partition("</style>")[2]
            return html.unescape(re.sub(r"<[^>]*>", "", re.sub(r"<t[dh]>", "|", text)))

        def says(name, *some, never=()):
            text = paper(name)
            missing, wrong = [s for s in some if s not in text], [s for s in never if s in text]
            check(not missing and not wrong, f"the page {name} says what it must", (missing, wrong, text))

        def lines_agree(when):
            """What an invoice or a credit says line by line is what it asks or gives for goods."""
            bills, credits = ask("SELECT i.Invoice_Number, i.Total_Amount - i.Tax_Amount AS Q, l.S FROM CASCADE_AR_Invoices i JOIN (SELECT AR_Invoice_ID, SUM(Line_Amount) AS S FROM CASCADE_Invoice_Lines GROUP BY AR_Invoice_ID) l ON l.AR_Invoice_ID = i.AR_Invoice_ID",
                                 "SELECT k.Credit_Number, k.Goods_Amount, l.S FROM CASCADE_Customer_Credits k JOIN (SELECT Credit_ID, SUM(Line_Amount) AS S FROM CASCADE_Invoice_Lines WHERE Credit_ID > 0 GROUP BY Credit_ID) l ON l.Credit_ID = k.Credit_ID")
            check(len(bills) == int(one("SELECT COUNT(*) FROM CASCADE_AR_Invoices")) and all(abs(float(q) - float(s)) < .005 for _n, q, s in bills) and all(abs(float(q) + float(s)) < .005 for _n, q, s in credits), f"the lines of every invoice and credit come to its amount {when}", (bills, credits))

        lines_agree("at the start")
        offered = {n for n in {b[3] for f in FORMS for b in g.FORMS[f][5] if b[3]} if ask(g.CHOICES[n])[0]}

        # ---- a quote. Alpha pays 895 for a drive unit, and 870 from 5 on. 8 are on the shelves, and order 1 waits for 2. Valves: 7, and orders 3 and 5 wait for 5
        offer = dict(CUSTOMER=1, PART1=14, QTY1=4, PRICE1=880, PART2=16, QTY2=10, DAY="2026-05-01", REP=12, NOTE="Delivered to the dock")
        refuses("nobody", "QUOTE", "Say which customer", PART1=14, QTY1=1, DAY="2026-05-01")
        refuses("nothing", "QUOTE", "Say what is asked for", CUSTOMER=1, DAY="2026-05-01")
        refuses("a price of nothing", "QUOTE", "Say what the price", CUSTOMER=1, PRICE1=5, DAY="2026-05-01")
        refuses("a part without a price", "QUOTE", "has no price", CUSTOMER=1, PART1=1, QTY1=1, DAY="2026-05-01")
        refuses("good until before it is written", "QUOTE", "cannot be good until", **{**offer, "UNTIL": "2026-04-30"})
        refuses("below our cost", "QUOTE", "costs us $520.00", **{**offer, "PRICE1": 519.99})
        refuses("half a cent", "QUOTE", "more than two decimals", **{**offer, "PRICE1": 880.005})
        tries("a quote", "QUOTE", "$7,720.00", **offer)
        first, rest = form("QUOTE", **offer)
        # 4 x 880 + 10 x 420 = 7720. They cost 4 x 520 + 10 x 220 = 4280, and 3440 of 7720 is 45 %
        check(first == "OK" and all(x in rest for x in ("Quote QT-260003 for Alpha Robotics: $7,720.00, good until 2026-05-31", "4 of PDU-100 at $880.00, and our lists say $895.00, from stock", "From 5 on, our lists say $870.00", "8 days after the order: 2 are free now", "$3,440.00 is left", "45 %")), "a quote says what it is worth to us", first + " " + rest)
        says("quote-QT-260003", "Alpha Robotics", "10 Automation Way", "Good until: May 31, 2026", "|Precision Drive Unit PDU-100|4|$880.00|$3,520.00|from stock", "|10|$420.00|$4,200.00|about 8 days", "$7,720.00", "Leah Brooks", "Delivered to the dock", "within 30 days", never=("895", "870", "3,440", "45 %", "|$520.00"))
        q3 = newest("Quotes", "Quote_ID")
        refuses("another customer's", "QUOTE", "is Alpha Robotics's", CUSTOMER=2, OLD=q3, DAY="2026-05-02")
        does("another one in its place", "QUOTE", "It takes the place of QT-260003", OLD=q3, DAY="2026-05-02")
        q4 = newest("Quotes", "Quote_ID")
        check(flat(ask(f"SELECT Status, Total_Amount, Employee_ID, Old_Quote FROM CASCADE_Quotes WHERE Quote_ID >= {q3} ORDER BY Quote_ID")[0]) == [["REPLACED", 7720, "12", ""], ["OPEN", 7720, "12", "QT-260003"]], "it has the same goods and prices, and the old one says so")
        refuses("the old one", "QUOTEYES", "a newer one took its place", QUOTE=q3, DAY="2026-05-03")
        does("the old one can still be read", "PRINT", "Quote QT-260003 is open as a page", QUOTE=q3)
        says("quote-QT-260003", "replaced by a newer one", never=("sign here",))

        # ---- yes, to all of the drive units and half of the valves
        refuses("more than was quoted", "QUOTEYES", "Write a new quote", QUOTE=q4, TAKE1=5, DAY="2026-05-10")
        refuses("none of it", "QUOTEYES", "none of it", QUOTE=q4, TAKE1=0, TAKE2=0, DAY="2026-05-10")
        refuses("a line that is not there", "QUOTEYES", "only 2 lines", QUOTE=q4, TAKE3=1, DAY="2026-05-10")
        refuses("before the quote", "QUOTEYES", "before the quote", QUOTE=q4, DAY="2026-05-01")
        yes = dict(QUOTE=q4, TAKE2=5, DAY="2026-05-10", THEIRNO="PO-77/A")
        tries("a yes", "QUOTEYES", "$5,620.00", **yes)
        does("the order is at the quote's prices", "QUOTEYES", "$5,620.00, wanted on 2026-05-18", **yes)
        order = newest("Sales_Orders", "SO_ID")
        got = ask(f"SELECT SO_Number, Their_Number, Quote_ID, Sales_Rep_ID, Status FROM CASCADE_Sales_Orders WHERE SO_ID = {order}", f"SELECT Item_ID, Qty_Ordered, Unit_Price FROM CASCADE_SO_Lines WHERE SO_ID = {order} ORDER BY Line_Number",
                  f"SELECT Status, Closed_Date FROM CASCADE_Quotes WHERE Quote_ID = {q4}", f"SELECT Qty_Taken FROM CASCADE_Quote_Lines WHERE Quote_ID = {q4} ORDER BY Line_Number")
        check([flat(x) for x in got] == [[["SO-260007", "PO-77/A", q4, "12", "CONFIRMED"]], [["14", 4, 880], ["16", 5, 420]], [["ORDERED", "2026-05-10"]], [[4], [5]]], "the order, its lines and the quote agree", got)
        refuses("twice", "QUOTEYES", "said yes", **yes)
        refuses("the same order number again", "SELL", "already, so this may be the same order", CUSTOMER=1, PART1=18, QTY1=1, DAY="2026-05-11", THEIRNO="PO-77/A")
        does("another customer may have that number", "SELL", "SO-260008", CUSTOMER=3, PART1=15, QTY1=2, PART2=16, QTY2=2, DAY="2026-05-11", THEIRNO="PO-77/A")
        mixed = newest("Sales_Orders", "SO_ID")

        # ---- the sample's own quote: 4 x 890 + 2 x 125. Since then our list went up
        ask(change=[("UPDATE CASCADE_Price_Lists SET Price = 990 WHERE Price_ID = 8", 1)])
        refuses("after its last day", "QUOTEYES", "was good until 2026-04-26", QUOTE=1, DAY="2026-05-01")
        does("at the old price all the same", "QUOTEYES", "$3,810.00", QUOTE=1, DAY="2026-05-01", ANYWAY="Y")

        # ---- no
        does("one that is turned down", "QUOTE", "QT-260005", CUSTOMER=2, PART1=15, QTY1=3, DAY="2026-05-05", UNTIL="2026-05-12")
        q5 = newest("Quotes", "Quote_ID")
        refuses("no reason we know", "QUOTENO", "from the list", QUOTE=q5, WHY=99, DAY="2026-05-06")
        does("because of the price", "QUOTENO", "said no to QT-260005: Our price", QUOTE=q5, WHY=1, DAY="2026-05-06")
        refuses("they said no", "QUOTEYES", "the customer said no", QUOTE=q5, DAY="2026-05-07")
        # 4200 was late, 1860 too dear, and 7720 and 3810 were ordered
        got = flat(ask(g.VIEWS["v_Quote_Results"][2])[0])
        check([r[:3] for r in got] == [["no: Our price", "1", "1860"], ["no: We could not be there in time", "1", "4200"], ["ordered", "2", "11530"]], "what became of the quotes is counted", got)

        # ---- in euros, at the rate of May 1. 400 is the agreed price of a valve, in euros
        euro = float(one("SELECT Exchange_Rate FROM CASCADE_Exchange_Rates WHERE Currency_ID = 3 AND Rate_Date = '2026-05-01'"))
        unit = round(895 / euro + 1e-9, 2)
        does("in euros", "QUOTE", f"EUR {unit + 800:,.2f}", CUSTOMER=8, PART1=14, QTY1=1, PART2=16, QTY2=2, PRICE2=400, DAY="2026-05-04")
        does("and the order is in them", "QUOTEYES", f"EUR {unit + 800:,.2f}", QUOTE=newest("Quotes", "Quote_ID"), DAY="2026-05-04")
        says("quote-QT-260006", f"|EUR {unit:,.2f}", "|EUR 400.00|EUR 800.00", "Hamburg, DE 20457", never=("$",))

        # ---- the goods, with a packing slip for each box
        pdu = one(f"SELECT SOLine_ID FROM CASCADE_SO_Lines WHERE SO_ID = {order} AND Item_ID = 14")
        does("two drive units", "SHIP", "Packing slip", ORDER=order, LINE=pdu, QTY=2, CARRIER=1, NUMBER="1Z-77", DAY="2026-05-11")
        slip = f"packing-SO-260007-{newest('Shipments', 'Shipment_ID')}"
        first_slip = paper(slip)
        says(slip, "Your order: PO-77/A", "Tracking number: 1Z-77", "Left on: May 11, 2026", "PDU-100|4|2|2|", "PV-300|5|0|5|", "still on your order", never=("$", "880"))
        does("the first invoice", "BILL", "Invoice AR-260007 is open as a page", ORDER=order)
        does("the rest", "SHIP", "All of the order has gone", ORDER=order, DAY="2026-05-12")
        says(f"packing-SO-260007-{newest('Shipments', 'Shipment_ID')}", "PDU-100|4|2||", "PV-300|5|5||", "This completes your order")
        does("the first slip again", "PRINT", "", SHIPMENT=int(newest("Shipments", "Shipment_ID")) - 1)
        check(paper(slip) == first_slip, "a slip that is printed again says the same")
        does("one that is packed", "PRINT", "", SHIPMENT=4)
        says("packing-SO-260001-4", "It has not left yet", "PDU-100|2|1|1|")

        # ---- the invoices keep their lines
        does("the second invoice", "BILL", "$3,860.00", ORDER=order)
        says("invoice-AR-260007", "|2|$880.00|$1,760.00", "Total|$1,760.00", "Your order: PO-77/A", "To be paid by: June 10, 2026", "UPS Freight, 1Z-77", "Please name AR-260007", never=("PV-300", "May 12"))
        says("invoice-AR-260008", "|2|$880.00|$1,760.00", "|5|$420.00|$2,100.00", "Total|$3,860.00", "May 12, 2026", never=("collect", "1Z-77"))
        does("a part is paid", "PAID", "", INVOICE=newest("AR_Invoices", "AR_Invoice_ID"), AMOUNT=1000)
        does("the invoice again", "PRINT", "", INVOICE=newest("AR_Invoices", "AR_Invoice_ID"))
        says("invoice-AR-260008", "Paid, or taken off|-$1,000.00", "Left to pay|$2,860.00")
        does("one of V1's own", "PRINT", "", INVOICE=1)
        says("invoice-AR-260001", "|2|$895.00|$1,790.00", "|2|$125.00|$250.00", "Left to pay|$1,640.00")
        refuses("two at once", "PRINT", "Choose one", INVOICE=1, QUOTE=1)
        refuses("nothing", "PRINT", "Choose one")
        refuses("no such invoice", "PRINT", "There is no invoice", INVOICE=999)
        lines_agree("after the invoices")

        # ---- two pumps are invoiced, one comes back, and two valves go before anybody gives the credit: 2 x 420 - 640 = 200
        pumps, valves = (one(f"SELECT SOLine_ID FROM CASCADE_SO_Lines WHERE SO_ID = {mixed} AND Item_ID = {i}") for i in (15, 16))
        does("the pumps", "SHIP", "", ORDER=mixed, LINE=pumps, DAY="2026-05-12")
        does("them", "BILL", "$1,280.00", ORDER=mixed)
        does("one pump", "AGREE", "", PART1=pumps, QTY1=1, WHY=1, DAY="2026-05-13")
        does("it is here", "BACK", "", LINE=newest("Return_Lines", "Return_Line_ID"), GOOD=1, WHO=10, DAY="2026-05-14")
        does("the valves", "SHIP", "", ORDER=mixed, LINE=valves, DAY="2026-05-15", QTY=1)
        first, rest = form("BILL", ORDER=mixed)
        check(first == "NO" and "nothing to invoice" in rest, "a valve for 420 is less than the pump of 640 that came back", first + " " + rest)
        # the rest of order SO-260007: one drive unit comes back after it was invoiced, and gets a credit of 880
        does("a drive unit", "AGREE", "", PART1=pdu, QTY1=1, WHY=1, DAY="2026-05-16")
        does("it is here too", "BACK", "", LINE=newest("Return_Lines", "Return_Line_ID"), GOOD=1, WHO=10, DAY="2026-05-17")
        does("for it", "CREDIT", "$880.00", RETURN=newest("Returns", "Return_ID"), WHO=15)
        got = flat(ask(f"SELECT Qty_Invoiced, Unit_Price, Line_Amount, SOLine_ID FROM CASCADE_Invoice_Lines WHERE Credit_ID = {newest('Customer_Credits', 'Credit_ID')}")[0])
        check(got == [[-1, 880, -880, pdu]], "the credit takes its line of the invoices back", got)
        does("the pump", "CREDIT", "$220.00", RETURN=int(newest("Returns", "Return_ID")) - 1, WHO=15)
        lines_agree("after the credits")

        # ---- with sales tax. Alpha is in Seattle: 6.5 + 4.05 = 10.55 %. 895 x 10.55 % = 94.42
        does("Washington", "COLLECT", "", OFFICE=1, DAY="2026-06-01", NUMBER="WA-123-456")
        does("with its tax", "QUOTE", "$989.42", CUSTOMER=1, PART1=14, QTY1=1, DAY="2026-06-02")
        says("quote-QT-260007", "Sales tax, estimated|$94.42", "Total|$989.42")
        does("the order with its tax", "QUOTEYES", "$989.42", QUOTE=newest("Quotes", "Quote_ID"), DAY="2026-06-02")
        last = newest("Sales_Orders", "SO_ID")
        does("it goes", "SHIP", "", ORDER=last, DAY="2026-06-03")
        does("the invoice with tax", "BILL", "$989.42", ORDER=last)
        says(f"invoice-{one('SELECT MAX(Invoice_Number) FROM CASCADE_AR_Invoices')}", "Washington state sales tax, 6.5 %|$58.1", "Seattle local sales tax, 4.05 %|$36.2", "Our number with Washington: WA-123-456", "Total|$989.42")
        # the goods of a lot: the slip names it, and the page has no column for lots when there are none
        place = one("SELECT Warehouse_ID FROM CASCADE_Stock_Levels WHERE Item_ID = 14 AND Qty_OnHand >= 1 ORDER BY Warehouse_ID LIMIT 1")
        does("drive units get a lot", "PUTAWAY", "", ITEM=14, PLACE=place, QTY=1, NUMBER="DU-77", DAY="2026-06-03")
        does("all there are", "SELL", "", CUSTOMER=3, PART1=14, QTY1=4, DAY="2026-06-03", ANYWAY="Y")
        last = newest("Sales_Orders", "SO_ID")
        does("the one of the lot last", "SHIP", "", ORDER=last, PLACE=place, DAY="2026-06-04")
        says(f"packing-SO-2600{int(last):02d}-{newest('Shipments', 'Shipment_ID')}", "|Lot|", "PDU-100|DU-77: 1|4|4||")
        check("Lot" not in first_slip, "a slip without lots has no column for them")
        does("they buy to sell again", "TAXED", "", CUSTOMER=1, PERMIT="A-900")
        does("an order without it", "SELL", "$125.00", CUSTOMER=1, PART1=18, QTY1=1, DAY="2026-06-04")
        last = newest("Sales_Orders", "SO_ID")
        does("the hour", "SHIP", "", ORDER=last, DAY="2026-06-04")
        does("the invoice without tax", "BILL", "$125.00", ORDER=last)
        says(f"invoice-{one('SELECT MAX(Invoice_Number) FROM CASCADE_AR_Invoices')}", "buys to sell again, permit A-900", "Total|$125.00", never=("Our number",))
        lines_agree("at the end")

        rows = flat(ask(g.VIEWS["v_Books_Match"][2])[0])
        check(len(rows) >= 11 and not [r for r in rows if abs(r[5]) > .004], "books and papers agree at the end", rows)
        for name in ("v_Quotes", "v_Quote_Lines", "v_Quote_Results", "v_Invoice_Lines"):
            rows = flat(ask(g.VIEWS[name][2])[0])
            check(bool(rows) and not any("UNMATCHED" in str(c) for r in rows for c in r), f"the list {name} has rows, each with all its names", rows[:3])
        check(ask("SELECT COUNT(*) FROM CASCADE_Quotes WHERE Status = 'DRAFT'", "SELECT COUNT(*) FROM CASCADE_Sales_Orders WHERE Status = 'DRAFT'") == [[["0"]], [["0"]]], "no paper is left half written")
        names = {b[3] for f in FORMS for b in g.FORMS[f][5] if b[3]}
        check(offered == names, "every box offers something from the start", names - offered)

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
