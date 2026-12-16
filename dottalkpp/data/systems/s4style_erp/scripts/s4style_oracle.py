#!/usr/bin/env python3
"""SQLSEL over the S/4-style x64 tables vs SQLite over the source file, with wall-clock timings.

    .venv312\\Scripts\\python.exe -I dottalkpp\\data\\systems\\s4style_erp\\scripts\\s4style_oracle.py --sf sf0_01

Same method as systems/chinook/scripts/chinook_oracle.py: one engine run opens every table
(open.dts inlined; nested DOTSCRIPT paths do not resolve), runs each SQLSEL between ECHO markers,
and the transcript is compared with SQLite as multisets. Numbers compare at 6 dp, dates in any of
YYYY-MM-DD / YYYYMMDD / MM/DD/YYYY compare as YYYYMMDD, other text trimmed.
Timings: the engine run is timed as a whole, and SQLite per query. Since 2026-12-16 (AIF-207, the
benchmark recipe book) the run also has SET TIMER ON after the open, so each PASS line carries the
statement's own in-session time ("in-session engine N ms"), the same measure the TPC bundles use.
"""
from __future__ import annotations

import argparse
import collections
import re
import sqlite3
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[5]   # clone root (dottalkpp/data/systems/s4style_erp/scripts)
BUNDLE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(BUNDLE.parent / "tpch_derived" / "scripts"))
import tpch_bundle as tb  # noqa: E402  (strip_timer: the shared in-session timing)

PAIRS = [
    ("Q01 trial balance by G/L account",
     "SELECT RACCT, SUM(HSL) FROM ACDOCA GROUP BY RACCT"),
    ("Q02 revenue by period",
     "SELECT POPER, SUM(HSL) FROM ACDOCA WHERE RACCT = '0000400000' GROUP BY POPER"),
    ("Q03 order-to-cash chain: order item -> delivery item -> billing item",
     "SELECT COUNT(*) FROM VBAP AS p JOIN LIPS AS l ON l.VGBEL = p.VBELN AND l.VGPOS = p.POSNR "
     "JOIN VBRP AS r ON r.VGBEL = l.VBELN AND r.VGPOS = l.POSNR"),
    ("Q04 order value by customer region",
     "SELECT k.REGIO, SUM(a.NETWR) FROM VBAK AS a JOIN KNA1 AS k ON a.KUNNR = k.KUNNR GROUP BY k.REGIO"),
    ("Q05 open receivables by customer (NULL clearing)",
     "SELECT KUNNR, SUM(HSL) FROM ACDOCA WHERE RACCT = '0000121000' AND AUGBL IS NULL GROUP BY KUNNR"),
    ("Q06 three-way match: received, not yet invoiced PO items",
     "SELECT COUNT(*) FROM EKPO AS p WHERE EXISTS (SELECT m.MBLNR FROM MATDOC AS m WHERE m.EBELN = p.EBELN "
     "AND m.EBELP = p.EBELP) AND NOT EXISTS (SELECT r.BELNR FROM RSEG AS r WHERE r.EBELN = p.EBELN AND r.EBELP = p.EBELP)"),
    ("Q07 stock value by valuation class",
     "SELECT b.BKLAS, SUM(d.LABST * b.STPRS) FROM MARD AS d JOIN MBEW AS b ON b.MATNR = d.MATNR "
     "AND b.BWKEY = d.WERKS GROUP BY b.BKLAS"),
    ("Q08 material movements by type",
     "SELECT BWART, SHKZG, COUNT(*), SUM(MENGE) FROM MATDOC GROUP BY BWART, SHKZG"),
    ("Q09 production orders by plant",
     "SELECT a.WERKS, COUNT(*), SUM(f.PSMNG), SUM(f.WEMNG) FROM AUFK AS a JOIN AFPO AS f ON f.AUFNR = a.AUFNR "
     "GROUP BY a.WERKS"),
    ("Q10 BOM components per header material, plant 1000",
     "SELECT m.MATNR, COUNT(*) FROM MAST AS m JOIN STPO AS p ON p.STLNR = m.STLNR WHERE m.WERKS = '1000' "
     "GROUP BY m.MATNR"),
    ("Q11 business partners that are persons (NULL org name)",
     "SELECT COUNT(*) FROM BUT000 WHERE NAME_ORG1 IS NULL"),
    ("Q12 expenses by cost center",
     "SELECT c.KTEXT, SUM(a.HSL) FROM ACDOCA AS a JOIN CSKS AS c ON c.KOSTL = a.RCNTR GROUP BY c.KTEXT"),
    ("Q13 first sales orders (D field round trip, leading-zero keys)",
     "SELECT VBELN, ERDAT, NETWR FROM VBAK WHERE VBELN <= '0000000005'"),
    ("Q14 customers with no sales orders (NOT EXISTS)",
     "SELECT COUNT(*) FROM KNA1 AS c WHERE NOT EXISTS (SELECT a.VBELN FROM VBAK AS a WHERE a.KUNNR = c.KUNNR)"),
    ("Q15 universal journal grand totals",
     "SELECT COUNT(*), SUM(HSL), SUM(MSL) FROM ACDOCA"),
    ("Q17 three-way match from PO history: items with goods receipt and no invoice",
     "SELECT COUNT(*) FROM EKPO AS p JOIN EKBE AS g ON g.EBELN = p.EBELN AND g.EBELP = p.EBELP AND g.VGABE = '1' "
     "LEFT JOIN EKBE AS i ON i.EBELN = p.EBELN AND i.EBELP = p.EBELP AND i.VGABE = '2' WHERE i.EBELN IS NULL"),
    ("Q18 confirmed machine minutes by work center",
     "SELECT ARBPL, COUNT(*), SUM(ISM02) FROM AFRU GROUP BY ARBPL"),
    ("Q19 sales price conditions (PR00) count and total",
     "SELECT KSCHL, COUNT(*), SUM(KBETR) FROM KONP GROUP BY KSCHL"),
    ("Q16 billing documents per payer, top-level totals",
     "SELECT KUNRG, COUNT(*), SUM(NETWR), SUM(MWSBK) FROM VBRK GROUP BY KUNRG"),
]

