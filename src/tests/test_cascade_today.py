#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: test
# owns: proof that Cascade's Today list writes whole steps or nothing, in the papers, on the shelf and in the ledger
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade's work of today (systems/cascade_erp/scripts/cascade_today.py), without a browser.

    python test_cascade_today.py <dottalkpp>

1. The worker does everything on the list for three days, now and then with fewer goods, scrap, returns and part payments. SQLite gets
   the same steps, and at the end every table has to hold the same rows in both. Then every rule of the company is asked again.
2. Whatever must not be done is refused, and nothing changes: wrong numbers, an old view, a closed month, tables another program holds.
3. The page answers this computer only, and only its own page.
4. The program is killed while it saves, many times. Each time a step is there whole or not at all, and work goes on.
A copy in dottalkpp/data/tmp is used and removed. Nothing else is written.
"""
import contextlib
import io
import json
import random
import shutil
import sqlite3
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
from pathlib import Path

DATA = Path(__file__).resolve().parents[2] / "dottalkpp" / "data"
sys.path[:0] = [str(DATA / "systems/cascade_erp/scripts"), str(DATA / "systems")]
import cascade_today as today  # noqa: E402
from company_kit.steps import Refused  # noqa: E402

failures, KILLS = 0, 25


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"), flush=True)
    failures += 0 if ok else 1


def state(company):
    """Every row of every table a step can write."""
    return company.rows([t for t in today.KEYS if t != "GL_Accounts"] + ["GL_Journal"])


def refused(make, words):
    try:
        make()
    except Refused as no:
        return words in str(no)
    return False


def press(company, task, answers=None):
    answers = answers or {}
    return company.do(task["id"], answers, company.desk().step(task["id"], answers).seal())


def ready(company, kind=None):
    return [t for t in company.desk().tasks if not t["wait"] and kind in (None, t["kind"])]


def with_work(company):
    """What is ready, on the next day that has any: a day whose work is all done has none."""
    while not (tasks := ready(company)):
        company.next_day()
    return tasks


# ------------------------------------------------------------------ 1. three days of work, and SQLite beside it
def in_sqlite(db, step, day):
    for t, key, n, fields in step.sets:
        for f, (_was, now) in fields.items():
            db.execute(f"UPDATE {t} SET {f} = ? WHERE {key} = ?", (now, n))
    rows = list(step.new)
    if step.entry:
        module, ref, about, lines = step.entry
        rows += [("GL_Journal", dict(Entry_Date=day, Account_ID=a, Description=about, Debit=max(c, 0) / 100, Credit=max(-c, 0) / 100, Source_Module=module, Source_Ref=ref, Period=day[:7], Posted=1)) for a, c in lines]
        rows += [("GL_Entries", dict(Entry_Date=day, Period=day[:7], Source_Module=module, Source_Ref=ref, Description=about, Total=sum(c for _a, c in lines if c > 0) / 100, Line_Count=len(lines), Reversal_Of=0))]
    for t, row in rows:
        key = {**today.KEYS, "GL_Journal": "Journal_ID"}[t]
        row = {key: db.execute(f"SELECT MAX({key}) + 1 FROM {t}").fetchone()[0], **row}
        db.execute(f"INSERT INTO {t} ({', '.join(row)}) VALUES ({', '.join('?' * len(row))})", list(row.values()))


def odd(r, task):
    """Now and then the day is not as planned."""
    a, kind = {x["name"]: x["value"] for x in task["ask"]}, task["kind"]
    if r.random() < .5:
        return a
    if kind == "receive":
        a["came"] = max(1, a["came"] - r.randint(0, 20))
        a["bad"] = r.randint(0, min(3, a["came"]))
    elif kind == "finish" and a["good"] > 2:
        a["good"] -= r.randint(0, 2)
    elif kind == "payment":
        a["amount"] = round(a["amount"] * r.choice((.5, .333)), 2)
    elif kind == "ship":
        for k in a:
            if k.startswith("line") and a[k] > 1 and r.random() < .5:
                a[k] -= 1
    return a


def work(company):
    r, db, done = random.Random(7), sqlite3.connect(company.home / "sqlite" / "cascade_year.sqlite"), {}
    for d in range(3):
        if d:
            company.next_day()
        for _ in range(60):
            tasks = ready(company)
            if not tasks:
                break
            task, day = r.choice(tasks), company.today.isoformat()
            answers = odd(r, task)
            step = company.desk().step(task["id"], answers)
            said = company.do(task["id"], answers, step.seal())
            in_sqlite(db, step, day)
            done[task["kind"]] = done.get(task["kind"], 0) + 1
            if step.entry and not said.startswith("POSTED ") or not step.entry and said != "SAVED":
                check(False, f"{task['id']} says what it did", said)
    check(len(done) == 7 and not ready(company), f"{sum(done.values())} steps of all 7 kinds done over 3 days: " + ", ".join(f"{n} {k}" for k, n in sorted(done.items())), done)
    db.row_factory, mine, wrong = sqlite3.Row, state(company), []
    for t, rows in mine.items():
        theirs, key = [dict(x) for x in db.execute(f"SELECT * FROM {t}")], rows[0] and next(iter(rows[0]))
        low = lambda v: "" if v is None else round(v, 4) if isinstance(v, float) else v  # noqa: E731
        a, b = ({x[key]: {k: low(v) for k, v in x.items()} for x in some} for some in (rows, theirs))
        wrong += [f"{t} {n}: {a.get(n)} and {b.get(n)}" for n in a.keys() | b.keys() if a.get(n) != b.get(n)]
    check(not wrong, f"x64base and SQLite hold the same {sum(map(len, mine.values())):,} rows in {len(mine)} tables afterwards", "\n     ".join(wrong[:4]))
    db.row_factory, out = None, io.StringIO()
    with contextlib.redirect_stdout(out):
        good = [today.year.say(*c) for c in today.year.whole_year(db)]
        mine = company.check()
    db.close()
    check(all(good) and mine, "every rule of the company still holds, in SQLite and in x64base", "\n     ".join(x for x in out.getvalue().splitlines() if "WRONG" in x))


# ------------------------------------------------------------------ 2. what must not happen
def refuse(company):
    before, desk = state(company), company.desk()
    pick = {}
    for t in desk.tasks:
        if not t["wait"]:
            pick.setdefault(t["kind"], t)
    look = lambda kind, **a: lambda: desk.step(pick[kind]["id"], a)  # noqa: E731
    line = next(a["name"] for a in pick["ship"]["ask"] if a["name"].startswith("line"))
    cases = {"more goods than were ordered": (look("receive", came=100000), "between"), "more turned away than came": (look("receive", came=1, bad=2), "turned away"), "half a pump": (look("finish", good=1.5), "whole ones"),
             "no number at all": (look("finish", good="nan"), "between"), "words for a number": (look("payment", amount="all of it"), "write a number"), "a payment below zero": (look("payment", amount=-5), "between"),
             "part of a cent": (look("payment", amount=1.005), "smaller than a cent"), "a carrier nobody knows": (look("ship", carrier='X" + Y'), "from the list"), "an empty shipment": (look("ship", **{line: 0}), "Nothing to ship"),
             "a task that is not there": (lambda: desk.step("ship-1", {}), "not on today's list"), "a task that has to wait": (lambda: desk.step(next(t["id"] for t in desk.tasks if t["wait"]), {}), "has to wait"),
             "an old view": (lambda: company.do(pick["bill"]["id"], {}, "0" * 16), "changed since you looked")}
    wrong = [name for name, (make, words) in cases.items() if not refused(make, words)]
    check(not wrong, f"{len(cases)} things that make no sense are refused", ", ".join(wrong))
    mark = company.home / today.DAY_MARK
    mark.write_text("2026-11-27\n", encoding="ascii")
    invoice = ready(company, "invoice")[0]
    check(refused(lambda: press(company, invoice), "Period 2026-11 is closed"), "nothing is posted in a closed month")
    mark.write_text(f"{today.FIRST}\n", encoding="ascii")
    other = company.program()               # another program that holds one table
    other.run(["USE CASCADE_Stock_Levels IN FREE", "SELECT CASCADE_Stock_Levels", "LOCK TABLE"], None)
    check(refused(lambda: press(company, pick["start"]), "Another program is using the tables"), "a step waits for another program that holds a table")
    other.close()
    real = company.desk                     # somebody changes a row after the step was worked out
    step = real().step(pick["start"]["id"], {})
    step.sets[0][3]["Qty_OnHand"] = (step.sets[0][3]["Qty_OnHand"][0] + 1, step.sets[0][3]["Qty_OnHand"][1])
    company.desk = lambda: type("Old", (), {"step": lambda *_: step})()
    check(refused(lambda: company.do("x", {}, step.seal()), "Somebody else changed this"), "a row that is not as it was is noticed under the lock")
    step = real().step(pick["start"]["id"], {})
    step.sets[0][3]["Qty_OnHand"] = (step.sets[0][3]["Qty_OnHand"][0], 10.0 ** 24)
    check(refused(lambda: company.do("x", {}, step.seal()), "value did not store"), "a value that does not fit its field stops all of it")
    step = real().step(pick["start"]["id"], {})
    module, ref, about, lines = step.entry
    step.entry = (module, ref, about, [(lines[0][0], lines[0][1] + 1), *lines[1:]])
    check(refused(lambda: company.do("x", {}, step.seal()), "differ"), "an entry that is one cent off stops all of it")
    del company.desk
    check(state(company) == before, "nothing was written by any of these")
    press(company, pick["bill"])
    check(refused(lambda: press(company, pick["bill"]), "not on today's list"), "a bill is paid once")


# ------------------------------------------------------------------ 3. the page's door
def door(company):
    page = today.server(company, 0)
    threading.Thread(target=page.serve_forever, daemon=True).start()
    at = f"http://127.0.0.1:{page.server_port}"

    def ask(path, body=None, **heads):
        q = urllib.request.Request(at + path, None if body is None else json.dumps(body).encode(), {"Content-Type": "application/json", **{k.replace("_", "-"): v for k, v in heads.items()}})
        try:
            with urllib.request.build_opener(urllib.request.ProxyHandler({})).open(q, timeout=60) as got:
                return got.status, got.read()
        except urllib.error.HTTPError as e:
            return e.code, e.read()
    day = json.loads(ask("/today")[1])
    task = next(t for t in day["tasks"] if t["kind"] == "bill" and not t["wait"])
    seen = json.loads(ask("/look", dict(task=task["id"]))[1])
    press_it = dict(task=task["id"], seal=seen["seal"])
    shut = [ask("/do", press_it, Origin="http://evil.example")[0], ask("/do", press_it, Host="evil.example")[0], ask("/do", press_it, Content_Type="text/plain")[0], ask("/today", Host="evil.example")[0]]
    check(shut == [403] * 4, "another site, another name and a plain form are turned away", shut)
    check([ask(x)[0] for x in ("/../today.html", "/scripts/cascade_today.py", "/do")] == [404] * 3, "no other file is given out")
    check(ask("/do", [1, 2])[0] == 400 and ask("/do", dict(task=task["id"]))[0] == 409, "a question it does not know is not an answer, and a press without a look does nothing")
    answers = []
    both = [threading.Thread(target=lambda: answers.append(ask("/do", press_it, Origin=at)[0])) for _ in range(2)]
    [x.start() for x in both]
    [x.join() for x in both]
    check(sorted(answers) == [200, 409], "pressed twice at once, it is done once", answers)
    now = json.loads(ask("/today")[1])
    check(now["done"][0]["amount"] == task["amount"] and len(now["done"]) == len(day["done"]) + 1 and abs(day["owing"] - now["owing"] - task["amount"]) < .005, "the page shows what was posted")
    page.shutdown()
    page.server_close()


# ------------------------------------------------------------------ 4. killed while it saves
def killed(company):
    r, real, whole, cut, wrong, took = random.Random(3), company.part, 0, 0, "", []
    saves = lambda lines: any("GLPOST(" in x and x.startswith("VAR said") for x in lines)  # noqa: E731

    def timed(program, lines):
        began, out = time.perf_counter(), real(program, lines)
        if saves(lines):
            took.append(time.perf_counter() - began)
        return out

    def part(program, lines):
        if saves(lines):
            threading.Timer(r.uniform(0, 1.3 * max(took)), program.engine.kill).start()
        return real(program, lines)
    company.part = timed                    # first see how long a save takes here, so the kills fall before, in and after it
    for _ in range(3):
        press(company, with_work(company)[0])
    company.part, before = part, state(company)
    for k in range(KILLS):
        tasks = with_work(company)
        task, said = r.choice(tasks), ""
        step = company.desk().step(task["id"], {})
        try:
            company.do(task["id"], {}, step.seal())
        except (RuntimeError, OSError, Refused, ValueError) as e:
            said = str(e)
        now = state(company)
        new = {t: len(now[t]) - len(before[t]) for t in now}
        want = {t: 0 for t in now}
        for t, _row in step.new:
            want[t] += 1
        if step.entry:
            want["GL_Journal"], want["GL_Entries"] = len(step.entry[3]), 1
        if now == before:
            cut += 1
        elif new == want and all(dict((x[key], x) for x in now[t])[n][f] in (v, v or None) for t, key, n, fields in step.sets for f, (_w, v) in fields.items()):
            whole += 1
        else:
            wrong = f"kill {k}, {task['id']}: {({t: n for t, n in new.items() if n != want[t]})} {said}"
            break
        before = now
    del company.part
    check(not wrong, f"killed {KILLS} times while saving: {cut} steps not done at all, {whole} whole (a save takes {max(took):.2f} s here)", wrong)
    check(cut and whole, "the kills came before and after the save", (cut, whole))
    press(company, with_work(company)[0])
    with contextlib.redirect_stdout(io.StringIO()) as out:
        good = company.check()
    check(good, "work goes on, and every rule of the company holds", out.getvalue())


def main():
    engine = Path(sys.argv[1]).resolve()
    (DATA / "tmp").mkdir(exist_ok=True)
    home, began = Path(tempfile.mkdtemp(prefix="cascade_today_", dir=DATA / "tmp")), time.time()
    try:
        with contextlib.redirect_stdout(io.StringIO()):
            today.new_copy(engine, home / "fresh")
        for part in (work, refuse, door, killed):
            shutil.copytree(home / "fresh", home / part.__name__)
            part(today.Company(engine, home / part.__name__))
    finally:
        shutil.rmtree(home, ignore_errors=True)
    print(f"{'ALL PASS' if not failures else f'{failures} FAILED'} in {time.time() - began:.0f} s")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
