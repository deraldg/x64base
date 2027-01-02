#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: checks
# layer: test
# owns: what an audit log must make true: sign-ins, refusals, old and new values, papers as issued, rows nobody can change
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/checks/audit_log_arms.py --exe <dottalkpp>
"""
The tests of the audit log, written before the log (step 1 of docs/maintenance/X64_AUDIT_LOG_V1.md).

    python tools/checks/audit_log_arms.py --exe <dottalkpp> [--sqld <x64base_sqld>] [--bbsd <dottalk_bbsd>] [--step 1|2|3|4|5|6]
    python tools/checks/audit_log_arms.py --self-test       can each test of the log turn green, and red again?

Each arm does one thing for real, checks that it happened, and then looks for what the log should say
about it. An arm whose own action failed has NO VERDICT: it says nothing about the log.

GREEN and GREEN_STEPS hold the arms that pass today: those of steps 1 and 2.
They work in both directions: an arm that turns green and is not in them fails the run as much as one
that turns red. The pull request that builds a step adds its arms.

Everything is in a temporary folder of its own: the tables, the member list and the passwords, which are
drawn for each run. The house's member list and tables are never opened for writing.

NOT HERE: writes through ODBC and the SQL server, the two editors that need a terminal, retention
periods, legal holds and the list of what may be removed (step 4 brings their tests with their screens),
and a process killed in the middle (tools/checks/trigger_sessions.py, case crash, asks that for the same commit).

Exit 0 = as recorded, 1 = not, 2 = an arm had no verdict.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import secrets
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from fkey_two_sessions import DATA, ROOT, Session  # noqa: E402

LAYOUT = DATA / "schemas/audit"
GREEN = {"L1_layouts_can_be_made", "L2_three_countries_and_all_switched_off"}
GREEN_STEPS = {2}              # every arm of these

UTC = re.compile(r"\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z")
OWNER, WORKER, CLIENT = "member.derald", "member.ai.claude.cowork", "member.svc.auditarms"


class NoVerdict(RuntimeError):
    pass


# ---------------------------------------------------------------- what the log must say
# Rows are dictionaries with the names of the layout. These four are all that decides, so --self-test can turn each of them.
def event(rows, kind, result, **want) -> bool:
    return any(r["KIND"] == kind and r["RESULT"] == result and UTC.fullmatch(r["AT_UTC"]) and r["PROGRAM"] and r["OS_USER"] and r["HOST"]
               and all(v in r[k] for k, v in want.items()) for r in rows)


def same_value(a: str, b: str) -> bool:
    try:
        return float(a) == float(b)
    except ValueError:
        return a == b


def changes(rows, *want) -> bool:
    """want: (operation, key, field, old, new). Exactly these, in any order. "#" stands for a value that is hidden."""
    left = list(rows)
    for op, key, field, old, new in want:
        for r in left:
            hidden = old == "#"
            values = (r["OLD_STATE"], r["NEW_STATE"], r["OLD_VALUE"], r["NEW_VALUE"]) == ("H", "H", "", "") if hidden else same_value(r["OLD_VALUE"], old) and same_value(r["NEW_VALUE"], new)
            if (r["OP"], r["ROW_KEY"], r["FIELD_NAME"]) == (op, key, field) and values:
                left.remove(r)
                break
        else:
            return False
    return not left


def tied(events, rows, who) -> bool:
    """One commit is one event, and it says who."""
    ids = {r["EVENT_ID"] for r in rows}
    return bool(rows) and len(ids) == 1 and any(e["EVENT_ID"] in ids and e["KIND"] == "CHANGE" and e["MEMBER"] == who and UTC.fullmatch(e["AT_UTC"]) for e in events)


# ---------------------------------------------------------------- the engine
def columns(table: str) -> list[str]:
    return [f["name"] for f in json.loads((LAYOUT / f"{table}.schema.json").read_text(encoding="utf-8"))["fields"]]


def paths(folder: Path) -> list[str]:
    return [f"SET PATH {slot} {folder.as_posix()}" for slot in ("DBF", "INDEXES", "LMDB")]


def select(s: Session, sql: str) -> list[list[str]]:
    out = [re.sub(r"^(sql> |\. ?)+", "", line) for line in s.run("SQLSEL " + sql)]
    end = next((i for i, line in enumerate(out) if re.search(r"\d+ row\(s\) selected", line)), None)
    if end is None:
        raise NoVerdict(f"no answer to: {sql}\n" + "\n".join(out[-5:]))
    body = [line for line in out[:end] if line.strip() and not line.startswith(("SQLSEL:", "[INDEX TRACE]"))]
    return [["" if v.strip() == ".NULL." else v.strip() for v in re.split(r" \|(?: |$)", line)] for line in body[1:]]


class Run:
    def __init__(self, exe: str, sqld: str | None, bbsd: str | None, home: Path) -> None:
        self.exe, self.sqld, self.bbsd, self.home, self.open = exe, sqld, bbsd, home, []
        self.count = 0

    def session(self, *commands: str, env=None) -> Session:
        before = dict(os.environ)
        os.environ.update(env or {})
        try:
            s = Session(self.exe)
        finally:
            os.environ.clear()
            os.environ.update(before)
        self.open.append(s)
        s.run(*commands)
        return s

    def done(self) -> None:
        for s in self.open:
            if s.p.poll() is None:
                s.close()
        self.open.clear()

    def log(self, folder: Path, table: str) -> list[dict]:
        """The rows of one log table. No table means that nothing was logged."""
        if not (folder / f"{table}.dbf").is_file():
            return []
        s = self.session(*paths(folder), "SELECT 1", f"USE {table}")
        names = columns(table)
        rows = select(s, f"SELECT {', '.join(names)} FROM {table}")
        s.close()
        return [dict(zip(names, r)) for r in rows]

    def make(self, folder: Path, *tables: str) -> None:
        folder.mkdir(parents=True, exist_ok=True)
        s = self.session(*paths(folder))
        for t in tables:
            said = s.run(f"DDL CREATE DBF X64 {(folder / t).as_posix()}.dbf FROM {(LAYOUT / t).as_posix()}.schema.json")
            if not (folder / f"{t}.dbf").is_file():
                raise NoVerdict(f"{t} could not be made from its layout:\n" + "\n".join(said[-5:]))
        s.close()


# ---------------------------------------------------------------- step 1: the layouts
def step1(run: Run):
    folder = run.home / "layouts"

    def layouts():
        run.make(folder, "SYSEVENT", "SYSCHANGE", "SYSWATCH")
        s = run.session(*paths(folder))
        said = s.run(f"DDL CREATE DBF X64 {(folder / 'SYSKEEP').as_posix()}.dbf FROM {(LAYOUT / 'SYSKEEP').as_posix()}.schema.json SEED CSV {(LAYOUT / 'SYSKEEP').as_posix()}.csv")
        if not (folder / "SYSKEEP.dbf").is_file():
            raise NoVerdict("\n".join(said[-5:]))
        return True

    def countries():
        """Of several rules that fit, the longest counts, and 0 is without end. No rule is on before somebody approved it."""
        rows = run.log(folder, "SYSKEEP")
        longest = {(r["COUNTRY"], r["DOC_KIND"]): max(int(x["YEARS"]) or 999 for x in rows if (x["COUNTRY"], x["DOC_KIND"]) == (r["COUNTRY"], r["DOC_KIND"])) for r in rows}
        kinds = {k for _c, k in longest}
        return ({c for c, _k in longest} == {"US", "DE", "GB"} and all((c, k) in longest for c in ("US", "DE", "GB") for k in kinds)
                and [longest[c, "PAYROLL"] for c in ("US", "DE", "GB")] == [4, 6, 6] and longest["DE", "BOOKS"] == 10
                and all(r["ACTIVE"] == "F" and not r["APPROVED_BY"] and r["SOURCE_URL"].startswith("https://") and r["LAW"] and r["CHECKED"] for r in rows))

    yield "L1_layouts_can_be_made", layouts
    yield "L2_three_countries_and_all_switched_off", countries


# ---------------------------------------------------------------- step 2: sign-ins and refusals
def step2(run: Run):
    data = run.home / "house"
    data.mkdir()
    audit = data / "metadata/audit"
    words = {"OWN": secrets.token_urlsafe(12), "WRK": secrets.token_urlsafe(12), "BAD": secrets.token_urlsafe(12), "NEW": secrets.token_urlsafe(12)}
    env = {f"X64BASE_{k}": v for k, v in words.items()}

    def at_home(*commands):
        s = run.session(f"SET PATH DATA {data.as_posix()}", env=env)
        said = "\n".join(s.run("USER STORE"))
        if (data / "metadata/identity").as_posix() not in said.replace("\\", "/"):
            raise NoVerdict("the program did not go to the test's own member list, so it was asked nothing:\n" + said)
        for c, good in commands:
            said = "\n".join(s.run(c))
            if good not in said:
                raise NoVerdict(f"{c} did not say {good!r}:\n{said}")
        return s

    owner_in = (f"USER LOGIN {OWNER} FROM ENV X64BASE_OWN", f"logged in as {OWNER}")
    first = at_home(("USER STORE INIT", ""), (f"USER LOGIN {OWNER}", f"logged in as {OWNER}"), (f"USER PASSWD {OWNER} FROM ENV X64BASE_OWN", "password set"))
    first.close()

    def seen(before, kind, result, **want):
        return event(run.log(audit, "SYSEVENT")[before:], kind, result, **want)

    def many():
        return len(run.log(audit, "SYSEVENT"))

    def sign_in():
        n = many()
        at_home(owner_in).close()
        return seen(n, "SIGN_IN", "OK", MEMBER=OWNER)

    def wrong_password():
        n = many()
        at_home((f"USER LOGIN {OWNER} FROM ENV X64BASE_BAD", "authentication failed")).close()
        return seen(n, "SIGN_IN", "FAILED", MEMBER=OWNER)

    def unknown_name():
        n = many()
        at_home(("USER LOGIN member.nobody FROM ENV X64BASE_BAD", "unknown member")).close()
        return seen(n, "SIGN_IN", "FAILED", MEMBER="member.nobody")

    def sign_out():
        n = many()
        at_home(owner_in, ("USER LOGOUT", "logged out")).close()
        return seen(n, "SIGN_OUT", "OK", MEMBER=OWNER)

    def acting_as():
        n = many()
        at_home(owner_in, (f"USER AS {WORKER}", f"acting as {WORKER}")).close()
        return seen(n, "SIGN_IN", "OK", MEMBER=OWNER, ACTS_AS=WORKER)

    def refusal():
        n = many()
        at_home((f"USER GRANT git.push TO {WORKER}", "requires an authenticated owner")).close()
        return seen(n, "REFUSED", "REFUSED", TARGET=WORKER)

    def password_change():
        n = many()
        at_home(owner_in, (f"USER PASSWD {OWNER} FROM ENV X64BASE_NEW", "password set"), (f"USER PASSWD {OWNER} FROM ENV X64BASE_OWN", "password set")).close()
        return seen(n, "PASSWORD", "OK", MEMBER=OWNER, TARGET=OWNER)

    def right_given():
        n = many()
        at_home(owner_in, (f"USER GRANT git.push TO {WORKER} HOURS 1", "grant")).close()
        return seen(n, "ROLE", "OK", MEMBER=OWNER, TARGET=WORKER)

    def new_token(name):
        owner = at_home(owner_in)
        owner.run(f"USER ADD {CLIENT} SERVICE", f"USER GRANT data.sql.read TO {CLIENT}")
        said = "\n".join(owner.run(f"USER TOKEN {CLIENT} SHOW"))
        owner.close()
        token = next((w for w in re.findall(r"[A-Za-z0-9_\-]{24,}", said) if "." not in w and "member" not in w), None)
        if not token:
            raise NoVerdict("no token for the server's test member")
        words[name] = token
        return token

    @contextmanager
    def serving(command, port):
        """A server of ours for one connection, and never a house one: it has its own port and its own member list."""
        p = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            for _ in range(100):
                try:
                    c = socket.create_connection(("127.0.0.1", port), 10)
                    break
                except OSError:
                    time.sleep(0.1)
            else:
                raise NoVerdict("the server did not start")
            with c, c.makefile("rb") as answers:
                yield c, answers
        finally:
            p.terminate()
            p.wait(10)

    def free_port():
        with socket.socket() as free:
            free.bind(("127.0.0.1", 0))
            return free.getsockname()[1]

    def server(good, before_the_end=None):
        if not run.sqld:
            raise NoVerdict("name the SQL server with --sqld")
        dbf = run.home / "served"
        dbf.mkdir(exist_ok=True)
        token, port = new_token(f"SQL{good}"), free_port()
        config = run.home / "sqld.json"
        config.write_text(json.dumps({"listen": {"host": "127.0.0.1", "port": port}, "databases": {"test": dbf.as_posix()}, "access": "read_only", "data_root": data.as_posix(), "log": (run.home / "sqld.log").as_posix()}), encoding="utf-8")
        n = many()
        text = lambda t: struct.pack(">I", len(t.encode())) + t.encode()  # noqa: E731
        frame = lambda kind, body: kind + struct.pack(">I", len(body) + 4) + body  # noqa: E731
        with serving([run.sqld, "--config", str(config)], port) as (c, answers):
            def answer():
                head = answers.read(5)
                if len(head) < 5:
                    raise NoVerdict("the SQL server closed the connection early")
                answers.read(struct.unpack(">I", head[1:])[0] - 4)
                return head[:1]
            c.sendall(b"XWP\0" + struct.pack(">HH", 1, 0) + frame(b"H", struct.pack(">HH", 1, 0) + text("audit_log_arms") + text("1") + text("test") + struct.pack(">H", 0)))
            if (a := answer()) != b"w":
                raise NoVerdict(f"the SQL server answered {a!r} to the greeting")
            c.sendall(frame(b"A", text(CLIENT) + text(token if good else words["BAD"])))
            if (a := answer()) != (b"a" if good else b"e"):
                raise NoVerdict(f"the SQL server answered {a!r} to {'the right' if good else 'a wrong'} token")
            if before_the_end:
                before_the_end()
                c.shutdown(socket.SHUT_WR)
                answers.read()          # until the server closes: it has logged the end by then
                return True
        return seen(n, "SIGN_IN", "OK" if good else "FAILED", MEMBER=CLIENT, PROGRAM="x64base_sqld", ADDRESS="127.0.0.1")

    def board(good):
        if not run.bbsd:
            raise NoVerdict("name the BBS with --bbsd")
        token, port = new_token(f"BBS{good}"), free_port()
        subprocess.run([run.bbsd, "--data", data.as_posix(), "--init-store"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)
        n = many()
        with serving([run.bbsd, "--data", data.as_posix(), "--port", str(port)], port) as (c, answers):
            c.sendall(f"AUTH {CLIENT} {token if good else words['BAD']}\n".encode())
            said = answers.readline().decode().strip()
            if not said.startswith(f"OK {CLIENT}" if good else "ERR auth failed"):
                raise NoVerdict(f"the BBS answered {said!r}")
            c.sendall(b"QUIT\n")
            answers.read()          # until it closes: the row of the sign-out is written before that
        ok = seen(n, "SIGN_IN", "OK" if good else "FAILED", MEMBER=CLIENT, PROGRAM="dottalk_bbsd", ADDRESS="127.0.0.1")
        return ok and (not good or seen(n, "SIGN_OUT", "OK", MEMBER=CLIENT))

    def asking_is_not_refused():
        """USER ENFORCE only asks, and a right somebody already has is no change."""
        s = at_home(owner_in, ("USER ORG BACKFILL", "org"))
        before = many()
        s.run("USER ORG BACKFILL", "USER LOGOUT")
        said = "\n".join(s.run("USER ENFORCE git.push"))
        s.close()
        if "DENY" not in said:
            raise NoVerdict("USER ENFORCE did not say DENY:\n" + said)
        return [r["KIND"] for r in run.log(audit, "SYSEVENT")[before:]] == ["SIGN_OUT"]

    def all_at_once():
        """Eight programs sign in at the same time: every one has its row, and every row its own number."""
        n = many()
        programs = [at_home() for _ in range(8)]
        with ThreadPoolExecutor(8) as pool:
            said = list(pool.map(lambda s: "\n".join(s.run(owner_in[0])), programs))
        for s in programs:
            s.close()
        if not all(owner_in[1] in x for x in said):
            raise NoVerdict("not every program could sign in")
        rows = run.log(audit, "SYSEVENT")
        return len(rows) == n + 8 and len({r["EVENT_ID"] for r in rows}) == len(rows) and len({r["SESSION_ID"] for r in rows[n:]}) == 8

    def as_the_layout_says():
        """The engine makes SYSEVENT itself. It must be the table of the layout file."""
        folder = run.home / "by_layout"
        run.make(folder, "SYSEVENT")

        def shape(where):
            s = run.session(*paths(where), "USE SYSEVENT")
            said = s.run("STRUCT")
            s.close()
            names = [f["name"] for f in json.loads((LAYOUT / "SYSEVENT.schema.json").read_text(encoding="utf-8"))["fields"]]
            found = {w[1]: w[2:5] for w in map(str.split, said) if len(w) == 5 and w[1] in names}
            if list(found) != names:
                raise NoVerdict("STRUCT did not name the fields:\n" + "\n".join(said))
            return found
        return (audit / "SYSEVENT.dbf").is_file() and shape(audit) == shape(folder)

    @contextmanager
    def no_log():
        """A file where the log's folder should be: nothing can be written there, whoever runs this."""
        aside = audit.with_name("audit.aside")
        if audit.is_dir():
            audit.rename(aside)
        audit.parent.mkdir(parents=True, exist_ok=True)
        audit.write_text("a file where the folder should be", encoding="ascii")
        try:
            yield
        finally:
            audit.unlink()
            if aside.is_dir():
                aside.rename(audit)

    def no_log_still_lets_in():
        """Choice D: a log that cannot be written keeps nobody out, and says so."""
        with no_log():
            s = at_home()
            said = "\n".join(s.run(owner_in[0]))
            s.close()
        if owner_in[1] not in said:
            raise NoVerdict("the right password was refused:\n" + said)
        return "audit log" in said.lower()

    def no_log_told_by_any_command():
        """Not only USER is refused things. The command that lost its row is the one that says so, once."""
        s = at_home()
        with no_log():
            said = "\n".join(s.run("BANG echo audit_arm"))
            again = "\n".join(s.run("ECHO later"))
        s.close()
        if "audit_arm" in [line.strip() for line in said.splitlines()]:
            raise NoVerdict("the command was not refused:\n" + said)
        return "audit log" in said.lower() and "audit log" not in again.lower()

    def no_log_told_by_the_sql_server():
        """The log breaks while somebody is connected: the sign-out cannot be written, and the server's own log says so."""
        logged = run.home / "sqld.log"
        had = logged.read_text(encoding="utf-8").count("audit_log_fail") if logged.is_file() else 0
        with no_log():
            pass                    # the folder can be moved at all
        broken = no_log()
        try:
            server(True, before_the_end=broken.__enter__)
        finally:
            broken.__exit__(None, None, None)
        return logged.read_text(encoding="utf-8").count("audit_log_fail") == had + 1

    def no_secret():
        """Asked last. Without a log there is nothing to look through, so that is no pass."""
        if not run.log(audit, "SYSEVENT"):
            return False
        return not any(w.encode() in p.read_bytes() for p in audit.rglob("*") if p.is_file() for w in words.values())

    yield "E1_sign_in", sign_in
    yield "E2_wrong_password", wrong_password
    yield "E3_unknown_name", unknown_name
    yield "E4_sign_out", sign_out
    yield "E5_acting_as_somebody", acting_as
    yield "E6_refused_for_want_of_a_right", refusal
    yield "E7_password_changed", password_change
    yield "E8_right_given", right_given
    yield "E9_sql_server_sign_in", lambda: server(True)
    yield "E10_sql_server_wrong_token", lambda: server(False)
    yield "E11_bbs_sign_in_and_out", lambda: board(True)
    yield "E12_bbs_wrong_token", lambda: board(False)
    yield "E13_asking_is_not_refused", asking_is_not_refused
    yield "E14_eight_at_once", all_at_once
    yield "E15_made_as_the_layout_says", as_the_layout_says
    yield "E16_no_log_lets_in_with_a_warning", no_log_still_lets_in
    yield "E17_no_log_told_by_any_command", no_log_told_by_any_command
    yield "E18_no_log_told_by_the_sql_server", no_log_told_by_the_sql_server
    yield "E19_no_secret_in_the_log", no_secret


