#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: checks
# layer: test
# owns: triggers across processes: one defined elsewhere, a log table locked elsewhere, a crash after the commit marker
# project: project.x64base.runtime
# lane: AIF-087
# owner: member.derald
# status: candidate
"""
Triggers across processes (AIF-087 phase T0; plan
docs/maintenance/X64_TRIGGER_COMMAND_SCOPING_V1.md, section 3).

    python tools/checks/trigger_sessions.py --exe <dottalkpp> [--expect missing|enforced]

A script file runs in one process and cannot ask these, so REGRESSION RUN
TRIGGERS does not:

  fresh  Session A has the table open. Session B defines a trigger on it. A's
         next write must obey the trigger.
  lock   A trigger's log table is locked by session B. A's change must be
         refused, not made without its log row.
  crash  One statement changes many rows and logs each. The process is killed
         once the commit marker is in the journal and before the journal is
         gone. After the next open, every change must have its log row.

"missing" is right until the TRIGGER command exists: the write lands, no log row
is made. Each case checks first that its own setup worked: in "crash" the
changes must all be there after recovery, with or without triggers.
T2 turns fresh, T3 the other two; pass --case to ask for one of them.
Exit 0 = as expected, 1 = not, 2 = no verdict.

It builds TGO, TGP and TGL in dottalkpp/data/systems/trigger_fixture/dbf, erases
them at the end, and refuses to start if they are there already.
"""
from __future__ import annotations

import argparse
import re
import sys
import time
from pathlib import Path

from fkey_two_sessions import DATA, Session

FIX = "systems/trigger_fixture"
DBF = DATA / FIX / "dbf"
PATHS = [f"SET PATH {s} {FIX}/dbf" for s in ("DBF", "INDEXES", "LMDB")]
ROWS = 3000
TABLES = ("TGO", "TGP", "TGL")
ERASE = ["WORKSPACE CLOSE ALL", f"SET PATH DBF {FIX}/schemas", "ERASE SYSTRIGGER CONFIRM", *PATHS,
         *(f"ERASE {t} CONFIRM" for t in TABLES)]
LOG_TRIGGER = ("TRIGGER DEFINE TG_LOG ON TGP AFTER UPDATE OF V "
               "DO INSERT INTO TGL (P_ID, OLDV, NEWV) VALUES (NEW.ID, OLD.V, NEW.V)")


class NoVerdict(RuntimeError):
    pass


def ask(s: Session, expression: str) -> str:
    """Print one expression in a session and return its text."""
    out = s.run(f'? "ASK:" + {expression}')
    for line in out:
        if "ASK:" in line:
            return line.split("ASK:", 1)[1].strip()
    raise NoVerdict(f"{expression} did not print:\n" + "\n".join(out[-5:]))


def number(s: Session, expression: str) -> int:
    text = ask(s, f"ALLTRIM(STR({expression}))")
    try:
        return int(text)
    except ValueError:
        raise NoVerdict(f"{expression} printed {text!r}, not a number") from None


def count(s: Session, condition: str) -> int:
    out = s.run(f"COUNT FOR {condition}")
    found = re.search(r"(\d+)\s*$", out[-1]) if out else None
    if not found:
        raise NoVerdict(f"COUNT FOR {condition} printed no number:\n" + "\n".join(out[-5:]))
    return int(found[1])


class Run:
    def __init__(self, exe: str) -> None:
        self.exe = exe
        self.open: list[Session] = []

    def session(self, *commands: str) -> Session:
        s = Session(self.exe)
        self.open.append(s)
        s.run(*PATHS, *commands)
        return s

    def clean(self) -> None:
        for s in self.open:
            if s.p.poll() is None:
                s.close()
        self.open.clear()
        last = Session(self.exe)
        last.run(*ERASE)
        last.close()
        # A killed process leaves its lock files behind; ERASE does not take them.
        for t in TABLES:
            for left in DBF.glob(f"{t}.dbf.*"):
                left.unlink(missing_ok=True)


def fresh(run: Run) -> bool:
    run.session("SELECT 1", "CREATE X64 TGO (ID N(6,0), A N(6,0), B N(6,0), TXT C(8))").close()
    a = run.session("SELECT 1", "USE TGO", "SQLSEL INSERT INTO TGO (ID,A,B,TXT) VALUES (1,1,2,'GOOD')")
    if number(a, "RECCOUNT()") != 1:
        raise NoVerdict("the allowed row did not land")
    run.session('TRIGGER DEFINE TG_ORDER ON TGO BEFORE INSERT WHEN NEW.B < NEW.A REFUSE "B is before A."').close()
    a.run("SQLSEL INSERT INTO TGO (ID,A,B,TXT) VALUES (2,9,1,'BAD')")
    rows = number(a, "RECCOUNT()")
    print(f"  fresh: {rows} row(s) after the write the new trigger refuses")
    return rows == 1


