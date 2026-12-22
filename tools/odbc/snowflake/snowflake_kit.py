#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: odbc_client
# layer: tool
# owns: the Snowflake trial test kit: stand-in source, DotScript writer, grader
# project: project.x64base.odbc
# lane: snowflake-pull-pdlc
# owner: member.derald
# status: candidate
# entry: python tools/odbc/snowflake/snowflake_kit.py make|grade|selftest
# invoked_by: tools/checks/pr/Check-SNOWFLAKEKIT-Windows.ps1, manual
"""snowflake_kit.py -- pull Snowflake's TPC-H sample tables with ODBC IMPORT and compare (DQ-0227).

The engine does the work: every statement is an ODBC command of dottalkpp. This script only
writes the DotScript, builds the stand-in for the rehearsal, and compares what landed with the
house TPC-H-derived feeds (dottalkpp/data/systems/tpch_derived), which DuckDB's dbgen wrote.

  make --mode rehearse   stand-in: a SQLite file filled from the SF 0.01 feeds (no account needed)
  make --mode live       Snowflake: the DSN x64base_snowflake + the credential target "snowflake"
  grade --mode ...       compare the landed tables, print one verdict line per step
  selftest               check the comparer itself; no engine, no feeds

Both modes run the same import and totals statements, so the rehearsal proves the commands, the
schema files, the exports and the grading. It does not prove the Snowflake driver, the token or
Snowflake's own type reporting; the live run does.

No secret passes through here. The token lives in the Windows Credential Manager (ODBC CRED SET).
Exit: 0 all PASS, 1 a FAIL, 2 cannot run, 3 not run yet.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import re
import sqlite3
import sys
from decimal import ROUND_HALF_UP, Decimal, InvalidOperation
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
TPCH = ROOT / "dottalkpp" / "data" / "systems" / "tpch_derived"
WORK = ROOT / "tmp" / "snowflake_kit"
SCALE = {"rehearse": "sf0_01", "live": "sf1"}
DSN = "x64base_snowflake"
CRED = "snowflake"

# table -> (order by, slice). Every value of the slice is compared; the totals cover whole tables.
TABLES = {
    "region": ("r_regionkey", ""),
    "nation": ("n_nationkey", ""),
    "supplier": ("s_suppkey", "s_suppkey <= 2000"),
    "customer": ("c_custkey", "c_custkey <= 5000"),
    "part": ("p_partkey", "p_partkey <= 5000"),
    "partsupp": ("ps_partkey, ps_suppkey", "ps_partkey <= 2500"),
    "orders": ("o_orderkey", "o_orderkey <= 20000"),
    "lineitem": ("l_orderkey, l_linenumber", "l_orderkey <= 20000"),
}
# table -> (key column, money column or None): count, key sum and money sum over the whole table.
TOTALS = {"region": ("r_regionkey", None), "nation": ("n_nationkey", None),
          "supplier": ("s_suppkey", "s_acctbal"), "customer": ("c_custkey", "c_acctbal"),
          "part": ("p_partkey", "p_retailprice"), "partsupp": ("ps_partkey", "ps_supplycost"),
          "orders": ("o_orderkey", "o_totalprice"), "lineitem": ("l_orderkey", "l_extendedprice")}
# Whole cents, not 0.05 and 0.07: SQLite 3.43.2 (the Windows ODBC driver) reads a typed 0.07 as
# just under the stored one and drops those rows. Snowflake decimals give the same answer either way.
Q06_WHERE = ("l_shipdate >= '1994-01-01' AND l_shipdate < '1995-01-01' "
             "AND ROUND(l_discount * 100) BETWEEN 5 AND 7 AND l_quantity < 24")

# Live only: how Snowflake's own types land. (id, what it shows, select, expectation)
# expectation: "land" must land, "refuse" must be refused, "record" is written down, not graded.
PROBES = [
    ("types", "everyday types", "land",
     "SELECT CAST(42 AS NUMBER(10,0)) AS n_int, CAST(-12.34 AS NUMBER(12,2)) AS n_dec, "
     "CAST(NULL AS NUMBER(10,0)) AS n_null, CAST(1.5 AS DOUBLE) AS f_dbl, TRUE AS b_true, "
     "CAST('2026-12-21' AS DATE) AS d_date, CAST('2026-12-21 10:11:12' AS TIMESTAMP_NTZ(0)) AS t_ntz, "
     "CAST('Zurich' AS VARCHAR(20)) AS c_text"),
    ("tz_utc", "TIMESTAMP_TZ turned into UTC in the query (the G2 workaround)", "land",
     "SELECT CAST(CONVERT_TIMEZONE('UTC', CAST('2026-12-21 10:11:12 -0800' AS TIMESTAMP_TZ(0))) "
     "AS TIMESTAMP_NTZ(0)) AS t_utc"),
    ("tz_raw", "TIMESTAMP_TZ as it is (G2)", "record",
     "SELECT CAST('2026-12-21 10:11:12 -0800' AS TIMESTAMP_TZ(0)) AS t_tz"),
    ("fraction", "a timestamp with a fraction of a second", "refuse",
     "SELECT CAST('2026-12-21 10:11:12.345' AS TIMESTAMP_NTZ(3)) AS t_frac"),
    ("variant", "VARIANT (JSON)", "record",
     "SELECT PARSE_JSON('{\"a\": 1, \"b\": [2, 3]}') AS v_json"),
    ("time", "TIME", "record", "SELECT CAST('10:11:12' AS TIME(0)) AS c_time"),
    ("binary", "BINARY", "record", "SELECT TO_BINARY('00FF10', 'HEX') AS w_bin"),
    ("bigint", "NUMBER(38,0) from COUNT-style whole numbers", "record",
     "SELECT CAST(9007199254740993 AS NUMBER(38,0)) AS n_big"),
]


# ------------------------------------------------------------------ house side
def schema_path(sf: str, table: str) -> Path:
    return TPCH / sf / "schemas" / f"{table}.schema.json"


def kinds_of(schema: Path) -> dict[str, str]:
    doc = json.loads(schema.read_text(encoding="utf-8"))
    return {f["name"].lower(): f["type"] for f in doc["fields"]}


def feed_rows(sf: str, table: str):
    """Rows of a house feed as dicts of text, streamed (SF 1 lineitem is 6 million rows)."""
    with (TPCH / sf / "feed" / f"{table}.psv").open(encoding="utf-8", newline="") as fh:
        head = next(fh).rstrip("\r\n").split("|")
        for line in fh:
            yield dict(zip(head, line.rstrip("\r\n").split("|")))


def in_slice(table: str, row: dict[str, str]) -> bool:
    where = TABLES[table][1]
    if not where:
        return True
    col, limit = where.split(" <= ")
    return int(row[col]) <= int(limit)


def house_slice(sf: str, table: str) -> list[dict[str, str]]:
    """The slice in the query's own ORDER BY (dbgen writes partsupp in another order)."""
    keys = TABLES[table][0].split(", ")
    return sorted((r for r in feed_rows(sf, table) if in_slice(table, r)), key=lambda r: [int(r[k]) for k in keys])