# ---------------------------------------------------------------- steps 3 and 4: Cascade
class Cascade:
    made = None

    def __init__(self, run: Run) -> None:
        sys.path.insert(0, str(ROOT / "gui/uidef"))
        import cascade_signed_in as desk
        self.desk, self.run, self.home = desk, run, run.home / "cascade"
        self.dbf = self.home / "data/dbf"
        self.dbf.mkdir(parents=True)
        os.environ["UIDEF_ENGINE"] = run.exe
        s = run.session(*(f"SET PATH {x} {self.dbf.as_posix()}" for x in ("DBF", "INDEXES", "TMP")), f"SET PATH LMDB {(self.home / 'data').as_posix()}")
        s.run("DOTSCRIPT systems/cascade_erp/v2/tables/cascade_v2_tables.dts", wait=180)
        s.close()

    @classmethod
    def of(cls, run: Run) -> "Cascade":
        if cls.made is None:
            cls.made = cls(run)
        return cls.made

    def press(self, form, **fields):
        import generate_modules as g
        known = {b[0]: "" for b in g.FORMS[form][5]}
        first, rest = self.desk.press(self.home, form, fields={**known, **self.desk.signed_in(self.home, form, fields)})
        if first != "OK":
            raise NoVerdict(f"Cascade's step {form} was not done: {first} {rest}")
        return rest

    def session(self, *tables):
        s = self.run.session(*paths(self.dbf), f"SET PATH LMDB {(self.home / 'data').as_posix()}")
        for n, t in enumerate(tables, 1):
            s.run(f"SELECT {n}", f"USE CASCADE_{t}")
        return s


