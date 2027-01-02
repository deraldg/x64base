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
dot_model.py also runs.
"""
import csv
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

SUITE = Path(__file__).resolve().parents[2] / "docs/maintenance/lanes/dot_language/conformance"
ANSI = re.compile(r"\x1b\[[0-9;]*m")
ERROR = re.compile(r"DOT: (\S+):(\d+): error (\w+): (.+)")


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
            return re.sub(r"(?m)^(?:\. |sql> )+", "", part).strip("\n").split("\n")

        # ---- the tables of the conformance programs ------------------------------
        lines = []
        for table in ("STUDENTS", "ENROLL"):
            with (SUITE / "tables" / (table + ".csv")).open(encoding="utf-8") as f:
                columns, *records = csv.reader(f)
            columns = [c.split(":") for c in columns]
            size = {"C": "C(12)", "D": "D", "N": "N(8,2)"}
            # STUDENTS has a primary key, which numbers its rows 1, 2, 3 as in the file.
            keyed = table == "STUDENTS"
            lines.append(f"CREATE X64 {table} (" + ", ".join(f"{c} {size[t]}" + ("" if keyed and c == "SID" else " NULL") for c, t in columns) + ")")
            if keyed:
                lines.append("SET UNIQUE FIELD SID PRIMARY")
            for record in records:
                values = ["NULL" if v == ".NULL." else v if t == "N" else "'" + v.replace("'", "''") + "'"
                          for v, (_, t) in zip(record, columns)]
                lines.append(f"SQLSEL INSERT INTO {table} ({', '.join(c for c, _ in columns[keyed:])}) VALUES ({', '.join(values[keyed:])})")
        lines += ["CREATE X64 NOTED (ID N(4,0), BODY M, WHEN_AT T, OKAY L)",
                  "SQLSEL INSERT INTO NOTED (ID, BODY, WHEN_AT, OKAY) VALUES (1, 'a long note', '2027-01-31 10:20:30', .T.)",
                  "SQLSEL INSERT INTO NOTED (ID) VALUES (2)"]
        def create(table, fields, key, rows):
            """DDL with its rows: a PRIMARY KEY of text is written by no INSERT."""
            fields = [{"name": f, "type": "C" if kind == "C" else "N", "length": 12, "decimals": 0 if kind == "I" else 2, "nullable": f not in key}
                      for f, kind in (f.split(":") for f in fields.split(","))]
            (data / f"{table}.json").write_text(json.dumps({"version": "1.0", "name": table, "table": table, "encoding": "UTF-8", "date_policy": "ISO",
                "null_policy": "EMPTY_AS_NULL", "logical_policy": "TF", "fields": fields, "primary_key": key}), encoding="utf-8")
            (data / f"{table}.csv").write_text("\n".join([",".join(f["name"] for f in fields), *rows]) + "\n", encoding="utf-8", newline="\n")
            return (f"DDL CREATE DBF X64 {(data / 'dbf' / (table + '.dbf')).as_posix()} FROM {(data / (table + '.json')).as_posix()} "
                    f"SEED CSV {(data / (table + '.csv')).as_posix()}")

        (data / "schemas").mkdir(exist_ok=True)
        depth = int(re.search(r"Dot tree depth +(\d+)", run(["BUILDVECTORS"]))[1])
        for table, key in (("PARTS", ["PART_ID"]), ("ITEMS", ["ITEM_ID"]), ("BOM", ["PARENT_ID", "CHILD_ID"]), ("LOOPS", ["NODE_ID"])):
            head, *rest = (SUITE / "tables" / (table + ".csv")).read_text(encoding="utf-8").split()if table == "LOOPS" else \
                (SUITE / "tables" / (table + ".csv")).read_text(encoding="utf-8").strip().split("\n")
            lines.append(create(table, head, key, [r.replace(".NULL.", "") for r in rest]))
        chain = ["BIKE"] + [f"P{i}" for i in range(1, depth + 3)]
        lines += [create("DEEP", "PART_ID:C,PARENT_ID:C,NAME:C,COST:N", ["PART_ID"], [f"{p},{up},x,1" for p, up in zip(chain, ["", *chain])]),
                  create("NODES", "ID:I,UP:I,DEPTH:C,RANK:N", ["ID"], ["1,0,top,1", "2,1,two,2", "3,1,three,", "4,1,four,2", "5,3,five,1", "6,,other,1", "7,0,last,1"]),
                  create("CASES", "K:C,UP:C,N:I", ["K"], ["a,,1", "A,a,2", "b,A,3", "01,a,4", "1,b,5", "c,01,6", "d,B,7"]),
                  create("USES", "UP:I,DOWN:I,N:I", ["UP", "DOWN"], ["1,2,2", "1,3,3", "2,4,", "3,4,5", "4,99,1", "3,5,2", "5,3,1"])]
        made = run(lines)
        if made.count("INSERT affected 1 row(s)") != 8 or made.count("DDL CREATE DBF: OK") != 8:
            print("--- the tables could not be made", made, sep="\n")
            return 1
        shutil.copytree(data, Path(tmp) / "fresh")

        def refill():
            """The tables as they were made; some programs change them."""
            shutil.rmtree(data)
            shutil.copytree(Path(tmp) / "fresh", data)

        opened = ("USE STUDENTS", "SELECT 1", "USE ENROLL")

        # ---- the conformance programs ------------------------------------------
        rows = [r for r in csv.DictReader((SUITE / "CONFORMANCE.csv").open(encoding="utf-8")) if r["kind"] != "engine"]
        for row in rows:
            name = row["id"]
            refill()
            text = (SUITE / "programs" / (name + ".prg")).read_text(encoding="utf-8")
            limit = lambda s: s
            if row["walk_limit"]:   # this engine has its own limit, and a table that is deeper
                text = text.replace("TABLE PARTS", "TABLE DEEP")
                limit = lambda s: s.replace("limit of 1.", f"limit of {depth}.").replace("\n2\n", f"\n{depth + 1}\n")
            (scripts / (name + ".prg")).write_text(text, encoding="utf-8", newline="\n")
            got = between(run([*(opened if name != "grades" else ()), '? "MARK" + "1"', "DO " + name, '? "MARK" + "2"']))
            found = [ERROR.fullmatch(line) for line in got]
            if row["kind"] == "refuse":
                ids = [f"{m[3]}:{m[2]}" if m else "?" for m in found]
                wrong = [] if sorted(ids) == sorted(row["expect"].split()) else ["expected: " + row["expect"], "got: " + " ".join(ids)]
            else:
                want = limit((SUITE / "expected" / (name + ".out")).read_text(encoding="utf-8")).rstrip("\n").split("\n")
                wrong = [f"line {i + 1}: expected {w!r}, got {g!r}" for i, (w, g) in
                         enumerate(zip(want + [None] * len(got), got + [None] * len(want))) if w != g][:5]
            check(name, wrong, "\n".join(got))

        refill()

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
        refuses("places of TREE", ["probe.prg:2:DOT_CONTEXT", "probe.prg:7:FUNC_NAME_CONFLICT", "probe.prg:10:FUNC_NAME_CONFLICT", "probe.prg:17:FUNC_NAME_CONFLICT"],
                "CLASS B\nTREE KEY ID PARENT UP\nENDCLASS\nCLASS C FOR TABLE X\nTREE KEY ID PARENT UP\nDATA Children\nENDCLASS\n"
                "CLASS D INHERITS C\nMETHOD Children()\nENDMETHOD\nENDCLASS\nCLASS E FOR TABLE X\nMETHOD Children()\nENDMETHOD\nENDCLASS\n"
                "CLASS F INHERITS E\nTREE KEY ID PARENT UP\nENDCLASS\n")
        refuses("one TREE in a class", ["probe.prg:4:DOT_SYNTAX"], "CLASS C FOR TABLE X\nTREE KEY ID PARENT UP\nTREE KEY ID PARENT UP\nENDCLASS\n")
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

        # ---- classes over a table ------------------------------------------------------
        fields = [{"name": "ONO", "type": "N", "length": 4}, {"name": "ITEM", "type": "C", "length": 3},
                  {"name": "QTY", "type": "N", "length": 4, "default": 7}, {"name": "NAME", "type": "C", "length": 8, "required": True},
                  {"name": "DUE", "type": "D", "length": 8, "nullable": True}]
        (data / "schemas").mkdir(exist_ok=True)
        (data / "lines.json").write_text(json.dumps({"version": "1.0", "name": "LINES", "table": "LINES", "encoding": "UTF-8", "date_policy": "ISO",
                                         "null_policy": "EMPTY_AS_NULL", "logical_policy": "TF", "fields": fields, "primary_key": ["ONO", "ITEM"]}), encoding="utf-8")
        said = run(["CREATE X64 GOODS (ID N(6,0), NAME C(10), PRICE N(8,2) NULL, DUE D NULL, OKAY L NULL, NOTE M NULL, MADE T NULL, WEIGHT B NULL)",
                    "SET UNIQUE FIELD ID PRIMARY", f"DDL CREATE DBF X64 {(data / 'dbf/LINES.dbf').as_posix()} FROM {(data / 'lines.json').as_posix()} WITH RULES"])
        goods = "CLASS Good FOR TABLE GOODS\nDATA Seen = THIS.NAME + \"!\"\nENDCLASS\nCLASS Dear INHERITS Good\nPROPERTY Twice = THIS.PRICE * 2\nMETHOD Save()\nTHIS.PRICE = THIS.PRICE + 1\nSUPER.Save()\nENDMETHOD\nENDCLASS\n"
        gives("a new row", [".NULL.", "1 a'b\"c\\ 12.35 2027-02-03 .T. line one|two .F.", "a'b\"c\\! {Good} 1", "2 caf\u00e9", "0"],
              """LOCAL g = Good.New()
