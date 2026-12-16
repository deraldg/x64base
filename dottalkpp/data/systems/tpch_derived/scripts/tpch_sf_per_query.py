#!/usr/bin/env python3
"""tpch_sf_per_query.py -- SQLSEL on a TPC-H-derived scale factor, ONE ENGINE PROCESS PER QUERY.

Started 2026-12-14 (Pacific) as tmp/sqlsel_sf1/run_sf1.py for the SF1 three-way comparison
(SQLSEL vs Microsoft Access vs DuckDB); landed here 2026-12-15. Results document:
../results/TPCH_DERIVED_SF1_THREE_WAY_2026-12-14.md.

WHY A SECOND RUNNER. `tpch_bundle.py oracle` runs all 23 queries in ONE engine session. That is the
right shape at SF0.01 and wrong at SF1: one slow or runaway query holds up the rest, and the peak
memory of the whole session hides which query used it. Here every query gets its own process:

    open.dts + SET PARALLEL OFF + SET TALK OFF + SET TIMER ON + ECHO ==Qnn + SQLSEL <bundle text> + ECHO ==END

and that process is killed at --timeout (default 3600 s, one hour). For each query it records
  - the SQLSEL statement's own ELAPSED (tpch_bundle.parse with timings),
  - the whole process's wall time and its PEAK WORKING SET (polled every 0.2 s, plus the process's
    own PeakWorkingSetSize at exit),
  - the verdict against DuckDB on the same scale factor (tpch_bundle.rows_match: rows compared as
    multisets, dates as YYYYMMDD, numbers within a cent).
DuckDB is timed once, in one session (tpch_bundle.duck_session), as the oracle does.

ACCESS COLUMN (optional). If the Access harness (../access/tpch_access.py run) has written
<access-work>/<sf tag>/access_detail.json, its per-query median is added as a column, with the tier
the harness graded it at: A = the standard text as written, B = ported to Access SQL, C = not done
(C(timeout) = killed). Nothing is run in Access here.

Run (Windows, from any directory; the paths below are this tree's):
    .venv312\\Scripts\\python.exe -I dottalkpp\\data\\systems\\tpch_derived\\scripts\\tpch_sf_per_query.py ^
        --sf 1 --engine <a COPY of dottalkpp.exe> --duckdb <duckdb.exe> [--only Q03,Q09] [--timeout 3600]

Give --engine a copy of the exe outside the build tree, so a rebuild cannot change it mid-run.
Writes only under --work (default <clone>/tmp/tpch_per_query/<sf tag>): the .dts files, one transcript
per query, per_query_detail.json and per_query_report.txt. Reads the bundle's dbf/indexes/lmdb
through its open.dts and never writes them. TPC-H-derived numbers, not TPC-H results.
"""
import argparse
import csv
import ctypes
import ctypes.wintypes as wt
import io
import json
import os
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
BUNDLE = HERE.parent                      # dottalkpp/data/systems/tpch_derived
DATA = BUNDLE.parents[1]                  # dottalkpp/data: the engine's data root (open.dts is relative to it)
ROOT = BUNDLE.parents[3]                  # the clone root
sys.path.insert(0, str(HERE))
import tpch_bundle as tb  # noqa: E402


# ---- peak memory (Windows): GetProcessMemoryInfo on the child's handle ------------------------------
class PMC(ctypes.Structure):
    _fields_ = [("cb", wt.DWORD), ("PageFaultCount", wt.DWORD), ("PeakWorkingSetSize", ctypes.c_size_t),
                ("WorkingSetSize", ctypes.c_size_t), ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPagedPoolUsage", ctypes.c_size_t), ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                ("QuotaNonPagedPoolUsage", ctypes.c_size_t), ("PagefileUsage", ctypes.c_size_t),
                ("PeakPagefileUsage", ctypes.c_size_t)]


def peak_ws(proc) -> int:
    """Peak working set in bytes, 0 where it cannot be read. Windows: GetProcessMemoryInfo on the
    child's handle. Linux: VmHWM from /proc/<pid>/status while the child runs (2026-12-16, AIF-207:
    the Linux path read Popen._handle, which only exists on Windows, and stopped the run)."""
    if os.name != "nt":
        try:
            for line in Path(f"/proc/{proc.pid}/status").read_text().splitlines():
                if line.startswith("VmHWM:"):
                    return int(line.split()[1]) * 1024
        except (OSError, ValueError, IndexError):
            pass
        return 0
    c = PMC()
    c.cb = ctypes.sizeof(PMC)
    if ctypes.windll.psapi.GetProcessMemoryInfo(wt.HANDLE(int(proc._handle)), ctypes.byref(c), c.cb):
        return int(c.PeakWorkingSetSize)
    return 0


