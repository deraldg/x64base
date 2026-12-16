#!/usr/bin/env python3
"""SQLSEL over the Chinook x64 tables vs SQLite over the source Chinook.db.

Each pair is (id, SQLSEL text, SQLite text). The oracle side does the mapping:
  - T fields render as YYYYMMDDHHMMSS in SQLSEL -> strftime on the SQLite side
  - numbers compare numerically (6 dp), everything else as trimmed text
  - rows compare as multisets unless the pair is marked ordered
Run from the clone root:  .venv312\\Scripts\\python.exe -I dottalkpp\\data\\systems\\chinook\\scripts\\chinook_oracle.py
  --engine <dottalkpp>  run that binary with --script (cwd dottalkpp/data) instead of datarun.ps1;
                        the benchmark recipe book (tools/recipes) always passes a staged copy.
Timing (2026-12-16, AIF-207): the engine run has SET TIMER ON after the open, so each line carries
the statement's own in-session time ("in-session engine N ms"), and SQLite's time per query.
"""
from __future__ import annotations
import argparse

import collections
import sqlite3
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[5]           # clone root
BUNDLE = Path(__file__).resolve().parents[1]
DB = BUNDLE / "sqlite" / "Chinook.db"
sys.path.insert(0, str(BUNDLE.parent / "tpch_derived" / "scripts"))
import tpch_bundle as tb  # noqa: E402  (strip_timer: the shared in-session timing)

PAIRS = [
    ("Q01 artists with 10+ albums (JOIN, GROUP BY, HAVING)",
     "SQLSEL a.Name, COUNT(*) FROM Artist AS a JOIN Album AS b ON a.ArtistId = b.ArtistId GROUP BY a.Name HAVING COUNT(*) >= 10",
     "SELECT a.Name, COUNT(*) FROM Artist a JOIN Album b ON a.ArtistId = b.ArtistId GROUP BY a.Name HAVING COUNT(*) >= 10"),
    ("Q02 revenue by country, all 24 (JOIN, SUM)",
     "SQLSEL c.Country, SUM(i.Total) FROM Customer AS c JOIN Invoice AS i ON c.CustomerId = i.CustomerId GROUP BY c.Country",
     "SELECT c.Country, SUM(i.Total) FROM Customer c JOIN Invoice i ON c.CustomerId = i.CustomerId GROUP BY c.Country"),
    ("Q03 tracks with NULL composer",
     "SQLSEL COUNT(*) FROM Track WHERE Composer IS NULL",
     "SELECT COUNT(*) FROM Track WHERE Composer IS NULL"),
    ("Q04 customers with NULL company",
     "SQLSEL COUNT(*) FROM Customer WHERE Company IS NULL",
     "SELECT COUNT(*) FROM Customer WHERE Company IS NULL"),
    ("Q05 sales by genre (3-table JOIN chain, SUM of expression)",
     "SQLSEL g.Name, SUM(l.UnitPrice * l.Quantity) FROM Genre AS g JOIN Track AS t ON g.GenreId = t.GenreId JOIN InvoiceLine AS l ON t.TrackId = l.TrackId GROUP BY g.Name",
     "SELECT g.Name, SUM(l.UnitPrice * l.Quantity) FROM Genre g JOIN Track t ON g.GenreId = t.GenreId JOIN InvoiceLine l ON t.TrackId = l.TrackId GROUP BY g.Name"),
    ("Q06 customers per support rep (asymmetric FK)",
     "SQLSEL e.LastName, COUNT(*) FROM Employee AS e JOIN Customer AS c ON e.EmployeeId = c.SupportRepId GROUP BY e.LastName",
     "SELECT e.LastName, COUNT(*) FROM Employee e JOIN Customer c ON e.EmployeeId = c.SupportRepId GROUP BY e.LastName"),
    ("Q07 employee -> manager (self LEFT JOIN, NULL ReportsTo)",
     "SQLSEL e.LastName, m.LastName FROM Employee AS e LEFT JOIN Employee AS m ON e.ReportsTo = m.EmployeeId",
     "SELECT e.LastName, IFNULL(m.LastName,'<UNMATCHED>') FROM Employee e LEFT JOIN Employee m ON e.ReportsTo = m.EmployeeId"),
    ("Q08 tracks per playlist incl. empty ones (LEFT JOIN, composite-key table)",
     "SQLSEL p.Name, COUNT(pt.TrackId) FROM Playlist AS p LEFT JOIN PlaylistTrack AS pt ON p.PlaylistId = pt.PlaylistId GROUP BY p.Name",
     "SELECT p.Name, COUNT(pt.TrackId) FROM Playlist p LEFT JOIN PlaylistTrack pt ON p.PlaylistId = pt.PlaylistId GROUP BY p.Name"),
    ("Q09 Brazilian customers (UTF-8 text)",
     "SQLSEL FirstName, LastName, City FROM Customer WHERE Country = 'Brazil'",
     "SELECT FirstName, LastName, City FROM Customer WHERE Country = 'Brazil'"),
    ("Q10 first invoices (T field round trip)",
     "SQLSEL InvoiceId, InvoiceDate, Total FROM Invoice WHERE InvoiceId <= 5",
     "SELECT InvoiceId, strftime('%Y%m%d%H%M%S', InvoiceDate), Total FROM Invoice WHERE InvoiceId <= 5"),
    ("Q11 track size and length totals (I fields)",
     "SQLSEL MAX(Bytes), MIN(Bytes), SUM(Milliseconds), COUNT(*) FROM Track",
     "SELECT MAX(Bytes), MIN(Bytes), SUM(Milliseconds), COUNT(*) FROM Track"),
    ("Q12 grand totals (N(12,2) SUM)",
     "SQLSEL COUNT(*), SUM(Total) FROM Invoice",
     "SELECT COUNT(*), SUM(Total) FROM Invoice"),
    ("Q13 Iron Maiden track list (JOIN chain, WHERE on parent)",
     "SQLSEL t.Name FROM Artist AS a JOIN Album AS b ON a.ArtistId = b.ArtistId JOIN Track AS t ON b.AlbumId = t.AlbumId WHERE a.Name = 'Iron Maiden'",
     "SELECT t.Name FROM Artist a JOIN Album b ON a.ArtistId = b.ArtistId JOIN Track t ON b.AlbumId = t.AlbumId WHERE a.Name = 'Iron Maiden'"),
    ("Q14 customers with no invoices (NOT EXISTS)",
     "SQLSEL COUNT(*) FROM Customer AS c WHERE NOT EXISTS (SELECT i.InvoiceId FROM Invoice AS i WHERE i.CustomerId = c.CustomerId)",
     "SELECT COUNT(*) FROM Customer c WHERE NOT EXISTS (SELECT i.InvoiceId FROM Invoice i WHERE i.CustomerId = c.CustomerId)"),
]