def cascade_ready(run: Run) -> Cascade:
    for p in (ROOT / "tools/cascade_erp", DATA / "systems/cascade_erp/scripts"):
        if str(p) not in sys.path:
            sys.path.insert(0, str(p))
    return Cascade.of(run)


def step3(run: Run):
    def raise_pay():
        c = cascade_ready(run)
        s = c.session("Employees")
        was = select(s, "SELECT Hourly_Rate FROM CASCADE_Employees WHERE Employee_ID = 6")[0][0]
        s.close()
        n = len(run.log(c.dbf, "SYSCHANGE"))
        c.press("CHANGE", WHO=6, DAY="2026-03-22", RATE=38, BY=1)
        s = c.session("Employees")
        now = select(s, "SELECT Hourly_Rate FROM CASCADE_Employees WHERE Employee_ID = 6")[0][0]
        s.close()
        if same_value(was, now):
            raise NoVerdict(f"the pay is still {was}")
        rows = [r for r in run.log(c.dbf, "SYSCHANGE")[n:] if r["TABLE_NAME"].lower().endswith("employees") and r["FIELD_NAME"].lower() == "hourly_rate"]
        return changes([{**r, "FIELD_NAME": "PAY"} for r in rows], ("UPDATE", "6", "PAY", was, now)) and tied(run.log(c.dbf, "SYSEVENT"), rows, "member.derald")

    yield "C1_cascade_step_keeps_old_and_new_pay", raise_pay


