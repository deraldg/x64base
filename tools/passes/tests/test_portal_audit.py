#!/usr/bin/env python3
"""Tests for tools/passes/portal_audit.py (PASS.TIER0; AIF-193 P4).

Offline: no engine, no GitHub. Seeds are written to a temp tree.
Run: python -m unittest tools/passes/tests/test_portal_audit.py
"""
from __future__ import annotations

import datetime as dt
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "passes"))
import portal_audit as pa  # noqa: E402
import run_passes as rp  # noqa: E402

UTC = dt.timezone.utc
NOW = dt.datetime(2026, 12, 17, 12, 0, 0, tzinfo=UTC)
LIM = dict(pa.DEFAULTS["PASS.TIER0"])
T0 = pa._load("generate_tier0_state", REPO / "labtalk" / "ai_portal" / "generate_tier0_state.py")
SB = pa._load("check_seed_budget", REPO / "tools" / "staging" / "check_seed_budget.py")


def snapshot(days_ago: float, head: str = "abc") -> str:
    t = (NOW - dt.timedelta(days=days_ago)).strftime("%Y-%m-%dT%H:%M:%SZ")
    return f"# Tier 0\n{T0.GENERATED_UTC_PREFIX}{t}\n    HEAD          : {head}\n"


class Tier0(unittest.TestCase):
    def test_current_snapshot_is_quiet(self):
        finds, age = pa.tier0_findings(snapshot(10), snapshot(0), NOW, LIM, T0)
        self.assertEqual(finds, [])          # only the stamp differs: current
        self.assertAlmostEqual(age, 10.0)

    def test_stale_but_young_is_quiet(self):
        finds, _ = pa.tier0_findings(snapshot(3, "old"), snapshot(0, "new"), NOW, LIM, T0)
        self.assertEqual(finds, [])

    def test_stale_and_old_is_review(self):
        finds, _ = pa.tier0_findings(snapshot(8, "old"), snapshot(0, "new"), NOW, LIM, T0)
        self.assertEqual([(f["key"], f["severity"]) for f in finds], [("PASS.TIER0:stale", "REVIEW")])
        self.assertIn("refresh-tier0.ps1", finds[0]["text"])

    def test_missing_and_oversize(self):
        finds, age = pa.tier0_findings(None, snapshot(0), NOW, LIM, T0)
        self.assertEqual((finds[0]["key"], age), ("PASS.TIER0:missing", -1.0))
        big = snapshot(1) + "x" * (T0.SIZE_TARGET + 1)
        finds, _ = pa.tier0_findings(big, big, NOW, LIM, T0)
        self.assertEqual([f["key"] for f in finds], ["PASS.TIER0:size"])

    def test_threshold_from_catalog_entry(self):
        d = Path(tempfile.mkdtemp())
        try:
            (d / "passes.csv").write_text("PASS_ID,ENTRY\nPASS.TIER0,portal_audit.py tier0 age_review=2\n",
                                          encoding="utf-8")
            self.assertEqual(pa.limits("PASS.TIER0", d / "passes.csv")["age_review"], 2.0)
        finally:
            shutil.rmtree(d)


class Budgets(unittest.TestCase):
    def setUp(self):
        self.root = Path(tempfile.mkdtemp())

    def tearDown(self):
        shutil.rmtree(self.root)

    def seed(self, rel: str, budget: int, size: int):
        p = self.root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        head = f"    budget      : {budget} B hard ceiling\n".encode()
        p.write_bytes(head + b"x" * (size - len(head)))

    def test_over_fails_tight_reviews_roomy_quiet(self):
        a, b, c = SB.DEFAULT_TARGETS[:3]
        self.seed(a, 1000, 1001)
        self.seed(b, 1000, 1000 - int(1000 * SB.TIGHT_FRACTION) + 1)
        self.seed(c, 1000, 500)
        got = {f["key"]: f["severity"] for f in pa.budget_findings(SB, self.root)}
        self.assertEqual(got, {f"PASS.TIER0:budget:{a}": "FAIL", f"PASS.TIER0:budget:{b}": "REVIEW"})

    def test_undeclared_and_absent_are_skipped(self):
        p = self.root / SB.DEFAULT_TARGETS[0]
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text("no budget line\n", encoding="utf-8")
        self.assertEqual(pa.budget_findings(SB, self.root), [])


class Runner(unittest.TestCase):
    def test_runner_knows_tier0(self):
        self.assertIn("PASS.TIER0", rp.CHECKS)

    def test_real_tree_runs(self):
        sev, metric, summary, finds = pa.check_tier0(REPO, NOW)
        self.assertIn(sev, ("OK", "REVIEW", "FAIL"))
        self.assertIn("budgeted seed", summary)
        for f in finds:
            self.assertLessEqual(len(f["key"]), 100)


if __name__ == "__main__":
    unittest.main()
