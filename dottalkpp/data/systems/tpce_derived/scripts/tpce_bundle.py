#!/usr/bin/env python3
"""TPC-E-derived bundle for x64base, read-only V1 (rulings E1-E12, accepted 2026-12-12).

    python -I tpce_bundle.py all --flat <EGen flat dir> --run <run dir> --engine <dottalkpp> --duckdb <duckdb>

load:    EGenLoader's flat files -> DuckDB (types from the DDL schema files) -> pipe feeds for x64
         -> build.dts / open.dts (DDL VALIDATE + DDL CREATE from ../schemas, IMPORTSQL, CDX, BUILDLMDB)
build:   runs build.dts in the engine and checks every table's imported row count
inputs:  seeded transaction inputs drawn from the loaded data (ruling E7)
oracle:  the six read-only transactions (tpce_frames.py) plus a load check (every declared foreign
         key and primary key, as SQLSEL statements) through the engine and through DuckDB; rows graded
         by the shared TPC-H oracle (PASS / FAIL / GAP); then the read-only transaction rate.
standin: CLOUD / TEST ONLY made-up flat files (ruling E11), never a result.

Data rule (E2, E4b): the flat files, the DuckDB database, the feeds and the x64 tables live in the
run folder, which must sit OUTSIDE every git work tree; this script refuses otherwise. EGen, its
input files and its output never enter the repository or the site.

TPC-E is a trademark of the Transaction Processing Performance Council. Everything this bundle
prints is "TPC-E-derived": derived from TPC-E, not comparable to TPC results.
"""
from __future__ import annotations

import argparse
import collections
import datetime as dt
import hashlib
import json
import random
import re
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
BUNDLE = HERE.parent
ROOT = Path(__file__).resolve().parents[5]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(BUNDLE.parent / "tpch_derived" / "scripts"))
import tpch_bundle as tb  # noqa: E402  (shared oracle and DuckDB helpers)
import tpce_frames as F  # noqa: E402
import tpce_schema as S  # noqa: E402

DISCLAIMER = "Derived from TPC-E; not comparable to TPC results."
VALIDATOR = ROOT / "src" / "cli" / "schema_json_v1.schema.json"
STANDIN_MARK = "_STANDIN_NOT_EGEN.txt"


# ---------------------------------------------------------------- guards

def git_tree_of(p: Path):
    for d in [p] + list(p.parents):
        if (d / ".git").exists():
            return d
    return None


def guard(p: Path, what: str) -> Path:
    p = p.resolve()
    root = git_tree_of(p)
    if root is not None:
        raise SystemExit(f"REFUSED: the {what} {p} is inside the git work tree {root}. EGen output and "
                         "everything loaded from it stay outside every repository (rulings E2, E4b).")
    return p


def nkey(s: str) -> str:
    return re.sub(r"[^a-z0-9]", "", s.lower())


# Tables EGenLoader writes NO file for, because the specification starts them empty (TRADE_REQUEST
# holds pending limit orders, created only while transactions run; measured 2026-12-12, EGen v1.14.0
# on Grimwood: no TradeRequest.txt). A missing file for one of these loads as an empty table.
EMPTY_AT_LOAD = {"trade_request"}


def find_flat(flat: Path, table: str):
    """The table's flat file, or None when it is missing and the table starts empty (EMPTY_AT_LOAD)."""
    want = nkey(table)
    hits = [p for p in flat.iterdir() if p.is_file() and p.suffix.lower() in (".txt", ".dat", ".csv")
            and nkey(p.stem) == want]
    if len(hits) == 1:
        return hits[0]
    if not hits and table in EMPTY_AT_LOAD:
        return None
    raise SystemExit(f"flat file for {table}: expected one file named like '{table}.txt' in {flat}, found "
                     f"{[h.name for h in hits] or 'none'}")


