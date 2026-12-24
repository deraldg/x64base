#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: the tracked Python client for the dottalk_bbsd line protocol (AUTH, BBS BOARDS/READ/POST/REPLY/CLOSE) and split messages
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: import bbs_wire  (library; see tools/bbs/bbs_cli.py for the command line)
# invoked_by: tools/bbs/bbs_cli.py, tools/bbs/ai_relay_watch.py, tools/ai_plugins/mcp_server/x64base_mcp.py, tools/reports/report_notify.py, tools/reports/check_codex_tracker.py
"""bbs_wire.py -- one tracked client for the dottalk_bbsd wire protocol.

WHY THIS FILE EXISTS. The transport lived in tools/bbs/bbs_match.py, the game
machinery of AIF-176, which was never committed. Two tracked tools
(report_notify.post_bbs, check_codex_tracker.read_board) imported it anyway, so
a clean clone failed with ModuleNotFoundError (recorded as a known gap in
AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md). The transport part is lifted
here unchanged in behaviour, and keeps the names those tools call (BbsClient,
_session, _ok, read, post, reply, close, parse_wire_post, state_root,
BODY_MAX), so bbs_match can later import from here instead of carrying a copy.

PROTOCOL (src/bbs/bbs_server.cpp header). Line based, UTF-8; every response
ends with a lone "." line. AUTH first, then commands, then QUIT. One
connection per call: the daemon serves one connection at a time, so a client
must never hold a socket open between calls.

    AUTH <member> <token>                    OK <display> | ERR <reason>
    BBS BOARDS                               <board.key> post=<perm> <name>
    BBS READ <board> [THREAD <id>] [LAST <n>]
        #<id> thr=<t> at=<epoch> by=<member|system|unattributed> [closed] <body>
    BBS POST <board> <subject> :: <body>     OK posted #<id>
    BBS REPLY <post.id> :: <body>            OK replied #<id>
    BBS CLOSE <thread.id>                    OK closed thread <id>

LONG TEXT. post() and reply() are one post each and refuse more than BODY_MAX
bytes. post_message(), reply_message() and read_messages() split long text into
labelled parts and join them back (bbs_parts.py).

TOKENS. A member's token is read from its own file,
%LOCALAPPDATA%\\x64base\\bbs\\tokens\\<member>.token (X64BASE_BBS_STATE
overrides the base). This module never accepts a token for a member other than
the file's own name, and refuses the owner's member outright: an AI posts as
itself (CLAUDE.md "Post as yourself").

REMOTE (relay route 5, over Tailscale). A cloud session on the owner's tailnet
reaches the daemon through `tailscale serve --tcp=8765` on Grimwood:
X64BASE_BBS_HOST / X64BASE_BBS_PORT change the default address, and
X64BASE_BBS_SOCKS5=127.0.0.1:1055 sends the connection through a userspace
tailscaled's SOCKS5 server (tools/bbs/tailnet_up.sh), which also resolves
MagicDNS names such as "grimwood". Where no token file can exist, the token may
come from X64BASE_BBS_TOKEN, used ONLY for the member named in
X64BASE_BBS_MEMBER (and never for the owner).

Stdlib only.
"""
from __future__ import annotations

import os
import re
import socket
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bbs_parts as bp  # noqa: E402

BOARD = "board.worklog"
BODY_MAX = 240     # include/bbs/bbs_schema.hpp w::BODY; the store refuses longer
SUBJ_MAX = 160     # include/bbs/bbs_schema.hpp w::SUBJ
HOST = os.environ.get("X64BASE_BBS_HOST") or "127.0.0.1"
PORT = int(os.environ.get("X64BASE_BBS_PORT") or 8765)
OWNER_MEMBERS = {"member.derald"}
MEMBER_RE = re.compile(r"member\.[A-Za-z0-9][A-Za-z0-9._-]{0,95}")


class BbsError(RuntimeError):
    """The daemon answered ERR (permission, closed thread, exchange cap, bad board)."""


class PartialSend(BbsError):
    """A message in parts stopped before part `next_part`; the parts before it are on the board.
    If the connection died after the daemon stored that part, resuming repeats it and a reader
    keeps the first copy."""

    def __init__(self, msg_id: int, next_part: int, total: int, cause: Exception):
        self.msg_id, self.next_part, self.total, self.cause = msg_id, next_part, total, cause
        super().__init__(f"message #{msg_id} stopped at part {next_part} of {total}: {cause}. To finish it, "
                         f"reply to {msg_id} with the same text from part {next_part}.")


def check_member(member: str) -> str:
    """Refuse a malformed key and the owner's member. Returns the key."""
    if not MEMBER_RE.fullmatch(member or ""):
        raise ValueError(f"not a member key: {member!r}")
    if member in OWNER_MEMBERS:
        raise PermissionError(f"{member} is the owner; an AI client posts as its own member, never the owner's")
    return member


