#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: ai_plugins
# layer: test
# owns: tests for the x64base MCP server, bbs_wire and bbs_cli against a fake dottalk_bbsd
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/ai_plugins/mcp_server/test_x64base_mcp.py
# invoked_by: manual, check scripts
"""Tests: a fake dottalk_bbsd on a free loopback port speaks the real wire format
(src/bbs/bbs_server.cpp header). Covers the token rule, the owner refusal, the
MCP handshake over a real subprocess, read/post/reply, read-only mode, log and
repo-file confinement, and the two report tools that used to import the
untracked bbs_match.py."""
from __future__ import annotations

import io
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(REPO / "tools" / "bbs"))
sys.path.insert(0, str(REPO / "tools" / "reports"))
import bbs_wire as bw  # noqa: E402
import bbs_cli  # noqa: E402
import x64base_mcp as mcp  # noqa: E402


# A Claude project member carries its mixed-case project id (Grimwood 2026-12-19:
# the first build refused it because the member pattern was lowercase only).
PROJECT = "member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm"


class FakeDaemon:
    """Enough of dottalk_bbsd: AUTH against a token table, BOARDS, READ, POST, REPLY."""

    def __init__(self, tokens: dict[str, str]):
        self.tokens = tokens
        self.posts: list[dict] = [{"id": 1, "thread": 1, "at": 1766000000, "by": "member.ai.codex.local",
                                   "body": "HANDOFF x -> member.ai.grok.xai"}]
        self.sock = socket.socket()
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(5)
        self.port = self.sock.getsockname()[1]
        self.seen: list[str] = []
        threading.Thread(target=self._loop, daemon=True).start()

    def _loop(self):
        while True:
            try:
                c, _ = self.sock.accept()
            except OSError:
                return
            with c:
                f = c.makefile("rw", encoding="utf-8", newline="\n")
                who = None
                for line in f:
                    line = line.rstrip("\n")
                    self.seen.append(line)
                    out = self._do(line, who)
                    if line.startswith("AUTH ") and out[0].startswith("OK"):
                        who = line.split()[1]
                    if line == "QUIT":
                        break
                    f.write("\n".join(out + ["."]) + "\n"); f.flush()

    def _do(self, line: str, who):
        if line.startswith("AUTH "):
            _, m, t = line.split(" ", 2)
            return ["OK " + m] if self.tokens.get(m) == t else ["ERR bad credentials"]
        if who is None:
            return ["ERR AUTH first"]
        if line == "BBS BOARDS":
            return ["OK", "board.worklog post=bbs.post Work log", "board.governance post=bbs.owner Governance"]
        if line.startswith("BBS READ "):
            parts = line.split()
            board = parts[2]
            if board != "board.worklog":
                return ["ERR no such board"]
            ps = self.posts
            if "THREAD" in parts:
                ps = [p for p in ps if p["thread"] == int(parts[parts.index("THREAD") + 1])]
            if "LAST" in parts:
                ps = ps[-int(parts[parts.index("LAST") + 1]):]
            return ["OK"] + [f"#{p['id']} thr={p['thread']} at={p['at']} by={p['by']} {p['body']}" for p in ps]
        if line.startswith("BBS POST "):
            rest = line[len("BBS POST "):]
            board, rest = rest.split(" ", 1)
            if board == "board.governance":
                return ["ERR permission denied: bbs.owner"]
            subj, body = rest.split(" :: ", 1)
            pid = len(self.posts) + 1
            self.posts.append({"id": pid, "thread": pid, "at": int(time.time()), "by": who, "body": body})
            return [f"OK posted #{pid}"]
        if line.startswith("BBS REPLY "):
            parent = int(line.split()[2])
            body = line.split(" :: ", 1)[1]
            thr = next(p["thread"] for p in self.posts if p["id"] == parent)
            pid = len(self.posts) + 1
            self.posts.append({"id": pid, "thread": thr, "at": int(time.time()), "by": who, "body": body})
            return [f"OK replied #{pid}"]
        return ["ERR BBS BOARDS|READ|POST|REPLY|CLOSE"]

    def stop(self):
        self.sock.close()


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.state = Path(self.tmp.name) / "bbs"
        (self.state / "tokens").mkdir(parents=True)
        self.tokens = {"member.ai.grok.xai": "tok-grok", "member.ai.codex.local": "tok-codex",
                       "member.derald": "tok-owner", PROJECT: "tok-project"}
        for m, t in self.tokens.items():
            (self.state / "tokens" / f"{m}.token").write_text(t + "\n", encoding="utf-8")
        self._old = os.environ.get("X64BASE_BBS_STATE")
        os.environ["X64BASE_BBS_STATE"] = str(self.state)
        self.d = FakeDaemon(self.tokens)

    def tearDown(self):
        self.d.stop()
        if self._old is None:
            os.environ.pop("X64BASE_BBS_STATE", None)
        else:
            os.environ["X64BASE_BBS_STATE"] = self._old
        self.tmp.cleanup()

    def server(self, member="member.ai.grok.xai", **kw):
        return mcp.Server(member, root=REPO, port=self.d.port, log_dir=Path(self.tmp.name) / "mcp", **kw)

    def call(self, s, name, **args):
        r = s.handle({"jsonrpc": "2.0", "id": 7, "method": "tools/call", "params": {"name": name, "arguments": args}})
        res = r["result"]
        return res["isError"], res["content"][0]["text"]


