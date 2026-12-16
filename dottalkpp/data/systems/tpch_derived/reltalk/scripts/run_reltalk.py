#!/usr/bin/env python3
"""TPC-H-derived queries through RelTalk (REL) instead of SQLSEL, graded against DuckDB.

    python3 -I run_reltalk.py --sf 0.001 --engine <abs path to dottalkpp> --duckdb <duckdb CLI> [--queries Q01,Q03]

Rules for every port in ../queries/qNN.dts (proposal RELTALK_TPCH_PROPOSAL_V1, 2026-12-15 PT):
  * every join goes through RelTalk: REL ADD edges, walked by TUPEXPORT (the tuple graph over the
    relation tree) or REL ENUM -- never SQLSEL;
  * filters, grouping, aggregates and ordering use native xBase verbs (SORT, SCAN, VAR, IF,
    AUTODBF, APPEND/REPLACE, COUNT/SUM);
  * results are printed one per line as  ROW|v1|v2|...  in the query's ORDER BY order.
Each port runs in its own engine process. The runner prepends an opener (SET PATH for the scale
factor), substitutes {SCRATCH} (a per-SF scratch folder, kept for reruns) and {DBF}, and grades the
ROW lines against DuckDB's PRAGMA tpch(N) with the bundle's own rows_match (multiset, dates as
YYYYMMDD, numbers within a cent). A RelTalk scan-limit warning makes the query FAIL (short answer).
Results are TPC-H-derived, not TPC-H results.
"""
from __future__ import annotations
import argparse, csv, io, json, re, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
RELTALK = HERE.parent
# The bundle (and so the data root) is normally RelTalk's parent folder; --bundle points elsewhere when
# this folder is run from a copy (for example tmp\reltalk_tpch on Grimwood before the PR lands).
_bundle_arg = next((sys.argv[i + 1] for i, x in enumerate(sys.argv[:-1]) if x == "--bundle"), None)
BUNDLE = Path(_bundle_arg).resolve() if _bundle_arg else RELTALK.parent
DATA = BUNDLE.parents[1]
sys.path.insert(0, str(BUNDLE / "scripts"))
import tpch_bundle as tb  # noqa: E402

