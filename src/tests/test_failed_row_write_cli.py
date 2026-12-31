#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of a row write the disk refuses: the value shown, the file, and the next writes
# project: project.x64base.runtime
# lane: engine_integrity
# owner: member.derald
# status: candidate
# entry: python src/tests/test_failed_row_write_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_failed_row_write_test
"""A row write that failed has not happened, and does not happen later.

The running program is given a file size limit below the rows it writes, so the system refuses them as on a full disk.
Until 2026-12-31 the refused bytes stayed in the stream buffer: the screen showed the new value, and the file got it at the
next command once there was room again, or when the table was closed.

    python3 src/tests/test_failed_row_write_cli.py <dottalkpp program>

Linux only (prlimit). -v prints what the program said in a failed case. Exit 0: every case held. Everything is written to a
temporary folder.
"""
import re
import resource
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_two_program_writes_cli import Program  # noqa: E402

ROWS = 400                                   # so the last rows lie well behind LOW; locks and logs stay under it
LOW = 4096
ONE, TWO = ("", "ONE", False), ("", "TWO", False)
NEW = 'REPLACE C WITH "NEW"'

# name, what is typed while the disk refuses, what is typed once it does not, and the rows from ONE on afterwards.
# During the refusal rows ONE and TWO must read as they were. A number instead of LOW: that many bytes past the file's end.
CASES = [
    ("REPLACE", [NEW], [], [ONE, TWO], LOW),
    ("REPLACE, then another row", [NEW], [f"GO {ROWS}", 'REPLACE N WITH 7'], [ONE, ("7", "TWO", False)], LOW),
    ("MULTIREP", ['MULTIREP C WITH "NEW", N WITH 8'], [], [ONE, TWO], LOW),
    ("DELETE", ["DELETE"], [f"GO {ROWS - 1}", "REPLACE N WITH 7"], [("7", "ONE", False), TWO], LOW),
    ("APPEND", ["APPEND"], ["APPEND", NEW], [ONE, TWO, ("", "NEW", False)], LOW),
    ("APPEND cut off inside the row", ["APPEND"], ["APPEND", NEW], [ONE, TWO, ("", "NEW", False)], 5),
    ("APPEND 3 cut off inside the second row keeps the first", ["APPEND 3"], ["APPEND", NEW],
     [ONE, TWO, ("", "", False), ("", "NEW", False)], 20),
    # The first row goes on its own; the other 4999 are one write, and all of that is taken back.
    ("APPEND 5000 cut off keeps the first", ["APPEND 5000"], ["APPEND", NEW], [ONE, TWO, ("", "", False), ("", "NEW", False)], 20000),
    ("COMMIT given again finishes", ["TABLE BUFFER ON PERSISTENT", NEW, "COMMIT"], ["COMMIT"], [("", "NEW", False), TWO], LOW),
]


def in_file(path):
    """The rows from ONE on, the count in the header, and whether the file ends right behind the rows."""
    data = path.read_bytes()
    count, start, size = struct.unpack("<IHH", data[4:12])
    tail = data[start + count * size:]
    rows = [data[start + i * size:start + (i + 1) * size] for i in range(ROWS - 2, count)]
    return [(r[1:7].decode().strip(), r[7:15].decode().strip(), r[:1] == b"*") for r in rows], tail in (b"", b"\x1a")


def main():
    engine = str(Path(next(a for a in sys.argv[1:] if not a.startswith("-"))).resolve())
    held = 0
    show = [x for r in (ROWS - 1, ROWS) for x in (f"GO {r}", '? "ROW=" + TRIM(C) + "," + LTRIM(STR(N)) + "."', "? DELETED()")]
    for fmt in ("VFP", "X64"):
        for name, refused, after, want, limit in CASES:
            with tempfile.TemporaryDirectory() as home:
                for sub in ("dbf", "indexes", "lmdb"):
                    (Path(home) / sub).mkdir()
                p = Program(engine, home, table=None, restore_signals=False)   # so the limit's signal does not end it
                p.say(f"CREATE {fmt} T (N N(6), C C(8))", f"APPEND {ROWS}", f"GO {ROWS - 1}", 'REPLACE C WITH "ONE"', f"GO {ROWS}",
                      'REPLACE C WITH "TWO"', "CLOSE", "USE T", "SET DELETED OFF", f"GO {ROWS - 1}")
                table = next(Path(home).rglob("T.dbf"))
                top = limit if limit == LOW else table.stat().st_size + limit
                resource.prlimit(p.process.pid, resource.RLIMIT_FSIZE, (top, resource.RLIM_INFINITY))
                said = p.say(*refused) + "\n--\n"
                seen = p.say(*show, '? "COUNT=" + LTRIM(STR(RECCOUNT()))')
                resource.prlimit(p.process.pid, resource.RLIMIT_FSIZE, (resource.RLIM_INFINITY, resource.RLIM_INFINITY))
                said += seen + "\n--\n" + p.say(*after)
                p.quit()
                got, whole = in_file(table)
            screen = (re.findall(r"ROW=(\w*),", seen), re.findall(r"^\W*(\.[TF]\.)", seen, re.M), re.findall(r"COUNT=(\d+)", seen))
            ok = got == want and whole and screen == (["ONE", "TWO"], [".F.", ".F."], [str(ROWS - 3 + len(want) if after[:1] == ["APPEND"] else ROWS)])
            held += ok
            print(("ok   " if ok else "LOST ") + f"{fmt}: {name}" + ("" if ok else f"\n     screen {screen}\n     file   {got}, whole {whole}"))
            if not ok and "-v" in sys.argv:
                print(said)
        # Another program adds a row this one has not counted; the failed APPEND must not take it out of the count.
        with tempfile.TemporaryDirectory() as home:
            for sub in ("dbf", "indexes", "lmdb"):
                (Path(home) / sub).mkdir()
            one = Program(engine, home, table=None, restore_signals=False)
            one.say(f"CREATE {fmt} T (N N(6), C C(8))", f"APPEND {ROWS}", f"GO {ROWS - 1}", 'REPLACE C WITH "ONE"', f"GO {ROWS}",
                    'REPLACE C WITH "TWO"', "CLOSE", "USE T")
            two = Program(engine, home, table="T")
            two.say("APPEND", 'REPLACE C WITH "OTHER"')
            two.quit()
            resource.prlimit(one.process.pid, resource.RLIMIT_FSIZE, (LOW, resource.RLIM_INFINITY))
            one.say("APPEND")
            resource.prlimit(one.process.pid, resource.RLIMIT_FSIZE, (resource.RLIM_INFINITY, resource.RLIM_INFINITY))
            one.quit()
            got = in_file(next(Path(home).rglob("T.dbf")))
        ok = got == ([ONE, TWO, ("", "OTHER", False)], True)
        held += ok
        print(("ok   " if ok else "LOST ") + f"{fmt}: a row of another program stays" + ("" if ok else f"\n     {got}"))
    total = 2 * (len(CASES) + 1)
    print(f"{held} of {total} cases held")
    return 0 if held == total else 1


if __name__ == "__main__":
    sys.exit(main())
