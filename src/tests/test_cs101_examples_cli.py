#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the check that every CS101 example in HELP /ED prints what its page says
# project: project.labtalk.campus
# lane: AIF-225
# owner: member.derald
# status: candidate
# entry: python src/tests/test_cs101_examples_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_cs101_examples_test
"""Runs the script of every Example in include/edref.hpp and compares its output.

The page's "You should see" block must equal what the script prints, line by
line, once the shell's own messages are taken out. Some answers are also worked
out here in Python, so a page and an engine that are wrong in the same way do
not pass. HELP itself is checked too: the page shows the command that runs the
example, and the concept it builds on points to it.

    python3 src/tests/test_cs101_examples_cli.py <dottalkpp program>

Everything runs in a temporary folder. Exit 0: every example held.
"""
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "fullstack_docs"))
from edrefcheck_v1 import parse_catalog  # noqa: E402

DATA = "dottalkpp/data/"
# What the shell says around an example. Anything else counts as output of the example.
SHELL = re.compile(
    r"VAR stored: |(LOOP|WHILE): buffering |END(LOOP|WHILE): |DOTSCRIPT: running "
    r"|SETPATH: |Closed\.$|REL: cleared all$|ERASE|  Deleted: |Created |Opened |Deleted visibility: "
    r"|Appended blank record |REPLACE: Replaced |Recno: |\d+ deleted$"
    r"|SQLSEL: expression projection |\d+ row\(s\) selected\.$|$")


def fib_calls(n):
    return 1 if n < 2 else 1 + fib_calls(n - 1) + fib_calls(n - 2)


def bubble(a):
    swaps = compares = 0
    for _ in range(len(a) - 1):
        for j in range(len(a) - 1):
            compares += 1
            if a[j] > a[j + 1]:
                a[j], a[j + 1] = a[j + 1], a[j]
                swaps += 1
    return [f"place {i}: {v}" for i, v in enumerate(a, 1)] + [f"compares: {compares}", f"swaps: {swaps}"]


def sqlite_says(script):
    """Ask SQLite the script's own queries about the script's own scores."""
    text = (ROOT / DATA / "scripts" / "cs101" / script).read_text(encoding="utf-8")
    db = sqlite3.connect(":memory:")
    db.execute("CREATE TABLE CS101SCR (SCORE INTEGER)")
    db.executemany("INSERT INTO CS101SCR VALUES (?)", [(s,) for s in re.findall(r"^REPLACE SCORE WITH (\d+)", text, re.M)])
    lines = []
    for query in re.findall(r"^SQLSEL (SELECT .+)$", text, re.M):
        rows = db.execute(query)
        lines.append(" | ".join(c[0] for c in rows.description))
        lines += [" | ".join(".NULL." if v is None else str(v) for v in row) for row in rows]
    return lines


WORKED_OUT = {
    "EX_VALUES": [f"each friend gets: {7 / 2}", f"apples left over: {7 % 2}", f"how many letters: {len('lovelace')}"],
    "EX_DECISIONS": ["95 gets: A", "87 gets: B", "70 gets: C", "12 gets: F"],
    "EX_LOOPS": [f"1 + 2 + ... + 10: {sum(range(1, 11))}", "3 rows of 4 seats: 12"],
    "EX_BITS": [f"13 in binary: {13:b}", f"the code of A: {ord('A')}", f"from A to a: {ord('a') - ord('A')}"],
    "EX_FUNCTIONS": ["5 * 4 * 3 * 2 * 1: 120", "the 10th Fibonacci number: 55", f"calls it took: {fib_calls(10)}"],
    "EX_SORTING": bubble([5, 1, 4, 2, 3]) + [f"compares for {n} items: {(n - 1) ** 2}" for n in (5, 50, 500)],
    "EX_STACKS": ["stack gives: blue", "queue gives: red", "still waiting: green"],
    "EX_CASE": sqlite_says("sql_case.dts"),
}


def run(program, lines):
    """Run command lines in a fresh data folder; return what was printed."""
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp) / "data"  # the program takes a folder of this name as its data root
        for name in ("dbf", "indexes", "lmdb"):
            (work / name / "sandbox").mkdir(parents=True)
        shutil.copytree(ROOT / DATA / "scripts" / "cs101", work / "scripts" / "cs101")
        (work / "run.dts").write_text("\n".join(["SET ECHO OFF", *lines, ""]), encoding="utf-8")
        done = subprocess.run([program, "--script", str(work / "run.dts")], cwd=work, stdin=subprocess.DEVNULL,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
        return done.stdout.decode("utf-8", "replace").replace("\r", "")


def page_block(text):
    """The lines under "You should see", without their indent."""
    block = text.split("You should see\n", 1)[1].split("\n\n", 1)[0]
    return [line.strip() for line in block.splitlines()]


def printed(output):
    body = output.split("DOTSCRIPT: running ", 1)[-1].split("\n", 1)[-1].split("SHUTDOWN:", 1)[0]
    lines = [re.sub(r"^(\. ?)+", "", line).rstrip() for line in body.splitlines()]
    return [line for line in lines if not SHELL.match(line)]


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    program = str(Path(sys.argv[1]).resolve())
    _, entries = parse_catalog(ROOT / "include" / "edref.hpp")
    examples = [e for e in entries if e["kind"] == "Example"]
    bad = []
    if {e["topic"] for e in examples} != set(WORKED_OUT):
        bad.append("the examples in edref.hpp and the answers worked out here are not the same list")

    def check(e):
        topic = e["topic"]
        command = "DOTSCRIPT " + e["script_ref"][len(DATA):]
        want = page_block(e["summary"])
        got = printed(run(program, [command]))
        faults = []
        if got != want:
            faults.append(f"the page says {want}\n      the run says {got}")
        if topic == "EX_CASE" and got != WORKED_OUT[topic]:
            faults.append(f"SQLite says {WORKED_OUT[topic]}\n      the run says {got}")
        faults += [f"not printed, but worked out here: {a}" for a in WORKED_OUT.get(topic, ["?"]) if a not in got]
        page = run(program, [f"HELP /ED {topic}"])
        if command not in page:
            faults.append("HELP does not show how to run it")
        if "such as VAR stored:" not in page:
            faults.append("HELP does not say that the shell prints lines of its own")
        concept = e["prereq"].split(",")[0].strip()
        if f"HELP /ED {topic}" not in run(program, [f"HELP /ED {concept}"]):
            faults.append(f"HELP /ED {concept} does not point to it")
        return topic, faults

    with ThreadPoolExecutor(4) as pool:
        for topic, faults in pool.map(check, examples):
            print(f"{'FAIL' if faults else 'ok  '} {topic}")
            for fault in faults:
                print("      " + fault)
            bad += faults
    print(f"{len(examples)} examples, {len(bad)} fault(s)")
    return 1 if bad or not examples else 0


if __name__ == "__main__":
    sys.exit(main())