def step4(run: Run):
    def invoice_as_sent():
        """An invoice is printed, the customer moves, and it is printed again."""
        c = cascade_ready(run)
        c.press("PRINT", INVOICE=1)
        paper = next((p for p in c.home.rglob("invoice-*.html")), None)
        if paper is None:
            raise NoVerdict("no invoice was printed")
        first = paper.read_bytes()
        paper.unlink()
        s = c.session("AR_Invoices", "Customers")
        who = select(s, "SELECT Customer_ID FROM CASCADE_AR_Invoices WHERE AR_Invoice_ID = 1")[0][0]
        s.run(f"SQLSEL UPDATE CASCADE_Customers SET Address = '1 Moved Street' WHERE Customer_ID = {who}")
        moved = select(s, f"SELECT Address FROM CASCADE_Customers WHERE Customer_ID = {who}")[0][0]
        s.close()
        if moved != "1 Moved Street":
            raise NoVerdict("the customer did not move")
        c.press("PRINT", INVOICE=1)
        again = next(c.home.rglob("invoice-*.html"), None)
        if again is None:
            raise NoVerdict("the invoice was not printed again")
        return again.read_bytes() == first

    yield "K1_invoice_printed_again_is_the_one_sent", invoice_as_sent


# ---------------------------------------------------------------- step 5: rows nobody can change, and the seal
def step5(run: Run):
    def fresh(name):
        folder = run.home / f"s5_{name}"
        run.make(folder, "SYSEVENT", "SYSCHANGE", "SYSWATCH")
        s = run.session(*paths(folder), "SELECT 1", "USE SYSEVENT")
        for i in range(1, 4):
            s.run(f"SQLSEL INSERT INTO SYSEVENT (AT_UTC, KIND, RESULT, MEMBER, NOTE) VALUES ('2027-01-02T04:53:4{i}.000Z', 'SIGN_IN', 'OK', '{OWNER}', 'row {i}')")
        if len(select(s, "SELECT NOTE FROM SYSEVENT")) != 3:
            raise NoVerdict("the log's own rows could not be added")
        return folder, s

    def kept(name, *commands):
        def arm():
            _folder, s = fresh(name)
            s.run(*commands)
            s.run("SELECT 1", "USE SYSEVENT")
            return [r[0] for r in select(s, "SELECT NOTE FROM SYSEVENT ORDER BY EVENT_ID")] == ["row 1", "row 2", "row 3"]
        return arm

    def seal(name, harm):
        """AUDIT SEAL closes what is there. AUDIT CHECK must say it is unchanged, and after harm that it is not."""
        def arm():
            folder, s = fresh(name)
            s.run("AUDIT SEAL")
            s.run("SELECT 1", "USE")
            s.close()
            if harm:
                f = folder / "SYSEVENT.dbf"
                whole = f.read_bytes()
                f.write_bytes(whole.replace(b"row 2", b"row X", 1))
                if whole == f.read_bytes():
                    raise NoVerdict("the file was not changed")
            s = run.session(*paths(folder))
            said = "\n".join(s.run("AUDIT CHECK"))
            return ("AUDIT CHECK: CHANGED" if harm else "AUDIT CHECK: UNCHANGED") in said
        return arm

    yield "S1_replace_refused", kept("replace", "GO 2", 'REPLACE NOTE WITH "other"')
    yield "S2_delete_refused", kept("delete", "GO 2", "DELETE")
    yield "S3_sql_update_refused", kept("update", "SQLSEL UPDATE SYSEVENT SET NOTE = 'other' WHERE EVENT_ID = 2")
    yield "S4_sql_delete_refused", kept("sqldelete", "SQLSEL DELETE FROM SYSEVENT WHERE EVENT_ID = 2")
    yield "S5_zap_refused", kept("zap", "ZAP CONFIRM")
    yield "S6_buffered_change_refused", kept("buffer", "TABLE ON", "GO 2", 'REPLACE NOTE WITH "other"', "COMMIT", "ROLLBACK", "TABLE OFF")
    yield "S7_seal_says_unchanged", seal("sealed", False)
    yield "S8_seal_shows_a_change_on_disk", seal("harmed", True)


