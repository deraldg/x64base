# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that the creamery's app shows what its tables say, and that its input forms do the creamery's steps
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""The creamery's app (systems/long_tom_creamery/app), without a window.

    python ltc_app_test.py                 the files, and every list and report in SQLite (about 10 seconds)
    python ltc_app_test.py <dottalkpp>     also builds the app's tables in a temporary folder, compares every list
                                           with SQLite there, and does a tub from the farm's milk to the store's
                                           payment, and every other input form, through the app's own work.py

The rules of the steps have their own test, scripts/ltc_office_test.py, with the year's checks after each one.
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
LTC = DATA / "systems/long_tom_creamery"
APP = LTC / "app"
sys.path[:0] = [str(Path(__file__).resolve().parent), str(LTC / "scripts")]
import uidef  # noqa: E402
import ltc_app_design as design  # noqa: E402
from ltc_app_reports import CHOICES, LISTS, PARTLY  # noqa: E402
from ltc_schema import T  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from company_kit.app_maker import PRIVATE  # noqa: E402
from company_kit.tables import base  # noqa: E402

failures = 0
TABLES = [t for t in T if t not in PRIVATE]
# SQLite has no dates of its own: a day plus a number of days
SQLITE_DAY = re.compile(r"(\w+\.\w+) \+ (\d+|\w+\.PAY_DAYS)")
# and it drops the cents when it divides two whole numbers, such as 4,409 pounds at 42 dollars for 100
SQLITE_CENTS = re.compile(r" / ((?:\w+\.)?PRICE_PER)")
# On the first day no truck waits for its invoice
MAY_BE_EMPTY = ("C_INVOICE",)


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
run = subprocess.run([sys.executable, "-I", str(LTC / "scripts/ltc_app.py"), "--check"], capture_output=True, text=True)
check(run.returncode == 0, "the generated files are current", (run.stdout + run.stderr).strip())
with (APP / "screens/LTC_App_Screens.csv").open(encoding="utf-8", newline="") as f:
    views = {name: sql for name, sql in uidef.doc_views(list(csv.DictReader(f))).values()}
lists = {r["name"]: r for r in LISTS}
check(set(views) == {*PARTLY, *lists, *CHOICES}, f"the table of screens has all {len(views)} questions")
told = [p.relative_to(APP).as_posix() for p in APP.rglob("*") if p.is_file() and p.parent.name in ("tables", "display", "screens", "menu", "feed") and any(x in p.name for x in PRIVATE)]
told += [n for n, sql in views.items() if any(x in sql for x in PRIVATE)]
check(not told, "what people are paid is in no table, feed or list of the app", told)

run = subprocess.run([sys.executable, "-I", str(APP / "tables/make.py")], capture_output=True, text=True)
check(run.returncode == 0, "the rows can be made: " + (run.stdout.strip().splitlines() or [""])[-1], run.stderr)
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
        cur = db.execute(SQLITE_CENTS.sub(r" * 1.0 / \1", SQLITE_DAY.sub(r"date(\1, '+' || \2 || ' days')", sql)))
        answers[name] = [[norm(v) for v in r] for r in cur.fetchall()]
        columns = [d[0].split(".")[-1] for d in cur.description]
        if name in lists and columns != [c[0] for c in lists[name]["cols"]]:
            wrong.append(f"{name} has the columns {columns}")
        if not answers[name] and name not in MAY_BE_EMPTY:
            wrong.append(f"{name} is empty")
    except sqlite3.Error as e:
        wrong.append(f"{name}: {e}")
check(not wrong, f"{len(lists)} lists and reports, and {len(CHOICES)} boxes with choices, all with rows and with captions for their columns", "\n     ".join(wrong))
profit = {r[1]: r for r in answers["R_PROFIT"]}
check(profit["PROFIT"][2] == norm(8402.67) and profit["PROFIT"][3] == "0.00", "the report's profit is the one in BOOKS.md: 8,402.67", profit["PROFIT"])
owns = {r[1]: float(r[4]) for r in answers["R_OWNS"]}
check(abs(owns["EVERYTHING WE OWN"] - owns["EVERYTHING WE OWE"] - owns["WHAT IS LEFT FOR THE OWNERS"]) < 0.005, "what we own is what we owe and the owners' share")
check(sum(float(r[1]) for r in answers["R_LAB"]) == sum(1 for r in answers["Q_BATCHES"] if r[7]), "the lab report counts every sample")