ROW = re.compile(r"^(?:\.+\s+)*ROW\|(.*)$")
SCAN_LIMIT = re.compile(r"scan limit", re.I)
ERRORS = re.compile(r"(FORMULA error|Unknown command|field not found|REL: add failed|not open|refus)", re.I)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sf", default="0.001")
    ap.add_argument("--bundle", help="the tpch_derived bundle folder (default: this folder's parent)")
    ap.add_argument("--engine", required=True)
    ap.add_argument("--duckdb", default="duckdb")
    ap.add_argument("--queries", default="")
    ap.add_argument("--timeout", type=int, default=3600)
    ap.add_argument("--variants", action="store_true", help="also run each port's VARIANT parameter sets (both sides)")
    a = ap.parse_args()
    tag = tb.tag_of(a.sf)
    sfdir = BUNDLE / tag
    rel = f"systems/tpch_derived/{tag}"
    scratch = f"{rel}/reltalk_scratch"
    (DATA / scratch).mkdir(parents=True, exist_ok=True)
    proofs = sfdir / "reltalk_proofs"
    proofs.mkdir(exist_ok=True)
    db = sfdir / "duckdb" / "tpch.duckdb"
    want = {q.strip().upper() for q in a.queries.split(",") if q.strip()}
    opener = ["SET TALK OFF", f"SET PATH DBF {rel}/dbf", f"SET PATH INDEXES {rel}/indexes",
              f"SET PATH LMDB {rel}/lmdb", f"SET PATH TMP {scratch}"]
    report, npass, nfail, total_e = [], 0, 0, 0.0
    timings = []
    jobs = []
    for port in sorted((RELTALK / "queries").glob("q[0-9][0-9].dts")):
        qid = "Q" + port.stem[1:]
        if want and qid not in want:
            continue
        n = int(port.stem[1:])
        text0 = port.read_text(encoding="utf-8")
        jobs.append((qid, port.stem, n, text0, None, []))
        # "* VARIANT <name> PORT <old> => <new>" / "* VARIANT <name> SQL <old> => <new>": the same
        # parameter change on both sides, for queries that return no rows at a tiny scale factor.
        vs = {}
        for m in re.finditer(r"^\*\s*VARIANT\s+(\w+)\s+(PORT|SQL)\s+(.+?)\s+=>\s+(.+?)\s*$", text0, re.M):
            vs.setdefault(m.group(1), []).append((m.group(2), m.group(3), m.group(4)))
        if a.variants:
            for vname, reps in vs.items():
                jobs.append((f"{qid}/{vname}", f"{port.stem}_{vname}", n, text0, vname, reps))
    for qid, stem, n, text0, vname, reps in jobs:
        sql = None
        body = text0
        if vname:
            sql = tb.duck(a.duckdb, None, f"SELECT query FROM tpch_queries() WHERE query_nr = {n}", "-csv")
            sql = list(csv.reader(io.StringIO(sql)))[-1][0]
            for side, old, new in reps:
                if side == "PORT":
                    if old not in body:
                        raise SystemExit(f"{qid}: PORT text not found: {old}")
                    body = "\n".join(l if l.lstrip().startswith("*") else l.replace(old, new) for l in body.split("\n"))
                else:
                    if old not in sql:
                        raise SystemExit(f"{qid}: SQL text not found: {old}")
                    sql = sql.replace(old, new)
        body = body.replace("{SCRATCH}", scratch).replace("{DBF}", f"{rel}/dbf")
        # "* RESULT <table>: <field> <type>, ..." declares a typed result table; the runner writes its
        # DDL schema JSON (dogfooding DDL), and the port creates it with DDL CREATE ... FROM {SCRATCH}/<table>.schema.json
        for m in re.finditer(r"^\*\s*RESULT\s+(\w+):\s*(.+)$", body, re.M):
            fields = [tb.x64_field(f.strip().replace("N", "N", 1)) for f in m.group(2).split(",")]
            doc = {"version": "1.0", "name": m.group(1), "table": m.group(1), "encoding": "UTF-8",
                   "date_policy": "ISO", "null_policy": "EMPTY_AS_NULL", "logical_policy": "TF",
                   "fields": fields, "relations": []}
            (DATA / scratch / f"{m.group(1)}.schema.json").write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
        run = proofs / f"run_{stem}.dts"
        # Time every RelTalk walk: a clock line before and after each TUPEXPORT / REL ENUM / REL JOIN.
        timed = []
        for l in body.split("\n"):
            u = l.strip().upper()
            if u.startswith("TUPEXPORT ") or u.startswith("REL ENUM") or u.startswith("REL JOIN"):
                timed += ['? "T@J0 " + STR(SECONDS(),14,3)', l, '? "T@J1 " + STR(SECONDS(),14,3)']
            else:
                timed.append(l)
        run.write_text("\n".join(opener) + "\n" + "\n".join(timed) + "\nQUIT\n", encoding="utf-8")
        t0 = time.perf_counter()
        try:
            out = subprocess.run([a.engine, "--script", str(run.resolve())], cwd=DATA, stdin=subprocess.DEVNULL,
                                 capture_output=True, text=True, encoding="utf-8", errors="replace",
                                 timeout=a.timeout)
            text = out.stdout + out.stderr
        except subprocess.TimeoutExpired as ex:
            text = (ex.stdout or "") if isinstance(ex.stdout, str) else ""
            text += f"\nTIMEOUT after {a.timeout} s"
        secs = time.perf_counter() - t0
        total_e += secs
        (proofs / f"transcript_{stem}.txt").write_text(text, encoding="utf-8")
        join_s, t0j = 0.0, None
        for ln in text.splitlines():
            m = re.search(r"T@J([01])\s+([0-9.]+)", ln)
            if m:
                if m.group(1) == "0":
                    t0j = float(m.group(2))
                elif t0j is not None:
                    join_s += max(0.0, float(m.group(2)) - t0j)
                    t0j = None
        have = []
        for ln in text.splitlines():
            m = ROW.match(ln.strip())
            if m:
                have.append([tb.norm(c) for c in m.group(1).split("|")])
        dtext = tb.duck(a.duckdb, db, sql if sql else f"PRAGMA tpch({n})", "-csv")
        drows = list(csv.reader(io.StringIO(dtext)))[1:]
        want_rows = [[tb.norm(c) for c in r] for r in drows]
        ok, extra, missing = tb.rows_match(have, want_rows)
        notes = []
        if SCAN_LIMIT.search(text):
            ok = False
            notes.append("RelTalk scan limit hit (short answer)")
        if "TIMEOUT after" in text:
            ok = False
            notes.append("timeout")
        errs = sorted({m.group(1) for m in ERRORS.finditer(text)})
        if errs:
            notes.append("engine said: " + ", ".join(errs))
        # order check: ROW order must follow DuckDB's order on the ORDER BY prefix (informational)
        verdict = "PASS" if ok else "FAIL"
        npass += ok
        nfail += not ok
        line = (f"{verdict} {qid}: {len(have)} row(s) (duckdb {len(want_rows)}); reltalk process {secs:.2f} s "
                f"(RelTalk walks {join_s:.2f} s, other passes {max(0.0, secs - join_s):.2f} s)")
        timings.append((qid, secs, join_s))
        if notes:
            line += "; " + "; ".join(notes)
        if not ok:
            line += f"; engine-only {extra[:3]}; duckdb-only {missing[:3]}"
        print(line, flush=True)
        report.append(line)
    report.append(f"TOTAL {npass} pass, {nfail} fail; reltalk processes {total_e:.1f} s (SF {a.sf}, one engine process per query)")
    print(report[-1])
    with (proofs / "reltalk_timings.csv").open("w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        w.writerow(["query", "sf", "process_s", "reltalk_walk_s", "other_s"])
        for q, t, j in timings:
            w.writerow([q, a.sf, f"{t:.3f}", f"{j:.3f}", f"{max(0.0, t - j):.3f}"])
    (proofs / "reltalk_report.txt").write_text("\n".join(report) + "\n", encoding="utf-8")
    return 1 if nfail else 0


if __name__ == "__main__":
    sys.exit(main())
