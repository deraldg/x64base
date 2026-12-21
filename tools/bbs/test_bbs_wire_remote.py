#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: test
# owns: tests for bbs_wire's remote path (SOCKS5 through a userspace tailscaled, env token)
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/bbs/test_bbs_wire_remote.py
# invoked_by: manual, check scripts
"""A fake SOCKS5 server (the role tailscaled --socks5-server plays) forwards to a fake
dottalk_bbsd on loopback. Covers: a read and a post through the proxy by name, a
proxy that cannot reach the target, the env token used only for its own member, and
the owner refused even when the env names him."""
from __future__ import annotations

import os
import socket
import sys
import threading
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import bbs_wire as bw  # noqa: E402

MEMBER = "member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm"


def serve(handler) -> int:
    srv = socket.socket()
    srv.bind(("127.0.0.1", 0))
    srv.listen(5)

    def loop():
        while True:
            try:
                c, _ = srv.accept()
            except OSError:
                return
            threading.Thread(target=handler, args=(c,), daemon=True).start()
    threading.Thread(target=loop, daemon=True).start()
    return srv.getsockname()[1]


def daemon(conn: socket.socket) -> None:
    f = conn.makefile("rw", encoding="utf-8", newline="\n")
    for line in f:
        line = line.strip()
        if line == "QUIT":
            break
        if line.startswith("AUTH "):
            ok = line.split()[2] == "tok-123"
            f.write(("OK authenticated" if ok else "ERR bad token") + "\n.\n")
        elif line.startswith("BBS READ"):
            f.write("OK 1 post(s)\n#7 thr=7 at=1 by=member.svc.passes hello\n.\n")
        elif line.startswith("BBS POST"):
            f.write("OK posted #42\n.\n")
        f.flush()
    conn.close()


def make_socks(target_port: int, seen: list):
    def handler(c: socket.socket) -> None:
        c.recv(3)
        c.sendall(b"\x05\x00")
        head = c.recv(4)
        n = c.recv(1)[0]
        name = c.recv(n).decode()
        port = int.from_bytes(c.recv(2), "big")
        seen.append((name, port))
        if name != "grimwood":
            c.sendall(b"\x05\x04\x00\x01" + bytes(6))   # host unreachable
            c.close()
            return
        up = socket.create_connection(("127.0.0.1", target_port))
        c.sendall(b"\x05\x00\x00\x01" + bytes(6))

        def pump(a, b):
            try:
                while True:
                    d = a.recv(4096)
                    if not d:
                        break
                    b.sendall(d)
            except OSError:
                pass
            finally:
                for s in (a, b):
                    try:
                        s.shutdown(socket.SHUT_RDWR)
                    except OSError:
                        pass
        threading.Thread(target=pump, args=(up, c), daemon=True).start()
        pump(c, up)
    return handler


class Remote(unittest.TestCase):
    def setUp(self):
        self.seen: list = []
        dport = serve(daemon)
        self.sport = serve(make_socks(dport, self.seen))
        self.old = {k: os.environ.get(k) for k in ("X64BASE_BBS_SOCKS5", "X64BASE_BBS_TOKEN",
                                                   "X64BASE_BBS_MEMBER", "X64BASE_BBS_STATE")}
        os.environ["X64BASE_BBS_SOCKS5"] = f"127.0.0.1:{self.sport}"
        os.environ["X64BASE_BBS_TOKEN"] = "tok-123"
        os.environ["X64BASE_BBS_MEMBER"] = MEMBER
        os.environ["X64BASE_BBS_STATE"] = "/nonexistent-x64base-state"

    def tearDown(self):
        for k, v in self.old.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v

    def test_read_and_post_through_socks(self):
        c = bw.client_for(MEMBER, host="grimwood", port=8765, timeout=5)
        posts = c.read(board="board.worklog", last=1)
        self.assertTrue(posts)
        self.assertEqual(c.post("HELLO remote", "first post over the tailnet"), 42)
        self.assertEqual(self.seen[0], ("grimwood", 8765))

    def test_unreachable_target(self):
        c = bw.client_for(MEMBER, host="nowhere", port=8765, timeout=5)
        with self.assertRaises(ConnectionError):
            c.boards()

    def test_env_token_only_for_its_member(self):
        with self.assertRaises(FileNotFoundError):
            bw.load_token("member.ai.codex.local")
        self.assertEqual(bw.load_token(MEMBER), "tok-123")

    def test_owner_refused_even_from_env(self):
        os.environ["X64BASE_BBS_MEMBER"] = "member.derald"
        with self.assertRaises(PermissionError):
            bw.load_token("member.derald")


if __name__ == "__main__":
    unittest.main()
