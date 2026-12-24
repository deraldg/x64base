#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: test
# owns: tests for split BBS messages: bbs_parts, the bbs_wire message calls, bbs_cli, the MCP tools, handoff_status
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/bbs/test_bbs_parts.py
# invoked_by: manual, check scripts
"""The client half runs against the fake dottalk_bbsd of test_x64base_mcp.py, which
speaks the real wire format. Its bodies are checked against the real 240-byte limit."""
from __future__ import annotations

import io
import os
import random
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "ai_plugins" / "mcp_server"))
import bbs_cli  # noqa: E402
import bbs_parts as bp  # noqa: E402
import bbs_wire as bw  # noqa: E402
import handoff_status as hs  # noqa: E402
import test_x64base_mcp as tm  # noqa: E402

GROK = "member.ai.grok.xai"
LONG = " ".join(f"word{i}" for i in range(110))      # 4 parts


def stored(text: str, first_id: int, by: str = GROK, step: int = 1) -> list[dict]:
    chunks = bp.split_text(text, bw.BODY_MAX)
    n = len(chunks)
    return [{"id": first_id + (i - 1) * step, "thread": 1, "at": 1, "by": by,
             "body": bp.label(i, n, first_id) + c} for i, c in enumerate(chunks, 1)]


class PartsTests(unittest.TestCase):
    def test_short_text_is_one_plain_post(self):
        self.assertEqual(bp.split_text("ACK", 240), ["ACK"])
        self.assertEqual(bp.split_text("x" * 240, 240), ["x" * 240])

    def test_round_trip_and_limit(self):
        text = LONG + " caf\u00e9 https://x64base.com/docs member.ai.codex.local"
        posts = stored(text, 1024)
        self.assertGreater(len(posts), 1)
        self.assertTrue(all(len(p["body"].encode()) <= 240 for p in posts))
        self.assertFalse(any("#" in p["body"] for p in posts))      # OI-052
        (m,) = bp.join_posts(posts)
        self.assertEqual((m["body"], m["id"], m["missing"]), (text, 1024, []))

    def test_largest_ids_still_fit(self):
        for p in stored(LONG, 10 ** bp.ID_WIDTH - 1):
            self.assertLessEqual(len(p["body"].encode()), 240)

    def test_line_breaks_are_kept_as_bars(self):
        self.assertEqual(bp.split_text("a  b\n\n  c\n", 240), ["a b | c"])

    def test_word_longer_than_a_part(self):
        chunks = bp.split_text("\u00e9" * 300, 240)
        self.assertEqual("".join(chunks), "\u00e9" * 300)

    def test_too_many_parts_refused(self):
        with self.assertRaises(ValueError) as e:
            bp.split_text("word " * 2000, 240)
        self.assertIn("pointer", str(e.exception))
        with self.assertRaises(ValueError):
            bp.split_text(" \n ", 240)

    def test_missing_part_is_named(self):
        posts = stored(LONG, 1024)
        del posts[2]
        (m,) = bp.join_posts(posts)
        self.assertEqual(m["missing"], [3])
        self.assertIn("[MISSING part 3 of 4]", m["body"])
        self.assertEqual(bp.parts_note(m), " [3 of 4 parts, MISSING 3]")

    def test_missing_first_part(self):
        (m,) = bp.join_posts(stored(LONG, 1024)[1:])
        self.assertEqual((m["id"], m["missing"]), (1024, [1]))

    def test_first_copy_of_a_repeat_wins(self):
        posts = stored(LONG, 1024)
        posts.append(dict(posts[1], id=2000, body=bp.label(2, 4, 1024) + "other"))
        (m,) = bp.join_posts(posts)
        self.assertEqual(m["body"], LONG)

    def test_two_messages_one_member_interleaved_and_shuffled(self):
        a, b = LONG, LONG.replace("word", "term")
        posts = stored(a, 1000, step=2) + stored(b, 1001, step=2)
        random.Random(7).shuffle(posts)
        self.assertEqual({m["id"]: m["body"] for m in bp.join_posts(posts)}, {1000: a, 1001: b})

    def test_another_member_cannot_add_a_part(self):
        posts = stored(LONG, 1024)
        posts[1]["by"] = "member.ai.codex.local"
        got = {m["by"]: m for m in bp.join_posts(posts)}
        self.assertEqual(got[GROK]["missing"], [2])

    def test_old_counts_and_findings_are_untouched(self):
        posts = [{"id": i, "by": GROK, "body": b} for i, b in enumerate(
            ["1/2 a", "[2/24] b", "FINDING 1/5 | DQ-1 | c", "[part 2/3] no id", "[part 1/3 of 9] id on part 1",
             "[part 4/3 of 9] past the end", "[part 1/1] single"])]
        self.assertEqual(bp.join_posts(posts), posts)


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        state = Path(self.tmp.name)
        (state / "tokens").mkdir()
        (state / "tokens" / f"{GROK}.token").write_text("tok", encoding="utf-8")
        old = dict(os.environ)
        self.addCleanup(lambda: (os.environ.clear(), os.environ.update(old)))
        for k in ("X64BASE_BBS_TOKEN", "X64BASE_BBS_MEMBER", "X64BASE_BBS_SOCKS5"):
            os.environ.pop(k, None)
        os.environ["X64BASE_BBS_STATE"] = str(state)
        self.d = tm.FakeDaemon({GROK: "tok"})
        self.addCleanup(self.d.stop)
        self.c = bw.client_for(GROK, host="127.0.0.1", port=self.d.port)

    def fail_on_part(self, k: int):
        """The daemon refuses part k once, as it does when the exchange guard closes a thread."""
        do = self.d._do
        state = {"armed": True}

        def wrapped(line, who):
            if state["armed"] and f"[part {k}/" in line:
                state["armed"] = False
                return ["ERR bbs: thread 1 is closed"]
            return do(line, who)
        self.d._do = wrapped


