#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: checks
# layer: test
# owns: the two-session race of a foreign key: one session adds a child while another deletes its parent
# project: project.x64base.runtime
# lane: AIF-184
# owner: member.derald
# status: candidate
"""
Two dottalkpp processes against one foreign key (AIF-184 phase FK0; plan
docs/maintenance/X64_FOREIGN_KEYS_SCOPING_V1.md, section 3, "The race", FK-h).

    python tools/checks/fkey_two_sessions.py --exe <dottalkpp> [--expect orphan|safe] [--rounds N]

Session A opens a transaction and inserts a child of parent 9. Session B deletes
parent 9 in its own transaction. A commits, then B. A script file runs in one
process and cannot ask this, so REGRESSION RUN FOREIGN_KEYS does not.

A third process then reads the tables: "orphan" = the child is there and its
parent is deleted; "safe" = one of the two writes was refused. A verdict counts
only if at least one of the writes landed. Exit 0 = as expected, 1 = not, 2 = no
verdict. The default is "safe" since FK2 (2026-12-27) built the check.

That order is fixed, so it asks whether a commit looks again, not whether the
lock holds. --rounds N asks the second: N parents, and two processes that
meet, one adding a child to each parent and one deleting it, first with SQL
statements and then with INSERT and DELETE. The rows are then listed and the
orphans counted here, not by the engine's own check. To see that the instrument
can fail, run it with DOTTALK_FKEY_CHECK=0 and --expect orphan.

It builds FKP and FKC in dottalkpp/data/systems/fkey_fixture/dbf, erases them at
the end with the foreign key catalog it made, and refuses to start if they are
there already.
"""
from __future__ import annotations

import argparse
import queue
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "dottalkpp" / "data"
FIX = "systems/fkey_fixture"
PATHS = [f"SET PATH {s} {FIX}/dbf" for s in ("DBF", "INDEXES", "LMDB")]


class Session:
    def __init__(self, exe: str) -> None:
        self.p = subprocess.Popen([exe], cwd=DATA, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
        self.lines: queue.Queue[str] = queue.Queue()
        self.n = 0
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self) -> None:
        for line in self.p.stdout:
            self.lines.put(line.rstrip())

    def run(self, *commands: str, wait: float = 20.0) -> list[str]:
        """Send the commands and return what they print, up to a printed mark."""
        self.n += 1
        mark = f"MARK-{self.n}-END"
        self.p.stdin.write("\n".join([*commands, f'? "{mark}"']) + "\n")
        self.p.stdin.flush()
        out: list[str] = []
        stop = time.monotonic() + wait
        while time.monotonic() < stop:
            try:
                line = self.lines.get(timeout=0.2)
            except queue.Empty:
                if self.p.poll() is not None:
                    raise RuntimeError("a session ended early:\n" + "\n".join(out[-10:]))
                continue
            if line.endswith(mark):
                return out
            out.append(line)
        raise RuntimeError(f"no answer in {wait:.0f} s:\n" + "\n".join(out[-10:]))

    def close(self) -> None:
        try:
            self.p.stdin.write("QUIT\n")
            self.p.stdin.close()
            self.p.wait(10)
        except Exception:
            self.p.kill()


def create(table: str) -> str:
    return (f"DDL CREATE DBF X64 ../{FIX}/dbf/{table}.dbf FROM {FIX}/{table}.schema.json "
            f"SEED CSV {FIX}/{table}.csv")


def numbers(lines: list[str]) -> list[int]:
    return [int(x) for x in (line.strip().rstrip("|").strip() for line in lines) if x.isdigit()]


