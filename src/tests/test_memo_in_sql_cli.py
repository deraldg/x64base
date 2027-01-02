#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI check that SQLSEL reads a memo's text, never its object number, in joins, UPDATE, DELETE and ORDER BY
# project: project.x64base.runtime
# lane: DQ-0466
# owner: member.derald
# status: candidate
# entry: python src/tests/test_memo_in_sql_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_memo_in_sql_test
"""A memo cell holds the number of an object in the memo file. SQLSEL used that number
as the memo's value in a join, in the WHERE and SET of an UPDATE, in the WHERE of a
DELETE and in ORDER BY (DQ-0466). The ODBC and SQL server side is
bindings/odbc/tests/memo_write_test.cpp.

    python3 src/tests/test_memo_in_sql_cli.py <dottalkpp program>
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROWS = "SELECT ID, NAME, NOTES FROM T ORDER BY ID"
MAKE = ["CREATE X64 T (ID N(5), NAME C(20) NULL, NOTES M NULL, PIC W NULL)"] + [
    f"SQLSEL INSERT INTO T (ID, NAME, NOTES, PIC) VALUES ({row})" for row in
    ("1, 'a', 'zebra', X'010203'", "2, 'b', 'second', NULL", "3, 'c', NULL, NULL", "4, 'd', 'apple', NULL")]
START = ["1|a|zebra", "2|b|second", "3|c|.NULL.", "4|d|apple"]

# name, the statements before, the SELECT, its rows
CASES = [
    ("a join shows the text", [], "SELECT a.ID, b.NOTES FROM T a JOIN T b ON a.ID = b.ID",
     ["1|zebra", "2|second", "3|.NULL.", "4|apple"]),
    ("a join on a memo", [], "SELECT a.ID, b.ID FROM T a JOIN T b ON a.NOTES = b.NOTES ORDER BY a.ID", ["1|1", "2|2", "4|4"]),
    ("a memo in the WHERE of a join", [], "SELECT a.ID FROM T a JOIN T b ON a.ID = b.ID WHERE b.NOTES = 'second'", ["2"]),
    ("no row is found by a memo's number", [],
     "SELECT a.ID FROM T a JOIN T b ON a.ID = b.ID WHERE b.NOTES IN ('1', '2', '3', '4', '5')", []),
    ("ORDER BY a memo", [], "SELECT ID FROM T WHERE NOTES IS NOT NULL ORDER BY NOTES", ["4", "2", "1"]),
    ("SET from the memo itself", ["UPDATE T SET NOTES = NOTES + ' more' WHERE ID = 2"], ROWS,
     [START[0], "2|b|second more", *START[2:]]),
    ("SET a text field from a memo", ["UPDATE T SET NAME = UPPER(NOTES) WHERE ID = 2"], ROWS, [START[0], "2|SECOND|second", *START[2:]]),
    ("SET from a NULL memo", ["UPDATE T SET NOTES = NOTES + 'x' WHERE ID = 3"], ROWS, START),
    ("SET from the length of a BLOB", ["UPDATE T SET NAME = 'bytes ' + STR(LENGTH(PIC), 1) WHERE ID = 1"], ROWS, ["1|bytes 3|zebra", *START[1:]]),
    ("UPDATE finds a memo's text", ["UPDATE T SET NAME = 'hit' WHERE NOTES LIKE 'sec%'"], ROWS, [START[0], "2|hit|second", *START[2:]]),
    ("UPDATE does not find a number", ["UPDATE T SET NAME = 'no' WHERE NOTES IN ('1', '2', '3', '4', '5')"], ROWS, START),
    ("DELETE finds a memo's text", ["DELETE FROM T WHERE NOTES = 'second'"], ROWS, [START[0], *START[2:]]),
    ("DELETE does not find a number", [f"DELETE FROM T WHERE NOTES = '{n}'" for n in range(1, 6)], ROWS, START),
    ("a transaction reads what it changed",
     ["BEGIN", "UPDATE T SET NOTES = NOTES + ' t1' WHERE ID = 2", "UPDATE T SET NOTES = NOTES + ' t2' WHERE NOTES = 'second t1'",
      "INSERT INTO T (ID, NOTES) VALUES (5, 'new')", "UPDATE T SET NOTES = NOTES + 'er', NAME = NOTES WHERE NOTES = 'new'",
      "DELETE FROM T WHERE NOTES = 'apple'", "COMMIT"], ROWS, [START[0], "2|b|second t1 t2", START[2], "5|new|newer"]),
    ("a transaction that is undone", ["BEGIN", "UPDATE T SET NOTES = NOTES + ' t1' WHERE ID = 2", "ROLLBACK"], ROWS, START),
    ("a join inside a transaction",
     ["BEGIN", "UPDATE T SET NOTES = NOTES + ' t1' WHERE ID = 2"], "SELECT b.NOTES FROM T a JOIN T b ON a.ID = b.ID WHERE a.ID = 2", ["second t1"]),
]
BROKEN = "the memo of record 2 could not be read, so nothing was changed"


def main():
    engine = str(Path(sys.argv[1]).resolve())
    failed = 0

    def run(data, lines):
        (data / "scripts").mkdir(parents=True, exist_ok=True)
        paths = []
        for folder in ("dbf", "indexes", "lmdb", "sys"):
            (data / folder).mkdir(exist_ok=True)
            paths.append(f"SET PATH {folder.upper()} {(data / folder).as_posix()}")
        (data / "scripts" / "t.dts").write_text("\n".join([*paths, *lines]) + "\n", encoding="ascii")
        env = {k: v for k, v in os.environ.items() if k != "DOTTALK_ERRORSTOP"}
        done = subprocess.run([engine, "--script", (data / "scripts" / "t.dts").as_posix()], cwd=data, env=env,
                              stdin=subprocess.DEVNULL, capture_output=True, timeout=120)
        return re.sub(r"\x1b\[[0-9;]*m", "", done.stdout.decode("utf-8", "replace")).replace("\r", "")

    def check(name, got, want, text):
        nonlocal failed
        if got == want:
            print("PASS", name)
            return
        failed += 1
        print(f"FAIL {name}\n  got  {got}\n  want {want}\n{text}")

    def rows_of(text):
        """The rows of the last SELECT: what follows its heading, up to the count."""
        lines = re.sub(r"(?m)^(?:\. |sql> )+", "", text[text.rindex("== rows"):]).splitlines()
        end = next((i for i, line in enumerate(lines) if re.match(r"\d+ row\(s\) selected", line)), 0)
        kept = [re.sub(r"\s*\|\s*", "|", line.strip()) for line in lines[1:end]]
        return [line for line in kept if line and not line.startswith(("SQLSEL:", ";"))][1:]

    with tempfile.TemporaryDirectory() as tmp:
        for i, (name, before, select, want) in enumerate(CASES):
            text = run(Path(tmp).resolve() / f"c{i}",
                       [*MAKE, "SET MODE SQL", *(f"SQLSEL {s}" for s in before), 'ECHO == rows', f"SQLSEL {select}"])
            check(name, rows_of(text), want, text)

        # A memo whose number names nothing: what needs it is refused, the rest goes on.
        data = Path(tmp).resolve() / "broken"
        run(data, MAKE)
        table = next(p for p in (data / "dbf").iterdir() if p.name.lower() == "t.dbf")
        raw = bytearray(table.read_bytes())
        spot = raw.index(b"b" + b" " * 19) + 20   # the record of row 2: NAME C(20), then NOTES
        raw[spot:spot + 8] = (99999).to_bytes(8, "little")
        table.write_bytes(raw)
        text = run(data, ["USE T", "SQLSEL UPDATE T SET NAME = NOTES WHERE ID = 2", "SQLSEL DELETE FROM T WHERE NOTES LIKE 'z%'",
                          "SQLSEL UPDATE T SET NAME = NOTES WHERE ID = 4", "ECHO == rows", "SQLSEL SELECT ID, NAME FROM T ORDER BY ID"])
        check("a memo that cannot be read", (text.count("refused -- NOTES: " + BROKEN), rows_of(text)),
              (2, ["1|a", "2|b", "3|c", "4|apple"]), text)
        text = run(data, ["USE T", "SET MODE SQL", "SQLSEL UPDATE T SET NAME = 'NOTES' WHERE ID = 2",
                          "SQLSEL UPDATE T SET NAME = 'its NOTES' WHERE NAME = 'NOTES'", "ECHO == rows", "SQLSEL SELECT ID, NAME FROM T ORDER BY ID"])
        check("the field's name as a text", rows_of(text), ["1|a", "2|its NOTES", "3|c", "4|apple"], text)
        text = run(data, ["USE T", "SET MODE SQL", "SQLSEL BEGIN", "SQLSEL UPDATE T SET NOTES = 'mended' WHERE ID = 2",
                          "SQLSEL UPDATE T SET NAME = NOTES WHERE NOTES = 'mended'", "SQLSEL ROLLBACK",
                          "SQLSEL BEGIN", "SQLSEL DELETE FROM T WHERE ID = 2", "SQLSEL UPDATE T SET NAME = 'past' WHERE NOTES = 'apple'",
                          "SQLSEL ROLLBACK"])
        check("a transaction's own repair and delete", (text.count("staged 1 row"), text.count("could not be read")), (4, 0), text)
        text = run(data, ["USE T", "SQLSEL UPDATE T SET NOTES = 'again' WHERE ID = 2", "ECHO == rows", f"SQLSEL {ROWS}"])
        check("a new text repairs it", rows_of(text), [START[0], "2|its NOTES|again", START[2], "4|apple|apple"], text)
    print(f"test_memo_in_sql_cli: {'FAIL' if failed else 'PASS'}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
