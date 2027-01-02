#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's sales tax, payments over several invoices and bank statements keep their rules, and that papers, books and bank agree after each of them
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's sales tax, payments and bank statements (cascade_tax.py, cascade_payments.py, cascade_statement.py and cascade_bank.py in systems/cascade_erp/scripts), without a window.

    python cascade_money_test.py <dottalkpp>   every input form of them, through the app's own work.py, on a copy in a temporary folder
Nothing is written in the tree. The amounts were worked by hand from V1's prices, the sample rates, and the tax rates of 2026 as the tax offices publish them. Without the program, only the reading of files is tested.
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
import cascade_statement  # noqa: E402
from cascade_bank import Banker  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from company_kit.steps import Refused  # noqa: E402
from cascade_rights import Keyholder  # noqa: E402
from cascade_signed_in import EVERYBODY, by_hand, signed_in  # noqa: E402

FORMS = ("PAIDMANY", "KEPT", "PAYMANY", "COLLECT", "TAXED", "TAXRATE", "TAXOVER", "STATEMENT", "MATCHALL", "BANKLINE", "BYHAND", "UNMATCH", "BANKDONE")
failures = 0


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


# ---- what banks send, without the program
with tempfile.TemporaryDirectory() as tmp:
    def reads(text, name="x.csv", **more):
        path = Path(tmp) / name
        path.write_bytes(text if isinstance(text, bytes) else text.encode())
        try:
            return cascade_statement.read(path, **more)
        except Refused as no:
            return str(no)
    short = lambda got: got if isinstance(got, str) else ([(str(x["day"]), x["amount"]) for x in got["lines"]], got["end"])  # noqa: E731
    got = cascade_statement.read(g.V2 / "samples/april-2026.ofx", "4417")
    check((len(got["lines"]), got["end"], got["digits"], got["money"], got["lines"][2]["number"]) == (5, 151499.12, "4417", "USD", "10246"), "the sample statement is read", got)
    check(reads("Your account\n\nDate,Description,Amount,Balance\n05/04/2026,B,-5.00,\"1,115.00\"\n04/30/2026,A,(20.00),1120.00\n")["end"] == 1115.0, "a CSV with the newest line first ends with its first line")
    check(short(reads("Posting Date;Details;Debit;Credit\n2026-05-01;Cafe;12.5;\n2026-05-02;Two;;30\n")) == ([("2026-05-01", -12.5), ("2026-05-02", 30.0)], None), "money out and money in may have a column each")
    check("follow" in reads("Date,Description,Amount,Balance\n2026-05-01,A,5,105\n2026-05-02,B,5,120\n"), "a CSV whose balances do not follow is refused")
    check("which number" in reads("Date,Description,Amount\n04/05/2026,A,5\n", dollars=False) and short(reads("Date,Description,Amount\n04/05/2026,A,5\n"))[0] == [("2026-04-05", 5.0)] and short(reads("Date,Description,Amount\n04/05/2026,A,5\n30/05/2026,B,5\n", dollars=False))[0][0] == ("2026-05-04", 5.0),
          "a date that can be read in two ways is refused, unless another one says which")
    twins = reads("Date,Description,Amount\n2026-05-01,Fee,-5\n2026-05-01,Fee,-5\n")["lines"]
    check(len({x["ref"] for x in twins}) == 2, "two lines that are alike are two lines", twins)
    camt = ('<?xml version="1.0"?>%s<Document xmlns="urn:iso:std:iso:20022:tech:xsd:camt.053.001.02"><BkToCstmrStmt><Stmt><Acct><Id><Othr><Id>000-8802</Id></Othr></Id><Ccy>CAD</Ccy></Acct><Bal><Tp><CdOrPrtry><Cd>CLBD</Cd></CdOrPrtry></Tp><Amt Ccy="CAD">88.00</Amt><CdtDbtInd>CRDT</CdtDbtInd>'
            '<Dt><Dt>2026-05-31</Dt></Dt></Bal><Ntry><Amt Ccy="CAD">100.00</Amt><CdtDbtInd>CRDT</CdtDbtInd><Sts>BOOK</Sts><BookgDt><Dt>2026-05-20</Dt></BookgDt><AcctSvcrRef>A1</AcctSvcrRef></Ntry><Ntry><Amt Ccy="CAD">12.00</Amt><CdtDbtInd>DBIT</CdtDbtInd><Sts>BOOK</Sts>'
            '<BookgDt><Dt>2026-05-31</Dt></BookgDt><AddtlNtryInf>Fee</AddtlNtryInf></Ntry><Ntry><Amt Ccy="CAD">7.00</Amt><CdtDbtInd>DBIT</CdtDbtInd><Sts>PDNG</Sts><BookgDt><Dt>2026-05-31</Dt></BookgDt></Ntry></Stmt></BkToCstmrStmt></Document>')
    check(short(reads(camt % "", "x.xml", digits="8802")) == ([("2026-05-20", 100.0), ("2026-05-31", -12.0)], 88.0), "a camt.053 is read, without what the bank has not booked yet", reads(camt % "", "x.xml", digits="8802"))
    check("its own definitions" in reads(camt % '<!DOCTYPE x [<!ENTITY a "b">]>', "x.xml"), "XML that brings its own definitions is refused")
    check("No line" in reads("hello\nworld\n"), "a file that is no statement is refused")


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

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Receipts", "AR_Payments", "AP_Payments", "AR_Invoices", "Customer_Credits", "Tax_Lines", "Tax_Permits", "Tax_Rates", "Tax_Returns", "Bank_Statements", "Bank_Transactions", "Bank_Matches", "GL_Journal", "GL_Entries")] + [
            "SELECT SUM(Amount_Paid) FROM CASCADE_AR_Invoices", "SELECT SUM(Amount_Paid) FROM CASCADE_AP_Invoices", "SELECT SUM(Amount_Used) FROM CASCADE_Receipts", "SELECT SUM(Matched) FROM CASCADE_Bank_Transactions", "SELECT SUM(Tax_Return_ID) FROM CASCADE_Tax_Lines",
            "SELECT Tax_Area_ID, Checked_Until FROM CASCADE_Tax_Areas ORDER BY Tax_Area_ID", "SELECT Customer_ID, Tax_Area_ID, Permit_Number, Tax_Exempt FROM CASCADE_Customers ORDER BY Customer_ID", "SELECT Statement_ID, Status FROM CASCADE_Bank_Statements ORDER BY Statement_ID"]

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

        offered = set()

        def look():
            """Notes which boxes of the forms have something to offer now."""
            names = sorted({b[3] for f in FORMS for b in g.FORMS[f][5] if b[3]} - offered)
            offered.update(n for n, rows in zip(names, ask(*(g.CHOICES[n] for n in names))) if rows)

        newest = lambda table, key: one(f"SELECT MAX({key}) FROM CASCADE_{table}")  # noqa: E731
        bank = lambda n=0: view("v_Bank_Books")[n]  # noqa: E731

        def sold(customer, item, qty, day, billed=None, says="", **more):
            """An order that is shipped and invoiced. Returns (order, invoice)."""
            does(f"{qty} of {item} for customer {customer}", "SELL", "", CUSTOMER=customer, PART1=item, QTY1=qty, DAY=day, **more)
            order = newest("Sales_Orders", "SO_ID")
            does("it goes", "SHIP", "", ORDER=order, DAY=day)
            does("the invoice", "BILL", says, ORDER=order, DAY=billed or day)
            return order, newest("AR_Invoices", "AR_Invoice_ID")

        # ---- April, from the sample statement
        agrees("at the start")
        check(bank()[2:8] == [150000.0, "2026-04-01", 0.0, 0.0, 150000.0, "0"] or bank()[7] in ("0", 0.0), "the bank and the books start with the same", bank())
        refuses("no such statement", "BANKDONE", "no such statement", STATEMENT=1)
        refuses("a file of another account", "STATEMENT", "ends in 4417", ACCOUNT=2)
        refuses("another balance than the file's", "STATEMENT", "and not $1.00", ACCOUNT=1, END=1)
        tries("the sample", "STATEMENT", "5 lines", ACCOUNT=1)
        does("five lines, and none is in the books", "STATEMENT", "It looks like Blue River Pumps, for AR-260002", ACCOUNT=1)
        refuses("the same file twice", "STATEMENT", "here already", ACCOUNT=1)
        refuses("lines are open", "BANKDONE", "5 of its lines are not matched", STATEMENT=1)
        look()
        refuses("nobody says what", "BANKLINE", "Say one of these", LINE=1)
        refuses("a vendor does not pay us", "BANKLINE", "money in", LINE=1, VENDOR=3)
        refuses("more than they owe", "BANKLINE", "$1,640.00 more came", LINE=2, CUSTOMER=4)
        does("Blue River paid", "BANKLINE", "AR-260002: $786.50, paid in full", LINE=1, CUSTOMER=2)
        entry("CP-260001", 1, ("1000", 786.5), ("1100", -786.5))
        does("Alpha paid", "BANKLINE", "matched with it", LINE=2, CUSTOMER=1)
        does("our check, with the bank's number", "BANKLINE", "CHECK 10246", LINE=3, VENDOR=3)
        right, note = ask("SELECT Right_Code, Note FROM CASCADE_Step_Log WHERE Form_ID = 'BANKLINE' ORDER BY Step_Log_ID")[0][-1]
        check(right == "PAY" and note.endswith("The bank paid it already. Nobody was asked"), "the list of steps says that nobody was asked whether to pay it")
        entry("VP-260001", 1, ("1000", -912.5), ("2000", 912.5))
        refuses("money out is no interest", "BANKLINE", "Choose the charges", LINE=4, KIND="INTEREST")
        does("the bank's charge", "BANKLINE", "", LINE=4, KIND="BANK_FEE")
        entry("BK-260001", 1, ("1000", -18.0), ("5600", 18.0))
        does("interest", "BANKLINE", "", LINE=5, KIND="INTEREST")
        entry("BK-260002", 1, ("1000", 3.12), ("4200", -3.12))
        refuses("twice", "BANKLINE", "matched already", LINE=5, KIND="INTEREST")
        does("the interest", "UNMATCH", "stays there: BK-260002", LINE=5)
        refuses("the books have it", "BANKLINE", "already", LINE=5, KIND="INTEREST")
        does("it finds it again", "MATCHALL", "the same amount", ACCOUNT=1)
        look()
        does("April", "BANKDONE", "nothing is left over", STATEMENT=1)
        refuses("April is finished", "UNMATCH", "finished", LINE=5)
        check(bank()[2] == 151499.12 == bank()[6], "the bank and the books both have $151,499.12", bank())
        agrees("after April")

        # ---- sales tax: 10.55 % in Seattle, of which 6.5 % is the state's
        sold(5, 18, 1, "2026-05-01", says="Cascade does not collect it")
        check(view("v_Tax_Watch")[0][3] == 4028.25, "a sale there is counted, tax or not", view("v_Tax_Watch"))
        does("Washington", "COLLECT", "", OFFICE=1, DAY="2026-05-02", NUMBER="604-000-111")
        refuses("twice", "COLLECT", "already", OFFICE=1, DAY="2026-05-02")
        refuses("every now and then", "COLLECT", "MONTHLY or QUARTERLY", OFFICE=2, DAY="2026-05-02", OFTEN="SOMETIMES")
        alpha, bill = sold(1, 14, 1, "2026-05-04", "2026-05-06", "$989.42")
        entry("SI-260002", 1, ("1100", 989.42), ("2200", -94.42), ("4000", -895.0))
        check([r[1:] for r in flat(ask(f"SELECT Tax_Line_ID, Rate, Taxed_Amount, Tax_Amount FROM CASCADE_Tax_Lines WHERE AR_Invoice_ID = {bill} ORDER BY Tax_Line_ID")[0])] == [[6.5, 895.0, 58.18], [4.05, 895.0, 36.24]], "the state gets 58.18 and Seattle 36.24")
        sold(2, 18, 1, "2026-05-04", says="$125.00")
        entry("SI-260003", 1, ("1100", 125.0), ("4000", -125.0))
        refuses("no area", "TAXED", "no such customer", CUSTOMER=99)
        refuses("a day without a permit", "TAXED", "Say which permit", CUSTOMER=4, UNTIL="2026-05-31")
        does("a permit for May", "TAXED", "good until 2026-05-31", CUSTOMER=4, PERMIT="A12-3456-78", UNTIL="2026-05-31")
        does("no tax while the permit is good", "SELL", "$890.00", CUSTOMER=4, PART1=14, QTY1=1, DAY="2026-05-20")
        order = newest("Sales_Orders", "SO_ID")
        does("it goes", "SHIP", "", ORDER=order, DAY="2026-05-29")
        does("taxed in June, 10.4 % in Tacoma", "BILL", "$982.56", ORDER=order, DAY="2026-06-02")
        entry("SI-260004", 1, ("1100", 982.56), ("2200", -92.56), ("4000", -890.0))
        ask(change=[("UPDATE CASCADE_Customers SET Tax_Area_ID = 0 WHERE Customer_ID = 3", 1)])
        refuses("nobody said where they are", "SELL", "Nobody said where", CUSTOMER=3, PART1=18, QTY1=1, DAY="2026-05-04")
        does("they are in Oregon", "TAXED", "Oregon", CUSTOMER=3, AREA=1)
        does("an exempt one", "TAXED", "no sales tax", CUSTOMER=5, EXEMPT="Y")
        tries("an exempt one has no tax", "SELL", "$125.00", CUSTOMER=5, PART1=18, QTY1=1, DAY="2026-05-04")
        does("not any more", "TAXED", "Spokane", CUSTOMER=5)
        tries("Seattle's rate of 2026 on the year's last day, 10.55 %", "SELL", "$989.42", CUSTOMER=1, PART1=14, QTY1=1, DAY="2026-12-31")
        tries("Seattle's rate of 2027, 10.66 %", "SELL", "$990.41", CUSTOMER=1, PART1=14, QTY1=1, DAY="2027-01-05")
        refuses("nobody looked up the rates after March 2027", "SELL", "looked up until 2027-03-31", CUSTOMER=1, PART1=14, QTY1=1, DAY="2027-04-05")
        refuses("a tax that is not there", "TAXRATE", "no tax called", AREA=2, TAX="GST", RATE=5, DAY="2027-01-01")
        refuses("before the rate that is there", "TAXRATE", "later day", AREA=2, TAX="Seattle local sales tax", RATE=4.1, DAY="2026-01-01")
        does("a made-up rate for April 2027", "TAXRATE", "4.3 %", AREA=2, TAX="Seattle local sales tax", RATE=4.3, DAY="2027-04-01", UNTIL="2027-06-30")
        tries("April 2027 at 10.8 %", "SELL", "$991.66", CUSTOMER=1, PART1=14, QTY1=1, DAY="2027-04-05")

        # what comes back takes its tax back: 85 % of it, and then the rest
        does("it comes back", "AGREE", "", PART1=one(f"SELECT SOLine_ID FROM CASCADE_SO_Lines WHERE SO_ID = {alpha}"), QTY1=1, WHY=4, DAY="2026-05-10")
        does("it is here", "BACK", "", LINE=newest("Return_Lines", "Return_Line_ID"), GOOD=1, WHO=9, DAY="2026-05-12")
        does("760.75 and the tax of it", "CREDIT", "$841.00", RETURN=newest("Returns", "Return_ID"), WHO=3, DAY="2026-05-13")
        entry("SC-260001", 1, ("1100", -841.0), ("2200", 80.25), ("4100", 760.75))
        does("the rest, and the rest of the tax", "CREDIT", "$148.42", ORDER=alpha, AMOUNT=134.25, WHY="Goodwill", WHO=3, DAY="2026-06-03")
        entry("SC-260002", 1, ("1100", -148.42), ("2200", 14.17), ("4100", 134.25))
        agrees("with sales tax")

        # paid over: May is 94.42 less 80.25, and is due on Thursday June 25. June is 92.56 less 14.17, and July 25 is a Saturday
        refuses("May is not over", "TAXOVER", "not over", OFFICE=1, UNTIL="2026-05-31", DAY="2026-05-31")
        refuses("nobody is registered there", "TAXOVER", "does not collect", OFFICE=2, UNTIL="2026-05-31")
        tries("May", "TAXOVER", "due on 2026-06-25", OFFICE=1, UNTIL="2026-05-31")
        does("May", "TAXOVER", "$14.17 is paid over", OFFICE=1, UNTIL="2026-05-31")
        entry("TX-260001", 1, ("1000", -14.17), ("2200", 14.17))
        refuses("May again", "TAXOVER", "paid until 2026-05-31", OFFICE=1, UNTIL="2026-05-31")
        does("June", "TAXOVER", "due on 2026-07-27", OFFICE=1, UNTIL="2026-06-30")
        entry("TX-260002", 1, ("1000", -78.39), ("2200", 78.39))
        does("nothing in July", "TAXOVER", "nothing to pay", OFFICE=1, UNTIL="2026-07-31")
        agrees("after the tax is paid over")

        # Canada: two hours are CAD 346.02. GST 17.30 also from a reseller, PST 24.22
        does("GST", "COLLECT", "", OFFICE=2, FIRM=2, DAY="2026-05-01", OFTEN="QUARTERLY")
        does("PST", "COLLECT", "", OFFICE=3, FIRM=2, DAY="2026-05-01")
        _order, canada = sold(7, 18, 2, "2026-05-08", says="CAD 387.54", FIRM=2)
        entry("SI-260005", 2, ("1100", 387.54), ("2200", -41.52), ("4000", -346.02))
        does("they sell again", "TAXED", "GST is asked all the same", CUSTOMER=7, PERMIT="PST-1000-2000")
        tries("only GST", "SELL", "CAD 363.32", CUSTOMER=7, PART1=18, QTY1=2, DAY="2026-05-08", FIRM=2)
        agrees("in Canada too")
        look()

        # ---- one payment over several invoices. Blue River owes 125, and now 250 and 500
        _o, two = sold(2, 18, 2, "2026-05-11")
        _o, four = sold(2, 18, 4, "2026-05-12")
        refuses("nobody says how much", "PAIDMANY", "Say how much", CUSTOMER=2, DAY="2026-05-15")
        refuses("the same one twice", "PAIDMANY", "twice", CUSTOMER=2, BILL1=two, BILL2=two, DAY="2026-05-15")
        refuses("somebody else's", "PAIDMANY", "not an open one of Blue River", CUSTOMER=2, BILL1=canada, DAY="2026-05-15")
        refuses("before the invoice", "PAIDMANY", "before the invoice", CUSTOMER=2, BILL1=four, DAY="2026-05-11")
        tries("it finds the two that come to it", "PAIDMANY", "These are the only open invoices that come to $750.00", CUSTOMER=2, AMOUNT=750, DAY="2026-05-15")
        tries("else the oldest first", "PAIDMANY", "the oldest due ones come first", CUSTOMER=2, AMOUNT=300, DAY="2026-05-15")
        does("750 for two", "PAIDMANY", "paid in full", CUSTOMER=2, AMOUNT=750, NUMBER="BR-MAY", DAY="2026-05-15")
        entry("CP-260003", 1, ("1000", 750.0), ("1100", -750.0))
        check([r[5:7] for r in view("v_Payments") if r[4] == "BR-MAY"] == [["AR-260012", 250.0], ["AR-260013", 500.0]], "the list says what it was for", view("v_Payments")[:4])
        refuses("the reference is used", "PAIDMANY", "here already", CUSTOMER=2, AMOUNT=100, NUMBER="BR-MAY", DAY="2026-05-16")
        refuses("200 is too much for 125", "PAIDMANY", "$75.00 more came", CUSTOMER=2, AMOUNT=200, DAY="2026-05-18")
        does("the rest is kept", "PAIDMANY", "$75.00 is kept", CUSTOMER=2, AMOUNT=200, KEEP="Y", DAY="2026-05-18")
        entry("CP-260004", 1, ("1000", 200.0), ("1100", -200.0))
        kept = newest("Receipts", "Receipt_ID")
        look()
        agrees("while we keep money")
        order, one_more = sold(2, 18, 1, "2026-05-19")
        does("50 of it on a new invoice", "KEPT", "$25.00 is still kept", KEPT=kept, INVOICE=one_more, AMOUNT=50, DAY="2026-05-20")
        refuses("some of it back", "KEPT", "All of it", KEPT=kept, AMOUNT=5, DAY="2026-05-20")
        does("the rest back", "KEPT", "We paid $25.00", KEPT=kept, METHOD="CHECK", NUMBER="9001", DAY="2026-05-21")
        entry("CU-260001", 1, ("1000", -25.0), ("1100", 25.0))
        does("and the invoice", "PAIDMANY", "closed", CUSTOMER=2, BILL1=one_more, DAY="2026-05-22")
        agrees("when nothing is kept any more")
        # what is missing is just a credit of theirs
        order, paid = sold(3, 18, 1, "2026-05-11")
        does("paid", "PAIDMANY", "", CUSTOMER=3, BILL1=paid, DAY="2026-05-12")
        does("25 back after that", "CREDIT", "$25.00 is left", ORDER=order, AMOUNT=25, WHY="Came late", WHO=3, DAY="2026-05-13")
        _o, more = sold(3, 18, 2, "2026-05-14")
        tries("they pay 25 less", "PAIDMANY", "just their credit CN-260003", CUSTOMER=3, BILL1=more, AMOUNT=225, DAY="2026-05-15")
        # euros: 216.46 at 1.155 are 250.01 in the books, and the bank gave 255
        _o, euro = sold(8, 18, 2, "2026-05-08", says="EUR 216.46")
        refuses("the bank cannot have that", "PAIDMANY", "cannot be", CUSTOMER=8, BILL1=euro, BANKAMT=2550, DAY="2026-05-08")
        does("the bank's own amount", "PAIDMANY", "", CUSTOMER=8, BILL1=euro, BANKAMT=255, DAY="2026-05-08")
        entry(one("SELECT MAX(Source_Ref) FROM CASCADE_GL_Entries WHERE Source_Ref LIKE 'CP-%'"), 1, ("1000", 255.0), ("1100", -250.01), ("5500", -4.99))

        # vendors: one check for two invoices, and one for goods that did not come is left out
        refuses("goods that did not come", "PAYMANY", "is left out", VENDOR=4, UNTIL="2026-06-30")
        refuses("both ways at once", "PAYMANY", "not both", VENDOR=4, UNTIL="2026-06-30", BILL1=4)
        for number in ("S-1", "S-2"):
            does("ten of item 1", "REQUEST", "", WHO=16, PART1=1, QTY1=10, DAY="2026-05-01")
            does("they are ordered", "APPROVE", "", REQUEST=newest("Purchase_Requests", "Request_ID"), WHO=3)
            does("they come", "RECEIVE", "", LINE=newest("PO_Lines", "POLine_ID"), PLACE=1, DAY="2026-05-04")
            does("480 dollars", "INVOICE", "It asks for what we accepted", PO=newest("Purchase_Orders", "PO_ID"), NUMBER=number, AMOUNT=480, DAY="2026-05-05")
        vendor = one("SELECT Vendor_ID FROM CASCADE_AP_Invoices WHERE Invoice_Number = 'S-2'")
        does("both with one check", "PAYMANY", "$960.00 paid by CHECK 10247, for 2 invoices", VENDOR=vendor, UNTIL="2026-06-30", DAY="2026-05-20")
        entry("VP-260002", 1, ("1000", -960.0), ("2000", 960.0))
        agrees("after all payments")

        # ---- May at the bank. Two payments of one day are one deposit, one check is wrong, and one is matched with a charge of the bank
        _o, a = sold(2, 18, 3, "2026-05-25")
        _o, b = sold(3, 18, 3, "2026-05-25")
        for customer, paper in ((2, a), (3, b)):
            does("375 on one day", "PAIDMANY", "", CUSTOMER=customer, BILL1=paper, DAY="2026-05-26", METHOD="CHECK")
        _o, c = sold(2, 18, 8, "2026-05-25")
        does("1000, of which the bank keeps 12", "PAIDMANY", "", CUSTOMER=2, BILL1=c, DAY="2026-05-28", METHOD="WIRE")
        may = home / "may.csv"
        head, rows = "Date,Description,Check Number,Amount", ["05/08/2026,Nordwind Antriebe,,255.00", "05/12/2026,COLUMBIA,,125.00", "05/15/2026,BLUE RIVER BR-MAY,,750.00", "05/18/2026,DEPOSIT,,200.00", "05/21/2026,CHECK,9001,-25.00", "05/22/2026,DEPOSIT,,75.00",
                      "05/24/2026,CHECK,10247,-690.00", "05/27/2026,DEPOSIT,,750.00", "05/29/2026,WIRE IN,,988.00"]
        may.write_text("\n".join([head, *rows]) + "\n", encoding="utf-8")
        refuses("no balance", "STATEMENT", "Write it in the box", ACCOUNT=1, FILE=str(may))
        refuses("a line is missing", "STATEMENT", "$10.00 is missing", ACCOUNT=1, FILE=str(may), END=153937.12)
        does("nine lines, seven matched", "STATEMENT", "7 lines are matched", ACCOUNT=1, FILE=str(may), END=153927.12, DAY="2026-05-31")
        how = {r[3][5:] + " " + str(r[6]): r[8] for r in view("v_Bank_Lines") if r[3] >= "2026-05-01"}
        check(how["05-15 750.0"] == "our number" and how["05-27 750.0"] == "all that came on 2026-05-26" and how["05-18 200.0"] == "the same amount", "by our number, by the amount, and by the day", how)
        said = form("MATCHALL", 1, ACCOUNT=1)[1]
        check("10247 is -$960.00 in our books" in said, "a check that was cashed for another amount is shown", said)
        look()
        id_of = lambda amount: one(f"SELECT Bank_Txn_ID FROM CASCADE_Bank_Transactions WHERE Amount = {amount} AND Matched = 0")  # noqa: E731
        in_books = lambda amount: next(r[0] for r in ask(g.CHOICES["C_Not_At_Bank"])[0] if float(r[3]) == amount)  # noqa: E731
        refuses("12 are missing", "BYHAND", "the difference of -$12.00", LINE=id_of(988), ENTRY1=in_books(1000))
        does("they are the bank's charge", "BYHAND", "is posted", LINE=id_of(988), ENTRY1=in_books(1000), KIND="BANK_FEE")
        refuses("270 is not small", "BYHAND", "more than 5 %", LINE=id_of(-690), ENTRY1=in_books(-960), KIND="BANK_FEE")
        refuses("the wrong check is open", "BANKDONE", "1 of its lines is not matched", STATEMENT=2)
        does("the bank is asked, and it is taken as it is", "BYHAND", "is posted", LINE=id_of(-690), ENTRY1=in_books(-960), KIND="BANK_FEE", ANYWAY="Y")
        check(bank()[7] in ("0", 0.0), "the bank and the books explain each other", bank())
        does("May", "BANKDONE", "nothing is left over", STATEMENT=2)
        # June has lines of May once more, which are left out; the tax is paid in days that nobody has a statement of
        june = home / "june.csv"
        june.write_text("\n".join([head, *rows[-2:], "06/25/2026,WA DEPT REVENUE,,-14.17"]) + "\n", encoding="utf-8")
        does("June, with two lines of May", "STATEMENT", "2 lines were here already", ACCOUNT=1, FILE=str(june), END=153912.95, DAY="2026-06-30")
        late = home / "late.csv"
        late.write_text(f"{head}\n05/20/2026,LATE,,5.00\n", encoding="utf-8")
        refuses("a new line in a month that is finished", "STATEMENT", "finished until 2026-05-31", ACCOUNT=1, FILE=str(late), END=153917.95)
        does("June", "BANKDONE", "nothing is left over", STATEMENT=3)
        check(bank()[5] == -78.39 and bank()[7] in ("0", 0.0), "only the tax of June is not at the bank yet", bank())
        # Cascade Canada's own bank. 387.54 came, in its own money
        canadian = home / "canada.csv"
        canadian.write_text("Date,Description,Amount,Balance\n2026-06-05,FRASER VALLEY PUMPS,387.54,387.54\n", encoding="utf-8")
        does("its own account", "STATEMENT", "It looks like Fraser Valley Pumps", ACCOUNT=2, FILE=str(canadian))
        does("they paid", "BANKLINE", "CAD 387.54", LINE=id_of(387.54), CUSTOMER=7)
        check(bank(1)[2] == 387.54 == bank(1)[6], "its bank and its books have the same", bank(1))
        agrees("at the end")
        for name in ("v_Tax_Lines", "v_Tax_Watch", "v_Receipts", "v_Payments", "v_Bank_Lines", "v_Bank_Books", "v_Bank_Open"):
            rows = view(name)
            check(bool(rows) and not any("UNMATCHED" in str(c) for r in rows for c in r), f"the list {name} has rows, each with all its names", rows[:3])
        check(ask("SELECT COUNT(*) FROM CASCADE_AR_Invoices WHERE Status = 'DRAFT'", "SELECT COUNT(*) FROM CASCADE_Receipts WHERE Status = 'DRAFT'") == [[["0"]], [["0"]]], "no paper is left half written")

        (home / "check.dts").write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES")] + [
            f"SET PATH LMDB {(home / 'data').as_posix()}", "DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", "? GLCHECK()"]) + "\n", encoding="utf-8")
        said = subprocess.run([str(program), "--script", str(home / "check.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120).stdout
        check("OK:" in said and "REFUSED" not in said, "the ledger's own check finds nothing wrong", said[-400:])

        names = sorted({b[3] for f in FORMS for b in g.FORMS[f][5] if b[3]})
        check(offered == set(names), "every box offered something when there was something to do", set(names) - offered)

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