def cents(text: str) -> int:
    return int((Decimal(text) * 100).to_integral_value())


def house_totals(sf: str) -> dict[str, tuple[Decimal, Decimal, Decimal | None]]:
    """name -> (rows, key sum, money sum), in whole cents so nothing passes through a float."""
    out: dict[str, tuple[Decimal, Decimal, Decimal | None]] = {}
    for table, (key, money) in TOTALS.items():
        n = keys = amount = q06 = 0
        q01: dict[str, list[int]] = {}
        for r in feed_rows(sf, table):
            n += 1
            keys += int(r[key])
            if money:
                amount += cents(r[money])
            if table == "lineitem":
                price, disc, qty = cents(r["l_extendedprice"]), cents(r["l_discount"]), cents(r["l_quantity"])
                day = r["l_shipdate"]
                if "1994-01-01" <= day < "1995-01-01" and 5 <= disc <= 7 and qty < 2400:
                    q06 += price * disc
                if day <= "1998-09-02":
                    g = q01.setdefault(f"Q01 {r['l_returnflag']}{r['l_linestatus']}", [0, 0, 0])
                    g[0] += 1
                    g[1] += qty
                    g[2] += price * (100 - disc)
        out[table] = (Decimal(n), Decimal(keys), Decimal(amount) / 100 if money else None)
        if table == "lineitem":
            cent = Decimal("0.01")
            out["Q06"] = (Decimal(1), Decimal(0), (Decimal(q06) / 10000).quantize(cent, ROUND_HALF_UP))
            for name, (cnt, qty, disc_price) in q01.items():
                out[name] = (Decimal(cnt), Decimal(qty) / 100,
                             (Decimal(disc_price) / 10000).quantize(cent, ROUND_HALF_UP))
    return out