class WireTests(Base):
    def test_reply_and_read_back(self):
        ids = self.c.reply_message(1, LONG)
        self.assertEqual(ids, [2, 3, 4, 5])
        self.assertEqual({p["thread"] for p in self.d.posts}, {1})
        got = self.c.read_messages(last=10)
        self.assertEqual([(m["id"], m["body"]) for m in got][-1], (2, LONG))
        self.assertEqual(len(self.c.read(last=10)), 5)      # the stored posts are still there

    def test_new_thread_holds_every_part(self):
        ids = self.c.post_message("subj", LONG)
        self.assertEqual({p["thread"] for p in self.d.posts if p["id"] in ids}, {ids[0]})

    def test_short_message_has_no_label(self):
        self.c.reply_message(1, "ACK")
        self.assertEqual(self.d.posts[-1]["body"], "ACK")

    def test_window_cut_is_completed_from_the_thread(self):
        self.c.reply_message(1, LONG)
        (m,) = self.c.read_messages(last=2)
        self.assertEqual((m["body"], m["missing"]), (LONG, []))

    def test_partial_send_then_resume(self):
        self.fail_on_part(3)
        with self.assertRaises(bw.PartialSend) as e:
            self.c.reply_message(1, LONG)
        self.assertEqual((e.exception.msg_id, e.exception.next_part), (2, 3))
        self.assertIn("is closed", str(e.exception))
        self.assertEqual(self.c.read_messages(last=10)[-1]["missing"], [3, 4])
        self.c.resume_message(2, LONG, 3)
        self.assertEqual(self.c.read_messages(last=10)[-1]["body"], LONG)

    def test_refused_first_part_is_the_daemons_error(self):
        self.fail_on_part(1)
        with self.assertRaises(bw.BbsError) as e:
            self.c.reply_message(1, LONG)
        self.assertNotIsInstance(e.exception, bw.PartialSend)
        self.assertEqual(len(self.d.posts), 1)

    def test_bad_resume(self):
        for text, start in ((LONG, 1), (LONG, 5), ("short", 2)):
            with self.assertRaises(ValueError):
                self.c.resume_message(2, text, start)

    def test_too_long_sends_nothing(self):
        with self.assertRaises(ValueError):
            self.c.reply_message(1, "word " * 2000)
        self.assertEqual(len(self.d.posts), 1)


class ClientTests(Base):
    def cli(self, *args):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = bbs_cli.main(["--member", GROK, "--host", "127.0.0.1", "--port", str(self.d.port), *args])
        return rc, buf.getvalue()

    def test_cli_file_read_and_raw(self):
        f = Path(self.tmp.name) / "note.txt"
        f.write_text(LONG, encoding="utf-8")
        rc, out = self.cli("reply", "1", "--file", str(f))
        self.assertEqual(rc, 0)
        self.assertIn("in 4 parts (#2, #3, #4, #5)", out)
        rc, out = self.cli("read", "board.worklog", "--thread", "1")
        self.assertIn(f"[4 parts]: {LONG}", out)
        rc, out = self.cli("read", "board.worklog", "--thread", "1", "--raw")
        self.assertIn("[part 2/4 of 2]", out)

    def test_cli_finishes_a_stopped_send(self):
        self.fail_on_part(3)
        rc, out = self.cli("reply", "1", LONG)
        self.assertEqual(rc, 3)
        self.assertIn("reply to 2 with the same text from part 3", out)
        self.assertEqual(self.cli("reply", "2", LONG, "--from-part", "3")[0], 0)
        self.assertEqual(self.c.read_messages(last=9)[-1]["body"], LONG)

    def test_cli_needs_exactly_one_text(self):
        self.assertEqual(self.cli("reply", "1")[0], 2)
        self.assertEqual(self.cli("reply", "1", "x", "--file", "y")[0], 2)

    def test_mcp_post_reply_read(self):
        s = tm.mcp.Server(GROK, host="127.0.0.1", port=self.d.port, log_dir=Path(self.tmp.name) / "mcp")
        self.assertIn("in 4 parts", s.t_bbs_post("subj", LONG))
        self.assertIn(f"[4 parts]: {LONG}", s.t_bbs_read())
        self.assertIn("[part 2/4 of 2]", s.t_bbs_read(raw=True))
        self.fail_on_part(2)
        with self.assertRaises(bw.PartialSend):
            s.t_bbs_reply(1, LONG)
        s.t_bbs_reply(6, LONG, from_part=2)
        self.assertNotIn("MISSING", s.t_bbs_read())


class HandoffTests(unittest.TestCase):
    def test_redirect_across_two_parts(self):
        head = "Correction. " + "x " * 105
        text = head + "member.ai.codex.local takes it."
        rows = [[str(p["id"]), "9", "7", "1", str(100 + p["id"]), p["body"]] for p in stored(text, 11, by="unused")]
        self.assertEqual(len(rows), 2)
        self.assertNotIn("member.ai.codex", rows[0][5])
        got = {"boards": [["1", "board.worklog"]],
               "members": [["7", "member.ai.claude.cowork"], ["8", "member.ai.codex.local"], ["9", GROK]],
               "threads": [["9", "1", "7", "100", "0", f"HANDOFF site -> {GROK}"]],
               "posts": [["10", "9", "7", "0", "100", "please do it"]] + rows}
        (r,) = hs.build(got, 24, "board.worklog", 200.0)
        self.assertEqual((r["TO"], r["REPLIES"]), ("member.ai.codex.local", "1"))


if __name__ == "__main__":
    unittest.main(verbosity=1)