? g.ID
g.NAME = "a'b" + CHR(34) + "c\\"
g.PRICE = 12.345
g.DUE = {^2027-02-03}
g.OKAY = .T.
g.NOTE = "line one|two"
g.Save()
LOCAL b = Good.Find(1)
? g.ID, g.NAME, g.PRICE, b.DUE, b.OKAY, b.NOTE, b.MADE IS NOT NULL
? b.Seen, b, Good.All().Count
LOCAL c = Good.New()
c.NAME = "caf\u00e9"
c.Save()
? c.ID, Good.Find(2).NAME
c.Delete()
b.Delete()
? Good.All().Count
"""+ goods)
        line = "CLASS Line FOR TABLE LINES\nENDCLASS\n"
        made = "".join(f'n = Line.New()\nn.ONO = {o}\nn.ITEM = "{i}"\nn.NAME = "{w}"\nn.Save()\n' for o, i, w in ((2, "b", "two b"), (1, "ab", "one ab"), (1, "a", "one a"), (1, "A", "one A")))
        gives("a key of two fields, defaults, and text keys that differ in case",
              ["7", "one a 7", "one A", ".T. .T.", "1 a 1 ab 2 b", "FUNC_PARAM_COUNT", "DOT_TYPE", "SQL_23000", "SQL_23000", "0 one A"],
              "LOCAL n = Line.New()\n? n.QTY\n" + made + '? Line.Find(1, "a").NAME, Line.Find(1, "a").QTY\n? Line.Find(1, "A").NAME\n'
              '? Line.Find(1, "x") IS NULL, Line.Find(1, NULL) IS NULL\nLOCAL t = ""\nFOR EACH x IN Line.All()\nIF x.ITEM <> "A"\nt = t + " " + LTRIM(STR(x.ONO, 2)) + " " + x.ITEM\nENDIF\nENDFOR\n? LTRIM(t)\n'
              + caught("? Line.Find(1)") + caught('? Line.Find("1", "a")') + caught("n = Line.New()\nn.ONO = 3\nn.ITEM = \"z\"\nn.Save()")
              + caught('n = Line.Find(1, "a")\nn.NAME = NULL\nn.Save()') + 'n = Line.Find(1, "a")\nn.QTY = 0\nn.Save()\n? Line.Find(1, "a").QTY, Line.Find(1, "A").NAME\n' + line)
        gives("what a class over a table refuses", ["DOT_TABLE_NO_KEY", "DOT_TABLE_MISSING", "DOT_CONTEXT", "DOT_MEMBER", "DOT_MEMBER", "FUNC_PARAM_COUNT", "FUNC_PARAM_COUNT",
                                                    "DOT_CONTEXT", "DOT_ROW_CHANGED", "DOT_ROW_CHANGED", "SQL_23000", "SQL_22018", "DOT_TYPE", "DOT_MEMBER"],
              "LOCAL g\n" + "".join(caught(x) for x in ("? Plain.All()", "? Lost.New()", "g = Good()", "? Good.Nope(1)", "? Good.New().Nope", "? Good.New(1)", "Good.New().Save(1)",
                                                       "Good.New().Delete()", 'g = Good.New()\ng.NAME = "x"\ng.Save()\ng.Delete()\ng.Save()', "g.Delete()",
                                                       'g = Good.New()\ng.NAME = "y"\ng.Save()\ng.ID = 99\ng.Save()', 'g = Good.Find(4)\ng.PRICE = "dear"\ng.Save()',
                                                       "g.PRICE = {1}\ng.Save()", "g.Nope = 1"))
              + goods + "CLASS Plain FOR TABLE ENROLL\nENDCLASS\nCLASS Lost FOR TABLE NOWHERE\nENDCLASS\n", *opened)
        refuses("FOR TABLE in the wrong place", ["probe.prg:3:DOT_CONTEXT", "probe.prg:6:DOT_CLASS_PARENT"],
                "CLASS A FOR TABLE GOODS\nMETHOD Init()\nENDMETHOD\nENDCLASS\nCLASS B INHERITS Workspace FOR TABLE GOODS\nENDCLASS\n")
        gives("a parent over a table, and SUPER.Save()", ["{Dear} 3 6 .NULL.", "Result 2 .T. {Dear}", "ID NAME", "ARRAY_INDEX_RANGE", "3 4"],
              """LOCAL d = Dear.New()
d.NAME = "x"
d.PRICE = 2
d.Save()
? d, d.PRICE, d.Twice, d.Seen
LOCAL all = Dear.All()
? "Result", all.Count, all.First().ID < all.Row(2).ID, all.Row(2)
? all.Columns[1], all.Columns[2]
""" + caught("? all.Row(3)") + """LOCAL same = Good.Find(d.ID)
same.Save()
d.Save()
? same.PRICE, d.PRICE
""" + goods)
        file("outside.dts", "SQLSEL UPDATE GOODS SET PRICE = 50 WHERE NAME = 'x'\n")
        want = ["50", "DOT_ROW_CHANGED 50", "DOT_ROW_CHANGED 50", "DOT_ROW_CHANGED 51", "51"]
        got = dot("".join(f"""{what}
