#!/usr/bin/env python3
"""Offline tests for hangman_turn.py (AIF-176): an in-memory board that behaves like
the BBS store (authorship from the authenticated member, closed threads refuse
replies, an engine exchange cap) and a fake clock. No daemon, no tokens.

Run:  python tools/bbs/test_hangman_turn.py
"""
from __future__ import annotations

import io
import os
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import hangman_turn as ht  # noqa: E402

HOST, GUESSER, OWNER = "member.ai.claude.cowork", "member.ai.codex.local", "member.derald"


class Clock:
    def __init__(self):
        self.now = 1_800_000_000.0

    def time(self):
        return self.now

    def advance(self, s):
        self.now += s


class Store:
    def __init__(self, clock, engine_cap=64):
        self.clock, self.cap = clock, engine_cap
        self.posts, self.closed, self.opener = [], set(), {}
        self.down = False
        self.calls = 0

    def _check(self):
        self.calls += 1
        if self.down:
            raise ConnectionRefusedError("daemon down")


class FakeClient:
    def __init__(self, store: Store, member: str):
        self.s, self.member = store, member

    def read(self, thread=None):
        self.s._check()
        return [dict(p, closed=p["thread"] in self.s.closed) for p in self.s.posts
                if thread is None or p["thread"] == thread]

    def post(self, subject, body):
        self.s._check()
        assert len(body) <= 240, f"body over the SYSPOST width: {len(body)}"
        pid = len(self.s.posts) + 1
        self.s.posts.append({"id": pid, "thread": pid, "at": int(self.s.clock.now), "by": self.member, "body": body})
        self.s.opener[pid] = self.member
        return pid

    def reply(self, parent, body):
        self.s._check()
        assert len(body) <= 240, f"body over the SYSPOST width: {len(body)}"
        tid = next(p["thread"] for p in self.s.posts if p["id"] == parent)
        if tid in self.s.closed:
            raise RuntimeError(f"ERR bbs: thread {tid} is closed")
        n = sum(1 for p in self.s.posts if p["thread"] == tid)
        if n >= self.s.cap:
            raise RuntimeError(f"ERR bbs: thread {tid} reached its exchange cap ({self.s.cap}); closed")
        pid = len(self.s.posts) + 1
        self.s.posts.append({"id": pid, "thread": tid, "at": int(self.s.clock.now), "by": self.member, "body": body})
        if n + 1 >= self.s.cap:
            self.s.posts.append({"id": pid + 1, "thread": tid, "at": int(self.s.clock.now), "by": "system",
                                 "body": "[exchange guard] closed"})
            self.s.closed.add(tid)
        return pid

    def close(self, thread):
        self.s._check()
        if self.member not in (self.s.opener.get(thread), OWNER):
            raise RuntimeError("ERR CLOSE is for the thread's opener or the owner")
        self.s.closed.add(thread)


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        os.environ["X64BASE_BBS_STATE"] = self.tmp.name
        self.clock = Clock()
        self._real_time = ht.time
        ht.time = self.clock
        self.store = Store(self.clock)

    def tearDown(self):
        ht.time = self._real_time
        self.tmp.cleanup()

    def run_cmd(self, member, *argv):
        buf = io.StringIO()
        with redirect_stdout(buf):
            code = ht.main(list(argv) + ["--as", member, "--match", "m1"], client=FakeClient(self.store, member))
        return code, buf.getvalue()

    def start(self, word="DATABASE", **kw):
        extra = []
        for k, v in kw.items():
            extra += [f"--{k.replace('_', '-')}", str(v)]
        code, out = self.run_cmd(HOST, "start", "--guesser", GUESSER, "--word", word, *extra)
        self.assertIn("STARTED", out)

    def turn(self, letter=None, solve=None):
        self.clock.advance(60)
        code, out = self.run_cmd(GUESSER, "poll")
        self.assertEqual(code, 0, out)
        args = ["--letter", letter] if letter else ["--solve", solve]
        self.run_cmd(GUESSER, "guess", *args)
        self.clock.advance(60)
        code, out = self.run_cmd(HOST, "poll")
        self.assertEqual(code, 0, out)
        return self.run_cmd(HOST, "score")[1]


class GameTests(Base):
    def test_won_game_both_players_stop_and_commitment_verifies(self):
        self.start()
        self.turn("E"); self.turn("A"); self.turn("C")
        out = self.turn(solve="DATABASE")
        self.assertIn("match over: won", out)
        code, out = self.run_cmd(GUESSER, "poll")
        self.assertEqual(code, 20)
        self.assertIn("VERIFIED", out)
        self.assertIn("D A T A B A S E", out)
        code, _ = self.run_cmd(HOST, "poll")
        self.assertEqual(code, 20)
        # After OVER, a lingering schedule is a no-op: STOPPED without touching the BBS.
        before = self.store.calls
        code, out = self.run_cmd(GUESSER, "poll")
        self.assertEqual((code, self.store.calls), (20, before))
        self.assertIn("STOPPED", out)

    def test_gallows_drawn_and_lost_after_six_misses(self):
        self.start(word="CAT")
        for letter in "QWXYZJ":
            out = self.turn(letter)
        self.assertIn("match over: lost", out)
        self.assertIn(" / \\  |", out)
        self.assertEqual(self.run_cmd(GUESSER, "poll")[0], 20)

    def test_match_cap_closes_with_closed_guard(self):
        self.start(word="QUIZ", cap=2)
        self.turn("E")
        out = self.turn("A")
        self.assertIn("closed-guard", out)

    def test_out_of_turn_and_repeat_guesses_refused(self):
        self.start()
        code, out = self.run_cmd(HOST, "poll")
        self.assertEqual(code, 10)                   # host waits for the guesser
        code, out = self.run_cmd(HOST, "guess", "--letter", "E")
        self.assertIn("REFUSED", out)
        self.run_cmd(GUESSER, "guess", "--letter", "E")
        code, out = self.run_cmd(GUESSER, "guess", "--letter", "A")
        self.assertIn("REFUSED", out)                # cannot move twice
        self.run_cmd(HOST, "score")
        code, out = self.run_cmd(GUESSER, "guess", "--letter", "E")
        self.assertIn("already tried", out)