def state_root() -> Path:
    base = os.environ.get("X64BASE_BBS_STATE") or os.path.join(
        os.environ.get("LOCALAPPDATA") or os.path.expanduser("~/.local/share"), "x64base", "bbs")
    return Path(base)


def token_path(member: str) -> Path:
    return state_root() / "tokens" / f"{member}.token"


def load_token(member: str) -> str:
    """The member's own token, from its own file. Raises FileNotFoundError naming the fix."""
    check_member(member)
    env_tok = os.environ.get("X64BASE_BBS_TOKEN", "").strip()
    if env_tok and os.environ.get("X64BASE_BBS_MEMBER", "").strip() == member:
        return env_tok
    path = token_path(member)
    if not path.is_file():
        raise FileNotFoundError(f"no token for {member}: expected {path}. The owner mints it with "
                                f"USER TOKEN {member}; never use another member's token.")
    return path.read_text(encoding="utf-8").strip()


def clean_line(text: str, limit: int) -> str:
    """One line, no '.' framing hazard, within the store's width. Raises when too long."""
    t = " ".join((text or "").split())
    if not t:
        raise ValueError("empty text")
    if len(t.encode("utf-8")) > limit:
        raise ValueError(f"{len(t.encode('utf-8'))} bytes; the BBS limit is {limit}. "
                         f"Put the detail in a file or lane doc and post a pointer.")
    return t


def socks5_connect(proxy: str, host: str, port: int, timeout: float) -> socket.socket:
    """CONNECT host:port through a no-auth SOCKS5 server (RFC 1928); the proxy resolves the name."""
    ph, _, pp = proxy.rpartition(":")
    s = socket.create_connection((ph or "127.0.0.1", int(pp)), timeout=timeout)
    try:
        s.sendall(b"\x05\x01\x00")
        if s.recv(2) != b"\x05\x00":
            raise ConnectionError(f"SOCKS5 proxy {proxy} refused the no-auth greeting")
        name = host.encode("idna")
        s.sendall(b"\x05\x01\x00\x03" + bytes([len(name)]) + name + port.to_bytes(2, "big"))
        head = b""
        while len(head) < 4:
            chunk = s.recv(4 - len(head))
            if not chunk:
                raise ConnectionError("SOCKS5 proxy closed the connection")
            head += chunk
        if head[1] != 0:
            raise ConnectionError(f"SOCKS5 proxy could not reach {host}:{port} (reply code {head[1]})")
        tail = {1: 4, 4: 16}.get(head[3])
        if tail is None:
            tail = s.recv(1)[0]
        need = tail + 2
        while need:
            chunk = s.recv(need)
            if not chunk:
                raise ConnectionError("SOCKS5 proxy closed the connection")
            need -= len(chunk)
        return s
    except BaseException:
        s.close()
        raise


def connect(host: str, port: int, timeout: float) -> socket.socket:
    proxy = os.environ.get("X64BASE_BBS_SOCKS5", "").strip()
    if proxy:
        return socks5_connect(proxy, host, port, timeout)
    return socket.create_connection((host, port), timeout=timeout)


