#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: the three-way comparison of the CLI, the ODBC driver and the JDBC driver over the same read probes
# project: project.x64base.jdbc
# lane: AIF-196
# owner: member.derald
# status: experimental
# invoked_by: tools/jdbc/compare/Invoke-JdbcComparison.ps1 (REGRESSION RUN JDBC_COMPARE)
"""Compare what the CLI, the ODBC driver and the JDBC driver answer to the same SQL.

The ODBC side is a finished run of tools/odbc_inspect: its fixture tables, its copy
of Cascade, its probes and its raw answers. Nothing here restates a probe.

  plan   write the probe list for JDBC, and a probe file that reads every Cascade
         table whole, for tools/odbc_inspect/OdbcProbeRunner.ps1
  run    start a scratch x64base_sqld over the same tables, ask it over JDBC, ask
         the CLI, compare, and write the summary (exit 0 PASS, 1 FAIL, 2 not run)
  self-test

ODBC is the middle: JDBC and the CLI are each compared with it. Compared are the
outcome (answered, refused, stopped while fetching), the SQLSTATE, the warnings, the
column names and types, the row count and every cell. The CLI prints no SQLSTATE and
no column types, so for it the outcome, the row count and the cells are compared.

A value may be written differently and still be the same value. RULES below names
every such rule, and the summary counts how often each was used. Anything else must
be listed in accepted_differences.csv with its reason, or the run fails.

Writes are not asked here. The driver's own WriteTest runs the write.* and txn.* probes
against scratch copies and holds each to what probes.psd1 wants from ODBC; its report
is read into the same summary, and a failed or skipped test fails the run.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from collections import Counter
from decimal import Decimal, InvalidOperation
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
KINDS = {"exec", "prepare", "params", "scroll"}
LINE = "\x1e"                    # a line break inside a probe's SQL, in list.tsv
WRITES = re.compile(r"\s*(INSERT|UPDATE|DELETE)\b", re.I)
MEMBER = "member.ai.sqldtest"   # src/tools/sqld_test_host.cpp

RULES = {
    "number": "the same number written with other trailing zeros or a leading zero",
    "moment": "the same date, or date and time, in another text form",
    "logical": "a logical field: 1/0 in ODBC, true/false in JDBC, T/F in the CLI",
    "cli-null": "SQL NULL, which the CLI prints as .NULL. or as blanks",
}
# ODBC type name -> what JDBC calls the same column (docs/contracts/X64BASE_XWP_V1.md 10.1).
TYPES = {
    "BIT": {"BOOLEAN"}, "WCHAR": {"CHAR"}, "WVARCHAR": {"VARCHAR"}, "WLONGVARCHAR": {"LONGVARCHAR"},
    "TIMESTAMP": {"TIMESTAMP WITH TIME ZONE"},
    "SMALLINT": {"BIGINT"}, "INTEGER": {"BIGINT", "INTEGER"},   # N(n,0): ODBC picks the smallest type that fits (WM-11)
    "DOUBLE": {"DOUBLE", "DECIMAL"},                            # F: a DECIMAL over XWP, B: a DOUBLE
}


def as_list(v):
    return [] if v is None else v if isinstance(v, list) else [v]


def moment(text: str):
    m = re.fullmatch(r"(\d{4})-?(\d\d)-?(\d\d)(?:[T ]?(\d\d):?(\d\d)(?::?(\d\d)(?:\.(\d{1,9}))?)?Z?)?", text)
    if not m:
        return None
    y, mo, d, h, mi, s, f = m.groups()
    try:
        dt.date(int(y), int(mo), int(d))
    except ValueError:
        return None
    return (y, mo, d, h or "00", mi or "00", s or "00", (f or "").rstrip("0"))


def same(odbc: str, other: str, side: str, column_type: str = ""):
    """'' for the same text, a RULES name for the same value, None for a difference."""
    a, b = odbc.rstrip(), other.rstrip()
    if a == b:
        return ""
    if side == "cli" and a == "NULL" and b in ("", ".NULL."):
        return "cli-null"
    if column_type.startswith("BIT") and (a, b.lower()) in {("1", "true"), ("0", "false"), ("1", "t"), ("0", "f")}:
        return "logical"
    if column_type.startswith(("TIMESTAMP", "DATE")) and moment(a) and moment(a) == moment(b):
        return "moment"
    try:
        # Only for a column that holds numbers: '007' and '7' are two different names.
        if re.match(r"(BIGINT|INTEGER|SMALLINT|TINYINT|DECIMAL|NUMERIC|DOUBLE|FLOAT|REAL)", column_type) and Decimal(a) == Decimal(b):
            return "number"
    except InvalidOperation:
        pass
    return None


def outcome(r) -> str:
    if r["Rc"] not in ("SQL_SUCCESS", "SQL_SUCCESS_WITH_INFO"):
        return "refused"
    bad = r.get("FetchRc") or any("<SQL_ERROR>" in row for row in as_list(r.get("Rows")))
    return "stopped" if bad else "answered"


def states(r):
    """(first error SQLSTATE, sorted warnings). Two kinds of ODBC notes are not warnings
    about the data: 01004 (the probe's small buffer) and the planner's 'SQLSEL: ...' notes."""
    error, warnings = "", set()
    for d in as_list(r.get("Diags")):
        state = d.get("State") or ""
        if state.startswith("01"):
            if state != "01004" and not (d.get("Message") or "").startswith("SQLSEL: "):
                warnings.add(state)
        elif not error:
            error = state
    return error, sorted(warnings)


def split_column(text: str):
    m = re.fullmatch(r"(.*?) ([A-Z][A-Z ]*)\((\d+(?:,\d+)?)\)( NULL)?", text)
    return (m[1], m[2], m[3], bool(m[4])) if m else (text, "", "", False)


def compare(o, x, side: str, used: Counter):
    """The differences between ODBC's answer and one other side's: [(aspect, text)]."""
    out = []
    a, b = outcome(o), outcome(x)
    if a != b:
        out.append(("outcome", f"ODBC {a} {states(o)[0]}, {side} {b} {states(x)[0]}".rstrip()))
        return out
    if side == "jdbc":
        (ea, wa), (eb, wb) = states(o), states(x)
        if ea != eb:
            out.append(("state", f"ODBC {ea or 'none'}, JDBC {eb or 'none'}"))
        if wa != wb:
            out.append(("warning", f"ODBC {wa}, JDBC {wb}"))
    if a == "refused":
        return out
    columns = [split_column(c) for c in as_list(o.get("Columns"))]
    if side == "jdbc":
        theirs = [split_column(c) for c in as_list(x.get("Columns"))]
        if [c[0] for c in columns] != [c[0] for c in theirs]:
            out.append(("columns", f"ODBC {[c[0] for c in columns]}, JDBC {[c[0] for c in theirs]}"))
        else:
            for c, t in zip(columns, theirs):
                if t[1] not in TYPES.get(c[1], {c[1]}):
                    out.append(("type", f"{c[0]}: ODBC {c[1]}, JDBC {t[1]}"))
                if c[3] != t[3]:
                    out.append(("nullable", f"{c[0]}: ODBC {c[3]}, JDBC {t[3]}"))
    if o["RowCount"] != x["RowCount"]:
        out.append(("rows", f"ODBC {o['RowCount']}, {side} {x['RowCount']}"))
        return out
    runs = as_list(o.get("ExecutionRowCounts"))   # ODBC keeps them for repeated statements only
    if side == "jdbc" and runs and runs != as_list(x.get("ExecutionRowCounts")):
        out.append(("rows", "the repeated executions differ in row count"))
    for n, row in enumerate(as_list(o.get("Rows"))):
        got = x["Rows"][n]
        if len(row) != len(got):
            out.append(("value", f"row {n + 1}: {len(row)} columns, {side} {len(got)}"))
            continue
        for k, (p, q) in enumerate(zip(row, got)):
            p, q = "NULL" if p is None else str(p), "NULL" if q is None else str(q)
            rule = same(p, q, side, " ".join(columns[k][1:3]) if k < len(columns) else "")
            if rule is None:
                out.append(("value", f"row {n + 1} {columns[k][0]}: ODBC {p[:60]!r}, {side} {q[:60]!r}"))
            elif rule:
                used[rule] += 1
            used["cells " + side] += 1
    return out


# ---- the three sides ---------------------------------------------------------

def plan(probes, tables):
    rows = []
    for p in probes:
        if p.get("Kind") not in KINDS or not p.get("Sql") or p.get("Flavor", "nolmdb") != "nolmdb" or p.get("CliSetup"):
            continue
        if p.get("Orientation", 1) != 1:   # an ODBC call the SQL has no part in
            continue
        rows.append([p["Id"], p.get("Root") or "fixtures", p["Kind"], p.get("GetAs", "wchar"), str(p.get("Repeat", 1)),
                     "\x1f".join(as_list(p.get("Params"))), p["Sql"].replace("\r\n", "\n").replace("\n", LINE)])
    for t in tables:
        rows.append([f"table.{t}", "cascade", "exec", "wchar", "1", "", f"SELECT * FROM {t}"])
    for r in rows:
        if any(c in cell for cell in r for c in "\t\r\n"):
            raise SystemExit(f"jdbc_compare: a tab in the text of probe {r[0]}")
    return rows


def write_plan(a):
    probes = as_list(json.loads(a.probes.read_text(encoding="utf-8-sig")))
    tables = sorted(json.loads(a.oracle.read_text(encoding="utf-8-sig"))["Counts"])
    a.work.mkdir(parents=True, exist_ok=True)
    rows = plan(probes, tables)
    (a.work / "list.tsv").write_text("".join("\t".join(r) + "\n" for r in rows), encoding="utf-8", newline="\n")
    quote = lambda s: "'" + s.replace("'", "''") + "'"
    body = "".join(f"  @{{ Id={quote(r[0])}; Group='cascade'; Kind='exec'; Root='cascade'; Sql={quote(r[6])}; Want=@{{ Rc='OK' }} }}\n"
                   for r in rows if r[0].startswith("table."))
    (a.work / "tables.psd1").write_text("@{ Probes = @(\n" + body + ") }\n", encoding="utf-8", newline="\n")
    print(f"plan: {len(rows)} questions, {len(tables)} of them whole Cascade tables")
    return 0


def start_host(a, work: Path, data: Path):
    scratch = work / "server"
    p = subprocess.Popen([str(a.host), str(a.sqld), str(scratch), f"fixtures={data}", f"cascade={data / 'cascade'}"],
                         stdin=subprocess.PIPE, stdout=(work / "host.log").open("w"), stderr=subprocess.STDOUT)
    for _ in range(300):
        if (scratch / "port").exists():
            return p, (scratch / "port").read_text().strip(), scratch / "token"
        if p.poll() is not None:
            break
        time.sleep(0.1)
    stop_host(p)
    raise RuntimeError("the scratch server did not start: " + (work / "host.log").read_text(errors="replace").strip())


def stop_host(p):
    if p.stdin and not p.stdin.closed:
        p.stdin.close()   # sqld_test_host stops its server when its input ends
    try:
        p.wait(30)
    except subprocess.TimeoutExpired:
        p.kill()


def ask_jdbc(a, work: Path, port: str, token: Path):
    classes = work / "classes"
    classes.mkdir()
    sources = sorted(str(p) for p in (ROOT / "bindings/jdbc/src/main/java").rglob("*.java")) + [str(HERE / "JdbcProbes.java")]
    exe = lambda n: str(a.java_home / "bin" / n) if a.java_home else n
    subprocess.run([exe("javac"), "--release", "11", "-encoding", "UTF-8", "-nowarn", "-d", str(classes), *sources], check=True)
    services = ROOT / "bindings/jdbc/src/main/resources"
    out = work / "jdbc.json"
    cp = os.pathsep.join([str(classes), str(services)])
    subprocess.run([exe("java"), "-Dfile.encoding=UTF-8", "-Duser.timezone=UTC", "-cp", cp, "JdbcProbes",
                    port, str(token), MEMBER, str(work / "list.tsv"), str(out)], check=True)
    return {r["Id"]: r for r in json.loads(out.read_text(encoding="utf-8"))["Results"]}


def parse_cli(text: str, wanted):
    lines, out = text.split("\n"), {}
    begin = {}
    for i, line in enumerate(lines):
        m = re.search(r"JCMP-BEGIN-(\S+)", line)
        if m:
            begin[m[1]] = i
        m = re.search(r"JCMP-END-(\S+)", line)
        if m and m[1] in begin:
            block = lines[begin[m[1]] + 1:i]
            r = {"Rc": "SQL_ERROR", "RowCount": 0, "Rows": [], "Text": " ".join(block)[:300]}
            for k, b in enumerate(block):
                n = re.match(r"(\d+) row\(s\) selected", b)
                if n:
                    count = int(n[1])
                    r = {"Rc": "SQL_SUCCESS", "RowCount": count,
                         "Rows": [[c.strip() for c in y.split(" | ")] for y in block[k - count:k]]}
            out[m[1]] = r
    missing = [w for w in wanted if w not in out]
    if missing:
        raise RuntimeError(f"the CLI answered {len(out)} of {len(wanted)} questions; first missing: {missing[0]}")
    return out


def ask_cli(a, work: Path, data: Path, rows, tables_of):
    copy = work / "cli_data"       # its own copy: USE may write beside a table
    shutil.copytree(data, copy)
    out = {}
    for db, folder in (("fixtures", copy), ("cascade", copy / "cascade")):
        # The CLI has no parameters, and no read-only mode: asked to write, it writes.
        ask = [r for r in rows if r[1] == db and not r[5] and not WRITES.match(r[6])]
        text = ["SET ECHO OFF", "STOP_ON_ERROR OFF", f"SET PATH DBF {folder.as_posix()}"]
        for r in ask:
            text.append("CLOSE ALL")
            for i, t in enumerate(tables_of(r), 1):
                text += [f"SELECT {i}", f"USE {t}"]
            text += [f'? "JCMP-BEGIN-{r[0]}"', "SQLSEL " + r[6].replace(LINE, " "), f'? "JCMP-END-{r[0]}"']
        script = work / f"cli_{db}.dts"
        script.write_text("\n".join([*text, "CLOSE ALL", "QUIT", ""]), encoding="utf-8", newline="\n")
        home = work / f"cli_{db}"
        home.mkdir()
        with (work / f"cli_{db}.txt").open("wb") as log:
            subprocess.run([str(a.cli), "--script", str(script)], cwd=home, stdin=subprocess.DEVNULL, stdout=log,
                           stderr=subprocess.STDOUT, timeout=900)
        out.update(parse_cli((work / f"cli_{db}.txt").read_text(encoding="utf-8", errors="replace"), [r[0] for r in ask]))
    return out


# ---- the verdict -------------------------------------------------------------

def read_accepted(path: Path):
    out = {}
    with path.open(encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f):
            key = (r["PROBE"], r["SIDE"], r["ASPECT"])
            if key in out or r["SIDE"] not in ("jdbc", "cli") or not r["REASON"].strip():
                raise SystemExit(f"jdbc_compare: bad or repeated accepted difference {key}")
            out[key] = r["REASON"]
    return out


def judge(odbc, sides, accepted, wrong=()):
    """wrong: the probes ODBC itself fails; agreeing with a wrong answer proves nothing."""
    lines, used, seen, bad, compared = [], Counter(), set(), 0, Counter()
    for pid in sorted(set(wrong) & {p for answers in sides.values() for p in answers}):
        bad += 1
        lines.append(f"DIFFERENT odbc {pid}: ODBC misses what probes.psd1 wants; run REGRESSION RUN ODBC_DRIVER")
    for side, answers in sides.items():
        for pid, x in answers.items():
            o = odbc.get(pid)
            if o is None or o.get("Skipped"):
                bad += 1
                lines.append(f"DIFFERENT {side} {pid}: ODBC gave no answer ({(o or {}).get('Skipped', 'not run')})")
                continue
            compared[side] += 1
            diffs = compare(o, x, side, used)
            for aspect in dict.fromkeys(d[0] for d in diffs):
                texts = [d[1] for d in diffs if d[0] == aspect]
                key = (pid, side, aspect)
                if key in accepted:
                    seen.add(key)
                    lines.append(f"ACCEPTED {side} {pid} {aspect}: {accepted[key]}")
                else:
                    bad += 1
                    more = f" (and {len(texts) - 3} more)" if len(texts) > 3 else ""
                    lines.append(f"DIFFERENT {side} {pid} {aspect}: " + "; ".join(texts[:3]) + more)
    for key in accepted:
        if key not in seen:
            lines.append(f"CLOSED {key[1]} {key[0]} {key[2]}: no longer differs; delete its line in accepted_differences.csv")
    return lines, used, compared, bad


def judge_writes(suite):
    """(counts line, problems) from the JUnit report of the driver's write tests. A
    skipped test proves nothing, so it is a problem, and so is a run of none."""
    n = {k: int(suite.get(k, 0)) for k in ("tests", "failures", "errors", "skipped")}
    lines = []
    for case in suite.iter("testcase"):
        for problem in case:
            if problem.tag in ("failure", "error", "skipped"):
                message = " ".join((problem.get("message") or "").split())[:200]
                lines.append(f"DIFFERENT jdbc write test {case.get('name')}: {problem.tag} {message}".rstrip())
    if not lines and (n["tests"] == 0 or n["failures"] + n["errors"] + n["skipped"]):
        lines.append(f"DIFFERENT jdbc write tests: the report counts {n}")
    failed = n["failures"] + n["errors"]
    return f"WRITES jdbc {n['tests']} tests, {failed} failed, {n['skipped']} skipped", lines


def hashes(folder: Path):
    return {p.relative_to(folder).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in sorted(folder.rglob("*")) if p.is_file()}


def run(a):
    work, data = a.work, a.run / "data"
    rows = [line.split("\t") for line in (work / "list.tsv").read_text(encoding="utf-8").split("\n") if line]
    probes = {p["Id"]: p for p in as_list(json.loads(a.probes.read_text(encoding="utf-8-sig")))}
    odbc = {}
    for f in (a.run / "raw.json", work / "tables.json"):
        odbc.update({r["Id"]: r for r in json.loads(f.read_text(encoding="utf-8-sig"))["Results"]})
    for d in ("server", "classes", "cli_data", "cli_fixtures", "cli_cascade"):
        shutil.rmtree(work / d, ignore_errors=True)
    before = hashes(data)
    host, port, token = start_host(a, work, data)
    try:
        jdbc = ask_jdbc(a, work, port, token)
    finally:
        stop_host(host)
    if len(jdbc) != len(rows):
        raise RuntimeError(f"JDBC answered {len(jdbc)} of {len(rows)} questions")
    after = hashes(data)
    changed = sorted(k for k in before.keys() | after.keys() if before.get(k) != after.get(k))
    tables_of = lambda r: [r[0][6:]] if r[0].startswith("table.") else as_list(probes[r[0]].get("Tables"))
    cli = ask_cli(a, work, data, rows, tables_of)

    report = json.loads(a.report.read_text(encoding="utf-8-sig"))
    wrong = [p["Id"] for p in report["Probes"] if p["Verdict"] == "FAIL"]
    lines, used, compared, bad = judge(odbc, {"jdbc": jdbc, "cli": cli}, read_accepted(a.accepted), wrong)
    if changed:
        bad += 1
        lines.append("DIFFERENT the read-only server changed table files: " + ", ".join(changed[:5]))
    writes, problems = judge_writes(ET.parse(a.writes).getroot())
    bad += len(problems)
    lines += problems
    count = Counter(line.split(" ", 1)[0] for line in lines)
    ok = bad == 0
    text = ["JDBC_COMPARE v1", f"ODBC inspection: gate {report['Gate']}, {len(wrong)} probe(s) failed of {len(report['Probes'])}",
            f"COMPARED jdbc {compared['jdbc']} questions, {used['cells jdbc']} cells; cli {compared['cli']} questions, {used['cells cli']} cells",
            writes,
            *(f"RULE {k}: {used[k]} cells -- {v}" for k, v in RULES.items()),
            *sorted(lines),
            f"RESULT different {count['DIFFERENT']}, accepted {count['ACCEPTED']}, closed {count['CLOSED']}",
            f"JDBC_COMPARE_VERDICT: {'PASS' if ok else 'FAIL'}"]
    partial = a.summary.with_name(a.summary.name + ".partial")
    partial.write_text("\n".join(text) + "\n", encoding="utf-8")
    partial.replace(a.summary)
    print("\n".join(text))
    return 0 if ok else 1


def self_test():
    ok = {"Rc": "SQL_SUCCESS", "FetchRc": None, "RowCount": 1, "Columns": ["ID BIGINT(4) NULL", "N WVARCHAR(5) NULL"],
          "Rows": [["7", "007"]], "ExecutionRowCounts": [1], "Diags": []}
    far = lambda **k: {**ok, "Columns": ["ID BIGINT(4) NULL", "N VARCHAR(5) NULL"], **k}
    aspects = lambda o, x, s="jdbc": [d[0] for d in compare(o, x, s, Counter())]
    note = lambda st, m="": [{"State": st, "Message": m}]
    checks = [
        (aspects(ok, far()), []),
        (aspects(ok, far(Rows=[["7.00", "007"]])), []),
        (aspects(ok, far(Rows=[["7", "7"]])), ["value"]),                     # text is not a number
        (aspects(ok, far(Rows=[["8", "007"]])), ["value"]),
        (aspects(ok, far(RowCount=0, Rows=[])), ["rows"]),
        (aspects(ok, far(Rc="SQL_ERROR")), ["outcome"]),
        (aspects(ok, far(FetchRc="SQL_ERROR")), ["outcome"]),
        (aspects(ok, far(Rows=[["<SQL_ERROR>", "007"]])), ["outcome"]),
        (aspects(ok, far(Diags=note("01000", "blank read as NULL"))), ["warning"]),
        (aspects({**ok, "Diags": note("01004") + note("01000", "SQLSEL: a scan")}, far()), []),
        (aspects({**ok, "Rc": "SQL_ERROR", "Diags": note("42S02") + note("42000")}, far(Rc="SQL_ERROR", Diags=note("42S02"))), []),
        (aspects({**ok, "Rc": "SQL_ERROR", "Diags": note("42S02")}, far(Rc="SQL_ERROR", Diags=note("42000"))), ["state"]),
        (aspects(ok, far(Columns=["ID DECIMAL(4) NULL", "M VARCHAR(5) NULL"])), ["columns"]),
        (aspects(ok, far(Columns=["ID DECIMAL(4) NULL", "N VARCHAR(5)"])), ["type", "nullable"]),
        (aspects(ok, {"Rc": "SQL_SUCCESS", "RowCount": 1, "Rows": [["7", "007"]]}, "cli"), []),
        (same("NULL", "", "cli"), "cli-null"), (same("NULL", "", "jdbc"), None),
        (same("1", "true", "jdbc", "BIT 1"), "logical"), (same("1", "true", "jdbc", "WVARCHAR 5"), None),
        (same("2024-01-15 12:00:00.250000000", "2024-01-15T12:00:00.25Z", "jdbc", "TIMESTAMP 23,3"), "moment"),
        (same("2024-01-15 12:00:00", "2024-01-15T12:00Z", "jdbc", "TIMESTAMP 23,3"), "moment"),
        (same("2024-01-15 12:00:00", "20240115120001", "cli", "TIMESTAMP 23,3"), None),
        (judge({"p": ok}, {"jdbc": {"p": far(RowCount=0, Rows=[])}}, {})[3], 1),
        (judge({"p": ok}, {"jdbc": {"p": far(RowCount=0, Rows=[])}}, {("p", "jdbc", "rows"): "why"})[3], 0),
        (judge({}, {"jdbc": {"p": far()}}, {})[3], 1),                         # ODBC silent is never a pass
        (judge({"p": ok}, {"jdbc": {"p": far()}}, {("p", "jdbc", "rows"): "why"})[0][0][:6], "CLOSED"),
        (judge({"p": ok}, {"jdbc": {"p": far()}}, {}, ["p", "q"])[3], 1),
        (parse_cli("? JCMP-BEGIN-a\nID\n7 | x\n1 row(s) selected\nJCMP-END-a", ["a"])["a"]["Rows"], [["7", "x"]]),
        (parse_cli("JCMP-BEGIN-a\nSQLSEL: no\nJCMP-END-a", ["a"])["a"]["Rc"], "SQL_ERROR"),
    ]
    suite = lambda body, **k: judge_writes(ET.fromstring(
        "<testsuite " + " ".join(f'{n}="{v}"' for n, v in {"tests": 1, "failures": 0, "errors": 0, "skipped": 0, **k}.items()) + f">{body}</testsuite>"))[1]
    checks += [
        (suite('<testcase name="a"/>'), []),
        (len(suite("", tests=0)), 1),                                          # no test is never a pass
        (len(suite('<testcase name="a"><skipped/></testcase>', skipped=1)), 1),
        (suite('<testcase name="a"><failure message="x  y"/></testcase>', failures=1), ["DIFFERENT jdbc write test a: failure x y"]),
        (len(suite('<testcase name="a"/>', errors=1)), 1),
    ]
    bad = [(i, got, want) for i, (got, want) in enumerate(checks) if got != want]
    for b in bad:
        print("self-test FAIL", *b)
    print(f"jdbc_compare self-test: {len(checks) - len(bad)}/{len(checks)}")
    return 1 if bad else 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("do", choices=["plan", "run", "self-test"])
    for n, h in (("work", "scratch folder"), ("probes", "probes.psd1 as JSON"), ("oracle", "cascade_oracle.json"),
                 ("run", "the ODBC inspection's run folder"),
                 ("report", "the ODBC inspection's JSON report"), ("sqld", "x64base_sqld"), ("host", "sqld_test_host"),
                 ("cli", "dottalkpp"), ("writes", "JUnit XML of the write tests"), ("summary", "file to write"), ("java-home", "JDK 11 or newer (default: PATH)")):
        p.add_argument("--" + n, type=Path, help=h)
    p.add_argument("--accepted", type=Path, default=HERE / "accepted_differences.csv")
    a = p.parse_args()
    if a.do == "self-test":
        return self_test()
    if a.do == "plan":
        return write_plan(a)
    try:
        return run(a)
    except (RuntimeError, OSError, subprocess.SubprocessError) as e:
        print(f"jdbc_compare: not run: {e}")
        return 2


if __name__ == "__main__":
    sys.exit(main())
