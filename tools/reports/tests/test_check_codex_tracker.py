"""Tests for check_codex_tracker.py. No daemon, no network: posts are fed in.

Pins: picking today's Codex tracker post, parsing digits and number words,
MISSING / OK / ATTENTION, the local-audit cross-check, STALE after three days,
the same-day re-run rule, and that email goes out only on a problem.
"""

import datetime as dt
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "reports"))
import check_codex_tracker as ct  # noqa: E402

DAY = dt.date(2026, 12, 4)
BODY = ("Project tracker 2026-12-04: Excel ODBC verification and 45/45 CTest results "
        "recorded. Two memo gaps and two contract-audit failures remain. "
        "Waiting on Derald: none")


def at(day, hour):
    return int(dt.datetime.combine(day, dt.time(hour)).astimezone().timestamp())


def post(pid, body=BODY, by="member.ai.codex.local", day=DAY, hour=6):
    return {"id": pid, "thread": pid, "at": at(day, hour), "by": by, "closed": False,
            "body": body}


class Base(unittest.TestCase):
    def setUp(self):
        self.root = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.root)

    def audit(self, fail):
        f = self.root / ct.WEEKLY_HISTORY
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(json.dumps({"FAIL": fail, "date": "2026-12-03"}) + "\n")

    def history(self, rows):
        d = self.root / ct.DAILY
        d.mkdir(parents=True, exist_ok=True)
        (d / ct.HISTORY).write_text("".join(json.dumps(r) + "\n" for r in rows))


# post #38 on board.worklog, 2026-12-04, verbatim from SYSPOST.dbf
REAL38 = ("Excel ODBC verified; CTest 45/45. Next: 2 memo gaps, 2 audit failures, E8. "
          "Waiting on Derald: Android, guard/license/schema. "
          "https://chatgpt.com/space/page_c7873ffa55e48191b353c7ce0e4c1d1b")
# post #41: a Codex lane note the same day, not the tracker
LANE41 = ("ODBC-017 2dd8e2bf7 local: real DTX text and both memo gaps closed. Inspection "
          "82 PASS; SQLSEL 18/18; CTest 45/45. See handoff 12.12. No push.")
AUDIT37 = ("RUN=CONTRACT-AUDIT-2026-12-03 | STATE=FAIL=2 STALE=0 REVIEW=25 OK=54 | "
           "DID=weekly contract co-change audit")


class Real(unittest.TestCase):
    def test_real_38_parses(self):
        m = ct.parse_metrics(REAL38)
        self.assertEqual((m["ctest_passed"], m["ctest_total"]), (45, 45))
        self.assertEqual(m["memo_gaps"], 2)
        self.assertEqual(m["audit_fails"], 2)
        self.assertEqual(m["waiting_on"], "Android, guard/license/schema")

    def test_real_38_picked_over_lane_notes(self):
        posts = [post(38, body=REAL38), post(40, body=LANE41, hour=10),
                 post(41, body=LANE41, hour=11)]
        p, n = ct.pick_tracker_post(posts, DAY)
        self.assertEqual(p["id"], 38)
        self.assertEqual(n, 3)


class Parse(unittest.TestCase):
    def test_words_and_digits(self):
        m = ct.parse_metrics(BODY)
        self.assertEqual(m["ctest_passed"], 45)
        self.assertEqual(m["ctest_total"], 45)
        self.assertEqual(m["memo_gaps"], 2)
        self.assertEqual(m["audit_fails"], 2)
        self.assertEqual(m["waiting_on"], "none")

    def test_wire_style(self):
        m = ct.parse_metrics("RUN=TRACKER | CTest 44/45 | 3 memo gaps | contract audit FAIL=4")
        self.assertEqual((m["ctest_passed"], m["ctest_total"]), (44, 45))
        self.assertEqual(m["memo_gaps"], 3)
        self.assertEqual(m["audit_fails"], 4)

    def test_nothing(self):
        self.assertEqual(ct.parse_metrics("hello"), {})


class Pick(unittest.TestCase):
    def test_today_codex_tracker_only(self):
        posts = [post(30, day=DAY - dt.timedelta(days=1)),
                 post(37, body="RUN=CONTRACT-AUDIT", by="member.svc.contract_audit"),
                 post(38), post(39, body="ODBC note", hour=9)]
        p, n = ct.pick_tracker_post(posts, DAY)
        self.assertEqual(p["id"], 38)
        self.assertEqual(n, 2)

    def test_none(self):
        p, n = ct.pick_tracker_post([post(30, day=DAY - dt.timedelta(days=1))], DAY)
        self.assertIsNone(p)
        self.assertEqual(n, 0)


