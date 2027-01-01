#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI check that the engine runs the Dot conformance programs as the reference says
# project: project.x64base.dotscript
# lane: AIF-224
# owner: member.derald
# status: experimental
# entry: python src/tests/test_dot_programs_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_dot_programs_cli_test (builds with DOTTALK_COMPONENT_DOT)
"""The Dot test programs give their expected results in the engine (AIF-224).

    python3 src/tests/test_dot_programs_cli.py <dottalkpp program>

The programs are those of docs/maintenance/lanes/dot_language/conformance, which
dot_model.py also runs. LATER lists the parts that the engine does not have yet.
"""
import csv
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

SUITE = Path(__file__).resolve().parents[2] / "docs/maintenance/lanes/dot_language/conformance"
ANSI = re.compile(r"\x1b\[[0-9;]*m")
ERROR = re.compile(r"DOT: (\S+):(\d+): error (\w+): (.+)")
# Not built yet: the check must refuse these programs and name the part.
LATER = {"row_class": "CLASS", "row_changed": "CLASS", "field_clash": "CLASS", "inherit": "CLASS", "campus": "CLASS",
         "bicycle": "WALK", "shared_part": "WALK", "tree_loop": "WALK", "tree_depth": "WALK",
         "transaction": "TRANSACTION", "transaction_nested": "TRANSACTION"}


