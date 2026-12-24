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
        # two lines: the second used to be eaten by the first (PR 375, 2026-12-17)
        self.assertEqual(pq.declared_depends("Depends-on: #374\nDepends-on: #380\nItem: DQ-0053"), [374, 380])
        self.assertEqual(pq.declared_depends("Depends-on: #1\n\nDepends on #2 and #3; #4"), [1, 2, 3, 4])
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

    def test_site_prs_merge_one_at_a_time(self):
        site = pq.SITE_BRANCH
        got, by = order(pr(1, "a", base=site), pr(2, "b", base=site), pr(3, "c"), pr(4, "d"))
        self.assertEqual(got, [(1, "READY"), (2, "WAIT"), (3, "READY"), (4, "READY")])
        self.assertIn("behind #1 in the line", by[2].why[0])

    def test_first_site_pr_must_contain_the_branch_tip(self):
        site = pq.SITE_BRANCH
        got, by = order(pr(1, "a", base=site, behind=2), pr(2, "b", base=site))
        self.assertEqual(got, [(1, "WAIT"), (2, "WAIT")])
        self.assertIn("2 commit(s) behind", by[1].why[0])
        self.assertIn("behind #1", by[2].why[0])

    def test_running_checks_keep_the_place_in_line(self):
        site = pq.SITE_BRANCH
        got, _ = order(pr(1, "a", base=site, checks="running"), pr(2, "b", base=site))
        self.assertEqual(got, [(1, "WAIT"), (2, "WAIT")])

    def test_blocked_or_waiting_site_pr_does_not_hold_the_line(self):
        site = pq.SITE_BRANCH
        got, _ = order(pr(1, "a", base=site, draft=True), pr(2, "b", base=site, mergeable_state="dirty"),
                       pr(3, "c", base=site, body="Depends-on: #9"), pr(4, "d", base=site), pr(9, "e"))
        self.assertEqual(dict(got), {1: "BLOCKED", 2: "BLOCKED", 3: "WAIT", 4: "READY", 9: "READY"})

    def test_publish_holds_only_site_prs(self):
        placed = pq.order_queue([pr(1, "a", base=pq.SITE_BRANCH), pr(2, "b")], {}, "member.x is publishing")
        self.assertEqual([(p.number, p.state) for p in placed], [(1, "WAIT"), (2, "READY")])
        self.assertIn("hold site merges: member.x is publishing", placed[0].why[0])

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
        last = {"#5": {"POS": "1", "STATE": "READY"}, "#6": {"POS": "2", "STATE": "WAIT"}}
        run, prq, new_done = pq.build_rows(placed, done, "deraldg/x64base", self.STAMP, last, {"#3"})
        self.assertEqual(run["RUN_ID"], "prq.20261216T111500")
        self.assertEqual((run["QUEUE"], run["RUN_DATE"], run["REPO"]), ("pr", "20261216", "deraldg/x64base"))
        self.assertEqual((run["OPEN_N"], run["READY_N"], run["NEXT_ITEM"], run["DONE_N"]), ("1", "1", "#7", "3"))
        self.assertEqual((prq[0]["ITEM"], prq[0]["KIND"], prq[0]["RAISED"], prq[0]["REF"]),
                         ("#7", "pr", "20261215", "claude/lane-7"))
        rows = {r["ITEM"]: r for r in new_done}
        self.assertNotIn("#3", rows)
        self.assertEqual((rows["#5"]["OUTCOME"], rows["#5"]["IN_ORDER"], rows["#5"]["SHA"]),
                         ("merged", "yes", "abcdef123456"))
        self.assertEqual(rows["#6"]["IN_ORDER"], "no")
        self.assertEqual((rows["#4"]["OUTCOME"], rows["#4"]["IN_ORDER"], rows["#4"]["OWNER"]), ("closed", "", "Grok"))
        self.assertEqual(rows["#4"]["DONE_DATE"], "20261216")

    def test_same_second_runs_get_their_own_run_id(self):
        placed = pq.order_queue([pr(7, "2026-12-15T10:00:00Z")], {})
        run, items, _ = pq.build_rows(placed, [], "r/x", self.STAMP, {}, set(), {"prq.20261216T111500"})
        self.assertEqual(run["RUN_ID"], "prq.20261216T111501")
        self.assertEqual(items[0]["RUN_ID"], run["RUN_ID"])

    def test_lane_from_branch_or_title(self):
        self.assertEqual(pq.lane_of("claude/aif-208-dev-queue-q4", "x"), "AIF-208")
        self.assertEqual(pq.lane_of("codex/work", "AIF-193: passes"), "AIF-193")
        self.assertEqual(pq.lane_of("codex/work", "fix"), "")

    def test_legacy_logs_migrate_once(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            d = root / pq.LOG_REL
            d.mkdir(parents=True)
            # a dev-queue log written before Q4 added columns
            (d / pq.RUN_CSV).write_text("RUN_ID,QUEUE,RUN_DATE,RUN_TS,OPEN_N,READY_N,NEXT_ITEM,DONE_N\n"
                                        "dvq.20261216T171030,dev,20261216,2026-12-16T17:10:30-08:00,5,2,DQ-0010,0\n",
                                        encoding="ascii")
            (d / pq.LEGACY_RUN[0]).write_text(",".join(pq.LEGACY_RUN[1]) + "\n"
                                              "prq.20261216T100000,20261216,2026-12-16T10:00:00-08:00,r/x,1,1,18,0\n",
                                              encoding="ascii")
            (d / pq.LEGACY_PRQ[0]).write_text(",".join(pq.LEGACY_PRQ[1]) + "\n"
                                              "prq.20261216T100000,1,18,Claude,claude/aif-206-x,development,READY,"
                                              "green,,,20261215,nothing ahead of it,eighteen\n", encoding="ascii")
            (d / pq.LEGACY_DONE[0]).write_text(",".join(pq.LEGACY_DONE[1]) + "\n"
                                               "17,merged,20261216,2026-12-16T09:00:00Z,abc,Claude,claude/q,1,READY,"
                                               "yes,prq.20261216T100000,seventeen\n", encoding="ascii")
            pq.ensure_csvs(root)
            note = pq.migrate_legacy(root)
            self.assertIn("1 run(s), 1 PR row(s), 1 departure(s)", note)
            runs = pq.LEDGER.read(root, pq.RUN_CSV)
            self.assertEqual([(r["QUEUE"], r["NEXT_ITEM"], r["REPO"]) for r in runs],
                             [("dev", "DQ-0010", ""), ("pr", "#18", "r/x")])
            item = pq.LEDGER.read(root, pq.ITEM_CSV)[0]
            self.assertEqual((item["ITEM"], item["LANE"], item["OWNER"], item["REF"], item["RAISED"]),
                             ("#18", "AIF-206", "Claude", "claude/aif-206-x", "20261215"))
            done = pq.LEDGER.read(root, pq.DONE_CSV)[0]
            self.assertEqual((done["ITEM"], done["SHA"], done["IN_ORDER"]), ("#17", "abc", "yes"))
            self.assertFalse((d / pq.LEGACY_RUN[0]).exists())
            self.assertEqual(len(list(d.glob("SYSPRQ*.migrated_*"))), 3)
            self.assertEqual(pq.migrate_legacy(root), "")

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
            self.assertEqual([(d["ITEM"], d["IN_ORDER"], d["LAST_STATE"]) for d in done2], [("#1", "yes", "READY")])
            # a third run must not record #1 again
            pq.record(root, "r/x", p2, self.STAMP + dt.timedelta(hours=2), fetch_done=fake_done)
            d = root / pq.LOG_REL
            self.assertEqual(len(pq.LEDGER.read(root, pq.RUN_CSV)), 3)
            self.assertEqual(len(pq.LEDGER.read(root, pq.ITEM_CSV)), 4)
            self.assertEqual(len(pq.LEDGER.read(root, pq.DONE_CSV)), 1)
            self.assertFalse((d / pq.LEDGER.lock_name).exists())


class JudgeTests(unittest.TestCase):
    """How a merge stood at the moment it happened, from GitHub's dates."""
    AT = "2026-12-20T10:00:00Z"

    @staticmethod
    def run_(name, start, end, conclusion="success", suite=1):
        return {"name": name, "check_suite": {"id": suite}, "started_at": start, "completed_at": end,
                "conclusion": conclusion}

    def test_checks_at_the_merge(self):
        r, at = self.run_, self.AT
        early, late = "2026-12-20T09:00:00Z", "2026-12-20T11:00:00Z"
        self.assertEqual(pq.checks_at([], at), "none")
        self.assertEqual(pq.checks_at([r("a", early, "2026-12-20T09:30:00Z")], at), "green")
        self.assertEqual(pq.checks_at([r("a", early, late)], at), "running")
        self.assertEqual(pq.checks_at([r("a", late, late)], at), "running")
        self.assertEqual(pq.checks_at([r("a", early, "2026-12-20T09:30:00Z", "failure")], at), "red")
        # failed, then passed on a second try before the merge; and a re-run after it changes nothing
        again = r("a", "2026-12-20T09:40:00Z", "2026-12-20T09:50:00Z")
        self.assertEqual(pq.checks_at([r("a", early, "2026-12-20T09:30:00Z", "failure"), again,
                                       r("a", late, late, "failure")], at), "green")

    def judge(self, deps=None, checks="green", **kw):
        return pq.judge_merge({"number": 9, "merged_at": self.AT, "merge_commit_sha": "aa"}, deps or {}, checks, **kw)

    def test_verdicts(self):
        before = {"merged_at": "2026-12-20T09:00:00Z", "merge_commit_sha": "bb"}
        after = {"merged_at": "2026-12-20T10:00:02Z", "merge_commit_sha": "bb"}
        together = {"merged_at": "2026-12-20T10:00:02Z", "merge_commit_sha": "aa"}
        self.assertEqual(self.judge({5: before}), ("yes", "with or after #5; checks green"))
        self.assertEqual(self.judge({5: together})[0], "yes")
        self.assertEqual(self.judge({5: after}), ("no", "before #5, which it depends on"))
        self.assertEqual(self.judge({5: {"merged_at": None}}), ("no", "depends on #5, not merged"))
        self.assertEqual(self.judge({5: None}), ("?", "depends on #5, not found"))
        self.assertEqual(self.judge(checks="none"), ("yes", "no checks ran"))
        self.assertEqual(self.judge(checks="running", batch=7), ("no", "batch #7 checks not finished"))
        self.assertEqual(self.judge(stacked_on=4)[0], "no")

    def fake(self):
        done = [{"number": 1, "merged_at": self.AT, "merge_commit_sha": "m1", "sha": "s1", "title": "one",
                 "body": "Depends-on: #2", "base": "development", "head": "claude/one"},
                {"number": 2, "merged_at": "2026-12-20T12:00:00Z", "merge_commit_sha": "m2", "sha": "s2",
                 "title": "two", "body": "", "base": "development", "head": "claude/two"},
                {"number": 3, "merged_at": self.AT, "merge_commit_sha": "m4", "sha": "s3", "title": "three",
                 "body": "", "base": "development", "head": "claude/three"},
                {"number": 4, "merged_at": self.AT, "merge_commit_sha": "m4", "sha": "s4", "title": "batch",
                 "body": "Batch of: #3", "base": "development", "head": "batch/x"},
                {"number": 5, "merged_at": self.AT, "merge_commit_sha": "m5", "sha": "lost", "title": "five",
                 "body": "", "base": "development", "head": "claude/five"},
                {"number": 6, "merged_at": self.AT, "merge_commit_sha": "m6", "sha": "s4", "title": "six",
                 "body": "", "base": "claude/base", "head": "claude/six"},
                {"number": 8, "merged_at": None, "closed_at": self.AT, "sha": "s8", "title": "closed",
                 "body": "", "base": "development", "head": "claude/eight"}]
        ok = [self.run_("a", "2026-12-20T09:00:00Z", "2026-12-20T09:30:00Z")]

        def pages(path):
            if "/lost/" in path:
                raise RuntimeError("HTTP 502")
            if "/s3/" in path:
                raise AssertionError("a batch member is judged by the batch's checks")
            return ok if "/s4/" in path else []

        def get(path):
            self.assertIn("head=r:claude/base", path)
            return [{"number": 7, "created_at": "2026-12-19T00:00:00Z", "closed_at": None}]

        return done, lambda repo, rows: pq.judge_all(repo, rows, get=get, pages=pages)

    def test_judge_all(self):
        done, judge = self.fake()
        got = judge("r/x", done)
        self.assertEqual(got[1], ("no", "before #2, which it depends on"))
        self.assertEqual(got[2], ("yes", "no checks ran"))
        self.assertEqual(got[3], ("yes", "in batch #4; checks green"))
        self.assertEqual(got[6][0], "no")
        self.assertNotIn(5, got)        # GitHub did not answer: left for a later judge
        self.assertNotIn(8, got)        # closed, not merged

    def test_history_is_filled_in_and_nothing_else_changes(self):
        done, judge = self.fake()
        stamp = dt.datetime(2026, 12, 20, 13, tzinfo=dt.timezone.utc)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            pq.record(root, "r/x", [], stamp)
            pq.record(root, "r/x", [], stamp + dt.timedelta(hours=1), fetch_done=lambda r, s: done,
                      judge=lambda r, rows: {})
            old = pq.LEDGER.read(root, pq.DONE_CSV)
            self.assertIn("not judged 6", pq.merge_summary(root))
            self.assertEqual(pq.judge_history(root, "r/x", lambda r, s: done, judge),
                             "judge: 5 of 6 merged PR(s) filled in")
            new = pq.LEDGER.read(root, pq.DONE_CSV)
            strip = lambda rows: [{k: v for k, v in r.items() if not k.startswith("AT_")} for r in rows]
            self.assertEqual(strip(old), strip(new))
            self.assertEqual(pq.merge_summary(root), "Merged 6: in order 3, not 2, unclear 0, not judged 1. "
                                                     "Seen open by a recorded run: 0.")

    def test_a_recorded_run_judges_what_left(self):
        done, judge = self.fake()
        stamp = dt.datetime(2026, 12, 20, 13, tzinfo=dt.timezone.utc)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            pq.record(root, "r/x", [], stamp)
            _, rows = pq.record(root, "r/x", [], stamp + dt.timedelta(hours=1), fetch_done=lambda r, s: done,
                                judge=judge)
            by = {r["ITEM"]: r for r in rows}
            self.assertEqual((by["#1"]["IN_ORDER"], by["#1"]["AT_MERGE"]), ("?", "no"))
            self.assertEqual((by["#8"]["OUTCOME"], by["#8"]["AT_MERGE"]), ("closed", ""))


if __name__ == "__main__":
    unittest.main(verbosity=2)
