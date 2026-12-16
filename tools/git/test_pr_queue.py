#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: test
# owns: offline tests for tools/git/pr_queue.py: merge order, states, the ledger rows
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python tools/git/test_pr_queue.py
# invoked_by: by hand, and the lane's check script
"""Offline tests for pr_queue.py: no GitHub, no engine. Stdlib only:

    python tools/git/test_pr_queue.py
"""
import datetime as dt
import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("pr_queue", HERE / "pr_queue.py")
pq = importlib.util.module_from_spec(spec)
sys.modules["pr_queue"] = pq
spec.loader.exec_module(pq)


def pr(n, created, head=None, base="development", **kw):
    kw.setdefault("mergeable_state", "clean")
    kw.setdefault("checks", "green")
    return pq.Pr(number=n, title=f"PR {n}", head=head or f"claude/lane-{n}", base=base,
                 created=created, **kw)


def order(*prs, closed=None):
    placed = pq.order_queue(list(prs), closed or {})
    return [(p.number, p.state) for p in placed], {p.number: p for p in placed}


class OrderTests(unittest.TestCase):
    def test_oldest_first(self):
        got, _ = order(pr(3, "2026-12-16T03"), pr(1, "2026-12-16T01"), pr(2, "2026-12-16T02"))
        self.assertEqual(got, [(1, "READY"), (2, "READY"), (3, "READY")])

    def test_stacked_waits_for_its_base_even_when_older(self):
        base = pr(291, "2026-12-16T05", head="claude/aif-205-c0")
        top = pr(292, "2026-12-16T01", base="claude/aif-205-c0")
        got, by = order(top, base)
        self.assertEqual(got, [(291, "READY"), (292, "WAIT")])
        self.assertIn("merge #291 first", by[292].why[0])

    def test_declared_depends_on(self):
        a = pr(10, "2026-12-16T05")
        b = pr(9, "2026-12-16T01", body="What\n\nDepends-on: #10\n")
        got, _ = order(a, b)
        self.assertEqual(got, [(10, "READY"), (9, "WAIT")])

    def test_depends_line_forms(self):
        self.assertEqual(pq.declared_depends("Depends on #4, #5 and #6"), [4, 5, 6])
        self.assertEqual(pq.declared_depends("- depends-on: #7\nDepends-On: #7"), [7])
        self.assertEqual(pq.declared_depends("this depends on nothing"), [])
        self.assertEqual(pq.declared_depends("see #8"), [])
        self.assertEqual(pq.declared_depends("IMPORTSQL SQLITE (M3 S3; merge PR 296 first)"), [296])
        self.assertEqual(pq.declared_depends("please merge #12 first"), [12])

    def test_merge_first_in_title_orders(self):
        got, _ = order(pr(297, "a", ), pr(298, "b"), pr(296, "c"))
        self.assertEqual([n for n, _ in got], [297, 298, 296])
        a = pr(296, "c")
        b = pr(297, "a")
        b.title = "IMPORTSQL FORMAT SQLITE (M3 S3; merge PR 296 first)"
        got, _ = order(a, b)
        self.assertEqual(got, [(296, "READY"), (297, "WAIT")])

    def test_merged_dependency_is_satisfied(self):
        got, _ = order(pr(5, "t", body="Depends-on: #4"), closed={4: "merged"})
        self.assertEqual(got, [(5, "READY")])

    def test_closed_dependency_blocks(self):
        got, by = order(pr(5, "t", body="Depends-on: #4"), closed={4: "closed"})
        self.assertEqual(got, [(5, "BLOCKED")])
        self.assertIn("closed without merging", by[5].why[0])

    def test_blockers(self):
        got, _ = order(pr(1, "a", draft=True), pr(2, "b", mergeable_state="dirty"),
                       pr(3, "c", checks="red"), pr(4, "d", checks="running"), pr(5, "e"))
        self.assertEqual(got, [(1, "BLOCKED"), (2, "BLOCKED"), (3, "BLOCKED"), (4, "WAIT"), (5, "READY")])

    def test_next_skips_blocked(self):
        placed = pq.order_queue([pr(1, "a", draft=True), pr(2, "b")], {})
        self.assertEqual(pq.next_pr(placed).number, 2)
        self.assertIsNone(pq.next_pr(pq.order_queue([pr(1, "a", draft=True)], {})))

    def test_shared_files_flag_the_later_pr(self):
        _, by = order(pr(1, "a", files=["x.cpp", "y.md"]), pr(2, "b", files=["y.md"]), pr(3, "c", files=["z"]))
        self.assertEqual(by[2].shared, [1])
        self.assertEqual(by[1].shared, [])
        self.assertTrue(any("shares files with #1" in w for w in by[2].why))
        self.assertEqual(by[3].shared, [])

    def test_cycle_is_blocked_not_lost(self):
        got, _ = order(pr(1, "a", body="Depends-on: #2"), pr(2, "b", body="Depends-on: #1"), pr(3, "c"))
        self.assertEqual(sorted(got), [(1, "BLOCKED"), (2, "BLOCKED"), (3, "READY")])

    def test_agent_from_branch(self):
        self.assertEqual(pr(1, "a", head="codex/mw-0").agent, "Codex")
        self.assertEqual(pr(1, "a", head="copilot/x").agent, "Copilot")
        self.assertEqual(pr(1, "a", head="termux-core-preset").agent, "-")


