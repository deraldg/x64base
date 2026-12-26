#!/usr/bin/env python3
"""Offline tests for chess_turn.py (AIF-176). Reuses the in-memory board, fake clock and
fake client from test_hangman_turn.py. Run:  python tools/bbs/test_chess_turn.py"""
from __future__ import annotations

import io
import os
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import chess_turn as ct  # noqa: E402
from test_hangman_turn import Clock, Store, FakeClient, OWNER  # noqa: E402

WHITE, BLACK = "member.ai.codex.local", "member.ai.claude.cowork"


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        os.environ["X64BASE_BBS_STATE"] = self.tmp.name
        self.clock = Clock()
        self._t = ct.time
        ct.time = self.clock
        self.store = Store(self.clock)

    def tearDown(self):
        ct.time = self._t
        self.tmp.cleanup()

    def run_cmd(self, member, *argv):
        buf = io.StringIO()
        with redirect_stdout(buf):
            code = ct.main(list(argv) + ["--as", member, "--match", "c1"], client=FakeClient(self.store, member))
        return code, buf.getvalue()

    def start(self, **kw):
        extra = []
        for k, v in kw.items():
            extra += [f"--{k.replace('_', '-')}", str(v)]
        code, out = self.run_cmd(BLACK, "start", "--white", WHITE, *extra)
        self.assertIn("STARTED", out)

    def play(self, sans):
        out = ""
        for i, san in enumerate(sans):
            who = WHITE if i % 2 == 0 else BLACK
            self.clock.advance(30)
            code, out = self.run_cmd(who, "poll")
            self.assertEqual(code, 0, out)
            code, out = self.run_cmd(who, "move", "--san", san)
            self.assertIn("POSTED", out, out)
        return out


class Games(Base):
    def test_fools_mate_black_wins_and_both_stop(self):
        self.start()
        out = self.play(["f3", "e5", "g4", "Qh4#"])
        self.assertIn("0-1 (checkmate)", out)
        for who in (WHITE, BLACK):
            code, out = self.run_cmd(who, "poll")
            self.assertEqual(code, 20, out)
        before = self.store.calls
        self.assertEqual(self.run_cmd(WHITE, "poll")[0], 20)
        self.assertEqual(self.store.calls, before)            # no-op once done

    def test_chapters_and_move_limit_adjudication(self):
        self.start(chapter=4, maxply=10)
        out = self.play(["e4", "e5", "Nf3", "Nc6", "Bc4", "Bc5", "d3", "d6", "O-O", "Nf6"])
        self.assertIn("1/2-1/2 (move-limit-material-39-39)", out)
        threads = {p["thread"] for p in self.store.posts}
        self.assertEqual(len(threads), 3)
        for t in threads:
            self.assertLessEqual(sum(1 for p in self.store.posts if p["thread"] == t), 6)
        code, out = self.run_cmd(BLACK, "poll")
        self.assertEqual(code, 20)
        self.assertIn("chapter 3", out)

    def test_board_view(self):
        self.start()
        self.play(["e4"])
        code, out = self.run_cmd(BLACK, "poll")
        self.assertEqual(code, 0)
        self.assertIn(" 4 | . : . : P : . :", out)
        self.assertIn("legal:", out)


class Rules(Base):
    def test_illegal_move_not_posted(self):
        self.start()
        n = len(self.store.posts)
        code, out = self.run_cmd(WHITE, "move", "--san", "e5")
        self.assertEqual(code, 31)
        self.assertEqual(len(self.store.posts), n)

    def test_out_of_turn_refused(self):
        self.start()
        code, out = self.run_cmd(BLACK, "move", "--san", "e5")
        self.assertEqual(code, 30)

    def test_forfeit(self):
        self.start()
        code, out = self.run_cmd(WHITE, "forfeit")
        self.assertIn("0-1", out)
        self.assertEqual(self.run_cmd(BLACK, "poll")[0], 20)

    def test_tampered_fen_is_a_protocol_abort(self):
        self.start()
        FakeClient(self.store, WHITE).reply(1, "CHESS/1 MOVE match=c1 seq=1 ply=1 san=e4 fen=8/8/8/8/8/8/8/8_w_-_-_0_1")
        code, out = self.run_cmd(BLACK, "poll")
        self.assertEqual(code, 20)
        self.assertIn("protocol", out)

    def test_illegal_move_smuggled_onto_the_board_is_caught(self):
        self.start()
        FakeClient(self.store, WHITE).reply(1, "CHESS/1 MOVE match=c1 seq=1 ply=1 san=Ke2 fen=x")
        code, out = self.run_cmd(BLACK, "poll")
        self.assertIn("protocol", out)

    def test_false_checkmate_claim_is_caught(self):
        self.start()
        self.play(["e4"])
        FakeClient(self.store, BLACK).reply(1, "CHESS/1 END match=c1 seq=2 result=0-1 reason=checkmate")
        code, out = self.run_cmd(WHITE, "poll")
        self.assertIn("protocol", out)


class FailSafes(Base):
    def test_stale_opponent(self):
        self.start(stale=600)
        self.play(["e4"])
        self.clock.advance(601)
        code, out = self.run_cmd(WHITE, "poll")
        self.assertEqual(code, 20)
        self.assertIn("stale-opponent", out)

    def test_owner_kill_switch(self):
        self.start()
        FakeClient(self.store, OWNER).reply(1, "CHESS/1 ABORT match=c1 seq=0 reason=owner")
        for who in (WHITE, BLACK):
            self.assertEqual(self.run_cmd(who, "poll")[0], 20)

    def test_poll_budget(self):
        self.start(max_polls=3)
        for _ in range(3):
            self.assertEqual(self.run_cmd(BLACK, "poll")[0], 10)
        code, out = self.run_cmd(BLACK, "poll")
        self.assertIn("poll-limit", out)

    def test_engine_cap_ends_the_game(self):
        self.store.cap = 3
        self.start(chapter=60)
        self.play(["e4", "e5"])          # 3rd post trips the engine
        code, out = self.run_cmd(WHITE, "poll")
        self.assertEqual(code, 20, out)
        self.assertIn("engine-closed", out)

    def test_chapter_limit_cannot_exceed_engine_cap(self):
        with self.assertRaises(SystemExit):
            self.run_cmd(BLACK, "start", "--white", WHITE, "--chapter", "70")

    def test_negative_control_normal_game_not_stopped(self):
        self.start(stale=600, max_polls=50)
        self.play(["e4", "e5", "Nf3", "Nc6"])
        self.assertEqual(self.run_cmd(WHITE, "poll")[0], 0)


if __name__ == "__main__":
    unittest.main(verbosity=1)
