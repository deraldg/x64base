#!/usr/bin/env python3
"""Cascade's work of today: a page with what is to be done, and a button that does each thing in the x64base tables and posts it in the ledger.

    python -I cascade_today.py --new      make a fresh practice copy of the company, in today/data, as it stood on the morning of December 9, 2026
    python -I cascade_today.py            open the page: http://127.0.0.1:3041
    python -I cascade_today.py --check    ask the tables if everything still adds up. Add --ledger for GLCHECK() too, which takes minutes
    python -I cascade_today.py --record FILE   play today through in a copy, and write the page with the answers in it as one HTML file to send to someone
    add --engine <dottalkpp> to name the program that reads and writes the tables; without it, the one datarun.ps1 put in dottalkpp/bin
    add --port <number> for another address, --no-browser to open nothing

The company and its year are made up (year/README.md). Everything is written in today/data; V1, V2 and year/data are never touched. Only this computer can open the page.

HOW A BUTTON WRITES. cascade_desk.py works out the step, and the worker has seen it. Then one dottalkpp program locks the tables, looks that nothing changed
since, puts the changes in its buffers, and calls GLPOST (cascade_erp_gl.dts). GLPOST checks the entry and the period, and its GROUPCOMMIT saves the
papers, the shelf and the ledger as one group. If anything is refused, all of it is dropped. Afterwards the rows are read again and compared.
Status: review-needed.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import shutil
import sys
import tempfile
import threading
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parents[2]), str(Path(__file__).resolve().parent)]
import cascade_desk as rules  # noqa: E402
import cascade_year as year  # noqa: E402
from company_kit import Problem  # noqa: E402
from company_kit import screens as kit  # noqa: E402
from company_kit.app_desk import AppEngine, OneAtATime  # noqa: E402
from company_kit.live import KINDS, AppTables  # noqa: E402
from company_kit.steps import Refused  # noqa: E402
from company_kit.workdays import Calendar  # noqa: E402

HOME, SCREENS = year.BUNDLE / "today" / "data", year.BUNDLE / "screens"
FIRST = dt.date(2026, 12, 9)                # a day with some of every kind of work. The year before it is cascade_year_rules.py's
CAL = Calendar(dt.date(2026, 1, 1), dt.date(2027, 1, 31))
DAY_MARK = "day.txt"
ALSO = ("Status_Log", "Inventory_Movements")      # written by a step, and not read for the list
# What must hold after any number of steps, and is not in cascade_year.CHECKS. Each question finds what is wrong.
ACCOUNTS = {
    "account 1100 is what customers owe": (2, 1, ("SELECT SUM(Total_Amount) AS V FROM CASCADE_AR_Invoices", 1), ("SELECT SUM(Amount) AS V FROM CASCADE_AR_Payments", -1)),
    "account 1200 is the stock at standard cost": (3, 1, ("SELECT SUM(s.Qty_OnHand * i.Standard_Cost) AS V FROM CASCADE_Stock_Levels s JOIN CASCADE_Items i ON i.Item_ID = s.Item_ID", 1)),
    "account 1300 is the parts in unfinished work orders": (4, 1, ("SELECT SUM(m.Qty_Issued * i.Standard_Cost) AS V FROM CASCADE_WO_Materials m JOIN CASCADE_Items i ON i.Item_ID = m.Item_ID JOIN CASCADE_Work_Orders w ON w.WO_ID = m.WO_ID WHERE w.Status <> 'COMPLETED'", 1)),
    "account 2000 is what was accepted and not paid": (6, -1, ("SELECT SUM(r.Qty_Accepted * p.Unit_Price) AS V FROM CASCADE_Receiving r JOIN CASCADE_PO_Lines p ON p.POLine_ID = r.POLine_ID", 1), ("SELECT SUM(Amount) AS V FROM CASCADE_AP_Payments", -1)),
    "account 4000 is what was invoiced": (8, -1, ("SELECT SUM(Total_Amount) AS V FROM CASCADE_AR_Invoices", 1)),
}


def text(v):
    """A value as DotScript writes it. Nothing a worker types as text gets here: the only text is a choice from a list."""
    if isinstance(v, str):
        if '"' in v or "\n" in v or "$" in v:
            raise Refused(f"{v}: this text cannot be stored")
        return f'"{v}"'
    return repr(int(v)) if v == int(v) else repr(round(v, 6))


def holds(field, v):
    """True in DotScript when the field of the row it stands on has this value. An empty number is 0 there."""
    return f"ALLTRIM({field}) = {text(v or '')}" if isinstance(v, str) else f"{field} = {text(v or 0)}"


def script(step, day, lasts):
    """A step as DotScript, in three parts: put it in the buffers, save it, and let go of the tables. lasts: the key of the last row of each
    table that gets new rows, which the keys in the step were counted from. The first part also says how many fields it must have stored."""
    tables = sorted({t for t, *_ in step.sets} | {t for t, _row in step.new})
    put = ["DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "VAR opened = GLOPEN()", 'VAR why = ""', 'VAR said = ""',
           'IF $opened <> "OPEN"', '  VAR why = $opened', 'ENDIF', *(f"USE CASCADE_{t} IN FREE" for t in tables), "VAR g = ERROR_GEN()"]
    for t in tables:
        put += [f"SELECT CASCADE_{t}", "LOCK TABLE", "TABLE BUFFER ON PERSISTENT"]
    put += ["IF ERROR_GEN() > $g", '  VAR why = "REFUSED: another program is using the tables; try again"', "ENDIF"]
    bad = lambda test, why: [f"IF NOT ({test})", f'  VAR why = "REFUSED: {why}"', "ENDIF"]  # noqa: E731
    for t, last in lasts.items():
        put += [f"SELECT CASCADE_{t}", "GO BOTTOM", *bad(f"{KEYS[t]} = {last}", "somebody else did something in between; look again")]
    fields = 0
    for t, key, n, changes in step.sets:
        if changes:
            put += [f"SELECT CASCADE_{t}", f"LOCATE FOR {key} = {n}", *bad(" AND ".join(["FOUND()", *(holds(f, "" if was is None and isinstance(now, str) else was) for f, (was, now) in changes.items())]),
                    "somebody else changed this in between; look again"), *(f"REPLACE {f} WITH {text(now)}" for f, (_was, now) in changes.items())]
            fields += len(changes)
    for t, row in step.new:
        put += [f"SELECT CASCADE_{t}", "APPEND", *(f"REPLACE {f} WITH {text(v)}" for f, v in row.items()), *bad(" AND ".join(holds(f, v) for f, v in row.items()), "a value did not store; nothing was saved")]
        fields += len(row)
    save = ["GROUPCOMMIT", 'VAR said = "SAVED"']
    if step.entry:
        module, ref, about, lines = step.entry
        side = lambda way: ", ".join(text(max(way * c, 0) / 100) for _a, c in lines)  # noqa: E731
        save = [f"VAR a = {{{', '.join(str(a) for a, _c in lines)}}}", f"VAR d = {{{side(1)}}}", f"VAR c = {{{side(-1)}}}", f'VAR said = GLPOST("{day}", "{module}", "{ref}", "{about}", $a, $d, $c, {len(lines)})']
    free = [x for t in tables for x in (f"SELECT CASCADE_{t}", "ROLLBACK", "TABLE OFF", "UNLOCK ALL")]      # whatever still waits is dropped. After a commit nothing does
    return put, fields, save, free


KEYS = {**rules.KEY, "Status_Log": "Log_ID", "Inventory_Movements": "Movement_ID"}


class Tables(AppTables):
    """The copy's tables, for one look. An empty number comes back as empty text, and means there is none."""

    def value(self, column, kinds, text):
        return None if text == "" else super().value(column, kinds, text)

    def all(self, t):
        return [{k: kit.num(v) if isinstance(v, float) else v for k, v in r.items()} for r in self.rows(f"SELECT * FROM CASCADE_{t}")]


