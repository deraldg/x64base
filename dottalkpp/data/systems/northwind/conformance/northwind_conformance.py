#!/usr/bin/env python3
"""Ask every SQL engine the same Northwind questions and compare the answers.

  python conformance/northwind_conformance.py                     every engine found here
  python conformance/northwind_conformance.py --engines x64base,sqlite
  python conformance/northwind_conformance.py --write-key         save SQL Server's answers as the key

Correctness only: no timing is taken or printed. Northwind is far too small for one.

Verdicts, per question and engine:
  MATCH      the same answer as the key
  EXPLAINED  a different answer, for the reason questions.py gives
  FAIL       a different answer nobody has explained, or an error
  REVIEW     questions.py explains a difference, but not this one: the answer now matches,
             or it differs in another way than the one written down there
An engine that is not installed is SKIPPED, and the report says so.

The key is answers/*.csv, written by SQL Server from Microsoft's own script. Until it exists,
PostgreSQL or SQLite stands in where it is not itself expected to differ.
Exit code: 0 all good, 1 any FAIL or REVIEW, 2 nothing could be compared.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import decimal
import io
import json
import os
import re
import shutil
import sqlite3
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
BUNDLE = HERE.parent
DATA = BUNDLE.parents[1]                       # dottalkpp/data
sys.path[:0] = [str(HERE), str(BUNDLE / "scripts")]
import northwind_source as src                 # noqa: E402
from questions import QUESTIONS, text_for      # noqa: E402

ANSWERS = HERE / "answers"
NULL = None
SCRATCH_DB = "x64base_northwind"               # SQL Server and PostgreSQL: created, used, dropped


class Skip(Exception):
    """The engine is not available on this machine."""


# --- engines: each gives {question id: rows} or {question id: "error text"} ---

class Sqlite:
    name = "sqlite"

    def __init__(self, a):
        self.con = sqlite3.connect(":memory:")
        src.load_sqlite(self.con)
        self.version = "SQLite " + sqlite3.sqlite_version

    def ask(self, questions):
        out = {}
        for q in questions:
            try:
                out[q.id] = self.con.execute(text_for(q, self.name)).fetchall()
            except sqlite3.Error as e:
                out[q.id] = f"{e}"
        return out


# DuckDB and PostgreSQL load the generated CSV files with their own CSV readers.

class DuckDb:
    name = "duckdb"

    def __init__(self, a):
        try:
            import duckdb
        except ImportError:
            raise Skip("the duckdb Python package is not installed")
        self.err = duckdb.Error
        self.con = duckdb.connect(":memory:")
        for table, info in src.parse().items():
            self.con.execute(src.create_sql(table, info))
            feed = (BUNDLE / "feed" / f"{src.x64_name(table)}.csv").as_posix().replace("'", "''")
            self.con.execute(f"COPY \"{table}\" FROM '{feed}' (HEADER, NULLSTR '\\N')")
        self.version = "DuckDB " + duckdb.__version__

    def ask(self, questions):
        out = {}
        for q in questions:
            try:
                out[q.id] = self.con.execute(text_for(q, self.name)).fetchall()
            except self.err as e:
                out[q.id] = str(e).splitlines()[0]
        return out


class Postgres:
    """Through psql, so no Python driver is needed. psql asks for the password itself, or reads
    it from PGPASSWORD or the password file; this script never sees it."""
    name = "postgres"

    def __init__(self, a):
        found = sorted(Path(r"C:\Program Files\PostgreSQL").glob("*/bin/psql.exe")) if os.name == "nt" else []
        self.psql = a.psql or shutil.which("psql") or (str(found[-1]) if found else None)
        if not self.psql:
            raise Skip("psql was not found")
        self.host, self.user = a.pg_host, a.pg_user
        self.version = "PostgreSQL"

    def ask(self, questions):
        mark = "==NW=="
        L = ["\\set QUIET on", "\\set ON_ERROR_STOP on", "\\encoding UTF8", "\\pset null '\\\\N'", "\\pset format csv",
             "\\pset tuples_only on", f"DROP DATABASE IF EXISTS {SCRATCH_DB};",
             f"CREATE DATABASE {SCRATCH_DB} ENCODING 'UTF8' TEMPLATE template0 "
             "LOCALE_PROVIDER icu ICU_LOCALE 'en-US' LOCALE 'C';", f"\\connect {SCRATCH_DB}"]
        for table, info in src.parse().items():
            feed = (BUNDLE / "feed" / f"{src.x64_name(table)}.csv").as_posix()
            # Unquoted names in the questions fold to lower case, so the columns are created unquoted.
            create = re.sub(r'"(\w+)"', r"\1", src.create_sql(table, info))
            target = table if " " not in table else f'"{table}"'
            L += [create + ";", f"\\copy {target} FROM '{feed}' WITH (FORMAT csv, HEADER, NULL '\\N')"]
        L += ["\\set ON_ERROR_STOP off", f"\\echo {mark}VERSION", "SHOW server_version;"]
        for q in questions:
            L += [f"\\echo {mark}{q.id}", text_for(q, self.name) + ";"]
        L += [f"\\echo {mark}END", "\\connect postgres", f"DROP DATABASE {SCRATCH_DB};"]
        cmd = [self.psql, "-X", "-U", self.user, "-d", "postgres", "-f", "-"]
        if self.host:
            cmd += ["-h", self.host]
        # Errors go to the same stream, so each one lands under its own question.
        run = subprocess.run(cmd, input="\n".join(L) + "\n", stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True, encoding="utf-8", errors="replace",
                             env={**os.environ, "PGCLIENTENCODING": "UTF8"})
        parts = re.split(rf"(?m)^{mark}(\w+)\n", run.stdout)
        blocks = dict(zip(parts[1::2], parts[2::2]))
        if "END" not in blocks:
            raise Skip("PostgreSQL could not be used: " + " ".join(run.stdout.split())[:300])
        self.version = "PostgreSQL " + blocks["VERSION"].strip()
        out = {}
        for q in questions:
            text = blocks[q.id]
            err = re.search(r"(?m)^psql:.*?ERROR:\s*(.*)$", text)
            out[q.id] = err.group(1) if err else [[NULL if c == "\\N" else c for c in r]
                                                  for r in csv.reader(io.StringIO(text))]
        return out


class SqlServer:
    """Runs Microsoft's script as it is, in a scratch database that is dropped at the end."""
    name = "sqlserver"

    def __init__(self, a):
        try:
            import pyodbc
        except ImportError:
            raise Skip("the pyodbc Python package is not installed")
        self.err = pyodbc.Error
        drivers = [d for d in pyodbc.drivers() if re.match(r"ODBC Driver \d+ for SQL Server", d)]
        if not drivers and not a.sqlserver:
            raise Skip("no 'ODBC Driver NN for SQL Server' is installed")
        conn = a.sqlserver or (f"DRIVER={{{sorted(drivers)[-1]}}};SERVER=(local);"
                               "Trusted_Connection=Yes;TrustServerCertificate=Yes")
        try:
            self.con = pyodbc.connect(conn, autocommit=True, timeout=10)
        except pyodbc.Error as e:
            raise Skip(f"SQL Server did not answer: {str(e)[:200]}")
        cur = self.con.cursor()
        v = cur.execute("SELECT CAST(SERVERPROPERTY('ProductVersion') AS varchar(40)), "
                        "CAST(SERVERPROPERTY('Edition') AS varchar(80))").fetchone()
        self._drop(cur)
        # The collation Northwind was written for; the server's own default may differ.
        cur.execute(f"CREATE DATABASE {SCRATCH_DB} COLLATE SQL_Latin1_General_CP1_CI_AS")
        cur.execute(f"USE {SCRATCH_DB}")
        for batch in re.split(r"(?im)^\s*go\s*$", src.source_text()):
            if batch.strip():
                cur.execute(batch)
                while cur.nextset():
                    pass
        cur.execute("SET LANGUAGE us_english")
        self.version = f"SQL Server {v[0]} {v[1]}, collation SQL_Latin1_General_CP1_CI_AS"

    @staticmethod
    def _drop(cur):
        cur.execute("USE master")
        cur.execute(f"IF DB_ID('{SCRATCH_DB}') IS NOT NULL BEGIN "
                    f"ALTER DATABASE {SCRATCH_DB} SET SINGLE_USER WITH ROLLBACK IMMEDIATE; DROP DATABASE {SCRATCH_DB} END")

    def ask(self, questions):
        out, cur = {}, self.con.cursor()
        for q in questions:
            try:
                out[q.id] = [list(r) for r in cur.execute(text_for(q, self.name)).fetchall()]
            except self.err as e:
                out[q.id] = str(e)[:300]
        self._drop(cur)
        return out


