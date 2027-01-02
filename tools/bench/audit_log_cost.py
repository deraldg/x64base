#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tools
# layer: bench
# owns: what an audit log would cost: time per commit, bytes per logged change, and how many changes fit in one commit
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/bench/audit_log_cost.py --exe <dottalkpp>
"""
The price of writing an audit log in the same commit (step 1 of docs/maintenance/X64_AUDIT_LOG_V1.md).

    python tools/bench/audit_log_cost.py --exe <dottalkpp> [--reps 5]

The log does not exist yet, so this writes its rows by hand: the same UPDATE, once alone and once in one
transaction with a row of SYSEVENT and a row of SYSCHANGE for every changed field. The tables are made
from the layouts in dottalkpp/data/schemas/audit. What the engine will need to read the old values is not
in these numbers: a commit reads the old row already.

Three layouts of the two value fields are tried: M as in the layout, and C(60) and C(254) instead.
The time is the engine's own ELAPSED, so starting a program is not in it. Every pair is run --reps times,
in turns, and the median is printed with the lowest and highest. Each written row is counted afterwards.
It is a measurement and not a test. Everything is in a temporary folder.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import statistics
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
from audit_log_arms import LAYOUT, paths, select  # noqa: E402
from fkey_two_sessions import Session  # noqa: E402

ELAPSED = re.compile(r"ELAPSED\s*:\s*([0-9.eE+-]+)\s*s")
ROWS = 10000
KINDS = ("M", "C60", "C254")


def make(folder: Path, exe: str, kind: str) -> Session:
    folder.mkdir()
    s = Session(exe)
    s.run(*paths(folder))
    for t in ("SYSEVENT", "SYSCHANGE"):
        shape = json.loads((LAYOUT / f"{t}.schema.json").read_text(encoding="utf-8"))
        for f in shape["fields"]:
            if f["name"] in ("OLD_VALUE", "NEW_VALUE") and kind != "M":
                f.update(type="C", length=int(kind[1:]))
        (folder / f"{t}.json").write_text(json.dumps(shape), encoding="utf-8")
        s.run(f"DDL CREATE DBF X64 {(folder / t).as_posix()}.dbf FROM {(folder / t).as_posix()}.json")
    (folder / "d.csv").write_text("K,PRICE,NAME\n" + "".join(f"{i},10.00,Customer {i}\n" for i in range(1, ROWS + 1)), encoding="ascii")
    s.run("SELECT 1", "CREATE X64 COSTD (K N(8,0), PRICE N(10,2), NAME C(30))", f"IMPORTSQL FILE {(folder / 'd.csv').as_posix()} TO COSTD DELIM COMMA",
          "SELECT 2", "USE SYSEVENT", "SELECT 3", "USE SYSCHANGE", "SET TIMER ON", wait=120)
    return s


def commit(s: Session, first: int, n: int, price: float, logged: bool, fields: int = 1) -> float | None:
    """Seconds for one transaction that changes n rows, with their log rows or without. None when it is refused."""
    lines = ["SET MODE SQL", "SQLSEL BEGIN TRANSACTION", f"SQLSEL UPDATE COSTD SET PRICE = {price} WHERE K >= {first} AND K < {first + n}"]
    if logged:
        lines.append("SQLSEL INSERT INTO SYSEVENT (AT_UTC, KIND, RESULT, MEMBER, OS_USER, HOST, PROGRAM) VALUES ('2027-01-02T04:53:48.123Z', 'CHANGE', 'OK', 'member.test', 'user', 'host', 'dottalkpp')")
        for at in range(first, first + n, 500 // fields):
            lines.append("SQLSEL INSERT INTO SYSCHANGE (EVENT_ID, TABLE_NAME, ROW_KEY, OP, FIELD_NAME, OLD_STATE, OLD_VALUE, NEW_STATE, NEW_VALUE) VALUES "
                         + ", ".join(f"(1, 'COSTD', '{k}', 'UPDATE', 'PRICE', 'V', '10.00', 'V', '{price:.2f}')" for k in range(at, min(at + 500 // fields, first + n)) for _ in range(fields)))
    # A refused statement leaves the transaction open and the rest would still commit, so look before the COMMIT.
    out = s.run(*lines, wait=600)
    if any("would exceed" in line for line in out):
        s.run("SQLSEL ROLLBACK", "SET MODE NATIVE")
        return None
    done = s.run("SQLSEL COMMIT", "SET MODE NATIVE", wait=600)
    if not any("transaction committed" in line for line in done):
        raise SystemExit("the commit did not go through:\n" + "\n".join((out + done)[-8:]))
    out += done
    return sum(float(m[1]) for line in out if (m := ELAPSED.search(line)))


def size(folder: Path, table: str) -> int:
    return sum(p.stat().st_size for p in folder.glob(f"{table}.*") if p.suffix in (".dbf", ".dtx"))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[1])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--reps", type=int, default=5)
    a = ap.parse_args()
    exe = str(Path(a.exe).resolve())
    with tempfile.TemporaryDirectory(prefix="auditcost_") as tmp:
        print(f"{'values in':<10}{'rows':>7}{'alone, ms':>12}{'logged, ms':>12}{'times':>7}   lowest to highest, logged")
        for kind in KINDS:
            folder = Path(tmp) / kind
            s = make(folder, exe, kind)
            empty, written = size(folder, "SYSCHANGE"), 0
            for n in (1, 10, 100, 1000, 4500):
                alone, logged = [], []
                for r in range(a.reps):
                    alone.append(commit(s, 1, n, 11 + r, False))
                    logged.append(commit(s, 1, n, 21 + r, True))
                    written += n
                if None in (*alone, *logged):
                    raise SystemExit("a commit did not go through")
                alone, logged = ([v * 1000 for v in side] for side in (alone, logged))
                x, y = statistics.median(alone), statistics.median(logged)
                print(f"{kind:<10}{n:>7}{x:>12.2f}{y:>12.2f}{y / x:>7.1f}   {min(logged):.2f} to {max(logged):.2f}")
            s.run("SET TIMER OFF")
            each = (size(folder, "SYSCHANGE") - empty) / written    # before the refused ones, which leave their memo text behind
            if kind == "M":
                for n, fields in ((ROWS, 1), (ROWS // 2, 2), (ROWS // 2 + 1, 2), (ROWS, 3)):
                    fits = commit(s, 1, n, 91 + fields + n % 2, True, fields) is not None
                    print(f"{'':<10}{n} rows with {fields} changed field(s) each, in one commit: {'goes through' if fits else 'refused'}")
                    written += n * fields if fits else 0
            found = int(select(s, "SELECT COUNT(*) FROM SYSCHANGE")[0][0])
            if found != written:
                raise SystemExit(f"{found} log rows instead of {written}")
            s.close()
            print(f"{kind:<10}{each:>7.0f} bytes for one logged change")
            if kind == "M":
                blob = b"".join(p.read_bytes() for p in folder.glob("SYSCHANGE.*") if p.suffix in (".dbf", ".dtx"))
                t = time.perf_counter()
                hashlib.sha256(blob).digest()
                print(f"{'':<10}{(time.perf_counter() - t) * 1e9 / len(blob):>7.1f} ms to take the fingerprint (SHA-256) of 1 MB of it")
    return 0


if __name__ == "__main__":
    sys.exit(main())