class WireTests(Base):
    def test_owner_member_refused(self):
        with self.assertRaises(PermissionError):
            bw.client_for("member.derald", port=self.d.port)
        with self.assertRaises(PermissionError):
            self.server("member.derald")

    def test_missing_token_names_the_fix(self):
        with self.assertRaises(FileNotFoundError) as e:
            bw.load_token("member.ai.nobody")
        self.assertIn("USER TOKEN member.ai.nobody", str(e.exception))

    def test_project_member_mixed_case(self):
        self.assertEqual(bw.check_member(PROJECT), PROJECT)
        c = bw.client_for(PROJECT, port=self.d.port)
        self.assertEqual(c.post("s", "from the project member"), 2)
        self.assertEqual(self.d.posts[-1]["by"], PROJECT)
        self.assertEqual(mcp.main(["--member", PROJECT, "--port", str(self.d.port), "--self-test"]), 0)

    def test_bad_member_key(self):
        with self.assertRaises(ValueError):
            bw.check_member("grok; rm -rf")

    def test_post_too_long_refused_before_the_wire(self):
        c = bw.client_for("member.ai.grok.xai", port=self.d.port)
        with self.assertRaises(ValueError):
            c.post("s", "x" * 241)
        self.assertFalse(any(l.startswith("BBS POST") for l in self.d.seen))

    def test_round_trip(self):
        c = bw.client_for("member.ai.grok.xai", port=self.d.port)
        pid = c.post("HANDOFF site -> member.ai.codex.local", "hello\nworld")
        self.assertEqual(pid, 2)
        self.assertIn("BBS POST board.worklog HANDOFF site -> member.ai.codex.local :: hello world", self.d.seen)
        posts = c.read(last=5)
        self.assertEqual(posts[-1]["by"], "member.ai.grok.xai")
        self.assertEqual(len(c.boards()), 2)