DO outside
TRY
{then}
CATCH e
? e.Code, Good.Find(5).PRICE
ENDTRY
""" for what, then in (("LOCAL g = Good.Find(5)", "? Good.Find(5).PRICE"), ("g.PRICE = 1", "g.Save()"), ("g.PRICE = 4", "g.Delete()"))) + """g = Good.Find(5)
LOCAL h = Good.Find(5)
h.PRICE = 51
h.Save()
TRY
g.Save()
CATCH e
? e.Code, Good.Find(5).PRICE
ENDTRY
? h.PRICE
""" + goods)
        got = [g for g in got if not g.startswith(("DO: no ", "DOTSCRIPT: running ", "SQLSEL: UPDATE affected 1 "))]
        check("someone else changes the row", [] if got == want else [f"expected {want!r}"], "\n".join(got))
        left("a table that a class opened", ["2 5", "5", "0"], "? Good.All().Count, Dear.Find(5).ID\n? f()\nUSING WORKSPACE w\n? Line.All().Count - 4\nENDUSING\nFUNCTION f()\nRETURN Good.Find(5).ID\nENDFUNC\n" + goods + line)
        left("rows in a workspace class", ["Lind 3", "Lind"], """LOCAL s
USING WORKSPACE c = School()
s = c.Last()
? s.LNAME, c.Size()
ENDUSING
? s.LNAME
CLASS School INHERITS Workspace
TABLES STUDENTS
METHOD Last()
RETURN Student.Find(THIS.Size())
ENDMETHOD
METHOD Size()
RETURN Student.All().Count
ENDMETHOD
ENDCLASS
CLASS Student FOR TABLE STUDENTS
ENDCLASS
""")

        # ---- trees ---------------------------------------------------------------------
        part = "CLASS Part FOR TABLE PARTS\nTREE KEY PART_ID PARENT PARENT_ID\nDATA Seen = 0\nPROPERTY Twice = THIS.COST * 2\nMETHOD Look()\nTHIS.Seen = THIS.Seen + 1\nRETURN THIS.NAME\nENDMETHOD\nENDCLASS\n"
        node = "CLASS Node FOR TABLE NODES\nTREE KEY ID PARENT UP\nENDCLASS\n"
        use = "CLASS Use FOR TABLE NODES\nTREE KEY ID LINK USES PARENT UP CHILD DOWN QUANTITY N\nMETHOD Count()\nLOCAL n = 1\nFOR EACH p IN THIS.Children()\nn = n + p.Count()\nENDFOR\nRETURN n\nENDMETHOD\nENDCLASS\n"
        case = "CLASS Case FOR TABLE CASES\nTREE KEY K PARENT UP\nENDCLASS\n"
        walk = lambda of, body, rest="": f"WALK p FROM {of}{rest}\n{body}\nENDWALK\n"
        gives("leaving a WALK, and one inside the other", ["Bicycle", "Frame", "Wheel", "Spokes", "BIKE/WHEEL", "0 WHEEL 1 SPOKE 1 TIRE", "0 Bicycle 1 Frame 2 Bell", "e DOT_THROWN"],
              walk('Part.Find("BIKE")', 'IF p.NAME = "Bell"\nCONTINUE\nENDIF\nIF p.NAME = "Tire"\nEXIT\nENDIF\n? p.NAME')
              + "? f()\nFUNCTION f()\n" + walk('Part.Find("BIKE")', 'TRY\nIF p.NAME = "Wheel"\nRETURN p.Path\nENDIF\nCATCH e\nENDTRY') + "ENDFUNC\n"
              + "LOCAL t\n" + walk('Part.Find("BIKE")', 't = ""\nIF p.NAME = "Wheel"\nWALK q FROM p\nt = t + " " + LTRIM(STR(q.Depth, 1)) + " " + q.Path\nENDWALK\n? SUBSTR(STRTRAN(t, "WHEEL/", ""), 2, 40)\nENDIF')
              + 't = ""\n' + walk('Part.Find("BIKE")', 't = t + " " + LTRIM(STR(p.Depth, 1)) + " " + p.NAME\nIF p.NAME = "Bell"\nEXIT\nENDIF') + "? LTRIM(t)\n"
              + "TRY\n" + walk('Part.Find("BIKE")', 'THROW "x"') + 'CATCH e\n? "e", e.Code\nENDTRY\n' + part)
        gives("the members of a visit", ["Bell BELL .F. 1 1 2", "Frame Bicycle .T.", "Bell 1 6", "1 1", "{Part} .T. FRAME", "0", "BIKE/WHEEL/TIRE"],
              """LOCAL kept