def run_dts(engine: str, work: Path, lines: list, tag: str, timeout: float) -> dict:
    """One engine process over a .dts, killed after `timeout` seconds."""
    dts = work / "dts" / f"{tag}.dts"
    dts.parent.mkdir(parents=True, exist_ok=True)
    dts.write_text("\n".join(lines) + "\n", encoding="utf-8")
    out_path = work / "transcripts" / f"{tag}.txt"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    peak, killed = 0, False
    t0 = time.perf_counter()
    with open(out_path, "wb") as fh:
        p = subprocess.Popen([engine, "--script", str(dts)], cwd=DATA, stdin=subprocess.DEVNULL,
                             stdout=fh, stderr=subprocess.STDOUT)
        while p.poll() is None:
            peak = max(peak, peak_ws(p))
            if time.perf_counter() - t0 > timeout:
                p.kill()
                killed = True
                p.wait()
                break
            time.sleep(0.2)
        peak = max(peak, peak_ws(p))
    wall = time.perf_counter() - t0
    text = out_path.read_text(encoding="utf-8", errors="replace").splitlines()
    return {"lines": text, "wall_s": wall, "peak_mb": peak / 2**20, "killed": killed, "rc": p.returncode}


# ---- the optional Access column ---------------------------------------------------------------------
def access_cell(detail: dict, qid: str):
    """(ms, tier) for one query from the Access harness's access_detail.json."""
    d = detail.get(qid)
    if d is None:
        return None, "-"
    for tier in ("A", "B"):
        t = d.get(tier) or {}
        if t.get("ok") and d.get(f"{tier}_match", True):
            return t["median_s"] * 1000, tier
    for tier in ("A", "B"):
        t = d.get(tier) or {}
        if t.get("timeout") or "timeout" in str(t.get("error", "")).lower():
            return None, "C(timeout)"
    return None, "C"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--sf", default="1")
    ap.add_argument("--engine", required=True, help="a copy of dottalkpp.exe")
    ap.add_argument("--duckdb", default=os.environ.get("DUCKDB", "duckdb"))
    ap.add_argument("--timeout", type=float, default=3600, help="seconds per query before the process is killed")
    ap.add_argument("--only", default="", help="comma list of query ids, e.g. Q03,Q09")
    ap.add_argument("--work", help="output folder (default <clone>/tmp/tpch_per_query/<sf tag>)")
    ap.add_argument("--access-work", default=str(ROOT / "tmp" / "access_tpch"),
                    help="the Access harness's --work; its <sf tag>/access_detail.json is read if present")
    a = ap.parse_args()

    tag = tb.tag_of(a.sf)
    sfdir = BUNDLE / tag
    work = Path(a.work) if a.work else ROOT / "tmp" / "tpch_per_query" / tag
    work.mkdir(parents=True, exist_ok=True)
    only = {q.strip() for q in a.only.split(",") if q.strip()}
    opener = (sfdir / "scripts" / "open.dts").read_text(encoding="utf-8").splitlines() + [
        "SET PARALLEL OFF", "SET TALK OFF"]
    db = sfdir / "duckdb" / "tpch.duckdb"
    qs = [q for q in tb.all_queries() if not only or q[0] in only]
    acc_path = Path(a.access_work) / tag / "access_detail.json"
    acc = json.loads(acc_path.read_text(encoding="utf-8")) if acc_path.exists() else {}

    print(f"CPUs {os.cpu_count()}; engine {a.engine}; SF {a.sf}; timeout {a.timeout:.0f} s; "
          f"Access column {'from ' + str(acc_path) if acc else 'none'}", flush=True)
    op = run_dts(a.engine, work, opener + ["SET TIMER ON", "ECHO ==END"], "open_alone", a.timeout)
    print(f"OPEN alone: wall {op['wall_s']:.2f} s, peak {op['peak_mb']:.0f} MB", flush=True)

    duck_t, duck_wall = tb.duck_session(a.duckdb, db, "", [(qid, dsql) for qid, _t, _e, _s, dsql in qs])
    rows = []
    for qid, title, expect, sql, dsql in qs:
        want = [[tb.norm(v) for v in r] for r in list(csv.reader(io.StringIO(tb.duck(a.duckdb, db, dsql, "-csv"))))[1:]]
        rec = {"qid": qid, "title": title, "duckdb_ms": (duck_t.get(qid) or 0) * 1000, "duckdb_rows": len(want)}
        rec["access_ms"], rec["access_tier"] = access_cell(acc, qid)
        if expect.startswith("hold:"):
            rec.update(verdict="GAP", why="held, not sent: " + expect[5:].strip())
            rows.append(rec)
            print(f"GAP     {qid}: {rec['why']}", flush=True)
            continue
        r = run_dts(a.engine, work, opener + ["SET TIMER ON", f"ECHO =={qid}", "SQLSEL " + sql, "ECHO ==END"],
                    qid, a.timeout)
        timings = {}
        got = tb.parse(r["lines"], timings).get(qid, "refused: missing from transcript")
        rec.update(wall_s=r["wall_s"], peak_mb=r["peak_mb"], sqlsel_ms=(timings[qid] * 1000 if qid in timings else None))
        if r["killed"]:
            rec.update(verdict="TIMEOUT", why=f"killed after {a.timeout:.0f} s")
        elif isinstance(got, str):
            rec.update(verdict="FAIL" if expect == "run" else "GAP", why=got)
        else:
            ok, extra, miss = tb.rows_match([[tb.norm(v) for v in x] for x in got], want)
            rec.update(verdict="PASS" if ok else "FAIL", rows=len(got))
            if not ok:
                rec.update(engine_only=[list(x) for x in extra[:3]], duckdb_only=[list(x) for x in miss[:3]])
        rows.append(rec)
        ms = f"{rec['sqlsel_ms']:.0f} ms" if rec.get("sqlsel_ms") is not None else "-"
        print(f"{rec['verdict']:<7} {qid}: sqlsel {ms}; wall {r['wall_s']:.1f} s; peak {r['peak_mb']:.0f} MB; "
              f"duckdb {rec['duckdb_ms']:.0f} ms" + (f"; {rec.get('why', '')[:200]}" if rec.get("why") else ""),
              flush=True)

    out = {"sf": a.sf, "cpus": os.cpu_count(), "engine": a.engine, "timeout_s": a.timeout,
           "open_alone": {k: op[k] for k in ("wall_s", "peak_mb")}, "duckdb_session_wall_s": duck_wall,
           "access_detail": str(acc_path) if acc else None, "queries": rows}
    (work / "per_query_detail.json").write_text(json.dumps(out, indent=1) + "\n", encoding="utf-8")

    # The report: one line a query, then totals over what each side answered.
    hdr = f"{'Q':<4} {'verdict':<8} {'SQLSEL ms':>11} {'wall s':>8} {'peak MB':>8}"
    hdr += f" {'Access ms':>11} {'tier':<10}" if acc else ""
    lines = [f"SQLSEL per query, TPC-H-derived SF {a.sf} ({os.cpu_count()} logical CPUs), engine {a.engine}",
             f"open alone: {op['wall_s']:.2f} s wall, {op['peak_mb']:.0f} MB peak", "", hdr + f" {'DuckDB ms':>9}"]
    tot = {"s": 0.0, "a": 0.0, "d": 0.0}
    counts = {}
    for r in rows:
        counts[r["verdict"]] = counts.get(r["verdict"], 0) + 1
        sm = r.get("sqlsel_ms")
        ln = (f"{r['qid']:<4} {r['verdict']:<8} {'-' if sm is None else round(sm):>11} {r.get('wall_s', 0):>8.1f} "
              f"{r.get('peak_mb', 0):>8.0f}")
        if acc:
            am = r["access_ms"]
            ln += f" {'-' if am is None else round(am):>11} {r['access_tier']:<10}"
            tot["a"] += am or 0
        lines.append(ln + f" {r['duckdb_ms']:>9.0f}")
        if sm is not None and r["verdict"] == "PASS":
            tot["s"] += sm
        tot["d"] += r["duckdb_ms"]
    lines += ["", f"verdicts: {counts}",
              f"SQLSEL total (PASS only) {tot['s'] / 1000:.2f} s"
              + (f"; Access total (answered) {tot['a'] / 1000:.2f} s" if acc else "")
              + f"; DuckDB total {tot['d'] / 1000:.2f} s",
              "TPC-H-derived numbers, not TPC-H results."]
    for r in rows:
        if r["verdict"] in ("FAIL", "TIMEOUT", "GAP"):
            lines.append(f"{r['verdict']} {r['qid']}: {r.get('why', '')[:300]}")
    (work / "per_query_report.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines))
    return 1 if counts.get("FAIL") else 0


if __name__ == "__main__":
    sys.exit(main())