# ------------------------------------------------------------------ statements
def totals_sql() -> str:
    whole, money = "DECIMAL(18,0)", "DECIMAL(18,2)"
    parts = []
    for table, (key, amount) in TOTALS.items():
        amt = f"SUM({amount})" if amount else "NULL"
        parts.append(f"SELECT '{table}' AS t_name, CAST(COUNT(*) AS {whole}) AS n_rows, "
                     f"CAST(SUM({key}) AS {money}) AS n_keys, CAST({amt} AS {money}) AS n_amount FROM {table}")
    parts.append(f"SELECT 'Q06', CAST(1 AS {whole}), CAST(0 AS {money}), "
                 f"CAST(SUM(l_extendedprice * l_discount) AS {money}) FROM lineitem WHERE {Q06_WHERE}")
    parts.append(f"SELECT 'Q01 ' || l_returnflag || l_linestatus, CAST(COUNT(*) AS {whole}), "
                 f"CAST(SUM(l_quantity) AS {money}), CAST(SUM(l_extendedprice * (1 - l_discount)) AS {money}) "
                 "FROM lineitem WHERE l_shipdate <= '1998-09-02' GROUP BY l_returnflag, l_linestatus")
    return " UNION ALL ".join(parts)


TOTALS_SCHEMA = {
    "version": "1.0", "name": "totals", "encoding": "UTF-8", "date_policy": "ISO",
    "null_policy": "EMPTY_AS_NULL", "logical_policy": "TF",
    "fields": [{"name": "t_name", "type": "C", "length": 20, "required": True},
               {"name": "n_rows", "type": "N", "length": 19, "decimals": 0, "required": True},
               {"name": "n_keys", "type": "N", "length": 20, "decimals": 2, "required": True},
               {"name": "n_amount", "type": "N", "length": 20, "decimals": 2, "required": False,
                "nullable": True}]}

CAST_SQL = ("SELECT CAST(n_nationkey AS DECIMAL(10,0)) AS n_nationkey, n_name, "
            "CAST(n_regionkey AS DECIMAL(10,0)) AS n_regionkey, n_comment FROM nation ORDER BY n_nationkey")


def script_lines(mode: str, run: Path, connect: str) -> list[str]:
    sf = SCALE[mode]
    table_ref = "TPCH_SF1.NATION" if mode == "live" else "nation"
    lines = [f"* {mode}.dts -- written by tools/odbc/snowflake/snowflake_kit.py; do not edit, run make again.",
             "SET TALK ON", "STOP_ON_ERROR OFF",
             # The import history (SYSODBCIMP) belongs to this run, not to the work data.
             f"SET PATH SCHEMAS {run / 'schemas'}", f"SET PATH DBF {run}", f"SET PATH TMP {run}",
             # IMPORT ... OVERWRITE deletes indexes by table name from the INDEXES and LMDB roots
             # (DQ-0106). Both must be the run's own, or the work data's CUSTOMER index goes.
             f"SET PATH INDEXES {run / 'indexes'}", f"SET PATH LMDB {run / 'lmdb'}",
             f"ECHO SFK-RUN {run.name}"]

    def step(name: str, *cmds: str) -> None:
        lines.append(f"ECHO SFK-STEP {name}")
        lines.extend(cmds)

    def land(name: str, sql: str, schema: Path | None) -> None:
        target = run / name
        with_schema = f" SCHEMA {schema}" if schema else ""
        step(name, f"ODBC IMPORT sf TO {target}{with_schema} OVERWRITE QUERY {sql}",
             f"USE {target}", f"EXPORT TO {target}.txt PIPE", "CLOSE ALL")

    if mode == "rehearse":
        # No server name, so nothing is contacted: the answer only shows that the driver loads.
        step("driver", 'ODBC CONNECT nosrv DRIVER "Snowflake ODBC" UID=nobody')
    step("connect", connect, "ODBC STATUS")
    if mode == "live":
        step("session", "ODBC QUERY sf SELECT CURRENT_VERSION() AS version, CURRENT_USER() AS user_name, "
                        "CURRENT_ROLE() AS role_name, CURRENT_WAREHOUSE() AS warehouse")
    step("columns", f"ODBC COLUMNS sf {table_ref}")
    for table, (order, where) in TABLES.items():
        cond = f" WHERE {where}" if where else ""
        land(table, f"SELECT * FROM {table}{cond} ORDER BY {order}", schema_path(sf, table))
    land("totals", totals_sql(), run / "schemas" / "kit_totals.schema.json")
    step("g1_table", f"ODBC IMPORT sf {table_ref} TO {run / 'g1_table'} OVERWRITE")
    if mode == "live":
        land("g1_cast", CAST_SQL, None)
        for name, _, _, sql in PROBES:
            land("p_" + name, sql, None)
    step("readonly", "ODBC QUERY sf DELETE FROM nation")
    step("end", "ODBC DISCONNECT ALL")
    lines.append("ECHO SFK-END")
    return lines


