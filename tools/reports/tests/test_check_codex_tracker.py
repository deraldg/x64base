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
        "Findings: 0. Waiting on Derald: none")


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
        body = "Project tracker: 44/45 CTest. Two memo gaps and two contract-audit failures. Findings: 0"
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
        r = ct.run(self.root, DAY, "m", "board.worklog", [a37, post(38, body=REAL38 + " Findings: 0")],
                   None)
        self.assertEqual(r["state"], "OK", r["flags"])
        self.assertEqual(r["audit_local"], 2)

    def test_missing_lists_what_it_saw(self):
        r = ct.run(self.root, DAY, "m", "board.worklog", [post(41, body=LANE41)], None)
        self.assertEqual(r["state"], "MISSING")
        self.assertIn("#41", r["flags"][0])


QHEAD = ("ITEM,TITLE,KIND,LANE,PRIORITY,SIZE,DEADLINE,STATUS,OWNER,DEPENDS,NEEDS_RULING,"
         "RAISED,SOURCE,NOTE,SITE_IMPACT\n")


class Findings(Base):
    def queue(self):
        f = self.root / ct.DEV_QUEUE
        f.parent.mkdir(parents=True, exist_ok=True)
        row = "DQ-%s,t,fix,,P2,S,,%s,%s,,,2026-12-01,s,n,\n"
        f.write_text(QHEAD + row % ("0001", "doing", "claude") + row % ("0002", "open", "")
                     + row % ("0003", "done", "claude"))

    def check(self, count, *bodies):
        posts = [post(38, body="Tracker. CTest 45/45. Findings: %s" % count)]
        posts += [post(39 + n, body=b) for n, b in enumerate(bodies)]
        return ct.run(self.root, DAY, "m", "board.worklog", posts, None)

    def kinds(self, rec):
        return [f.split(":")[0] for f in rec["flags"]]

    def test_queued_and_owned_is_ok(self):
        self.queue()
        r = self.check(1, "FINDING 1/1 | DQ-0001 | JOINORDER rerun")
        self.assertEqual(r["state"], "OK", r["flags"])
        self.assertIn("DQ-0001 | doing | claude | JOINORDER rerun", ct.render_md(r))

    def test_each_gap_is_flagged(self):
        self.queue()
        r = self.check(5, "FINDING 1/5 | NO-DQ | phone tests", "FINDING 2/5 | DQ-0002 | b",
                       "FINDING 3/5 | DQ-0003 | c", "FINDING 4/5 | DQ-9999 | d",
                       "FINDING phone, no bars")
        self.assertEqual(self.kinds(r), ["UNQUEUED", "UNASSIGNED", "CLOSED_DQ", "UNKNOWN_DQ",
                                         "UNQUEUED"])
        self.assertEqual(r["state"], "ATTENTION")

    def test_count_missing_or_short(self):
        self.queue()
        self.assertEqual(self.kinds(self.check(2, "FINDING 1/2 | DQ-0001 | a")),
                         ["FINDING_COUNT"])
        r = ct.run(self.root, DAY, "m", "b", [post(38, body=REAL38)], None)
        self.assertEqual(self.kinds(r), ["FINDING_COUNT"])

    def test_second_set_replaces_first(self):
        self.queue()
        r = self.check(1, "FINDING 1/2 | NO-DQ | a", "FINDING 2/2 | NO-DQ | b",
                       "FINDING 1/1 | DQ-0001 | a")
        self.assertEqual(r["state"], "OK", r["flags"])

    def test_finding_that_says_tracker_is_not_the_summary(self):
        posts = [post(38), post(39, body="FINDING 1/1 | NO-DQ | tracker page is stale")]
        self.assertEqual(ct.pick_tracker_post(posts, DAY)[0]["id"], 38)

    def test_other_members_and_days_are_not_findings(self):
        b = "FINDING 1/1 | NO-DQ | x"
        self.assertEqual(ct.pick_findings([post(1, body=b, by="member.ai.grok.xai"),
                                           post(2, body=b, day=DAY - dt.timedelta(days=1))],
                                          DAY), [])

    def test_unreadable_queue_is_said(self):
        self.assertEqual(self.kinds(self.check(1, "FINDING 1/1 | DQ-0001 | a")),
                         ["QUEUE_UNREAD"])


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