def main():
    engine = str(Path(sys.argv[1]).resolve())
    total = failed = 0
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp).resolve() / "data"
        scripts = data / "scripts"
        scripts.mkdir(parents=True)

        def run(lines=(), args=()):
            env = {k: v for k, v in os.environ.items() if k != "DOTTALK_ERRORSTOP"}
            env["DOTTALK_DATA"] = data.as_posix()
            done = subprocess.run([engine, *args], cwd=data, input="\n".join([*lines, "QUIT"]) + "\n",
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                  encoding="utf-8", errors="replace", timeout=120, env=env)
            return ANSI.sub("", done.stdout).replace("\r", "")

        def check(name, wrong, said):
            nonlocal total, failed
            total += 1
            if wrong:
                failed += 1
                print("--- FAILED CASE: " + name, *wrong, said, sep="\n")

        def dot(text, *before):
            """What a program prints, between two marks."""
            (scripts / "probe.prg").write_text("DOT 1.0\n" + text, encoding="utf-8", newline="\n")
            return between(run([*before, '? "MARK" + "1"', "DO probe", '? "MARK" + "2"']))

        def between(said):
            part = said.split("MARK1\n", 1)[-1].split("MARK2", 1)[0]
            return re.sub(r"(?m)^(?:\. )+", "", part).strip("\n").split("\n")

        # ---- the tables of the conformance programs ------------------------------
        lines = []
        for table in ("STUDENTS", "ENROLL"):
            with (SUITE / "tables" / (table + ".csv")).open(encoding="utf-8") as f:
                columns, *records = csv.reader(f)
            columns = [c.split(":") for c in columns]
            size = {"C": "C(12)", "D": "D", "N": "N(8,2)"}
            lines.append(f"CREATE X64 {table} (" + ", ".join(f"{c} {size[t]} NULL" for c, t in columns) + ")")
            for record in records:
                values = ["NULL" if v == ".NULL." else v if t == "N" else "'" + v.replace("'", "''") + "'"
                          for v, (_, t) in zip(record, columns)]
                lines.append(f"SQLSEL INSERT INTO {table} ({', '.join(c for c, _ in columns)}) VALUES ({', '.join(values)})")
        lines += ["CREATE X64 NOTED (ID N(4,0), BODY M, WHEN_AT T, OKAY L)",
                  "SQLSEL INSERT INTO NOTED (ID, BODY, WHEN_AT, OKAY) VALUES (1, 'a long note', '2027-01-31 10:20:30', .T.)",
                  "SQLSEL INSERT INTO NOTED (ID) VALUES (2)"]
        made = run(lines)
        if made.count("INSERT affected 1 row(s)") != 8:
            print("--- the tables could not be made", made, sep="\n")
            return 1
        opened = ("USE STUDENTS", "SELECT 1", "USE ENROLL")

        # ---- the conformance programs ------------------------------------------
        rows = [r for r in csv.DictReader((SUITE / "CONFORMANCE.csv").open(encoding="utf-8")) if r["kind"] != "engine"]
        for row in rows:
            name = row["id"]
            (scripts / (name + ".prg")).write_bytes((SUITE / "programs" / (name + ".prg")).read_bytes())
            got = between(run([*(opened if name != "grades" else ()), '? "MARK" + "1"', "DO " + name, '? "MARK" + "2"']))
            found = [ERROR.fullmatch(line) for line in got]
            if name in LATER:
                wrong = [] if found[0] and any(m and m[3] == "DOT_NOT_BUILT" and m[4].startswith(LATER[name]) for m in found) else ["not refused as not built"]
            elif row["kind"] == "refuse":
                ids = [f"{m[3]}:{m[2]}" if m else "?" for m in found]
                wrong = [] if sorted(ids) == sorted(row["expect"].split()) else ["expected: " + row["expect"], "got: " + " ".join(ids)]
            else:
                want = (SUITE / "expected" / (name + ".out")).read_text(encoding="utf-8").rstrip("\n").split("\n")
                wrong = [f"line {i + 1}: expected {w!r}, got {g!r}" for i, (w, g) in
                         enumerate(zip(want + [None] * len(got), got + [None] * len(want))) if w != g][:5]
            check(name, wrong, "\n".join(got))

        # ---- what the model cannot show ------------------------------------------
        def gives(name, want, text, *before):
            got = dot(text, *before)
            check(name, [] if got == want else [f"expected {want!r}"], "\n".join(got))

        caught = lambda text: "TRY\n" + text + "\nCATCH e\n? e.Code\nENDTRY\n"

        gives("built-ins", ["5.25 -3 3 2.35 -3", "2 -1 -2 1.5 2", "1 1.4142135624", "bcd 3", "2027 20270131", "12.5", ".T. .F."],
              """? ABS(-5.25), INT(-3.7), INT(3.7), ROUND(2.345, 2), ROUND(-2.5, 0)
? CEILING(1.2), CEILING(-1.8), FLOOR(-1.2), MIN(3, 1.5), MAX(1.5, 2)
? MOD(10, 3), SQRT(2)
? SUBSTR("abcdef", 2, 3), LEN("abc")
? YEAR({^2027-01-31}), DTOS({^2027-01-31})
? VAL("12.50")
? EMPTY(""), EMPTY("a")
""")
        gives("built-ins and NULL", [".NULL. .NULL. 3 x .NULL. 1"],
              '? LEN(NULL), MIN(1, NULL), COALESCE(NULL, NULL, 3), NVL(NULL, "x"), NULLIF(1, 1.0), NULLIF(1, 2)\n')
        gives("built-ins refuse other kinds", ["DOT_TYPE"] * 3 + ["DOT_DIVIDE_ZERO"],
              caught("? LEN(5)") + caught('? ABS("5")') + caught("? UPPER({1})") + caught("? MOD(1, 0)"))
        gives("how many values a built-in takes", ["DOT: probe.prg:2: error FUNC_PARAM_COUNT: LEFT takes 2 argument(s) but got 1.",
                                                   "DOT: probe.prg:3: error FUNC_PARAM_COUNT: COALESCE takes 1+ argument(s) but got 0."],
              '? LEFT("a")\n? COALESCE()\n')
        gives("numbers stay exact", ["0.3 .T.", "99999999999999999999999999999999999999", "DOT_NUMBER_RANGE"],
              "? 0.1 + 0.2, 0.1 + 0.2 = 0.3\n? 99999999999999999999999999999999999998 + 1\n"
              + caught("? 99999999999999999999999999999999999999 + 1"))
        gives("dates move by whole days", ["2024-03-01 2023-12-31 366", "DOT_RANGE", "DOT_RANGE"],
              "? {^2024-02-29} + 1, {^2024-01-01} - 1, {^2025-01-01} - {^2024-01-01}\n"
              + caught("? {^2024-01-01} + 0.5") + caught("? {^9999-12-31} + 1"))
        gives("leaving TRY from a loop or a function", ["1", "3", "in", "DOT_THROWN after"],
              """FOR i = 1 TO 5
  TRY
    IF i = 2
      CONTINUE
    ENDIF
    IF i = 4
      EXIT
    ENDIF
    ? i
  CATCH e
    ? "wrong"
  ENDTRY
ENDFOR
? early()
TRY
  THROW "x"
CATCH e
  ? e.Code, "after"
ENDTRY
FUNCTION early()
  TRY
    RETURN "in"
  CATCH e
    ? "wrong"
  ENDTRY
ENDFUNC
""")
        gives("THROW sends a caught error on", ["DOT: probe.prg:3: error MINE: text"],
              'TRY\nTHROW "text", "MINE"\nCATCH e\nTHROW e\nENDTRY\n')
        gives("arrays nested 50,000 deep", ["done .T."],
              "LOCAL a = {1}, b = {1}\nFOR i = 1 TO 50000\na = {a}\nb = {b}\nENDFOR\n? \"done\", a = b\n")
        gives("an array cannot hold itself", ["ARRAY_CYCLE"], "LOCAL a = {1, {2}}\n" + caught("a[2][1] = a"))
        for name, text in (("brackets", "? " + "(" * 100 + "1" + ")" * 100), ("signs", "? " + "- " * 100 + "1"), ("NOT", "? " + "NOT " * 100 + "TRUE"),
                           ("blocks", "IF TRUE\n" * 100 + "ENDIF\n" * 100), ("links", "LOCAL a\n? a" + "[1]" * 100)):
            got = dot(text + "\n")
            check("too deep: " + name, [] if len(got) == 1 and ": error DOT_NESTING: " in got[0] else ["no DOT_NESTING"], "\n".join(got))
        gives("62 brackets are not too deep", ["1"], "? " + "(" * 62 + "1" + ")" * 62 + "\n")
        gives("a long sum is not deep", ["5000"], "? " + "+ ;\n".join(["1"] * 5000) + "\n")
        gives("messages in the user's language", ["DOT: probe.prg:2: error DOT_DIVIDE_ZERO: Division durch null."], "? 1 / 0\n", "SET LANGUAGE TO de")

        # ---- queries and workspaces ------------------------------------------------
        gives("the kinds of a row", [".T. 2005-02-28 3.8 4.8 Ana.", "2027-01-31 10:20:30 .T. a long note", ".NULL. .NULL. .NULL."],
              """LOCAL a, b
USING WORKSPACE w
  OPEN TABLES STUDENTS, NOTED
  a = QUERY
    SELECT SID, FNAME, GPA, DOB FROM STUDENTS WHERE SID = 1
  ENDQUERY
  b = QUERY
    SELECT WHEN_AT, OKAY, BODY FROM NOTED ORDER BY ID
  ENDQUERY
ENDUSING
LOCAL r = a.First(), s = b.Row(2)
? r.SID = 1, r.DOB, r.GPA, r.GPA + 1, r.FNAME + "."
? b.First().WHEN_AT, b.First().OKAY, b.First().BODY
? s.WHEN_AT, s.OKAY, NULLIF(s.BODY, "")
""")
        gives("a memo in a result after another table took the area", ["a long note"],
              """LOCAL q
USING WORKSPACE w
  OPEN TABLES NOTED
  q = QUERY
    SELECT BODY FROM NOTED ORDER BY ID
  ENDQUERY
ENDUSING
USING WORKSPACE w
  OPEN TABLES STUDENTS
  ? q.First().BODY
ENDUSING
""")
        gives("results", ["0 .NULL.", "1", "ARRAY_INDEX_RANGE", "3 2", "1 10", "DOT_MEMBER", "DOT_TYPE", "SID"],
              """LOCAL none = QUERY
  SELECT SID FROM STUDENTS WHERE SID = 99
ENDQUERY
? none.Count, none.First()
LOCAL q = QUERY
  SELECT S.SID, E.ENR_ID, E.SID FROM STUDENTS S JOIN ENROLL E ON E.SID = S.SID ORDER BY E.ENR_ID
ENDQUERY
? q.Row(1).Value("e.sid")
""" + caught("? q.Row(4)") + "? q.Count, q.Row(3).Value(\"S.SID\")\nFOR EACH r IN q\n? r.Value(\"S.SID\"), r.ENR_ID\nEXIT\nENDFOR\n"
              + caught("? q.Total") + caught("? q.First().Value(5)") + "? none.Columns[1]\n", *opened)
        nasty = ["'", "''", '"', "\\", "' OR 1 = 1 --", "x; DELETE FROM STUDENTS", ":sid", "/* */", "caf\u00e9", "a\nb", "", " x", ") ("]
        text = lambda s: " + CHR(10) + ".join("'" + part + "'" if '"' in part else '"' + part + '"' for part in s.split("\n"))
        gives("a bound text stays text", [".T. 1"] * len(nasty), "FUNCTION Echo(t)\nRETURN QUERY\nSELECT '[' + :t + ']' AS T FROM STUDENTS WHERE SID = 1\nENDQUERY\nENDFUNC\nLOCAL q\n"
              + "".join(f"q = Echo({text(s)})\n? q.First().T = \"[\" + {text(s)} + \"]\", q.Count\n" for s in nasty), *opened)
        gives("other bound values", ["1", "1", "0", "1", "1", "DOT_TYPE"],
              """FUNCTION Born(d)
RETURN QUERY
SELECT SID FROM STUDENTS WHERE DOB = :d
ENDQUERY
ENDFUNC
FUNCTION Gpa(g)
RETURN QUERY
SELECT SID FROM STUDENTS WHERE GPA = :g
ENDQUERY
ENDFUNC
? Born({^2005-02-28}).Count
""" + "? Gpa(3.8).Count\n? Gpa(NULL).Count\n? Gpa(-3.8 * -1).Count\n? Gpa(2.9).Count\n" + caught("? Gpa({1})"), *opened)
        gives("SQL that is refused", ["SQL_42S02", "SQL_42S22", "DOT: probe.prg:16: error SQL_42S02: table 'NOPE' is not open."],
              caught("LOCAL q = QUERY\nSELECT SID FROM NOPE\nENDQUERY")
              + caught("LOCAL p = QUERY\nSELECT NOPE FROM STUDENTS\nENDQUERY")
              + "LOCAL z = QUERY\nSELECT SID FROM NOPE\nENDQUERY\n", *opened)

        # However a block is left, the caller has its workspace, work area and tables back.
        def left(name, want, text):
            probe = ["WORKSPACE", "WORKSPACE CATALOG", "AREA", "? RECNO()"]
            (scripts / "probe.prg").write_text("DOT 1.0\n" + text, encoding="utf-8", newline="\n")
            said = run([*opened, "GO 2", '? "STATE" + "1"', *probe, '? "MARK" + "1"', "DO probe", '? "MARK" + "2"', *probe, '? "STATE" + "2"'])
            got = between(said)
            before = said.split("STATE1\n")[-1].split("MARK1")[0]
            after = said.split("MARK2\n")[-1].split("STATE2")[0]
            check("leaving USING: " + name, ([] if got == want else [f"expected {want!r}"])
                  + ([] if before == after and "ENROLL" in before else ["the caller's state has changed", before, after]), said)

        using = "USING WORKSPACE w\nOPEN TABLES STUDENTS, ENROLL\n"
        left("at its end", ["W", "DOT_CLOSED"], "LOCAL k\n" + using + "? w.Name\nk = w\nENDUSING\n" + caught("? k.Name"))
        left("the same name again", ["W", "W"], (using + "? w.Name\nENDUSING\n") * 2)
        left("with RETURN", ["2"], "? f()\nFUNCTION f()\n" + using + "TRY\nRETURN 2\nCATCH e\nENDTRY\nENDUSING\nENDFUNC\n")
        left("with EXIT and CONTINUE", ["3"], "FOR i = 1 TO 5\n" + using + "IF i < 3\nCONTINUE\nENDIF\n? i\nEXIT\nENDUSING\nENDFOR\n")
        left("with a caught error, two deep", ["DOT_DIVIDE_ZERO"],
             caught(using + "USING WORKSPACE v UNDER w\nOPEN TABLES ENROLL\n? 1 / 0\nENDUSING\nENDUSING"))
        left("with an error that nothing catches", ["DOT: probe.prg:4: error DOT_DIVIDE_ZERO: " + "Division by zero."], using + "? 1 / 0\nENDUSING\n")
        left("the nesting limit", ["DOT_WORKSPACE_LIMIT", ".T."],
             "PUBLIC deep = 0\n" + caught("Down()") + "? deep >= 30\nFUNCTION Down()\nUSING WORKSPACE w\ndeep = deep + 1\nDown()\nENDUSING\nENDFUNC\n")
        gives("a table that is open elsewhere", ["3 2", "DOT_TABLE_MEMO_TWICE"],
              "USING WORKSPACE w\nOPEN TABLES STUDENTS\nLOCAL q = QUERY\nSELECT SID FROM STUDENTS\nENDQUERY\nLOCAL p = QUERY\n"
              "SELECT SID FROM STUDENTS WHERE SID > 1\nENDQUERY\n? q.Count, p.Count\n" + caught("OPEN TABLES NOTED") + "ENDUSING\n",
              *opened, "SELECT 2", "USE NOTED")
        gives("a table that is not there", ["DOT_TABLE_MISSING"], "USING WORKSPACE w\n" + caught("OPEN TABLES NOPE") + "ENDUSING\n")

        for mode, want, ban in (("ERROR", "(STOP_ON_ERROR ERROR)", "AFTER-RAN"), ("OFF", "AFTER-RAN", "(STOP_ON_ERROR ERROR)")):
            (scripts / "broken.prg").write_text("DOT 1.0\n? 1 / 0\n", encoding="utf-8")
            (scripts / "caller.dts").write_text(f'STOP_ON_ERROR {mode}\nDO broken\n? "AFTER" + "-RAN"\n', encoding="utf-8")
            said = run(["DO caller"])
            check("the caller sees an uncaught error, STOP_ON_ERROR " + mode, [] if want in said and ban not in said else ["expected " + want], said)
        (scripts / "two.dts").write_text('DO probe\n? "NEXT" + "-RAN"\n', encoding="utf-8")
        (scripts / "probe.prg").write_text('DOT 1.0\n? "DOT" + "-RAN"\n', encoding="utf-8")
        log = scripts / "probe.log"
        said = run(["DO two", "TEST " + (scripts / "probe.prg").as_posix() + " " + log.as_posix()])
        check("a script goes on after a Dot program", [] if "DOT-RAN\nNEXT-RAN" in said else ["NEXT-RAN is missing"], said)
        check("TEST writes the log", [] if "DOT-RAN" in log.read_text(encoding="utf-8") else ["DOT-RAN is missing"], said)
    print(f"{total - failed} of {total} cases passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