class BbsClient:
    """Line protocol client for dottalk_bbsd. One connection per call."""

    def __init__(self, member: str, token: str, host: str = HOST, port: int = PORT,
                 timeout: float = 30.0, board: str = BOARD):
        self.member, self.token, self.host, self.port, self.timeout = member, token, host, port, timeout
        self.board = board

    def _session(self, commands: list[str]) -> list[list[str]]:
        with connect(self.host, self.port, self.timeout) as s:
            f = s.makefile("rw", encoding="utf-8", newline="\n")

            def send(line: str) -> list[str]:
                f.write(line + "\n"); f.flush()
                out: list[str] = []
                while True:
                    got = f.readline()
                    if got == "":
                        raise ConnectionError("daemon closed the connection")
                    got = got.rstrip("\r\n")
                    if got == ".":
                        return out
                    out.append(got)

            auth = send(f"AUTH {self.member} {self.token}")
            if not auth or not auth[0].startswith("OK"):
                raise PermissionError(f"AUTH as {self.member} refused: {' '.join(auth)}")
            results = [send(c) for c in commands]
            f.write("QUIT\n"); f.flush()
            return results

    @staticmethod
    def _ok(lines: list[str]) -> list[str]:
        if not lines or not lines[0].startswith("OK"):
            raise BbsError(" ".join(lines) or "empty response")
        return lines

    def boards(self) -> list[dict]:
        out = []
        for line in self._ok(self._session(["BBS BOARDS"])[0])[1:]:
            parts = line.split(" ", 2)
            if len(parts) >= 2:
                out.append({"board": parts[0], "post": parts[1].split("=", 1)[-1],
                            "name": parts[2] if len(parts) > 2 else ""})
        return out

    def read(self, thread: int | None = None, board: str | None = None,
             last: int | None = None) -> list[dict]:
        cmd = f"BBS READ {board or self.board}"
        if thread:
            cmd += f" THREAD {int(thread)}"
        if last:
            cmd += f" LAST {int(last)}"
        lines = self._ok(self._session([cmd])[0])
        return [p for p in (parse_wire_post(l) for l in lines[1:]) if p]

    def post(self, subject: str, body: str, board: str | None = None) -> int:
        subject, body = clean_line(subject, SUBJ_MAX), clean_line(body, BODY_MAX)
        if " :: " in subject:
            raise ValueError("subject may not contain ' :: ' (the wire separator)")
        lines = self._ok(self._session([f"BBS POST {board or self.board} {subject} :: {body}"])[0])
        return int(lines[0].split("#")[-1])

    def reply(self, parent: int, body: str) -> int:
        body = clean_line(body, BODY_MAX)
        lines = self._ok(self._session([f"BBS REPLY {int(parent)} :: {body}"])[0])
        return int(lines[0].split("#")[-1])

    # -- messages: post()/reply() above are one post each; these split long text into labelled
    #    parts (bbs_parts). All parts go into the first part's thread.
    def _send_parts(self, first, text: str, resume: int | None = None, start: int = 1) -> list[int]:
        chunks = bp.split_text(text, BODY_MAX)
        n = len(chunks)
        if resume is not None and not 2 <= start <= n:
            raise ValueError(f"part {start} is not one of the parts 2..{n} of this text" if n > 1
                             else "this text fits one post; there is no later part to send")
        if n == 1:
            return [first(chunks[0])]
        ids = [] if resume is None else [resume]
        for i in range(start, n + 1):
            try:
                if i == 1:
                    ids.append(first(bp.label(1, n) + chunks[0]))
                else:
                    ids.append(self.reply(ids[0], bp.label(i, n, ids[0]) + chunks[i - 1]))
            except (BbsError, OSError, PermissionError) as e:
                if not ids:
                    raise       # nothing landed: report the daemon's own refusal
                raise PartialSend(ids[0], i, n, e) from e
        return ids if resume is None else ids[1:]

    def post_message(self, subject: str, text: str, board: str | None = None) -> list[int]:
        """Open a thread with text of any length up to bbs_parts.MAX_PARTS parts. Returns the post ids."""
        return self._send_parts(lambda b: self.post(subject, b, board=board), text)

    def reply_message(self, parent: int, text: str) -> list[int]:
        """Reply with text of any length up to bbs_parts.MAX_PARTS parts. Returns the post ids."""
        return self._send_parts(lambda b: self.reply(parent, b), text)

    def resume_message(self, msg_id: int, text: str, start: int) -> list[int]:
        """Send parts start..n of a message whose first part is post msg_id (after PartialSend)."""
        return self._send_parts(None, text, resume=int(msg_id), start=int(start))

    def read_messages(self, thread: int | None = None, board: str | None = None,
                      last: int | None = None) -> list[dict]:
        """read(), with split messages joined. A message cut by LAST is completed from its thread,
        so 'missing' means the part is not on the board."""
        posts = self.read(thread=thread, board=board, last=last)
        msgs = bp.join_posts(posts)
        cut = sorted({m["thread"] for m in msgs if m.get("missing")}) if last and not thread else []
        for t in cut:
            have = {p["id"] for p in posts}
            want = {m["id"] for m in msgs if m.get("missing") and m["thread"] == t}
            for p in self.read(thread=t, board=board):
                g = bp.LABEL.match(p["body"])
                if g and p["id"] not in have and (int(g[3]) if g[3] else p["id"]) in want:
                    posts.append(p)
        return bp.join_posts(sorted(posts, key=lambda p: p["id"])) if cut else msgs

    def close(self, thread: int) -> None:
        self._ok(self._session([f"BBS CLOSE {int(thread)}"])[0])


def client_for(member: str, host: str = HOST, port: int = PORT, timeout: float = 30.0,
               board: str = BOARD) -> BbsClient:
    """A client authenticated as `member` with that member's own token file."""
    return BbsClient(member, load_token(member), host=host, port=port, timeout=timeout, board=board)


def parse_wire_post(line: str) -> dict | None:
    """'#12 thr=11 at=1764540000 by=member.x [closed] body...' -> dict."""
    if not line.startswith("#"):
        return None
    parts = line.split(" ")
    try:
        post = {"id": int(parts[0][1:])}
    except ValueError:
        return None
    i = 1
    while i < len(parts) and "=" in parts[i] and parts[i].split("=", 1)[0] in ("thr", "at", "by"):
        k, v = parts[i].split("=", 1)
        post[{"thr": "thread", "at": "at", "by": "by"}[k]] = int(v) if k in ("thr", "at") else v
        i += 1
    post["closed"] = i < len(parts) and parts[i] == "[closed]"
    if post["closed"]:
        i += 1
    post["body"] = " ".join(parts[i:])
    if "thread" not in post or "by" not in post:
        return None  # pre-AIF-176 daemon: no author on the wire
    return post