class McpTests(Base):
    def test_initialize_and_list(self):
        s = self.server()
        r = s.handle({"jsonrpc": "2.0", "id": 1, "method": "initialize",
                      "params": {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "t"}}})
        self.assertEqual(r["result"]["protocolVersion"], "2025-06-18")
        self.assertIn("tools", r["result"]["capabilities"])
        self.assertIsNone(s.handle({"jsonrpc": "2.0", "method": "notifications/initialized"}))
        names = {t["name"] for t in s.handle({"jsonrpc": "2.0", "id": 2, "method": "tools/list"})["result"]["tools"]}
        self.assertTrue({"bbs_read", "bbs_post", "bbs_reply", "read_log", "read_repo_file"} <= names)
        unk = s.handle({"jsonrpc": "2.0", "id": 3, "method": "resources/list"})
        self.assertEqual(unk["error"]["code"], -32601)

    def test_unknown_protocol_gets_newest(self):
        r = self.server().handle({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "1999-01-01"}})
        self.assertEqual(r["result"]["protocolVersion"], mcp.PROTOCOLS[0])

    def test_post_read_reply_as_own_member(self):
        s = self.server()
        err, txt = self.call(s, "bbs_post", subject="HANDOFF relay -> member.ai.codex.local", body="see lane doc")
        self.assertFalse(err, txt)
        self.assertIn("as member.ai.grok.xai", txt)
        err, txt = self.call(s, "bbs_reply", parent=1, body="ACK")
        self.assertFalse(err, txt)
        err, txt = self.call(s, "bbs_read", last=10)
        self.assertIn("member.ai.grok.xai: ACK", txt)
        self.assertTrue(all(l.split()[1] == "member.ai.grok.xai" for l in self.d.seen if l.startswith("AUTH")))
        audit = (Path(self.tmp.name) / "mcp" / "x64base_mcp_member.ai.grok.xai.log").read_text().splitlines()
        self.assertEqual(len(audit), 3)

    def test_daemon_refusal_is_a_tool_error(self):
        err, txt = self.call(self.server(), "bbs_post", board="board.governance", subject="s", body="b")
        self.assertTrue(err)
        self.assertIn("permission denied", txt)

    def test_read_only_drops_writes(self):
        s = self.server(read_only=True)
        names = {t["name"] for t in s.tools()}
        self.assertNotIn("bbs_post", names)
        err, txt = self.call(s, "bbs_post", subject="s", body="b")
        self.assertTrue(err)
        self.assertIn("read-only", txt)

    def test_unreachable_daemon(self):
        s = mcp.Server("member.ai.grok.xai", root=REPO, port=1, log_dir=Path(self.tmp.name) / "mcp")
        err, txt = self.call(s, "bbs_read")
        self.assertTrue(err)
        self.assertIn("UNREACHABLE", txt)

    def test_log_confinement(self):
        root = Path(self.tmp.name) / "repo"
        (root / "tmp").mkdir(parents=True)
        (root / "dottalkpp" / "data" / "tmp").mkdir(parents=True)
        (root / "tmp" / "check_x_20261219.log").write_text("line1\nline2\nVERDICT PASS\n", encoding="utf-8")
        (root / "secret.log").write_text("no", encoding="utf-8")
        s = mcp.Server("member.ai.grok.xai", root=root, port=self.d.port, log_dir=Path(self.tmp.name) / "mcp")
        err, txt = self.call(s, "list_logs", contains="check")
        self.assertIn("tmp/check_x_20261219.log", txt)
        err, txt = self.call(s, "read_log", path="tmp/check_x_20261219.log", tail_lines=1)
        self.assertEqual((err, txt), (False, "VERDICT PASS"))
        for bad in ("secret.log", "tmp/../secret.log", "../etc/passwd", str(root / "secret.log")):
            err, txt = self.call(s, "read_log", path=bad)
            self.assertTrue(err, bad)
            self.assertIn("REFUSED", txt)

    def test_utf16_log(self):
        root = Path(self.tmp.name) / "repo16"
        (root / "tmp").mkdir(parents=True)
        (root / "tmp" / "t.log").write_bytes("PowerShell transcript\r\nPASS\r\n".encode("utf-16"))
        s = mcp.Server("member.ai.grok.xai", root=root, port=self.d.port, log_dir=Path(self.tmp.name) / "mcp")
        err, txt = self.call(s, "read_log", path="tmp/t.log", tail_lines=1)
        self.assertEqual(txt.strip(), "PASS")

    def test_repo_file_rules(self):
        s = self.server()
        err, txt = self.call(s, "read_repo_file", path="CLAUDE.md", max_bytes=200)
        self.assertFalse(err, txt)
        self.assertIn("DotTalk", txt)
        for bad in (".git/config", "dottalkpp/data/metadata/identity/SYSMEMBER.dbf", "no/such/untracked.md", "../x"):
            err, txt = self.call(s, "read_repo_file", path=bad)
            self.assertTrue(err, bad)

    def test_stdio_subprocess_handshake(self):
        env = dict(os.environ, X64BASE_BBS_STATE=str(self.state), LOCALAPPDATA=self.tmp.name)
        p = subprocess.Popen([sys.executable, str(HERE / "x64base_mcp.py"), "--member", "member.ai.codex.local",
                              "--port", str(self.d.port)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                             text=True, env=env)
        msgs = [{"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-11-25"}},
                {"jsonrpc": "2.0", "method": "notifications/initialized"},
                {"jsonrpc": "2.0", "id": 2, "method": "tools/call",
                 "params": {"name": "bbs_read", "arguments": {"last": 5}}}]
        out, _ = p.communicate("\n".join(json.dumps(m) for m in msgs) + "\n", timeout=30)
        replies = [json.loads(l) for l in out.splitlines()]
        self.assertEqual([r["id"] for r in replies], [1, 2])
        self.assertIn("HANDOFF x -> member.ai.grok.xai", replies[1]["result"]["content"][0]["text"])

    def test_self_test(self):
        rc = mcp.main(["--member", "member.ai.grok.xai", "--port", str(self.d.port), "--self-test"])
        self.assertEqual(rc, 0)
        self.assertEqual(mcp.main(["--member", "member.derald", "--self-test"]), 3)