LOCAL looks = 0
WALK p FROM Part.Find("BIKE")
looks = looks + LEN(p.Look())
IF p.NAME = "Bell"
kept = p
ENDIF
ENDWALK
? kept.NAME, kept.PART_ID, kept.LoopSkipped, kept.Quantity, kept.PathQuantity, kept.Depth
? kept.Parent().NAME, kept.Root().NAME, kept.Root().Parent() IS NULL
? kept.Row.NAME, kept.Seen, kept.Row.Twice
? kept.Parent().Row.Seen, kept.Parent().Children().Count
? kept, kept.Row.Children() IS NOT NULL, kept.Parent().PART_ID
? kept.Children().Count
LOCAL kids = Part.Find("BIKE").Children()[2].Children()
? kids[2].Root().Path + "/" + kids[2].Parent().PART_ID + "/" + kids[2].PART_ID
""" + part)
        gives("what a visit refuses", ["DOT_READ_ONLY", "DOT_READ_ONLY", "DOT_READ_ONLY", "DOT_MEMBER", "DOT_MEMBER", "FUNC_PARAM_COUNT", "FUNC_PARAM_COUNT"],
              'LOCAL v = Part.Find("FRAME").Children()[1]\n' + "".join(caught(x) for x in ("v.Depth = 1", "v.Row = 1", "v.Seen = 1", "? v.Nope", "? v.Nope()", "? v.Parent(1)", "? v.Row.Children(1)")) + part)
        gives("where a WALK starts", ["DOT_NULL_OBJECT", "DOT_TYPE", "DOT_TYPE", "DOT_TYPE", "DOT_MEMBER", "DOT_MEMBER", "0 SPOKE"],
              "".join(caught(walk(x, "? 1")) for x in ('Part.Find("NONE")', "5", "{1}", "Other()", "Plain.Find(1)")) + caught("? Plain.Find(1).Children()")
              + walk('Part.Find("WHEEL").Children()[1]', "? p.Depth, p.Path") + "CLASS Other\nENDCLASS\nCLASS Plain FOR TABLE NODES\nENDCLASS\n" + part)
        gives("wrong columns of a TREE", ["DOT_MEMBER PARTS has no member named NO.", "DOT_MEMBER PARTS has no member named NO.", "DOT_MEMBER PARTS has no member named PRICE.", "DOT_TYPE", "DOT_TABLE_MISSING"],
              "LOCAL x\n" + "".join(f'TRY\nx = {c}.Find("BIKE")\n' + walk("x", "? 1", r) + "CATCH e\n? " + ("e.Code, e.Message" if c in "ABQ" else "e.Code") + "\nENDTRY\n"
                                   for c, r in (("A", ""), ("B", ""), ("Q", " ORDER BY PRICE"), ("C", ""), ("D", "")))
              + "".join(f"CLASS {c} FOR TABLE PARTS\nTREE KEY {t}\nENDCLASS\n" for c, t in (("A", "NO PARENT PARENT_ID"), ("B", "PART_ID PARENT NO"), ("Q", "PART_ID PARENT PARENT_ID"),
                                                                                         ("C", "PART_ID PARENT COST"), ("D", "PART_ID LINK NOWHERE PARENT A CHILD B"))))
        gives("number keys, a field named as a member, and the order of children", ["0 top .NULL.", "1 two 1", "1 three 1", "2 five 3", "1 four 1", "3 2 4", "2 4 3", "4 2 3 5"],
              "LOCAL t\n" + walk("Node.Find(1)", "? p.Depth, p.Row.DEPTH, up(p)")
              + "".join('t = ""\n' + walk("Node.Find(1)", 'IF p.Depth = 1\nt = t + " " + LTRIM(STR(p.ID, 1))\nENDIF', " ORDER BY " + o) + "? LTRIM(t)\n" for o in ("RANK", "RANK DESC"))
              + 't = ""\n' + walk("Node.Find(1)", 'IF p.ID > 1\nt = t + " " + LTRIM(STR(p.ID, 1))\nENDIF', " BREADTH FIRST ORDER BY RANK DESC, ID DESC") + "? LTRIM(t)\n"
              + "FUNCTION up(p)\nIF p.Parent() IS NULL\nRETURN NULL\nENDIF\nRETURN p.Parent().ID\nENDFUNC\n" + node)
        gives("text keys are not the same when only case or a zero differs", ["a", "a/01", "a/01/c", "a/A", "a/A/b", "a/A/b/1"], walk('Case.Find("a")', "? p.Path") + case)
        gives("a link table: quantities, a loop, and a row that is missing",
              ["TREE_LOOP The tree contains a loop: 1/3/5/3.", "1 1 1 .F.", "1/2 2 2 .F.", "1/2/4 .NULL. .NULL. .F.", "1/3 3 3 .F.", "1/3/4 5 15 .F.", "1/3/5 2 6 .T.", "FUNC_DEPTH", "2"],
              "TRY\n" + walk("Use.Find(1)", "") + "CATCH e\n? e.Code, e.Message\nENDTRY\n" + walk("Use.Find(1)", "? p.Path, p.Quantity, p.PathQuantity, p.LoopSkipped", " NOCYCLE")
              + caught("? Use.Find(1).Count()") + "? Use.Find(2).Count()\n" + use)
        gives("changes during a WALK", ["Bicycle 11", "Frame 26", "Bell 4", "Wheel 13", "Spokes 7", "DOT_ROW_CHANGED BIKE/WHEEL/TIRE", "65 BIKE/FRAME/BELL/TIRE", "7"],
              "LOCAL n\n" + walk('Part.Find("BIKE")', 'TRY\np.COST = p.COST + 1\np.Save()\n? p.NAME, p.COST\nCATCH e\n? e.Code, p.Path\nENDTRY\nIF p.Depth = 0\nn = Part.Find("TIRE")\nn.PARENT_ID = "BELL"\nn.Save()\nENDIF')
              + "LOCAL s = 0\n" + walk('Part.Find("BIKE")', "s = s + p.COST\nIF p.COST = 4 AND p.NAME = \"Tire\"\nt = p.Path\nENDIF").replace("WALK p", "LOCAL t\nWALK p") + "? s, t\nn.PARENT_ID = \"WHEEL\"\nn.Save()\nLOCAL b = Use.Find(1)\ns = 0\n" + walk("b", "IF p.ID = 4\np.RANK = p.RANK + 2.5\np.Save()\ns = p.RANK\nENDIF", " NOCYCLE") + "? s\n" + part + use)
        gives("visits that point at each other are freed", ["3000"], """LOCAL n = 0
FOR i = 1 TO 500
WALK p FROM Ring.Find("BIKE")
p.Keep(p)
n = n + 1
ENDWALK
ENDFOR
? n
CLASS Ring FOR TABLE PARTS
TREE KEY PART_ID PARENT PARENT_ID
DATA Mine
METHOD Keep(v)
THIS.Mine = v
ENDMETHOD
ENDCLASS
""")
        left("a WALK in a workspace, and its visit afterwards", ["Tire BIKE/WHEEL/TIRE 4", "Tire BIKE/WHEEL/TIRE 4 Wheel", "0"],
             "LOCAL last\nUSING WORKSPACE w\nOPEN TABLES PARTS\n" + walk('Part.Find("BIKE")', "last = p") + "? last.NAME, last.Path, last.COST\nENDUSING\n? last.NAME, last.Path, last.COST, last.Parent().Look()\n? last.Children().Count\n" + part)

        # Two engines count up in one row at the same time: no step may get lost.
        file("counting.prg", """DOT 1.0
LOCAL done = 0
LOCAL tries = 0
LOCAL g
WHILE done < 200 AND tries < 20000
tries = tries + 1
TRY
g = Good.Find(5)
g.PRICE = g.PRICE + 1
g.Save()
done = done + 1
CATCH e
IF e.Code <> "DOT_ROW_CHANGED" AND e.Code <> "SQL_HYT00" AND e.Code <> "SQL_40001"
? "STOPPED", e.Code, e.Message
done = 999
ENDIF
ENDTRY
ENDWHILE
? "COUNTED", done
""" + goods)
        both = [subprocess.Popen([engine], cwd=data, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                                 errors="replace", env={**os.environ, "DOTTALK_DATA": data.as_posix()}) for _ in range(2)]
        for one in both:
            one.stdin.write("DO counting\nQUIT\n")
            one.stdin.close()
        said = "".join(one.stdout.read() for one in both)
        for one in both:
            one.wait(timeout=120)
        got = dot("? Good.Find(5).PRICE\n" + goods)
        check("two engines at once", [] if said.count("COUNTED 200") == 2 and got == ["451"] else ["expected 451", *got], said)
        file("price.prg", "DOT 1.0\nPARAMETERS r, n\nr.WEIGHT = n / 3\nr.Save()\n")
        gives("a row given to another program, and a moment", [".T. .T. .T.", ".NULL. .NULL."], """LOCAL g = Good.New()
g.NAME = "row"
g.MADE = DATETIME()
g.Save()
DO price WITH g, 1
g.Save()
LOCAL b = Good.Find(g.ID)
? b.WEIGHT = 1 / 3, b.MADE = g.MADE, g.WEIGHT = b.WEIGHT
b.WEIGHT = NULL
b.MADE = NULL
b.Save()
g = Good.Find(b.ID)
? g.WEIGHT, g.MADE
g.Delete()
""" + goods)

        # ---- transactions --------------------------------------------------------------
        run(["CREATE X64 TILLS (ID N(6,0), N N(6,2), C C(9) NULL)", "SET UNIQUE FIELD ID PRIMARY", "SQLSEL INSERT INTO TILLS (N, C) VALUES (1, 'a'), (2, 'b')",
             "USE", "CREATE X64 SLIPS (ID N(6,0), C C(9) NULL)", "SET UNIQUE FIELD ID PRIMARY", "SQLSEL INSERT INTO SLIPS (C) VALUES ('s')"])
        shutil.copytree(data, Path(tmp) / "tills")
        tills = """CLASS Till FOR TABLE TILLS
