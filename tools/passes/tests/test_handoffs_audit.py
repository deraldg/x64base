#!/usr/bin/env python3
"""Tests for tools/passes/handoffs_audit.py (PASS.HANDOFFS and the age of proposed passes; AIF-213, R155).

Offline: no engine, no BBS. One test reads this clone's own git log of passes.csv.
Run: python -m unittest tools/passes/tests/test_handoffs_audit.py
"""
from __future__ import annotations

import datetime as dt
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "passes"))
import handoffs_audit as ha  # noqa: E402
import run_passes as rp  # noqa: E402

NOW = dt.datetime(2026, 12, 26, 12, 0, tzinfo=dt.timezone.utc)
LIM = dict(ha.DEFAULTS[ha.HANDOFFS])
OWNER_ROW = "PASS.{},CHECK,T,daily,script,{},R,L,,AIF-1,{}"


def store(*threads) -> str:
    """An engine log as handoff_status reads it. A thread: (id, days ago, to, state, [(author, body)])."""
    boards = ["ID | BKEY", "1 | board.worklog", "1 row(s) selected."]
    members = ["ID | MKEY", "1 | member.ai.claude.cowork", "2 | member.ai.codex.local", "3 | member.ai.grok.xai",
               "3 row(s) selected."]
    t, p, pid = ["ID | BOARDID | OPENEDBY | OPENAT | STATE | SUBJECT"], ["ID | THREADID | AUTHORID | KIND | POSTAT | BODY"], 0
    for tid, days, to, state, replies in threads:
        at = int(NOW.timestamp() - days * 86400)
        t.append(f"{tid} | 1 | 1 | {at} | {state} | HANDOFF lane{tid} -> {to}")
        for kind, (by, body) in enumerate([(1, "please look")] + replies):
            pid += 1
            p.append(f"{pid} | {tid} | {by} | {min(kind, 1)} | {at + kind} | {body}")
    return "\n".join(boards + t + ["9 row(s) selected."] + p + ["9 row(s) selected."] + members)


def run(*threads):
    return ha.check_handoffs(REPO, NOW, Path("unused"), store(*threads), catalog=[])


def sev(finds):
    return {f["key"]: f["severity"] for f in finds}


class Handoffs(unittest.TestCase):
    def test_age_decides(self):
        v, metric, summary, finds = run((1, 1, "member.ai.codex", 0, []), (2, 3, "member.ai.codex", 0, []),
                                        (3, 7, "member.ai.codex", 0, []))
        self.assertEqual((v, metric), ("FAIL", 3.0))
        self.assertEqual(sev(finds), {"PASS.HANDOFFS:2": "REVIEW", "PASS.HANDOFFS:3": "FAIL"})
        self.assertIn("3 unanswered, oldest 7 day(s)", summary)

    def test_answered_relayed_and_closed_are_quiet(self):
        v, metric, _, finds = run((1, 20, "member.ai.codex", 0, [(2, "ACK")]),
                                  (2, 20, "member.ai.grok.xai", 0, [(1, "Relayed for Grok: ok")]),
                                  (3, 20, "member.ai.codex", 2, []))
        self.assertEqual((v, metric, finds), ("OK", 0.0, []))

    def test_a_reply_by_someone_else_is_not_an_answer(self):
        self.assertEqual(run((1, 8, "member.ai.codex", 0, [(3, "ACK")]))[0], "FAIL")

    def test_broadcast_never_fails(self):
        self.assertEqual(sev(run((1, 30, "all", 0, []))[3]), {"PASS.HANDOFFS:1": "REVIEW"})

    def test_unknown_member_is_raised_at_once(self):
        finds = run((1, 0.1, "member.ai.codecks", 0, []))[3]
        self.assertEqual(sev(finds), {"PASS.HANDOFFS:1": "REVIEW"})
        self.assertIn("no such member", finds[0]["text"])

    def test_unreadable_store_raises(self):
        for text in ("", store()):          # nothing printed; or a BBS with no threads at all
            with self.assertRaises(ValueError):
                ha.check_handoffs(REPO, NOW, Path("unused"), text, catalog=[])

    def test_limits_come_from_the_catalog(self):
        cat = [{"PASS_ID": ha.HANDOFFS, "ENTRY": "x unacked_review=1 bogus=2"}]
        self.assertEqual(ha.limits(ha.HANDOFFS, cat), {"unacked_review": 1.0, "unacked_fail": 7})