def build_standin(sf: str, db: Path) -> None:
    """The SF 0.01 feeds as a SQLite file. Whole numbers are declared NUMERIC(38,0), the type
    Snowflake's sample tables use, so the G1 refusal shows up in the rehearsal too."""
    db.unlink(missing_ok=True)
    con = sqlite3.connect(db)
    for table in TABLES:
        doc = json.loads(schema_path(sf, table).read_text(encoding="utf-8"))
        cols, casts = [], []
        for f in doc["fields"]:
            kind = f["type"]
            cols.append(f"{f['name']} " + {"I": "NUMERIC(38,0)", "N": f"NUMERIC(12,{f.get('decimals', 0)})",
                                           "D": "DATE", "C": f"VARCHAR({f.get('length', 1)})"}[kind])
            casts.append(int if kind == "I" else float if kind == "N" else str)
        con.execute(f"CREATE TABLE {table} ({', '.join(cols)})")
        con.executemany(f"INSERT INTO {table} VALUES ({','.join('?' * len(cols))})",
                        ([c(v) for c, v in zip(casts, r.values())] for r in feed_rows(sf, table)))
    con.commit()
    con.close()


def make(mode: str, sqlite_driver: str) -> int:
    sf = SCALE[mode]
    missing = [str(p) for t in TABLES for p in (schema_path(sf, t), TPCH / sf / "feed" / f"{t}.psv")
               if not p.is_file()]
    if missing:
        print(f"FAIL  the {sf} bundle is incomplete, first missing file: {missing[0]}")
        return 2
    WORK.mkdir(parents=True, exist_ok=True)
    run = WORK / f"{mode}_{dt.datetime.now():%Y%m%d_%H%M%S}"
    for sub in ("schemas", "indexes", "lmdb"):
        (run / sub).mkdir(parents=True)
    (run / "schemas" / "kit_totals.schema.json").write_text(json.dumps(TOTALS_SCHEMA, indent=2) + "\n",
                                                            encoding="utf-8")
    if mode == "rehearse":
        db = WORK / "standin.sqlite"
        build_standin(sf, db)
        connect = f'ODBC CONNECT sf DRIVER "{sqlite_driver}" DATABASE={db}'
    else:
        connect = f"ODBC CONNECT sf DSN {DSN} UseCurrentCatalog=true CRED {CRED}"
    dts = WORK / f"{mode}.dts"
    dts.write_text("\n".join(script_lines(mode, run, connect)) + "\n", encoding="ascii")
    print(f"written: {dts}")
    print(f"run folder: {run}")
    return 0


# ------------------------------------------------------------------ grading
def norm(value: str, kind: str):
    """One spelling per value: numbers as Decimal, dates as digits, text without trailing blanks
    (a C field does not keep them)."""
    text = value.strip()
    if text in ("", ".NULL.", "NULL"):
        return None
    if kind in "INFBY":
        try:
            return Decimal(text)
        except InvalidOperation:
            return "not a number: " + text
    if kind == "D":
        return text.replace("-", "")
    return value.rstrip()


def read_export(path: Path) -> list[dict[str, str]]:
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    head = [h.strip().lower() for h in lines[0].split("|")]
    return [dict(zip(head, ln.split("|"))) for ln in lines[1:] if ln]


def diff_rows(have: list[dict], want: list[dict], kinds: dict[str, str]) -> str:
    """'' when equal, else the first difference in plain words. Order counts: both sides are
    sorted by the same key."""
    if len(have) != len(want):
        return f"{len(have)} rows landed, {len(want)} expected"
    bad = 0
    first = ""
    for i, (h, w) in enumerate(zip(have, want), 1):
        for col, kind in kinds.items():
            a, b = norm(h.get(col, "(no such column)"), kind), norm(w[col], kind)
            if a != b:
                bad += 1
                first = first or f"row {i}, {col}: landed {a!s}, expected {b!s}"
    return f"{bad} different value(s); first: {first}" if bad else ""