ENDCLASS
CLASS Slip FOR TABLE SLIPS
ENDCLASS
FUNCTION show()
LOCAL q = QUERY
SELECT ID, N, C FROM TILLS ORDER BY N
ENDQUERY
LOCAL s = ""
FOR EACH r IN q
s = s + STR(NVL(r.ID, 0), 1) + "=" + STR(r.N, 4, 1) + " "
ENDFOR
? s
ENDFUNC
"""

        tables = ("USE TILLS", "SELECT 1", "USE SLIPS")

        def holds(name, want, text, *before):
            """As gives(), from two tills and a slip."""
            shutil.rmtree(data)
            shutil.copytree(Path(tmp) / "tills", data)
            gives(name, want, text + "\n" + tills, *(before or tables))

        part = "TRANSACTION\n{}\nENDTRANSACTION\n"
        fails = caught(part.format("UPDATE TILLS SET N = 9 WHERE ID = 1\n{}")) + "show()\n"
        till = "LOCAL t = Till.Find(1)\n"
        both = "1= 1.0 2= 2.0 "

        holds("rows of two tables, saved more than once",
              [".NULL. 3.46", "- new", "1= 1.5 0= 3.5 0= 6.0 2=20.0 ", "3 3.46 newer 1.5 s2", "1= 1.5 3= 3.5 5= 6.0 2=20.0 ", "3 4"], till + """LOCAL n = Till.New(), s = Slip.Find(1)
LOCAL gone
TRANSACTION
n.N = 3.456
n.C = "new"
n.Save()
? n.ID, n.N
FOR EACH x IN Till.All()
IF x.ID IS NULL
? "-", x.C
x.C = "newer"
x.Save()
ENDIF
ENDFOR
gone = Till.New()
gone.N = 4
gone.Save()
gone.Delete()
INSERT INTO TILLS (N) VALUES (6)
t.N = 9
t.Save()
t.N = 1.5
t.Save()
UPDATE TILLS SET N = N * 10 WHERE ID = 2
s.C = "s2"
s.Save()
show()
ENDTRANSACTION
? n.ID, n.N, Till.Find(3).C, t.N, Slip.Find(1).C
show()
n = Till.Find(3)
n.N = 4
n.Save()
? n.ID, n.N
""")
        holds("rows after a rollback", ["no", both, "9 .NULL. 5 DOT_ROW_CHANGED", "DOT_ROW_CHANGED", "3= 5.0 1= 9.0 "], till + """LOCAL n = Till.New(), d = Till.Find(2)
LOCAL seen, code
TRY
TRANSACTION
t.N = 9
t.Save()
n.N = 5
n.Save()
d.Delete()
seen = Till.All().Row(2)
THROW "no"
ENDTRANSACTION
CATCH e
? e.Message
ENDTRY
show()
""" + caught("seen.Save()").replace("? e.Code", "code = e.Code") + "? t.N, n.ID, n.N, code\n" + "t.Save()\nn.Save()\nd.Delete()\n" + caught("d.Save()") + "show()\n")
        holds("rows that were only read are not touched", ["9 9", "1= 9.0 2= 9.0 "], till + part.format("UPDATE TILLS SET N = 9 WHERE N < 3\nt = Till.Find(1)") + "t.Save()\n? t.N, Till.Find(2).N\nshow()\n")

        holds("a caught error inside undoes its own statement only", ["SQL_23000", "1= 2.0 2= 4.0 "],
              part.format("UPDATE TILLS SET N = 4 WHERE ID = 2\n" + caught("UPDATE TILLS SET ID = 1 WHERE ID = 2") + "UPDATE TILLS SET N = 2 WHERE ID = 1") + "show()\n")
        for word in ("EXIT", "CONTINUE"):
            holds(word + " leaves a transaction", ["2" if word == "EXIT" else "3", both], "LOCAL i = 0\nWHILE i < 3\ni = i + 1\n" +
                  part.format(f"UPDATE TILLS SET N = 9 WHERE ID = 1\nIF i >= 2 OR i = 1 AND {word == 'CONTINUE'}\n{word}\nENDIF\nTHROW \"x\"").replace("True", "TRUE").replace("False", "FALSE").replace('THROW "x"', "UPDATE TILLS SET N = 1 WHERE ID = 1") + "ENDWHILE\n? i\nshow()\n")
        holds("RETURN out of a workspace in a transaction", ["r", "s", both], "? f()\n? Slip.Find(1).C\nshow()\nFUNCTION f()\n" + part.format(
              "UPDATE TILLS SET N = 9 WHERE ID = 1\nUSING WORKSPACE w\nOPEN TABLES SLIPS\nUPDATE SLIPS SET C = 'x' WHERE ID = 1\nRETURN \"r\"\nENDUSING") + "ENDFUNC\n")
        holds("an error two calls down", ["DOT_DIVIDE_ZERO", both], fails.format("f(0)") + "FUNCTION f(n)\nUPDATE TILLS SET N = 8 WHERE ID = 2\nRETURN g(n)\nENDFUNC\nFUNCTION g(n)\nRETURN 1 / n\nENDFUNC\n")
        holds("nothing in it", ["ok"], part.format("LOCAL a = 1") + '? "ok"\n')
        holds("values in lines", ["3 o'n :x", "SQL_22000", "INSERT does not work with array."], """LOCAL name = "o'n :x", n = 7, a = {1}
INSERT INTO TILLS (N, C) VALUES (:n, :name)
LOCAL q = QUERY
SELECT ID, C FROM TILLS WHERE N = :n
ENDQUERY
? q.First().ID, q.First().C
""" + caught("DELETE FROM TILLS WHERE NOFIELD = :n") + caught("INSERT INTO TILLS (N) VALUES (:a)").replace("e.Code", "e.Message"))

        gives("a record by its number", ["0 1 1 0 0 2", "SQL_23000 2.5"], """? two(0), two(2), two(1), two(99), two(1.5), both()
