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
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace as Some
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA, ERP = ROOT / "dottalkpp/data", ROOT / "dottalkpp/data/systems/cascade_erp"
sys.path[:0] = [str(ROOT / "tools/cascade_erp"), str(ERP / "scripts")]
import cascade_books  # noqa: E402
import generate_modules as g  # noqa: E402
from company_kit.members import slug  # noqa: E402
from cascade_rights import ALL_KEPT, APART, KEEPS, LIMITS, OPEN, PROTECTED, RIGHTS, SIGNED_IN, STEPS, Keyholder, keeps  # noqa: E402
from cascade_signed_in import MINE, OWNERS, press, set_up, sign  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from company_kit.steps import Refused  # noqa: E402

failures = 0


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


# ---- the map
check(set(STEPS) == set(g.FORMS), "every form says which right it needs", set(STEPS) ^ set(g.FORMS))
check(set(PROTECTED.values()) <= {*RIGHTS, *KEEPS, SIGNED_IN} and {r for w in KEEPS.values() for r in w} <= set(RIGHTS) and set(KEEPS) <= set(PROTECTED.values()), "every right that a table asks for is there")

# What the steps write, read from the scripts and not from the lists. The two left out are V1's, and no step runs them
written = set()
for script in {*(ERP / "scripts").glob("cascade_*.py"), *(ERP / "v2/work").glob("*.py")} - {ERP / "scripts/cascade_screens.py", ERP / "scripts/cascade_year_rules.py"}:
    written |= set(re.findall(r'(?:\b(?:rows|add|change)\("|(?:UPDATE|INSERT INTO|DELETE FROM) CASCADE_)([A-Z]\w+)', script.read_text(encoding="utf-8")))
