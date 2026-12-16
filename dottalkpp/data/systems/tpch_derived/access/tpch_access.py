#!/usr/bin/env python3
"""Microsoft Access (ACE) on the TPC-H-derived bundle: a Pinocchio-style teaching comparison.

    python -I tpch_access.py probe
    python -I tpch_access.py build  --sf 0.01 [--loader odbc|access] [--work <root>\\tmp\\access_tpch]
    python -I tpch_access.py run    --sf 0.01 [--work ...] --duckdb <duckdb.exe> [--timeout 900] [--repeats 3]

probe: lists the ODBC drivers this (64-bit) Python sees and opens a scratch .accdb.
build: creates <work>/sf<X>/tpch_<sf>.accdb (ODBC CREATE_DBV12), creates the 8 tables with Access types,
       loads each from the bundle's pipe feed through Access's own text import (Text ISAM + schema.ini,
       one INSERT ... SELECT per table), adds the same single-field indexes as the bundle's x64 tags,
       and checks row counts against tpch_contract.json.
run:   per query, tier A = DuckDB's own standard text (tpch_queries()), as written; tier B = the hand
       port in access_queries.py. Each attempt runs in its own child process (so a runaway query can
       be killed at --timeout): connect, one warm run, then --repeats timed runs (median reported;
       a first run over 60 s is not repeated). Rows are graded with the bundle's rows_match against
       DuckDB's answer. DuckDB is timed in one CLI session (.timer on), like the bundle's IN-SESSION line.

Access is the SUBJECT of this test, not part of the toolchain: nothing from Access ships, and on a machine
without the Access ODBC driver every step prints SKIPPED. Data is TPC-H-derived (DuckDB dbgen); these are
NOT TPC-H benchmark results.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import decimal
import io
import json
import os
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
# <root>/dottalkpp/data/systems/tpch_derived/access/tpch_access.py: the clone root is five levels up.
CCODE = Path(os.environ.get("CCODE_ROOT") or HERE.parents[4])
BUNDLE = HERE.parent
sys.path.insert(0, str(BUNDLE / "scripts"))
sys.path.insert(0, str(HERE))
import tpch_bundle as tb  # noqa: E402  (QUERIES, TABLES, TAGS, norm, rows_match, duck, duck_session)
from access_queries import PORTS, TUNED  # noqa: E402

DRIVER = "Microsoft Access Driver (*.mdb, *.accdb)"


def need_pyodbc():
    try:
        import pyodbc  # noqa: F401
        return pyodbc
    except ImportError:
        print("SKIPPED: pyodbc is not installed in this Python.")
        sys.exit(0)


def has_driver(pyodbc) -> bool:
    return DRIVER in pyodbc.drivers()


def conn_str(db: Path, exclusive=False) -> str:
    return f"DRIVER={{{DRIVER}}};DBQ={db};" + ("Exclusive=1;" if exclusive else "")


def create_accdb(db: Path):
    """New empty .accdb through the ODBC installer API (no Office automation needed)."""
    import ctypes
    if db.exists():
        db.unlink()
    attrs = f'CREATE_DBV12="{db}" General\0\0'
    # c_wchar_p refuses embedded NULs; the attribute list is double-NUL terminated, so pass a buffer.
    abuf = ctypes.create_unicode_buffer(attrs, len(attrs) + 1)
    ok = ctypes.windll.ODBCCP32.SQLConfigDataSourceW(None, 1, DRIVER, abuf)
    if not ok or not db.exists():
        buf = ctypes.create_unicode_buffer(512)
        code = ctypes.c_uint32()
        ctypes.windll.ODBCCP32.SQLInstallerErrorW(1, ctypes.byref(code), buf, 512, None)
        raise RuntimeError(f"CREATE_DBV12 failed: {code.value} {buf.value}")


def access_type(t: str) -> tuple[str, str]:
    """(DDL type, schema.ini type) for a bundle column type."""
    if t == "I":
        return "LONG", "Long"
    if t == "D":
        return "DATETIME", "DateTime"
    if t.startswith("N"):
        return "CURRENCY", "Currency"   # exact fixed point (4 decimals); the feeds carry 2
    n = int(t[1:])
    return f"TEXT({n})", f"Text Width {n}"


def _conv(t: str):
    """Python converter for a bundle column type (feed text -> bound parameter)."""
    if t == "I":
        return int
    if t == "D":
        return lambda s: dt.date.fromisoformat(s)
    if t.startswith("N"):
        return decimal.Decimal
    return str


def probe(a) -> int:
    pyodbc = need_pyodbc()
    print(f"python {sys.version.split()[0]} {8 * __import__('struct').calcsize('P')}-bit")
    drivers = pyodbc.drivers()
    print("ODBC drivers seen:", "; ".join(drivers))
    if not has_driver(pyodbc):
        print(f"SKIPPED: '{DRIVER}' is not visible to this Python.")
        return 0
    work = Path(a.work)
    work.mkdir(parents=True, exist_ok=True)
    db = work / "probe.accdb"
    create_accdb(db)
    with pyodbc.connect(conn_str(db), autocommit=True) as cn:
        cur = cn.cursor()
        cur.execute("CREATE TABLE t (k LONG, d DATETIME, m CURRENCY, s TEXT(10))")
        cur.execute("INSERT INTO t VALUES (1, #1998-12-01#, 12.34, 'abc')")
        r = cur.execute("SELECT k, DateAdd('d', -90, d), m * (1 - 0.1), s FROM t WHERE s LIKE 'a%'").fetchall()
        print("probe row:", r)
        info = cn.getinfo(pyodbc.SQL_DRIVER_NAME), cn.getinfo(pyodbc.SQL_DRIVER_VER), cn.getinfo(pyodbc.SQL_DBMS_VER)
        print("driver:", info)
    cn.close()  # pyodbc's with-block commits but does not close
    db.unlink()
    print("PROBE OK")
    return 0


def sfdir(a) -> Path:
    return Path(a.work) / tb.tag_of(a.sf)


PWSH = os.environ.get("PWSH7", r"C:\Program Files\PowerShell\7\pwsh.exe")   # must be 64-bit


def build_access(a, pyodbc, src, contract, out, txt, db, t0) -> int:
    """--loader access: Access's own text import, run inside a hidden Access (access_load.ps1).
    Per table: CREATE TABLE, INSERT ... SELECT FROM the Text ISAM (schema.ini types), then the indexes.
    --split-lineitem puts lineitem (and its indexes) in its own .accdb, linked into the main one."""
    if not Path(PWSH).exists():
        print(f"SKIPPED: --loader access needs PowerShell 7 x64 at {PWSH} (set PWSH7 to override).")
        return 0
    lidb = out / f"tpch_{tb.tag_of(a.sf)}_lineitem.accdb"
    steps = []
    for name, cols in tb.TABLES.items():
        ddl = ", ".join(f"{c.split()[0]} {access_type(c.split()[1])[0]} NOT NULL" for c in cols)
        collist = ", ".join(c.split()[0] for c in cols)
        source = f"FROM [Text;DATABASE={txt}\\].[{name}.txt]"
        if a.split_lineitem and name == "lineitem":
            steps += [{"label": f"{name} create file", "kind": "create_db", "db": str(lidb)},
                      {"label": f"{name} create", "kind": "exec_on", "db": str(lidb), "sql": f"CREATE TABLE {name} ({ddl})"},
                      {"label": f"{name} load", "kind": "exec",
                       "sql": f"INSERT INTO {name} ({collist}) IN '{lidb}' SELECT {collist} {source}"}]
            steps += [{"label": f"{name} index {g}", "kind": "exec_on", "db": str(lidb),
                       "sql": f"CREATE INDEX ix_{g} ON {name} ({g})"} for g in tb.TAGS[name]]
            steps += [{"label": f"{name} link", "kind": "link", "db": str(lidb), "source": name, "dest": name}]
            continue
        steps += [{"label": f"{name} create", "kind": "exec", "sql": f"CREATE TABLE {name} ({ddl})"},
                  {"label": f"{name} load", "kind": "exec", "sql": f"INSERT INTO {name} ({collist}) SELECT {collist} {source}"}]
        steps += [{"label": f"{name} index {g}", "kind": "exec", "sql": f"CREATE INDEX ix_{g} ON {name} ({g})"}
                  for g in tb.TAGS[name]]
    plan, res_path = out / "access_load_plan.json", out / "access_load_result.json"
    plan.write_text(json.dumps({"db": str(db), "max_locks": 20_000_000, "steps": steps}, indent=1), encoding="utf-8")
    if res_path.exists():
        res_path.unlink()
    subprocess.run([PWSH, "-NoProfile", "-File", str(HERE / "access_load.ps1"), "-Plan", str(plan), "-Out", str(res_path)])
    res = json.loads(res_path.read_text(encoding="utf-8-sig"))
    secs = {}
    for s in res["steps"]:
        tname, what = s["label"].split(" ", 1)
        kind = "load" if what == "load" else ("index" if what.startswith("index") else "other")
        secs.setdefault(tname, {"load": 0.0, "index": 0.0, "other": 0.0})[kind] += s["seconds"]
    report = []
    if not res["ok"]:
        last = res["steps"][-1] if res["steps"] else {}
        report.append(f"FAILED at step '{res['failed_step']}' after {last.get('seconds', 0):.1f} s: {res['error']}; "
                      f"main file {last.get('db_bytes', 0) / 2**20:.1f} MiB")
    counts = {}
    if db.exists():
        with pyodbc.connect(conn_str(db), autocommit=True, readonly=True) as cn:
            for name in tb.TABLES:
                try:
                    counts[name] = cn.cursor().execute(f"SELECT COUNT(*) FROM {name}").fetchone()[0]
                except Exception as ex:  # noqa: BLE001
                    counts[name] = f"? ({' '.join(str(ex).split())[:80]})"
            cn.close()
    for name in tb.TABLES:
        n, want = counts.get(name, "?"), contract["tables"][name]["rows"]
        t = secs.get(name, {"load": 0, "index": 0})
        report.append(f"{'OK ' if n == want else 'BAD'} {name}: {n} rows (contract {want}); access import {t['load']:.1f} s, "
                      f"indexes {','.join(tb.TAGS[name])} {t['index']:.1f} s")
    total = time.perf_counter() - t0
    files = [db] + ([lidb] if a.split_lineitem else [])
    sizes = "; ".join(f"{f.name} {f.stat().st_size / 2**20:.1f} MiB ({f.stat().st_size / 2**31 * 100:.1f}% of 2 GB)"
                      for f in files if f.exists())
    good = res["ok"] and all(r.startswith("OK") for r in report)
    report.append(f"BUILD {'OK' if good else 'BAD'} (loader access{', lineitem split+linked' if a.split_lineitem else ''}): "
                  f"{sizes}; {total:.1f} s; MSACCESS.EXE left running: {res.get('msaccess_left') or 'none'}")
    print("\n".join(report))
    name = "build_report" + ("_split" if a.split_lineitem else "") + ".txt"
    (out / name).write_text("\n".join(report) + "\n", encoding="utf-8")
    return 0 if good else 1


def build(a) -> int:
    pyodbc = need_pyodbc()
    if not has_driver(pyodbc):
        print(f"SKIPPED: '{DRIVER}' is not visible to this Python.")
        return 0
    src = BUNDLE / tb.tag_of(a.sf)
    contract = json.loads((src / "tpch_contract.json").read_text(encoding="utf-8"))
    out = sfdir(a)
    txt = out / "feed_txt"
    txt.mkdir(parents=True, exist_ok=True)
    db = out / f"tpch_{tb.tag_of(a.sf)}.accdb"
    t0 = time.perf_counter()
    create_accdb(db)
    # Text ISAM only reads txt/csv/tab/asc/htm(l) by default, so the feeds are copied as .txt.
    ini = []
    for name, cols in tb.TABLES.items():
        dst = txt / f"{name}.txt"
        if dst.exists():
            dst.unlink()
        try:
            os.link(src / "feed" / f"{name}.psv", dst)   # same bytes, no second GB at SF1
        except OSError:
            shutil.copyfile(src / "feed" / f"{name}.psv", dst)
        ini += [f"[{name}.txt]", "Format=Delimited(|)", "ColNameHeader=True", "CharacterSet=65001",
                "TextDelimiter=none", "DateTimeFormat=yyyy-mm-dd", "DecimalSymbol=.", "CurrencyDigits=2",
                "CurrencySymbol=", "MaxScanRows=0"]
        for i, c in enumerate(cols, 1):
            col, t = c.split()
            ini.append(f"Col{i}={col} {access_type(t)[1]}")
        ini.append("")
    (txt / "schema.ini").write_text("\n".join(ini), encoding="utf-8")
    if a.loader == "access":
        return build_access(a, pyodbc, src, contract, out, txt, db, t0)
    report = []
    with pyodbc.connect(conn_str(db, exclusive=True), autocommit=True) as cn:
        cur = cn.cursor()
        for name, cols in tb.TABLES.items():
            ddl = ", ".join(f"{c.split()[0]} {access_type(c.split()[1])[0]} NOT NULL" for c in cols)
            cur.execute(f"CREATE TABLE {name} ({ddl})")
            t1 = time.perf_counter()
            collist = ", ".join(c.split()[0] for c in cols)
            # This ACE (click-to-run, ODBC) refuses every external source in SQL -- Text ISAM gives -1001
            # "Operation is not supported for this type of object" even with no schema.ini, and
            # [MS Access;...] gives "no read permission" -- so the feed is parsed here and sent as
            # parameterised INSERTs, one transaction per table. Same rows, same column types.
            conv = [_conv(c.split()[1]) for c in cols]
            ph = ", ".join("?" for _ in cols)
            with open(src / "feed" / f"{name}.psv", encoding="utf-8", newline="") as fh:
                rd = csv.reader(fh, delimiter="|", quoting=csv.QUOTE_NONE)
                next(rd)
                rows = [tuple(f(v) for f, v in zip(conv, r)) for r in rd if r]
            cn.autocommit = False
            cur.fast_executemany = False
            for i in range(0, len(rows), 10000):
                cur.executemany(f"INSERT INTO {name} ({collist}) VALUES ({ph})", rows[i:i + 10000])
            cn.commit()
            cn.autocommit = True
            load_s = time.perf_counter() - t1
            t2 = time.perf_counter()
            for g in tb.TAGS[name]:
                cur.execute(f"CREATE INDEX ix_{g} ON {name} ({g})")
            idx_s = time.perf_counter() - t2
            n = cur.execute(f"SELECT COUNT(*) FROM {name}").fetchone()[0]
            want = contract["tables"][name]["rows"]
            report.append(f"{'OK ' if n == want else 'BAD'} {name}: {n} rows (contract {want}); load {load_s:.1f} s, "
                          f"indexes {','.join(tb.TAGS[name])} {idx_s:.1f} s")
            print(report[-1], flush=True)
    total = time.perf_counter() - t0
    size = db.stat().st_size
    report.append(f"BUILD {'OK' if all(r.startswith('OK') for r in report) else 'BAD'}: {db} "
                  f"{size / 2**20:.1f} MiB ({size / 2**31 * 100:.1f}% of the 2 GB Access limit); {total:.1f} s")
    print(report[-1])
    (out / "build_report.txt").write_text("\n".join(report) + "\n", encoding="utf-8")
    return 0 if report[-1].startswith("BUILD OK") else 1


def cell(v) -> str:
    if isinstance(v, dt.datetime):
        return v.strftime("%Y-%m-%d") if v.time() == dt.time(0) else v.isoformat(sep=" ")
    if isinstance(v, dt.date):
        return v.strftime("%Y-%m-%d")
    if isinstance(v, decimal.Decimal):
        return format(v, "f")
    return "" if v is None else str(v)


def child(a) -> int:
    """One attempt in its own process; prints one JSON line."""
    import pyodbc
    sql = Path(a.sqlfile).read_text(encoding="utf-8")
    res = {"ok": False}
    try:
        with pyodbc.connect(conn_str(Path(a.db)), autocommit=True, readonly=True) as cn:
            cur = cn.cursor()
            t0 = time.perf_counter()
            rows = cur.execute(sql).fetchall()
            first = time.perf_counter() - t0
            times = []
            if first < 60:
                for _ in range(a.repeats):
                    t1 = time.perf_counter()
                    rows = cur.execute(sql).fetchall()
                    times.append(time.perf_counter() - t1)
            res = {"ok": True, "first_s": first, "times_s": times,
                   "median_s": statistics.median(times) if times else first,
                   "rows": [[cell(v) for v in r] for r in rows]}
    except Exception as ex:  # noqa: BLE001  (the refusal text IS the result)
        res = {"ok": False, "error": " ".join(str(ex).split())[:400]}
    print("RESULT " + json.dumps(res))
    return 0


def attempt(a, db: Path, sql: str, scratch: Path) -> dict:
    scratch.write_text(sql, encoding="utf-8")
    try:
        p = subprocess.run([sys.executable, "-I", __file__, "child", "--db", str(db), "--sqlfile", str(scratch),
                            "--repeats", str(a.repeats)], capture_output=True, text=True, encoding="utf-8",
                           errors="replace", timeout=a.timeout)
    except subprocess.TimeoutExpired:
        return {"ok": False, "error": f"TIMEOUT after {a.timeout} s (killed)", "timeout": True}
    for ln in p.stdout.splitlines():
        if ln.startswith("RESULT "):
            return json.loads(ln[7:])
    return {"ok": False, "error": "child printed no result: " + (p.stderr.strip()[-300:] or "?")}


def run(a) -> int:
    pyodbc = need_pyodbc()
    if not has_driver(pyodbc):
        print(f"SKIPPED: '{DRIVER}' is not visible to this Python.")
        return 0
    out = sfdir(a)
    db = out / f"tpch_{tb.tag_of(a.sf)}.accdb"
    duckdb_db = BUNDLE / tb.tag_of(a.sf) / "duckdb" / "tpch.duckdb"
    if not db.exists():
        raise SystemExit(f"missing {db}; run build first")
    std = {int(r[0]): r[1] for r in csv.reader(io.StringIO(
        tb.duck(a.duckdb, None, "SELECT query_nr, query FROM tpch_queries() ORDER BY 1")))
           if r and r[0].isdigit()}
    want = {}
    for n in range(1, 23):
        text = tb.duck(a.duckdb, duckdb_db, f"PRAGMA tpch({n})", "-csv")
        want[n] = [[tb.norm(v) for v in r] for r in list(csv.reader(io.StringIO(text)))[1:]]
    duck_t, _ = tb.duck_session(a.duckdb, duckdb_db, "", [(f"Q{n:02d}", f"PRAGMA tpch({n})") for n in range(1, 23)])
    ports = {n: (chg, sql) for n, chg, sql in PORTS}
    tuned = {n: (chg, sql) for n, chg, sql in TUNED}
    tlines = []
    scratch = out / "attempt.sql"
    lines, detail = [], {}
    tally = {"A": 0, "B": 0, "C": 0}
    for n in range(1, 23):
        qid = f"Q{n:02d}"
        dq = duck_t.get(qid)
        rec = {"duckdb_s": dq}
        a_res = attempt(a, db, std[n].strip().rstrip(";"), scratch)
        rec["A"] = a_res
        verdict, used = None, None
        if a_res.get("ok"):
            ok = tb.rows_match([[tb.norm(v) for v in r] for r in a_res["rows"]], want[n])[0]
            rec["A_match"] = ok
            if ok:
                verdict, used = "A", a_res
        if verdict is None:
            chg, psql = ports[n]
            b_res = attempt(a, db, psql, scratch)
            rec["B"] = b_res
            rec["B_changes"] = chg
            if b_res.get("ok"):
                ok, extra, miss = tb.rows_match([[tb.norm(v) for v in r] for r in b_res["rows"]], want[n])
                rec["B_match"] = ok
                if ok:
                    verdict, used = "B", b_res
                else:
                    rec["B_diff"] = {"access_only": [list(x) for x in extra[:3]], "duckdb_only": [list(x) for x in miss[:3]],
                                     "access_rows": len(b_res["rows"]), "duckdb_rows": len(want[n])}
        verdict = verdict or "C"
        tally[verdict] += 1
        rows = len(want[n])
        t = f"access {used['median_s'] * 1000:.0f} ms (first {used['first_s'] * 1000:.0f} ms)" if used else ""
        d = f"duckdb {dq * 1000:.0f} ms" if dq is not None else "duckdb ?"
        if verdict == "A":
            lines.append(f"A-AS-WRITTEN {qid}: {rows} row(s); {t}; {d}")
        elif verdict == "B":
            why = a_res.get("error") or "ran but rows differ"
            lines.append(f"B-PORTED     {qid}: {rows} row(s); {t}; {d}; as written: {why[:160]}; "
                         f"port: {'; '.join(rec['B_changes'])}")
        else:
            why = rec.get("B", {}).get("error") or ("rows differ: " + json.dumps(rec.get("B_diff"))[:300])
            lines.append(f"C-NOT-DONE   {qid}: as written: {(a_res.get('error') or 'rows differ')[:160]}; ported: {why}")
        print(lines[-1], flush=True)
        if n in tuned:   # tier T: speed-only rewrite, reported apart, never counted in A/B/C
            tchg, tsql = tuned[n]
            t_res = attempt(a, db, tsql, scratch)
            rec["T"], rec["T_changes"] = t_res, tchg
            if t_res.get("ok"):
                tok = tb.rows_match([[tb.norm(v) for v in r] for r in t_res["rows"]], want[n])[0]
                rec["T_match"] = tok
                tl = (f"T-TUNED      {qid}: rows {'match' if tok else 'DIFFER'}; access {t_res['median_s'] * 1000:.0f} ms "
                      f"(first {t_res['first_s'] * 1000:.0f} ms); {d}; tuned: {'; '.join(tchg)}")
            else:
                tl = f"T-TUNED      {qid}: FAILED {t_res.get('error', '')[:200]}; tuned: {'; '.join(tchg)}"
            tlines.append(tl)
            print(tl, flush=True)
        detail[qid] = rec
    answered = [q for q, r in detail.items() if (r.get("A_match") or r.get("B_match"))]

    def med(r):
        x = r["A"] if r.get("A_match") else r["B"]
        return x["median_s"]
    acc = sum(med(detail[q]) for q in answered)
    dsum = sum(detail[q]["duckdb_s"] or 0 for q in answered)
    lines.append(f"TOTAL as written {tally['A']}, after porting {tally['B']}, not done {tally['C']} of 22; "
                 f"answered {len(answered)}: access {acc:.2f} s (median of {a.repeats} warm runs each), "
                 f"duckdb {dsum:.2f} s (one session, .timer)")
    lines += tlines
    slow = sorted(((q, med(detail[q])) for q in answered), key=lambda kv: -kv[1])[:8]
    lines.append("SLOWEST access: " + ", ".join(f"{q} {v:.2f} s" for q, v in slow))
    lines.append(f"DB: {db} {db.stat().st_size / 2**20:.1f} MiB; driver '{DRIVER}'; data TPC-H-derived SF {a.sf}, "
                 "not TPC-H results")
    (out / "access_report.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    for r in detail.values():   # rows are long; keep counts only in the JSON
        for k in ("A", "B", "T"):
            if k in r and "rows" in r[k]:
                r[k]["rows"] = len(r[k]["rows"])
    (out / "access_detail.json").write_text(json.dumps(detail, indent=1) + "\n", encoding="utf-8")
    print("\n".join(lines[-3:]))
    return 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", choices=["probe", "build", "run", "child"])
    ap.add_argument("--sf", default="0.01")
    ap.add_argument("--work", default=str(CCODE / "tmp" / "access_tpch"))
    ap.add_argument("--duckdb", default=os.environ.get("DUCKDB", "duckdb"),
                    help="DuckDB CLI (pin 2.0.1, as the bundle); default $DUCKDB or duckdb on PATH")
    ap.add_argument("--timeout", type=int, default=900, help="seconds per attempt (warm + repeats) before kill")
    ap.add_argument("--repeats", type=int, default=3)
    ap.add_argument("--loader", choices=["odbc", "access"], default="odbc",
                    help="odbc: Python parses the feed, parameterised INSERTs; access: Access's own text import (COM)")
    ap.add_argument("--split-lineitem", action="store_true", help="access loader: lineitem in its own linked .accdb")
    ap.add_argument("--db")
    ap.add_argument("--sqlfile")
    a = ap.parse_args()
    return {"probe": probe, "build": build, "run": run, "child": child}[a.mode](a)


if __name__ == "__main__":
    sys.exit(main())
