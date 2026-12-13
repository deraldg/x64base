#!/usr/bin/env python3
"""TPC-C-derived bundle for x64base: own generator, IMPORTSQL load, SQLite as the replay oracle.

    .venv312\\Scripts\\python.exe -I dottalkpp\\data\\systems\\tpcc_derived\\scripts\\tpcc_bundle.py gen --w 1
    .venv312\\Scripts\\python.exe -I ...\\tpcc_bundle.py sqlite --w 1                (load the SQLite oracle copy)
    .venv312\\Scripts\\python.exe -I ...\\tpcc_bundle.py run --w 1 --backend sqlite --txns 2000
    .venv312\\Scripts\\python.exe -I ...\\tpcc_bundle.py check --w 1 --backend sqlite|engine

gen:    writes pipe-delimited feeds, schema JSON, build.dts (DDL CREATE + IMPORTSQL + CDX tags +
        BUILDLMDB) and open.dts under w<N>/, and tpcc_contract.json with row counts and feed sha256.
sqlite: loads the same feeds into w<N>/sqlite/tpcc.sqlite3 (Python's built-in sqlite3).
run:    one terminal (backend sqlite, odbc or engine), no think times, the five transactions in the spec mix from a seeded input
        stream; writes a transaction log (inputs + outputs, JSON lines) and a summary.
check:  the TPC-C consistency conditions (spec clause 3.3.2) on either side.
replay: compares two transaction logs (e.g. engine vs SQLite) output by output, then both sides'
        final table checksums.

Results are "TPC-C-derived" and are NOT TPC-C results; the metric is "new orders per minute
(TPC-C-derived)", never tpmC. TPC-C is a trademark of the Transaction Processing Performance Council.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tpcc_gen as tg  # noqa: E402
import tpcc_txns as tx  # noqa: E402

ROOT = Path(__file__).resolve().parents[5]
BUNDLE = Path(__file__).resolve().parents[1]

# One tag per table on its leading key; the engine does not yet pick an index for WHERE, so these
# are for the later index-driven-WHERE round (see README "Findings").
TAGS = {"warehouse": ["w_id"], "district": ["d_id"], "customer": ["c_id", "c_last"], "history": ["h_c_id"],
        "new_order": ["no_o_id"], "orders": ["o_id", "o_c_id"], "order_line": ["ol_o_id"], "item": ["i_id"],
        "stock": ["s_i_id"]}


def tag_of(w: int, mini: bool) -> str:
    return f"w{w}" + ("_mini" if mini else "")


def x64_field(spec: str):
    name, t = spec.split()
    nullable = t.endswith("?")
    t = t.rstrip("?")
    f = {"name": name, "required": not nullable, "nullable": nullable}
    if t == "I":
        f["type"] = "I"
    elif t == "T":
        f.update(type="C", length=19)
    elif t.startswith("N"):
        p, s = map(int, t[1:].split("."))
        f.update(type="N", length=p + 2, decimals=s)
    else:
        f.update(type="C", length=int(t[1:]))
    return f


def key_width(t: str) -> int:
    t = t.rstrip("?")
    if t == "T": return 19
    if t[0] == "C": return int(t[1:])
    if t[0] == "N": return int(t[1:].split(".")[0]) + 2
    return 20


def lmdb_mapsize_mib(rows, widths):
    """Map size per table env. The TPC-H formula (key + 24 bytes per entry, x2) ran out on
    order_line's 300,159-row I tag at 222,265 entries in 20 MiB, about 94 bytes per entry (measured
    2026-12-10, Linux), so this allows key + 64 bytes per entry, x2, and a 20-byte I key."""
    need = sum(rows * (w + 64) for w in widths) * 2 + (1 << 20)
    return max(8, -(-need // (1 << 20)))


def cell(v) -> str:
    return "\\N" if v is None else str(v)


def gen(a) -> int:
    tag = tag_of(a.w, a.mini)
    wdir = BUNDLE / tag
    rel = f"systems/tpcc_derived/{tag}"
    for d in ("feed", "schemas", "scripts"):
        (wdir / d).mkdir(parents=True, exist_ok=True)
    kw = {"items": 1000, "cust_per_d": 300} if a.mini else {}
    t0 = time.perf_counter()
    fh = {n: (wdir / "feed" / f"{n}.psv").open("w", encoding="utf-8", newline="\n") for n in tg.TABLES}
    for n, cols in tg.TABLES.items():
        fh[n].write("|".join(c.split()[0] for c in cols) + "\n")
    for n, row in tg.generate(a.w, a.seed, **kw):
        fh[n].write("|".join(cell(v) for v in row) + "\n")
    for f in fh.values():
        f.close()
    gen_s = time.perf_counter() - t0
    contract = {"generator": "tpcc_gen.py (own, TPC-C clause 4.3.3.1 rules)", "w": a.w, "seed": a.seed,
                "mini": a.mini, "load_ts": tg.LOAD_TS, "nurand_c": tg.c_constants(a.seed),
                "gen_seconds": round(gen_s, 1), "tables": {}}
    for n, cols in tg.TABLES.items():
        feed = wdir / "feed" / f"{n}.psv"
        h, rows = hashlib.sha256(), 0
        with feed.open("rb") as f:
            next(f)
            for line in f:
                h.update(line)
                rows += 1
        doc = {"version": "1.0", "name": n, "table": n, "encoding": "UTF-8", "date_policy": "ISO",
               "null_policy": "EMPTY_AS_NULL", "logical_policy": "TF",
               "fields": [x64_field(c) for c in cols], "relations": [],
               "x-tpcc-derived": {"source": "tpcc_gen.py", "w": a.w, "seed": a.seed}}
        (wdir / "schemas" / f"{n}.schema.json").write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
        tw = dict(c.split() for c in cols)
        contract["tables"][n] = {"rows": rows, "feed_sha256": h.hexdigest(), "tags": TAGS[n],
                                 "lmdb_mapsize_mib": lmdb_mapsize_mib(rows, [key_width(tw[g]) for g in TAGS[n]])}
    (wdir / "tpcc_contract.json").write_text(json.dumps(contract, indent=2) + "\n", encoding="utf-8")
    L = [f"* build.dts -- generated by tpcc_bundle.py; TPC-C-derived data, W={a.w}. Run from the data root.",
         "SET TALK ON", f"SET PATH DBF {rel}/dbf", f"SET PATH INDEXES {rel}/indexes", f"SET PATH LMDB {rel}/lmdb",
         f"SET PATH SYS {rel}/sys", f"SET PATH TMP {rel}/dbf", "ECHO TPCC BUILD BEGIN"]
    for n, v in contract["tables"].items():
        L += [f"ECHO TPCC TABLE {n} EXPECT_ROWS {v['rows']} TAGS {','.join(v['tags'])}",
              f"DDL VALIDATE {rel}/schemas/{n}.schema.json USING schemas/schema_json_v1.schema.json",
              f"DDL CREATE DBF X64 {n}.dbf FROM {rel}/schemas/{n}.schema.json OVERWRITE EMIT SIDECARS",
              f"USE {n}", f"IMPORTSQL FILE {rel}/feed/{n}.psv TO {n} DELIM PIPE NULL AS " + "\\N",
              "COUNT", "CDX CREATE"] + [f"CDX ADDTAG {g}" for g in v["tags"]] + [
              f"BUILDLMDB MAPSIZE {v['lmdb_mapsize_mib']}M YES", "USE"]
    # The bundle keeps its own SYS (group-commit log): benchmark commits stay out of the data root's
    # sys/, and the ODBC driver, which takes as data root the nearest folder above DATABASE whose
    # sys holds GROUPS.dbf, then finds this bundle's indexes/ and lmdb/ and maintains them. One
    # no-op two-table commit creates sys/GROUPS.dbf.
    L += ["SELECT 1", "USE warehouse", "SELECT 2", "USE district", "SET MODE SQL", "SQLSEL BEGIN", "SQLSEL UPDATE warehouse SET w_ytd = w_ytd + 0 WHERE w_id = 1",
          "SQLSEL UPDATE district SET d_ytd = d_ytd + 0 WHERE d_w_id = 1 AND d_id = 1", "SQLSEL COMMIT",
          "SET MODE NATIVE", "SELECT 2", "USE", "SELECT 1", "USE", "SET PATH TMP tmp", "ECHO TPCC BUILD END"]
    (wdir / "scripts" / "build.dts").write_text("\n".join(L) + "\n", encoding="utf-8")
    O = [f"* open.dts -- open the 9 TPC-C-derived tables (W={a.w}). Run from the data root.", "SET TALK OFF",
         f"SET PATH DBF {rel}/dbf", f"SET PATH INDEXES {rel}/indexes", f"SET PATH LMDB {rel}/lmdb",
         f"SET PATH SYS {rel}/sys",
         "* COMMIT keeps the CDX/LMDB tags current (the ODBC driver always does), so WHERE can seek.",
         "SET INDEXTXN ON"]
    for i, n in enumerate(contract["tables"], 1):
        O += [f"SELECT {i}", f"USE {n}"]
    (wdir / "scripts" / "open.dts").write_text("\n".join(O) + "\n", encoding="utf-8")
    print(json.dumps({"gen_s": round(gen_s, 1), "rows": {k: v["rows"] for k, v in contract["tables"].items()}}))
    return 0


def wdir_of(a) -> Path:
    return BUNDLE / tag_of(a.w, a.mini)


def contract_of(a) -> dict:
    return json.loads((wdir_of(a) / "tpcc_contract.json").read_text(encoding="utf-8"))


def sqlite_cmd(a) -> int:
    t0 = time.perf_counter()
    tx.sqlite_load(wdir_of(a) / "sqlite" / "pristine.sqlite3", wdir_of(a) / "feed")
    print(json.dumps({"sqlite_load_s": round(time.perf_counter() - t0, 1)}))
    return 0


def snapshot(a) -> int:
    """Copy the freshly built engine tables (dbf, indexes, lmdb) to pristine/, so each run can
    start from the loaded state without a second import."""
    import shutil
    wd = wdir_of(a)
    for d in ("dbf", "indexes", "lmdb", "sys"):
        dst = wd / "pristine" / d
        if dst.exists():
            shutil.rmtree(dst)
        shutil.copytree(wd / d, dst)
    print(f"snapshot: {wd / 'pristine'}")
    return 0


def restore(a, backend: str) -> Path:
    import shutil
    wd = wdir_of(a)
    if backend == "sqlite":
        db = wd / "sqlite" / "run.sqlite3"
        shutil.copyfile(wd / "sqlite" / "pristine.sqlite3", db)
        return db
    if not (wd / "pristine").exists():
        raise SystemExit("no engine snapshot: run the engine build, then 'snapshot'")
    for d in ("dbf", "indexes", "lmdb", "sys"):
        if (wd / d).exists():
            shutil.rmtree(wd / d)
        shutil.copytree(wd / "pristine" / d, wd / d)
    return wd


def open_backend(a, fresh: bool):
    if a.backend == "sqlite":
        db = restore(a, "sqlite") if fresh else wdir_of(a) / "sqlite" / "run.sqlite3"
        if not db.exists() or db.stat().st_size == 0:
            db = wdir_of(a) / "sqlite" / "pristine.sqlite3"
        return tx.SqliteBackend(db)
    if a.backend == "odbc":
        if fresh:
            restore(a, "engine")
        conn = a.odbc or (f"DRIVER={{{a.odbc_driver}}};DATABASE={(wdir_of(a) / 'dbf').resolve()};"
                          "ACCESS=READWRITE")
        return tx.OdbcBackend(conn)
    if not a.engine:
        raise SystemExit("--backend engine needs --engine <absolute path of the dottalkpp binary>")
    if fresh:
        restore(a, "engine")
    return tx.EnginePipeBackend(a.engine, ROOT / "dottalkpp" / "data", wdir_of(a) / "scripts" / "open.dts",
                                timeout_s=a.timeout)


def report_checks(res) -> bool:
    ok = True
    for cid, good, detail in res:
        mark = "INFO" if good is None else ("PASS" if good else "FAIL")
        ok = ok and good is not False
        print(f"  {cid:<5} {mark}  {detail}")
    return ok


def check(a) -> int:
    b = open_backend(a, fresh=False)
    t0 = time.perf_counter()
    res = tx.consistency(b)
    b.close()
    print(f"CONSISTENCY ({a.backend}, {time.perf_counter() - t0:.1f} s)")
    return 0 if report_checks(res) else 1


def run_cmd(a) -> int:
    c = contract_of(a)
    stamp = time.strftime("%Y%m%d_%H%M%S")
    out = wdir_of(a) / "runs" / f"{a.backend}_{stamp}"
    out.mkdir(parents=True, exist_ok=True)
    b = open_backend(a, fresh=not a.no_restore)
    items, cust = (1000, 300) if a.mini else (100000, 3000)
    inputs = tx.Inputs(a.run_seed, a.w, c["nurand_c"], items, cust)
    with (out / "txlog.jsonl").open("w", encoding="utf-8", newline="\n") as fh:
        stats, wall = tx.run(b, inputs, a.txns, fh)
    # The checks scan whole tables (a 300,159-row GROUP BY on order_line at W=1), which an engine
    # built before the 2026-12-10 hash grouping took more than the 120 s a single transaction
    # statement is allowed (Grimwood 2026-12-11). They get their own, longer limit.
    if hasattr(b, "timeout_s"):
        b.timeout_s = a.check_timeout
    t0 = time.perf_counter()
    checks = tx.consistency(b)
    sums = tx.checksums(b)
    post_s = time.perf_counter() - t0
    b.close()
    committed_no = stats["new_order"]["n"] - stats["new_order"]["rollback"]
    summary = {"backend": a.backend, "engine": a.engine or "", "odbc_driver": a.odbc_driver if a.backend == "odbc" else "",
               "w": a.w, "mini": a.mini, "run_seed": a.run_seed,
               "txns": a.txns, "terminals": 1, "wall_s": round(wall, 2),
               "new_orders_per_minute_tpcc_derived": round(committed_no / (wall / 60), 1) if wall else 0,
               "types": {k: {"n": v["n"], "rollback": v["rollback"],
                             "avg_ms": round(v["s"] * 1000 / v["n"], 2) if v["n"] else 0,
                             "max_ms": round(v["max_ms"], 2)} for k, v in stats.items()},
               "consistency": [[i, g, d] for i, g, d in checks], "checksums": sums,
               "post_checks_s": round(post_s, 1)}
    (out / "summary.json").write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(f"RUN {a.backend}  W={a.w}{' mini' if a.mini else ''}  {a.txns} transactions, 1 terminal, no think times")
    print(f"  wall {wall:.1f} s   NEW ORDERS PER MINUTE (TPC-C-derived): {summary['new_orders_per_minute_tpcc_derived']}")
    for k, v in summary["types"].items():
        print(f"  {k:<13} n={v['n']:<6} rollback={v['rollback']:<3} avg {v['avg_ms']:>8.2f} ms  max {v['max_ms']:>9.2f} ms")
    print("CONSISTENCY")
    ok = report_checks(checks)
    print(f"RUN DIR {out}")
    return 0 if ok else 1


def _close(a, b) -> bool:
    if a == b:
        return True
    try:
        from decimal import Decimal
        return abs(Decimal(a) - Decimal(b)) <= Decimal("0.01")
    except Exception:
        return False


def _same(x, y) -> bool:
    if isinstance(x, dict) and isinstance(y, dict):
        return x.keys() == y.keys() and all(_same(x[k], y[k]) for k in x)
    if isinstance(x, list) and isinstance(y, list):
        return len(x) == len(y) and all(_same(p, q) for p, q in zip(x, y))
    if isinstance(x, str) and isinstance(y, str):
        return _close(x, y)
    return x == y


def replay(a) -> int:
    """Grade run A against run B (normally engine vs SQLite): same inputs, outputs and final tables."""
    A, B = Path(a.a), Path(a.b)
    fails = 0
    with (A / "txlog.jsonl").open(encoding="utf-8") as fa, (B / "txlog.jsonl").open(encoding="utf-8") as fb:
        n = 0
        for la, lb in zip(fa, fb):
            n += 1
            ra, rb = json.loads(la), json.loads(lb)
            if ra["in"] != rb["in"] or ra["type"] != rb["type"]:
                print(f"  seq {ra['seq']}: different INPUTS (not the same seed?)")
                return 2
            if not _same(ra["out"], rb["out"]):
                fails += 1
                if fails <= 10:
                    print(f"  seq {ra['seq']} {ra['type']}: OUTPUT DIFFERS\n    A {json.dumps(ra['out'])[:400]}\n"
                          f"    B {json.dumps(rb['out'])[:400]}")
    sa = json.loads((A / "summary.json").read_text(encoding="utf-8"))
    sb = json.loads((B / "summary.json").read_text(encoding="utf-8"))
    tables_bad = [t for t in sa["checksums"] if sa["checksums"][t] != sb["checksums"].get(t)]
    for t in tables_bad:
        print(f"  table {t}: A {sa['checksums'][t]}  B {sb['checksums'].get(t)}")
    verdict = "PASS" if not fails and not tables_bad else "FAIL"
    print(f"REPLAY {sa['backend']} vs {sb['backend']}: {n} transactions, {fails} output differences, "
          f"{len(tables_bad)} tables differ")
    print(f"  VERDICT: {verdict}")
    return 0 if verdict == "PASS" else 1


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)

    def common(sp):
        sp.add_argument("--w", type=int, default=1, help="warehouses (TPC-C scale)")
        sp.add_argument("--seed", type=int, default=20261210)
        sp.add_argument("--mini", action="store_true", help="smoke-test size: 1,000 items, 300 customers/district")
        return sp

    common(sub.add_parser("gen"))
    common(sub.add_parser("sqlite"))
    common(sub.add_parser("snapshot"))
    for name in ("run", "check"):
        sp = common(sub.add_parser(name))
        sp.add_argument("--backend", choices=["sqlite", "engine", "odbc"], default="sqlite")
        sp.add_argument("--odbc-driver", default="x64base ODBC lmdb (experimental)",
                        help="installed ODBC driver name (backend odbc); the lmdb flavor writes CDX-indexed tables")
        sp.add_argument("--odbc", help="full ODBC connection string instead (backend odbc)")
        sp.add_argument("--engine", help="absolute path of the dottalkpp binary (backend engine)")
        sp.add_argument("--timeout", type=float, default=600, help="seconds one engine statement may take")
        sp.add_argument("--check-timeout", type=float, default=3600,
                        help="seconds one statement of the after-run consistency checks may take (backend engine)")
        if name == "run":
            sp.add_argument("--txns", type=int, default=1000)
            sp.add_argument("--run-seed", type=int, default=7)
            sp.add_argument("--no-restore", action="store_true", help="continue from the current state")
    rp = sub.add_parser("replay")
    rp.add_argument("a")
    rp.add_argument("b")
    a = p.parse_args()
    return {"gen": gen, "sqlite": sqlite_cmd, "snapshot": snapshot, "run": run_cmd, "check": check,
            "replay": replay}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main())