TRY
UPDATE TILLS SET ID = 1 WHERE 2 = RECNO() AND N > 0
CATCH e
UPDATE TILLS SET N = 2.5 WHERE N > 0 AND 2 = RECNO()
? e.Code, Till.Find(2).N
ENDTRY
FUNCTION two(k)
LOCAL q = QUERY
SELECT ID FROM TILLS WHERE RECNO() = :k AND C IN ('a', 'b')
ENDQUERY
RETURN q.Count
ENDFUNC
FUNCTION both()
LOCAL q = QUERY
SELECT ID FROM TILLS WHERE RECNO() = 1 OR RECNO() = 2
ENDQUERY
RETURN q.Count
ENDFUNC
""" + tills, *tables)

        # A workspace with its changes cannot close before the transaction ends.
        inner = "USING WORKSPACE w\nOPEN TABLES SLIPS\n{}\nENDUSING"
        change = "UPDATE SLIPS SET C = 'x' WHERE ID = 1"
        holds("a workspace inside that only reads", ["s", "2= 2.0 1= 9.0 "], part.format("UPDATE TILLS SET N = 9 WHERE ID = 1\n" + inner.format("? Slip.Find(1).C")) + "show()\n")
        holds("a workspace inside that writes", ["DOT_TXN_WORKSPACE", both], fails.format(inner.format(change)))
        holds("a transaction that ended too early", ["x", "DOT_TXN_WORKSPACE", both, "DOT_TXN_WORKSPACE", both, "s"],
              caught(part.format("UPDATE TILLS SET N = 9 WHERE ID = 1\n" + caught(inner.format(change + '\nTHROW "x"')).replace("e.Code", "e.Message") + caught("UPDATE TILLS SET N = 8 WHERE ID = 1") + "show()")) + "show()\n? Slip.Find(1).C\n")
        holds("a table that is open twice", ["SQL_25000", "1= 1.0 2= 9.0 "], part.format("UPDATE TILLS SET N = 9 WHERE ID = 2\n" +
              caught(inner.format("UPDATE TILLS SET N = 8 WHERE ID = 1").replace("SLIPS", "TILLS"))) + "show()\n")

        # Programs and scripts inside each other.
        holds("DO of a script", ["DOT_CONTEXT DO plain is not allowed inside a transaction.", both, "DOTSCRIPT: running " + str(scripts / "plain.dts"), "plain"],
              fails.format("DO plain").replace("? e.Code", "? e.Code, e.Message") + "DO plain.dts\n")
        file("joins.prg", "DOT 1.0\nLOCAL t = Till.Find(2)\nt.N = 7\nt.Save()\nUPDATE SLIPS SET C = 'j' WHERE ID = 1\n" + tills)
        shutil.copytree(scripts, Path(tmp) / "tills" / "scripts", dirs_exist_ok=True)
        holds("DO of a program joins", ["7 j"], "LOCAL s = Slip.Find(1)\n" + part.format("DO joins") + "? Till.Find(2).N, Slip.Find(1).C\n", "SELECT 0")
        holds("DO of a program, rolled back", ["DOT_THROWN", "2 s"], "LOCAL s = Slip.Find(1)\n" + caught(part.format('DO joins\nTHROW "x"')) + "? Till.Find(2).N, Slip.Find(1).C\n", "SELECT 0")
        (Path(tmp) / "tills" / "scripts" / "nested.prg").write_text("DOT 1.0\n" + part.format("? 1"), encoding="utf-8")
        holds("TRANSACTION in a program that is called", ["DOT_TXN_NESTED", both], fails.format("DO nested"))
        at_prompt = ("USE TILLS", "SET MODE SQL", "BEGIN", "UPDATE TILLS SET N = 5 WHERE ID = 2")
        holds("one that was begun at the prompt", ["1= 1.0 2= 5.0 ", "DOT_TXN_NESTED", "3"],
              "show()\n" + caught(part.format("? 1")) + "LOCAL n = Till.New()\nn.N = 3\nn.Save()\nn.N = 4\nn.Save()\n? Till.All().Count\n", *at_prompt)

        # Another engine works on the same tables meanwhile. SQL_HY000: see "counting" above.
        shutil.rmtree(data)
        shutil.copytree(Path(tmp) / "tills", data)
        file("slow.prg", """DOT 1.0
LOCAL n = Till.New(), t = Till.Find(1), i = 0, q
TRANSACTION
n.N = 30
n.Save()
t.N = t.N + 10
t.Save()
? "STAGED"
WHILE i < 100000
i = i + 1
TRY
q = QUERY
SELECT ID FROM TILLS WHERE C = 'other'
ENDQUERY
IF q.Count > 0
i = 100001
ENDIF
CATCH e
IF e.Code <> "SQL_40001" AND e.Code <> "SQL_HY000"
THROW e
ENDIF
ENDTRY
ENDWHILE
n.N = 31
n.Save()
ENDTRANSACTION
? i, n.ID, n.N, Till.Find(n.ID).N, t.N
""" + tills)
        slow = subprocess.Popen([engine], cwd=data, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                                errors="replace", env={**os.environ, "DOTTALK_DATA": data.as_posix()})
        slow.stdin.write("DO slow\nQUIT\n")
        slow.stdin.close()
        said = ""
        while "STAGED" not in said and (line := slow.stdout.readline()):
            said += line
        got = dot("show()\n" + caught("UPDATE TILLS SET N = 8 WHERE ID = 1") + """LOCAL done = FALSE
WHILE NOT done
TRY
TRANSACTION
INSERT INTO TILLS (N) VALUES (20)
UPDATE TILLS SET C = 'other' WHERE ID = 2
ENDTRANSACTION
done = TRUE
CATCH e
IF e.Code <> "SQL_40001" AND e.Code <> "SQL_HY000"
THROW e
ENDIF
ENDTRY
ENDWHILE
""" + tills, "USE TILLS")
        said += slow.stdout.read()
        slow.wait(timeout=120)
        check("another engine sees nothing, and waits for its rows", [] if got[0] == both and got[1] in ("SQL_HYT00", "SQL_40001") else ["wrong"], "\n".join(got))
        check("numbers after another engine added a row", [] if "STAGED\n100001 4 31 31 11" in said else ["expected 100001 4 31 31 11"], said)
        gives("what both left", ["2= 2.0 1=11.0 3=20.0 4=31.0 "], "show()\n" + tills, "USE TILLS")
        holds("many rows", ["3002 3002"], "LOCAL n, last\n" + part.format("FOR i = 1 TO 3000\nn = Till.New()\nn.N = MOD(i, 900)\nn.Save()\nlast = n\nENDFOR") + "? n.ID, Till.All().Count\n")

        # ---- memos and agents -----------------------------------------------------
        refill()
        made = run(["CREATE X64 PAGES (ID N(6), BODY M, NAME C(10) NULL)", "SET UNIQUE FIELD ID PRIMARY"] + [f"SQLSEL INSERT INTO PAGES (BODY, NAME) VALUES ({v}, '{n}')" for n, v in (
            ("text", "'one' + CHR(13) + CHR(10) + 'two' + CHR(10) + CHR(10) + 'Two too' + CHR(10)"), ("empty", "''"),
            ("json", "' [1, 2]'"), ("almost", "'[1, 2'"), ("page", "'<!DOCTYPE html><p>'"), ("xml", "'<?xml version=' + CHR(34) + '1.0'"),
            ("gif", "'GIF89a' + CHR(0) + CHR(1)"), ("pdf", "'%PDF-1.7'"), ("zip", "'PK' + CHR(3) + CHR(4)"),
            ("wav", "'RIFF' + CHR(0) + '234WAVEfmt'"), ("video", "CHR(0) + CHR(0) + CHR(0) + CHR(24) + 'ftypisom'"), ("other", "'a' + CHR(0) + 'b'"), ("letter", "'GIF89a ID3'"))])
        check("the table of memos", [] if made.count("INSERT affected 1 row(s)") == 13 else ["13 rows expected"], made)
        # A memo cell holds the number of an object; SQL has to use its text (DQ-0466).
        # The transaction is undone, so the cases below find the table as it was.
        gives("UPDATE and DELETE use a memo's text", ["13", "[1, 2 more [1, 2", "13", "12", "DOT_THROWN", "[1, 2 almost"], """TRY
