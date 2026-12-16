#!/usr/bin/env python3
"""Tests for tools/passes/upkeep_audit.py (PASS.PRQUEUE, PASS.WORKTREE; AIF-193).

Offline: no GitHub, no engine. The worktree test builds a throwaway git repo.
Run: python -m unittest tools/passes/tests/test_upkeep_audit.py
"""
from __future__ import annotations

import datetime as dt
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "passes"))
sys.path.insert(0, str(REPO / "tools" / "git"))
import upkeep_audit as ua  # noqa: E402
import pr_queue as pq  # noqa: E402

NOW = dt.datetime(2026, 12, 16, 12, 0, 0)          # naive local, as the checks use it
LIM_Q = dict(ua.DEFAULTS["PASS.PRQUEUE"])
LIM_W = dict(ua.DEFAULTS["PASS.WORKTREE"])


def pr(n, created_days_ago=0.5, draft=False, dirty=False, checks="green", head=None):
    created = (NOW - dt.timedelta(days=created_days_ago)).astimezone().isoformat()
    return pq.Pr(number=n, title=f"PR {n}", head=head or f"claude/lane-{n}", base="development",
                 created=created, draft=draft, mergeable_state="dirty" if dirty else "clean",
                 checks=checks)


def snap(days_ago, n, why="", checks="green"):
    t = NOW - dt.timedelta(days=days_ago)
    return {"RUN_ID": "prq." + t.strftime("%Y%m%dT%H%M%S"), "PR": str(n), "WHY": why, "CHECKS": checks}


def _rmtree(d):
    """Windows: git object files are read-only, and plain rmtree fails on them."""
    import stat

    def onexc(func, path, exc):
        os.chmod(path, stat.S_IWRITE)
        func(path)
    shutil.rmtree(d, onexc=onexc) if sys.version_info >= (3, 12) else shutil.rmtree(d, onerror=onexc)


def keys(finds):
    return {f["key"]: f["severity"] for f in finds}


class PrQueue(unittest.TestCase):
    def test_conflict_age_from_ledger_streak(self):
        p = pr(18, created_days_ago=0.5, dirty=True)
        placed = pq.order_queue([p])
        rows = [snap(d, 18, "merge conflict") for d in (4, 3, 2, 1, 0)]
        self.assertEqual(keys(ua.prqueue_findings(placed, rows, [], NOW, LIM_Q)),
                         {"PASS.PRQUEUE:#18:conflict": "FAIL"})

    def test_conflict_streak_restarts_after_a_clean_snapshot(self):
        p = pr(18, created_days_ago=0.5, dirty=True)
        placed = pq.order_queue([p])
        rows = [snap(5, 18, "merge conflict"), snap(4, 18, "merge conflict"), snap(3, 18, ""),
                snap(1.5, 18, "merge conflict"), snap(0, 18, "merge conflict")]
        self.assertEqual(keys(ua.prqueue_findings(placed, rows, [], NOW, LIM_Q)),
                         {"PASS.PRQUEUE:#18:conflict": "REVIEW"})

    def test_fresh_conflict_is_quiet(self):
        placed = pq.order_queue([pr(19, dirty=True)])
        rows = [snap(0, 19, "merge conflict")]
        self.assertEqual(ua.prqueue_findings(placed, rows, [], NOW, LIM_Q), [])

    def test_red_checks(self):
        placed = pq.order_queue([pr(20, checks="red")])
        rows = [snap(d, 20, "checks red", "red") for d in (2, 1, 0)]
        self.assertEqual(keys(ua.prqueue_findings(placed, rows, [], NOW, LIM_Q)),
                         {"PASS.PRQUEUE:#20:red": "REVIEW"})

    def test_old_open_and_old_draft(self):
        placed = pq.order_queue([pr(21, created_days_ago=4), pr(22, created_days_ago=8, draft=True),
                                 pr(23, created_days_ago=5, draft=True)])
        self.assertEqual(keys(ua.prqueue_findings(placed, [], [], NOW, LIM_Q)),
                         {"PASS.PRQUEUE:#21:open": "REVIEW", "PASS.PRQUEUE:#22:draft": "REVIEW"})

    def test_out_of_order_merge_within_window(self):
        done = [{"PR": "19", "IN_ORDER": "no", "DONE_DATE": "20261215", "LAST_STATE": "WAIT",
                 "LAST_POS": "2", "TITLE": "x"},
                {"PR": "9", "IN_ORDER": "no", "DONE_DATE": "20261201", "LAST_STATE": "WAIT",
                 "LAST_POS": "2", "TITLE": "old"},
                {"PR": "18", "IN_ORDER": "yes", "DONE_DATE": "20261215", "LAST_STATE": "READY",
                 "LAST_POS": "1", "TITLE": "y"},
                {"PR": "21", "IN_ORDER": "no", "DONE_DATE": "20261215", "LAST_STATE": "BLOCKED",
                 "LAST_POS": "4", "TITLE": "fixed then merged"}]
        self.assertEqual(keys(ua.prqueue_findings([], [], done, NOW, LIM_Q)),
                         {"PASS.PRQUEUE:#19:out-of-order": "REVIEW"})

    def test_thresholds_come_from_the_catalog_entry(self):
        d = Path(tempfile.mkdtemp())
        try:
            (d / "passes.csv").write_text(
                "PASS_ID,TIER,TITLE,CADENCE,RUNNER,ENTRY,READS,LANDS,TRIGGERS,OWNER_LANE,STATUS\n"
                "PASS.PRQUEUE,CHECK,t,daily,script,upkeep_audit.py prqueue conflict_fail=5,r,l,,AIF-193,active\n",
                encoding="utf-8")
            lim = ua.limits("PASS.PRQUEUE", d / "passes.csv")
            self.assertEqual(lim["conflict_fail"], 5)
            self.assertEqual(lim["conflict_review"], 1)
        finally:
            shutil.rmtree(d)

    def test_shipped_catalog_carries_the_defaults(self):
        self.assertEqual(ua.limits("PASS.PRQUEUE"), {k: float(v) for k, v in LIM_Q.items()})
        self.assertEqual(ua.limits("PASS.WORKTREE"), {k: float(v) for k, v in LIM_W.items()})