DATE = [(re.compile(r"^(\d{4})-(\d{2})-(\d{2})$"), lambda m: m[1] + m[2] + m[3]),
        (re.compile(r"^(\d{2})/(\d{2})/(\d{4})$"), lambda m: m[3] + m[1] + m[2]),
        (re.compile(r"^(\d{8})$"), lambda m: m[1])]


def norm(v) -> str:
    if v is None:
        return ".NULL."
    s = str(v).strip()
    if re.fullmatch(r"0\d+", s) or re.fullmatch(r"\d{8}", s):   # leading-zero keys and YYYYMMDD stay text
        return s
    for rx, f in DATE[:2]:
        m = rx.match(s)
        if m:
            return f(m)
    try:
        return f"{round(float(s), 6) + 0.0:.6f}"
    except ValueError:
        return s


def parse(lines):
    res, cur, rows, hdr = {}, None, [], False
    for ln in lines:
        if "; ==" in ln:
            if cur:
                res[cur] = rows if hdr else "no result table"
            cur, rows, hdr = ln.split("; ==", 1)[1].strip(), [], False
            continue
        if cur is None:
            continue
        body = ln[2:] if ln.startswith(". ") else ln
        if body.startswith("SQLSEL:") or not body.strip():
            if not hdr and any(w in body.lower() for w in ("refused", "error", "failed")):
                res[cur] = body
                cur = None
            continue
        if "row(s) selected" in body:
            res[cur] = rows
            cur = None
            continue
        if not hdr:
            hdr = True
            continue
        rows.append([c.strip() for c in body.split(" | ")])
    return res


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sf", default="sf0_01", help="scale-factor folder under the bundle")
    ap.add_argument("--engine", help="run this dottalkpp binary directly (stdin script) instead of datarun.ps1")
    ap.add_argument("--per-query", action="store_true",
                    help="also time each query in its own engine run (open + one query, minus open alone)")
    a = ap.parse_args()
    sfdir = BUNDLE / a.sf
    db = sfdir / "sqlite" / "s4style_erp.sqlite"
    proofs = sfdir / "proofs"
    proofs.mkdir(exist_ok=True)
    lines = (sfdir / "scripts" / "open.dts").read_text(encoding="utf-8").splitlines()
    lines += ["SET TALK OFF", "SET TIMER ON"]
    for qid, sql in PAIRS:
        lines += [f"ECHO =={qid.split()[0]}", "SQLSEL " + sql.replace("SELECT ", "", 1)]
    lines.append("ECHO ==END")
    dts = proofs / "oracle_run.dts"
    dts.write_text("\n".join(lines) + "\n", encoding="utf-8")
    def run_dts(path):
        rel = path.relative_to(ROOT / "dottalkpp" / "data").as_posix()
        if a.engine:
            t = time.perf_counter()
            # --script, not stdin: the Windows console build reads commands from the console,
            # so piped stdin is not a command source there (datarun.ps1 uses --script too).
            o = subprocess.run([a.engine, "--script", str(path.resolve())], cwd=ROOT / "dottalkpp" / "data",
                               stdin=subprocess.DEVNULL, capture_output=True, text=True,
                               encoding="utf-8", errors="replace")
        else:
            t = time.perf_counter()
            o = subprocess.run(["pwsh", "-NoProfile", "-File", str(ROOT / "datarun.ps1"), "-CommandLines",
                                f"DOTSCRIPT {rel}"], cwd=ROOT, capture_output=True, text=True,
                               encoding="utf-8", errors="replace")
        return o, time.perf_counter() - t

    out, engine_s = run_dts(dts)
    per_query = {}
    if a.per_query:
        base = [l for l in lines if not l.startswith(("ECHO ==", "SQLSEL ")) and l != "SET TIMER ON"]
        one = proofs / "oracle_one.dts"
        one.write_text("\n".join(base) + "\n", encoding="utf-8")
        _, open_s = run_dts(one)
        for qid, sql in PAIRS:
            one.write_text("\n".join(base + ["SQLSEL " + sql.replace("SELECT ", "", 1)]) + "\n", encoding="utf-8")
            _, q_s = run_dts(one)
            per_query[qid.split()[0]] = max(0.0, q_s - open_s)
        one.unlink()
    raw = (out.stdout + out.stderr).splitlines()
    (proofs / "oracle_engine_transcript.txt").write_text("\n".join(raw) + "\n", encoding="utf-8")
    clean, timings = tb.strip_timer(raw)
    got = parse(clean)
    con = sqlite3.connect(db.resolve().as_uri() + "?mode=ro", uri=True)
    report, passed, sqlite_total = [], 0, 0.0
    for qid, sql in PAIRS:
        key = qid.split()[0]
        t1 = time.perf_counter()
        want = [[norm(v) for v in r] for r in con.execute(sql).fetchall()]
        dt_ms = (time.perf_counter() - t1) * 1000
        sqlite_total += dt_ms
        have = got.get(key, "missing from transcript")
        if isinstance(have, str):
            report.append(f"FAIL {qid}: engine said: {have}")
            continue
        have = [[norm(v) for v in r] for r in have]
        if collections.Counter(map(tuple, have)) == collections.Counter(map(tuple, want)):
            passed += 1
            eng = f"; engine {per_query[key] * 1000:.0f} ms" if key in per_query else ""
            ins = f"; in-session engine {timings[key] * 1000:.0f} ms, sqlite {dt_ms:.0f} ms" if key in timings else ""
            report.append(f"PASS {qid}: {len(want)} row(s); sqlite {dt_ms:.1f} ms{eng}{ins}")
        else:
            extra = collections.Counter(map(tuple, have)) - collections.Counter(map(tuple, want))
            miss = collections.Counter(map(tuple, want)) - collections.Counter(map(tuple, have))
            report.append(f"FAIL {qid}: engine {len(have)} rows, sqlite {len(want)}; "
                          f"engine-only {list(extra)[:3]}; sqlite-only {list(miss)[:3]}")
    if per_query:
        report.append(f"OPEN alone (open.dts, {a.sf}) {open_s:.2f} s; per-query engine times exclude it")
    report.append(f"TOTAL {passed}/{len(PAIRS)} pass; engine run (open {a.sf} + {len(PAIRS)} queries) "
                  f"{engine_s:.1f} s; sqlite queries {sqlite_total / 1000:.1f} s")
    text = "\n".join(report)
    (proofs / "oracle_report.txt").write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0 if passed == len(PAIRS) else 1


if __name__ == "__main__":
    sys.exit(main())