# ---------------------------------------------------------------- step 6: every way of writing
TABLE = "AUDT"
SHAPE = {"version": "1.0", "encoding": "UTF-8", "date_policy": "ISO", "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF", "name": TABLE, "table": TABLE, "primary_key": ["ID"],
         "fields": [{"name": "ID", "type": "N", "length": 6, "decimals": 0}, {"name": "NAME", "type": "C", "length": 12}, {"name": "PAY", "type": "N", "length": 8, "decimals": 2}, {"name": "CODEWORD", "type": "C", "length": 12}]}
START = "ID,NAME,PAY,CODEWORD\n1,ONE,10.00,alpha\n2,TWO,20.00,beta\n3,THREE,30.00,gamma\n"
ONE_MORE = "NAME,PAY,CODEWORD\nFOUR,40.00,delta\n"
NAME1 = ("UPDATE", "1", "NAME", "ONE", "UNO")
NEW4 = ("INSERT", "4", "", "", "")
GONE2 = [("DELETE", "2", "NAME", "TWO", ""), ("DELETE", "2", "PAY", "20.00", ""), ("DELETE", "2", "CODEWORD", "#", "#")]
# name: (what is typed, what must then be true in the table, what the log must say)
WRITES = {
    "sql_insert": ([f"SQLSEL INSERT INTO {TABLE} (NAME, PAY) VALUES ('FOUR', 40)"], "RECCOUNT() = 4", [NEW4]),
    "sql_update": ([f"SQLSEL UPDATE {TABLE} SET NAME = 'UNO' WHERE ID = 1"], 'ALLTRIM(NAME) = "UNO"', [NAME1]),
    "sql_delete": ([f"SQLSEL DELETE FROM {TABLE} WHERE ID = 2", "GO 2"], "DELETED()", GONE2),
    "replace": (["GO 1", 'REPLACE NAME WITH "UNO"'], 'ALLTRIM(NAME) = "UNO"', [NAME1]),
    "calcwrite": (["GO 1", 'CALCWRITE NAME = "UNO"'], 'ALLTRIM(NAME) = "UNO"', [NAME1]),
    "multirep": (["GO 1", 'MULTIREP NAME WITH "UNO", PAY WITH 11'], "PAY = 11", [NAME1, ("UPDATE", "1", "PAY", "10.00", "11.00")]),
    "replace_all": (["REPLACE ALL PAY WITH 50", "GO 3"], "PAY = 50", [("UPDATE", str(i), "PAY", f"{i}0.00", "50.00") for i in (1, 2, 3)]),
    "append": (["APPEND BLANK"], "RECCOUNT() = 4", [NEW4]),
    "insert": (['INSERT (NAME,PAY) VALUES ("FOUR",40)'], "RECCOUNT() = 4", [NEW4]),
    "update": (['UPDATE SET NAME="UNO" WHERE ID = 1', "GO 1"], 'ALLTRIM(NAME) = "UNO"', [NAME1]),
    "sqlerase": ([f"SQLERASE FROM {TABLE} WHERE ID = 2", "GO 2"], "DELETED()", GONE2),
    "delete": (["GO 2", "DELETE"], "DELETED()", GONE2),
    "recall": (["GO 2", "DELETE", "RECALL"], ".NOT. DELETED()", [*GONE2, ("RECALL", "2", "", "", "")]),
    "import": (["IMPORT {here}/more.csv"], "RECCOUNT() = 4", [NEW4]),
    "importsql": ([f"IMPORTSQL FILE {{here}}/more.csv TO {TABLE} DELIM COMMA"], "RECCOUNT() = 4", [NEW4]),
    "buffered": (["TABLE ON", "GO 1", 'REPLACE NAME WITH "UNO"', "COMMIT", "TABLE OFF", "GO 1"], 'ALLTRIM(NAME) = "UNO"', [NAME1]),
}