def find_engine(given=None) -> Path:
    # Default: the recipe book's staged copy. The engine finds its data folder from where it sits.
    exe = Path(given) if given else DATA.parent / "bench_engine" / ("dottalkpp.exe" if os.name == "nt" else "dottalkpp")
    if not exe.is_file():
        raise Skip(f"no engine at {exe}; pass --engine")
    return exe


def run_engine(exe, opening, asks):
    """Run a script: the opening lines, then each (id, command). Returns {id: output text}, version."""
    script = list(opening) + ["SET TALK OFF", "ECHO ==VERSION", "VERSION"]
    for i, command in asks:
        script += [f"ECHO =={i}", command]
    script.append("ECHO ==END")
    with tempfile.TemporaryDirectory() as tmp:
        dts = Path(tmp) / "northwind_ask.dts"
        dts.write_text("\n".join(script) + "\n", encoding="utf-8")
        run = subprocess.run([str(exe), "--script", str(dts)], cwd=DATA, stdin=subprocess.DEVNULL,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    text = run.stdout.decode("utf-8", errors="replace").replace("\r\n", "\n")
    parts = re.split(r"(?m)^\. ; ==(\w+)\n", text)
    blocks = dict(zip(parts[1::2], parts[2::2]))
    if "END" not in blocks:
        raise Skip("the engine did not finish the script: " + text[-300:])
    version = re.search(r"beta \S+ \w+", blocks["VERSION"])
    return blocks, "x64base " + (version.group() if version else "")


def x64_rows(text):
    """The table SQLSEL printed, as rows of text; or, when it printed none, what it said."""
    lines = text.removeprefix(". ").split("\n")
    end = next((i for i, l in enumerate(lines) if re.match(r"\d+ row\(s\) selected", l)), None)
    if end is None:
        return " ".join(text.split())[:300]
    want = int(lines[end].split()[0])
    lines = [l for l in lines[:end] if not l.startswith("SQLSEL:")]
    width, rows, held = lines[0].count(" | ") + 1, [], ""
    for l in lines[1:]:
        held += l                              # a text value may hold a line break
        if held.count(" | ") + 1 < width:
            held += "\n"
            continue
        rows.append([NULL if c in (".NULL.", "<UNMATCHED>") else c for c in held.split(" | ")])
        held = ""
    if len(rows) != want:
        return f"could not read the engine's table: {len(rows)} rows read, {want} reported"
    return rows


class X64base:
    name = "x64base"

    def __init__(self, a):
        self.exe = find_engine(a.engine)
        if not (BUNDLE / "lmdb").is_dir():
            raise Skip("the search files are not built; run scripts/northwind_lmdb.dts once")

    def ask(self, questions):
        opening = (BUNDLE / "scripts" / "northwind_open.dts").read_text(encoding="utf-8").splitlines()
        blocks, self.version = run_engine(
            self.exe, opening, [(q.id, "SQLSEL " + text_for(q, self.name).removeprefix("SELECT ")) for q in questions])
        return {q.id: x64_rows(blocks[q.id]) for q in questions}


ENGINES = {c.name: c for c in (SqlServer, Sqlite, DuckDb, Postgres, X64base)}


# --- comparing ---------------------------------------------------------------

TOLERANCE = decimal.Decimal("0.00005")         # half of money's fourth decimal


def cell(v):
    """One value in one form for every engine: None, Decimal, ISO date text, or text."""
    if v is None:
        return None
    if isinstance(v, bool):
        return decimal.Decimal(int(v))
    if isinstance(v, (dt.datetime, dt.date)):
        return v.strftime("%Y-%m-%d")
    if isinstance(v, (int, decimal.Decimal)):
        return decimal.Decimal(v)
    if isinstance(v, float):
        return decimal.Decimal(repr(v))
    return str(v).rstrip(" ")                  # fixed-width text columns are padded


def align(rows, kinds):
    """Text-only engines (x64base, psql, the CSV key) say '18.0000' and '19960704000000'; read
    those as the kind of value the question's reference column holds."""
    out = []
    for r in rows:
        line = []
        for v, kind in zip(r, kinds):
            v = cell(v)
            if isinstance(v, str) and kind == "number":
                v = {"F": "0", "T": "1", "f": "0", "t": "1"}.get(v, v)
                try:
                    v = decimal.Decimal(v)
                except decimal.InvalidOperation:
                    pass
            elif isinstance(v, str) and kind == "date":
                m = re.fullmatch(r"(\d{4})-?(\d\d)-?(\d\d)(?:[ T]?00:?00:?00)?", v)
                v = "-".join(m.groups()) if m else v
            line.append(v)
        out.append(line)
    return out


def kinds_of(rows, width):
    """number, date or text for each column, from typed rows (SQL Server, SQLite, DuckDB)."""
    kinds = []
    for i in range(width):
        vals = [r[i] for r in rows if r[i] is not None]
        if vals and all(isinstance(v, (int, float, decimal.Decimal)) for v in vals):
            kinds.append("number")
        elif vals and all(isinstance(v, (dt.datetime, dt.date)) or
                          re.fullmatch(r"\d{4}-\d\d-\d\d 00:00:00", str(v)) for v in vals):
            kinds.append("date")
        else:
            kinds.append("text")
    return kinds


def same(a, b):
    if isinstance(a, decimal.Decimal) and isinstance(b, decimal.Decimal):
        return abs(a - b) <= TOLERANCE
    return a == b


def sort_key(row):
    # Rounded numbers only choose the order; the comparison itself uses the full values.
    return [(v is not None, f"{v:.2f}" if isinstance(v, decimal.Decimal) else v or "") for v in row]


def difference(want, got, ordered):
    """'' when the two answers agree, else the first disagreement in words."""
    if len(want) != len(got):
        return f"{len(got)} rows, the key has {len(want)}"
    if want and len(want[0]) != len(got[0]):
        return f"{len(got[0])} columns, the key has {len(want[0])}"
    if not ordered:
        want, got = sorted(want, key=sort_key), sorted(got, key=sort_key)
    off = [(w, g) for w, g in zip(want, got) if not all(map(same, w, g))]
    if not off:
        return ""
    a, b = next((a, b) for a, b in zip(*off[0]) if not same(a, b))
    show = lambda v: "NULL" if v is None else f"{round(v, 4).normalize():f}" if isinstance(v, decimal.Decimal) else v
    return f"{len(off)} of {len(want)} row(s) differ, first: {show(b)}, the key has {show(a)}"


# --- the saved key -----------------------------------------------------------

def write_key(questions, rows, version):
    ANSWERS.mkdir(exist_ok=True)
    kinds = {}
    for q in questions:
        kinds[q.id] = kinds_of(rows[q.id], len(rows[q.id][0]))
        with (ANSWERS / f"{q.id}.csv").open("w", encoding="utf-8", newline="") as fh:
            w = csv.writer(fh, lineterminator="\n")
            data = [["\\N" if v is None else str(v) for v in map(cell, r)] for r in rows[q.id]]
            w.writerows(data if q.ordered else sorted(data))
    key = {"answered_by": version, "source_sha256": src.SOURCE_SHA256, "date": dt.date.today().isoformat(),
           "questions": {q.id: {"sql": text_for(q, "sqlserver"), "kinds": kinds[q.id]} for q in questions}}
    (ANSWERS / "key.json").write_text(json.dumps(key, indent=2) + "\n", encoding="utf-8", newline="\n")


def read_key(questions):
    p = ANSWERS / "key.json"
    if not p.is_file():
        return None
    key = json.loads(p.read_text(encoding="utf-8"))
    rows, kinds, stale = {}, {}, []
    for q in questions:
        k = key["questions"].get(q.id)
        if not k or k["sql"] != text_for(q, "sqlserver"):
            stale.append(q.id)                 # the question changed after SQL Server answered it
            continue
        with (ANSWERS / f"{q.id}.csv").open(encoding="utf-8", newline="") as fh:
            rows[q.id] = [[NULL if c == "\\N" else c for c in r] for r in csv.reader(fh)]
        kinds[q.id] = k["kinds"]
    return {"by": key["answered_by"], "rows": rows, "kinds": kinds, "stale": stale}


# --- the run -----------------------------------------------------------------

def main() -> int:
    ap = argparse.ArgumentParser(description="The same Northwind questions, asked of every SQL engine.")
    ap.add_argument("--engines", default=",".join(ENGINES), help="comma list of: " + ", ".join(ENGINES))
    ap.add_argument("--only", help="comma list of question ids, such as N05,N21")
    ap.add_argument("--write-key", action="store_true", help="save SQL Server's answers as the answer key")
    ap.add_argument("--report", type=Path, help="also write the report to this Markdown file")
    ap.add_argument("--items", type=Path, help="also write x64base's verdicts here, one line each (the recipe book reads it)")
    ap.add_argument("--engine", help="path of the dottalkpp program")
    ap.add_argument("--sqlserver", help="ODBC connection string for SQL Server")
    ap.add_argument("--psql", help="path of the psql program")
    ap.add_argument("--pg-host", default="localhost")
    ap.add_argument("--pg-user", default="postgres")
    a = ap.parse_args()
    names = a.engines.split(",")
    unknown = [n for n in names if n not in ENGINES]
    if unknown:
        ap.error(f"unknown engine: {', '.join(unknown)}")
    questions = [q for q in QUESTIONS if not a.only or q.id in a.only.split(",")]

    got, versions, skipped = {}, {}, {}
    for n in names:
        try:
            e = ENGINES[n](a)
            got[n] = e.ask(questions)
            versions[n] = e.version
        except Skip as why:
            skipped[n] = str(why)

    if a.write_key:
        bad = [q for q, r in got.get("sqlserver", {}).items() if isinstance(r, str)]
        if "sqlserver" not in got or bad or a.only:
            print("The key was NOT written: SQL Server must answer every question. " +
                  skipped.get("sqlserver", "") + " ".join(f"{q}: {got['sqlserver'][q]}" for q in bad))
            return 2
        write_key(questions, got["sqlserver"], versions["sqlserver"])
    key = read_key(questions)

    lines, counts = [], {n: dict.fromkeys(("MATCH", "EXPLAINED", "FAIL", "REVIEW", "no key"), 0) for n in got}
    for q in questions:
        if key and q.id in key["rows"]:
            by, want, kinds = "key", key["rows"][q.id], key["kinds"][q.id]
        else:
            can = [n for n in ("sqlserver", "sqlite", "postgres", "duckdb") if isinstance(got.get(n, {}).get(q.id), list)]
            by = next((n for n in can if n not in q.differs), None)
            typed = next((n for n in can if n != "postgres"), None)      # psql returns text only
            by = by if typed else None
            if by:
                want = got[by][q.id]
                kinds = kinds_of(got[typed][q.id], len(got[typed][q.id][0]))
        verdicts = {}
        for n in got:
            r = got[n][q.id]
            if by is None:
                verdicts[n] = ("no key", "" if isinstance(r, list) else r)
            elif isinstance(r, str):
                verdicts[n] = ("FAIL", r)
            else:
                d = difference(align(want, kinds), align(r, kinds), q.ordered)
                if n in q.differs:
                    expected, reason = q.differs[n]
                    verdicts[n] = ("EXPLAINED", f"{d}. {reason}") if d == expected else \
                                  ("REVIEW", f"{d or 'the same answer'}. questions.py explains a different case: "
                                             f"{expected}. {reason}")
                else:
                    verdicts[n] = ("FAIL", d) if d else ("MATCH", "")
            counts[n][verdicts[n][0]] += 1
        lines.append((q, verdicts))

    out = ["# Northwind conformance report", "",
           "Data: Microsoft's Northwind script (MIT). No timings are taken.", ""]
    out.append(f"Answer key: {key['by']}." if key else
               "Answer key: not saved yet; another engine stands in where it can.")
    if key and key["stale"]:
        out.append(f"Changed since the key was written, so not covered by it: {', '.join(key['stale'])}.")
    out += ["", "| Engine | Match | Explained | Fail | Review | No key |", "|---|---|---|---|---|---|"]
    for n in got:
        c = counts[n]
        out.append(f"| {versions[n]} | {c['MATCH']} | {c['EXPLAINED']} | {c['FAIL']} | {c['REVIEW']} | {c['no key']} |")
    out += [f"| {n} | skipped: {' '.join(why.split())} | | | | |" for n, why in skipped.items()]
    out += ["", "| Question | " + " | ".join(got) + " |", "|---|" + "---|" * len(got)]
    out += [f"| {q.id} {q.title} | " + " | ".join(v[n][0] for n in got) + " |" for q, v in lines]
    notes = [f"- **{q.id}, {n}: {v[n][0]}.** {' '.join(v[n][1].split())}" for q, v in lines for n in got if v[n][1]]
    if notes:
        out += ["", "## Differences", ""] + notes
    text = "\n".join(out) + "\n"
    print(text)
    if a.report:
        a.report.write_text(text, encoding="utf-8", newline="\n")
    if a.items and "x64base" in got:
        said = [f"{'PASS' if v['x64base'][0] in ('MATCH', 'EXPLAINED') else 'FAIL'} {q.id}: "
                f"{len(got['x64base'][q.id]) if isinstance(got['x64base'][q.id], list) else 0} row(s); "
                + " ".join(": ".join(filter(None, v["x64base"])).split()) for q, v in lines]
        a.items.write_text("\n".join(said + [f"TOTAL {len(said)}"]) + "\n", encoding="utf-8", newline="\n")
    if not any(c["MATCH"] for c in counts.values()):
        return 2
    return 1 if any(c["FAIL"] or c["REVIEW"] for c in counts.values()) else 0


if __name__ == "__main__":
    sys.exit(main())
