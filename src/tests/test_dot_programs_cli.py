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
LATER = {"row_class": "CLASS", "row_changed": "CLASS", "field_clash": "CLASS",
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

        # ---- DO, and values and errors between the languages ---------------------------
        def file(name, text):
            (scripts / name).write_text(text, encoding="utf-8", newline="\n")

        def script(text, *before):
            """What lines at the prompt print."""
            return between(run([*before, '? "MARK" + "1"', *text.split("\n"), '? "MARK" + "2"']))

        def crosses(name, want, got):
            check(name, [] if got == want else [f"expected {want!r}"], "\n".join(got))

        file("my pay.prg", "DOT 1.0\nPARAMETERS year, dept\n? year, year + 1 = 2027, dept\n")
        file("pay WITH tax.prg", "DOT 1.0\n? \"tax\"\n")
        file("kinds.prg", "DOT 1.0\nPARAMETERS a\nFOR EACH v IN a\n? v\nENDFOR\n? a[1] = 7, a[2] IS NULL, a[3] + \"!\", NOT a[4], a[5][1]\na[1] = 99\n")
        file("plain.dts", '? "plain"\n')
        file("plain2.prg", '? "plain"\n')
        crosses("DO WITH", ["2026 .T. MATH"], script('VAR dept = "MATH"\nDO "my pay.prg" WITH 2026, $dept')[-1:])
        crosses("RUN WITH and a comment", ["2026 .T. a, WITH b"], script('RUN "my pay" WITH 2000 + 26, "a, WITH b" && note'))
        crosses("one value too few", ["DOT: my pay.prg:1: error FUNC_PARAM_COUNT: my pay.prg takes 2 argument(s) but got 1."], script('DO "my pay.prg" WITH 2026'))
        crosses("WITH in quotes is part of the name", ["tax"], script('DO "pay WITH tax.prg"'))
        crosses("one value of each kind", ["7", ".NULL.", "20270131", ".F.", "{array:1}", ".T. .T. 20270131! .T. 2.5", "7"],
                script('FUNCTION nothing()\nRETURN\nENDFUNC\nVAR a = {7, 0, "20270131", .F., {2.5}}\nVAR a[2] = nothing()\nDO kinds WITH $a\n? $a[1]')[-7:])
        for name in ("plain.dts", "plain2"):
            crosses("WITH on DotScript: " + name, ["WITH 1 cannot be passed between Dot and DotScript."], script(f"DO {name} WITH 1"))
            gives("WITH on DotScript, from Dot: " + name, ["DOT_CROSSING"], caught(f'DO "{name}" WITH 1'))
        said = run(['DO "my pay.prg" WITH 2026, "x" OUT ' + (scripts / "with.log").as_posix()])
        check("WITH and OUT", [] if "2026 .T. x" in (scripts / "with.log").read_text(encoding="utf-8") else ["no log"], said)
        said = script("DO plain WITH")
        check("WITH without a value", [] if "plain" not in said else ["the script ran"], "\n".join(said))
        file("change.prg", "DOT 1.0\nPARAMETERS list, what\nAdd()\nlist[1] = 5\n? what\nFUNCTION Add()\nlist[2] = list[2] + 1\nENDFUNC\n")
        gives("from Dot to Dot", ["5 .F. 2026-02-03", "x", "after 5 3"],
              'LOCAL a = {1, 2}\nDO "my pay.prg" WITH 5, {^2026-02-03}\nDO change WITH a, "x"\n? "after", a[1], a[2]\n')
        file("bad.prg", "DOT 1.0\n\n? 1 / 0\n")
        file("unread.prg", "DOT 1.0\n? nope\n")
        gives("errors of a called Dot program", ["DOT_DIVIDE_ZERO bad.prg 3", "DOT_NAME_UNKNOWN unread.prg 2", "DOT: bad.prg:3: error DOT_DIVIDE_ZERO: Division by zero."],
              "".join(f"TRY\nDO {f}\nCATCH e\n? e.Code, e.File, e.Line\nENDTRY\n" for f in ("bad", "unread")) + "DO bad\n")
        gives("files that do not start", ["DOT_FILE_MISSING", "DOT_FILE_RUNNING"], caught("DO nowhere") + caught("DO probe"))
        file("fails.dts", "USE NOWHERE\n")
        got = dot("TRY\nDO fails\nCATCH e\n? e.Code, e.Line\nENDTRY\nDO plain\n? \"end\"\n")
        check("an error of a script is caught", [] if re.fullmatch(r"0x[0-9A-F]{8} 3", next((g for g in got if g.startswith("0x")), "")) and got[-2:] == ["plain", "end"]
              else ["no code"], "\n".join(got))
        file("handles.prg", "DOT 1.0\n" + caught("DO fails") + caught("? 1 / 0") + caught("DO bad") + caught("LOCAL q = QUERY\nSELECT X FROM NOPE\nENDQUERY"))
        file("caller.dts", 'STOP_ON_ERROR ERROR\nDO handles\n? "AFTER" + "-RAN"\n')
        said = run(["DO caller"])
        check("a caught error does not stop the calling script", [] if "AFTER-RAN" in said else ["AFTER-RAN is missing"], said)
        file("scope.dts", '? $x\nVAR leak = 5\n')
        file("other.prg", "DOT 1.0\n? y\n")
        got = dot("LOCAL x = \"SECRET\"\nPUBLIC y = 2\nDO scope\nDO other\n")
        check("locals and globals stay", [] if not any("SECRET" in g for g in got) and "error DOT_NAME_UNKNOWN" in got[-1] else ["seen"], "\n".join(got))

        # ---- classes ---------------------------------------------------------------
        counter = """CLASS Base
DATA n = 1
DATA list = {1}
PROPERTY Twice = THIS.n * 2
METHOD Init(n)
THIS.n = n
ENDMETHOD
METHOD Add(k)
THIS.n = THIS.n + k
RETURN THIS
ENDMETHOD
METHOD Down(k)
IF k > 0
RETURN THIS.Down(k - 1)
ENDIF
RETURN "bottom"
ENDMETHOD
METHOD Same(o)
RETURN o.n
ENDMETHOD
METHOD Touch(o)
o.n = 0
ENDMETHOD
METHOD Fail()
RETURN 1 / 0
ENDMETHOD
ENDCLASS
CLASS Middle INHERITS Base
DATA more = THIS.n + 1
ENDCLASS
CLASS Last INHERITS Middle
DATA n = 7
PROPERTY Twice = "twice " + STR(THIS.more, 2)
METHOD Add(k)
SUPER.Add(k * 10)
RETURN THIS
ENDMETHOD
METHOD Oops()
RETURN SUPER.Nowhere()
ENDMETHOD
ENDCLASS
"""
        gives("objects", ["5 10 {Base}", "12", "25 twice  2 {Last}", "1 {array:2}"],
              'LOCAL a = Base(5)\n? a.n, a.Twice, a\na.Add(3).Add(4)\n? a.n\nLOCAL b = Last(5)\nb.Add(2)\n? b.n, b.Twice, b\n'
              'LOCAL c = Base(1)\nLOCAL l = c.list\nl[1] = {1, 2}\n? c.n, c.list[1]\n' + counter)
        gives("what an object refuses", ["DOT_MEMBER", "DOT_MEMBER", "DOT_MEMBER", "DOT_MEMBER", "DOT_MEMBER", "DOT_READ_ONLY", "DOT_READ_ONLY", "DOT_READ_ONLY",
                                         "FUNC_PARAM_COUNT", "FUNC_PARAM_COUNT", "DOT_NULL_OBJECT", "DOT_DIVIDE_ZERO", "DOT_MEMBER", "FUNC_DEPTH", "bottom", "5"],
              "LOCAL a = Base(5)\nLOCAL b = Last(6)\nLOCAL z\n" + "".join(caught(t) for t in (
                  "? a.Nope", "? a.Nope()", "? a.Add", "? a.n()", "a.Nope = 1", "a.n = 1", "a.Twice = 1", "a.Touch(b)", "a = Base()", "a.Add()", "z.Add(1)", "a.Fail()",
                  "b.Oops()", "? a.Down(1000)", "? a.Down(999)", "? b.Same(a)")) + counter)
        gives("SUPER in DATA is the parent of its own class", ["one"], 'LOCAL o = C()\n? o.d\nCLASS A\nMETHOD m()\nRETURN "one"\nENDMETHOD\nENDCLASS\n'
              'CLASS B INHERITS A\nDATA d = SUPER.m()\nMETHOD m()\nRETURN "two"\nENDMETHOD\nENDCLASS\nCLASS C INHERITS B\nENDCLASS\n')
        gives("a class itself has no members", ["DOT_MEMBER", "DOT_MEMBER"], caught("? Base.n") + caught("? Base.Find(1)") + counter)
        gives("an error says where", ["DOT: probe.prg:28: error DOT_DIVIDE_ZERO: Division by zero."], "LOCAL a = Base(1)\na.Fail()\n" + counter)
        refused = lambda got: [m and m[1] + ":" + m[2] + ":" + m[3] for m in map(ERROR.fullmatch, got)]
        def refuses(name, want, text):
            got = dot(text)
            check(name, [] if refused(got) == want else [f"expected {want!r}"], "\n".join(got))
        refuses("names of members", ["probe.prg:4:FUNC_NAME_CONFLICT", "probe.prg:9:FUNC_NAME_CONFLICT", "probe.prg:10:FUNC_NAME_CONFLICT"],
                "CLASS A\nDATA x\nPROPERTY x = 1\nMETHOD m()\nENDMETHOD\nENDCLASS\nCLASS B INHERITS A\nDATA m\nPROPERTY x = 2\nENDCLASS\n")
        refuses("places of THIS and SUPER", ["probe.prg:2:DOT_CONTEXT", "probe.prg:3:DOT_CONTEXT", "probe.prg:6:DOT_SYNTAX", "probe.prg:10:DOT_CONTEXT"],
                "? THIS.x\n? SUPER.f()\nCLASS A\nMETHOD m()\nRETURN SUPER\nENDMETHOD\nENDCLASS\nFUNCTION f()\nRETURN THIS\nENDFUNC\n")
        refuses("parts of a class for later", ["probe.prg:2:DOT_NOT_BUILT"], "CLASS B\nTREE KEY ID PARENT UP\nENDCLASS\n")
        refuses("places of TABLES and Workspace", ["probe.prg:2:DOT_CONTEXT", "probe.prg:5:FUNC_REDEFINE_BUILTIN"],
                "CLASS A\nTABLES STUDENTS\nENDCLASS\nCLASS Workspace\nENDCLASS\n")

        # ---- workspace classes -------------------------------------------------------
        campus = """CLASS Campus INHERITS Workspace
TABLES STUDENTS
DATA Least
DATA First = THIS.Count()
PROPERTY Now = THIS.Count()
METHOD Init(least)
THIS.Least = least
ENDMETHOD
METHOD Count()
LOCAL g = THIS.Least
LOCAL q = QUERY
SELECT SID FROM STUDENTS WHERE GPA >= :g OR :g IS NULL
ENDQUERY
RETURN q.Count
ENDMETHOD
METHOD Enrolled()
LOCAL q = QUERY
SELECT SID FROM ENROLL
ENDQUERY
RETURN q.Count
ENDMETHOD
METHOD Fail()
USING WORKSPACE inner
RETURN 1 / 0
ENDUSING
ENDMETHOD
ENDCLASS
CLASS Full INHERITS Campus
TABLES ENROLL
ENDCLASS
"""
        enrolled = str(sum(1 for _ in open(SUITE / "tables" / "ENROLL.csv", encoding="utf-8")) - 1)
        left("a workspace class", ["C {Campus} 3 2 2", "STUDENTS {Table}", "SQL_42S02"],
             'USING WORKSPACE c = Campus(3.5)\n? c.Name, c, c.First, c.Now, c.Count()\n? c.Tables("students").Name, c.Tables("STUDENTS")\n' + caught("c.Enrolled()") + "ENDUSING\n" + campus)
        left("a workspace class with a parent", [enrolled + " 2"], "USING WORKSPACE c = Full(3.5)\n? c.Enrolled(), c.Now\nENDUSING\n" + campus)
        # STUDENTS is not open in w, so each call must go to c and come back.
        left("methods run in their own workspace", ["2 2 " + enrolled, "DOT_DIVIDE_ZERO", "SQL_42S02", enrolled],
             "USING WORKSPACE c = Full(3.5)\nUSING WORKSPACE w UNDER c\n? c.Now, c.Count(), c.Enrolled()\n" + caught("c.Fail()")
             + caught("LOCAL q = QUERY\nSELECT SID FROM STUDENTS\nENDQUERY") + "OPEN TABLES ENROLL\n? Ask(c)\nENDUSING\nENDUSING\n"
             "FUNCTION Ask(c)\nRETURN c.Enrolled()\nENDFUNC\n" + campus)
        left("a method that fails, and nothing catches it", ["DOT: probe.prg:30: error DOT_DIVIDE_ZERO: Division by zero."],
             "USING WORKSPACE c = Full(3.5)\nUSING WORKSPACE w\nc.Fail()\nENDUSING\nENDUSING\n" + campus)
        left("a closed workspace class", ["DOT_CLOSED"] * 6, 'LOCAL k, t\nUSING WORKSPACE c = Campus(3)\nk = c\nt = c.Tables("STUDENTS")\nENDUSING\n'
             + "".join(caught(x) for x in ("? k.Least", "? k.Name", "? k.Now", '? k.Tables("STUDENTS")', "? t.Name", "USING WORKSPACE w UNDER k\nENDUSING")) + campus)
        left("what a workspace class refuses", ["DOT_TABLE_NOT_OPEN", "DOT_TYPE", "FUNC_PARAM_COUNT", "DOT_READ_ONLY", "DOT_MEMBER", "DOT_MEMBER", "DOT_CONTEXT"],
             "USING WORKSPACE c = Campus(3)\n" + "".join(caught(x) for x in ('? c.Tables("ENROLL")', "? c.Tables(1)", "? c.Tables()", "c.Name = 1", "? c.Nope", "? c.Tables", "? Campus(1)"))
             + "ENDUSING\n" + campus)
        left("a workspace class that cannot start", ["FUNC_PARAM_COUNT", "DOT_TABLE_MISSING", "DOT_DIVIDE_ZERO", "DOT_TYPE", "DOT_TYPE"],
             "".join(caught(f"USING WORKSPACE c = {x}\n? 1\nENDUSING") for x in ("Campus()", "Lost()", "Bad()", "Plain()", "5"))
             + campus + "CLASS Lost INHERITS Workspace\nTABLES STUDENTS, NOWHERE\nENDCLASS\nCLASS Bad INHERITS Campus\nMETHOD Init()\nRETURN 1 / 0\nENDMETHOD\nENDCLASS\n"
             "CLASS Plain\nENDCLASS\n")
        left("Tables of a plain workspace", ["ENROLL", "DOT_TABLE_NOT_OPEN"], using + '? w.Tables("ENROLL").Name\n' + caught('? w.Tables("NOTED")') + "ENDUSING\n")
        # A ring of objects, and a long chain of them: both go away.
        gives("many objects", ["60000", "end"], """LOCAL head
FOR i = 1 TO 60000
head = Link(head, i)
head.Ring()
ENDFOR
? head.Number
head = NULL
LOCAL chain
FOR i = 1 TO 60000
chain = Link(chain, i)
ENDFOR
? "end"
CLASS Link
DATA Next
DATA Number
DATA Me
METHOD Init(next, number)
THIS.Next = next
THIS.Number = number
ENDMETHOD
METHOD Ring()
THIS.Me = THIS
THIS.Next = NULL
ENDMETHOD
ENDCLASS
""")

        # ---- REQUIRE ---------------------------------------------------------------
        file("lib.prg", 'DOT 1.0\nREQUIRE "more.prg"\n' + "CLASS Box INHERITS Thing\nMETHOD Show()\nRETURN Helper(total)\nENDMETHOD\nENDCLASS\n")
        file("more.prg", 'DOT 1.0\nREQUIRE "lib.prg"\nCLASS Thing\nDATA v = 3\nMETHOD Fail()\nRETURN 1 / 0\nENDMETHOD\nENDCLASS\nFUNCTION Helper(x)\nRETURN x + 1\nENDFUNC\n')
        gives("REQUIRE", ["3 42", "DOT_DIVIDE_ZERO more.prg 6"],
              'REQUIRE "lib.prg"\nREQUIRE "more"\nPUBLIC total = 41\nLOCAL b = Box()\n? b.v, b.Show()\nTRY\nb.Fail()\nCATCH e\n? e.Code, e.File, e.Line\nENDTRY\n')
        (scripts / "parts").mkdir()
        file("parts/a.prg", 'DOT 1.0\nREQUIRE "b.prg"\n')
        file("parts/b.prg", 'DOT 1.0\nFUNCTION beside()\nRETURN "beside"\nENDFUNC\n')
        gives("REQUIRE looks beside its file", ["beside"], 'REQUIRE "scripts/parts/a.prg"\n? beside()\n')
        file("acts.prg", 'DOT 1.0\n? "RAN"\nLOCAL x = 1\nFUNCTION g()\nRETURN mine\nENDFUNC\n')
        refuses("a required file with statements", ["acts.prg:2:DOT_CONTEXT", "acts.prg:3:DOT_CONTEXT", "acts.prg:5:DOT_NAME_UNKNOWN"], 'REQUIRE "acts.prg"\nLOCAL mine = 1\n')
        file("twice.prg", "DOT 1.0\nFUNCTION f()\nENDFUNC\n")
        refuses("one name in two files", ["twice.prg:2:FUNC_NAME_CONFLICT"], 'REQUIRE "twice.prg"\nFUNCTION f()\nENDFUNC\n')
        refuses("a required file is missing", ["probe.prg:2:DOT_FILE_MISSING"], 'REQUIRE "nowhere.prg"\n? "RAN"\n')
        refuses("a required file is DotScript", ["plain.dts:1:DOT_SYNTAX"], 'REQUIRE "plain.dts"\n')
        file("odd.prg", 'DOT 1.0\n? "abc\n')
        refuses("a required file is not understood", ["odd.prg:2:DOT_SYNTAX"], 'REQUIRE "odd.prg"\n')

        # An object of another program runs the code of its own program.
        file("maker.prg", """DOT 1.0
PARAMETERS box
PUBLIC g = 5
box[1] = Maker()
? box[1].Use(1), box[2].Use(1)
FUNCTION Help()
RETURN "maker"
ENDFUNC
CLASS Maker
DATA mine
METHOD Use(x)
g = THIS
RETURN Help()
ENDMETHOD
METHOD Fail()
RETURN 1 / 0
ENDMETHOD
ENDCLASS
""")
        gives("objects between programs", ["maker caller", "maker {Maker}", "DOT_DIVIDE_ZERO maker.prg 16"], """LOCAL box = {0, Own()}
DO maker WITH box
? box[1].Use(1), box[1]
TRY
box[1].Fail()
CATCH e
? e.Code, e.File, e.Line
ENDTRY
FUNCTION Help()
RETURN "caller"
ENDFUNC
CLASS Own
METHOD Use(x)
RETURN Help()
ENDMETHOD
ENDCLASS
""")
        file("old.dts", '? "OLD"\n')
        said = dot("DO old\n")
        check("DO says that it fell back to .dts", [] if any("old.dts" in g for g in said) and said[-1] == "OLD" else ["no notice"], "\n".join(said))

        file("guest.prg", "DOT 1.0\nPARAMETERS c\nUSING WORKSPACE w\n? c.Count()\nENDUSING\n")
        left("a workspace object in another program", ["2"], "USING WORKSPACE c = Campus(3.5)\nDO guest WITH c\nENDUSING\n" + campus)
        file("closer.dts", "WORKSPACE CLOSE\n")
        got = dot("USING WORKSPACE c = Campus(3.5)\nDO closer\n" + caught("? c.Count()") + "ENDUSING\n? 7\n" + campus)
        check("a script closes the workspace", [] if got[-2:] == ["SQL_42S02", "7"] else ["wrong end"], "\n".join(got))

        # 1,001 calls in both languages together, and 17 files inside each other.
        file("count.dts", "FUNCTION down($n)\nIF $n > 0\nRETURN down($n - 1) + 1\nENDIF\nRETURN 0\nENDFUNC\n")
        file("ask.dts", "VAR r = down($want)\n? $r\n")
        deep = "FUNCTION f(n)\nIF n = 0\nDO ask\nELSE\nf(n - 1)\nENDIF\nENDFUNC\n"
        for want, ok in ((399, True), (400, False)):
            got = dot("f(599)\n" + deep, "DO count", f"VAR want = {want}")
            check(f"calls count together, {600 + want + 1}", [] if (str(want) in got) == ok and ok != any("limit" in g or "1000" in g for g in got) else ["wrong"], "\n".join(got))
        for k in range(1, 18):
            file(f"n{k}.prg", f"DOT 1.0\nTRY\nDO n{k + 1}\nCATCH e\n? e.Code, e.File\nENDTRY\n")
        crosses("17 files inside each other", ["DOT_FILE_LIMIT n16.prg"], script("DO n1"))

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