class Findings(Base):
    def check(self, *lines):
        d = dt.date(2026, 12, 24)
        folder = self.root / 'coordination'
        folder.mkdir(exist_ok=True)
        (folder / 'DEV_QUEUE.csv').write_text('ITEM,STATUS\nDQ-0294,open\n')
        posts = [post(1, 'tracker FINDINGS=1 Waiting on Derald: none', day=d)]
        posts.extend(post(i, 'FIND 2026-12-24 ' + line, day=d)
                     for i, line in enumerate(lines, 2))
        return ct.run(self.root, d, 'm', 'board.worklog', posts, None)

    def test_match(self):
        r = self.check('1 DQ-0294 tracker phone')
        self.assertEqual('OK', r['state'])
        self.assertIn('DQ-0294 (open)', ct.render_md(r))

    def test_empty_and_missing_count(self):
        d = dt.date(2026, 12, 24)
        for suffix, expected in [(' FINDINGS=0', 'OK'), ('', 'ATTENTION')]:
            posts = [post(1, BODY + suffix, day=d)]
            r = ct.run(self.root, d, 'm', 'board.worklog', posts, None)
            self.assertEqual(expected, r['state'], r['flags'])

    def test_gaps(self):
        for lines in [(), ('1 UNQUEUED phone',), ('1 DQ-9999 phone',),
                      ('1 DQ-0294 phone', '1 DQ-0294 again')]:
            self.assertEqual('ATTENTION', self.check(*lines)['state'])


class Run(Base):
    def test_missing(self):
        r = ct.run(self.root, DAY, "m", "board.worklog", [], None)
        self.assertEqual(r["state"], "MISSING")

    def test_read_error(self):
        r = ct.run(self.root, DAY, "m", "board.worklog", None, "ConnectionRefusedError: x")
        self.assertEqual(r["state"], "ERROR")

    def test_ok_when_audit_matches(self):
        self.audit(2)
        r = ct.run(self.root, DAY, "m", "board.worklog", [post(38)], None)
        self.assertEqual(r["state"], "OK", r["flags"])

    def test_audit_mismatch(self):
        self.audit(4)
        r = ct.run(self.root, DAY, "m", "board.worklog", [post(38)], None)
        self.assertEqual(r["state"], "ATTENTION")
        self.assertTrue(any(f.startswith("AUDIT_MISMATCH") for f in r["flags"]))

    def test_ctest_drop_and_new_failures(self):
        self.history([{"date": "2026-12-03", "state": "OK",
                       "metrics": {"ctest_passed": 45, "ctest_total": 45, "memo_gaps": 1,
                                   "audit_fails": 2}}])
        body = "Project tracker: 44/45 CTest. Two memo gaps and two contract-audit failures."
        r = ct.run(self.root, DAY, "m", "board.worklog", [post(38, body=body)], None)
        kinds = {f.split(":")[0] for f in r["flags"]}
        self.assertEqual(kinds, {"CTEST_RED", "CTEST_DROP", "NEW_FAILURES"})

    def test_stale_after_three_reports(self):
        m = {"ctest_passed": 45, "ctest_total": 45, "memo_gaps": 2, "audit_fails": 2,
             "waiting_on": "none"}
        self.history([{"date": "2026-12-02", "state": "OK", "metrics": m},
                      {"date": "2026-12-03", "state": "OK", "metrics": m}])
        r = ct.run(self.root, DAY, "m", "board.worklog", [post(38)], None)
        stale = [f for f in r["flags"] if f.startswith("STALE")]
        self.assertEqual(len(stale), 2, r["flags"])

    def test_same_day_rerun_is_not_history(self):
        m = {"ctest_passed": 45, "ctest_total": 45, "memo_gaps": 2, "audit_fails": 2}
        self.history([{"date": "2026-12-04", "state": "OK", "metrics": m},
                      {"date": "2026-12-04", "state": "OK", "metrics": m}])
        r = ct.run(self.root, DAY, "m", "board.worklog", [post(38)], None)
        self.assertFalse(any(f.startswith("STALE") for f in r["flags"]))


    def test_newer_bbs_audit_beats_weekly_row(self):
        f = self.root / ct.WEEKLY_HISTORY
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(json.dumps({"FAIL": 4, "date": "2026-12-03",
                                 "generated": "2026-12-03T16:37:20-08:00"}) + "\n")
        a37 = post(37, body=AUDIT37, by="member.svc.contract_audit",
                   day=dt.date(2026, 12, 3), hour=20)
        a37["at"] = 1796358437   # the real #37 stamp, after the 16:37 PT weekly row
        r = ct.run(self.root, DAY, "m", "board.worklog", [a37, post(38, body=REAL38)], None)
        self.assertEqual(r["state"], "OK", r["flags"])
        self.assertEqual(r["audit_local"], 2)

    def test_missing_lists_what_it_saw(self):
        r = ct.run(self.root, DAY, "m", "board.worklog", [post(41, body=LANE41)], None)
        self.assertEqual(r["state"], "MISSING")
        self.assertIn("#41", r["flags"][0])


class Notify(Base):
    def test_email_only_on_problem(self):
        ok = ct.run(self.root, DAY, "m", "board.worklog", [post(38)], None)
        lines = ct.notify(self.root, ok, "m", "board.worklog", True)
        self.assertTrue(lines[0].startswith("bbs: DRY RUN"))
        self.assertTrue(lines[1].startswith("email: not sent"))
        bad = ct.run(self.root, DAY, "m", "board.worklog", [], None)
        lines = ct.notify(self.root, bad, "m", "board.worklog", True)
        self.assertFalse(lines[1].startswith("email: not sent"))

    def test_note_carries_raw_post_and_flags(self):
        self.audit(4)
        r = ct.run(self.root, DAY, "m", "board.worklog", [post(38)], None)
        md = ct.render_md(r)
        self.assertIn(BODY, md)
        self.assertIn("AUDIT_MISMATCH", md)


if __name__ == "__main__":
    unittest.main()