def step6(run: Run):
    def fresh(name, *watch):
        folder = run.home / f"s6_{name}"
        run.make(folder, "SYSEVENT", "SYSCHANGE", "SYSWATCH")
        (folder / "start.csv").write_text(START, encoding="ascii")
        (folder / "more.csv").write_text(ONE_MORE, encoding="ascii")
        (folder / "shape.json").write_text(json.dumps(SHAPE), encoding="ascii")
        here = folder.as_posix()
        s = run.session(*paths(folder), f"DDL CREATE DBF X64 {here}/{TABLE}.dbf FROM {here}/shape.json SEED CSV {here}/start.csv", "SELECT 1", f"USE {TABLE}")
        if len(select(s, f"SELECT ID FROM {TABLE}")) != 3:
            raise NoVerdict("the test table was not made")
        s.run(*(watch or (f"AUDIT WATCH {TABLE}", f"AUDIT WATCH {TABLE} FIELD CODEWORD HIDDEN")), "SELECT 1", "GO 1")
        return folder, s

    def holds(s, condition):
        said = s.run(f'? "ASK:" + ({condition})')
        if not any(line.endswith("ASK:.T.") for line in said):
            raise NoVerdict(f"{condition} is not true after the write:\n" + "\n".join(said[-5:]))

    def writes(name):
        typed, true, want = WRITES[name]

        def arm():
            folder, s = fresh(name)
            s.run(*(t.replace("{here}", folder.as_posix()) for t in typed))
            holds(s, true)
            s.close()
            return changes(run.log(folder, "SYSCHANGE"), *want)
        return arm

    def nothing_when_undone():
        folder, s = fresh("undone")
        s.run("SET MODE SQL", "SQLSEL BEGIN TRANSACTION", f"SQLSEL UPDATE {TABLE} SET NAME = 'NO' WHERE ID = 1", "SQLSEL ROLLBACK",
              "SQLSEL BEGIN TRANSACTION", f"SQLSEL UPDATE {TABLE} SET NAME = 'UNO' WHERE ID = 1", f"SQLSEL UPDATE {TABLE} SET PAY = 21 WHERE ID = 2", "SQLSEL COMMIT", "SET MODE NATIVE", "GO 2")
        holds(s, "PAY = 21")
        s.close()
        rows = run.log(folder, "SYSCHANGE")
        return changes(rows, NAME1, ("UPDATE", "2", "PAY", "20.00", "21.00")) and len({r["EVENT_ID"] for r in rows}) == 1

    def same_value_is_no_change():
        folder, s = fresh("same")
        s.run(f"SQLSEL UPDATE {TABLE} SET NAME = 'UNO', PAY = 10 WHERE ID = 1", "GO 1")
        holds(s, 'ALLTRIM(NAME) = "UNO"')
        s.close()
        return changes(run.log(folder, "SYSCHANGE"), NAME1)

    def hidden_field():
        folder, s = fresh("hidden")
        s.run(f"SQLSEL UPDATE {TABLE} SET CODEWORD = 'omega' WHERE ID = 1", "GO 1")
        holds(s, 'ALLTRIM(CODEWORD) = "omega"')
        s.close()
        rows = run.log(folder, "SYSCHANGE")
        return changes(rows, ("UPDATE", "1", "CODEWORD", "#", "#")) and not any(w in p.read_bytes() for p in folder.glob("SYS*") if p.is_file() for w in (b"alpha", b"omega"))

    def says_who():
        """Nobody is signed in here, and that is what the log must say, with the computer's own account."""
        folder, s = fresh("who")
        s.run(f"SQLSEL UPDATE {TABLE} SET NAME = 'UNO' WHERE ID = 1", "GO 1")
        holds(s, 'ALLTRIM(NAME) = "UNO"')
        s.close()
        rows, events = run.log(folder, "SYSCHANGE"), run.log(folder, "SYSEVENT")
        return tied(events, rows, "") and event(events, "CHANGE", "OK")

    def refused_without_a_log():
        """Choice C: no log, no change. Here the change log is gone, and the list of what is watched is not."""
        folder, s = fresh("nolog")
        for f in folder.glob("SYSCHANGE.*"):
            f.unlink()
        s.run(f"SQLSEL UPDATE {TABLE} SET NAME = 'UNO' WHERE ID = 1", "GO 1")
        name = select(s, f"SELECT NAME FROM {TABLE} WHERE ID = 1")[0][0]
        if name not in ("ONE", "UNO"):
            raise NoVerdict(f"the name is {name!r}")
        return name == "ONE"

    for n, name in enumerate(WRITES, 1):
        yield f"W{n}_{name}", writes(name)
    yield "W17_undone_leaves_nothing_and_a_commit_is_one_event", nothing_when_undone
    yield "W18_the_same_value_is_no_change", same_value_is_no_change
    yield "W19_hidden_field_is_logged_without_its_value", hidden_field
    yield "W20_the_log_says_who", says_who
    yield "W21_no_log_no_change", refused_without_a_log


