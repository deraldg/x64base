#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: test
# owns: tests for the BBS wake checker (relay route 6)
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/bbs/test_bbs_wake.py
# invoked_by: manual, check scripts
"""Drives bbs_wake over a fake board: no daemon, no web call, no mail."""
from __future__ import annotations

import sys
import unittest
import urllib.error
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bbs_parts as bp  # noqa: E402
import bbs_wake as w  # noqa: E402

ME, CODEX, LAB = w.MEMBER, "member.ai.codex.local", "member.ai.claude.chan_01E54hBVYg3FnjySv4ty66vo"
KEY = ("trig_test", "k")


class Board:
    def __init__(self):
        self.posts, self.error = [], None

    def add(self, thread, by, body):
        pid = 100 + len(self.posts)
        self.posts.append({"id": pid, "thread": thread or pid, "by": by, "body": body, "closed": False})
        return pid

    def read(self, thread=None, last=None):
        if self.error:
            raise self.error
        got = [p for p in self.posts if thread in (None, p["thread"])]
        return got[-last:] if last else got

    def read_messages(self, thread=None):
        return bp.join_posts(self.read(thread=thread))


class Wake(unittest.TestCase):
    def setUp(self):
        self.b, self.st, self.now = Board(), {}, 1_000_000.0
        self.fired, self.mails, self.fail, self.subj = [], [], None, set()
        self.ours = self.b.add(None, ME, "please review PR 1")
        self.step(0)

    def step(self, minutes, **kw):
        self.now += minutes * 60

        def fire(key, text):
            if self.fail:
                raise self.fail
            self.fired.append(text)
            return "session_x"

        def subjects():
            if isinstance(self.subj, Exception):
                raise self.subj
            return self.subj
        return w.run_once(self.st, self.b, ME, self.now, key=kw.pop("key", KEY), fire=fire,
                          mail=lambda s, b: self.mails.append(s) or True, subjects=subjects, **kw)

    def settle(self):
        self.step(2)
        return self.step(11)

    def test_first_run_takes_old_posts_as_read(self):
        b = Board()
        b.add(None, CODEX, "To claude.x64base: old question")
        st = {}
        for t in (0, 5000):
            w.run_once(st, b, ME, t, key=KEY, fire=lambda *a: self.fail_now(), mail=None)
        self.assertEqual(st["pending"], {})

    def fail_now(self):
        self.fail("woke for an old post")

    def test_reply_in_our_thread_wakes_once_with_numbers_only(self):
        p = self.b.add(self.ours, CODEX, "Done. The secret word is plover.")
        self.settle()
        self.step(30)
        self.assertEqual(self.fired, [f"Waiting posts: post {p} in thread {self.ours}"])

    def test_the_post_nobody_saw_on_2026_12_28(self):
        t = self.b.add(None, CODEX, "[part 1/2] To claude.x64base: IMPORTSQL now uses 161 new message")
        self.b.add(t, CODEX, f"[part 2/2 of {t}] IDs. Please review wording.")
        self.settle()
        self.assertEqual(len(self.fired), 1)

    def test_burst_is_one_wake(self):
        for i in range(5):
            self.b.add(self.ours, CODEX, f"question {i}?")
            self.step(1)
        self.step(11)
        self.assertEqual(len(self.fired), 1)

    def test_answered_in_time_does_not_wake(self):
        self.b.add(self.ours, CODEX, "Which file?")
        self.step(2)
        self.b.add(self.ours, ME, "src/x.cpp")
        self.step(11)
        self.assertEqual(self.fired, [])

    def test_ignored(self):
        self.b.add(self.ours, CODEX, "ACK #100.")
        self.b.add(self.ours, "member.svc.passes", "Check-X: 1 fail, claude")
        self.b.add(self.ours, CODEX, "To member.ai.grok.xai: your turn, after Claude.")
        self.b.add(self.ours, "system", "closed, claude")
        self.b.add(None, CODEX, "FINDING 1/3 | connect the phone")
        self.b.add(None, CODEX, f"question for {LAB}")
        self.settle()
        self.assertEqual(self.fired, [])

    def test_ack_with_a_question_wakes(self):
        self.b.add(self.ours, CODEX, "ACK. Which branch?")
        self.settle()
        self.assertEqual(len(self.fired), 1)

    def test_handoff_known_only_by_subject(self):
        t = self.b.add(None, LAB, "Detail in the lane doc.")
        self.subj = {t}
        self.settle()
        self.assertEqual(len(self.fired), 1)

    def test_subjects_unreadable_counts_as_waiting(self):
        self.b.add(None, LAB, "Detail in the lane doc.")
        self.subj = RuntimeError("engine")
        self.settle()
        self.assertEqual(len(self.fired), 1)

    def test_busy_day_slows_down_but_never_leaves_a_post(self):
        for _ in range(w.FULL_WAKES):
            self.b.add(self.ours, CODEX, "more?")
            self.settle()
        self.assertEqual((len(self.fired), self.mails), (w.FULL_WAKES, []))
        p = self.b.add(self.ours, CODEX, "one more?")
        self.settle()
        self.assertEqual((len(self.fired), len(self.mails)), (w.FULL_WAKES, 1))
        self.step(50)                                       # an hour after the last wake
        self.assertEqual(len(self.fired), w.FULL_WAKES + 1)
        self.assertIn(f"post {p} ", self.fired[-1])

    def test_two_ais_answering_each_other_stay_bounded(self):
        for _ in range(24 * 60 // 13):                      # a new post every 13 minutes for a day
            self.b.add(self.ours, CODEX, "and now?")
            self.settle()
        self.assertGreater(len(self.fired), w.FULL_WAKES)
        self.assertLessEqual(len(self.fired), w.FULL_WAKES + 24)

    def test_failed_call_retries_and_mails_once(self):
        self.fail = urllib.error.HTTPError("u", 401, "no", None, None)
        self.b.add(self.ours, CODEX, "hello?")
        self.settle()
        for _ in range(4):
            self.assertEqual(self.step(2), 4)
        self.assertEqual(len(self.mails), 1)
        self.fail = None
        self.assertEqual(self.step(2), 0)
        self.assertEqual(len(self.fired), 1)

    def test_bbs_down_and_login_refused(self):
        self.b.error = ConnectionRefusedError()
        self.assertEqual(self.step(2), 4)
        self.assertEqual(self.mails, [])
        self.step(31)
        self.assertEqual(len(self.mails), 1)
        self.b.error = PermissionError("AUTH refused")
        self.step(2)
        self.b.error = AssertionError("must not log in again within the hour")
        self.assertEqual(self.step(30), 4)

    def test_restored_board_starts_over(self):
        self.b.posts = self.b.posts[:0]
        self.b.add(None, CODEX, "To claude.x64base: x")
        self.st["seen"] = 9999
        self.settle()
        self.assertEqual(self.fired, [])

    def test_no_key_and_dry_run(self):
        self.b.add(self.ours, CODEX, "hello?")
        self.step(2)
        self.assertEqual(self.step(11, key=None), 2)
        self.assertEqual(self.step(1, dry=True), 0)
        self.assertEqual(self.fired, [])


if __name__ == "__main__":
    unittest.main()
