#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of a failed line inside a scripted SQL transaction, under --script and DOTSCRIPT
# project: project.x64base.runtime
# lane: stop_on_error
# owner: member.derald
# status: candidate
# entry: python src/tests/test_half_saved_transaction_cli.py <dottalkpp program>
# invoked_by: manual
"""A transaction in a script is saved whole or not at all.

A customer pays 4480: the bank goes up and what they owe goes down, in one
transaction. The second line is broken in several ways, and each case then
reads both tables back in a NEW process, so only what reached the disk counts.

    python3 src/tests/test_half_saved_transaction_cli.py <dottalkpp program>

Exit 0: every case held. Exit 1: at least one case was half saved.
The tables are TXHBANK and TXHOWED in dbf/sandbox; the test erases them.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

DATA = Path(__file__).resolve().parents[2] / "dottalkpp" / "data"
BANK, OWED = "TXHBANK", "TXHOWED"
SLOTS = ["SET PATH DBF dbf/sandbox", "SET PATH INDEXES indexes/sandbox", "SET PATH LMDB lmdb/sandbox"]
GOOD = f"UPDATE {OWED} SET AMT = AMT - 4480 WHERE ID = 1"
UNTOUCHED, PAID, HALF = (100.0, 4480.0), (4580.0, 0.0), (4580.0, 4480.0)

# name, first line of the script, how the transaction opens, its second change, its end, what must be on disk
CASES = [
    ("both lines work", "STOP_ON_ERROR OFF", "BEGIN", GOOD, "COMMIT", PAID),
    ("both lines work, STOP_ON_ERROR on", "STOP_ON_ERROR ERROR", "BEGIN", GOOD, "COMMIT", PAID),
    ("rolled back", "STOP_ON_ERROR OFF", "BEGIN", GOOD, "ROLLBACK", UNTOUCHED),
    ("never committed", "STOP_ON_ERROR OFF", "BEGIN", GOOD, "ECHO no commit", UNTOUCHED),
    ("wrong column", "STOP_ON_ERROR OFF", "BEGIN", f"UPDATE {OWED} SET NOSUCH = 0 WHERE ID = 1", "COMMIT", UNTOUCHED),
    ("value does not fit", "STOP_ON_ERROR OFF", "BEGIN", f"UPDATE {OWED} SET AMT = 99999999999 WHERE ID = 1", "COMMIT", UNTOUCHED),
    ("misspelled UPDATE", "STOP_ON_ERROR OFF", "BEGIN", f"UPDTE {OWED} SET AMT = 0 WHERE ID = 1", "COMMIT", UNTOUCHED),
    ("wrong column, STOP_ON_ERROR on", "STOP_ON_ERROR ERROR", "BEGIN", f"UPDATE {OWED} SET NOSUCH = 0 WHERE ID = 1", "COMMIT",
     UNTOUCHED),
    ("misspelled BEGIN, STOP_ON_ERROR on", "STOP_ON_ERROR ERROR", "BEGN", GOOD, "COMMIT", UNTOUCHED),
    # The control: turning the refusal off brings the half save back.
    ("wrong column, SET TXNABORT OFF", "SET TXNABORT OFF", "BEGIN",
     f"UPDATE {OWED} SET NOSUCH = 0 WHERE ID = 1", "COMMIT", HALF),
]


def run(engine, folder, lines, nested=False):
    path = Path(folder) / "step.dts"
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    if nested:                                       # the same lines, through DOTSCRIPT
        outer = Path(folder) / "outer.dts"
        outer.write_text(f"DOTSCRIPT {path.as_posix()}\n", encoding="utf-8")
        path = outer
    done = subprocess.run([engine, "--script", str(path)], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True,
                          text=True, encoding="utf-8", errors="replace", timeout=60)
    return done.stdout


def make(table, amount):
    return [f"ERASE TABLE {table} CONFIRM", f"CREATE X64 {table} (ID N(6,0), AMT N(10,2))", "APPEND",
            'REPLACE ID WITH "1"', f'REPLACE AMT WITH "{amount}"', "CLOSE"]


def main():
    engine = str(Path(sys.argv[1]).resolve())
    opened = ["SELECT 1", f"USE {BANK}", "SELECT 2", f"USE {OWED}", "SET MODE SQL"]
    failed = 0
    with tempfile.TemporaryDirectory() as folder:
        for nested in (False, True):
            for name, setup, begin, second, end, want in CASES:
                run(engine, folder, [*SLOTS, *make(BANK, "100.00"), *make(OWED, "4480.00")])
                said = run(engine, folder, [setup, *SLOTS, *opened, begin,
                                            f"UPDATE {BANK} SET AMT = AMT + 4480 WHERE ID = 1", second, end], nested)
                out = run(engine, folder, [*SLOTS, *opened, f"SELECT ID, AMT FROM {BANK}", f"SELECT ID, AMT FROM {OWED}"])
                got = tuple(float(v) for v in re.findall(r"^1 \| (-?[\d.]+)", out, re.M))
                ok = got == want
                failed += not ok
                print(f"{'ok  ' if ok else 'FAIL'} {'DOTSCRIPT' if nested else '--script '} {name}: bank, owed = {got}"
                      + ("" if ok else f", expected {want}" + ("  <- HALF SAVED" if got == HALF else "")))
                if not ok and "-v" in sys.argv:
                    print(said)
        run(engine, folder, [*SLOTS, f"ERASE TABLE {BANK} CONFIRM", f"ERASE TABLE {OWED} CONFIRM"])
    print(f"{2 * len(CASES) - failed} of {2 * len(CASES)} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