TRANSACTION
DELETE FROM PAGES WHERE BODY = '4'
? count()
UPDATE PAGES SET BODY = BODY + ' more', NAME = BODY WHERE BODY = '[1, 2'
show()
? count()
DELETE FROM PAGES WHERE BODY = '[1, 2 more'
? count()
THROW "undo"
ENDTRANSACTION
CATCH e
? e.Code
ENDTRY
show()
FUNCTION count()
FOR EACH r IN QUERY
SELECT COUNT(*) AS N FROM PAGES
ENDQUERY
RETURN r.N
ENDFOR
ENDFUNC
FUNCTION show()
FOR EACH r IN QUERY
SELECT BODY, NAME FROM PAGES WHERE ID = 4
ENDQUERY
? r.BODY, r.NAME
ENDFOR
ENDFUNC
""", "USE PAGES")
        gives("kinds of memos", ["text TextMemo text/plain 18", "empty TextMemo text/plain 0", "json StructuredTextMemo application/json 7", "almost TextMemo text/plain 5",
                                 "page TextMemo text/html 18", "xml StructuredTextMemo application/xml 18", "gif ImageMemo image/gif 8", "pdf DocumentMemo application/pdf 8",
                                 "zip CompressedMemo application/zip 4", "wav AudioMemo audio/wav 15", "video VideoMemo video/mp4 12",
                                 "other BinaryMemo application/octet-stream 3", "letter TextMemo text/plain 10"],
              'LOCAL m\nFOR EACH r IN QUERY\nSELECT P.* FROM PAGES P ORDER BY ID\nENDQUERY\nm = r.Memo("Pages.Body")\n? r.NAME, m.Kind, m.Type, m.Size\nENDFOR\n', "USE PAGES")
        page = "CLASS Page FOR TABLE PAGES\nENDCLASS\n"
        gives("lines of a memo", ["4 [one] [two] [] [Two too]", "1 2 4 0 .T.", "0 1", ".T. 8", "{ImageMemo}", ".T. .T."],
              """LOCAL p = Page.Find(1)
LOCAL m = p.Memo("BODY")
LOCAL lines = m.Lines()
? lines.Count, "[" + lines[1] + "] [" + lines[2] + "] [" + lines[3] + "] [" + lines[4] + "]"
? m.Find("one"), m.Find("two"), m.Find("Two"), m.Find("three"), m.Text() = p.BODY
LOCAL none = Page.Find(2).Memo("BODY")
? none.Lines().Count, none.Find("") + 1
p.BODY = "changed!"
? m.Size = 18, p.Memo("BODY").Size
? Page.Find(7).Memo("BODY")
? m.Find(NULL) IS NULL, Page.New().Memo("BODY") IS NULL
""" + page, "USE PAGES")
        refused = "LOCAL p = Page.Find(7)\n" + "".join(caught(x) for x in (
            'p.Memo("NAME")', 'p.Memo("NOPE")', "p.Memo(1)", "p.Memo()", 'p.Memo("BODY").Lines()', 'p.Memo("BODY").Text()', 'Page.Find(1).Memo("BODY").Find(1)', 'p.Memo("BODY").Size = 2'))
        gives("what a memo refuses", ["DOT_NOT_MEMO", "DOT_MEMBER", "DOT_TYPE", "FUNC_PARAM_COUNT", "DOT_MEMBER", "DOT_MEMBER", "DOT_TYPE", "DOT_READ_ONLY"], refused + page, "USE PAGES")
        gives("a class with its own Memo()", ["mine"], "? Page.Find(1).Memo()\nCLASS Page FOR TABLE PAGES\nMETHOD Memo()\nRETURN \"mine\"\nENDMETHOD\nENDCLASS\n", "USE PAGES")

        got = dot('LOCAL a = Agent("mermaid")\n? a, a.Name, a.Effect, a.Engine, a.Status, LEN(a.Summary) > 0, LEN(a.Inputs) > 0\nLOCAL r = a.Run("PAGES TEXT")\n'
                  '? r, r.Verdict, r.Items, RIGHT(r.Output, 4), LEN(r.Message) > 0\n? r.Output\n', "USE PAGES")
        check("an agent", [] if got[:2] == ["{Agent} MERMAID PRODUCE CODE active .T. .T.", "{AgentResult} OK 1 .mmd .T."] and len(got) == 3 and Path(got[2]).is_file() else ["wrong"], "\n".join(got))
        gives("an agent that changes things", ["DRYRUN", "DOT_AGENT", "OK"], '? Agent("CLEANUP").Run("TEMP").Verdict\n' + caught('Agent("MERMAID").Run("PAGES APPLY")') + '? Agent("CLEANUP").Run("TEMP APPLY").Verdict\n', "USE PAGES")
        gives("what an agent refuses", ["DOT_AGENT_MISSING", "DOT_TYPE", "DOT_AGENT", "DOT_TYPE", "FUNC_PARAM_COUNT", "DOT_MEMBER", "DOT_CONTEXT", ".T."],
              "".join(caught(x) for x in ('Agent("NOPE")', "Agent(1)", 'Agent("MERMAID").Run()', 'Agent("MERMAID").Run(1)', 'Agent("MERMAID").Run("A", "B")', 'Agent("MERMAID").Stop()',
                                          'TRANSACTION\nAgent("MERMAID").Run("PAGES")\nENDTRANSACTION')) + "? Agent(NULL) IS NULL\n", "USE PAGES")
        got = dot('? Agent("MERMAID", "ALL")\n')
        check("Agent() takes one argument", [] if len(got) == 1 and "FUNC_PARAM_COUNT" in got[0] else ["wrong"], "\n".join(got))

        # ---- minidbs ---------------------------------------------------------------
        refill()
        made = run(["CREATE X64 STU (ID N(5), NAME C(10) NULL, NOTES M NULL)", "SET UNIQUE FIELD ID PRIMARY",
                    "SQLSEL INSERT INTO STU (NAME, NOTES) VALUES ('Ann', 'first note')", "SQLSEL INSERT INTO STU (NAME, NOTES) VALUES ('Bob', 'second')",
                    "INDEX ON NAME TAG NAME", "CLOSE", "CREATE X64 ENR (EID N(5), SID N(5))", "SET UNIQUE FIELD EID PRIMARY",
                    "SQLSEL INSERT INTO ENR (SID) VALUES (2)", "CLOSE", "CREATE X64 SHELF (ID N(5), SNAP W NULL)", "SET UNIQUE FIELD ID PRIMARY", "CLOSE"])
        check("the tables to seal", [] if made.count("INSERT affected 1 row(s)") == 3 else ["3 rows expected"], made)
        camp = """CLASS Campus INHERITS Workspace
TABLES STU, ENR
METHOD Count()
RETURN Stu.All().Count
ENDMETHOD
METHOD Pack(name)
RETURN THIS.Seal(name)
ENDMETHOD
ENDCLASS
CLASS Stu FOR TABLE STU
ENDCLASS
CLASS Shelf FOR TABLE SHELF
ENDCLASS
"""
        sealed = "LOCAL db\nUSING WORKSPACE c = Campus()\ndb = c.Seal()\nENDUSING\n"
        gives("a sealed workspace", ["{MiniDB} .T. MINIDB 1 .T. 2 STU ENR .T.", "camp camp"],
              """LOCAL db, d
