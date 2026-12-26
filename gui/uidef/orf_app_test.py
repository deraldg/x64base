# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that the boat company's app shows what its tables say, and that its input forms do the company's steps
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""The boat company's app (systems/oregon_rain_forest/app), without a window.

    python orf_app_test.py                 the files, and every list and report in SQLite (about 5 seconds)
    python orf_app_test.py <dottalkpp>     also builds the app's tables in a temporary folder, compares every list
                                           with SQLite there, and does a boat from order to payment, and every other
                                           input form, through the app's own work.py (about 40 seconds)

Nothing is written in the app's folder but feed/, which git ignores.
"""
import csv
import os
import re
import sqlite3
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "dottalkpp/data"
ORF = DATA / "systems/oregon_rain_forest"
APP = ORF / "app"
sys.path[:0] = [str(Path(__file__).resolve().parent), str(ORF / "scripts"), str(APP / "work")]
import uidef  # noqa: E402
import orf_app_design as design  # noqa: E402
import work  # noqa: E402
from orf_app_reports import CHOICES, LISTS, PARTLY  # noqa: E402
from orf_schema import ORDER, T, base  # noqa: E402

failures = 0
PRIVATE = {"PAYRATES", "PAYLINES"}
TABLES = [t for t in ORDER if t not in PRIVATE]
SQLITE_DAY = ("b.DAY + s.PAY_DAYS", "date(b.DAY, '+' || s.PAY_DAYS || ' days')")     # SQLite has no dates of its own


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


def norm(v):
    """One spelling for a value from either side: days as 20260102, numbers to the cent, nothing as ''."""
    s = "" if v is None else str(v).strip()
    if s in ("<UNMATCHED>", ".NULL."):
        return ""
    if re.fullmatch(r"\d{4}-\d\d-\d\d", s):
        s = s.replace("-", "")
    if re.fullmatch(r"-?\d+(\.\d+)?(e[-+]?\d+)?", s):
        s = f"{float(s):.2f}"
        return "0.00" if s == "-0.00" else s
    return s


# ------------------------------------------------------------------ the files
run = subprocess.run([sys.executable, "-I", str(ORF / "scripts/orf_app.py"), "--check"], capture_output=True, text=True)
check(run.returncode == 0, "the generated files are current", (run.stdout + run.stderr).strip())
with (APP / "screens/ORF_App_Screens.csv").open(encoding="utf-8", newline="") as f:
    views = {name: sql for name, sql in uidef.doc_views(list(csv.DictReader(f))).values()}
lists = {r["name"]: r for r in LISTS}
check(set(views) == {*PARTLY, *lists, *CHOICES}, f"the table of screens has all {len(views)} questions")
told = [p.relative_to(APP).as_posix() for p in APP.rglob("*") if p.is_file() and p.parent.name in ("tables", "display", "screens", "menu", "feed")
        and any(x in p.name for x in PRIVATE)]
told += [n for n, sql in views.items() if any(x in sql for x in PRIVATE)]
check(not told, "what people are paid is in no table, feed or list of the app", told)

run = subprocess.run([sys.executable, "-I", str(APP / "tables/make.py")], capture_output=True, text=True)
check(run.returncode == 0, "the rows can be made: " + run.stdout.strip().splitlines()[-1], run.stderr)
check({p.stem for p in (APP / "feed").glob("*.psv")} == set(TABLES), f"the feed has the {len(TABLES)} tables")
db = sqlite3.connect(":memory:")
db.create_function("YEAR", 1, lambda d: int(d[:4]))
db.create_function("MONTH", 1, lambda d: int(d[5:7]))
base.T = T      # ddl() reads the table set from its own module
for name in TABLES:
    db.execute(base.ddl(name))
    with (APP / f"feed/{name}.psv").open(encoding="utf-8", newline="") as f:
        head, *rows = csv.reader(f, delimiter="|")
    db.executemany(f"INSERT INTO {name} ({','.join(head)}) VALUES ({','.join('?' * len(head))})", [[None if v == r"\N" else v for v in r] for r in rows])

answers, wrong = {}, []
for name, sql in views.items():
    try:
        cur = db.execute(sql.replace(*SQLITE_DAY))
        answers[name] = [[norm(v) for v in r] for r in cur.fetchall()]
        columns = [d[0].split(".")[-1] for d in cur.description]
        if name in lists and columns != [c[0] for c in lists[name]["cols"]]:
            wrong.append(f"{name} has the columns {columns}")
        if not answers[name] and name not in ("C_DELIVER", "C_INVOICE"):       # on the first day no finished boat waits to be sent, or for its invoice
            wrong.append(f"{name} is empty")
    except sqlite3.Error as e:
        wrong.append(f"{name}: {e}")
check(not wrong, f"{len(lists)} lists and reports, and {len(CHOICES)} boxes with choices, all with rows and with captions for their columns", wrong)
profit = {r[1]: r for r in answers["R_PROFIT"]}
check(profit["PROFIT"][2] == norm(380660.52) and profit["PROFIT"][3] == "0.00", "the report's profit is the one in BOOKS.md: 380,660.52", profit["PROFIT"])
owns = {r[1]: float(r[4]) for r in answers["R_OWNS"]}
check(abs(owns["EVERYTHING WE OWN"] - owns["EVERYTHING WE OWE"] - owns["WHAT IS LEFT FOR THE OWNERS"]) < 0.005, "what we own is what we owe and the owners' share")
check(len({r[0] for r in answers["C_CUSTOMERS"]}) == len(answers["C_CUSTOMERS"]) == len({tuple(r[1:]) for r in answers["C_CUSTOMERS"]}), "no two customers look the same in the order form")


# ------------------------------------------------------------------ the engine, and the forms
def with_engine(program, home):
    dbf, lmdb = home / "dbf", home
    dbf.mkdir()
    (home / "schemas").mkdir()      # the rules of the tables are kept here, as the launcher does
    script = home / "build.dts"
    paths = [f"SET PATH DBF {dbf}", f"SET PATH INDEXES {dbf}", f"SET PATH LMDB {lmdb}"]
    script.write_text("\n".join([*paths, f"SET PATH TMP {dbf}", "DOTSCRIPT systems/oregon_rain_forest/app/tables/orf_app_tables.dts",
                                 *(x for t in TABLES for x in (f"USE {t}", "BUILDLMDB YES QUIET", "CLOSE ALL"))]) + "\n", encoding="utf-8")
    run = subprocess.run([str(program), "--script", str(script)], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, errors="replace", timeout=300)
    missing = [t for t in [*TABLES, *lists] if not (dbf / f"{t}.dbf").is_file()]
    check(not missing, f"the app's {len(TABLES)} tables are built", f"{missing}\n{run.stdout[-1500:]}" if missing else "")

    def ask(*sqls):
        data = work.app_desk.AppEngine(T, DATA, program, dbf, lmdb, True)
        try:
            return [[[norm(v) for v in r] for r in data.ask(sql)] for sql in sqls]
        finally:
            data.close()

    # every question, in the engine and in SQLite
    wrong = []
    for name, got in zip(views, ask(*views.values())):
        want = answers[name]
        if Counter(map(tuple, got)) != Counter(map(tuple, want)):
            more, less = Counter(map(tuple, got)) - Counter(map(tuple, want)), Counter(map(tuple, want)) - Counter(map(tuple, got))
            wrong.append(f"{name}: {len(got)} rows and {len(want)}; {list(more)[:1]} {list(less)[:1]}")
        elif name in lists and "ORDER BY" in lists[name]["sql"] and [r[0] for r in got] != [r[0] for r in want]:
            wrong.append(f"{name}: the same rows in another order")
    check(not wrong, f"the engine and SQLite give the same rows for all {len(views)} questions", "\n     ".join(wrong))

    room = home / "work"
    room.mkdir()
    os.environ["UIDEF_ENGINE"] = str(program)
    used = set()

    def form(name, only_try=False, **fields):
        """One press of a form's button. Returns OK, NO or WRONG, and what the form would show."""
        used.add(name)
        known = {f[0]: "" for f in design.FORMS[name][4]}
        assert set(fields) <= set(known), (name, fields)
        request, answer = room / "request.txt", room / "answer.txt"
        request.write_text("".join(f"{k}={v}\n" for k, v in {"form": name, "try": int(only_try), "dbf": dbf, "lmdb": lmdb, **known, **fields}.items()), encoding="utf-8")
        answer.unlink(missing_ok=True)
        subprocess.run([sys.executable, "-I", str(APP / "work/work.py"), str(request), str(answer)], capture_output=True, timeout=120)
        first, _nl, rest = answer.read_text(encoding="utf-8").partition("\n") if answer.is_file() else ("no answer", "", "")
        return first, rest

    def does(what, name, **fields):
        first, rest = form(name, **fields)
        check(first == "OK", f"{design.FORMS[name][0]}: {what}", rest)
        return rest

    def refuses(what, name, **fields):
        first, rest = form(name, **fields)
        check(first == "NO", f"{design.FORMS[name][0]}: refused, {what}", first + " " + rest)

    count = "SELECT COUNT(*) FROM ORDERS", "SELECT COUNT(*) FROM ENTRY_LINES", "SELECT COUNT(*) FROM MOVES"
    before = ask(*count)
    does("a customer with a quote in the name", "NEWCUSTOMER", NAME="Pat O'Dell", STREET="12 Mill St", CITY="Bend", STATE="OR", ZIP="97701")
    who = ask("SELECT CUSTOMER FROM CUSTOMERS WHERE NAME = 'Pat O''Dell'")[0][0][0]
    new = dict(CUSTOMER=str(int(float(who))), BOAT="FG-DB16", TRAILER="Y", OPTION1="OP-ANCHOR", GEAR="", GEAR_QTY="1")
    first, rest = form("NEWORDER", only_try=True, **new)
    check(first == "OK" and rest.startswith("Only tried") and ask(*count) == before, "trying an order writes nothing", rest)
    refuses("an option that does not fit the boat", "NEWORDER", **{**new, "OPTION1": "OP-CRAB-PULL"})
    refuses("a day that is closed", "NEWORDER", DAY="2025-06-02", **new)
    does("a drift boat with a trailer and an anchor", "NEWORDER", **new)
    order = str(int(float(ask("SELECT MAX(SALESORDER) FROM ORDERS")[0][0][0])))

    def stands():
        (row,), = ask(f"SELECT NEXT, TO_PAY FROM ({views['Q_NEXT']}) x WHERE x.SALESORDER = '{int(order):010d}'")
        return row

    path = [stands()[0]]
    refuses("no deposit yet", "OPEN", ORDER=order)
    does("30 percent", "DEPOSIT", ORDER=order)
    path.append(stands()[0])
    refuses("it is in already", "DEPOSIT", ORDER=order)
    does("looks and changes nothing", "CHECK", ORDER=order)
    does("a copy of the recipe", "OPEN", ORDER=order)
    path.append(stands()[0])
    traveler = str(int(float(ask(f"SELECT RUN FROM RUNS WHERE SALESORDER = '{int(order):010d}'")[0][0][0])))
    does("at the first Erg", "WORK", RUN=traveler, MINUTES="200")
    does("at the second", "WORK", RUN=traveler)
    refuses("it is not finished", "DELIVER", ORDER=order)
    does("the last one gives it a hull number", "WORK", RUN=traveler)
    path.append(stands()[0])
    rest = does("with its hull number and steps", "TRAVELER", RUN=traveler)
    page = Path(rest.split("OPEN ")[-1].strip())
    check(page.parent == lmdb / "papers" and "3 of 3 steps" in rest and "not affiliated with" in page.read_text(encoding="utf-8"), "the traveler's page is in the app's data copy, and says it is made up")
    does("the boat leaves", "DELIVER", ORDER=order)
    path.append(stands()[0])
    rest = does("the sale", "INVOICE", ORDER=order)
    path.append(stands()[0])
    page = Path(rest.split("OPEN ")[-1].strip()).read_text(encoding="utf-8")
    check("Pat O&#x27;Dell" in page and "16 ft drift boat" in page and "$10,100.00" in page, "the invoice's page has the customer, the boat and the total")
    does("the rest", "COLLECT", ORDER=order)
    path.append(stands()[0])
    check(path == ["Take the deposit", "Open the traveler", "Do the next step", "Deliver", "Send the invoice", "Take the payment", "Finished"] and stands()[1] == "0.00",
          "the list says what is next at every step", path)
    invoice = str(int(float(ask("SELECT MAX(INVOICE) FROM INVOICES")[0][0][0])))
    does("again", "PAPER", INVOICE=invoice)

    does("a surf dory needs parts nobody ordered", "NEWORDER", CUSTOMER=new["CUSTOMER"], BOAT="FG-SD20", GEAR_QTY="1")
    rest = does("from their suppliers", "BUYMISSING", ORDER=str(int(order) + 1))
    first_buy = re.search(r"Purchase (\d+)", rest)[1]
    does("on the shelf", "ARRIVED", PURCHASE=first_buy)
    refuses("it came already", "ARRIVED", PURCHASE=first_buy)
    rest = does("for what arrived", "BILL", PURCHASE=first_buy)
    does("from the bank", "PAYBILL", BILL=re.search(r"Bill (\d+)", rest)[1])
    does("two parts, one supplier each", "BUY", PLANT="1000", PART1="RM-GUARD", QTY1="300", PART2="RM-EYE", QTY2="20")
    does("two seats", "MAKE", BOM="B005", QTY="2")
    refuses("a boat is made for an order", "MAKE", BOM="B012", QTY="1")
    does("two anchors", "TRUCK", PART1="OP-ANCHOR", QTY1="2", QTY2="1")
    check(used == set(design.FORMS), f"all {len(design.FORMS)} input forms were used", set(design.FORMS) - used)

    # and afterwards everything still fits
    zero, uneven, shelf, moved, report = ask(
        "SELECT SUM(AMOUNT) FROM ENTRY_LINES", "SELECT ENTRY, SUM(AMOUNT) AS X FROM ENTRY_LINES GROUP BY ENTRY HAVING ABS(SUM(AMOUNT)) > 0.004",
        "SELECT PART, PLANT, ON_HAND FROM STOCK WHERE ON_HAND <> 0 ORDER BY PART, PLANT",
        "SELECT PART, PLANT, SUM(QTY) AS QTY FROM MOVES GROUP BY PART, PLANT HAVING ABS(SUM(QTY)) > 0.0005 ORDER BY PART, PLANT", views["R_PROFIT"])
    check(zero == [["0.00"]] and not uneven, "the books add up to zero, and so does each entry", (zero, uneven[:3]))
    check(shelf == moved, "the shelf holds what came in less what went out", [x for x in zip(shelf, moved) if x[0] != x[1]][:3])
    sales = {r[1]: r for r in report}["Sales"]
    check(sales[3] == "10100.00", "the profit report shows the new boat's sale beside the year 2025", sales)


if len(sys.argv) > 1:
    with tempfile.TemporaryDirectory() as folder:
        with_engine(Path(sys.argv[1]).resolve(), Path(folder).resolve())

print(f"{'FAIL' if failures else 'PASS'} orf_app_test ({failures} failure(s))")
sys.exit(1 if failures else 0)