def build_log_tables(run: Run, rows: int) -> None:
    feed = DBF / "TGP_feed.csv"
    feed.write_text("ID,V\n" + "".join(f"{i},10\n" for i in range(1, rows + 1)), encoding="ascii", newline="\n")
    try:
        s = run.session("SELECT 1", "CREATE X64 TGP (ID N(6,0), V N(6,0))",
                        f"IMPORTSQL FILE {FIX}/dbf/{feed.name} TO TGP DELIM COMMA",
                        "SELECT 2", "CREATE X64 TGL (P_ID N(6,0), OLDV N(6,0), NEWV N(6,0))",
                        LOG_TRIGGER, "SELECT 1")
        if number(s, "RECCOUNT()") != rows:
            raise NoVerdict("the test table was not filled")
        s.close()
    finally:
        feed.unlink(missing_ok=True)


def lock(run: Run) -> bool:
    build_log_tables(run, 2)
    b = run.session("SELECT 1", "USE TGL")
    b.run("LOCK TABLE")
    if not (DBF / "TGL.dbf.lock").exists():
        raise NoVerdict("session B could not lock the log table")
    a = run.session("SELECT 1", "USE TGP")
    a.run("SQLSEL UPDATE TGP SET V = 11 WHERE ID = 1", "GO 1", wait=60)
    during = number(a, "V")
    b.close()
    a.run("SQLSEL UPDATE TGP SET V = 12 WHERE ID = 2", "GO 2")
    if number(a, "V") != 12:
        raise NoVerdict("a change with no lock in the way did not land")
    print(f"  lock: V is {during} after a change whose log table was locked (it was 10)")
    return during == 10


def crash(run: Run) -> bool:
    journal = DBF / "TGP.dbf.tbj"
    for attempt in range(1, 6):
        build_log_tables(run, ROWS)
        a = run.session("SELECT 1", "USE TGP")
        a.p.stdin.write("SQLSEL UPDATE TGP SET V = 11 WHERE ID > 0\n")
        a.p.stdin.flush()
        stop = time.monotonic() + 60
        marked = False
        while time.monotonic() < stop and not marked:
            try:
                with journal.open("rb") as f:
                    f.seek(max(0, journal.stat().st_size - 256))
                    marked = any(line[:1] == b"C" and line[1:2] in (b"", b" ", b"\r")
                                 for line in f.read().split(b"\n")[1:])
            except OSError:
                pass
        a.p.kill()
        a.p.wait(10)
        if marked and journal.exists():
            break
        run.clean()
    else:
        raise NoVerdict("the process was never caught between the marker and the end of the write")
    look = run.session("SELECT 1", "USE TGP", "SELECT 2", "USE TGL", "SELECT 1")
    changed = count(look, "V = 11")
    look.run("SELECT 2")
    logged = count(look, "NEWV = 11")
    print(f"  crash: killed after the marker (attempt {attempt}); after recovery {changed} of "
          f"{ROWS} rows changed, {logged} logged")
    if changed != ROWS:
        raise NoVerdict("recovery did not bring back the whole commit; that is a journal fault, not a trigger one")
    return logged == changed


CASES = {"fresh": fresh, "lock": lock, "crash": crash}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument("--exe", required=True, help="the dottalkpp to test")
    ap.add_argument("--expect", choices=("missing", "enforced"), default="missing")
    ap.add_argument("--case", choices=tuple(CASES), action="append", help="only this case (may repeat)")
    a = ap.parse_args()

    there = [t for t in TABLES if (DBF / f"{t}.dbf").exists()]
    if there:
        print(f"TRIGGER_SESSIONS: NO VERDICT -- {', '.join(there)} already in {FIX}/dbf; "
              "is another run using it?")
        return 2

    code = 0
    run = Run(str(Path(a.exe).resolve()))
    for name in a.case or CASES:
        try:
            got = "enforced" if CASES[name](run) else "missing"
            good = got == a.expect
            print(f"TRIGGER_SESSIONS {name}: {'PASS' if good else 'FAIL'} -- {got}, expected {a.expect}")
            code = max(code, 0 if good else 1)
        except RuntimeError as e:
            print(f"TRIGGER_SESSIONS {name}: NO VERDICT -- {e}")
            code = 2
        finally:
            run.clean()
    print(f"TRIGGER_SESSIONS: {('PASS', 'FAIL', 'NO VERDICT')[code]}")
    return code


if __name__ == "__main__":
    sys.exit(main())