def sections(text: str) -> dict[str, str]:
    out: dict[str, str] = {}
    cur = None
    for line in text.splitlines():
        m = re.search(r"SFK-STEP (\S+)", line)
        if m:
            cur = m.group(1)
            out.setdefault(cur, "")
        elif cur:
            out[cur] += line + "\n"
    return out


def reason(section: str) -> str:
    """The line that says why, for the verdict row."""
    for line in section.splitlines():
        if line.strip().startswith("column ") and "--" in line:
            return line.strip()[:170]      # ODBC SCHEMA names the column and the reason
    for line in section.splitlines():
        if re.search(r"refused|REFUSED|failed --|FAILED|error|digits|fraction|not found", line):
            return line.strip()[:170]
    return (section.strip().splitlines() or ["no output"])[-1].strip()[:170]


def grade(mode: str) -> int:
    dts, out = WORK / f"{mode}.dts", WORK / f"{mode}_out.txt"
    if not dts.is_file() or not out.is_file():
        print(f"NOT RUN  {mode}: {'no transcript ' + str(out) if dts.is_file() else 'no script ' + str(dts)}")
        return 3
    run_name = re.search(r"SFK-RUN (\S+)", dts.read_text(encoding="ascii")).group(1)
    text = out.read_text(encoding="utf-8", errors="replace")
    if f"SFK-RUN {run_name}" not in text:
        print(f"NOT RUN  {mode}: the transcript belongs to an older script; run {dts.name} again")
        return 3
    sf, run, sec = SCALE[mode], WORK / run_name, sections(text)
    fails = 0

    def mark(name: str, ok: bool | None, note: str) -> None:
        nonlocal fails
        fails += ok is False
        print(f"{'RECORDED' if ok is None else 'PASS' if ok else 'FAIL'}  {name}: {note}")

    if "host commands are off" in text or "network is off" in text:
        print("FAIL  switches: DOTTALK_ALLOW_HOST_COMMANDS and DOTTALK_ALLOW_NETWORK must both be 1 in that window")
        return 1
    if "refused for" in text and "host.shell" in text:
        print("FAIL  login: USER LOGIN was not done before the script")
        return 1
    if mode == "rehearse":
        s = sec.get("driver", "")
        loaded = "CONNECT: nosrv failed" in s and not re.search(r"IM00[23]|specified driver could not|Can't open lib", s)
        # The driver is a Windows install; the Linux dry run has only the SQLite stand-in.
        mark("Snowflake driver loads", loaded if sys.platform == "win32" else None, reason(s))
    s = sec.get("connect", "")
    mark("connect", "sf connected" in s, next((ln.strip() for ln in s.splitlines() if "sf connected" in ln), reason(s))[:170])
    if "sf connected" not in s:
        return 1

    for table in TABLES:
        exp = run / f"{table}.txt"
        if not exp.is_file():
            mark(table, False, reason(sec.get(table, "")))
            continue
        have = read_export(exp)
        d = diff_rows(have, house_slice(sf, table), kinds_of(schema_path(sf, table)))
        mark(table, not d, d or f"{len(have)} rows, every value equal")

    exp = run / "totals.txt"
    if exp.is_file():
        have_t = {r["t_name"].strip(): r for r in read_export(exp)}
        # SQLite adds money as floating point; Snowflake adds exact decimals.
        slack = Decimal("0.01") if mode == "rehearse" else Decimal(0)
        for name, want in house_totals(sf).items():
            r = have_t.pop(name, None)
            if r is None:
                mark(f"totals {name}", False, "row missing")
                continue
            have_v = [norm(r[c], "N") for c in ("n_rows", "n_keys", "n_amount")]
            same = all((a is None) == (b is None) and (a is None or abs(a - b) <= slack)
                       for a, b in zip(have_v, want))
            mark(f"totals {name}", same, f"{want[0]} rows, equal" if same else
                 f"landed {[str(v) for v in have_v]}, expected {[str(v) for v in want]}")
        for name in have_t:
            mark(f"totals {name}", False, "not in the house data")
    else:
        mark("totals", False, reason(sec.get("totals", "")))

    s = sec.get("g1_table", "")
    if "IMPORT: OK" in s:
        mark("G1 whole-number columns", True, "the table landed without a schema file: G1 is closed")
    else:
        mark("G1 whole-number columns", "more digits than N(20)" in s, "refused, the known gap: " + reason(s))

    if mode == "live":
        exp = run / "g1_cast.txt"
        d = diff_rows(read_export(exp), house_slice(sf, "nation"), kinds_of(schema_path(sf, "nation"))) \
            if exp.is_file() else reason(sec.get("g1_cast", ""))
        mark("G1 workaround (CAST)", not d, d or "25 rows, every value equal")
        for name, what, expect, _ in PROBES:
            s, exp = sec.get("p_" + name, ""), run / f"p_{name}.txt"
            landed = "IMPORT: OK" in s and exp.is_file()
            if landed:
                sch = json.loads((run / f"p_{name}.schema.json").read_text(encoding="utf-8"))
                kinds = ", ".join(f"{f['name']} {f['type']}" for f in sch["fields"])
                rows = exp.read_text(encoding="utf-8", errors="replace").splitlines()
                note = f"{what}: landed as {kinds}; value {rows[1].strip() if len(rows) > 1 else '(none)'}"
            else:
                note = f"{what}: {reason(s)}"
            if name == "tz_utc" and landed:
                ok = "181112" in re.sub(r"\D", "", rows[1])
            else:
                ok = None if expect == "record" else landed == (expect == "land")
            mark("type " + name, ok, note)

    mark("read-only", "read-only" in sec.get("readonly", "") and "refused" in sec.get("readonly", ""),
         reason(sec.get("readonly", "")))
    leaks = [p.name for p in [dts, out, *run.rglob("*.json")]
             if re.search(r"PWD=(?!\*\*\*)[^;\s]", p.read_text(encoding="utf-8", errors="replace"))]
    mark("no secret in files", not leaks, "transcript, script and sidecars" if not leaks else ", ".join(leaks))
    mark("script finished", "SFK-END" in text, "end marker")
    return 1 if fails else 0


