#!/usr/bin/env python3
"""Tests of ltc_live.py: the live page has what the app's x64base tables have, before and after each step of work.

    python -I ltc_live_test.py                      about a minute
    python -I ltc_live_test.py --engine <dottalkpp> another program than the one datarun.ps1 put in dottalkpp/bin

It builds the app's tables in a temporary folder, and never touches the app's own copy. SQLite is the referee: the same steps are done to a SQLite copy
of the year, and the page's data must come out the same from both. What it says is also written to tmp/ltc_live_test_<system>_<time>.txt.
"""
from __future__ import annotations

import argparse
import contextlib
import datetime as dt
import hashlib
import http.client
import io
import json
import platform
import subprocess
import sys
import tempfile
import threading
import traceback
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import generate_ltc  # noqa: E402
import ltc_live  # noqa: E402
import ltc_office  # noqa: E402  (also puts the kit on the path)
from ltc_screens import BUNDLE, SCREENS, T, kit  # noqa: E402
from company_kit import Problem, live  # noqa: E402
from company_kit.app_desk import AppEngine, OneAtATime  # noqa: E402
from company_kit.app_maker import PRIVATE  # noqa: E402
from company_kit.steps import Sqlite  # noqa: E402

ROOT = kit.DATA.parents[1]
said, results = [], []


def tell(line):
    said.append(line)
    print(line, flush=True)


def check(name, ok, wrong=""):
    results.append(bool(ok))
    tell(("PASS  " if ok else "FAIL  ") + name + ("" if ok or not wrong else f": {wrong}"))


def build(program, home):
    """The app's tables, as its launcher makes them."""
    dbf = home / "dbf"
    dbf.mkdir(parents=True)
    (home / "schemas").mkdir()
    subprocess.run([sys.executable, "-I", str(BUNDLE / "app/tables/make.py")], check=True, capture_output=True)
    tables, script = [t for t in T if t not in PRIVATE], home / "build.dts"
    script.write_text("\n".join([f"SET PATH DBF {dbf}", f"SET PATH INDEXES {dbf}", f"SET PATH LMDB {home}", f"SET PATH TMP {dbf}", "DOTSCRIPT systems/long_tom_creamery/app/tables/ltc_app_tables.dts",
                                 *(x for t in tables for x in (f"USE {t}", "BUILDLMDB YES QUIET", "CLOSE ALL"))]) + "\n", encoding="utf-8")
    subprocess.run([str(program), "--script", str(script)], cwd=kit.DATA, stdin=subprocess.DEVNULL, capture_output=True, timeout=600)
    missing = [t for t in tables if not (dbf / f"{t}.dbf").is_file()]
    check(f"the app's {len(tables)} tables are built", not missing, missing)
    recorded = json.loads((BUNDLE / "recorded/s4style_contract.json").read_text(encoding="utf-8"))["tables"]
    # bytes 4 to 7 of a DBF file: how many rows it has
    rows = {t: int.from_bytes((dbf / f"{t}.dbf").read_bytes()[4:8], "little") for t in tables if t not in missing}
    short = [f"{t} has {n} rows, not {recorded[t]['rows']}" for t, n in rows.items() if n != recorded[t]["rows"]]
    check("and have the rows of the recorded year", not missing and not short, short)
    return not missing and not short


def data_of(text):
    """The page's data, out of the text of data.js."""
    return json.loads(text.split("window.LTC = ", 1)[1].split(";\n", 1)[0])


def first_difference(a, b, at="data"):
    if isinstance(a, dict) and isinstance(b, dict) and a.keys() == b.keys():
        return next((x for k in a if (x := first_difference(a[k], b[k], f"{at}.{k}"))), None)
    if isinstance(a, list) and isinstance(b, list) and len(a) == len(b):
        return next((x for i, (p, q) in enumerate(zip(a, b)) if (x := first_difference(p, q, f"{at}[{i}]"))), None)
    return None if a == b else f"{at}: {str(a)[:120]} and {str(b)[:120]}"