class CliTests(Base):
    def run_cli(self, *args):
        buf = io.StringIO()
        old, sys.stdout = sys.stdout, buf
        try:
            rc = bbs_cli.main(["--member", "member.ai.grok.xai", "--port", str(self.d.port), *args])
        finally:
            sys.stdout = old
        return rc, buf.getvalue()

    def test_read_post_reply(self):
        rc, out = self.run_cli("read", "board.worklog", "--last", "5")
        self.assertEqual(rc, 0)
        self.assertIn("member.ai.codex.local: HANDOFF x", out)
        self.assertEqual(self.run_cli("post", "board.worklog", "subj", "body")[0], 0)
        self.assertEqual(self.run_cli("reply", "1", "ACK")[0], 0)
        self.assertEqual(self.d.posts[-1]["by"], "member.ai.grok.xai")

    def test_owner_refused(self):
        buf = io.StringIO()
        old, sys.stdout = sys.stdout, buf
        try:
            rc = bbs_cli.main(["--member", "member.derald", "read", "board.worklog"])
        finally:
            sys.stdout = old
        self.assertEqual(rc, 3)


class ReportToolsTests(Base):
    """report_notify.post_bbs and check_codex_tracker.read_board now import the tracked bbs_wire."""

    def test_report_notify_posts(self):
        import report_notify
        line = report_notify.post_bbs("member.ai.codex.local", "board.worklog", "report", "x" * 400,
                                      client_factory=lambda m, t, board: bw.BbsClient(m, t, port=self.d.port, board=board))
        self.assertTrue(line.startswith("bbs: posted #"), line)

    def test_codex_tracker_reads(self):
        import check_codex_tracker as cct
        posts = cct.read_board("member.ai.codex.local", "board.worklog",
                               client_factory=lambda m, t, board: bw.BbsClient(m, t, port=self.d.port, board=board))
        self.assertEqual(posts[0]["by"], "member.ai.codex.local")


if __name__ == "__main__":
    unittest.main(verbosity=2)