class FailSafeTests(Base):
    def test_stale_opponent_aborts(self):
        self.start(stale=600)
        self.run_cmd(GUESSER, "poll")
        self.run_cmd(GUESSER, "guess", "--letter", "E")
        self.clock.advance(601)                      # host never scores
        code, out = self.run_cmd(GUESSER, "poll")
        self.assertEqual(code, 20)
        self.assertIn("stale-opponent", out)
        self.assertEqual(self.run_cmd(HOST, "poll")[0], 20)

    def test_poll_limit_aborts(self):
        self.start(max_polls=3)
        for _ in range(3):
            self.assertEqual(self.run_cmd(HOST, "poll")[0], 10)
        code, out = self.run_cmd(HOST, "poll")
        self.assertEqual(code, 20)
        self.assertIn("poll-limit", out)

    def test_deadline_aborts(self):
        self.start(hours=1)
        self.clock.advance(3601)
        code, out = self.run_cmd(GUESSER, "poll")
        self.assertIn("deadline", out)
        self.assertEqual(code, 20)

    def test_owner_abort_is_a_kill_switch(self):
        self.start()
        FakeClient(self.store, OWNER).reply(1, "HANGMAN/1 ABORT match=m1 seq=99 reason=owner")
        for who in (HOST, GUESSER):
            code, out = self.run_cmd(who, "poll")
            self.assertEqual(code, 20, out)
            self.assertIn("aborted", out)

    def test_stranger_post_is_a_protocol_abort(self):
        self.start()
        FakeClient(self.store, "member.ai.grok.xai").reply(1, "HANGMAN/1 GUESS match=m1 seq=1 letter=E")
        code, out = self.run_cmd(GUESSER, "poll")
        self.assertEqual(code, 20)
        self.assertIn("protocol", out)
        self.assertTrue(any("ABORT" in p["body"] for p in self.store.posts))

    def test_engine_cap_ends_the_match_even_if_the_script_would_continue(self):
        self.store.cap = 4                           # START + 3 posts
        self.start(cap=40)
        self.turn("E")                               # GUESS + SCORE -> 3 posts
        self.run_cmd(GUESSER, "poll")
        code, out = self.run_cmd(GUESSER, "guess", "--letter", "A")  # 4th post trips the engine
        code, out = self.run_cmd(HOST, "poll")
        self.assertEqual(code, 20, out)
        self.assertIn("engine-closed", out)

    def test_dead_daemon_cannot_keep_a_schedule_alive(self):
        self.start(max_polls=5)
        self.run_cmd(GUESSER, "poll")                # remembers limits
        self.store.down = True
        codes = [self.run_cmd(GUESSER, "poll")[0] for _ in range(6)]
        self.assertEqual(codes[:4], [10, 10, 10, 10])
        self.assertEqual(codes[-1], 20)

    def test_negative_control_live_match_is_not_stopped_early(self):
        # A guard that fires too early would end this; it must not.
        self.start(stale=600, max_polls=10)
        for _ in range(5):
            self.clock.advance(100)
            self.assertIn(self.run_cmd(HOST, "poll")[0], (10,))
        self.assertEqual(self.run_cmd(GUESSER, "poll")[0], 0)


class LengthTests(Base):
    def test_worst_case_posts_fit_the_body_field(self):
        # longest match id, longest word, long member keys, a full guessed list
        buf = io.StringIO()
        with redirect_stdout(buf):
            ht.main(["start", "--as", HOST, "--match", "x" * 24, "--guesser", GUESSER, "--word",
                     "ABCDEFGHIJKLMNOPQRST", "--cap", "99", "--stale", "99999", "--max-polls", "999"],
                    client=FakeClient(self.store, HOST))
        start = self.store.posts[0]["body"]
        self.assertLessEqual(len(start), 240, start)
        self.assertLessEqual(len(ht.fmt("SCORE", "x" * 24, 99, guess="ABCDEFGHIJKLMNOPQRST", result="WRONGSOLVE",
                                        pattern="_" * 20, guessed="ABCDEFGHIJKLMNOPQRSTUVWXYZ", wrong=6,
                                        exchanges=99)), 240)


class WireTests(unittest.TestCase):
    def test_parse_wire_post(self):
        p = ht.parse_wire_post("#12 thr=11 at=1764540000 by=member.x [closed] HANGMAN/1 GUESS match=a seq=1 letter=E")
        self.assertEqual((p["id"], p["thread"], p["by"], p["closed"]), (12, 11, "member.x", True))
        self.assertTrue(p["body"].startswith("HANGMAN/1"))

    def test_old_daemon_lines_are_rejected(self):
        self.assertIsNone(ht.parse_wire_post("#3 hello from an old daemon"))


if __name__ == "__main__":
    unittest.main(verbosity=1)
