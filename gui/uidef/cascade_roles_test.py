#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: the check of roles and approval limits in Cascade V2: who may do what, up to how much, who else can, and the list of who did it
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: gui/uidef/README.md test list
"""Does each step of Cascade V2 ask whether the one who presses the button may?

    python cascade_roles_test.py                     the map, and the rules that need no engine
    python cascade_roles_test.py build/src/dottalkpp every rule on an empty data folder of its own
"""
import datetime as dt
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA, ERP = ROOT / "dottalkpp/data", ROOT / "dottalkpp/data/systems/cascade_erp"
sys.path[:0] = [str(ROOT / "tools/cascade_erp"), str(ERP / "scripts")]
import generate_modules as g  # noqa: E402
from cascade_rights import APART, RIGHTS, STEPS, Keyholder  # noqa: E402
from cascade_signed_in import sign  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from work import user_here  # noqa: E402

failures = 0


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


# ---- the map
check(set(STEPS) == set(g.FORMS), "every form says which right it needs", set(STEPS) ^ set(g.FORMS))
check({r for r in STEPS.values() if r} <= set(RIGHTS) and {r for a, b, _w in APART for r in (a, b)} <= set(RIGHTS), "every right that is asked for is in the list")
asked = {r for r in STEPS.values() if r} | {"OVER"}
check(set(RIGHTS) == asked, "every right in the list is asked for somewhere", set(RIGHTS) ^ asked)
meant = {"order", "time_off", "hours", "slip_of", "dated", "note", "allowed", "two_people", "may_approve", "T"}
twice = {n for n in vars(Keyholder) if not n.startswith("__") and any(n in vars(c) for c in Keyholder.__mro__[1:])}
check(twice == meant, "no name of another module is taken by accident", twice ^ meant)
check(not [b for f, form in g.FORMS.items() for b in form[5] if "approves" in b[1].lower()], "no form asks who approves")
for a, b, _why in APART:
    both = [code for code, _name, rights, _who in g.ROLES if a in rights and b in rights and code not in ("OWNER", "BOOKS")]
    known = {("ORDER", "RECEIVE"): ["PLANT", "QUALITY", "WAREHOUSE"], ("DIFFERENCE", "SHIP"): ["PLANT", "WAREHOUSE"], ("INVOICES", "PAY"): ["PAYABLES"]}.get((a, b), [])
    check(both == known, f"the sample's roles with both {a} and {b} are the ones the README names", both)