class Company:
    """The practice copy, its day, and the two things that are done with it: read and write."""

    def __init__(self, engine, home=HOME):
        self.engine, self.home = Path(engine).resolve(), Path(home).resolve()
        if not self.engine.is_file():
            raise Problem(f"there is no program at {engine}. On Windows datarun.ps1 puts it there; or name one with --engine")
        if not (self.home / DAY_MARK).is_file():
            raise Problem("there is no practice copy yet. Make one: python -I cascade_today.py --new")
        self.lock = threading.Lock()

    @property
    def today(self):
        return dt.date.fromisoformat((self.home / DAY_MARK).read_text(encoding="ascii").strip())

    def ask(self, tables, make):
        """make: from the open tables to what you want to know of them."""
        source = Tables(self.engine, self.home, year.definitions(tables))
        try:
            return make(source)
        except Problem as e:
            if "table locked" in str(e):
                raise Refused("Another program is using the tables. Try again in a moment") from None
            raise
        finally:
            source.close()

    def rows(self, tables):
        return self.ask(tables, lambda source: {t: source.all(t) for t in tables})

    def desk(self):
        return rules.Desk(self.rows(rules.READS), self.today, CAL)

    def last(self, tables):
        """The key of the last row of each of these tables."""
        return self.ask(tables, lambda source: {t: int(source.rows(f"SELECT MAX({KEYS[t]}) AS N FROM CASCADE_{t}")[0]["N"]) for t in tables}) if tables else {}

    def program(self):
        """One dottalkpp program with no table open, until it is closed."""
        ours = AppEngine({}, kit.DATA, self.engine, self.home / "dbf", self.home / "lmdb", only_try=False)
        ours.run(["SET MODE NATIVE", f"SET PATH SCHEMAS {self.home / 'dbf'}"], None)
        return ours

    def part(self, program, lines):
        """Lines that belong together go in a file: an IF may not be typed line by line."""
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "part.dts"
            path.write_text("\n".join(lines) + "\n", encoding="utf-8")
            return program.run([f"DOTSCRIPT {path}"], None)

    def do(self, task_id, answers, seal):
        """Writes one step. Returns what GLPOST said."""
        with self.lock, OneAtATime(self.home):
            step = self.desk().step(task_id, answers)
            if step.seal() != seal:
                raise Refused("Something changed since you looked. Look again before you press the button")
            lasts = self.last(sorted({t for t, _row in step.new}))
            put, fields, save, free = script(step, self.today.isoformat(), lasts)
            program, said = self.program(), ""
            tell = lambda name: [f'? "==said==" + ${name}']  # noqa: E731
            word = lambda out: next((x.partition("==said==")[2].strip() for x in reversed(out) if "==said==" in x), None)  # noqa: E731
            try:
                out = self.part(program, [*put, *tell("why")])
                why = word(out)
                if why == "" and sum("REPLACE: buffered field" in x for x in out) != fields:
                    why = "REFUSED: a value did not store; nothing was saved"
                if why == "":
                    out = self.part(program, [*save, *tell("said")])
                    said = word(out)
                self.part(program, free)
            finally:
                program.close()
            if why is None:
                raise RuntimeError("The program did not answer, and nothing was saved:\n" + "\n".join(out[-8:]))
            if (why or said or "").startswith("REFUSED"):
                no = (why or said).partition(":")[2].strip()
                raise Refused(no[:1].upper() + no[1:])
            stored = self.stored(step, lasts)
            if not said or not stored:
                raise RuntimeError("The program did not confirm this step, and " + ("the tables have it" if stored else "the tables do not have all of it. Run --check") + ":\n" + "\n".join(out[-8:]))
            return said

    def stored(self, step, lasts):
        """Every new row and every changed field, read from the tables again."""
        tables = sorted({t for t, *_ in step.sets} | set(lasts))
        T, counted = self.rows(tables), dict(lasts)
        rows = {t: {r[KEYS[t]]: r for r in T[t]} for t in tables}
        same = lambda a, b: (a or "") == (b or "") if isinstance(b, str) else abs((a or 0) - (b or 0)) < .000001  # noqa: E731
        good = all(same(rows[t][n][f], now) for t, _key, n, fields in step.sets for f, (_was, now) in fields.items())
        for t, row in step.new:
            counted[t] += 1
            good = good and counted[t] in rows[t] and all(same(rows[t][counted[t]][f], v) for f, v in row.items())
        return good

    def next_day(self):
        with self.lock, OneAtATime(self.home):
            day = CAL.add(self.today, 1)
            if day > year.rules.LAST:
                raise Refused("The made-up company has no accounting periods after December 31. Start again with --new")
            (self.home / DAY_MARK).write_text(f"{day}\n", encoding="ascii")

    def check(self, ledger=False):
        """Asks x64base everything that must be true. True when all of it is."""
        names = [p.stem[8:] for p in (self.home / "dbf").glob("CASCADE_*.dbf")]
        ours = Tables(self.engine, self.home, year.definitions(sorted(names)))
        try:
            good = [year.say(name, not (wrong := ours.rows(sql)), str(wrong[:3])) for name, sql in year.CHECKS.items()]
            for name, (account, sign, *parts) in ACCOUNTS.items():
                one = lambda sql: float(ours.rows(sql)[0]["V"] or 0)  # noqa: E731
                book, paper = sign * one(f"SELECT SUM(Debit) - SUM(Credit) AS V FROM CASCADE_GL_Journal WHERE Account_ID = {account}"), sum(k * one(sql) for sql, k in parts)
                good.append(year.say(name, abs(book - paper) < .005, f"{book:.2f} and {paper:.2f}"))
            rows = {t: ours.all(t) for t in ("Status_Log", "Sales_Orders", "Work_Orders", "Purchase_Orders")}
        finally:
            ours.close()
        last = {(r["Paper"], r["Paper_ID"]): r["Status"] for r in sorted(rows["Status_Log"], key=lambda r: r["Log_ID"])}
        off = [(paper, r[key]) for t, paper, key in (("Sales_Orders", "SO", "SO_ID"), ("Work_Orders", "WO", "WO_ID"), ("Purchase_Orders", "PO", "PO_ID")) for r in rows[t] if last[paper, r[key]] != r["Status"]]
        good.append(year.say("the last dated status is the status on the paper", not off, str(off[:3])))
        if ledger:
            program = self.program()
            out = self.part(program, ["DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", "VAR r = GLCHECK()", "? $r"])
            program.close()
            said = [x for x in out if "OK:" in x or "PROBLEMS:" in x or "GLCHECK:" in x]
            good.append(year.say("GLCHECK()", bool(said) and "OK:" in said[-1], "; ".join(said[-3:]) or "no answer"))
        print(f"{good.count(True)} of {len(good)} checks hold")
        return all(good)


