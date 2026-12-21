#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: test
# owns: tests for the web-AI drop folder watcher (relay route 3)
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/bbs/test_ai_relay_watch.py
# invoked_by: manual, check scripts
"""Drives ai_relay_watch over a scratch drop folder, state folder and repo root with a
fake BBS client (no daemon needed). Covers: setup, a new-thread post, a reply by
file name, settle wait, refusal of empty and badly named files, daemon-down retry
without filing twice, a re-saved duplicate, PAUSE, the owner refused as poster,
and UTF-16 input."""
from __future__ import annotations

import os
import sys
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import ai_relay_watch as arw  # noqa: E402


class FakeClient:
    calls: list = []
    down = False

    def __init__(self, member, token, board=None, **kw):
        self.member = member

    def post(self, subject, body):
        if FakeClient.down:
            raise ConnectionRefusedError("daemon down")
        FakeClient.calls.append(("post", self.member, subject, body))
        return 900 + len(FakeClient.calls)

    def reply(self, parent, body):
        FakeClient.calls.append(("reply", self.member, parent, body))
        return 900 + len(FakeClient.calls)


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = Path(self.tmp.name)
        self.drop, self.state, self.root, self.bbs = t / "drop", t / "state", t / "repo", t / "bbs"
        self.root.mkdir()
        (self.bbs / "tokens").mkdir(parents=True)
        (self.bbs / "tokens" / "member.svc.passes.token").write_text("tok", encoding="utf-8")
        self.env = {"X64BASE_AI_RELAY_DROP": str(self.drop), "X64BASE_AI_RELAY_STATE": str(self.state),
                    "X64BASE_BBS_STATE": str(self.bbs)}
        self.old = {k: os.environ.get(k) for k in self.env}
        os.environ.update(self.env)
        FakeClient.calls, FakeClient.down = [], False
        self.assertEqual(arw.main(["setup"]), 0)

    def tearDown(self):
        for k, v in self.old.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
        self.tmp.cleanup()

    def drop_file(self, alias, name, text, age=60, raw=None):
        p = self.drop / alias / name
        p.write_bytes(raw if raw is not None else text.encode("utf-8"))
        old = time.time() - age
        os.utime(p, (old, old))
        return p

    def run_watch(self, *extra):
        args = arw.argparse.Namespace(dry_run=False, no_bbs=False, member="member.svc.passes",
                                      relayer="member.derald", settle=20)
        for e in extra:
            setattr(args, *e)
        return arw.cmd_run(self.root, args, client_factory=FakeClient)

    def filed(self):
        return sorted((self.root / "dottalkpp/data/tmp/ai-relay").rglob("*.md"))


class Tests(Base):
    def test_setup_makes_folders(self):
        for a in arw.ALIASES:
            for sub in ("done", "failed", "outbox"):
                self.assertTrue((self.drop / a / sub).is_dir())
        self.assertTrue((self.drop / "README.txt").is_file())

    def test_new_thread_post(self):
        self.drop_file("chatgpt", "Review of R4.txt", "ChatGPT says yes.\n")
        self.assertEqual(self.run_watch(), 0)
        f = self.filed()
        self.assertEqual(len(f), 1)
        self.assertTrue(f[0].name.endswith("_review-of-r4.md"))
        body = f[0].read_text(encoding="utf-8")
        self.assertIn("member   : member.ai.chatgpt.openai", body)
        self.assertTrue(body.endswith("ChatGPT says yes.\n"))
        kind, member, subj, text = FakeClient.calls[0]
        self.assertEqual((kind, member), ("post", "member.svc.passes"))
        self.assertEqual(subj, "OUTSIDE member.ai.chatgpt.openai review-of-r4")
        self.assertIn("relayed by member.derald", text)
        self.assertEqual(list((self.drop / "chatgpt").glob("*.txt")), [])
        self.assertEqual(len(list((self.drop / "chatgpt" / "done").iterdir())), 1)

    def test_reply_by_name(self):
        self.drop_file("grok", "t543-ack.md", "ACK from Grok")
        self.assertEqual(self.run_watch(), 0)
        self.assertEqual(FakeClient.calls[0][:3], ("reply", "member.svc.passes", 543))

    def test_settle_wait(self):
        self.drop_file("gemini", "fresh.txt", "still typing", age=0)
        self.assertEqual(self.run_watch(), 0)
        self.assertEqual(FakeClient.calls, [])
        self.assertTrue((self.drop / "gemini" / "fresh.txt").exists())

    def test_refusals(self):
        self.drop_file("copilot", "empty.txt", "   \n")
        self.drop_file("copilot", "!!!.txt", "text")
        self.assertEqual(self.run_watch(), 3)
        why = sorted((self.drop / "copilot" / "failed").glob("*.why.txt"))
        self.assertEqual(len(why), 2)
        self.assertEqual(FakeClient.calls, [])
        self.assertEqual(self.filed(), [])

    def test_daemon_down_retries_without_refiling(self):
        self.drop_file("chatgpt", "retry.txt", "answer")
        FakeClient.down = True
        self.assertEqual(self.run_watch(), 4)
        self.assertEqual(len(self.filed()), 1)
        self.assertTrue((self.drop / "chatgpt" / "retry.txt").exists())
        FakeClient.down = False
        self.assertEqual(self.run_watch(), 0)
        self.assertEqual(len(self.filed()), 1)
        self.assertEqual(len(FakeClient.calls), 1)

    def test_resaved_duplicate_not_reposted(self):
        self.drop_file("chatgpt", "dup.txt", "same answer")
        self.run_watch()
        self.drop_file("chatgpt", "dup.txt", "same answer")
        self.assertEqual(self.run_watch(), 0)
        self.assertEqual(len(FakeClient.calls), 1)
        self.assertEqual(len(self.filed()), 1)

    def test_pause(self):
        self.state.mkdir(parents=True, exist_ok=True)
        (self.state / "PAUSE").write_text("", encoding="utf-8")
        self.drop_file("chatgpt", "paused.txt", "x")
        self.assertEqual(self.run_watch(), 0)
        self.assertEqual(FakeClient.calls, [])

    def test_owner_refused_as_poster(self):
        self.assertEqual(arw.main(["run", "--member", "member.derald"]), 2)

    def test_utf16_and_no_token(self):
        (self.bbs / "tokens" / "member.svc.passes.token").unlink()
        self.drop_file("grok", "wide.txt", "", raw="Grok \u2014 wide".encode("utf-16"))
        self.assertEqual(self.run_watch(), 0)
        f = self.filed()
        self.assertIn("Grok \u2014 wide", f[0].read_text(encoding="utf-8"))
        self.assertEqual(FakeClient.calls, [])   # SKIPPED, still moved to done
        self.assertEqual(len(list((self.drop / "grok" / "done").iterdir())), 1)


if __name__ == "__main__":
    unittest.main()