if len(sys.argv) > 1:
    program = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        home = Path(tmp)
        dbf = home / "data/dbf"
        dbf.mkdir(parents=True)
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

        def form(name, who, only_try=0, **fields):
            known = {b[0]: "" for b in g.FORMS[name][5]}
            assert set(fields) <= set(known), (name, fields)
            if who:
                sign(home, who)
            request, answer = home / "request.txt", home / "answer.txt"
            request.write_text("".join(f"{k}={v}\n" for k, v in {"form": name, "try": only_try, "dbf": dbf.as_posix(), "lmdb": (home / "data").as_posix(), **known, **fields}.items()), encoding="utf-8")
            answer.unlink(missing_ok=True)
            subprocess.run([sys.executable, "-I", str(g.V2 / "work/work.py"), str(request), str(answer)], capture_output=True, timeout=120)
            first, _nl, rest = answer.read_text(encoding="utf-8").partition("\n") if answer.is_file() else ("no answer", "", "")
            return first, rest

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Step_Log", "Person_Roles", "Roles", "Role_Rights", "Purchase_Orders", "AP_Payments", "GL_Entries", "GL_Journal", "Leave_Requests", "Sales_Orders", "Stock_Counts", "Inventory_Movements")]

        def does(what, name, who, *says, **fields):
            first, rest = form(name, who, **fields)
            check(first == "OK" and all(s in rest for s in says), f"{g.FORMS[name][0]}: {what}", first + " " + rest)
            return rest

        def refuses(why, name, who, *says, **fields):
            before = ask(*watched)
            first, rest = form(name, who, **fields)
            check(first == "NO" and all(s in rest for s in says) and ask(*watched) == before, f"{g.FORMS[name][0]}: refused, {why}", first + " " + rest)

        newest = lambda table, key: int(ask(f"SELECT MAX({key}) FROM CASCADE_{table}")[0][0][0])  # noqa: E731
        log = lambda n=1: [[float(x) if "." in (x or "") and x.replace(".", "").isdigit() else x for x in r] for r in ask(  # noqa: E731
            "SELECT Step_Log_ID, Employee_ID, For_Employee_ID, Form_ID, Paper, Right_Code, Party, Amount, Step_Date, Note FROM CASCADE_Step_Log ORDER BY Step_Log_ID")[0][-n:]]
        N = {int(n): f"{a} {b}" for n, a, b in ask("SELECT Employee_ID, First_Name, Last_Name FROM CASCADE_Employees")[0]}
        mara, caleb, iris, grant, nina, evan, tessa, june, amina, leah, pavel, rosa = (N[n] for n in (1, 2, 3, 4, 5, 6, 7, 9, 11, 12, 14, 15))
        held = lambda who, role: int(ask(f"SELECT Person_Role_ID FROM CASCADE_Person_Roles WHERE Employee_ID = {who} AND Role_ID = {role} AND Active = 1 ORDER BY Person_Role_ID")[0][-1][0])  # noqa: E731
        role = {code: n for n, (code, *_rest) in enumerate(g.ROLES, 1)}
        right = {code: n for n, code in enumerate(RIGHTS, 1)}

        # ---- who somebody is
        shafts = dict(PART1=1, QTY1=50, DAY="2026-04-01")         # 48 dollars each, from vendor 1
        refuses("nobody said who they are", "REQUEST", None, "does not know who you are", **shafts)
        check(form("JOBS", None)[0] == "NO", "without a name nobody plans either")
        check("does not know who" not in form("PRINT", None)[1], "printing a paper asks for no name")
        refuses("nobody we know", "WHOAMI", None, "works here", WHO=99)
        first, rest = form("WHOAMI", None, 1, WHO=5)
        card = home / "data/signed_in" / f"{user_here()}.txt"
        check(first == "OK" and "Only tried" in rest and not card.exists(), "who you are can be tried, and the app does not keep it", rest)
        does("Nina", "WHOAMI", None, f"You are {nina}", "Approve and order, up to $2,500.00", "Looks after quality", WHO=5)
        check(card.read_text().strip() == "5" and ask("SELECT COUNT(*) FROM CASCADE_Step_Log")[0] == [["0"]], "the app keeps who somebody is, and that is no step")

        # ---- asking, and ordering up to a limit
        does("Evan, for himself: no box says who", "REQUEST", 6, f"Done by {evan}", **shafts)
        first_one = newest("Purchase_Requests", "Request_ID")
        check(ask("SELECT Employee_ID FROM CASCADE_Purchase_Requests")[0] == [["6"]] and log()[0][1:6] == ["6", "0", "REQUEST", "PQ-260001", None] or log()[0][1:5] == ["6", "0", "REQUEST", "PQ-260001"], "the request is Evan's, and the list says so", log())
        refuses("a fitter does not order", "APPROVE", 7, f"{tessa} may not do this", "\"Approve and order\"", f"{nina} (up to $2,500.00)", REQUEST=first_one)
        refuses("over June's limit, and who can", "APPROVE", 9, "This is $2,400.00", f"{june} may \"Approve and order\" up to $1,000.00", f"{amina} (up to $2,500.00)", REQUEST=first_one)
        before = ask(*watched)
        first, rest = form("APPROVE", 5, 1, REQUEST=first_one)
        check(first == "OK" and ask(*watched) == before, "an order can be tried, and the list does not get a row", rest)
        does("2,400 dollars, and Nina may 2,500", "APPROVE", 5, f"Done by {nina}", REQUEST=first_one)
        check(log()[0][1:] == ["5", "0", "APPROVE", "PQ-260001", "ORDER", "V1", 2400.0, "2026-04-01", log()[0][9]] and ask("SELECT Approved_By FROM CASCADE_Purchase_Orders WHERE PO_ID > 6")[0] == [["5"]], "the list has the paper, the vendor and the amount", log())

        # a large order, cut in small ones
        does("ten more two days later", "REQUEST", 6, PART1=1, QTY1=10, DAY="2026-04-03")
        second = newest("Purchase_Requests", "Request_ID")
        refuses("each is small, together they are not", "APPROVE", 5, "This is $480.00, and $2,880.00 together with PQ-260001", f"{caleb} (up to $10,000.00), {iris} (up to $20,000.00) or {mara} can", REQUEST=second)
        does("the same of another vendor is no part of it", "REQUEST", 6, PART1=17, QTY1=2, DAY="2026-04-03")
        does("so Nina may", "APPROVE", 5, REQUEST=newest("Purchase_Requests", "Request_ID"))
        does("and eight days later it counts for itself", "APPROVE", 5, REQUEST=second, DAY="2026-04-09")

        # two people
        does("June writes down what Evan asks for", "REQUEST", 9, WHO=6, PART1=17, QTY1=1, DAY="2026-04-20")
        typed = newest("Purchase_Requests", "Request_ID")
        refuses("June wrote it down", "APPROVE", 9, f"{june} wrote this request down", "somebody else", REQUEST=typed)
        refuses("Nina may not order in Evan's name when it is for her", "APPROVE", 5, "somebody else", REQUEST=(does("Nina asks", "REQUEST", 5, PART1=17, QTY1=1, DAY="2026-04-20"), newest("Purchase_Requests", "Request_ID"))[1])
        hers = newest("Purchase_Requests", "Request_ID")

        # ---- standing in
        refuses("for longer than 92 days", "STANDIN", 3, "92 days at most", OTHER=5, FROM="2026-04-20", TO="2026-07-22")
        refuses("for oneself", "STANDIN", 3, "Somebody else has to", OTHER=3, FROM="2026-04-20", TO="2026-04-24")
        refuses("for somebody else, without the right to give roles", "STANDIN", 5, "\"Give roles\"", WHO=3, OTHER=6, FROM="2026-04-20", TO="2026-04-24")
        does("Evan for June, some days", "STANDIN", 9, f"{evan} stands in for {june} from 2026-04-20 to 2026-04-24", "Runs the warehouse", "two things now", OTHER=6, FROM="2026-04-20", TO="2026-04-24")
        refuses("twice", "STANDIN", 9, "already", OTHER=6, FROM="2026-04-22", TO="2026-04-26")
        does("what June wrote down, but not what Evan asked for: this one is Nina's", "APPROVE", 6, f"Done by {evan}, for {june}", REQUEST=hers)
        check(log()[0][1:4] == ["6", "9", "APPROVE"], "the list says who, and for whom", log())
        does("another one of Nina's", "REQUEST", 5, PART1=17, QTY1=1, DAY="2026-04-27")
        refuses("after the last day it has ended by itself", "APPROVE", 6, f"{evan} may not do this", REQUEST=newest("Purchase_Requests", "Request_ID"))
        does("June asks for something", "REQUEST", 9, PART1=9, QTY1=10, DAY="2026-04-22")
        refuses("Evan stands in for June, but not for what June asks for", "APPROVE", 6, f"{evan} may not do this", REQUEST=newest("Purchase_Requests", "Request_ID"))
        does("the one who let somebody stand in can end it", "TAKEROLE", 9, f"for {june}", HELD=held(6, role["WAREHOUSE"]))

        # ---- who is off cannot be the one who can
        does("Caleb is off", "TIMEOFF", 1, WHO=2, KIND="VACATION", FROM="2026-05-04", TO="2026-05-05")
        does("the president is off, and the app says what nobody else may do then", "TIMEOFF", 2, "nobody else may do this", "  Give roles", "  Approve a payday, over $75,000.00", WHO=1, KIND="VACATION", FROM="2026-07-06", TO="2026-07-10")
        does("Iris too", "TIMEOFF", 1, WHO=3, KIND="VACATION", FROM="2026-05-04", TO="2026-05-05")
        does("Evan asks for 100 shafts", "REQUEST", 6, PART1=1, QTY1=100, DAY="2026-05-04")
        big = newest("Purchase_Requests", "Request_ID")
        first, rest = form("APPROVE", 5, REQUEST=big)
        check(first == "NO" and f"{mara} can" in rest and caleb not in rest and iris not in rest, "a refusal does not send you to somebody who is off", rest)
        first, rest = form("APPROVE", 5, REQUEST=big, DAY="2026-05-07")
        check(first == "NO" and f"{caleb} (up to" in rest, "and when they are back, it does", rest)

        # ---- invoices, and paying
        does("the shafts came", "RECEIVE", 9, LINE=newest("PO_Lines", "POLine_ID") and int(ask("SELECT POLine_ID FROM CASCADE_PO_Lines WHERE Qty_Ordered = 50")[0][0][0]), PLACE=2, DAY="2026-04-15")
        order = int(ask("SELECT PO_ID FROM CASCADE_PO_Lines WHERE Qty_Ordered = 50")[0][0][0])
        refuses("the warehouse does not enter invoices", "INVOICE", 9, "\"Enter vendors' invoices\"", PO=order, NUMBER="S-1", AMOUNT=2400, DAY="2026-04-16")
        does("Pavel enters it", "INVOICE", 14, PO=order, NUMBER="S-1", AMOUNT=2400, DAY="2026-04-16")
        bill = newest("AP_Invoices", "AP_Invoice_ID")
        refuses("Pavel entered it", "PAY", 14, f"{pavel} entered invoice S-1", INVOICE=bill, AMOUNT=10)
        refuses("over Pavel's limit", "PAY", 14, "up to $1,000.00", f"{caleb} (up to $25,000.00)", INVOICE=2, ANYWAY="Y")
        does("Caleb pays it", "PAY", 2, f"Done by {caleb}", INVOICE=bill, AMOUNT=2400)
        check(log()[0][1:8] == ["2", "0", "PAY", "S-1", "PAY", "V1", 2400.0], "the payment is in the list", log())
        does("Pavel may pay V1's seals, 912.50", "PAY", 14, INVOICE=3, AMOUNT=912.5)
        refuses("taking no right to give roles for granted", "LIMIT", 2, "\"Give roles\"", ROLE=role["BOOKS"], RIGHT=right["PAY"], AMOUNT=50000)

        # ---- stock
        does("June counts the dock", "COUNT", 9, PLACE=3, DAY="2026-05-10")
        count = newest("Stock_Counts", "Count_ID")
        lines = ask(f"SELECT Count_Line_ID, Item_ID, Qty_Expected FROM CASCADE_Count_Lines WHERE Count_ID = {count} ORDER BY Count_Line_ID")[0]
        for n, (line, _item, was) in enumerate(lines):
            form("COUNTED", 9, COUNT=count, LINE=line, QTY=float(was) - (1 if n == 0 else 0), WHO=9, **(dict(WHY=3) if n == 0 else {}))
        refuses("June counted them", "FINISH", 9, "somebody else", COUNT=count)
        refuses("Evan does not", "FINISH", 6, "\"Approve stock differences\"", COUNT=count)
        does("what waits, for Iris", "WAITS", 3, f"for {iris}", "Stock count")
        does("Iris says yes", "FINISH", 3, COUNT=count)
        refuses("more than June may", "ADJUST", 9, f"{june} may \"Approve stock differences\" up to $250.00", ITEM=14, PLACE=1, CHANGE=5, WHY=4, DAY="2026-05-11")
        does("one washer's worth", "ADJUST", 9, ITEM=9, PLACE=1, CHANGE=1, WHY=4, DAY="2026-05-11")

        # ---- selling against a warning
        big_sale = dict(CUSTOMER=2, PART1=15, QTY1=88, DAY="2026-05-12")
        refuses("the buyer does not sell", "SELL", 14, "\"Sell\"", **big_sale)
        refuses("Leah may not sell over a credit limit", "SELL", 12, "\"Sell against a warning\"", mara, ANYWAY="Y", **big_sale)
        refuses("Grant may, but not that much", "SELL", 4, f"{grant} may \"Sell against a warning\" up to $10,000.00", ANYWAY="Y", **big_sale)
        does("inside the limit Leah sells as ever", "SELL", 12, CUSTOMER=2, PART1=15, QTY1=1, DAY="2026-05-12")
        check(log()[0][5] == "SELL", "and no other right is in the list", log())
        refuses("below cost", "QUOTE", 12, "\"Sell against a warning\"", CUSTOMER=1, PART1=14, QTY1=1, PRICE1=500, ANYWAY="Y", DAY="2026-05-12")
        does("Grant may quote one below cost", "QUOTE", 4, CUSTOMER=1, PART1=14, QTY1=1, PRICE1=500, ANYWAY="Y", DAY="2026-05-12")
        check(log()[0][5:8] == ["OVER", "C1", 500.0], "and that is in the list", log())
        does("euros: Grant's limit is in dollars", "QUOTE", 4, CUSTOMER=8, PART1=14, QTY1=1, PRICE1=300, ANYWAY="Y", DAY="2026-05-12")
        check(log()[0][5:7] == ["OVER", "C8"] and log()[0][7] > 300, "the list has the amount in dollars", log())

        # ---- bosses, hours and pay
        does("Tessa writes down their own hours", "HOURS", 7, WHO=7, DAY="2026-05-12", HOURS=8)
        refuses("Pavel not Tessa's", "HOURS", 14, f"{pavel} may not write down hours of {tessa}", iris, WHO=7, DAY="2026-05-13", HOURS=8)
        refuses("Tessa does not approve them", "TIMEOK", 7, "", UNTIL="2026-05-12")
        refuses("Grant is not Tessa's boss", "TIMEOK", 4, "not the boss of anybody whose cards wait", UNTIL="2026-05-12", WHO=7)
        refuses("nor gives Tessa time off", "TIMEOFF", 4, f"Their boss, {iris}, can", WHO=7, KIND="VACATION", FROM="2026-06-01")
        does("Iris is the boss", "TIMEOK", 3, UNTIL="2026-05-12", WHO=7)
        does("and gives time off without a role for it", "TIMEOFF", 3, WHO=7, KIND="VACATION", FROM="2026-06-01")
        refuses("but does not hire", "HIRE", 3, "\"Look after people\"", FIRST="A", LAST="B", DEPT=3, JOB="X", KIND="HOURLY", RATE=20, FILING="SINGLE", DAY="2026-06-01")
        slip = int(ask("SELECT Payroll_ID FROM CASCADE_Payroll_Runs WHERE Employee_ID = 1 ORDER BY Payroll_ID")[0][0][0])
        refuses("a slip of the president", "SLIP", 7, "somebody else's pay", **{g.FORMS["SLIP"][5][0][0]: slip})
        does("who works out the pay may read it", "SLIP", 14, **{g.FORMS["SLIP"][5][0][0]: slip})

        # ---- what waits
        rest = does("what waits for Mara", "WAITS", 1, "On ", "Purchase request", DAY="2026-05-12")
        check("LATE, it was due" in rest or "due 2026" in rest, "and invoices that are due", rest)
        before = ask(*watched)
        rest = does("what waits for Nina", "WAITS", 5, "For others:", "can", DAY="2026-05-12")
        check(f"Purchase request PQ-260008 of {evan}: $4,800.00. {caleb} (up to $10,000.00)" in rest and ask(*watched) == before, "what is over Nina's limit is for others, and it says who. Nothing is written", rest)

        # ---- roles
        refuses("to oneself", "GIVEROLE", 1, "Nobody gives a role to themselves", WHO=1, ROLE=role["SHOP"], DAY="2026-05-12")
        refuses("twice", "GIVEROLE", 1, "has that role already", WHO=6, ROLE=role["SHOP"], DAY="2026-05-12")
        refuses("it ends before it starts", "GIVEROLE", 1, "before it starts", WHO=6, ROLE=role["SALES"], DAY="2026-05-12", UNTIL="2026-05-01")
        does("Rosa may pay too: the app warns", "GIVEROLE", 1, "two things now that two people should do", "only one who looks at the bank", WHO=15, ROLE=role["PAYABLES"], DAY="2026-05-12", UNTIL="2026-05-20")
        check([rosa] == [r[0] for r in ask(g.VIEWS["v_Two_Jobs"][2])[0] if r[0] == rosa and r[1:3] in (["Pay", "Match the bank"], ["Match the bank", "Pay"])], "and the list of two jobs has Rosa")
        refuses("the last one who may give roles", "TAKEROLE", 1, "nobody could give roles any more", HELD=held(1, role["OWNER"]))
        refuses("the same, by way of the role", "LIMIT", 1, "nobody could give roles any more", ROLE=role["OWNER"], RIGHT=right["ROLES"], AWAY="Y")
        refuses("and the last one cannot leave", "LEFT", 1, "", WHO=1, DAY="2026-06-30", BOSS=2)
        refuses("a short name that is there", "ROLE", 1, "already", CODE="shop", NAME="Another")
        does("a new one", "ROLE", 1, "may do nothing yet", CODE="SUPPLIES", NAME="Buys office supplies")
        new = newest("Roles", "Role_ID")
        refuses("without a limit said", "LIMIT", 1, "Say one of these", ROLE=new, RIGHT=right["ORDER"])
        refuses("a limit where there is none", "LIMIT", 1, "has no limit", ROLE=new, RIGHT=right["SELL"], AMOUNT=5)
        refuses("half a cent", "LIMIT", 1, "more than 0", ROLE=new, RIGHT=right["ORDER"], AMOUNT=0.005)
        does("it may order up to 300 dollars", "LIMIT", 1, "up to $300.00, was: no", ROLE=new, RIGHT=right["ORDER"], AMOUNT=300)
        does("Rosa gets it", "GIVEROLE", 1, WHO=15, ROLE=new, DAY="2026-05-12")
        does("and then it may 400", "LIMIT", 1, f"That is for {rosa}", "was: up to $300.00", ROLE=new, RIGHT=right["ORDER"], AMOUNT=400)
        refuses("it has that already", "LIMIT", 1, "has already", ROLE=new, RIGHT=right["ORDER"], AMOUNT=400)
        check(log()[0][9] == "Buys office supplies, ORDER: up to $400.00, was up to $300.00", "the list says what a limit was", log())
        refuses("more for a role one has", "LIMIT", 1, "nobody gives more to themselves", ROLE=(does("Mara's own, smaller", "LIMIT", 1, ROLE=role["OWNER"], RIGHT=right["CREDIT"], AMOUNT=5000), role["OWNER"])[1], RIGHT=right["CREDIT"], FREE="Y")
        does("not any more", "LIMIT", 1, "no, was: up to $400.00", ROLE=new, RIGHT=right["ORDER"], AWAY="Y")
        does("a role is taken away", "TAKEROLE", 1, f"{rosa} does not have the role", HELD=held(15, new))
        refuses("and only once", "TAKEROLE", 1, "Nobody has that role", HELD=newest("Person_Roles", "Person_Role_ID"))
        does("a second who gives roles", "GIVEROLE", 1, WHO=2, ROLE=role["OWNER"], DAY="2026-05-12")
        does("then the first can lose it, by the second", "TAKEROLE", 2, HELD=held(1, role["OWNER"]))
        refuses("and may nothing any more", "ROLE", 1, f"{mara} may not do this", f"{caleb} can", CODE="X", NAME="X")

        # ---- who left
        ask(change=[("UPDATE CASCADE_Employees SET Status = 'LEFT' WHERE Employee_ID = 12", 1)])
        refuses("who left", "SELL", 12, "does not know who you are", CUSTOMER=2, PART1=15, QTY1=1, DAY="2026-05-12")

        # ---- lists
        names = [n for n in g.VIEWS if n in ("v_Role_Rights", "v_Person_Roles", "v_Step_Log", "v_Kept_Apart", "v_Who_May", "v_Two_Jobs")]
        shown = dict(zip(names, ask(*(g.VIEWS[n][2] for n in names))))
        for n in names:
            check(shown[n] and all(len(r) == len(g.VIEWS[n][1]) for r in shown[n]) and "<UNMATCHED>" not in str(shown[n]), f"the list \"{g.VIEWS[n][0]}\" has its columns", shown[n][:3])
        check(not [r for r in shown["v_Who_May"] if leah in r], "who left is not in the list of who may do what")
        for n in ("C_Roles", "C_Rights", "C_Held"):
            check(len(ask(g.CHOICES[n])[0]) > 3, f"the choice {n} has its rows")
        [[steps, signed]] = ask("SELECT COUNT(*), COUNT(Employee_ID) FROM CASCADE_Step_Log WHERE Written_At > ''")[0]
        check(steps == signed == ask("SELECT COUNT(*) FROM CASCADE_Step_Log")[0][0][0], "every step has a name and a time", (steps, signed))

print("FAILED" if failures else "ALL PASS")
raise SystemExit(1 if failures else 0)