made = {p.name.removeprefix("CASCADE_").removesuffix(".schema.json") for p in (ERP / "v2/tables").glob("CASCADE_*.schema.json")}
check(len(written) > 50 and written <= OPEN | set(PROTECTED), "every table that a step writes is in one of the lists", sorted(written - OPEN - set(PROTECTED)))
check(not OPEN & set(PROTECTED) and OPEN | set(PROTECTED) <= made, "and in one only, and it is a table of the app", sorted((OPEN & set(PROTECTED)) | (OPEN | set(PROTECTED)) - made))
shipping = Some(form="SHIP", me=1)
shipping.writes = lambda tables: Keyholder.writes(shipping, tables)
for table, words in (("Shipments", ""), ("Returns", ""), ("Nowhere", "who may change the table Nowhere"), ("Pay_Lines", "writes the table Pay_Lines")):
    for way in ("data.write", "write_step"):
        reached = []
        try:
            if way == "data.write":
                reached = Keyholder.only_its_own(shipping, [(f"UPDATE CASCADE_{table} SET Note = '' WHERE Row_ID = 1", 1)])
            else:
                step = cascade_books.Step()
                step.add(table, Note="")
                cascade_books.write_step(Some(writes=lambda t: (shipping.writes(t), reached.append(t), 1 / 0)), step, dt.date(2026, 5, 12))
        except (RuntimeError, ZeroDivisionError) as no:
            said = str(no) if isinstance(no, RuntimeError) else ""
        else:
            said = ""
        check(words in said if words else bool(reached) and not said, f"shipping writes {table} by way of {way}: " + ("stopped" if words else "goes on"), said)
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

        def ask(*questions, change=(), by=None):
            """by: who is signed in to x64base beside the app, and their password."""
            data = AppEngine(Keyholder.T, DATA, program, dbf.as_posix(), (home / "data").as_posix(), False, by and (home / "data/members", *by))
            try:
                if change:
                    data.write(list(change))
                return [data.ask(q) for q in questions]
            finally:
                data.close()

        def run_lines(*lines):
            paths = [f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES", "TMP")] + [f"SET PATH LMDB {(home / 'data').as_posix()}"]
            return subprocess.run([str(program)], input="\n".join([*paths, *lines, "QUIT"]) + "\n", cwd=DATA, capture_output=True, text=True, timeout=120).stdout

        def form(name, who, only_try=0, **fields):
            known = {b[0]: "" for b in g.FORMS[name][5]}
            assert set(fields) <= set(known), (name, fields)
            if who:
                sign(home, who)
            return press(home, name, only_try, {**known, **fields})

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
        house = lambda: sorted((p.name, p.stat().st_mtime_ns) for p in (DATA / "metadata/identity").glob("*")) if (DATA / "metadata/identity").is_dir() else None  # noqa: E731
        was, room = house(), home / "data/members"
        os.environ.pop("UIDEF_WHO", None)
        refuses("before sign-in is set up", "REQUEST", None, "Nobody can sign in yet", **shafts)
        refuses("nor can anybody sign in", "WHOAMI", None, "Nobody can sign in yet", WHO=1)
        check(set_up(home, 7)[0] == "NO" and not room.exists(), "whoever gives no roles cannot set it up")
        check(press(home, "MEMBERS", fields=dict(WHO=1), PASSWORD=MINE, PASSWORD2=MINE, OWNERS=MINE, OWNERS2=MINE)[0] == "NO", "the owner's password has to be another one")
        check(press(home, "MEMBERS", fields=dict(WHO=1), PASSWORD="short", PASSWORD2="short", OWNERS=OWNERS, OWNERS2=OWNERS)[0] == "NO" and not room.exists(), "a short password is refused")
        first, rest = press(home, "MEMBERS", 1, dict(WHO=1), PASSWORD=MINE, PASSWORD2=MINE, OWNERS=OWNERS, OWNERS2=OWNERS)
        check(first == "OK" and not room.exists(), "it can be tried, and nothing is made", rest)
        first, rest = set_up(home)
        check(first == "OK" and rest.rstrip().endswith("SIGNEDIN PASSWORD member.cascade.e1") and room.is_dir() and not room.with_name("members.new").exists(), "sign-in is set up", rest)
        check(log()[0][1:5] == ["1", "0", "MEMBERS", None] or log()[0][1:5] == ["1", "0", "MEMBERS", ""], "and the list says who did it", log())
        check("set up already" in set_up(home)[1], "only once")
        shutil.move(room, home / "aside")
        check("it is gone" in set_up(home)[1] and not room.exists(), "when the member list is gone, nobody starts a new one over it")
        shutil.move(home / "aside", room)

        def signs(who, password, try_it=0, new="", owner=""):
            return press(home, "WHOAMI", try_it, dict(WHO=who, OWNER=owner, DAY=""), PASSWORD=password, NEW=new, NEW2=new)

        def as_(who, secret):
            os.environ.update(UIDEF_WHO=who, UIDEF_SECRET=secret)

        refuses("nobody signed in", "REQUEST", None, "does not know who you are", **shafts)
        check(form("JOBS", None)[0] == "NO", "without signing in nobody plans either")
        check("does not know who" not in form("PRINT", None)[1], "printing a paper asks for no sign-in")
        check(signs(1, "wrong-one")[0] == "NO" and signs(5, MINE)[0] == "NO" and signs(5, "")[0] == "NO" and signs(1, OWNERS)[0] == "NO", "a wrong password, somebody else's, none, and the owner's without saying so")
        check("works here" in signs(99, OWNERS, owner="Y")[1] or signs(99, OWNERS, owner="Y")[0] == "NO", "nobody we know")
        first, rest = signs(1, MINE, 1)
        check(first == "OK" and "Only tried" in rest and "SIGNEDIN" not in rest, "signing in can be tried, and the app does not keep it", rest)
        first, rest = signs(1, MINE)
        check(first == "OK" and f"You are {mara}" in rest and "SIGNEDIN PASSWORD member.cascade.e1" in rest, "Mara signs in", rest)
        check(form("SIGNOUT", None)[1].split("\n")[1] == "SIGNEDIN", "and out")

        # a first password, by a setup code. Mara gives it, with their own password and not the owner's
        as_("member.cascade.e1", MINE)
        first, rest = form("SIGNIN", None, WHO=5)
        code = next((w for w in rest.split() if len(w) == 11 and w[5] == "-"), "")
        check(first == "OK" and code and log()[0][1:4] == ["1", "0", "SIGNIN"] and code not in str(log()), "Nina gets a setup code, and the list says so without it", rest)
        check("setup code" in signs(5, code)[1] and signs(5, code)[0] == "NO", "the code alone is no password")
        check(signs(5, code, new="short")[0] == "NO" and signs(5, "AAAAA-AAAAA", new="nina-pw-123")[0] == "NO", "nor is a short password taken, or another code")
        check(signs(5, code, 1, new="nina-pw-123")[0] == "OK" and signs(5, code, new="nina && \"pw\"1")[0] == "NO", "trying it does not use the code")
        nina_pw = "a&&b\"$;'x1"
        first, rest = signs(5, code, new=nina_pw)
        check(first == "OK" and f"You are {nina}" in rest and "Approve and order, up to $2,500.00" in rest and "Looks after quality" in rest and "SIGNEDIN NEW member.cascade.e5" in rest, "with it Nina chooses a password", rest)
        check(signs(5, code, new="again-pw-123")[0] == "NO" and signs(5, nina_pw)[0] == "OK", "the code is good once, and the password from now on")
        first, rest = signs(5, nina_pw, new="nina-pw-456")
        check(first == "OK" and signs(5, nina_pw)[0] == "NO" and signs(5, "nina-pw-456")[0] == "OK", "a password can be changed", rest)
        refuses("to oneself", "SIGNIN", None, "You have one", WHO=1)

        # trying to get around it
        as_("member.cascade.e5", "nina-pw-456")
        refuses("Nina gives nobody a sign-in", "SIGNIN", None, "\"Give roles\"", WHO=7)
        for what, who, secret in (("Mara's name with Nina's password", "member.cascade.e1", "nina-pw-456"), ("the owner's name with Nina's password", "member.derald/member.cascade.e1", "nina-pw-456"), ("Nina as Mara", "member.cascade.e5/member.cascade.e1", "nina-pw-456"),
                                  ("a member of x64base without a password", "member.ai.regression/member.cascade.e1", ""), ("a name with a second command in it", "member.cascade.e5\nUSER AS member.cascade.e1", "nina-pw-456"), ("no password", "member.cascade.e1", "")):
            as_(who, secret)
            refuses(what, "ROLE", None, CODE="X", NAME="X")
        # with x64base's table commands, beside the app
        by_nina, by_mara = ("member.cascade.e5", "nina-pw-456"), ("member.cascade.e1", MINE)
        sums = lambda: {t: hashlib.sha256((dbf / f"CASCADE_{t}.dbf").read_bytes()).hexdigest() for t in PROTECTED}  # noqa: E731

        def kept(what, by, *change):
            before = sums()
            try:
                ask(change=change, by=by)
                said = "it was written"
            except (RuntimeError, Refused) as no:
                said = str(no)
            check("protected" in said and sums() == before, f"x64base's tables: {what}", said)

        raised = f"UPDATE CASCADE_Role_Rights SET Limit_Amount = 999999.0 WHERE Role_ID = {role['QUALITY']}"
        many = len(ask(f"SELECT Role_Right_ID FROM CASCADE_Role_Rights WHERE Role_ID = {role['QUALITY']}")[0])
        kept("nobody signed in, and a limit", None, (raised, many))
        kept("Nina, and a limit", by_nina, (raised, many))
        kept("the right name with a wrong password", ("member.cascade.e1", "nina-pw-456"), (raised, many))
        kept("nobody signed in, and a role", None, ("UPDATE CASCADE_Person_Roles SET Active = 0 WHERE Employee_ID = 1", 1))
        kept("nobody signed in, and the list of who did what", None, ("DELETE FROM CASCADE_Step_Log WHERE Step_Log_ID = 1", 1))
        # the orders, the ledger, the stock and the pay, each for the roles whose steps write it
        mine = keeps(g.ROLES[role["QUALITY"] - 1][2]) | set(g.ROLES[role["QUALITY"] - 1][2]) | {SIGNED_IN}
        before, wrote, kept_out = sums(), {None: [], by_nina: []}, [t for t, r in PROTECTED.items() if r not in mine]
        for table in PROTECTED:
            key = json.loads((ERP / f"v2/tables/CASCADE_{table}.schema.json").read_text(encoding="utf-8"))["fields"][0]["name"]
            first = ask(f"SELECT MIN({key}) FROM CASCADE_{table}")[0][0][0]
            for by in (None, by_nina) if table in kept_out else (None,):
                try:
                    ask(by=by, change=[(f"DELETE FROM CASCADE_{table} WHERE {key} = {first or 0}", 1 if first else 0)])
                    wrote[by].append(table) if first else None
                except RuntimeError as no:
                    wrote[by].append(f"{table}: {no}") if "protected" not in str(no) else None
        check(not wrote[None] and sums() == before, f"x64base's tables: nobody signed in changes one of the {len(PROTECTED)}", wrote[None])
        check({"AP_Payments", "AR_Invoices", "Pay_Lines", "Pay_Rates", "Employees", "Work_Orders"} <= set(kept_out) and not wrote[by_nina], f"x64base's tables: Nina, and the {len(kept_out)} that her steps do not write", wrote[by_nina])
        before = sums()
        said = run_lines("USE CASCADE_Role_Rights", "GOTO 1", "REPLACE Limit_Amount WITH 999999", "DELETE", "APPEND BLANK", "PACK", "ZAP", "FLOCK", "CLOSE ALL", "ERASE CASCADE_Role_Rights CONFIRM", f"ERASE DIR {dbf.as_posix()} CONFIRM",
                         "USE CASCADE_Roles", "COPY TO CASCADE_Role_Rights AS X64 OVERWRITE", f"COPY FILE {(dbf / 'CASCADE_Roles.dbf').as_posix()} TO {(dbf / 'CASCADE_Role_Rights.dbf').as_posix()} OVERWRITE", "SORT OVERWRITE TO CASCADE_Role_Rights ON Role_Code",
                         f"SET ALTERNATE TO {(dbf / 'CASCADE_Role_Rights.dbf').as_posix()}", f"EXPORT TO {(dbf / 'CASCADE_Role_Rights.dbf').as_posix()}", "CLOSE ALL")
        check(sums() == before, "x64base's tables: every other command that changes or replaces one", said)
        # DATA first: no USER command of a test may reach the house's own member list
        said = run_lines("SET PATH DATA " + (home / "mine").as_posix(), "USER STORE INIT", "USER LOGIN member.derald", "USER PASSWD member.derald owner-pw-9", "USER PERM ADD cascade.roles",
                         f"SET PATH DBF {dbf.as_posix()}", "USER TABLE OPEN CASCADE_Role_Rights", "USER TABLE PROTECT CASCADE_Role_Rights CHANGE cascade.roles", "USE CASCADE_Role_Rights", "REPLACE Limit_Amount WITH 999999")
        check(sums() == before and "new member list" in said and "another member list" in said, "x64base's tables: the owner of a member list of one's own", said)
        check(run_lines("USE CASCADE_Rights", "APPEND BLANK", "COUNT").count("protected") and ask("SELECT COUNT(*) FROM CASCADE_Rights")[0][0][0], "reading them goes on")
        aside = home / "aside.dbf"
        shutil.copy2(dbf / "CASCADE_Role_Rights.dbf", aside)
        run_lines("USE CASCADE_Role_Rights", "COPY TO CASCADE_Mine AS X64")
        os.replace(dbf / "CASCADE_Mine.dbf", dbf / "CASCADE_Role_Rights.dbf")
        refuses("another table in the place of the limits", "REQUEST", 1, "not the one that x64base protects", **shafts)
        os.replace(aside, dbf / "CASCADE_Role_Rights.dbf")

        # who may change them still gives nobody a right by hand
        as_("member.cascade.e5", "nina-pw-456")
        ask(by=by_nina, change=[("INSERT INTO CASCADE_Person_Roles (Employee_ID, Role_ID, From_Date, For_Employee_ID, By_Employee_ID, Active) VALUES (5, 1, '2026-01-01', 0, 1, 1)", 1)])
        refuses("a role that somebody wrote into the table by hand", "ROLE", None, f"{nina} may not do this", CODE="X", NAME="X")
        check("x64base does not have that, so it does not count" in signs(5, "nina-pw-456")[1], "and Nina can read that it does not count")
        ask(by=by_mara, change=[("UPDATE CASCADE_Person_Roles SET Active = 0 WHERE Employee_ID = 5 AND Role_ID = 1", 1), (f"INSERT INTO CASCADE_Role_Rights (Role_ID, Right_ID, No_Limit, Limit_Amount) VALUES ({role['QUALITY']}, {right['ROLES']}, 1, 0.0)", 1)])
        refuses("a right that somebody wrote into the table by hand", "ROLE", None, f"{nina} may not do this", CODE="X", NAME="X")
        ask(by=by_mara, change=[(f"DELETE FROM CASCADE_Role_Rights WHERE Role_ID = {role['QUALITY']} AND Right_ID = {right['ROLES']}", 1)])
        as_("member.cascade.e1", MINE)
        refuses("a name with a second command in it", "ROLE", None, "A name can have", CODE="HELPER", NAME="Helps; USER LOGOUT")
        does("Mara, with their own password, adds one", "ROLE", None, CODE="HELPER", NAME="Helps (plans), a' little")
        does("gives it a right", "LIMIT", None, ROLE=newest("Roles", "Role_ID"), RIGHT=right["PLAN"])
        does("and gives it to Nina", "GIVEROLE", None, WHO=5, ROLE=newest("Roles", "Role_ID"), DAY="2026-03-31")
        check("  Plan:" in signs(5, "nina-pw-456")[1], "and Nina may plan")
        does("and takes it away", "TAKEROLE", None, HELD=held(5, newest("Roles", "Role_ID")))
        check("  Plan:" not in signs(5, "nina-pw-456")[1], "and Nina may not any more")
        as_("member.cascade.e5", "nina-pw-456")
        does("Nina lets Evan stand in, without the right to give roles", "STANDIN", None, OTHER=6, FROM="2026-03-30", TO="2026-03-31")
        does("and ends it", "TAKEROLE", None, HELD=held(6, role["QUALITY"]))
        first, rest = signs(3, OWNERS, owner="Y")
        check(first == "OK" and "You are x64base's owner" in rest and "SIGNEDIN PASSWORD member.derald/member.cascade.e3" in rest, "the owner can act as Iris", rest)
        words = [w.encode() for w in (MINE, OWNERS, nina_pw, "nina-pw-456")]
        check(not [p for p in home.rglob("*") if p.is_file() and p.name not in ("request.txt", "answer.txt") and any(w in p.read_bytes() for w in words)], "no password is in any file")
        check(house() == was, "the house's own member list was not touched")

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
        check(log()[0][1:4] == ["6", "9", "APPROVE"] and "x64base's owner did this" in log()[0][9], "the list says who, for whom, and that the owner acted as them", log())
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
        owner = ("SET PATH DATA " + room.as_posix(), "USER LOGIN member.derald FROM ENV UIDEF_SECRET", "SET PATH DBF " + dbf.as_posix())
        may = lambda: {x.split()[-1] for x in run_lines(*owner, "USER ROLE SHOW cascade").splitlines() if " may role.cascade.supplies " in x}  # noqa: E731
        check(not may(), "x64base lets a new role do nothing", may())
        does("it may order up to 300 dollars", "LIMIT", 1, "up to $300.00, was: no", ROLE=new, RIGHT=right["ORDER"], AMOUNT=300)
        check(may() == {"cascade.order", "cascade.keeps_buying"}, "and change the tables of orders with it, and no other", may())
        does("and look after stock", "LIMIT", 1, ROLE=new, RIGHT=right["STOCK"])
        check(may() == {"cascade.order", "cascade.keeps_buying", "cascade.stock", "cascade.keeps_stock", "cascade.keeps_ledger"}, "then the stock and the ledger too", may())
        does("not the stock any more", "LIMIT", 1, ROLE=new, RIGHT=right["STOCK"], AWAY="Y")
        check(may() == {"cascade.order", "cascade.keeps_buying"}, "and their tables go with it", may())
        # taking a right away, cut off at each place, and then done again
        for stop in range(1, 5):
            have = {("r", slug(x)) for x in ("STOCK", "PAY", "KEEPS_STOCK", "KEEPS_LEDGER", "KEEPS_DEBTS", "KEEPS_PAY")}
            calls = []

            def tell(_what, _role, name, on=True):
                calls.append(name)
                if len(calls) == stop:
                    raise RuntimeError("cut off")
                (have.add if on else have.discard)(("r", slug(name)))
            half = Some(house=Some(role=lambda _r: "r", right=slug, show=lambda: (set(have), set(), set())), tell=tell)
            left = {("r", slug(x)) for x in ("PAY", "KEEPS_LEDGER", "KEEPS_DEBTS", "KEEPS_PAY")}        # paying writes the ledger too, so that stays
            try:
                Keyholder.allow(half, "r", "STOCK", False)
                check(len(calls) < stop and have == left, "taking a right away takes its tables, but not those of another right", have ^ left)
            except RuntimeError:
                Keyholder.allow(half, "r", "STOCK", False)
                check(have == left, f"cut off at change {stop}, it is finished the next time", have ^ left)
        # the same in x64base: the right is gone already, its tables are not
        does("with the stock again", "LIMIT", 1, ROLE=new, RIGHT=right["STOCK"])
        said = run_lines(*owner, "USER ROLE DISALLOW role.cascade.supplies cascade.stock")
        check({"cascade.keeps_stock", "cascade.keeps_ledger"} <= may() and "cascade.stock" not in may(), "x64base has the tables and not the right", said[-300:])
        does("and taking it away finishes that", "LIMIT", 1, ROLE=new, RIGHT=right["STOCK"], AWAY="Y")
        check(may() == {"cascade.order", "cascade.keeps_buying"}, "only the orders are left", may())
        does("Rosa gets it", "GIVEROLE", 1, WHO=15, ROLE=new, DAY="2026-05-12")
        does("and then it may 400", "LIMIT", 1, f"That is for {rosa}", "was: up to $300.00", ROLE=new, RIGHT=right["ORDER"], AMOUNT=400)
        refuses("it has that already", "LIMIT", 1, "has already", ROLE=new, RIGHT=right["ORDER"], AMOUNT=400)
        check(log()[0][9].endswith("Buys office supplies, ORDER: up to $400.00, was up to $300.00"), "the list says what a limit was", log())
        refuses("more for a role one has", "LIMIT", 1, "nobody gives more to themselves", ROLE=(does("Mara's own, smaller", "LIMIT", 1, ROLE=role["OWNER"], RIGHT=right["CREDIT"], AMOUNT=5000), role["OWNER"])[1], RIGHT=right["CREDIT"], FREE="Y")
        does("not any more", "LIMIT", 1, "no, was: up to $400.00", ROLE=new, RIGHT=right["ORDER"], AWAY="Y")
        does("a role is taken away", "TAKEROLE", 1, f"{rosa} does not have the role", HELD=held(15, new))
        refuses("and only once", "TAKEROLE", 1, "Nobody has that role", HELD=newest("Person_Roles", "Person_Role_ID"))
        does("a second who gives roles", "GIVEROLE", 1, WHO=2, ROLE=role["OWNER"], DAY="2026-05-12")
        does("then the first can lose it, by the second", "TAKEROLE", 2, HELD=held(1, role["OWNER"]))
        refuses("and may nothing any more", "ROLE", 1, f"{mara} may not do this", f"{caleb} can", CODE="X", NAME="X")

        # ---- who left
        ask(by=("member.derald/member.cascade.e2", OWNERS), change=[("UPDATE CASCADE_Employees SET Status = 'LEFT' WHERE Employee_ID = 12", 1)])
        refuses("who left", "SELL", 12, "does not know who you are", CUSTOMER=2, PART1=15, QTY1=1, DAY="2026-05-12")

        # ---- a copy from the version that protected six tables only
        sign(home, 2)
        said = run_lines(*owner, *(f"USER TABLE OPEN CASCADE_{t}" for t in PROTECTED if t not in LIMITS), f"USER ROLE DISALLOW role.cascade.person cascade.{ALL_KEPT.lower()}", "USER ROLE DISALLOW role.cascade.sales cascade.keeps_sales")
        open_now = lambda: [t for t, x in zip(PROTECTED, (x for x in run_lines(*owner, *(f"USER TABLE SHOW CASCADE_{t}" for t in PROTECTED)).splitlines() if "USER TABLE: " in x)) if x.endswith(": open")]  # noqa: E731
        check(len(open_now()) == len(PROTECTED) - len(LIMITS), "the other tables are open, as they were then", said[-500:])
        refuses("until the owner signs in", "REQUEST", None, "Its owner has to sign in to this app once", **shafts)
        opened = dbf / "CASCADE_Role_Rights.dbf"
        shutil.copy2(opened, aside)
        run_lines("USE CASCADE_Role_Rights", "COPY TO CASCADE_Mine AS X64")
        os.replace(dbf / "CASCADE_Mine.dbf", opened)
        first, rest = press(home, "WHOAMI", fields=dict(WHO=2, OWNER="Y"), PASSWORD=OWNERS)
        check(first == "NO" and "not the one that x64base protects" in rest and "Role_Rights" in open_now(), "the owner does not take over limits that somebody put there", rest)
        os.replace(aside, opened)
        first, rest = press(home, "WHOAMI", fields=dict(WHO=2, OWNER="Y"), PASSWORD=OWNERS)
        check(first == "OK" and not open_now(), "the owner signs in, and all are protected", rest)
        check("may role.cascade.sales cascade.keeps_sales" in run_lines(*owner, "USER ROLE SHOW cascade"), "and every role has the tables of its steps")
        does("and steps work again", "SELL", 13, CUSTOMER=2, PART1=15, QTY1=1, DAY="2026-05-12")

        # ---- lists
        names = [n for n in g.VIEWS if n in ("v_Role_Rights", "v_Person_Roles", "v_Step_Log", "v_Kept_Apart", "v_Who_May", "v_Two_Jobs")]
        shown = dict(zip(names, ask(*(g.VIEWS[n][2] for n in names))))
        for n in names:
            check(shown[n] and all(len(r) == len(g.VIEWS[n][1]) for r in shown[n]) and "<UNMATCHED>" not in str(shown[n]), f"the list \"{g.VIEWS[n][0]}\" has its columns", shown[n][:3])
        check(not [r for r in shown["v_Who_May"] if leah in r], "who left is not in the list of who may do what")
        for n in ("C_Roles", "C_Rights", "C_Held"):
            check(len(ask(g.CHOICES[n])[0]) > 3, f"the choice {n} has its rows")
        [[steps, signed]] = ask("SELECT COUNT(*), COUNT(Employee_ID) FROM CASCADE_Step_Log WHERE Written_At IS NOT NULL")[0]
        check(steps == signed == ask("SELECT COUNT(*) FROM CASCADE_Step_Log")[0][0][0], "every step has a name and a time", (steps, signed))
        [[first, last]], utc = ask("SELECT MIN(Written_At), MAX(Written_At) FROM CASCADE_Step_Log")[0], dt.datetime.now(dt.timezone.utc)
        check(f"{utc - dt.timedelta(hours=1):%Y%m%d%H%M%S}" < first <= last <= f"{utc + dt.timedelta(seconds=5):%Y%m%d%H%M%S}", "and the time is x64base's own UTC", (first, last))

print("FAILED" if failures else "ALL PASS")
raise SystemExit(1 if failures else 0)
