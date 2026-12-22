#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: passes
# layer: tool
# owns: the storage check PASS.BLOAT (index space reserved but unused; the size reference table)
# project: project.x64base.runtime
# lane: AIF-193
# owner: member.derald
# status: candidate
# entry: python tools/passes/bloat_audit.py [--root PATH] [--data PATH]
# invoked_by: tools/passes/run_passes.py (PASS.BLOAT)
"""bloat_audit.py -- PASS.BLOAT: how storage efficient is x64base?

WHY (owner, 2026-12-22)
    "add a new pass item to our passes called bloat - how storage efficient is x64base?"
    and: "do rows and indexes take more room on disk than mssql or ms access or lmdb sqlite etc".

TWO HALVES
    The comparison (rare, by hand): bloat_compare.py loads the same rows and the same indexes into
    each engine. Its results are the rows of bloat_reference.csv, each with its date and source.
    This check (weekly, read-only, seconds): walks the LMDB index files under the data root and
    reads three numbers from each file's own header and trees, without opening it through LMDB:
      on disk   what the file system has allocated (a sparse file counts only what it holds)
      used      pages LMDB has ever written (last page + 1)
      live      used minus the pages on LMDB's own free list

FINDINGS, all REVIEW (never FAIL: space is a cost, not a broken store)
    reserved   on disk minus used, over reserved_review MB in total: names the biggest files
    freed      used minus live, over freed_review MB in total: space a BUILDLMDB would give back
    unreadable an index file whose header is not LMDB 0.9
    reference  bloat_reference.csv has no x64base row, or its x64base row is older than ref_review days
    Metric: MB reserved but unused, the number a fix should drive to zero.
    Limits are name=N words in the pass's passes.csv ENTRY, as for the other passes.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import importlib.util
import os
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PASS_ID = "PASS.BLOAT"
DEFAULTS = {"reserved_review": 1024, "freed_review": 512, "ref_review": 100}
MAX_LIST = 6
MB = 1_000_000
LMDB_MAGIC = 0xBEEFC0DE
NO_PAGE = 2 ** 64 - 1


def lmdb_usage(path: Path) -> dict:
    """file / used / live bytes and per-tag entries and bytes of an LMDB 0.9 data.mdb (64-bit,
    little-endian: what BUILDLMDB writes on Windows and Linux x64). Read-only, no LMDB needed."""
    path = Path(path)
    size = path.stat().st_size
    with open(path, "rb") as fh:
        def meta(off):
            fh.seek(off)
            b = fh.read(152)
            if len(b) < 152 or struct.unpack_from("<I", b, 16)[0] != LMDB_MAGIC:
                raise ValueError("not an LMDB data file")
            dbs = [struct.unpack_from("<IHHQQQQQ", b, 40 + 48 * i) for i in (0, 1)]
            last, txn = struct.unpack_from("<QQ", b, 136)
            return {"psize": dbs[0][0], "free": dbs[0], "main": dbs[1], "last": last, "txn": txn}
        m = meta(0)
        ps = m["psize"]
        m = max(m, meta(ps), key=lambda x: x["txn"])

        def pages(db):
            return db[3] + db[4] + db[5]            # branch + leaf + overflow
        subs = {}
        freed = 0

        def nodes(pg):
            """(node flags, key, page bytes, data offset) for every leaf node under a page."""
            fh.seek(pg * ps)
            b = fh.read(ps)
            flags, lower = struct.unpack_from("<HH", b, 10)
            for i in range((lower - 16) // 2):
                p = struct.unpack_from("<H", b, 16 + 2 * i)[0]
                lo, hi, nflags, ksize = struct.unpack_from("<HHHH", b, p)
                if flags & 0x01:                    # branch page: node flags are the page number's high bits
                    yield from nodes(lo | hi << 16 | nflags << 32)
                else:
                    yield nflags, b[p + 8:p + 8 + ksize], b, p + 8 + ksize
        if m["main"][7] != NO_PAGE:
            for nflags, key, b, at in nodes(m["main"][7]):
                if nflags & 0x02:                   # F_SUBDATA: a named database, one per index tag
                    subs[key.rstrip(b"\0").decode("utf-8", "replace")] = struct.unpack_from("<IHHQQQQQ", b, at)
        if m["free"][7] != NO_PAGE:                 # each record is a page list that starts with its length
            for nflags, _, b, at in nodes(m["free"][7]):
                if nflags & 0x01:                   # F_BIGDATA: the list sits on overflow pages
                    fh.seek(struct.unpack_from("<Q", b, at)[0] * ps + 16)
                    freed += struct.unpack("<Q", fh.read(8))[0]
                else:
                    freed += struct.unpack_from("<Q", b, at)[0]
    return {"file": size, "used": (m["last"] + 1) * ps, "live": (m["last"] + 1 - freed) * ps,
            "tags": {k: {"entries": d[6], "bytes": pages(d) * ps} for k, d in subs.items()}}


def allocated(path: Path) -> int:
    """Bytes the file system has set aside, which is less than the length for a sparse file."""
    if os.name == "nt":
        import ctypes
        k = ctypes.WinDLL("kernel32", use_last_error=True)
        k.GetCompressedFileSizeW.restype = ctypes.c_uint32
        k.GetCompressedFileSizeW.argtypes = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_uint32)]
        hi = ctypes.c_uint32()
        ctypes.set_last_error(0)
        lo = k.GetCompressedFileSizeW(str(path), ctypes.byref(hi))
        if lo == 0xFFFFFFFF and ctypes.get_last_error():
            return path.stat().st_size
        return hi.value << 32 | lo
    return path.stat().st_blocks * 512


def limits(root: Path) -> dict:
    spec = importlib.util.spec_from_file_location("upkeep_audit", root / "tools" / "passes" / "upkeep_audit.py")
    ua = importlib.util.module_from_spec(spec)
    sys.modules.setdefault("upkeep_audit", ua)
    spec.loader.exec_module(ua)
    out = dict(DEFAULTS)
    with (root / "tools" / "passes" / "passes.csv").open(encoding="utf-8", newline="") as fh:
        for row in csv.DictReader(fh):
            if row.get("PASS_ID") == PASS_ID:
                out.update({k: float(v) for k, v in ua.WORD.findall(row.get("ENTRY", "")) if k in out})
    return out


def scan(data: Path) -> tuple[list[dict], list[str]]:
    envs, bad = [], []
    for d, _, files in os.walk(data):
        if "data.mdb" not in files:
            continue
        p = Path(d) / "data.mdb"
        rel = p.parent.relative_to(data).as_posix()
        try:
            envs.append({"name": rel, "disk": allocated(p), **lmdb_usage(p)})
        except (OSError, ValueError, struct.error, RecursionError):
            bad.append(rel)
    return envs, bad


def reference(root: Path) -> list[dict]:
    f = root / "tools" / "passes" / "bloat_reference.csv"
    if not f.is_file():
        return []
    with f.open(encoding="utf-8", newline="") as fh:
        return list(csv.DictReader(fh))


def ratios(ref: list[dict]) -> str:
    """'rows 1.4x SQLite, ...' for the largest scale the reference holds."""
    if not ref:
        return ""
    sf = max((r["SF"] for r in ref), key=float)
    at = {r["ENGINE"]: r for r in ref if r["SF"] == sf}
    x = at.pop("x64base", None)
    if not x:
        return ""
    def part(col):
        return ", ".join(f"{int(x[col]) / int(r[col]):.1f}x {e}" for e, r in at.items() if int(r[col]))
    return f"at SF {sf} rows are {part('ROWS_BYTES')}; indexes {part('INDEX_BYTES')}"


def check_bloat(root: Path, now: dt.datetime | None = None, data: Path | None = None) -> tuple[str, float, str, list[dict]]:
    """The PASS.BLOAT entry point for run_passes.py."""
    now = now or dt.datetime.now(dt.timezone.utc)
    lim = limits(root)
    envs, bad = scan(data or root / "dottalkpp" / "data")
    disk, used, live = (sum(e[k] for e in envs) for k in ("disk", "used", "live"))
    reserved = sum(max(0, e["disk"] - e["used"]) for e in envs)
    freed = used - live
    finds = []

    def top(key):
        es = sorted(envs, key=key, reverse=True)[:MAX_LIST]
        return ", ".join(f"{e['name']} {key(e) / MB:,.0f} MB" for e in es if key(e) > 0)
    if reserved > lim["reserved_review"] * MB:
        finds.append({"key": f"{PASS_ID}:reserved", "severity": "REVIEW",
                      "text": f"index files reserve {reserved / MB:,.0f} MB they do not use; largest: "
                              + top(lambda e: e["disk"] - e["used"])})
    if freed > lim["freed_review"] * MB:
        finds.append({"key": f"{PASS_ID}:freed", "severity": "REVIEW",
                      "text": f"{freed / MB:,.0f} MB of index pages are freed but still in the files; BUILDLMDB repacks; "
                              "largest: " + top(lambda e: e["used"] - e["live"])})
    if bad:
        finds.append({"key": f"{PASS_ID}:unreadable", "severity": "REVIEW",
                      "text": f"{len(bad)} index file(s) with an unreadable header: " + ", ".join(sorted(bad)[:MAX_LIST])})
    ref = reference(root)
    dates = [r["MEASURED"] for r in ref if r["ENGINE"] == "x64base"]
    if not dates:
        finds.append({"key": f"{PASS_ID}:reference", "severity": "REVIEW",
                      "text": "bloat_reference.csv has no x64base row: run bloat_compare.py"})
    elif (now.date() - dt.date.fromisoformat(max(dates))).days > lim["ref_review"]:
        finds.append({"key": f"{PASS_ID}:reference", "severity": "REVIEW",
                      "text": f"the size comparison is from {max(dates)}: rerun bloat_compare.py x64base"})
    summary = (f"{len(envs)} index files: {disk / MB:,.0f} MB on disk, {used / MB:,.0f} MB used, {live / MB:,.0f} MB live"
               + (f"; {r}" if (r := ratios(ref)) else ""))
    return ("REVIEW" if finds else "OK"), round(reserved / MB, 2), summary, finds


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--data", type=Path, help="data root to measure (default <root>/dottalkpp/data)")
    a = ap.parse_args(argv)
    sev, metric, summary, finds = check_bloat(a.root.resolve(), data=a.data)
    print(f"{sev}  {summary}")
    for f in finds:
        print(f"  {f['severity']:6} {f['text']}")
    return {"OK": 0, "REVIEW": 3, "FAIL": 4}[sev]


if __name__ == "__main__":
    raise SystemExit(main())