# ------------------------------------------------------------------ the engine, and the forms
def with_engine(program, home):
    dbf, lmdb = home / "dbf", home
    dbf.mkdir()
    (home / "schemas").mkdir()      # the rules of the tables are kept here, as the launcher does
    script = home / "build.dts"
    paths = [f"SET PATH DBF {dbf}", f"SET PATH INDEXES {dbf}", f"SET PATH LMDB {lmdb}"]
    script.write_text("\n".join([*paths, f"SET PATH TMP {dbf}", "DOTSCRIPT systems/long_tom_creamery/app/tables/ltc_app_tables.dts",
                                 *(x for t in TABLES for x in (f"USE {t}", "BUILDLMDB YES QUIET", "CLOSE ALL"))]) + "\n", encoding="utf-8")
    run = subprocess.run([str(program), "--script", str(script)], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, errors="replace", timeout=300)
    missing = [t for t in [*TABLES, *lists] if not (dbf / f"{t}.dbf").is_file()]
    check(not missing, f"the app's {len(TABLES)} tables are built", f"{missing}\n{run.stdout[-1500:]}" if missing else "")

    def ask(*sqls):
        data = AppEngine(T, DATA, program, dbf, lmdb, True)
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

    def picks(name):
        """What a box on a form offers now."""
        return ask(views[name])[0]

    whole = lambda v: str(int(float(v)))  # noqa: E731
    paper = lambda rest: Path(rest.split("OPEN ")[-1].strip()).read_text(encoding="utf-8")  # noqa: E731

    # Friday, January 2, 2026, in the order a creamery's day goes
    count = "SELECT COUNT(*) FROM TESTS WHERE RESULT IS NULL", "SELECT COUNT(*) FROM ENTRY_LINES", "SELECT COUNT(*) FROM MOVES"
    before = ask(*count)
    samples = [whole(r[0]) for r in picks("C_SAMPLES")]
    first, rest = form("LAB", only_try=True, BATCH=samples[0], FAILED="Y")
    check(first == "OK" and rest.startswith("Only tried") and "Thrown out" in rest and ask(*count) == before, "trying a lab answer writes nothing", rest)
    for batch in samples:
        does(f"batch {batch} passed", "LAB", BATCH=batch)
    check(not picks("C_SAMPLES"), "no batch waits for the lab any more")
    farms = [f"{int(float(r[0])):010d}" for r in picks("C_FARMS")]
    for farm in farms:
        does("as it was asked for", "MILK", FARM=farm)
    for sheet in [whole(r[0]) for r in picks("C_RUNS")]:
        for _step in range(9):
            if sheet not in [whole(r[0]) for r in picks("C_RUNS")]:
                break
            does(f"on vat sheet {sheet}", "WORK", RUN=sheet)
        refuses("there is no step left", "WORK", RUN=sheet)
    rest = does("with its steps and batches", "SHEET", RUN=sheet)
    check("not affiliated with" in paper(rest) and "Batches" in paper(rest) and Path(rest.split("OPEN ")[-1].strip()).parent == lmdb / "papers",
          "the vat sheet's page is in the app's data copy, has its batches, and says it is made up")
    next_up = picks("C_PRODUCTS")[0][0]
    rest = does(f"what runs out first, {next_up}", "VAT", PART=next_up)
    refuses("nobody makes milk in a vat", "VAT", PART="RM-MILK")
    ours = re.search(r"Vat sheet (\d+)", rest)[1]
    check(ours in [whole(r[0]) for r in picks("C_RUNS")], "its vat sheet is on the list of open ones")

    ready = [r for r in picks("C_LOAD") if r[2] == "20260102.00"]
    one = whole(ready[0][0])
    refuses("nothing was sent yet", "INVOICE", ORDER=one)
    does("whole cases of what may leave", "LOAD", ORDER=one)
    refuses("it has left", "LOAD", ORDER=one)
    rest = does("for what was sent", "INVOICE", ORDER=one)
    check("Asked for" in paper(rest) and "Still to pay" in paper(rest), "the invoice's page has what was asked and what was sent")
    does("into the bank", "COLLECT", ORDER=one)
    stands = lambda order: ask(f"SELECT NEXT FROM ({views['Q_ORDERS']}) x WHERE x.SALESORDER = '{int(order):010d}'")[0][0][0]  # noqa: E731
    check(stands(one) == "Paid", "the list says that order is paid", stands(one))
    invoice = whole(ask("SELECT MAX(INVOICE) FROM INVOICES")[0][0][0])
    does("again", "PAPER", INVOICE=invoice)

    cafe = f"{int(float(next(r[0] for r in picks('C_STORES') if r[1] == 'Lantern Cafe'))):010d}"
    does("a cafe's standing order", "NEWORDER", CUSTOMER=cafe)
    rest = does("two things they ask for", "NEWORDER", CUSTOMER=cafe, PART1="FG-PLAIN-32", QTY1="12", PART2="FG-HONEY-32", QTY2="6", THEIR_NO="A-17")
    refuses("five tubs do not fill a case", "NEWORDER", CUSTOMER=cafe, PART1="FG-PLAIN-32", QTY1="5")
    does("more than we agreed, so it is blocked", "NEWORDER", CUSTOMER=cafe, PART1="FG-PLAIN-32", QTY1="1200")
    big = whole(ask("SELECT MAX(SALESORDER) FROM ORDERS")[0][0][0])
    check(stands(big) == "Over their limit", "the list says so", stands(big))
    refuses("they have to pay first", "LOAD", ORDER=big)

    done = False
    for order in [whole(r[0]) for r in picks("C_OLD")][:40]:
        first, rest = form("CREDIT", ORDER=order, PART="FG-PLAIN-32", QTY="1")
        if first == "OK":
            done = "off invoice" in rest
            break
    check(done, "Credit for expired tubs: a tub of an order from November", rest)
    refuses("the same tub twice", "CREDIT", ORDER=order, PART="FG-PLAIN-32", QTY="1")

    does("tubs and honey", "BUY", PART1="PK-TUB-32", QTY1="8000", PART2="RM-HONEY", QTY2="120")
    came = picks("C_ARRIVE")[0][0]
    came = f"{int(float(came))}"
    does("on the shelf", "ARRIVED", PURCHASE=came)
    refuses("it came already", "ARRIVED", PURCHASE=came)
    rest = does("for what arrived", "BILL", PURCHASE=came)
    does("from the bank", "PAYBILL", BILL=re.search(r"Bill (\d+)", rest)[1])

    tub = whole(picks("C_BATCHES")[30][0])
    rest = does(f"batch {tub}", "RECALL", BATCH=tub)
    check("Everyone to call" in paper(rest) and "stores" in rest, "the recall's page names everyone to call")
    does("two weeks later", "THROW", DAY="2026-01-20")
    check(used == set(design.FORMS), f"all {len(design.FORMS)} input forms were used", set(design.FORMS) - used)

    # and afterwards everything still fits
    zero, uneven, shelf, moved, by_batch, report = ask(
        "SELECT SUM(AMOUNT) FROM ENTRY_LINES", "SELECT ENTRY, SUM(AMOUNT) AS X FROM ENTRY_LINES GROUP BY ENTRY HAVING ABS(SUM(AMOUNT)) > 0.004",
        "SELECT PART, ON_HAND FROM STOCK WHERE ON_HAND <> 0 ORDER BY PART", "SELECT PART, SUM(QTY) AS QTY FROM MOVES GROUP BY PART HAVING ABS(SUM(QTY)) > 0.0005 ORDER BY PART",
        "SELECT BATCH, SUM(QTY) AS QTY FROM MOVES WHERE BATCH IS NOT NULL GROUP BY BATCH HAVING SUM(QTY) < -0.0005", views["R_PROFIT"])
    check(zero == [["0.00"]] and not uneven, "the books add up to zero, and so does each entry", (zero, uneven[:3]))
    check(shelf == moved and not by_batch, "the shelf holds what came in less what went out, and no batch gave more than it had", ([x for x in zip(shelf, moved) if x[0] != x[1]][:3], by_batch[:3]))
    sales = {r[1]: r for r in report}["Sales"]
    check(float(sales[3]) > 0, "the profit report shows the new sale beside the year 2025", sales)
    old = [r for r in ask(views["V_TODO"])[0] if r[1] == "Throw it out"]
    check(not old, "nothing too old is left on the list of today", old)


if len(sys.argv) > 1:
    with tempfile.TemporaryDirectory() as folder:
        with_engine(Path(sys.argv[1]).resolve(), Path(folder).resolve())

print(f"{'FAIL' if failures else 'PASS'} ltc_app_test ({failures} failure(s))")
sys.exit(1 if failures else 0)