def tests(program, folder):
    with contextlib.redirect_stdout(io.StringIO()):
        generate_ltc.main(["--out", str(folder / "year")])
    sqlite, home = folder / "year/sqlite/s4style_erp.sqlite", folder / "app"
    if not build(program, home):
        tell("The other checks need those rows, so the test stops here.")
        return
    prints = lambda: {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in (home / "dbf").glob("*.dbf")}  # noqa: E731
    before = prints()
    watch = live.Watch(program, home, T, ltc_live.read)
    check("the tables are read", watch.look(), watch.wrong)
    check("reading them changes none of them", prints() == before)
    saved = data_of((SCREENS / "data.js").read_text(encoding="utf-8").replace("window.LTC = {\n", "window.LTC = {").replace("\n};\n", "};\n"))
    check("before any work, the live page has the same year as the saved page", saved == data_of(watch.text), first_difference(saved, data_of(watch.text)))
    check("without work there is nothing new to read", not watch.look())

    def same(name):
        """What the page got, against the referee."""
        new, version = watch.look(), watch.version
        with contextlib.closing(kit.Referee(sqlite)) as referee:
            want = data_of(ltc_live.read(referee))
        got = data_of(watch.text)
        check(f"{name}: the page has it, and SQLite says the same", new and got == want, watch.wrong or (first_difference(got, want) if new else f"nothing new after version {version}"))
        return got

    def both(do):
        """One step, done to the app's tables and to the SQLite copy. Both must say the same."""
        out = []
        with contextlib.closing(AppEngine(T, kit.DATA, program, home / "dbf", home, only_try=False)) as engine, contextlib.closing(Sqlite(sqlite)) as copy:
            for source in (engine, copy):
                out.append(do(ltc_office.Dairy(source)))
        if out[0] != out[1]:
            raise AssertionError(f"x64base and SQLite did not do the same: {out}")
        return out[0]

    # the first days of 2026, as a creamery's go
    year_end = data_of(watch.text)["days"]
    batches = both(lambda dairy: [r[0] for r in dairy.ask("SELECT BATCH FROM TESTS WHERE ANSWERED IS NULL ORDER BY BATCH")])
    both(lambda dairy: [dairy.lab(dairy.today(), b, True) for b in batches[1:]])
    both(lambda dairy: dairy.lab(dairy.today(), batches[0], False))
    got = same(f"the lab passes {len(batches) - 1} batches and fails one")
    check("the days go on into January 2026", got["days"] == year_end + 2, got["days"])
    farms = both(lambda dairy: [r[0] for r in dairy.ask("SELECT SUPPLIER FROM OFFERS WHERE PART = 'RM-MILK' ORDER BY SUPPLIER")])
    both(lambda dairy: [dairy.milk_in(dairy.today(), f) for f in farms])
    same(f"milk from {len(farms)} farms")
    run = both(lambda dairy: [r[0] for r in dairy.ask("SELECT DISTINCT RUN FROM RUN_STEPS WHERE REPORT IS NULL ORDER BY RUN")])[0]

    def finish(dairy):
        while any(s[5] is None for s in dairy.steps(run)):
            dairy.work_run(dairy.today(), run)
    both(finish)
    got = same(f"vat sheet {int(run)} is finished")
    check("the crew's page has the hours of that vat", sum(h for p in got["people"] for d, h in p["hours"] if d >= year_end) > 0)
    ready = both(lambda dairy: [r[0] for r in dairy.ask(f"SELECT SALESORDER FROM ORDERS WHERE WANTED = '{dairy.today()}' ORDER BY SALESORDER")])
    for name, step in (("the truck is loaded", "load"), ("the invoices go out", "invoice")):
        both(lambda dairy: [getattr(dairy, step)(dairy.today(), o) for o in ready])
        same(name)
    both(lambda dairy: dairy.collect(dairy.today(), ready[0]))
    same("a store pays")
    both(lambda dairy: dairy.throw_out(dt.date(2026, 1, 20)))
    got = same("on January 20 what is too old is thrown out")
    check("the days end on January 20", got["days"] == year_end + 20, got["days"])

    # half a step is never shown
    seen = watch.seen
    watch.seen = None
    (home / "work").mkdir()
    with OneAtATime(home / "work"):
        check("while a step is being written, the page waits", not watch.look())
    watch.seen = seen
    source = live.AppTables(program, home, T)
    try:
        source.rows("SELECT PERSON FROM PAYRATES")
        check("pay is refused by name", False)
    except Problem:
        check("pay is refused by name", True)
    finally:
        source.close()

    # the server
    page = live.server(watch, SCREENS, 0)
    threading.Thread(target=page.serve_forever, daemon=True).start()

    def get(path, method="GET", host=None):
        conn = http.client.HTTPConnection("127.0.0.1", page.server_port, timeout=10)
        conn.request(method, path, headers={"Host": host} if host else {})
        answer = conn.getresponse()
        return answer.status, answer.read()
    try:
        check("the page, its style, its script and its letters are served", all(get(p)[0] == 200 for p in ("/screens/", "/screens/screens.css", "/screens/app.js", "/catalog/fonts/caprasimo-latin.ttf")))
        check("its data is the newest", get("/screens/data.js")[1].decode() == watch.text and json.loads(get("/now")[1]) == watch.now())
        check("nothing else is served", {get(p)[0] for p in ("/screens/../scripts/ltc_company.py", "/app/data/dbf/ORDERS.dbf", "/scripts/", "/screens/%2e%2e/README.md")} == {404})
        check("another computer's name is refused", get("/screens/data.js", host="example.com")[0] == 403)
        check("nothing can be sent to it", get("/screens/", method="POST")[0] == 501)
        check("it listens on this computer only", page.server_address[0] == "127.0.0.1")
    finally:
        page.shutdown()
        page.server_close()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engine", type=Path, default=kit.STAGED)
    a = ap.parse_args()
    if not a.engine.is_file():
        print(f"STOP: there is no program at {a.engine}. Name one with --engine")
        return 1
    commit = subprocess.run(["git", "rev-parse", "--short=10", "HEAD"], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    now = dt.datetime.now().astimezone()
    tell(f"ltc_live_test on {platform.system()} {platform.release()}, Python {platform.python_version()}, commit {commit or 'unknown'}, {now:%Y-%m-%d %H:%M:%S %z}")
    try:
        with tempfile.TemporaryDirectory() as folder:
            tests(a.engine.resolve(), Path(folder).resolve())
    except Exception as e:  # noqa: BLE001  (the results file must have it)
        results.append(False)
        tell("FAIL  the test itself stopped\n" + "".join(traceback.format_exception(e)))
    tell(f"{sum(results)}/{len(results)} tests pass, in {(dt.datetime.now().astimezone() - now).seconds} seconds")
    out = ROOT / "tmp" / f"ltc_live_test_{platform.system().lower()}_{now:%Y%m%d_%H%M%S}.txt"
    out.parent.mkdir(exist_ok=True)
    out.write_text("\n".join(said) + "\n", encoding="utf-8")
    print("Results file:", out)
    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