def norm(v) -> str:
    if v is None:
        return ".NULL."
    s = str(v).strip()
    try:
        return f"{float(s):.6f}"
    except ValueError:
        return s


def run_engine(script: Path, engine: str | None = None) -> list[str]:
    if engine:
        out = subprocess.run([engine, "--script", str(script.resolve())], cwd=ROOT / "dottalkpp" / "data",
                             stdin=subprocess.DEVNULL, capture_output=True, text=True,
                             encoding="utf-8", errors="replace")
        return (out.stdout + out.stderr).splitlines()
    cmd = ["pwsh", "-NoProfile", "-File", str(ROOT / "datarun.ps1"),
           "-CommandLines", f"DOTSCRIPT {script.relative_to(ROOT / 'dottalkpp' / 'data').as_posix()}"]
    out = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace")
    return (out.stdout + out.stderr).splitlines()


def parse(lines: list[str]) -> dict[str, list[list[str]] | str]:
    res: dict = {}
    cur, rows, hdr = None, [], False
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
            if not hdr and ("refused" in body.lower() or "error" in body.lower()):
                res[cur] = body
                cur = None
            continue
        if "row(s) selected" in body:
            res[cur] = rows
            cur = None
            continue
        if not hdr:
            hdr = True        # header line
            continue
        rows.append([c.strip() for c in body.split(" | ")])
    return res


def main() -> int:
    ap = argparse.ArgumentParser(description="SQLSEL over the Chinook x64 tables vs SQLite.")
    ap.add_argument("--engine", help="run this dottalkpp binary with --script instead of datarun.ps1")
    a = ap.parse_args()
    dts = BUNDLE / "proofs" / "chinook_oracle_run.dts"
    # Inline the open script: a DOTSCRIPT nested in a DOTSCRIPT did not resolve
    # the data-root-relative path ("script not found"), so do not nest.
    lines = (BUNDLE / "scripts" / "chinook_open.dts").read_text(encoding="utf-8").splitlines()
    lines += ["SET TALK OFF", "SET TIMER ON"]
    for qid, sqlsel, _ in PAIRS:
        lines += [f"ECHO =={qid.split()[0]}", sqlsel]
    lines.append("ECHO ==END")
    dts.write_text("\n".join(lines) + "\n", encoding="utf-8")
    raw = run_engine(dts, a.engine)
    (BUNDLE / "proofs" / "oracle_engine_transcript.txt").write_text("\n".join(raw) + "\n", encoding="utf-8")
    clean, timings = tb.strip_timer(raw)
    got = parse(clean)
    con = sqlite3.connect(DB.resolve().as_uri() + "?mode=ro", uri=True)
    report, passed = [], 0
    for qid, sqlsel, sql in PAIRS:
        key = qid.split()[0]
        t1 = time.perf_counter()
        want = [[norm(v) for v in r] for r in con.execute(sql).fetchall()]
        sqlite_ms = (time.perf_counter() - t1) * 1000
        have = got.get(key, "missing from transcript")
        if isinstance(have, str):
            report.append(f"FAIL {qid}: engine said: {have}")
            continue
        have = [[norm(v) for v in r] for r in have]
        if collections.Counter(map(tuple, have)) == collections.Counter(map(tuple, want)):
            passed += 1
            eng = f"in-session engine {timings[key] * 1000:.0f} ms, " if key in timings else ""
            report.append(f"PASS {qid}: {len(want)} row(s); {eng}sqlite {sqlite_ms:.0f} ms")
        else:
            extra = collections.Counter(map(tuple, have)) - collections.Counter(map(tuple, want))
            miss = collections.Counter(map(tuple, want)) - collections.Counter(map(tuple, have))
            report.append(f"FAIL {qid}: engine {len(have)} rows, sqlite {len(want)}; "
                          f"engine-only {list(extra)[:3]}; sqlite-only {list(miss)[:3]}")
    report.append(f"TOTAL {passed}/{len(PAIRS)} pass")
    text = "\n".join(report)
    (BUNDLE / "proofs" / "oracle_report.txt").write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0 if passed == len(PAIRS) else 1


if __name__ == "__main__":
    sys.exit(main())