def race(session, n: int, native: bool, log: list[str]) -> tuple[int, int, int]:
    """Orphans, children added and parents deleted after n contested parents."""
    first = 10 if not native else 10 + n
    ids = range(first, first + n)
    fill = session()
    fill.run(*PATHS, "SELECT 1", "USE FKP", "SET MODE SQL", "SQLSEL BEGIN TRANSACTION",
             *[f"SQLSEL INSERT INTO FKP (TXT) VALUES ('R{i}')" for i in ids], "SQLSEL COMMIT", wait=120)
    fill.close()
    child, parent = session(), session()
    for s in (child, parent):
        s.run(*PATHS, "SELECT 1", "USE FKP", "SELECT 2", "USE FKC")
    if native:
        parent.run("SELECT 1")
        jobs = ([[f"INSERT (P_ID,TXT) VALUES ({i},'RACE')"] for i in ids], [[f"GO {i}", "DELETE"] for i in ids])
    else:
        jobs = ([[f"SQLSEL INSERT INTO FKC (P_ID,TXT) VALUES ({i},'RACE')"] for i in ids],
                [[f"SQLSEL DELETE FROM FKP WHERE ID = {i}"] for i in ids])
    # Both sides wait for each other before every parent, so they meet on it.
    gate = threading.Barrier(2)

    def side(s: Session, todo: list[list[str]]) -> None:
        for job in todo:
            gate.wait(60)
            log.extend(s.run(*job, wait=60))

    threads = [threading.Thread(target=side, args=a) for a in zip((child, parent), jobs)]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    child.close()
    parent.close()
    look = session()
    look.run(*PATHS, "SELECT 1", "USE FKP", "SELECT 2", "USE FKC")
    live = set(numbers(look.run("SQLSEL SELECT ID FROM FKP", wait=60)))
    refs = [i for i in numbers(look.run("SQLSEL SELECT P_ID FROM FKC", wait=60)) if i in ids]
    look.close()
    return sum(i not in live for i in refs), len(refs), sum(i not in live for i in ids)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument("--exe", required=True, help="the dottalkpp to test")
    ap.add_argument("--expect", choices=("orphan", "safe"), default="safe")
    ap.add_argument("--rounds", type=int, default=0, help="also race over this many parents")
    ap.add_argument("--verbose", action="store_true")
    a = ap.parse_args()
    exe = str(Path(a.exe).resolve())

    there = [t for t in ("FKP", "FKC") if (DATA / FIX / "dbf" / f"{t}.dbf").exists()]
    if there:
        print(f"FKEY_TWO_SESSIONS: NO VERDICT -- {', '.join(there)} already in {FIX}/dbf; "
              "is another run using it?")
        return 2

    catalog_was_there = (DATA / FIX / "schemas" / "SYSFKEY.dbf").exists()
    sessions: list[Session] = []

    def session() -> Session:
        sessions.append(Session(exe))
        return sessions[-1]

    log: list[str] = []
    try:
        setup = session()
        log += setup.run(*PATHS, create("FKP"), create("FKC"))
        setup.close()

        one, two = session(), session()
        for s in (one, two):
            s.run(*PATHS, "SELECT 1", "USE FKP", "SELECT 2", "USE FKC", "SET MODE SQL")
        log += ["-- A", *one.run("SQLSEL BEGIN TRANSACTION",
                                 "SQLSEL INSERT INTO FKC (P_ID,TXT) VALUES (9,'RACE')")]
        log += ["-- B", *two.run("SQLSEL BEGIN TRANSACTION", "SQLSEL DELETE FROM FKP WHERE ID = 9")]
        log += ["-- A commits", *one.run("SQLSEL COMMIT")]
        log += ["-- B commits", *two.run("SQLSEL COMMIT")]
        one.close()
        two.close()

        look = session()
        out = look.run(*PATHS, "SELECT 1", "USE FKP", "GO 9", '? "PARENT_GONE:" + DELETED()',
                       "SELECT 2", "USE FKC", "GO BOTTOM", '? "CHILD_THERE:" + (ALLTRIM(TXT) = "RACE")')
        log += ["-- after", *out]
        text = "\n".join(out)
        if not all(f"{k}.T." in text or f"{k}.F." in text for k in ("PARENT_GONE:", "CHILD_THERE:")):
            raise RuntimeError("the result did not print")
        gone, child = "PARENT_GONE:.T." in text, "CHILD_THERE:.T." in text
        look.close()
        races = [(name, *race(session, a.rounds, native, log))
                 for name, native in (("SQL", False), ("INSERT and DELETE", True))] if a.rounds else []
    except RuntimeError as e:
        print("\n".join(log))
        print(f"FKEY_TWO_SESSIONS: NO VERDICT -- {e}")
        return 2
    finally:
        for s in sessions:
            if s.p.poll() is None:
                s.close()
        clean = Session(exe)
        try:
            clean.run("WORKSPACE CLOSE ALL", *PATHS, "ERASE FKC CONFIRM", "ERASE FKP CONFIRM")
            if not catalog_was_there:
                clean.run(f"SET PATH DBF {FIX}/schemas", "ERASE SYSFKEYFLD CONFIRM", "ERASE SYSFKEY CONFIRM")
        except RuntimeError as e:
            print(f"cleanup: {e}")
        clean.close()

    if a.verbose:
        print("\n".join(log))
    if not gone and not child:
        print("FKEY_TWO_SESSIONS: NO VERDICT -- neither write landed, so nothing was tested")
        return 2
    got = "orphan" if gone and child else "safe"
    print(f"FKEY_TWO_SESSIONS: {'PASS' if got == a.expect else 'FAIL'} -- {got} "
          f"(parent deleted: {gone}, child added: {child}), expected {a.expect}")
    bad = got != a.expect
    for name, orphans, added, deleted in races:
        if not added or not deleted:
            print(f"FKEY_TWO_SESSIONS: NO VERDICT -- the {name} race was one-sided "
                  f"({added} children added, {deleted} parents deleted)")
            return 2
        fail = (orphans == 0) != (a.expect == "safe")
        bad = bad or fail
        print(f"FKEY_TWO_SESSIONS: {'FAIL' if fail else 'PASS'} -- {name}, {a.rounds} parents contested at once: "
              f"{orphans} orphan(s) ({added} children added, {deleted} parents deleted)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