class LedgerTests(unittest.TestCase):
    STAMP = dt.datetime(2026, 12, 16, 11, 15, tzinfo=dt.timezone(dt.timedelta(hours=-8)))

    def test_clean_cuts_and_strips_pipes(self):
        self.assertEqual(pq.clean("STATE", "BLOCKED-LONG"), "BLOCKED-")
        self.assertEqual(pq.clean("WHY", "a | b\nc"), "a / b c")
        self.assertEqual(pq.clean("TITLE", "smart \u2014 dash"), "smart ? dash")

    def test_rows_and_in_order(self):
        placed = pq.order_queue([pr(7, "2026-12-15T10:00:00Z", files=["a"])], {})
        done = [{"number": 5, "merged_at": "2026-12-16T18:00:00Z", "merge_commit_sha": "abcdef1234567890",
                 "head": "claude/x", "title": "five"},
                {"number": 6, "merged_at": "2026-12-16T18:05:00Z", "merge_commit_sha": "1234",
                 "head": "codex/y", "title": "six"},
                {"number": 4, "merged_at": None, "closed_at": "2026-12-16T17:00:00Z", "head": "grok/z",
                 "title": "four"},
                {"number": 3, "merged_at": "2026-12-16T17:00:00Z", "head": "claude/q", "title": "already"}]
        last = {"5": {"POS": "1", "STATE": "READY"}, "6": {"POS": "2", "STATE": "WAIT"}}
        run, prq, new_done = pq.build_rows(placed, done, "deraldg/x64base", self.STAMP, last, {"3"})
        self.assertEqual(run["RUN_ID"], "prq.20261216T111500")
        self.assertEqual(run["RUN_DATE"], "20261216")
        self.assertEqual((run["OPEN_N"], run["READY_N"], run["NEXT_PR"], run["DONE_N"]), ("1", "1", "7", "3"))
        self.assertEqual(prq[0]["CREATED"], "20261215")
        rows = {r["PR"]: r for r in new_done}
        self.assertNotIn("3", rows)
        self.assertEqual((rows["5"]["OUTCOME"], rows["5"]["IN_ORDER"], rows["5"]["MERGE_SHA"]),
                         ("merged", "yes", "abcdef123456"))
        self.assertEqual(rows["6"]["IN_ORDER"], "no")
        self.assertEqual((rows["4"]["OUTCOME"], rows["4"]["IN_ORDER"], rows["4"]["AGENT"]), ("closed", "", "Grok"))
        self.assertEqual(rows["4"]["DONE_DATE"], "20261216")

    def test_record_appends_and_first_run_has_no_departures(self):
        calls = []

        def fake_done(repo, since):
            calls.append(since)
            return [{"number": 1, "merged_at": "2026-12-16T20:00:00Z", "merge_commit_sha": "f" * 40,
                     "head": "claude/one", "title": "one"}]

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            p1 = pq.order_queue([pr(1, "a"), pr(2, "b")], {})
            run1, done1 = pq.record(root, "r/x", p1, self.STAMP, fetch_done=fake_done)
            self.assertEqual((calls, done1), ([], []))
            p2 = pq.order_queue([pr(2, "b")], {})
            run2, done2 = pq.record(root, "r/x", p2, self.STAMP + dt.timedelta(hours=1), fetch_done=fake_done)
            self.assertEqual(calls, [run1["RUN_TS"]])
            self.assertEqual([(d["PR"], d["IN_ORDER"], d["LAST_STATE"]) for d in done2], [("1", "yes", "READY")])
            # a third run must not record #1 again
            pq.record(root, "r/x", p2, self.STAMP + dt.timedelta(hours=2), fetch_done=fake_done)
            ccl = pq._ccl()
            d = root / pq.LOG_REL
            self.assertEqual(len(ccl.read_csv(d / pq.RUN_CSV, pq.RUN_COLS)), 3)
            self.assertEqual(len(ccl.read_csv(d / pq.PRQ_CSV, pq.PRQ_COLS)), 4)
            self.assertEqual(len(ccl.read_csv(d / pq.DONE_CSV, pq.DONE_COLS)), 1)
            self.assertFalse((d / pq.LOCK).exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
