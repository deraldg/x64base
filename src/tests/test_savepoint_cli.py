#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of SAVEPOINT and ROLLBACK TO over changes that wait for COMMIT
# project: project.x64base.runtime
# lane: AIF-177
# owner: member.derald
# status: candidate
# entry: python src/tests/test_savepoint_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_savepoint_test
"""SAVEPOINT marks a point in the waiting changes, and ROLLBACK TO goes back to it.

Each case types its lines in one or two running programs, checks what they printed, and then reads the table in a
new program, so only what COMMIT put on disk counts.

    python3 src/tests/test_savepoint_cli.py <dottalkpp program>

-v prints what the programs said in a failed case. Exit 0: every case held. Everything is written to a temporary folder.
"""
import re
import sys
import tempfile
from pathlib import Path

from test_two_program_writes_cli import HELD, UNTOUCHED, Program, fixture

ON = "TABLE ON"
JOURNAL = "TABLE BUFFER PERSISTENT ON"
NONE = "SAVEPOINT: none"
SHOW = "TABLE BUFFER DUMP"                            # `?` shows an existing record as it is on disk
SHOW_NEW = '? "NOW " + STR(A,6)'                     # but the staged values of a new row
SAID_NO = "Nothing was undone"


def a(value, record=1):
    return [f"GO {record}", f"REPLACE A WITH {value}"]


def now(value):
    """The newest version of record 1 has this value: it is on the last line of the dump."""
    return rf'recno=1 seq=[^\n]*"\s*{value}\s*"[^\n]*\n(?!.*recno=)'


