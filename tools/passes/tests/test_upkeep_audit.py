#!/usr/bin/env python3
"""Tests for tools/passes/upkeep_audit.py (PASS.PRQUEUE, PASS.DEVQUEUE, PASS.WORKTREE; AIF-193, AIF-208).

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
import dev_queue as dq  # noqa: E402

NOW = dt.datetime(2026, 12, 16, 12, 0, 0)          # naive local, as the checks use it
LIM_Q = dict(ua.DEFAULTS["PASS.PRQUEUE"])
LIM_W = dict(ua.DEFAULTS["PASS.WORKTREE"])
LIM_D = dict(ua.DEFAULTS["PASS.DEVQUEUE"])


def pr(n, created_days_ago=0.5, draft=False, dirty=False, checks="green", head=None):
    created = (NOW - dt.timedelta(days=created_days_ago)).astimezone().isoformat()
    return pq.Pr(number=n, title=f"PR {n}", head=head or f"claude/lane-{n}", base="development",
                 created=created, draft=draft, mergeable_state="dirty" if dirty else "clean",
                 checks=checks)


def snap(days_ago, n, why="", checks="green"):
    t = NOW - dt.timedelta(days=days_ago)
    return {"RUN_ID": "prq." + t.strftime("%Y%m%dT%H%M%S"), "QUEUE": "pr", "ITEM": f"#{n}", "WHY": why,
            "CHECKS": checks}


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
        done = [{"ITEM": "#19", "IN_ORDER": "no", "DONE_DATE": "20261215", "LAST_STATE": "WAIT",
                 "LAST_POS": "2", "TITLE": "x"},
                {"ITEM": "#9", "IN_ORDER": "no", "DONE_DATE": "20261201", "LAST_STATE": "WAIT",
                 "LAST_POS": "2", "TITLE": "old"},
                {"ITEM": "#18", "IN_ORDER": "yes", "DONE_DATE": "20261215", "LAST_STATE": "READY",
                 "LAST_POS": "1", "TITLE": "y"},
                {"ITEM": "#21", "IN_ORDER": "no", "DONE_DATE": "20261215", "LAST_STATE": "BLOCKED",
                 "LAST_POS": "4", "TITLE": "fixed then merged"}]
        self.assertEqual(keys(ua.prqueue_findings([], [], done, NOW, LIM_Q)),
                         {"PASS.PRQUEUE:#19:out-of-order": "REVIEW"})

    def test_a_judged_merge_outranks_what_the_last_run_saw(self):
        def row(item, at, why):
            return {"ITEM": item, "IN_ORDER": "no", "DONE_DATE": "20261215", "LAST_STATE": "WAIT",
                    "LAST_POS": "2", "TITLE": "x", "AT_MERGE": at, "AT_WHY": why}
        done = [row("#31", "yes", "in batch #40; checks green"),
                row("#32", "no", "before #30, which it depends on"),
                row("#33", "no", "checks not finished")]
        self.assertEqual(keys(ua.prqueue_findings([], [], done, NOW, LIM_Q)),
                         {"PASS.PRQUEUE:#32:out-of-order": "REVIEW"})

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
        self.assertEqual(ua.limits("PASS.DEVQUEUE"), {k: float(v) for k, v in LIM_D.items()})


def dqi(n, **kw):
    kw.setdefault("raised", "2026-12-01")
    return dq.Item(item=f"DQ-{n:04d}", title=f"item {n}", **kw)


def dsnap(days_ago, n, state, why=""):
    t = NOW - dt.timedelta(days=days_ago)
    return {"RUN_ID": "dvq." + t.strftime("%Y%m%dT%H%M%S"), "ITEM": f"DQ-{n:04d}", "STATE": state, "WHY": why}


def dorder(items, prs=None):
    prs = prs or {}
    placed, _ = dq.order_queue(items, [], NOW.date(), lambda n: prs.get(n, "missing"))
    return placed


class DevQueue(unittest.TestCase):
    def test_doing_without_pr_ages_from_the_ledger(self):
        placed = dorder([dqi(1, status="doing", owner="claude")])
        for days, want in ((3, None), (8, "REVIEW"), (15, "FAIL")):
            rows = [dsnap(d, 1, "DOING", "claude has it") for d in range(days, -1, -1)]
            got = keys(ua.devqueue_findings(placed, [], rows, NOW, LIM_D)).get("PASS.DEVQUEUE:DQ-0001:doing")
            self.assertEqual(got, want, days)

    def test_doing_with_an_open_pr_is_quiet(self):
        i = dqi(1, status="doing", owner="claude")
        i.pr = 400
        placed = dorder([i])
        rows = [dsnap(d, 1, "DOING", "claude has it (PR #400 open)") for d in range(20, -1, -1)]
        self.assertEqual(ua.devqueue_findings(placed, [], rows, NOW, LIM_D), [])

    def test_doing_streak_restarts_when_a_pr_was_open(self):
        placed = dorder([dqi(1, status="doing", owner="claude")])
        rows = [dsnap(d, 1, "DOING", "claude has it") for d in (20, 19)] + \
               [dsnap(10, 1, "DOING", "claude has it (PR #9 open)")] + \
               [dsnap(d, 1, "DOING", "claude has it") for d in (2, 1, 0)]
        self.assertEqual(ua.devqueue_findings(placed, [], rows, NOW, LIM_D), [])

    def test_ruling_waits_three_days(self):
        placed = dorder([dqi(1, needs_ruling="owner go")])
        quiet = [dsnap(d, 1, "BLOCKED", "needs owner ruling: owner go") for d in (1, 0)]
        loud = [dsnap(d, 1, "BLOCKED", "needs owner ruling: owner go") for d in (4, 3, 2, 1, 0)]
        self.assertEqual(ua.devqueue_findings(placed, [], quiet, NOW, LIM_D), [])
        self.assertEqual(keys(ua.devqueue_findings(placed, [], loud, NOW, LIM_D)),
                         {"PASS.DEVQUEUE:DQ-0001:ruling": "REVIEW"})

    def test_parked_ruling_is_quiet(self):
        placed = dorder([dqi(1, status="parked", needs_ruling="someday")])
        rows = [dsnap(d, 1, "PARKED", "parked") for d in range(10, -1, -1)]
        self.assertEqual(ua.devqueue_findings(placed, [], rows, NOW, LIM_D), [])

    def test_cycle_and_missing_fail_dropped_and_closed_review(self):
        items = [dqi(1, depends=["DQ-0002"]), dqi(2, depends=["DQ-0001"]),
                 dqi(3, depends=["DQ-0099"]), dqi(4, depends=["#77"]),
                 dqi(5, status="dropped"), dqi(6, depends=["DQ-0005"]), dqi(7, depends=["#78"])]
        placed = dorder(items, {78: "closed"})
        got = keys(ua.devqueue_findings(placed, [], [], NOW, LIM_D))
        self.assertEqual(got, {"PASS.DEVQUEUE:DQ-0001:dep": "FAIL", "PASS.DEVQUEUE:DQ-0002:dep": "FAIL",
                               "PASS.DEVQUEUE:DQ-0003:dep": "FAIL", "PASS.DEVQUEUE:DQ-0004:dep": "FAIL",
                               "PASS.DEVQUEUE:DQ-0006:dep": "REVIEW", "PASS.DEVQUEUE:DQ-0007:dep": "REVIEW"})

    def test_lint_errors_fail(self):
        finds = ua.devqueue_findings([], ["DQ-0003: TITLE is blank", "DQ-0004: duplicate ITEM"], [], NOW, LIM_D)
        self.assertEqual([f["severity"] for f in finds], ["FAIL", "FAIL"])
        self.assertEqual(len({f["key"] for f in finds}), 2)

    def test_shipped_queue_runs_offline(self):
        verdict, metric, summary, finds = ua.check_devqueue(REPO, NOW.astimezone(), record=False, offline=True)
        self.assertIn(verdict, ("OK", "REVIEW", "FAIL"))
        self.assertIn("live item(s)", summary)
        self.assertFalse([f for f in finds if ":lint:" in f["key"]], finds)
        for f in finds:
            self.assertLessEqual(len(f["key"]), ua.KEY_MAX)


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
    def test_runner_knows_the_upkeep_passes(self):
        import run_passes as rp
        cat = {r["PASS_ID"]: r for r in rp.read_catalog()}
        for pid in ("PASS.PRQUEUE", "PASS.DEVQUEUE", "PASS.WORKTREE"):
            self.assertIn(pid, rp.CHECKS)
            self.assertEqual(cat[pid]["STATUS"], "active")
            self.assertEqual(cat[pid]["CADENCE"], "daily")
        rp.check_widths("SYSPASS", rp.SYSPASS, list(cat.values()))


if __name__ == "__main__":
    unittest.main()