USING WORKSPACE c = Campus()
db = c.Seal()
d = c.Pack("camp").Name
ENDUSING
? db, db.Name = "", db.Format, db.Size > 1000, db.Tables.Count, db.Tables[1], db.Tables[2], LEN(db.Definition()) > 0
? d, MiniDB("camp").Name
""" + camp)
        ram = data / "tmp" / "minidb"
        gives("a minidb opens in memory, and the tables on disk stay as they are", ["M Bob 1 Ann first note", "3 Cy", "2 first note", "2"], sealed + """USING WORKSPACE m = db
FOR EACH r IN QUERY
SELECT S.NAME, E.EID FROM STU S JOIN ENR E ON E.SID = S.ID
ENDQUERY
? m.Name, r.NAME, r.EID, Stu.Find(1).NAME, Stu.Find(1).NOTES
ENDFOR
LOCAL s = Stu.New()
s.NAME = "Cy"
s.Save()
s = Stu.Find(1)
s.NOTES = "changed"
s.Save()
? Stu.All().Count, Stu.Find(3).NAME
ENDUSING
USING WORKSPACE c = Campus()
? c.Count(), Stu.Find(1).NOTES
ENDUSING
USING WORKSPACE c = Campus.From(db)
? c.Count()
ENDUSING
""" + camp)
        check("nothing of a minidb stays on disk", [] if not ram.exists() else ["left behind"], str(ram))
        gives("minidbs in each other", ["3 2 3"], sealed + """LOCAL changed, a, b
USING WORKSPACE m = db
TRANSACTION
INSERT INTO STU (NAME) VALUES ('Cy')
ENDTRANSACTION
a = Stu.All().Count
changed = m.Seal()
USING WORKSPACE n = db
b = Stu.All().Count
ENDUSING
ENDUSING
USING WORKSPACE c = Campus.From(changed)
? a, b, c.Count()
ENDUSING
""" + camp)
        back = data / "dbf" / "copy"
        gives("a minidb goes back to disk", [".T.", "DOT_FILE_EXISTS"],
              sealed + 'USING WORKSPACE m = db\n? RIGHT(m.WriteBack("copy"), 4) = "copy"\n' + caught('m.WriteBack("copy")') +
              'ENDUSING\n' + camp)
        gives("the tables that went back", ["2 second"], "? Stu.All().Count, Stu.Find(2).NOTES\n" + camp, "SETPATH DBF " + back.as_posix())
        names = sorted(p.name.upper() for p in back.iterdir()) if back.exists() else []
        check("what goes back to disk", [] if names == ["ENR.DBF", "STU.DBF", "STU.DTX"] else ["other files"], " ".join(names))
        gives("a minidb in a BLOB field", [".T. BinaryMemo application/x-x64base-minidb", "2 Ann", "3", "SQL_0A000", "DOT_TYPE", "DOT_TYPE"], sealed + """LOCAL s = Shelf.New(), t
s.SNAP = db
s.Save()
? LEN(s.SNAP) = db.Size, s.Memo("SNAP").Kind, s.Memo("SNAP").Type
USING WORKSPACE c = Campus.From(s.Memo("SNAP").AsDatabase())
? c.Count(), Stu.Find(1).NAME
ENDUSING
t = Shelf.New()
t.SNAP = "a" + CHR(0) + "b"
t.Save()
? LEN(t.SNAP)
""" + caught('s.SNAP = "x"\ns.Save()') + caught("LOCAL n = Stu.New()\nn.NOTES = db\nn.Save()") + caught("t.SNAP = 3\nt.Save()") + camp)
        gives("a minidb with a minidb inside", ["1 2"], sealed + """LOCAL outer
USING WORKSPACE o
OPEN TABLES SHELF
LOCAL s = Shelf.New()
s.SNAP = db
s.Save()
outer = o.Seal()
ENDUSING
USING WORKSPACE o = outer
USING WORKSPACE c = Campus.From(Shelf.Find(1).Memo("SNAP").AsDatabase())
? outer.Tables.Count, c.Count()
ENDUSING
ENDUSING
""" + camp)
        bare = caught("LOCAL s = Stu.New()\ns.NOTES = \"no name\"\ns.Save()")
        (data / "dbf" / "schemas").mkdir(exist_ok=True)   # makes the folder a database with rules
        gives("the rules go with the tables", ["SQL_23000", "SQL_23000", "4"], sealed + "USING WORKSPACE m = db\n" + bare + 'm.WriteBack("ruled")\nENDUSING\nUSING WORKSPACE c = Campus()\n' + bare +
              "ENDUSING\n? LEN(\"done\")\n" + camp, "USE STU", "RULE DEFINE NM REQUIRED ON", "RULE BIND STU.NAME TO NM", "CLOSE")
        check("the rules that went back to disk", [] if (data / "dbf" / "ruled" / "schemas" / "SYSRULE.dbf").is_file() else ["no SYSRULE"], "")
        gives("what a minidb refuses", ["DOT_MINIDB", "DOT_TYPE", ".T.", "DOT_MINIDB", "DOT_TYPE", "DOT_TYPE", "DOT_TYPE", "DOT_TYPE", "DOT_MEMBER", "FUNC_PARAM_COUNT", "FUNC_PARAM_COUNT"],
              sealed + caught('MiniDB("nope")') + caught("MiniDB(1)") + "? MiniDB(NULL) IS NULL\n" + caught('Stu.Find(1).Memo("NOTES").AsDatabase()') +
              "".join(caught("USING WORKSPACE m = " + x + "\n? 1\nENDUSING") for x in ("NULL", '"camp"', "Campus.From(NULL)", "Campus.From(7)")) + caught("db.Open()") + caught("db.Definition(1)") +
              "USING WORKSPACE w\n" + caught("w.WriteBack()") + "ENDUSING\n" + camp)
        gives("only the tables of the minidb are there", ["1 STU", "DOT_TABLE_MISSING", "DOT_TABLE_MISSING"],
              "LOCAL db\nUSING WORKSPACE w\nOPEN TABLES STU\ndb = w.Seal()\nENDUSING\n? db.Tables.Count, db.Tables[1]\n" + caught("USING WORKSPACE c = Campus.From(db)\n? 1\nENDUSING") +
              caught("USING WORKSPACE m = db\nOPEN TABLES ENR\nENDUSING") + camp)
        gives("no sealing inside a transaction, and none after the end", ["DOT_CONTEXT", "DOT_CONTEXT", "DOT_CLOSED"],
              "LOCAL keep\nUSING WORKSPACE c = Campus()\nkeep = c\n" + caught("TRANSACTION\nc.Seal()\nENDTRANSACTION") + caught('TRANSACTION\nc.WriteBack("x")\nENDTRANSACTION') + "ENDUSING\n" + caught("keep.Seal()") + camp)
        gives("a class with its own Seal()", ["mine 1000"], 'USING WORKSPACE o = Own()\n? o.Seal()\nENDUSING\nCLASS Own INHERITS Workspace\nTABLES STU\nMETHOD Seal()\nRETURN "mine " + STR(1000, 4)\nENDMETHOD\nENDCLASS\n')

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
