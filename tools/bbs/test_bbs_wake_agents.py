#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: test
# owns: tests for pinging Grok and Codex from the BBS wake checker (relay route 6)
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/bbs/test_bbs_wake_agents.py
# invoked_by: manual, check scripts
"""Drives bbs_wake_agents over a fake board: no daemon, no web call, no Codex, no mail."""
from __future__ import annotations

import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bbs_wake as w  # noqa: E402
import bbs_wake_agents as g  # noqa: E402
import handoff_status as hs  # noqa: E402
from test_bbs_wake import Board  # noqa: E402

ME, GROK, CODEX, OWNER = w.MEMBER, "member.ai.grok.xai", "member.ai.codex.local", "member.derald"


class Agents(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.sd, self.b, self.top, self.now = Path(tmp.name), Board(), {}, 1_000_000.0
        self.to, self.sent, self.mails, self.error, self.live = {}, [], [], None, {"grok", "codex"}
        self.b.add(None, ME, "To Grok and Codex: an old post")
        self.step(0)

    def step(self, minutes, **kw):
        self.now += minutes * 60

        def ping(name):
            def call(pending, client):
                if self.error:
                    raise self.error
                self.sent.append((name, sorted(int(k) for k in pending)))
                return "ok"
            return call
        g.step(self.top, self.b, self.sd, self.now, subjects=lambda: self.to,
               alert=lambda *a: self.mails.append(a), on=lambda a, sd: a.name in self.live,
               ping={"grok": ping("grok"), "codex": ping("codex")}, **kw)

    def settle(self):
        self.step(2)
        self.step(11)

    def test_to_grok_pings_grok_once(self):
        p = self.b.add(None, ME, "To Grok: which head is final?")
        self.settle()
        self.step(60)
        self.assertEqual(self.sent, [("grok", [p])])

    def test_who_is_addressed(self):
        for body, want in (("To Codex, please look", ["codex"]), ("To Grok and Codex: both", ["grok", "codex"]),
                           ("To member.ai.grok.xai: x", ["grok"]), ("To member.ai.codex: x", ["codex"]),
                           ("To Derald: Grok is done", []),
                           ("To finish Grok's lane we need x", []), ("REVIEW for Grok (member.ai.grok.xai)", []),
                           ("to codex.local: x", [])):
            self.assertEqual([a.name for a in g.AGENTS if g.opens_to(body, a)], want, body)

    def test_handoff_subject_and_broadcast(self):
        one, everyone = self.b.add(None, ME, "Detail in the doc."), self.b.add(None, ME, "For all of you.")
        self.to = {one: CODEX, everyone: hs.ANY}
        self.settle()
        self.assertEqual(self.sent, [("codex", [one])])

    def test_owner_pings_and_other_ais_never_do(self):
        self.b.add(None, GROK, "To Codex: your turn")
        self.b.add(None, CODEX, "To Grok: no, yours")
        self.b.add(None, "member.svc.passes", "To Grok: 1 fail")
        self.b.add(None, "member.ai.claudette", "To Grok: hi")
        p = self.b.add(None, OWNER, "To Grok: hello")
        self.settle()
        self.assertEqual(self.sent, [("grok", [p])])

    def test_answered_in_time_is_not_pinged(self):
        t = self.b.add(None, ME, "To Grok: ready?")
        self.step(2)
        self.b.add(t, GROK, "Yes.")
        self.step(11)
        self.assertEqual(self.sent, [])

    def test_daily_limits_hold_and_nothing_is_lost(self):
        ids = []
        for _ in range(8):
            ids.append(self.b.add(None, ME, "To Grok and Codex: next"))
            self.settle()
        self.assertEqual([n for n, _ in self.sent].count("grok"), 4)
        self.assertEqual([n for n, _ in self.sent].count("codex"), 2)
        self.step(24 * 60)
        self.assertEqual(self.sent[-2:], [("grok", ids[4:]), ("codex", ids[2:])])

    def test_failure_counts_waits_an_hour_and_mails(self):
        self.error = RuntimeError("https://secret.example/key")
        self.b.add(None, ME, "To Grok: x")
        self.settle()
        for _ in range(10):
            self.step(2)
        self.assertEqual(self.top["agents"]["grok"]["fails"], 1)
        self.step(61)
        self.step(61)
        self.assertEqual(len(self.mails), 1)
        self.assertNotIn("secret", str(self.mails))
        self.error = None
        self.step(61)
        self.assertEqual(len(self.sent), 1)

    def test_attempt_is_saved_before_the_ping(self):
        self.b.add(None, ME, "To Codex: x")
        self.step(2)
        counted = []
        self.step(11, save=lambda: counted.append((len(self.top["agents"]["codex"]["pings"]), len(self.sent))))
        self.assertEqual(counted, [(1, 0)])

    def test_off_forgets_and_pause_keeps(self):
        self.live = {"grok"}
        (self.sd / "PAUSE_GROK").touch()
        p = self.b.add(None, ME, "To Grok and Codex: x")
        self.settle()
        self.assertEqual(self.sent, [])
        (self.sd / "PAUSE_GROK").unlink()
        self.live = {"grok", "codex"}
        self.settle()
        self.assertEqual(self.sent, [("grok", [p])])

    def test_dry_run_pings_nobody(self):
        self.b.add(None, ME, "To Grok: x")
        self.step(2)
        self.step(11, dry=True)
        self.assertEqual(self.sent, [])


class Codex(unittest.TestCase):
    def test_run_and_post(self):
        b, posted = Board(), []
        one, two = b.add(None, ME, "To Codex: 2 + 2?"), b.add(None, ME, "To Codex: please build it")

        class Poster:
            def reply_message(self, parent, text):
                posted.append((parent, text))

        def run(prompt):
            self.assertIn("### 2a.", prompt)
            self.assertIn("2 + 2?", prompt)
            return f"#{one}: Four.\n#{two}: noted\n#9999: not asked", {"input_tokens": 5}
        got = g.ping_codex({str(one): {"thread": one}, str(two): {"thread": two}}, b, run=run, poster=Poster())
        self.assertEqual(posted, [(one, f"ACK #{one} {hs.AUTO_ACK}. Four."), (two, f"ACK #{two} {hs.AUTO_ACK}.")])
        self.assertIn("input_tokens", got)

    def test_plain_note_does_not_wake_claude(self):
        b = Board()
        t = b.add(None, ME, "To Codex: x")
        b.add(t, CODEX, f"ACK #{t} {hs.AUTO_ACK}.")
        thread = b.read_messages(thread=t)
        self.assertFalse(w.waits_on_us(thread[-1], thread, ME))

    def test_a_hanging_run_is_stopped_with_its_children(self):
        with tempfile.TemporaryDirectory() as d:
            nt = sys.platform == "win32"
            exe = Path(d) / ("codex.cmd" if nt else "codex")
            exe.write_text("@ping -n 30 127.0.0.1\n" if nt else "#!/bin/sh\nsleep 30 &\nwait\n")
            exe.chmod(0o755)
            t0 = time.time()
            with self.assertRaises(subprocess.TimeoutExpired):
                g.run_tree([str(exe)], "x", 1)
            self.assertLess(time.time() - t0, 10)

    def test_a_short_automatic_answer_wakes_claude(self):
        b = Board()                                         # board #2557 and #2558, 2026-12-30: "42" woke nobody
        t = b.add(None, ME, "To Codex: what is 17 plus 25?")
        b.add(t, CODEX, f"ACK #{t} {hs.AUTO_ACK}. 42")
        thread = b.read_messages(thread=t)
        self.assertTrue(w.waits_on_us(thread[-1], thread, ME))

    def test_usage(self):
        self.assertEqual(g.usage_of('x\n{"type":"turn.completed","usage":{"input_tokens":7,"output_tokens":2}}\n'),
                         {"input_tokens": 7, "output_tokens": 2})

    def test_automatic_reply_leaves_the_handoff_open(self):
        def state(reply):
            got = {"members": [["1", ME], ["2", CODEX]], "boards": [["1", "board.worklog"]],
                   "threads": [["5", "1", "1", "1000", "1", f"HANDOFF X -> {CODEX}"]],
                   "posts": [["5", "5", "1", "0", "1000", "do it"], ["6", "5", "2", "1", "1001", reply]]}
            return hs.build(got, 24, "board.worklog", 2000)[0]["STATE"]
        self.assertEqual(state(f"ACK #5 {hs.AUTO_ACK}."), "OPEN")
        self.assertEqual(state("ACK #5"), "ACKED")


if __name__ == "__main__":
    unittest.main()