class Worktree(unittest.TestCase):
    def rows(self, *specs):
        return [{"PATH": p, "STATUS": st, "OWNER": "member.x", "LANE": ""} for p, st in specs]

    def test_rules(self):
        rows = self.rows(("a.txt", "M"), ("tools/staging/prepush_gate.py", "M"), ("old.txt", "M"),
                         ("older.txt", "M"), ("fresh.txt", "M"), ("gone.txt", "D"))
        ages = {"a.txt": 30, "tools/staging/prepush_gate.py": 0, "old.txt": 8, "older.txt": 15,
                "fresh.txt": 1}
        f = ua.worktree_findings(rows, Path("."), "origin/development", NOW, LIM_W,
                                 mtime=lambda p: NOW - dt.timedelta(days=ages[p]) if p in ages else None,
                                 same=lambda p: p == "a.txt")
        self.assertEqual(keys(f), {"PASS.WORKTREE:clear:a.txt": "REVIEW",
                                   "PASS.WORKTREE:hook:tools/staging/prepush_gate.py": "FAIL",
                                   "PASS.WORKTREE:stale:member.x:": "FAIL"})
        self.assertIn("safe to clear", f[0]["text"])
        stale = [x for x in f if ":stale:" in x["key"]][0]["text"]
        self.assertIn("2 file(s)", stale)
        self.assertIn("1 past 14", stale)
        self.assertIn("older.txt, old.txt", stale)

    def test_stale_groups_by_owner_and_lane(self):
        rows = [{"PATH": f"d/f{i}.md", "STATUS": "M", "OWNER": o, "LANE": l}
                for i, (o, l) in enumerate([("member.a", "AIF-1")] * 5 + [("member.b", "")] * 2)]
        f = ua.worktree_findings(rows, Path("."), "origin/development", NOW, LIM_W,
                                 mtime=lambda p: NOW - dt.timedelta(days=9), same=lambda p: False)
        self.assertEqual(keys(f), {"PASS.WORKTREE:stale:member.a:AIF-1": "REVIEW",
                                   "PASS.WORKTREE:stale:member.b:": "REVIEW"})
        self.assertIn("5 file(s)", f[0]["text"])
        self.assertIn(", ...", f[0]["text"])

    def test_long_keys_fit_find_key(self):
        long_path = "docs/manuals/developer/manualgen/accepted_manifests/developer_manual_canonical_manifest_v1.json"
        rows = self.rows((long_path, "M"))
        f = ua.worktree_findings(rows, Path("."), "origin/development", NOW, LIM_W,
                                 mtime=lambda p: NOW, same=lambda p: True)
        self.assertEqual(len(f[0]["key"]), ua.KEY_MAX)
        self.assertEqual(f[0]["key"], ua.fkey(f"PASS.WORKTREE:clear:{long_path}"))   # stable
        self.assertEqual(ua.fkey("short"), "short")

    @unittest.skipUnless(shutil.which("git"), "git not on PATH")
    def test_same_as_ignores_line_endings(self):
        d = Path(tempfile.mkdtemp())
        try:
            def g(*a):
                subprocess.run(["git", *a], cwd=d, check=True, capture_output=True)
            g("init", "-q", "-b", "development")
            g("config", "user.email", "t@example.invalid")
            g("config", "user.name", "t")
            (d / "f.txt").write_bytes(b"one\ntwo\n")
            g("add", "f.txt")
            g("commit", "-q", "-m", "x")
            self.assertEqual(ua.dev_ref(d), "development")
            (d / "f.txt").write_bytes(b"one\r\ntwo\r\n")
            self.assertTrue(ua.same_as(d, "development", "f.txt"))
            (d / "f.txt").write_bytes(b"one\ntwo\nthree\n")
            self.assertFalse(ua.same_as(d, "development", "f.txt"))
            self.assertFalse(ua.same_as(d, "development", "missing.txt"))
        finally:
            _rmtree(d)


class Runner(unittest.TestCase):
    def test_runner_knows_both_passes(self):
        import run_passes as rp
        self.assertIn("PASS.PRQUEUE", rp.CHECKS)
        self.assertIn("PASS.WORKTREE", rp.CHECKS)
        cat = {r["PASS_ID"]: r for r in rp.read_catalog()}
        for pid in ("PASS.PRQUEUE", "PASS.WORKTREE"):
            self.assertEqual(cat[pid]["STATUS"], "active")
            self.assertEqual(cat[pid]["CADENCE"], "daily")
        rp.check_widths("SYSPASS", rp.SYSPASS, list(cat.values()))


if __name__ == "__main__":
    unittest.main()
