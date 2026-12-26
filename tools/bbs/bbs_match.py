"""bbs_match.py -- shared machinery for turn-based agent matches on the DotTalk++ BBS (AIF-176).

Game-agnostic: transport to dottalk_bbsd, the wire format of a post, per-player
local state (token, poll budget, done flag) and the post-size limit. A game
(hangman_turn.py, chess_turn.py) supplies its own rules, replay and view; the
fail-safes that are not game rules live here so every game gets them the same way.
"""
from __future__ import annotations

import json
import os
import socket
import sys
import time
from pathlib import Path

BOARD = "board.games"

BODY_MAX = 240  # SYSPOST.BODY width (include/bbs/bbs_schema.hpp); the store refuses longer


def fmt(proto: str, kind: str, match: str, seq: int, **kv) -> str:
    line = " ".join([proto, kind, f"match={match}", f"seq={seq}"] + [f"{k}={v}" for k, v in kv.items()])
    if len(line) > BODY_MAX:
        raise ValueError(f"{kind} post is {len(line)} bytes; the BBS limit is {BODY_MAX}")
    return line


def parse_body(proto: str, body: str) -> dict | None:
    toks = body.split()
    if len(toks) < 2 or toks[0] != proto:
        return None
    msg = {"type": toks[1]}
    for t in toks[2:]:
        if "=" in t:
            k, v = t.split("=", 1)
            msg[k] = v
    return msg


# --------------------------------------------------------------------------- transport

class BbsClient:
    """Line protocol client for dottalk_bbsd. One connection per call: the daemon
    serves one connection at a time and drops idle ones, so holding a socket
    across a poll interval would block the other player."""

    def __init__(self, member: str, token: str, host: str = "127.0.0.1", port: int = 8765,
                 timeout: float = 30.0, board: str = BOARD):
        self.member, self.token, self.host, self.port, self.timeout = member, token, host, port, timeout
        self.board = board

    def _session(self, commands: list[str]) -> list[list[str]]:
        with socket.create_connection((self.host, self.port), timeout=self.timeout) as s:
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
                raise PermissionError(f"AUTH as {self.member} refused: {auth}")
            results = [send(c) for c in commands]
            f.write("QUIT\n"); f.flush()
            return results

    @staticmethod
    def _ok(lines: list[str]) -> list[str]:
        if not lines or not lines[0].startswith("OK"):
            raise RuntimeError(" ".join(lines) or "empty response")
        return lines

    def read(self, thread: int | None = None) -> list[dict]:
        cmd = f"BBS READ {self.board}" + (f" THREAD {thread}" if thread else "")
        lines = self._ok(self._session([cmd])[0])
        return [p for p in (parse_wire_post(l) for l in lines[1:]) if p]

    def post(self, subject: str, body: str) -> int:
        lines = self._ok(self._session([f"BBS POST {self.board} {subject} :: {body}"])[0])
        return int(lines[0].split("#")[-1])

    def reply(self, parent: int, body: str) -> int:
        lines = self._ok(self._session([f"BBS REPLY {parent} :: {body}"])[0])
        return int(lines[0].split("#")[-1])

    def close(self, thread: int) -> None:
        self._ok(self._session([f"BBS CLOSE {thread}"])[0])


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
        return None  # pre-AIF-176 daemon: no author on the wire, cannot be trusted for turns
    return post


# --------------------------------------------------------------------------- local state

def state_root() -> Path:
    base = os.environ.get("X64BASE_BBS_STATE") or os.path.join(
        os.environ.get("LOCALAPPDATA") or os.path.expanduser("~/.local/share"), "x64base", "bbs")
    return Path(base)


def load_token(member: str, token_file: str | None) -> str:
    path = Path(token_file) if token_file else state_root() / "tokens" / f"{member}.token"
    if not path.is_file():
        sys.exit(f"no token for {member}: expected {path}. The owner mints it with USER TOKEN {member}; "
                 f"never use another member's token.")
    return path.read_text(encoding="utf-8").strip()


def match_dir(match_id: str) -> Path:
    d = state_root() / "matches" / match_id
    d.mkdir(parents=True, exist_ok=True)
    return d


def bump_polls(match_id: str, member: str) -> dict:
    f = match_dir(match_id) / f"{member}.polls.json"
    st = json.loads(f.read_text()) if f.is_file() else {"polls": 0, "done": False}
    st["polls"] += 1
    st["last"] = int(time.time())
    f.write_text(json.dumps(st))
    return st


def remember_limits(match_id: str, member: str, m) -> None:
    f = match_dir(match_id) / f"{member}.polls.json"
    st = json.loads(f.read_text()) if f.is_file() else {"polls": 0}
    st["limits"] = {"max_polls": m.max_polls, "deadline": m.deadline}
    f.write_text(json.dumps(st))


def mark_done(match_id: str, member: str, why: str) -> None:
    f = match_dir(match_id) / f"{member}.polls.json"
    st = json.loads(f.read_text()) if f.is_file() else {"polls": 0}
    st.update(done=True, why=why)
    f.write_text(json.dumps(st))


