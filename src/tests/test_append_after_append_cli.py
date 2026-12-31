#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of APPEND n after a command that left an empty index manager on the table: still fast, same rows
# project: project.x64base.runtime
# lane: bulk_write
# owner: member.derald
# status: candidate
# entry: python src/tests/test_append_after_append_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_append_after_append_test
"""APPEND n is as fast after a single APPEND as on a table just opened, and it writes the same rows.

One APPEND or a SET ORDER TO 0 leaves an index manager without an index on the table. Until 2026-12-30 the next APPEND n
took that for an index and wrote row by row: 1.9 s for 2000 rows instead of 0.01 s. A table with a real index must
still get every new row into that index.

    python3 src/tests/test_append_after_append_cli.py <dottalkpp program>

--rows-only leaves the CNX case out, for a build without indexes. Exit 0: every case held. Everything is written to a temporary folder.
"""
import re
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_two_program_writes_cli import Program  # noqa: E402

ROWS = 2000
LIMIT = 0.8  # seconds
TRIES = 3
FORMATS = ("X64", "VFP", "FOX26")
# What came before APPEND n; each leaves an empty manager.
BEFORE = {"APPEND": ["APPEND"], "SET ORDER TO 0": ["APPEND", "CLOSE", "USE T", "SET ORDER TO 0"],
          "APPEND and REPLACE": ["APPEND", "REPLACE N WITH 7"]}


def main():
    engine = str(Path(next(a for a in sys.argv[1:] if a != "--rows-only")).resolve())
    results = []

    def check(name, ok, why=""):
        results.append(ok)
        print(("ok   " if ok else "LOST ") + name + ("" if ok else f" ({why})"))

    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home:
        for sub in ("dbf", "indexes", "lmdb"):
            (Path(home) / sub).mkdir()
        p = Program(engine, home, table=None)
        for fmt in FORMATS:
            for what, lines in BEFORE.items():
                # A busy machine can stall once; the slow path is slow every time. So the best of three tries counts.
                for _ in range(TRIES):
                    p.say(f"CREATE {fmt} T (N N(6), C C(8))", *lines)
                    start = time.perf_counter()
                    p.say(f"APPEND {ROWS}")
                    took = time.perf_counter() - start
                    p.say("CLOSE", "USE T NOINDEX")
                    said = p.say('? "ROWS=" + LTRIM(STR(RECCOUNT()))', "CLOSE", "ERASE T CONFIRM")
                    rows = re.search(r"ROWS=(\d+)", said)
                    right = bool(rows) and int(rows[1]) == ROWS + 1
                    if took < LIMIT or not right:
                        break
                check(f"{fmt}: APPEND {ROWS} after {what}", took < LIMIT and right,
                      f"{took:.2f} s, {rows and rows[1]} rows")
        if "--rows-only" not in sys.argv:
            # A real index: the new rows must be in it.
            p.say("CREATE VFP K (N N(6), C C(8))", "APPEND", "REPLACE N WITH 5", "CNX CREATE", "CNX ADDTAG N", "REBUILD", "SET CNX",
                  "SET ORDER TAG N", "APPEND", "APPEND 3", "GO 4", "REPLACE N WITH 1")
            said = p.say("LIST ALL")
            order = re.findall(r"^ +(\d) +(\d?)", said, re.M)
            check("a table with an index keeps it current",
                  "ORDER" in said and sorted(r for r, _ in order) == list("12345") and
                  order.index(("4", "1")) < order.index(("1", "5")), said[-600:])
        p.quit()
    print(f"{sum(results)} of {len(results)} cases held")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