def check_flat_names(flat: Path):
    """Name every missing or unexpected flat file at once, before any load work."""
    files = sorted(p.name for p in flat.iterdir() if p.is_file())
    keys = {nkey(Path(f).stem): f for f in files}
    missing = [t for t in S.TABLES if nkey(t) not in keys and t not in EMPTY_AT_LOAD]
    known = {nkey(t) for t in S.TABLES} | {nkey(Path(STANDIN_MARK).stem)}
    extra = [f for f in files if nkey(Path(f).stem) not in known]
    if extra:
        print(f"FLAT FILES NOT LOADED (no table in the bundle): {', '.join(extra)}")
    if missing:
        raise SystemExit(f"flat files missing for {len(missing)} table(s): {', '.join(missing)}. "
                         f"Files in {flat}: {', '.join(files) or 'none'}")


# ---------------------------------------------------------------- load

def sql_cast(f, col):
    c = f"NULLIF(rtrim({col}, ' ' || chr(13)), '')"
    t = f["type"]
    if t == "C":
        return c
    if t == "N":
        return f"CAST({c} AS {S.duck_type(f)})"
    if t == "D":
        return f"CAST(CAST({c} AS TIMESTAMP) AS DATE)"
    if t == "T":
        return f"date_trunc('second', CAST({c} AS TIMESTAMP))"
    return (f"CASE WHEN lower({c}) IN ('1','t','true','y','yes') THEN true "
            f"WHEN lower({c}) IN ('0','f','false','n','no') THEN false END")


def sql_feed(f):
    n, t = f["name"], f["type"]
    if t == "D":
        return f"strftime({n}, '%Y-%m-%d')"
    if t == "T":
        return f"strftime({n}, '%Y-%m-%d %H:%M:%S')"
    if t == "L":
        return f"CASE WHEN {n} THEN 'T' WHEN NOT {n} THEN 'F' END"
    return n