def index_roots_own(mode: str) -> bool:
    """Both index roots point into the run folder before the first import."""
    run = Path("run")
    lines = script_lines(mode, run, "ODBC CONNECT sf")
    first = next(i for i, ln in enumerate(lines) if ln.startswith("ODBC IMPORT"))
    return all(f"SET PATH {slot} {run / slot.lower()}" in lines[:first] for slot in ("INDEXES", "LMDB"))


def selftest() -> int:
    kinds = {"k": "I", "a": "N", "d": "D", "t": "C"}
    row = {"k": "1", "a": "2.50", "d": "1996-01-02", "t": " x "}
    checks = [
        ("equal rows", diff_rows([{"k": "1", "a": "2.5", "d": "19960102", "t": " x"}], [row], kinds) == ""),
        ("wrong value seen", "a: landed 2.51" in diff_rows([{**row, "a": "2.51"}], [row], kinds)),
        ("missing row seen", "0 rows landed" in diff_rows([], [row], kinds)),
        ("leading blank counts", diff_rows([{**row, "t": "x"}], [row], kinds) != ""),
        ("missing column seen", diff_rows([{"k": "1", "a": "2.5", "d": "19960102"}], [row], kinds) != ""),
        ("NULL is not zero", norm(".NULL.", "N") is None and norm("0", "N") == 0),
        ("step split", sections("SFK-STEP a\none\nSFK-STEP b\ntwo\n") == {"a": "one\n", "b": "two\n"}),
        ("index roots are the run's own", index_roots_own("rehearse") and index_roots_own("live")),
        ("cents exact", cents("0.07") == 7 and cents("-999.99") == -99999),
    ]
    for name, ok in checks:
        print(f"{'PASS' if ok else 'FAIL'}  {name}")
    return 0 if all(ok for _, ok in checks) else 1


def main() -> int:
    ap = argparse.ArgumentParser(description="Snowflake trial test kit (DQ-0227).")
    ap.add_argument("action", choices=["make", "grade", "selftest"])
    ap.add_argument("--mode", choices=["rehearse", "live"], default="rehearse")
    ap.add_argument("--sqlite-driver", default="SQLite3 ODBC Driver" if sys.platform == "win32" else "SQLite3")
    a = ap.parse_args()
    if a.action == "selftest":
        return selftest()
    return make(a.mode, a.sqlite_driver) if a.action == "make" else grade(a.mode)


if __name__ == "__main__":
    sys.exit(main())