# name, the steps (who, what they type, what must be printed or None; "journal" looks into the .tbj file for a value that
# must or must not be there), and the rows (A, B) that must be on disk afterwards
CASES = [
    ("changes after it are undone, those before stay",
     [(1, [ON, *a(11), "SAVEPOINT one", *a(12), *a(21, 2), "ROLLBACK TO one", SHOW], now(11)),
      (1, ["COMMIT"], "complete")], [(11, 100), *UNTOUCHED[1:]]),
    ("the report counts what was undone",
     [(1, [ON, *a(11), "SAVEPOINT one", *a(12), *a(21, 2), "ROLLBACK TO one"],
       r"ROLLBACK TO ONE: 2 write\(s\) undone, 1 record\(s\) still waiting")], UNTOUCHED),
    ("several values of one field, each with its own savepoint",
     [(1, [ON, *a(11), "SAVEPOINT s1", *a(12), "SAVEPOINT s2", *a(13), "SAVEPOINT s3", *a(14), SHOW], now(14)),
      (1, ["ROLLBACK TO s3", SHOW], now(13)), (1, ["ROLLBACK TO s2", SHOW], now(12)),
      (1, ["ROLLBACK TO s1", SHOW], now(11)), (1, ["COMMIT"], "complete")], [(11, 100), *UNTOUCHED[1:]]),
    ("a step back past later savepoints forgets them",
     [(1, [ON, "SAVEPOINT s1", *a(12), "SAVEPOINT s2", *a(13), "ROLLBACK TO s1"], None),
      (1, ["ROLLBACK TO s2"], "no savepoint S2.*" + SAID_NO)], UNTOUCHED),
    ("the savepoint stays and can be used again",
     [(1, [ON, *a(11), "SAVEPOINT s1", *a(12), "ROLLBACK TO s1", *a(13), "ROLLBACK TO SAVEPOINT s1", *a(14, 2), "COMMIT"], "complete")],
     [(11, 100), (14, 200), UNTOUCHED[2]]),
    ("the same name moves it",
     [(1, [ON, *a(11), "SAVEPOINT s1", *a(12), "SAVEPOINT S1"], "SAVEPOINT S1 moved"),
      (1, [*a(13), "ROLLBACK TO s1", "COMMIT"], "complete")], [(12, 100), *UNTOUCHED[1:]]),
    ("another field of the same record keeps its older change",
     [(1, [ON, "REPLACE B WITH 101", "SAVEPOINT s1", *a(12), "ROLLBACK TO s1", "COMMIT"], "complete")], [(10, 101), *UNTOUCHED[1:]]),
    ("DELETE is undone",
     [(1, [ON, "SAVEPOINT s1", "DELETE", "ROLLBACK TO s1", *a(11), "COMMIT"], "complete")], [(11, 100), *UNTOUCHED[1:]]),
    ("REPLACE ALL is undone",
     [(1, [ON, *a(11), "SAVEPOINT s1", "REPLACE ALL A WITH A + 5", "ROLLBACK TO s1", "COMMIT"], "complete")], [(11, 100), *UNTOUCHED[1:]]),
    ("CALCWRITE and MULTIREP are undone",
     [(1, [ON, *a(11), "SAVEPOINT s1", "CALCWRITE A = A + 1", "MULTIREP B WITH B + 1, A WITH A + 1", "ROLLBACK TO s1", "COMMIT"], "complete")],
     [(11, 100), *UNTOUCHED[1:]]),
    ("a new row after it goes away",
     [(1, [ON, *a(11), "SAVEPOINT s1", "APPEND", "REPLACE A WITH 40", "ROLLBACK TO s1", "COMMIT"], "complete")],
     [(11, 100), *UNTOUCHED[1:]]),
    ("a new row before it stays, with the values it had",
     [(1, [ON, "APPEND", "REPLACE A WITH 40", "REPLACE B WITH 400", "SAVEPOINT s1", "REPLACE A WITH 41", "ROLLBACK TO s1", SHOW_NEW], r"NOW +40\b"),
      (1, ["COMMIT"], "complete")], [*UNTOUCHED, (40, 400)]),
    ("records with nothing left waiting are let go, the others stay held",
     [(1, [ON, *a(11), "SAVEPOINT s1", *a(21, 2)], None), (2, a(22, 2), HELD), (1, ["ROLLBACK TO s1"], None),
      (2, a(22, 2), "Replaced"), (2, a(12), HELD), (1, ["COMMIT"], "complete")], [(11, 100), (22, 200), UNTOUCHED[2]]),
    ("a COMMIT with nothing left writes nothing",
     [(1, [ON, "SAVEPOINT s1", *a(11), "ROLLBACK TO s1"], "0 record"), (2, a(12), "Replaced"), (1, ["COMMIT"], None)],
     [(12, 100), *UNTOUCHED[1:]]),
    ("COMMIT ends the savepoints",
     [(1, [ON, "SAVEPOINT s1", *a(11), "COMMIT", "SAVEPOINT"], NONE), (1, [*a(12), "ROLLBACK TO s1"], SAID_NO)],
     [(11, 100), *UNTOUCHED[1:]]),
    ("so does ROLLBACK", [(1, [ON, "SAVEPOINT s1", *a(11), "ROLLBACK", "SAVEPOINT"], NONE)], UNTOUCHED),
    ("and TABLE OFF", [(1, [ON, "SAVEPOINT s1", *a(11), "ROLLBACK", "TABLE OFF", "SAVEPOINT"], NONE)], UNTOUCHED),
    ("and closing the table", [(1, [ON, "SAVEPOINT s1", "CLOSE", "USE LU", ON, "SAVEPOINT"], NONE)], UNTOUCHED),
    ("ROLLBACK TO in a SQL transaction is refused and undoes nothing",
     [(1, ["SET MODE SQL", "BEGIN", "UPDATE LU SET A = 11 WHERE A = 10", "ROLLBACK TO s1", "COMMIT", "SET MODE NATIVE"], None)],
     [(11, 100), *UNTOUCHED[1:]]),
    ("a second transaction has its own",
     [(1, [ON, *a(11), "SAVEPOINT s1", *a(12), "COMMIT", *a(13), "SAVEPOINT s1", *a(14), "ROLLBACK TO s1", "COMMIT"], "complete")],
     [(13, 100), *UNTOUCHED[1:]]),
    ("history goes off again after COMMIT",
     [(1, [ON, "SAVEPOINT s1", *a(11), "COMMIT", *a(12), *a(13), "TABLE BUFFER STATUS"], r"changes: 1\b"), (1, ["ROLLBACK"], None)],
     [(11, 100), *UNTOUCHED[1:]]),
    ("unless it was asked for",
     [(1, [ON, "TABLE BUFFER HISTORY ON", "SAVEPOINT s1", *a(11), "COMMIT", *a(12), *a(13), "TABLE BUFFER STATUS"], r"changes: 2\b"),
      (1, ["ROLLBACK"], None)], [(11, 100), *UNTOUCHED[1:]]),
    ("HISTORY OFF is refused while one stands",
     [(1, [ON, *a(11), "SAVEPOINT s1", *a(12), "TABLE BUFFER HISTORY OFF"], "a savepoint needs the history"),
      (1, ["ROLLBACK TO s1", "COMMIT"], "complete")], [(11, 100), *UNTOUCHED[1:]]),
    ("HISTORY OFF without one keeps the newest value",
     [(1, [ON, "TABLE BUFFER HISTORY ON", *a(11), *a(12), "TABLE BUFFER HISTORY OFF", *a(13), "COMMIT"], "complete")],
     [(13, 100), *UNTOUCHED[1:]]),
    ("without TABLE ON it is refused", [(1, ["SAVEPOINT s1"], "TABLE ON first"), (1, ["SAVEPOINT"], NONE)], UNTOUCHED),
    ("in SQL mode it is refused", [(1, [ON, "SET MODE SQL", "SAVEPOINT s1", "SET MODE NATIVE", "SAVEPOINT"], NONE)], UNTOUCHED),
    ("a wrong name changes nothing",
     [(1, [ON, *a(11), "SAVEPOINT s1", *a(12), "ROLLBACK TO s2"], "no savepoint S2.*" + SAID_NO), (1, ["ROLLBACK TO"], SAID_NO),
      (1, ["ROLLBACK TO s1 s2"], SAID_NO), (1, ["SAVEPOINT 1x"], "give one name"), (1, ["COMMIT"], "complete")],
     [(12, 100), *UNTOUCHED[1:]]),
    ("each table has its own",
     [(1, [ON, "SAVEPOINT s1", *a(11), "SELECT 2", "ROLLBACK TO s1"], SAID_NO), (1, ["SELECT 1", SHOW], now(11))], UNTOUCHED),
    ("a refused COMMIT keeps the savepoint",
     [(1, [ON, *a(21, 2), "SAVEPOINT s1", *a(11)], None), ("raw", 55, None), (1, ["COMMIT"], "refused"),
      (1, ["ROLLBACK TO s1"], "1 write"), (1, ["COMMIT"], "complete")], [(55, 100), (21, 200), UNTOUCHED[2]]),
    ("the journal is cut back too",
     [(1, [JOURNAL, ON, *a(7711), "SAVEPOINT s1", *a(7712)], None), (1, ["SAVEPOINT s2"], "set"), ("journal", "7712", True),
      (1, ["ROLLBACK TO s1"], "1 write"), ("journal", "7711", True), ("journal", "7712", False), (1, [*a(7713, 2), "COMMIT"], "complete")],
     [(7711, 100), (7713, 200), UNTOUCHED[2]]),
    ("the journal works again after COMMIT",
     [(1, [JOURNAL, ON, *a(11), "COMMIT", "SAVEPOINT s1"], "set"), (1, [*a(12), "ROLLBACK TO s1", *a(21, 2), "COMMIT"], "complete")],
     [(11, 100), (21, 200), UNTOUCHED[2]]),
    ("a journal switched on after it is refused",
     [(1, [ON, *a(11), "SAVEPOINT s1", JOURNAL, *a(12), "ROLLBACK TO s1"], "journal was switched.*" + SAID_NO), (1, [SHOW], now(12)),
      (1, ["ROLLBACK"], None)], UNTOUCHED),
    ("a killed program leaves nothing behind",
     [(1, [JOURNAL, ON, *a(11), "SAVEPOINT s1", *a(12), "ROLLBACK TO s1"], None), ("kill", None, None), (2, a(12), "Replaced")],
     [(12, 100), *UNTOUCHED[1:]]),
    ("STOP_ON_ERROR stops at a wrong name", [("script", [ON, "ROLLBACK TO nosuch", *a(11), "COMMIT"], None)], UNTOUCHED),
]