# ------------------------------------------------------------------ what the page is given
def page_data(desk):
    """The day as the page shows it: the tasks, what was posted today, and the money that waits."""
    T = desk.T
    done = [dict(entry=e["Entry_ID"], about=e["Description"], ref=e["Source_Ref"], amount=e["Total"]) for e in T["GL_Entries"] if e["Entry_Date"] == desk.day]
    owed = lambda table: sum(rules.cents(r["Total_Amount"]) - rules.cents(r["Amount_Paid"]) for r in T[table]) / 100  # noqa: E731
    return dict(day=desk.day, last=desk.day >= "2026-12-31", tasks=[dict(t, amount=t["amount"] / 100) for t in desk.tasks], done=done[::-1], owed=owed("AR_Invoices"), owing=owed("AP_Invoices"))


def preview(desk, task_id, answers):
    s = desk.step(task_id, answers)
    return dict(title=s.title, papers=s.papers, shelf=s.shelf, ledger=s.lines(desk.by["GL_Accounts"]), ref=s.entry[1] if s.entry else None, seal=s.seal())


def server(company, port):
    files = {"/": SCREENS / "today.html", **{f"/{n}": SCREENS / n for n in ("today.js", "today.css", "screens.css")}}

    class Page(BaseHTTPRequestHandler):
        def ours(self):
            # only this computer's own names, and only from a page of ours: another site could otherwise press a button here
            names = [f"{h}:{self.server.server_port}" for h in ("127.0.0.1", "localhost")]
            return self.headers.get("Host", "") in names and self.headers.get("Origin", f"http://{names[0]}") in [f"http://{n}" for n in names]

        def do_GET(self):
            path = self.path.partition("?")[0]
            if not self.ours():
                return self.answer(403, "text/plain", b"This page is for this computer only.")
            if path == "/today":
                return self.tell(lambda: page_data(company.desk()))
            if path in files:
                return self.answer(200, KINDS[files[path].suffix], files[path].read_bytes())
            return self.answer(404, "text/plain", b"There is nothing here.")

        def do_POST(self):
            size = int(self.headers.get("Content-Length") or 0)
            if not self.ours() or self.headers.get("Content-Type") != "application/json" or size > 10000:
                return self.answer(403, "text/plain", b"This page is for this computer only.")
            try:
                asked = json.loads(self.rfile.read(size))
                task, answers, seal = str(asked.get("task")), dict(asked.get("answers") or {}), asked.get("seal")
            except (ValueError, TypeError, AttributeError):
                return self.answer(400, "text/plain", b"That is not a question this page asks.")
            if self.path == "/look":
                return self.tell(lambda: preview(company.desk(), task, answers))
            if self.path == "/do":
                return self.tell(lambda: dict(said=company.do(task, answers, seal), **page_data(company.desk())))
            if self.path == "/next":
                return self.tell(lambda: (company.next_day(), page_data(company.desk()))[1])
            return self.answer(404, "text/plain", b"There is nothing here.")

        def tell(self, make):
            try:
                code, body = 200, make()
            except Refused as no:
                code, body = 409, dict(no=str(no))
            except (Problem, RuntimeError, OSError, ValueError, LookupError) as e:
                print("WRONG:", e, file=sys.stderr, flush=True)
                code, body = 500, dict(no=f"Something went wrong: {e}")
            self.answer(code, "application/json", json.dumps(body).encode())

        def answer(self, code, kind, body):
            self.send_response(code)
            for k, v in {"Content-Type": kind, "Content-Length": len(body), "Cache-Control": "no-store", "X-Content-Type-Options": "nosniff", "X-Frame-Options": "DENY"}.items():
                self.send_header(k, str(v))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_):
            pass

    class Server(ThreadingHTTPServer):
        daemon_threads = True
        allow_reuse_address = os.name != "nt"       # on Windows it would let two programs share one port
    return Server(("127.0.0.1", port), Page)


