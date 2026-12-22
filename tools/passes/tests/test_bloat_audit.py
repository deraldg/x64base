#!/usr/bin/env python3
"""Tests for tools/passes/bloat_audit.py (PASS.BLOAT). No engine, no LMDB: the index file is
built here byte by byte, in the LMDB 0.9 page layout.
Run: python -m unittest tools/passes/tests/test_bloat_audit.py
"""
from __future__ import annotations

import datetime as dt
import shutil
import struct
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "passes"))
import bloat_audit as ba  # noqa: E402
import run_passes as rp  # noqa: E402

PS = 4096
NOW = dt.datetime(2026, 12, 22, tzinfo=dt.timezone.utc)


def db(depth=0, branch=0, leaf=0, over=0, entries=0, root=ba.NO_PAGE, pad=0, flags=0):
    return struct.pack("<IHHQQQQQ", pad, flags, depth, branch, leaf, over, entries, root)


def meta(pgno, txn, last, main, free=None):
    head = struct.pack("<QHHHH", pgno, 0, 0x08, 0, 0)
    body = struct.pack("<IIQQ", ba.LMDB_MAGIC, 1, 0, 1 << 20) + (free or db(pad=PS)) + main + struct.pack("<QQ", last, txn)
    return (head + body).ljust(PS, b"\0")


def env_bytes(size_pages=256, last=9):
    """Two metas (the second newer), a main leaf on page 2 naming one tag of 3 leaf pages, and a
    free-list leaf on page 3 that lists 2 freed pages."""
    def leaf(pgno, node):
        off = PS - len(node)
        return (struct.pack("<QHHHH", pgno, 0, 0x02, 16 + 2, off) + struct.pack("<H", off)).ljust(off, b"\0") + node
    tag = struct.pack("<HHHH", 48, 0, 0x02, 4) + b"NAME" + db(1, 0, 3, 0, 123, 4)
    fl = struct.pack("<HHHH", 24, 0, 0, 8) + struct.pack("<QQQQ", 1, 2, 8, 9)
    new = meta(1, 2, last, db(1, 0, 1, 0, 1, 2), db(1, 0, 1, 0, 1, 3, pad=PS))
    return (meta(0, 1, 1, db()) + new + leaf(2, tag) + leaf(3, fl)).ljust(size_pages * PS, b"\0")


class Usage(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp())

    def tearDown(self):
        shutil.rmtree(self.dir)

    def put(self, name, data):
        p = self.dir / name / "data.mdb"
        p.parent.mkdir(parents=True)
        p.write_bytes(data)
        return p

    def test_reads_the_newer_meta_and_the_tag(self):
        u = ba.lmdb_usage(self.put("a.cdx.d", env_bytes()))
        self.assertEqual(u["file"], 256 * PS)
        self.assertEqual(u["used"], 10 * PS)
        self.assertEqual(u["live"], 8 * PS)                 # 10 used, 2 on the free list
        self.assertEqual(u["tags"], {"NAME": {"entries": 123, "bytes": 3 * PS}})

    def test_allocated_is_at_least_the_written_part(self):
        self.assertGreaterEqual(ba.allocated(self.put("a.cdx.d", env_bytes())), 3 * PS)

    def test_findings_and_metric(self):
        self.put("x/big.cdx.d", env_bytes(size_pages=1024))
        self.put("x/bad.cdx.d", b"not lmdb" * 100)
        old, ba.limits = ba.limits, lambda root: {"reserved_review": 1, "freed_review": 512, "ref_review": 100}
        real, ba.allocated = ba.allocated, lambda p: p.stat().st_size
        try:
            verdict, metric, summary, finds = ba.check_bloat(REPO, NOW, self.dir)
        finally:
            ba.limits, ba.allocated = old, real
        self.assertEqual(verdict, "REVIEW")
        self.assertAlmostEqual(metric, round(1014 * PS / ba.MB, 2))
        keys = [f["key"] for f in finds]
        self.assertIn("PASS.BLOAT:reserved", keys)
        self.assertIn("PASS.BLOAT:unreadable", keys)
        self.assertNotIn("PASS.BLOAT:freed", keys)
        self.assertIn("x/big.cdx.d", finds[0]["text"])
        self.assertTrue(summary.startswith("1 index files"))

    def test_empty_data_root_is_ok(self):
        verdict, metric, _, finds = ba.check_bloat(REPO, NOW, self.dir)
        self.assertEqual((verdict, metric, finds), ("OK", 0.0, []))

    def test_stale_reference_is_review(self):
        _, _, _, finds = ba.check_bloat(REPO, NOW + dt.timedelta(days=4000), self.dir)
        self.assertEqual([f["key"] for f in finds], ["PASS.BLOAT:reference"])


class Catalog(unittest.TestCase):
    def test_wired_and_limits_from_entry(self):
        row = next(r for r in rp.read_catalog() if r["PASS_ID"] == "PASS.BLOAT")
        self.assertIn("PASS.BLOAT", rp.CHECKS)
        self.assertEqual((row["TIER"], row["STATUS"]), ("CHECK", "active"))
        self.assertEqual(ba.limits(REPO)["reserved_review"], 1024)

    def test_reference_rows_are_complete(self):
        ref = ba.reference(REPO)
        self.assertIn("x64base", {r["ENGINE"] for r in ref})
        for r in ref:
            self.assertGreater(int(r["ROWS_BYTES"]), 0, r["ENGINE"])
            self.assertGreater(int(r["INDEX_BYTES"]), 0, r["ENGINE"])
            self.assertTrue(r["SOURCE"], r["ENGINE"])
            dt.date.fromisoformat(r["MEASURED"])


if __name__ == "__main__":
    unittest.main()