def rows(program):
    out = program.say("SET DELETED ON", "SCAN", '? "ROW " + STR(A,6) + " " + STR(B,6)', "ENDSCAN")
    return [(int(x), int(y)) for x, y in re.findall(r"ROW +(\d+) +(\d+)", out)]


def run(engine, steps, want):
    from test_half_saved_transaction_cli import run as run_script
    from test_two_program_writes_cli import write_raw
    said, wrong = "", []
    with tempfile.TemporaryDirectory() as folder:
        fixture(engine, folder)
        programs = {1: Program(engine, folder), 2: Program(engine, folder)}
        for who, what, expected in steps:
            if who == "raw":
                write_raw(folder, what)
            elif who == "kill":
                programs[1].process.kill()
                programs.pop(1).process.communicate()
            elif who == "journal":
                found = any(what.encode().hex() in f.read_text().lower() for f in (Path(folder) / "dbf").glob("*.tbj"))
                if found != expected:
                    wrong.append(f"{what} {'not ' if expected else ''}in the journal")
            elif who == "script":
                slots = [f"SET PATH {s} {Path(folder).as_posix()}/{d}" for s, d in (("DBF", "dbf"), ("INDEXES", "indexes"), ("LMDB", "lmdb"))]
                said += run_script(engine, folder, [*slots, "STOP_ON_ERROR ERROR", "USE LU", *what])
            else:
                out = programs[who].say(*what)
                said += out
                if expected and not re.search(expected, out, re.S):
                    wrong.append(f"program {who} did not say '{expected}'")
        for p in programs.values():
            p.quit()
        three = Program(engine, folder)
        got = rows(three)
        three.quit()
    return got == want and not wrong, "; ".join([f"{got}", *wrong]), said


def main():
    engine = str(Path(sys.argv[1]).resolve())
    failed = 0
    for name, steps, want in CASES:
        ok, got, said = run(engine, steps, want)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}")
        if not ok and "-v" in sys.argv:
            print(said)
    print(f"{len(CASES) - failed} of {len(CASES)} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