STEPS = {1: step1, 2: step2, 3: step3, 4: step4, 5: step5, 6: step6}


# ---------------------------------------------------------------- can a test turn?
def self_test() -> int:
    bad = []

    def check(what, got, want):
        if got is not want:
            bad.append(what)
    good = dict.fromkeys(columns("SYSEVENT"), "") | dict(EVENT_ID="7", AT_UTC="2027-01-02T04:53:48.123Z", KIND="SIGN_IN", RESULT="OK", MEMBER=OWNER, OS_USER="u", HOST="h", PROGRAM="dottalkpp")
    check("a right event", event([good], "SIGN_IN", "OK", MEMBER=OWNER), True)
    check("no event", event([], "SIGN_IN", "OK"), False)
    for k, v in dict(KIND="SIGN_OUT", RESULT="FAILED", AT_UTC="2027-01-01 20:53:48", OS_USER="", HOST="", PROGRAM="", MEMBER="member.other").items():
        check(f"an event with a wrong {k}", event([good | {k: v}], "SIGN_IN", "OK", MEMBER=OWNER), False)

    def row(op, key, field, old, new):
        hidden = old == "#"
        return dict.fromkeys(columns("SYSCHANGE"), "") | dict(EVENT_ID="7", OP=op, ROW_KEY=key, FIELD_NAME=field, OLD_VALUE="" if hidden else old, NEW_VALUE="" if hidden else new, OLD_STATE="H" if hidden else "V", NEW_STATE="H" if hidden else "V")
    for name, (_typed, _true, want) in WRITES.items():
        rows = [row(*w) for w in want]
        check(f"{name}, logged", changes(rows, *want), True)
        check(f"{name}, not logged", changes([], *want), False)
        check(f"{name}, logged twice", changes([*rows, rows[0]], *want), False)
        check(f"{name}, one missing", changes(rows[1:], *want), False)
        check(f"{name}, another record", changes([rows[0] | {"ROW_KEY": "9"}, *rows[1:]], *want), False)
    check("a wrong old value", changes([row("UPDATE", "1", "NAME", "ONCE", "UNO")], NAME1), False)
    check("a hidden value that is shown", changes([row(*GONE2[2]) | {"OLD_VALUE": "beta"}], GONE2[2]), False)
    change = good | dict(KIND="CHANGE")
    check("tied", tied([change], [row(*NAME1)], OWNER), True)
    check("tied to nobody", tied([change], [row(*NAME1)], ""), False)
    check("two events", tied([change], [row(*NAME1), row(*NAME1) | {"EVENT_ID": "8"}], OWNER), False)
    print("AUDIT_LOG_ARMS self-test: " + ("PASS" if not bad else "FAIL -- " + "; ".join(bad)))
    return 1 if bad else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument("--exe", help="the dottalkpp to test")
    ap.add_argument("--sqld", help="the x64base_sqld to test; without it its three arms have no verdict")
    ap.add_argument("--bbsd", help="the dottalk_bbsd to test; without it its two arms have no verdict")
    ap.add_argument("--step", type=int, choices=tuple(STEPS), action="append", help="only this step (may repeat)")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if not a.exe:
        ap.error("--exe is needed")

    code = green = count = 0
    home = Path(tempfile.mkdtemp(prefix="auditarms_"))
    run = Run(str(Path(a.exe).resolve()), a.sqld and str(Path(a.sqld).resolve()), a.bbsd and str(Path(a.bbsd).resolve()), home)
    try:
        for step in a.step or STEPS:
            print(f"step {step}")
            for name, arm in STEPS[step](run):
                count += 1
                try:
                    got = bool(arm())
                    green += got
                    right = got == (name in GREEN or step in GREEN_STEPS)
                    print(f"  {name}: {'logged' if got else 'missing'}{'' if right else ' -- NOT AS RECORDED'}")
                    code = max(code, 0 if right else 1)
                except (NoVerdict, RuntimeError, OSError) as e:
                    print(f"  {name}: NO VERDICT -- {e}")
                    code = 2
                finally:
                    run.done()
    finally:
        run.done()
        shutil.rmtree(home, ignore_errors=True)
    print(f"AUDIT_LOG_ARMS: {('PASS', 'FAIL', 'NO VERDICT')[code]} -- {green} of {count} arms green")
    return code


if __name__ == "__main__":
    sys.exit(main())
