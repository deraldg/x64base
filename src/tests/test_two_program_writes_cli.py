#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of two programs writing one record or one CNX index, and the locks behind TABLE ON (OI-102, AIF-162)
# project: project.x64base.runtime
# lane: record_locks
# owner: member.derald
# status: candidate
# entry: python src/tests/test_two_program_writes_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_two_program_writes_test
"""Two DotTalk++ programs write the same table, and nothing either one was told it wrote is lost.

Both programs stand on record 1. The second one changes it, and then the first one writes without moving: its copy of
the record is old. Each case then reads the table back in a third program. The CNX cases do the same to an index.
The TABLE ON cases go step by step: a change that waits for COMMIT holds its record, so nobody else changes it.

    python3 src/tests/test_two_program_writes_cli.py <dottalkpp program>

--rows-only leaves the CNX cases out, for a build without indexes; -v prints what the programs said in a failed case.
Exit 0: every case held. Exit 1: at least one change was lost. Everything is written to a temporary folder.
"""
import re
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

DATA = Path(__file__).resolve().parents[2] / "dottalkpp" / "data"


class Program:
    """One running DotTalk++, fed line by line."""

    def __init__(self, engine, folder, table="LU", **more):
        self.process = subprocess.Popen([engine], cwd=DATA, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace", **more)
        self.count, self.folder = 0, Path(folder)
        slots = [f"SET PATH {slot} {Path(folder).as_posix()}/{sub}"
                 for slot, sub in (("DBF", "dbf"), ("INDEXES", "indexes"), ("LMDB", "lmdb"))]
        self.say(*slots, "SELECT 1", *([f"USE {table}", "GO 1"] if table else []))

    def say(self, *lines):
        """Sends the lines and returns all they printed."""
        self.count += 1
        mark = f"MARK{self.count}"
        self.process.stdin.write("\n".join([*lines, f'? "{mark}" + "END"', ""]))
        self.process.stdin.flush()
        out = []
        for line in self.process.stdout:
            if mark + "END" in line:
                return "".join(out)
            out.append(line)
        raise RuntimeError("the program ended early:\n" + "".join(out))

    def quit(self):
        self.process.communicate("QUIT\n", timeout=60)


FIXTURE = ["CREATE X64 LU (A N(6), B N(6), C C(8))"] + [
    line for a in (10, 20, 30) for line in ("APPEND", f"REPLACE A WITH {a}", f"REPLACE B WITH {a}0", f'REPLACE C WITH "r{a}"')]
UNTOUCHED = [(10, 100), (20, 200), (30, 300)]

# name, what the second program does, what the first program then does, the three rows (A, B) that must be on disk
ROWS = [
    ("REPLACE another field", ["REPLACE A WITH 11"], ["REPLACE B WITH 101"], [(11, 101), *UNTOUCHED[1:]]),
    ("REPLACE from the old value", ["REPLACE A WITH A + 1"], ["REPLACE A WITH A + 1"], [(12, 100), *UNTOUCHED[1:]]),
    ("CALCWRITE from the old value", ["REPLACE A WITH A + 1"], ["CALCWRITE A = A + 1"], [(12, 100), *UNTOUCHED[1:]]),
    ("MULTIREP from the old value", ["REPLACE A WITH A + 1"], ["MULTIREP B WITH B + 1, A WITH A + 1"], [(12, 101), *UNTOUCHED[1:]]),
    ("REPLACE ALL", ["REPLACE A WITH A + 1"], ["REPLACE ALL A WITH A + 1"], [(12, 100), (21, 200), (31, 300)]),
    ("REPLACE after LOCK", ["REPLACE A WITH A + 1"], ["LOCK", "REPLACE A WITH A + 1", "UNLOCK"], [(12, 100), *UNTOUCHED[1:]]),
    ("buffered REPLACE of another field", ["REPLACE A WITH 11"], ["TABLE ON", "REPLACE B WITH 101", "COMMIT"],
     [(11, 101), *UNTOUCHED[1:]]),
    ("a record that is only deleted stays deleted", ["DELETE"], ["REPLACE B WITH 101"], [(10, 101), *UNTOUCHED[1:]]),
    ("the same, buffered", ["DELETE"], ["TABLE ON", "REPLACE B WITH 101", "COMMIT"], [(10, 101), *UNTOUCHED[1:]]),
    ("the same, MULTIREP", ["DELETE"], ["MULTIREP B WITH B + 1"], [(10, 101), *UNTOUCHED[1:]]),
    ("DELETE keeps the other change", ["REPLACE A WITH 11"], ["DELETE"], [(11, 100), *UNTOUCHED[1:]]),
    ("RECALL keeps the other change", ["REPLACE A WITH 11"], ["DELETE", "RECALL"], [(11, 100), *UNTOUCHED[1:]]),
    ("buffered DELETE keeps the other change", ["REPLACE A WITH 11"], ["TABLE ON", "DELETE", "COMMIT"], [(11, 100), *UNTOUCHED[1:]]),
    ("a changed and deleted record stays deleted", ["REPLACE A WITH 11", "DELETE"], ["REPLACE B WITH 101"], [(11, 101), *UNTOUCHED[1:]]),
]

# name, whether each program buffers and commits
INDEX = [("both commit", True, True), ("both write directly", False, False), ("one of each", True, False)]


def fixture(engine, folder, *more):
    for sub in ("dbf", "indexes", "lmdb"):
        (Path(folder) / sub).mkdir()
    p = Program(engine, folder, table=None)
    p.say(*FIXTURE, *more)
    p.quit()


def rows(program):
    out = program.say("SET DELETED OFF", *(line for n in (1, 2, 3) for line in (f"GO {n}", '? "ROW " + STR(A,6) + " " + STR(B,6)')))
    return [(int(a), int(b)) for a, b in re.findall(r"ROW +(\d+) +(\d+)", out)]


def row_case(engine, second, first, want):
    with tempfile.TemporaryDirectory() as folder:
        fixture(engine, folder)
        one, two = Program(engine, folder), Program(engine, folder)
        said = two.say(*second) + one.say(*first)
        one.quit()
        two.quit()
        three = Program(engine, folder)
        got = rows(three)
        if "DELETE" in second and "GONE" not in three.say("GO 1", "IF DELETED()", '? "GONE"', "ENDIF"):
            got.append("record 1 came back")
        three.quit()
    return got == want, f"{got}", said


def write(buffered, lines):
    return ["TABLE ON", *lines, "COMMIT"] if buffered else lines


def index_case(engine, buffered_one, buffered_two):
    """Each program moves one key; a third one must find both, and all three rows in order."""
    with tempfile.TemporaryDirectory() as folder:
        fixture(engine, folder, "USE LU", "CNX CREATE", "CNX ADDTAG A", "SET CNX", "SET ORDER TO TAG A", "REBUILD")
        one, two = (Program(engine, folder) for _ in range(2))
        for p in (one, two):
            p.said = p.say("SET CNX", "SET ORDER TO TAG A", "SET INDEXTXN ON")
        said = one.said + one.say(*write(buffered_one, ["GO 1", "REPLACE A WITH 40"]))
        said += two.say(*write(buffered_two, ["GO 2", "REPLACE A WITH 50"]))
        said += one.say(*write(buffered_one, ["GO 1", "REPLACE A WITH 45"]))
        two.quit()
        one.quit()
        three = Program(engine, folder)
        found = three.say("SET CNX", "SET ORDER TO TAG A", "GO TOP", "? A", "SKIP", "? A", "SKIP", "? A")
        three.quit()
        got = [int(n) for n in re.findall(r"^(?:\. )*(\d+)\s*$", found, re.M)]
    return got == [30, 45, 50], f"in order {got}", said + found


BUFFERED = "TABLE ON"
ADD = "REPLACE A WITH A + 1"
HELD = r"record is locked \(lock exists \(held by .*process \d+\)\)"
REFUSED = "COMMIT: refused -- record 1 was changed"

# name, the steps (who, what they type, what must be printed or None), the three rows (A, B) that must be on disk.
# Who is 1 or 2; "lost" deletes the lock file named; "raw" writes A of record 1 past every lock, "kill" ends program 1 the hard way.
TWICE = ["SELECT 2", "USE LU AGAIN", "GO 1"]   # the same table in a second work area of the program
LEAN = [*TWICE[:2], "APPEND", "CLOSE", "SELECT 1"]   # and it leans on the first one's table lock for one APPEND
BOTH = [BUFFERED, "GO 2", ADD, "GO 1", ADD]
ALL = "REPLACE ALL A WITH A + 1"
LOCKS = [
    ("the second program is refused until COMMIT",
     [(1, [BUFFERED, ADD], "buffered"), (2, [ADD], HELD), (1, ["COMMIT"], "complete"), (2, [ADD], "Replaced")], [(12, 100), *UNTOUCHED[1:]]),
    ("and with both buffering",
     [(1, [BUFFERED, ADD], None), (2, [BUFFERED, ADD], HELD), (1, ["COMMIT"], None), (2, [ADD, "COMMIT"], "complete")], [(12, 100), *UNTOUCHED[1:]]),
    ("ROLLBACK lets the record go",
     [(1, [BUFFERED, ADD, "ROLLBACK"], None), (2, [ADD], "Replaced")], [(11, 100), *UNTOUCHED[1:]]),
    ("DELETE, CALCWRITE and MULTIREP hold it too",
     [(1, [BUFFERED, "DELETE", "GO 2", "CALCWRITE A = A + 1", "GO 3", "MULTIREP A WITH A + 1"], None),
      (2, [ADD], HELD), (2, ["GO 2", ADD], HELD), (2, ["GO 3", ADD], HELD), (1, ["ROLLBACK"], None)], UNTOUCHED),
    ("other records stay free", [(1, [BUFFERED, ADD], None), (2, ["GO 2", ADD], "Replaced"), (1, ["COMMIT"], None)],
     [(11, 100), (21, 200), UNTOUCHED[2]]),
    ("UNLOCK keeps a record that waits", [(1, [BUFFERED, ADD, "UNLOCK"], None), (2, [ADD], HELD), (1, ["COMMIT"], None)],
     [(11, 100), *UNTOUCHED[1:]]),
    ("COMMIT keeps the user's own LOCK",
     [(1, ["LOCK", BUFFERED, ADD, "COMMIT"], None), (2, [ADD], HELD), (1, ["UNLOCK"], None), (2, [ADD], "Replaced")], [(12, 100), *UNTOUCHED[1:]]),
    ("many records take the table lock",
     [(1, ["SET LOCKESCALATE TO 2", BUFFERED, "REPLACE ALL A WITH A + 1"], "3 replaced"), (2, [ADD], "table is locked|table lock"),
      (1, ["COMMIT"], "complete"), (2, [ADD], "Replaced")], [(12, 100), (21, 200), (31, 300)]),
    ("beside another program's change they lock record by record",
     [(2, [BUFFERED, "GO 3", ADD], None), (1, ["SET LOCKESCALATE TO 1", BUFFERED, ADD, "GO 2", ADD], None), (1, ["COMMIT"], "complete"),
      (2, ["COMMIT"], "complete")], [(11, 100), (21, 200), (31, 300)]),
    ("REPLACE ALL changes nothing when one record is held",
     [(2, [BUFFERED, "GO 2", ADD], None), (1, [BUFFERED, "REPLACE ALL A WITH A + 1", "COMMIT"], "locked"), (2, ["COMMIT"], None)],
     [UNTOUCHED[0], (21, 200), UNTOUCHED[2]]),
    ("APPEND works beside a waiting change",
     [(1, [BUFFERED, ADD], None), (2, ["APPEND", "REPLACE A WITH 40"], "Appended"), (1, ["COMMIT"], "complete")], [(11, 100), *UNTOUCHED[1:]]),
    ("COMMIT refuses a record that changed anyway",
     [(1, [BUFFERED, ADD], None), ("raw", 55, None), (1, ["COMMIT"], REFUSED), (1, ["ROLLBACK", ADD, "COMMIT"], "complete")],
     [(56, 100), *UNTOUCHED[1:]]),
    ("a program that dies lets go", [(1, [BUFFERED, ADD], None), ("kill", None, None), (2, [ADD], "Replaced")], [(11, 100), *UNTOUCHED[1:]]),
    ("also of the table",
     [(1, ["SET LOCKESCALATE TO 2", BUFFERED, "REPLACE ALL A WITH A + 1"], None), ("kill", None, None), (2, [ADD], "Replaced")],
     [(11, 100), *UNTOUCHED[1:]]),
    ("calculations before COMMIT count on",
     [(1, [BUFFERED, ADD, ADD, "CALCWRITE A = A + 1", "MULTIREP A WITH A + 1", "REPLACE ALL A WITH A + 1", "COMMIT"], None)],
     [(15, 100), (21, 200), (31, 300)]),
    ("ROLLBACK in a second work area keeps the first one's lock",
     [(1, BOTH + TWICE + [BUFFERED, ADD, "ROLLBACK", "SELECT 1"], "discarded 1"), (2, [ADD], HELD), (1, ["COMMIT"], "complete"), (2, [ADD], "Replaced")],
     [(12, 100), (21, 200), UNTOUCHED[2]]),
    ("and ROLLBACK in the first keeps the second's",
     [(1, BOTH + TWICE + [BUFFERED, ADD, "SELECT 1", "ROLLBACK"], "discarded 2"), (2, [ADD], HELD), (2, ["GO 2", ADD], "Replaced"),
      (1, ["SELECT 2", "COMMIT"], "complete"), (2, ["GO 1", ADD], "Replaced")], [(12, 100), (21, 200), UNTOUCHED[2]]),
    ("COMMIT in a second work area keeps it too, and the first is refused",
     [(1, BOTH + TWICE + [BUFFERED, "REPLACE B WITH 101", "COMMIT", "SELECT 1"], "complete"), (2, [ADD], HELD), (1, ["COMMIT"], REFUSED),
      (1, ["ROLLBACK"], None), (2, [ADD], "Replaced")], [(11, 101), *UNTOUCHED[1:]]),
    ("SQL in a second work area keeps it as well",
     [(1, BOTH + TWICE[:1] + ["USE LU AGAIN ALIAS LUB", "SQLSEL UPDATE LUB SET B = 101 WHERE A = 10", "SELECT 1"], "1 row"),
      (2, [ADD], HELD), (1, ["COMMIT"], REFUSED), (1, ["ROLLBACK"], None), (2, [ADD], "Replaced")], [(11, 101), *UNTOUCHED[1:]]),
    ("closing a second work area keeps it",
     [(1, BOTH + TWICE + [BUFFERED, ADD, "ROLLBACK", "CLOSE", "SELECT 1"], None), (2, [ADD], HELD), (1, ["COMMIT"], "complete")],
     [(11, 100), (21, 200), UNTOUCHED[2]]),
    ("so does the user's LOCK in the first",
     [(1, ["LOCK", *TWICE, BUFFERED, ADD, "ROLLBACK", "SELECT 1"], None), (2, [ADD], HELD), (1, ["UNLOCK"], None), (2, [ADD], "Replaced")],
     [(11, 100), *UNTOUCHED[1:]]),
    ("ROLLBACK in a second work area keeps the table lock",
     [(1, ["SET LOCKESCALATE TO 2", BUFFERED, ALL, *TWICE, BUFFERED, ALL, "ROLLBACK", "SELECT 1"], "discarded 3"), (2, [ADD], "table locked"),
      (1, ["COMMIT"], "complete"), (2, [ADD], "Replaced")], [(12, 100), (21, 200), (31, 300)]),
    ("UNLOCK TABLE in a second work area waits for the first",
     [(1, ["LOCK TABLE", BUFFERED, ADD, *TWICE, "UNLOCK TABLE", "SELECT 1"], "stays until COMMIT"), (2, [ADD], "table locked"),
      (1, ["COMMIT"], "complete"), (2, [ADD], "Replaced")], [(12, 100), *UNTOUCHED[1:]]),
    ("COMMIT refuses a record whose lock was lost and taken",
     [(1, BOTH, None), ("lost", ".1", None), (2, [BUFFERED, "REPLACE A WITH A + 5"], "buffered"), (1, ["COMMIT"], "rec 1 locked"),
      (2, ["COMMIT"], "complete"), (1, ["COMMIT"], REFUSED), (1, ["ROLLBACK"], None)], [(15, 100), *UNTOUCHED[1:]]),
    ("and of many records the same",
     [(1, ["SET LOCKESCALATE TO 2", BUFFERED, ALL], None), ("lost", "", None), (2, [BUFFERED, "REPLACE A WITH A + 5"], "buffered"),
      (1, ["COMMIT"], "rec 1 locked"), (2, ["COMMIT"], "complete"), (1, ["ROLLBACK"], None)], [(15, 100), *UNTOUCHED[1:]]),
    ("a lost lock is taken again by COMMIT, even one that is refused",
     [(1, BOTH, None), ("lost", ".2", None), ("raw", 55, None), (1, ["COMMIT"], REFUSED), (2, ["GO 2", ADD], HELD), (1, ["ROLLBACK"], None),
      (2, [ADD], "Replaced")], [(55, 100), (21, 200), UNTOUCHED[2]]),
    ("a lost table lock as well",
     [(1, ["SET LOCKESCALATE TO 2", BUFFERED, ALL], None), ("lost", "", None), ("raw", 55, None), (1, ["COMMIT"], REFUSED),
      (2, ["GO 2", ADD], "table locked"), (1, ["ROLLBACK"], None), (2, [ADD], "Replaced")], [(55, 100), (21, 200), UNTOUCHED[2]]),
    ("LOCK TABLE outlasts a second work area that appended, and COMMIT",
     [(1, ["LOCK TABLE", BUFFERED, ADD, *LEAN], "Appended"), (2, [ADD], "table locked"), (1, ["COMMIT"], "complete"), (2, [ADD], "table locked"),
      (1, ["UNLOCK TABLE"], None), (2, [ADD], "Replaced")], [(12, 100), *UNTOUCHED[1:]]),
    ("and ROLLBACK",
     [(1, ["LOCK TABLE", BUFFERED, ADD, *LEAN, "ROLLBACK"], "discarded 1"), (2, [ADD], "table locked"), (1, ["UNLOCK TABLE"], None),
      (2, [ADD], "Replaced")], [(11, 100), *UNTOUCHED[1:]]),
    ("and with no change waiting",
     [(1, ["LOCK TABLE", *LEAN], "Appended"), (2, [ADD], "table locked"), (1, ["UNLOCK TABLE"], None), (2, [ADD], "Replaced")],
     [(11, 100), *UNTOUCHED[1:]]),
    ("a second work area with its own LOCK TABLE leaves the first one's",
     [(1, ["LOCK TABLE", *TWICE, "LOCK TABLE", "CLOSE", "SELECT 1"], None), (2, [ADD], "table locked"), (1, ["UNLOCK TABLE"], None),
      (2, [ADD], "Replaced")], [(11, 100), *UNTOUCHED[1:]]),
    ("a second work area that only appended does not keep the table",
     [(1, ["LOCK TABLE", *TWICE, "APPEND", "SELECT 1", "CLOSE"], "Appended"), (2, [ADD], "Replaced")], [(11, 100), *UNTOUCHED[1:]]),
    ("LOCK TABLE beside a big job says when the lock ends",
     [(1, ["SET LOCKESCALATE TO 2", BUFFERED, ALL, *TWICE, "LOCK TABLE", "SELECT 1"], "until COMMIT or ROLLBACK"), (2, [ADD], "table locked"),
      (1, ["COMMIT"], "complete"), (2, [ADD], "Replaced")], [(12, 100), (21, 200), (31, 300)]),
    ("LOCK TABLE outlasts a big job's COMMIT",
     [(1, ["LOCK TABLE", "SET LOCKESCALATE TO 2", BUFFERED, ALL, "COMMIT"], "complete"), (2, [ADD], "table locked"), (1, ["UNLOCK TABLE"], None),
      (2, [ADD], "Replaced")], [(12, 100), (21, 200), (31, 300)]),
    ("and its ROLLBACK",
     [(1, ["LOCK TABLE", "SET LOCKESCALATE TO 2", BUFFERED, ALL, "ROLLBACK"], "discarded 3"), (2, [ADD], "table locked"), (1, ["UNLOCK TABLE"], None),
      (2, [ADD], "Replaced")], [(11, 100), *UNTOUCHED[1:]]),
    ("and with the history kept", [(1, [BUFFERED, "TABLE BUFFER HISTORY ON", ADD, ADD, "COMMIT"], None)], [(12, 100), *UNTOUCHED[1:]]),
]


def write_raw(folder, value):
    """Puts A of record 1 on disk the way a program that knows no locks would."""
    with open(Path(folder) / "dbf" / "LU.dbf", "r+b") as f:
        f.seek(8)
        header, = struct.unpack("<H", f.read(2))
        f.seek(header + 1)
        f.write(b"%6d" % value)


def lock_case(engine, steps, want):
    with tempfile.TemporaryDirectory() as folder:
        fixture(engine, folder)
        programs = {1: Program(engine, folder), 2: Program(engine, folder)}
        said, missing = "", []
        for who, what, expected in steps:
            if who == "raw":
                write_raw(folder, what)
            elif who == "lost":
                (Path(folder) / "dbf" / f"LU.dbf.lock{what}").unlink()
            elif who == "kill":
                programs[1].process.kill()
                programs.pop(1).process.communicate()
            else:
                out = programs[who].say(*what)
                said += out
                if expected and not re.search(expected, out):
                    missing.append(f"program {who} did not say '{expected}'")
        for p in programs.values():
            p.quit()
        three = Program(engine, folder)
        got = rows(three)
        three.quit()
    return got == want and not missing, "; ".join([f"{got}", *missing]), said


def killed_case(engine, script):
    """A big COMMIT (records 4 to 1103, 10 -> 20) is killed halfway; `script(two, open_again)` then returns what is wrong."""
    said = ""
    for _ in range(10):
        with tempfile.TemporaryDirectory() as folder:
            fixture(engine, folder)
            one, two = Program(engine, folder), Program(engine, folder, table=None)
            one.say("TABLE ON")
            for _ in range(22):
                one.say(*["APPEND", "REPLACE A WITH 10"] * 50)
            one.say("COMMIT", "SET LOCKESCALATE TO OFF", "SET COMMIT CHUNK 1000", "REPLACE ALL A WITH 20 FOR RECNO() > 3")
            two.say("USE LU", "GO 1", "TABLE ON", "REPLACE B WITH 101")
            log = Path(folder) / "dbf" / "LU.dbf.tbj"
            one.process.stdin.write("COMMIT\n")
            one.process.stdin.flush()
            until = time.monotonic() + 20
            while time.monotonic() < until and not (log.exists() and b"\nC " in log.read_bytes()):
                time.sleep(0.0005)
            one.process.kill()
            one.process.communicate()
            caught = log.exists()
            opened = []

            def open_again():
                opened.append(Program(engine, folder))

            wrong = script(two, open_again) if caught else ""
            for program in (two, *opened):
                program.quit()
            last = Program(engine, folder)
            got = re.findall(r"ROW +(\d+)", last.say(*(x for n in (4, 1001, 1102) for x in (f"GO {n}", '? "ROW " + STR(A,6)'))))
            last.quit()
            if caught:
                return not wrong and got == ["20"] * 3, f"{wrong} {got}", said
    return False, "the COMMIT was never caught halfway", said


WAITS = "was interrupted and has to be finished first"


def refused_until_use(two, open_again):
    """Record 1103 stays free of changes of its own until somebody has opened the table again."""
    two.say("ROLLBACK", "TABLE OFF")
    for lines in (["GO 1103", "REPLACE A WITH A + 500"], ["GO 1103", "DELETE"], ["APPEND"], ["LOCK TABLE"], ["GO 2", "LOCK"],
                  ["TABLE ON", "GO 1103", "REPLACE A WITH 7"], ["TABLE OFF", "REPLACE ALL A WITH 7"]):
        if WAITS not in (said := two.say(*lines)):
            return f"{lines}: {said}"
    open_again()
    said = two.say("GO 1103", "REPLACE A WITH A + 500", '? "ROW " + STR(A,6)')
    return "" if "ROW    520" in said else said


def waiting_changes(two, open_again):
    """A change from before the crash is kept, and its COMMIT goes through once the table was opened again, here too."""
    said = two.say("COMMIT")
    if WAITS not in said:
        return said
    said = two.say("SELECT 2", "USE LU AGAIN", "SELECT 1", "COMMIT", "TABLE OFF", "GO 1", '? "ROW " + STR(B,6)')
    return "" if "ROW    101" in said else said


def own_use(two, open_again):
    """USE in the work area that already has the table does open it again, but never over changes that wait there."""
    if "USE canceled" not in (said := two.say("USE LU")):
        return said
    said = two.say("ROLLBACK", "TABLE OFF", "USE LU", "GO 1103", "REPLACE A WITH A + 500", '? "ROW " + STR(A,6)')
    return "" if "ROW    520" in said else said


def other_machine(two, open_again):
    """Nobody here can tell that a program of another machine or container is dead: all its locks stay, and protect its
    records, until a person who knows deletes them. The next USE finishes its COMMIT then."""
    folder = two.folder / "dbf"
    two.say("ROLLBACK", "TABLE OFF")
    mine = [p for p in folder.glob("LU.dbf*.lock*")]
    for p in mine:
        p.write_text(re.sub(r"(?m)^hostid=.*", "hostid=elsewhere", p.read_text()))
    open_again()
    for lines in (["GO 4", "REPLACE A WITH 7"], ["GO 1103", "DELETE"], ["APPEND"], ["TABLE ON", "GO 1102", "REPLACE A WITH 7"]):
        if not re.search("locked|0 deleted", said := two.say(*lines)):
            return f"{lines}: {said}"
    two.say("ROLLBACK", "TABLE OFF")
    for p in mine:
        p.unlink(missing_ok=True)
    if WAITS not in (said := two.say("GO 1103", "REPLACE A WITH 7")):
        return said
    open_again()
    said = two.say("GO 1103", "REPLACE A WITH A + 500", '? "ROW " + STR(A,6)')
    return "" if "ROW    520" in said else said


def main():
    engine = str(Path(sys.argv[1]).resolve())
    cases = [(name, row_case, args) for name, *args in ROWS]
    cases += [("TABLE ON: " + name, lock_case, args) for name, *args in LOCKS]
    cases += [("a COMMIT killed halfway: " + name, killed_case, [script]) for name, script in
              (("no writes until USE", refused_until_use), ("waiting changes are kept", waiting_changes),
               ("USE where the table is open already", own_use),
               ("a program of another machine", other_machine))]
    if "--rows-only" not in sys.argv:
        cases += [("CNX: " + name, index_case, args) for name, *args in INDEX]
    failed = 0
    for name, case, args in cases:
        ok, got, said = case(engine, *args)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        if not ok and "-v" in sys.argv:
            print(said)
    print(f"{len(cases) - failed} of {len(cases)} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
