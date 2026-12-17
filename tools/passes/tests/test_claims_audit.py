#!/usr/bin/env python3
"""Tests for tools/passes/claims_audit.py (PASS.CLAIMS; AIF-193 P4).

Offline: no GitHub (branches are given as data), no engine. The worktree and claim
tests build a throwaway tree.
Run: python -m unittest tools/passes/tests/test_claims_audit.py
"""
from __future__ import annotations

import datetime as dt
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "passes"))
import claims_audit as ca  # noqa: E402
import run_passes as rp  # noqa: E402

UTC = dt.timezone.utc
NOW = dt.datetime(2026, 12, 17, 12, 0, 0, tzinfo=UTC)
LIM = dict(ca.DEFAULTS)


def br(name, ahead=1, days=10):
    return {"name": name, "ahead_by": ahead, "last": NOW - dt.timedelta(days=days)}


def pr(head, state="closed", merged=False):
    return {"head": {"ref": head}, "state": state, "merged_at": "2026-12-01T00:00:00Z" if merged else None}


class Branches(unittest.TestCase):
    def test_groups(self):
        branches = [br("development", 0), br("claude/done", 0), br("claude/open"), br("claude/after"),
                    br("claude/closed"), br("claude/nopr"), br("claude/fresh", days=1),
                    br("claude/orphan", -1), br("claude/after-fresh", days=0)]
        prs = [pr("claude/open", "open"), pr("claude/after", merged=True), pr("claude/closed"),
               pr("claude/after-fresh", merged=True)]
        got = ca.classify_branches(branches, prs, NOW, LIM)
        self.assertEqual({k: [n.split(" ")[0] for n in v] for k, v in got.items()},
                         {"merged": ["claude/done"], "after": ["claude/after"], "closed": ["claude/closed"],
                          "nopr": ["claude/nopr"], "unrelated": ["claude/orphan"]})

    def test_one_finding_per_group_capped(self):
        names = [f"claude/b{i:02d}" for i in range(20)]
        finds = ca.group_findings({"merged": names}, LIM, lambda k: k)
        self.assertEqual(len(finds), 1)
        self.assertIn("20 branch(es)", finds[0]["text"])
        self.assertIn("and 8 more", finds[0]["text"])
        self.assertEqual(finds[0]["key"], "PASS.CLAIMS:merged")


class Claims(unittest.TestCase):
    def setUp(self):
        self.root = Path(tempfile.mkdtemp())
        shutil.copytree(REPO / "tools" / "coordination", self.root / "tools" / "coordination",
                        ignore=shutil.ignore_patterns("__pycache__"))
        q = self.root / "docs" / "ai-friendly" / "AI_INTERACTION_INTAKE_QUEUE_V1.md"
        q.parent.mkdir(parents=True)
        q.write_text("| AIF-001 | a row |\n", encoding="utf-8")
        self.aif = self.root / "coordination" / "aif"
        self.aif.mkdir(parents=True)

    def tearDown(self):
        shutil.rmtree(self.root)

    def claim(self, n, days):
        t = (NOW - dt.timedelta(days=days)).strftime("%Y-%m-%dT%H:%M:%SZ")
        (self.aif / f"AIF-{n:03d}.claim").write_text(
            f"aif: AIF-{n:03d}\nmember: member.x\nlane: some lane\nclaimed_utc: {t}\n", encoding="utf-8")

    def test_unrowed_old_claim_only(self):
        self.claim(1, 30)       # has a row
        self.claim(2, 5)        # no row, old
        self.claim(3, 1)        # no row, fresh
        finds = ca.claim_findings(self.root, NOW, LIM)
        self.assertEqual([f["key"] for f in finds], ["PASS.CLAIMS:claim:AIF-002"])
        self.assertIn("member.x 5 days ago", finds[0]["text"])


class Worktrees(unittest.TestCase):
    def test_parse_and_classify(self):
        d = Path(tempfile.mkdtemp())
        try:
            git = lambda *a, cwd=d: subprocess.run(["git", *a], cwd=cwd, check=True, capture_output=True)
            git("init", "-q", "-b", "development")
            git("-c", "user.email=t@t", "-c", "user.name=t", "commit", "-q", "--allow-empty", "-m", "a")
            git("worktree", "add", "-q", "-b", "landed", str(d / "wt1"))
            git("worktree", "add", "-q", "-b", "work", str(d / "wt2"))
            git("-c", "user.email=t@t", "-c", "user.name=t", "commit", "-q", "--allow-empty", "-m", "b",
                cwd=d / "wt2")
            git("worktree", "add", "-q", "-b", "gone", str(d / "wt3"))
            shutil.rmtree(d / "wt3")
            wts = ca.list_worktrees(d)
            self.assertEqual(len(wts), 3)
            old = lambda sha: NOW - dt.timedelta(days=30)
            got = ca.classify_worktrees(wts, d, "development", NOW, LIM, last=old)
            self.assertEqual({k: len(v) for k, v in got.items()}, {"landed": 1, "idle": 1, "prunable": 1})
            self.assertTrue(got["idle"][0].endswith("[work] (30d)"))
        finally:
            shutil.rmtree(d, ignore_errors=True)


class Runner(unittest.TestCase):
    def test_runner_knows_claims(self):
        self.assertIn("PASS.CLAIMS", rp.CHECKS)

    def test_real_tree_offline(self):
        sev, metric, summary, finds = ca.check_claims(REPO, NOW, offline=True)
        self.assertIn(sev, ("OK", "REVIEW"))
        self.assertIn("PASS.CLAIMS:branches-not-measured", [f["key"] for f in finds])
        for f in finds:
            self.assertLessEqual(len(f["key"]), 100)

    def test_thresholds_from_catalog(self):
        self.assertEqual(ca.limits(REPO)["branch_review"], 3.0)


if __name__ == "__main__":
    unittest.main()