class Proposed(unittest.TestCase):
    @staticmethod
    def commit(day, *lines):
        return "\x1e" + day + "\n--- a/x\n+++ b/x\n@@ -1 +1 @@\n" + "\n".join(lines) + "\n"

    def row(self, pid, status, entry="(new)"):
        return OWNER_ROW.format(pid, entry, status)

    def test_date_is_the_last_time_it_became_proposed(self):
        log = (self.commit("2026-12-01", "+" + self.row("A", "proposed"), "+" + self.row("B", "proposed"),
                           "+" + self.row("C", "proposed"), "+" + self.row("D", "proposed"))
               + self.commit("2026-12-05", "-" + self.row("A", "proposed"), "+" + self.row("A", "proposed", '"(new), x"'))
               + self.commit("2026-12-06", "-" + self.row("B", "proposed"), "+" + self.row("B", "active"))
               + self.commit("2026-12-07", "-" + self.row("C", "proposed"))
               + self.commit("2026-12-08", "-" + self.row("D", "proposed"), "+" + self.row("D", "paused"))
               + self.commit("2026-12-09", "-" + self.row("D", "paused"), "+" + self.row("D", "proposed")))
        self.assertEqual(ha.proposed_since(log), {"PASS.A": dt.date(2026, 12, 1), "PASS.D": dt.date(2026, 12, 9)})

    def test_only_unbuilt_rows_past_the_limit(self):
        cat = [{"PASS_ID": p, "TITLE": "t", "STATUS": s, "ENTRY": e} for p, s, e in
               (("OLD", "proposed", "(new)"), ("YOUNG", "proposed", "(new)"), ("SUITE", "proposed", "(existing suite)"),
                ("LIVE", "active", "(new)"))]
        since = {k: dt.date(2026, 11, 26) for k in ("OLD", "SUITE", "LIVE")} | {"YOUNG": dt.date(2026, 11, 27)}
        finds = ha.stale_proposed(cat, since, dt.date(2026, 12, 26), 30)
        self.assertEqual([f["key"] for f in finds], ["PASS.WATCH:proposed:OLD"])

    def test_real_catalog_every_unbuilt_row_has_a_date(self):
        # In a year every row left "(new)" is overdue, so this lists them all: none is skipped undated.
        cat = [r for r in rp.read_catalog() if r["STATUS"] == "proposed" and r["ENTRY"] == ha.UNBUILT]
        try:
            finds = ha.check_proposed(REPO, rp.read_catalog(), dt.date.today() + dt.timedelta(days=365))
        except OSError as e:
            self.skipTest(str(e))
        self.assertEqual(len(finds), len(cat))


class Runner(unittest.TestCase):
    def test_no_git_is_reported_not_raised(self):
        with tempfile.TemporaryDirectory() as d:
            finds = rp.proposed_watch(Path(d), rp.read_catalog(), NOW)
        self.assertEqual([f["key"] for f in finds], ["PASS.WATCH:proposed:not-measured"])

    def test_email_only_when_the_catalog_row_allows_it(self):
        import types
        sent = []
        fake = types.SimpleNamespace(post_bbs=lambda *a, **k: sent.append("bbs") or "bbs: posted",
                                     send_email=lambda *a, **k: sent.append("email") or "email: sent")
        args = types.SimpleNamespace(notify_bbs=True, notify_email=True, dry_run=False, bbs_member="m", bbs_board="b")
        old = sys.modules.get("report_notify")
        sys.modules["report_notify"] = fake
        try:
            for lands, want in (("run-row+bbs", ["bbs"]), ("run-row+bbs+email", ["bbs", "email"]),
                                ("run-row+report", ["bbs", "email"])):
                sent.clear()
                rp.notify(REPO, "PASS.X", [{"TEXT": "t", "LINK": ""}], args, lands)
                self.assertEqual(sent, want, lands)
        finally:
            sys.modules.pop("report_notify", None)
            if old is not None:
                sys.modules["report_notify"] = old


if __name__ == "__main__":
    unittest.main()