def lmdb_mib(rows, widths):
    # Same formula as the TPC-C bundle after its overflow fix: (key + 64) x 2 per entry, 8 MiB floor.
    need = sum(rows * (w + 64) for w in widths) * 2 + (1 << 20)
    return max(8, -(-need // (1 << 20)))


def load(a) -> int:
    run, flat = guard(Path(a.run), "run folder"), guard(Path(a.flat), "flat-file folder")
    for d in ("duckdb", "feed", "x64/dbf", "x64/indexes", "x64/lmdb", "scripts", "proofs"):
        (run / d).mkdir(parents=True, exist_ok=True)
    db = run / "duckdb" / "tpce.duckdb"
    if db.exists():
        db.unlink()
    standin = (flat / STANDIN_MARK).exists()
    t0 = time.perf_counter()
    contract = {"disclaimer": DISCLAIMER, "flat": str(flat),
                "source": "STAND-IN (made-up values, not EGen; never a result)" if standin else "EGenLoader flat files",
                "deviations": ["date-time values cut to whole seconds on both sides (x64 T holds whole seconds)",
                               "NEWS_ITEM.NI_ITEM (LOB) not loaded; Security-Detail runs with access_lob_flag = 0"],
                "tables": {}}
    check_flat_names(flat)
    for t in S.TABLES:
        src = find_flat(flat, t)
        fc = S.flat_cols(t)
        if src is None:
            src = run / "feed" / f"{t}.empty.txt"
            src.write_bytes(b"")
            contract["deviations"].append(f"{t}: no flat file from EGen (empty at load), loaded empty")
        with src.open("rb") as fh:
            first = fh.readline().decode("utf-8", "replace").rstrip("\r\n")
        cols = list(fc)
        if first:
            n = first.count("|") + 1
            if n == len(fc) + 1 and first.endswith("|"):
                cols.append("_trailing")
            elif n != len(fc):
                raise SystemExit(f"{src.name}: {n} fields on line 1, the schema has {len(fc)} ({', '.join(fc)}). "
                                 "Check the column order against the TPC-E specification, clause 2.2.")
        coldef = ", ".join(f"'{c}': 'VARCHAR'" for c in cols)
        sel = ", ".join(f"{sql_cast(f, f['name'])} AS {f['name']}" for f in S.fields(t))
        tb.duck(a.duckdb, db, f"CREATE TABLE {t} AS SELECT {sel} FROM read_csv('{src.as_posix()}', delim='|', "
                              f"header=false, quote='', escape='', auto_detect=false, nullstr='', columns={{{coldef}}});")
        feed = run / "feed" / f"{t}.psv"
        fsel = ", ".join(sql_feed(f) for f in S.fields(t))
        tb.duck(a.duckdb, db, f"COPY (SELECT {fsel} FROM {t}) TO '{feed.as_posix()}' "
                              "(DELIMITER '|', HEADER, QUOTE '', NULLSTR '\\N');")
        h, rows = hashlib.sha256(), 0
        with feed.open("rb") as fh:
            next(fh, None)
            for line in fh:
                h.update(line)
                rows += 1
                if line.count(b"|") != len(S.fields(t)) - 1:
                    raise SystemExit(f"{t}: a value holds a pipe on feed row {rows}")
        contract["tables"][t] = {"rows": rows, "feed_sha256": h.hexdigest(), "tags": S.tags(t),
                                 "lmdb_mapsize_mib": lmdb_mib(rows, [S.key_width(S.field(t, g)) for g in S.tags(t)])}
    contract["load_seconds"] = round(time.perf_counter() - t0, 1)
    info = tb.duck(a.duckdb, db, "SELECT (SELECT COUNT(*) FROM customer), (SELECT COUNT(DISTINCT CAST(t_dts AS DATE)) "
                                 "FROM trade), (SELECT COUNT(*) FROM trade)").splitlines()[-1].split(",")
    contract["customers"], contract["trade_days"], contract["trades"] = (int(x or 0) for x in info)
    (run / "tpce_contract.json").write_text(json.dumps(contract, indent=2) + "\n", encoding="utf-8")
    x = (run / "x64").as_posix()
    L = ["* build.dts -- generated by tpce_bundle.py (TPC-E-derived). Tables come from the bundle's DDL schema files.",
         "SET TALK ON", f"SET PATH DBF {x}/dbf", f"SET PATH INDEXES {x}/indexes", f"SET PATH LMDB {x}/lmdb",
         f"SET PATH TMP {x}/dbf", "ECHO TPCE BUILD BEGIN"]
    for t, v in contract["tables"].items():
        sp = S.schema_path(t).as_posix()
        L += [f"ECHO TPCE TABLE {t} EXPECT_ROWS {v['rows']}",
              f"DDL VALIDATE {sp} USING {VALIDATOR.as_posix()}",
              f"DDL CREATE DBF X64 {t}.dbf FROM {sp} OVERWRITE EMIT SIDECARS",
              f"USE {t}", f"IMPORTSQL FILE {(run / 'feed' / (t + '.psv')).as_posix()} TO {t} DELIM PIPE NULL AS \\N",
              "COUNT", "CDX CREATE"] + [f"CDX ADDTAG {g}" for g in v["tags"]] + \
             [f"BUILDLMDB MAPSIZE {v['lmdb_mapsize_mib']}M YES", "USE"]
    L += ["SET PATH TMP tmp", "ECHO TPCE BUILD END"]
    (run / "scripts" / "build.dts").write_text("\n".join(L) + "\n", encoding="utf-8")
    O = ["* open.dts -- open the 33 TPC-E-derived tables.", "SET TALK ON",
         f"SET PATH DBF {x}/dbf", f"SET PATH INDEXES {x}/indexes", f"SET PATH LMDB {x}/lmdb"]
    for i, t in enumerate(contract["tables"], 1):
        O += [f"SELECT {i}", f"USE {t}", f"SET ORDER TO TAG {S.tags(t)[0]}"]
    (run / "scripts" / "open.dts").write_text("\n".join(O) + "\n", encoding="utf-8")
    print(json.dumps({"source": contract["source"], "customers": contract["customers"],
                      "trade_days": contract["trade_days"], "trades": contract["trades"],
                      "load_s": contract["load_seconds"], "rows": {k: v["rows"] for k, v in contract["tables"].items()}}))
    return 0


# ---------------------------------------------------------------- build

def need_engine(a):
    if not a.engine:
        raise SystemExit("--engine <dottalkpp binary> is required: the run folder is outside the data root, "
                         "so datarun.ps1 cannot stage it")
    a.engine = str(Path(a.engine).resolve())


def build(a) -> int:
    need_engine(a)
    run = guard(Path(a.run), "run folder")
    contract = json.loads((run / "tpce_contract.json").read_text(encoding="utf-8"))
    t0 = time.perf_counter()
    raw, _ = tb.run_engine(a, run / "scripts" / "build.dts")
    secs = time.perf_counter() - t0
    (run / "proofs" / "build_transcript.txt").write_text("\n".join(raw) + "\n", encoding="utf-8")
    got, cur, bad = {}, None, []
    for ln in raw:
        m = re.search(r"TPCE TABLE (\S+) EXPECT_ROWS (\d+)", ln)
        if m:
            cur = m[1]
            continue
        m = re.search(r"Rows imported:\s*(\d+)", ln)
        if m and cur:
            got[cur] = int(m[1])
        if cur and ("REFUSED" in ln or "DDL VALIDATE: FAIL" in ln.upper() or "invalid" in ln.lower()):
            bad.append(f"{cur}: {ln.strip()}")
    for t, v in contract["tables"].items():
        if got.get(t, 0) != v["rows"]:
            bad.append(f"{t}: imported {got.get(t, 'nothing')}, expected {v['rows']}")
    print(f"BUILD {'OK' if not bad else 'FAIL'}: {len(got)} of {len(contract['tables'])} tables imported, "
          f"{sum(got.values())} rows, {secs:.1f} s")
    for b in bad[:20]:
        print("  " + b)
    return 0 if not bad else 1


# ---------------------------------------------------------------- pydottalk check

def _cell(f, v):
    """One spelling per stored value for the pydottalk check (feed text vs the record pydottalk reads)."""
    v = "" if v is None else str(v).strip()
    if v in ("\\N", ".NULL."):
        return ""
    if f["type"] in ("D", "T"):
        return re.sub(r"[^0-9]", "", v)
    if f["type"] == "N" and v:
        try:
            return repr(float(v))
        except ValueError:
            return v
    return v


def pycheck(a) -> int:
    """Dogfood through pydottalk (owner, 2026-12-12): open every x64 table with the Python binding,
    compare its fields with the DDL schema file, its record count with the load, and its first and
    last records with the first and last feed rows. SKIPPED (not a failure) when the module is not built."""
    run = guard(Path(a.run), "run folder")
    if a.pydottalk_bin:
        sys.path.insert(0, a.pydottalk_bin)
    try:
        import pydottalk
    except ImportError as ex:
        print(f"PYDOTTALK CHECK: SKIPPED (module not importable: {ex}; build it with build_pydottalk.ps1 and pass "
              "--pydottalk-bin <dir> or set PYTHONPATH)")
        return 0
    contract = json.loads((run / "tpce_contract.json").read_text(encoding="utf-8"))
    bad, rows_seen = [], 0
    for t in S.TABLES:
        area = pydottalk.xbase.DbArea()
        try:
            area.open(str(run / "x64" / "dbf" / f"{t}.dbf"))
            got = [(d["name"].lower(), d["type"]) for d in area.fields()]
            want = [(f["name"].lower(), f["type"]) for f in S.fields(t)]
            if got != want:
                bad.append(f"{t}: fields {got} differ from the DDL schema {want}")
            for d, f in zip(area.fields(), S.fields(t)):
                if f["type"] in ("C", "N") and (d["length"], d.get("decimals", 0)) != (f["length"], f.get("decimals", 0)):
                    bad.append(f"{t}.{f['name']}: stored {d['length']},{d.get('decimals', 0)} vs DDL "
                               f"{f['length']},{f.get('decimals', 0)}")
            n = area.rec_count()
            rows_seen += n
            if n != contract["tables"][t]["rows"]:
                bad.append(f"{t}: {n} records, the load wrote {contract['tables'][t]['rows']}")
            if n:
                lines = (run / "feed" / f"{t}.psv").read_text(encoding="utf-8").splitlines()
                for recno, line in ((1, lines[1]), (n, lines[-1])):
                    area.goto_rec(recno)
                    area.read_current()
                    rec = area.read_record()
                    for f, fv in zip(S.fields(t), line.split("|")):
                        if _cell(f, rec.get(f["name"], rec.get(f["name"].upper()))) != _cell(f, fv):
                            bad.append(f"{t} record {recno} {f['name']}: pydottalk read "
                                       f"{rec.get(f['name'])!r}, the feed holds {fv!r}")
        finally:
            if area.is_open():
                area.close()
    print(f"PYDOTTALK CHECK ({pydottalk.version()}): {'PASS' if not bad else 'FAIL'} -- {len(S.TABLES)} tables opened, "
          f"fields match the DDL schema files, {rows_seen} records counted, first and last records match the feeds")
    for b in bad[:20]:
        print("  " + b)
    return 0 if not bad else 1


# ---------------------------------------------------------------- inputs

def duck_rows(a, db, sql):
    import csv
    import io
    return list(csv.reader(io.StringIO(tb.duck(a.duckdb, db, sql))))[1:]


def inputs(a) -> int:
    run = guard(Path(a.run), "run folder")
    db = run / "duckdb" / "tpce.duckdb"
    r = random.Random(a.seed)
    cust = duck_rows(a, db, "SELECT c_id, c_tax_id FROM customer ORDER BY c_id")
    acct = duck_rows(a, db, "SELECT ca_id, ca_c_id FROM customer_account ORDER BY ca_id")
    held = [x[0] for x in duck_rows(a, db, "SELECT DISTINCT hs_ca_id FROM holding_summary ORDER BY 1")]
    brokers = [x[0] for x in duck_rows(a, db, "SELECT b_name FROM broker ORDER BY 1")]
    sectors = [x[0] for x in duck_rows(a, db, "SELECT sc_name FROM sector ORDER BY 1")]
    inds = duck_rows(a, db, "SELECT in_name, MIN(co_id), MAX(co_id) FROM industry JOIN company ON co_in_id = in_id "
                            "GROUP BY in_name ORDER BY 1")
    syms = [x[0] for x in duck_rows(a, db, "SELECT s_symb FROM security ORDER BY 1")]
    days = [x[0] for x in duck_rows(a, db, "SELECT DISTINCT dm_date FROM daily_market ORDER BY 1")]
    tids = [x[0] for x in duck_rows(a, db, "SELECT t_id FROM trade WHERE t_id % 97 = 0 ORDER BY 1")]
    lo, hi = duck_rows(a, db, "SELECT strftime(MIN(t_dts), '%Y-%m-%d %H:%M:%S'), "
                              "strftime(MAX(t_dts), '%Y-%m-%d %H:%M:%S') FROM trade")[0]
    lo_t, hi_t = (dt.datetime.strptime(v, "%Y-%m-%d %H:%M:%S") for v in (lo, hi))
    by_cust = collections.defaultdict(list)
    for ca, c in acct:
        by_cust[c].append(ca)
    span = max(1, int((hi_t - lo_t).total_seconds()))

    def when(k=0):
        return lo_t + dt.timedelta(seconds=r.randrange(span) - k)

    def fmt(x):
        return x.strftime("%Y-%m-%d %H:%M:%S")
    codes = list(F.MIX)
    weights = [F.MIX[c][1] for c in codes]
    txns = []
    for _ in range(a.count):
        code = r.choices(codes, weights)[0]
        if code == "BV":
            inp = {"brokers": r.sample(brokers, min(len(brokers), r.randint(20, 40))), "sector": r.choice(sectors)}
        elif code == "CP":
            c, tax = r.choice(cust)
            inp = {"cust_id": int(c), "get_history": r.random() < 0.5}
            if r.random() < 0.5:
                inp["tax_id"] = tax
            inp["acct_id"] = int(r.choice(by_cust[c]))
        elif code == "MW":
            x = r.random()
            if x < 0.35 and held:
                inp = {"by": "acct", "acct_id": int(r.choice(held))}
            elif x < 0.95:
                inp = {"by": "cust", "cust_id": int(r.choice(cust)[0])}
            else:
                name, a1, a2 = r.choice(inds)
                inp = {"by": "industry", "industry": name, "co_lo": int(a1), "co_hi": int(a2)}
            inp["start_day"] = r.choice(days)
        elif code == "SD":
            inp = {"symbol": r.choice(syms), "max_rows": r.randint(5, 20), "start_day": r.choice(days)}
        elif code == "TL":
            f = r.choices((1, 2, 3, 4), (30, 30, 30, 10))[0]
            inp = {"frame": f}
            if f == 1:
                inp["trade_ids"] = sorted(int(x) for x in r.sample(tids, min(len(tids), 20)))
            elif f == 2:
                s = when()
                inp.update(acct_id=int(r.choice(acct)[0]), start=fmt(s), end=fmt(s + dt.timedelta(hours=r.randint(1, 48))),
                           max_trades=20)
            elif f == 3:
                s = when()
                inp.update(symbol=r.choice(syms), start=fmt(s), end=fmt(s + dt.timedelta(hours=r.randint(1, 8))),
                           max_trades=20)
            else:
                inp.update(acct_id=int(r.choice(acct)[0]), start=fmt(when()))
        else:
            inp = {"acct_id": int(r.choice(acct)[0])}
        txns.append([code, inp])
    doc = {"seed": a.seed, "count": a.count, "mix": dict(collections.Counter(c for c, _ in txns)), "txns": txns}
    (run / "inputs.json").write_text(json.dumps(doc, indent=1) + "\n", encoding="utf-8")
    print(json.dumps({"inputs": a.count, "seed": a.seed, "mix": doc["mix"]}))
    return 0


# ---------------------------------------------------------------- oracle

def load_checks():
    """The dogfood load check: every declared foreign key (orphan rows) and primary key (duplicate keys),
    from the DDL schema files, as SQLSEL statements graded like any other."""
    out = []
    for t in S.TABLES:
        for rel in S.DOCS[t].get("relations", []):
            p = rel["parent_table"]
            on = " AND ".join(f"p.{x['parent']} = c.{x['child']}" for x in rel["on"])
            nn = " AND ".join(f"c.{x['child']} IS NOT NULL" for x in rel["on"])
            # SQLSEL's correlated subqueries project bare columns (SELECT 1 is refused, measured 2026-12-12).
            sql = (f"SELECT COUNT(*) FROM {t} c WHERE {nn} AND NOT EXISTS "
                   f"(SELECT p.{rel['on'][0]['parent']} FROM {p} p WHERE {on})")
            out.append((f"FK.{rel['name']}", f"orphans {t} -> {p}", "maybe", sql, sql))
        pk = S.DOCS[t]["x-tpce-derived"]["primary_key"]
        sql = (f"SELECT COUNT(*) FROM (SELECT {', '.join(pk)} FROM {t} GROUP BY {', '.join(pk)} "
               "HAVING COUNT(*) > 1) AS dup")
        out.append((f"PK.{t}", f"duplicate keys {t} ({', '.join(pk)})", "maybe", sql, sql))
    return out


def oracle(a) -> int:
    need_engine(a)
    run = guard(Path(a.run), "run folder")
    contract = json.loads((run / "tpce_contract.json").read_text(encoding="utf-8"))
    doc = json.loads((run / "inputs.json").read_text(encoding="utf-8"))
    checks = [] if a.no_load_check else load_checks()
    stmts = list(F.statements(doc["txns"]))
    a.sf = run.name
    code = tb.oracle(a, bundle=BUNDLE, dbname="tpce.duckdb", queries=checks + stmts, sfdir=run)
    raw = (run / "proofs" / "oracle_engine_transcript.txt").read_text(encoding="utf-8").splitlines()
    eng = {}
    tb.parse(raw, eng)
    status = {}
    for ln in (run / "proofs" / "oracle_report.txt").read_text(encoding="utf-8").splitlines():
        m = re.match(r"^(PASS \(empty\)|PASS|FAIL|GAP)\s+(\S+)", ln)
        if m:
            status[m[2]] = m[1]
    dsess, _ = tb.duck_session(a.duckdb, run / "duckdb" / "tpce.duckdb", "", [(q, d) for q, _t, _e, _s, d in stmts])
    per = collections.defaultdict(list)
    for q, *_ in stmts:
        per[q.split(".")[0]].append(q)
    by_type = collections.defaultdict(lambda: {"n": 0, "done": 0, "eng": [], "duck": []})
    for tx, qs in per.items():
        code2 = tx[:2]
        b = by_type[code2]
        b["n"] += 1
        if all(status.get(q, "").startswith("PASS") for q in qs):
            b["done"] += 1
            b["eng"].append(sum(eng.get(q, 0.0) for q in qs))
            b["duck"].append(sum(dsess.get(q, 0.0) for q in qs))
    lines = [f"TPC-E-DERIVED READ-ONLY V1 -- {DISCLAIMER}",
             f"DATA: {contract['source']}; {contract['customers']} customers, trade dates {contract['trade_days']} (calendar dates holding trades; EGen's -w workdays can span more), "
             f"{contract['trades']} trades; deviations: " + "; ".join(contract["deviations"]),
             f"INPUTS: {doc['count']} transactions, seed {doc['seed']}, one terminal, no think time"]
    te = td = 0.0
    nd = nall = 0
    for c in F.MIX:
        b = by_type.get(c)
        if not b:
            continue
        nall += b["n"]
        nd += b["done"]
        te += sum(b["eng"])
        td += sum(b["duck"])
        avg = lambda xs: sum(xs) / len(xs) * 1000 if xs else 0.0  # noqa: E731
        lines.append(f"  {F.MIX[c][0]:<18} n={b['n']:<4} complete={b['done']:<4} engine avg {avg(b['eng']):8.1f} ms "
                     f"max {max(b['eng'] or [0]) * 1000:8.1f} ms | duckdb avg {avg(b['duck']):6.1f} ms")
    if te > 0:
        lines.append(f"READ-ONLY TRANSACTIONS PER MINUTE (TPC-E-derived, {nd} of {nall} complete): "
                     f"engine {nd / te * 60:.1f}; duckdb {nd / td * 60 if td else 0:.1f} (query time only, one session each)")
    else:
        lines.append(f"READ-ONLY TRANSACTIONS PER MINUTE: no complete transaction ({nd} of {nall})")
    checks_ok = sum(1 for q, *_ in checks if status.get(q, "").startswith("PASS"))
    if checks:
        lines.append(f"LOAD CHECK (SQLSEL vs DuckDB, {len(checks)} statements: foreign keys + primary keys "
                     f"from the DDL schema files): {checks_ok} pass")
    text = "\n".join(lines)
    (run / "proofs" / "tpce_report.txt").write_text(text + "\n", encoding="utf-8")
    print(text)
    return code


# ---------------------------------------------------------------- main

def standin(a) -> int:
    import tpce_standin
    flat = guard(Path(a.flat), "flat-file folder")
    counts = tpce_standin.generate(flat, a.customers, a.days, a.seed)
    (flat / STANDIN_MARK).write_text("Made-up stand-in values written by tpce_standin.py. Not EGen. Never a result.\n",
                                     encoding="utf-8")
    print(json.dumps({"standin": str(flat), "rows": counts}))
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("mode", choices=["standin", "load", "build", "pycheck", "inputs", "oracle", "all"])
    ap.add_argument("--flat", help="EGenLoader flat-file folder (outside every git work tree)")
    ap.add_argument("--run", help="run folder (outside every git work tree)")
    ap.add_argument("--duckdb", default="duckdb")
    ap.add_argument("--engine", help="dottalkpp binary, run with --script")
    ap.add_argument("--count", type=int, default=100, help="transactions to draw (default 100)")
    ap.add_argument("--seed", type=int, default=20261212)
    ap.add_argument("--customers", type=int, default=200, help="standin only")
    ap.add_argument("--days", type=int, default=2, help="standin only")
    ap.add_argument("--pydottalk-bin", help="folder holding the built pydottalk module (build_pydottalk.ps1)")
    ap.add_argument("--no-load-check", action="store_true", help="skip the foreign/primary key statements")
    ap.add_argument("--engine-parallel", default="OFF")
    ap.add_argument("--duckdb-threads", default="default")
    a = ap.parse_args()
    a.per_query = False
    if a.mode == "standin":
        return standin(a)
    if a.mode == "load":
        return load(a)
    if a.mode == "build":
        return build(a)
    if a.mode == "pycheck":
        return pycheck(a)
    if a.mode == "inputs":
        return inputs(a)
    if a.mode == "oracle":
        return oracle(a)
    for step in (load, build, pycheck, inputs):
        rc = step(a)
        if rc:
            return rc
    return oracle(a)


if __name__ == "__main__":
    sys.exit(main())