def new_copy(engine, home=HOME):
    T = year.rules.Year(year.read_v1(), last=CAL.add(FIRST, -1)).run()
    year.fits(T)
    year.save(T, home, engine, tags=False)          # no index files: a step would leave them behind the tables
    year.engine_checks(engine, home, {t: len(rows) for t, rows in T.items()})
    (home / DAY_MARK).write_text(f"{FIRST}\n", encoding="ascii")
    print(f"the practice copy is ready; its day is {FIRST}")


def record(company, file):
    """Does everything on today's list in a copy of the copy, and writes the page with the answers in it, as one file to send to someone."""
    with tempfile.TemporaryDirectory(prefix="cascade_tape_", dir=company.home.parent) as folder:
        shutil.copytree(company.home, Path(folder) / "data")
        ours, steps = Company(company.engine, Path(folder) / "data"), {}
        desk = ours.desk()
        start, shelf = page_data(desk), {desk.item(i): r["Qty_OnHand"] for i, r in desk.shelf.items()}
        was = start
        while task := next((t for t in was["tasks"] if not t["wait"]), None):
            seen = preview(ours.desk(), task["id"], {})
            ours.do(task["id"], {}, seen["seal"])
            now = page_data(ours.desk())
            old, new = ({t["id"]: t for t in d["tasks"]} for d in (was, now))
            steps[task["id"]] = dict(look=seen, adds=[t for t in new.values() if old.get(t["id"]) != t], gone=[i for i in old if i not in new and i != task["id"]], entry=now["done"][0] if len(now["done"]) > len(was["done"]) else None,
                                     owed=round(now["owed"] - was["owed"], 2), owing=round(now["owing"] - was["owing"], 2))
            was = now
    tape = json.dumps(dict(start=start, shelf=shelf, first=max(s["entry"]["entry"] for s in steps.values() if s["entry"]) - sum(bool(s["entry"]) for s in steps.values()), steps=steps)).replace("</", "<\\/")
    read = lambda name: (SCREENS / name).read_text(encoding="utf-8")  # noqa: E731
    page = read("today.html")
    for name in ("screens.css", "today.css"):
        page = page.replace(f'<link rel="stylesheet" href="{name}">', f"<style>\n{read(name)}</style>")
    page = page.replace('<script src="today.js"></script>', f"<script>window.TAPE = {tape};</script>\n<script>\n{read('today.js')}</script>")
    Path(file).write_text(page, encoding="utf-8", newline="\n")
    print(f"wrote {file}: {len(steps)} jobs, {len(page) // 1024} KB")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--new", action="store_true")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--ledger", action="store_true")
    ap.add_argument("--record", metavar="FILE")
    ap.add_argument("--engine", type=Path, default=kit.STAGED)
    ap.add_argument("--port", type=int, default=3041)
    ap.add_argument("--no-browser", action="store_true")
    a = ap.parse_args()
    try:
        if a.new:
            if not a.engine.is_file():
                raise Problem(f"there is no program at {a.engine}. On Windows datarun.ps1 puts it there; or name one with --engine")
            new_copy(a.engine)
            return 0
        company = Company(a.engine)
        if a.check or a.ledger:
            return 0 if company.check(a.ledger) else 1
        if a.record:
            record(company, a.record)
            return 0
        try:
            page = server(company, a.port)
        except OSError as e:
            raise Problem(f"port {a.port} can't be used ({e.strerror}). Is the page open already? Another one: --port {a.port + 1}") from None
    except Problem as e:
        print("STOP:", e)
        return 1
    url = f"http://127.0.0.1:{page.server_port}/"
    print(f"{url}  Only this computer can open it. Ctrl+C stops it.", flush=True)
    if not a.no_browser:
        webbrowser.open(url)
    try:
        page.serve_forever()
    except KeyboardInterrupt:
        print("Stopped")
    finally:
        page.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
