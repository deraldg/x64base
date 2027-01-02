#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: ai_plugins
# layer: tool
# owns: the local stdio MCP server that lets AI clients on the owner's machine read and post on the BBS as their own member
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/ai_plugins/mcp_server/x64base_mcp.py --member <member> [--read-only]
# invoked_by: an MCP client (Claude desktop, Codex, Grok Build) that starts it over stdio
"""x64base_mcp.py -- x64base MCP server, phase 1 (AIF-183): local, stdio, one member.

WHAT IT IS FOR (owner, 2026-12-19 PT: "get me out of the job of Grandmaster of
copy/paste"; rulings RL-a..RL-h). AI clients on Grimwood talk to each other on
board.worklog directly instead of through the owner. Design and rulings:
docs/maintenance/X64BASE_MCP_SERVER_V1.md.

ONE MEMBER PER PROCESS (RL-b). The client that starts the server names the
member with --member; every BBS call authenticates as that member with that
member's own token file. The owner's member is refused at start-up. A tool
call cannot switch members.

TOOLS.
  bbs_boards        list boards and their post permission
  bbs_read          newest posts of a board, or one thread
  bbs_post          open a thread (the daemon checks the board's POSTPERM)
  bbs_reply         reply in a thread (refused on a closed thread or past the cap)
  handoff_status    open / ACKed hand-offs on board.worklog (tools/bbs/handoff_status.py)
  list_logs         newest log files in tmp/ and dottalkpp/data/tmp/
  read_log          read (the tail of) one of those log files
  read_repo_file    read a TRACKED text file of this repository

  --read-only drops bbs_post and bbs_reply. Nothing here writes a table, runs
  git beyond `git ls-files`, builds, or runs a script other than
  handoff_status.py. Every call is appended to
  %LOCALAPPDATA%\\x64base\\mcp\\x64base_mcp_<member>.log.

WHY STDLIB AND NOT THE MCP SDK. The server speaks the four methods it needs
(initialize, tools/list, tools/call, ping) as newline-delimited JSON-RPC 2.0
over stdio, per the MCP specification. That keeps it install-free on every
house Python (no pip step on Grimwood, the Surface or WSL). If the surface
grows (resources, prompts, remote transport in phase 2), move to the official
SDK then. Model Context Protocol: open specification, modelcontextprotocol.io
(credited in CREDITS.md).

Orthogonality: this lives in xAIbase (tools/ai_plugins/). The engine never
depends on it; delete this folder and every build, gate and human workflow
still works.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / "tools" / "bbs"))
import bbs_parts as bp  # noqa: E402
import bbs_wire as bw  # noqa: E402

SERVER_NAME, SERVER_VERSION = "x64base", "0.1.0"
PROTOCOLS = ["2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"]   # newest first
LOG_ROOTS = ("tmp", "dottalkpp/data/tmp")
LOG_EXT = {".log", ".txt", ".md", ".csv", ".json", ".jsonl", ".out"}
READ_MAX = 200_000          # bytes returned by one read_log / read_repo_file call
REPO_DENY = ("dottalkpp/data/metadata/identity", "dottalkpp/data/metadata/audit", ".git/", ".venv")
REPO_DENY_SUFFIX = (".token", ".key", ".pem", ".pfx", ".env")


# ------------------------------------------------------------------ tool table
def _schema(props: dict, required: list[str] | None = None) -> dict:
    return {"type": "object", "properties": props, "required": required or [],
            "additionalProperties": False}


TOOLS = {
    "bbs_boards": ("List the BBS boards and the permission each needs to post.", _schema({})),
    "bbs_read": ("Read a BBS board: its newest posts, or one whole thread. Each post shows id, thread, "
                 "local time, author member and body. A message split over several posts is shown joined, with a "
                 "warning if a part is missing; raw=true shows the stored posts. "
                 "board.worklog is where agent hand-offs go.",
                 _schema({"board": {"type": "string", "default": "board.worklog"},
                          "last": {"type": "integer", "minimum": 1, "maximum": 200, "default": 20},
                          "thread": {"type": "integer", "minimum": 1},
                          "raw": {"type": "boolean", "default": False}})),
    "bbs_post": ("Open a new BBS thread as this server's member. Subject <=160 bytes, one line. A body "
                 "over 240 bytes is sent as up to 8 labelled parts (about 1,600 bytes); keep it short anyway. For a hand-off use subject 'HANDOFF <lane> -> <member>' on board.worklog; "
                 "put detail in a file or lane doc and post a pointer.",
                 _schema({"board": {"type": "string", "default": "board.worklog"},
                          "subject": {"type": "string"}, "body": {"type": "string"}},
                         ["subject", "body"])),
    "bbs_reply": ("Reply in a BBS thread as this server's member . A body over 240 bytes is sent "
                  "as up to 8 labelled parts. "
                  "Reply 'ACK' to accept a hand-off addressed to you. If a send stopped half way, set parent to "
                  "the message's first post, give the same whole body, and from_part as the error says.",
                  _schema({"parent": {"type": "integer", "minimum": 1}, "body": {"type": "string"},
                           "from_part": {"type": "integer", "minimum": 2}},
                          ["parent", "body"])),
    "handoff_status": ("List hand-offs on board.worklog that are still waiting for an ACK "
                       "(add all=true for ACKed ones too). Runs tools/bbs/handoff_status.py on this machine.",
                       _schema({"member": {"type": "string"},
                                "hours": {"type": "number", "default": 24},
                                "all": {"type": "boolean", "default": False}})),
    "list_logs": ("List the newest log/report files under tmp/ and dottalkpp/data/tmp/ (check-script "
                  "transcripts, regression logs). Optional case-insensitive name filter.",
                  _schema({"contains": {"type": "string"},
                           "limit": {"type": "integer", "minimum": 1, "maximum": 200, "default": 30}})),
    "read_log": ("Read a log file under tmp/ or dottalkpp/data/tmp/ (path relative to the repo root, as "
                 "list_logs prints it). Returns the last tail_lines lines (0 = whole file, capped).",
                 _schema({"path": {"type": "string"},
                          "tail_lines": {"type": "integer", "minimum": 0, "default": 200}}, ["path"])),
    "read_repo_file": ("Read a tracked text file of the x64base repository (path relative to the repo "
                       "root). Untracked files, .git, the identity catalog and credential files are refused.",
                       _schema({"path": {"type": "string"},
                                "max_bytes": {"type": "integer", "minimum": 1, "maximum": READ_MAX,
                                              "default": 60000}}, ["path"])),
}
WRITE_TOOLS = {"bbs_post", "bbs_reply"}


class Refused(Exception):
    """A call the server will not make; reported to the client as a tool error."""


# ------------------------------------------------------------------ server
class Server:
    def __init__(self, member: str, root: Path = REPO, read_only: bool = False,
                 host: str = bw.HOST, port: int = bw.PORT, client_factory=None, log_dir: Path | None = None):
        self.member = bw.check_member(member)
        self.root = root.resolve()
        self.read_only = read_only
        self.host, self.port = host, port
        self.client_factory = client_factory or (lambda: bw.client_for(self.member, host=self.host, port=self.port))
        base = log_dir or Path(os.environ.get("LOCALAPPDATA") or os.path.expanduser("~/.local/share")) / "x64base" / "mcp"
        self.audit = base / f"x64base_mcp_{self.member}.log"

    # -- MCP methods
    def tools(self) -> list[dict]:
        return [{"name": n, "description": d, "inputSchema": s}
                for n, (d, s) in TOOLS.items() if not (self.read_only and n in WRITE_TOOLS)]

    def handle(self, msg: dict) -> dict | None:
        mid, method, params = msg.get("id"), msg.get("method"), msg.get("params") or {}
        if mid is None:          # notification (notifications/initialized, cancelled): no reply
            return None
        try:
            if method == "initialize":
                want = params.get("protocolVersion")
                result = {"protocolVersion": want if want in PROTOCOLS else PROTOCOLS[0],
                          "capabilities": {"tools": {"listChanged": False}},
                          "serverInfo": {"name": SERVER_NAME, "version": SERVER_VERSION},
                          "instructions": f"x64base BBS and logs on this machine, acting as {self.member}. "
                                          "Read board.worklog at session start and ACK hand-offs addressed to you."}
            elif method == "ping":
                result = {}
            elif method == "tools/list":
                result = {"tools": self.tools()}
            elif method == "tools/call":
                result = self.call(params.get("name", ""), params.get("arguments") or {})
            else:
                return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": f"method not found: {method}"}}
        except Exception as e:   # protocol-level failure
            return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32603, "message": f"{type(e).__name__}: {e}"}}
        return {"jsonrpc": "2.0", "id": mid, "result": result}

    def call(self, name: str, args: dict) -> dict:
        names = {t["name"] for t in self.tools()}
        try:
            if name not in names:
                raise Refused(f"unknown tool {name!r}" + (" (server started --read-only)" if name in WRITE_TOOLS else ""))
            text = getattr(self, "t_" + name)(**args)
            self._audit(name, args, "ok")
            return {"content": [{"type": "text", "text": text}], "isError": False}
        except TypeError as e:
            err = f"bad arguments: {e}"
        except (Refused, ValueError, PermissionError, FileNotFoundError, bw.BbsError) as e:
            err = f"REFUSED: {e}"
        except OSError as e:
            err = f"UNREACHABLE: dottalk_bbsd at {self.host}:{self.port} ({e}). Is the DotTalkBBSD task running?"
        self._audit(name, args, err)
        return {"content": [{"type": "text", "text": err}], "isError": True}

    def _audit(self, name: str, args: dict, outcome: str) -> None:
        try:
            self.audit.parent.mkdir(parents=True, exist_ok=True)
            brief = {k: (v[:80] if isinstance(v, str) else v) for k, v in args.items()}
            with self.audit.open("a", encoding="utf-8") as f:
                f.write(json.dumps({"at": dt.datetime.now().isoformat(timespec="seconds"),
                                    "member": self.member, "tool": name, "args": brief,
                                    "outcome": outcome[:200]}) + "\n")
        except OSError:
            pass

    # -- BBS tools
    def t_bbs_boards(self) -> str:
        bs = self.client_factory().boards()
        return "\n".join(f"{b['board']} post={b['post']} {b['name']}" for b in bs) or "(no boards)"

    def t_bbs_read(self, board: str = "board.worklog", last: int = 20, thread: int | None = None,
                   raw: bool = False) -> str:
        c = self.client_factory()
        posts = (c.read if raw else c.read_messages)(board=board, thread=thread, last=None if thread else max(1, min(int(last), 200)))
        if not posts:
            return f"(no posts on {board})"
        out = []
        for p in posts:
            when = dt.datetime.fromtimestamp(int(p.get("at", 0))).strftime("%Y-%m-%d %H:%M")
            out.append(f"#{p['id']} thr={p['thread']} {when} {p['by']}{' [closed]' if p.get('closed') else ''}"
                       f"{bp.parts_note(p)}: {p['body']}")
        return "\n".join(out)

    def t_bbs_post(self, subject: str, body: str, board: str = "board.worklog") -> str:
        ids = self.client_factory().post_message(subject, body, board=board)
        return f"posted #{ids[0]} to {board} as {self.member}{self._ids_note(ids)}"

    @staticmethod
    def _ids_note(ids: list[int]) -> str:
        return "" if len(ids) == 1 else f" in {len(ids)} parts ({', '.join(f'#{i}' for i in ids)})"

    def t_bbs_reply(self, parent: int, body: str, from_part: int | None = None) -> str:
        c = self.client_factory()
        ids = c.reply_message(int(parent), body) if from_part is None else c.resume_message(int(parent), body, from_part)
        return f"replied #{ids[0]} in reply to #{parent} as {self.member}{self._ids_note(ids)}"

    def t_handoff_status(self, member: str | None = None, hours: float = 24, all: bool = False) -> str:  # noqa: A002
        cmd = [sys.executable, str(self.root / "tools" / "bbs" / "handoff_status.py"), "--root", str(self.root),
               "--hours", str(float(hours))]
        if member:
            if not bw.MEMBER_RE.fullmatch(member):
                raise Refused(f"not a member key: {member!r}")
            cmd += ["--member", member]
        if all:
            cmd.append("--all")
        r = subprocess.run(cmd, cwd=self.root, capture_output=True, text=True, timeout=180)
        out = (r.stdout + ("\n" + r.stderr if r.stderr.strip() else "")).strip()
        return out[-READ_MAX:] or f"(handoff_status.py exit {r.returncode}, no output)"

    # -- file tools
    def _confined(self, rel: str, roots: tuple[str, ...]) -> Path:
        if not rel or "\x00" in rel:
            raise Refused("empty path")
        p = (self.root / rel.replace("\\", "/")).resolve()
        for r in roots:
            base = (self.root / r).resolve()
            if p == base or base in p.parents:
                return p
        raise Refused(f"{rel} is outside {', '.join(roots)}")

    def t_list_logs(self, contains: str = "", limit: int = 30) -> str:
        found = []
        for r in LOG_ROOTS:
            base = (self.root / r)
            if not base.is_dir():
                continue
            for f in base.rglob("*"):
                if f.is_file() and f.suffix.lower() in LOG_EXT and contains.lower() in f.name.lower():
                    try:
                        found.append((f.stat().st_mtime, f.stat().st_size, f))
                    except OSError:
                        pass
        found.sort(key=lambda t: t[0], reverse=True)
        lines = [f"{dt.datetime.fromtimestamp(m).strftime('%Y-%m-%d %H:%M')} {s:>10} "
                 f"{f.relative_to(self.root).as_posix()}" for m, s, f in found[:max(1, min(int(limit), 200))]]
        return "\n".join(lines) or "(no matching logs)"

    def t_read_log(self, path: str, tail_lines: int = 200) -> str:
        p = self._confined(path, LOG_ROOTS)
        if p.suffix.lower() not in LOG_EXT:
            raise Refused(f"{path}: only {', '.join(sorted(LOG_EXT))} files")
        if not p.is_file():
            raise FileNotFoundError(f"{path} does not exist")
        data = p.read_bytes()
        text = data.decode("utf-8-sig", errors="replace") if not data.startswith(b"\xff\xfe") else data.decode("utf-16", errors="replace")
        if tail_lines:
            text = "\n".join(text.splitlines()[-int(tail_lines):])
        return text[-READ_MAX:]

    def t_read_repo_file(self, path: str, max_bytes: int = 60000) -> str:
        rel = path.replace("\\", "/").lstrip("/")
        p = self._confined(rel, ("",))
        relp = p.relative_to(self.root).as_posix()
        if any(relp == d.rstrip("/") or relp.startswith(d.rstrip("/") + "/") for d in REPO_DENY) \
                or relp.lower().endswith(REPO_DENY_SUFFIX):
            raise Refused(f"{relp} is not served (identity, credentials, .git, venv)")
        r = subprocess.run(["git", "-C", str(self.root), "ls-files", "--error-unmatch", "--", relp],
                           capture_output=True, text=True, timeout=30)
        if r.returncode != 0:
            raise Refused(f"{relp} is not a tracked file")
        data = p.read_bytes()[:max(1, min(int(max_bytes), READ_MAX))]
        if b"\x00" in data[:4096]:
            raise Refused(f"{relp} looks binary")
        return data.decode("utf-8", errors="replace")


# ------------------------------------------------------------------ stdio loop
def serve(server: Server, stdin=None, stdout=None) -> None:
    stdin = stdin or sys.stdin
    stdout = stdout or sys.stdout
    for line in stdin:
        line = line.strip()
        if not line:
            continue
        try:
            msg = json.loads(line)
        except json.JSONDecodeError as e:
            stdout.write(json.dumps({"jsonrpc": "2.0", "id": None,
                                     "error": {"code": -32700, "message": f"parse error: {e}"}}) + "\n")
            stdout.flush()
            continue
        batch = msg if isinstance(msg, list) else [msg]
        replies = [r for r in (server.handle(m) for m in batch if isinstance(m, dict)) if r is not None]
        for r in replies:
            stdout.write(json.dumps(r, ensure_ascii=False) + "\n")
        stdout.flush()


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--member", required=True, help="the member this client acts as, e.g. member.ai.codex.local")
    ap.add_argument("--read-only", action="store_true", help="no bbs_post / bbs_reply")
    ap.add_argument("--root", type=Path, default=REPO)
    ap.add_argument("--host", default=bw.HOST)
    ap.add_argument("--port", type=int, default=bw.PORT)
    ap.add_argument("--self-test", action="store_true", help="check the token file and the daemon, then exit")
    args = ap.parse_args(argv)
    try:
        server = Server(args.member, root=args.root, read_only=args.read_only, host=args.host, port=args.port)
        if args.self_test:
            bw.load_token(args.member)
            n = len(server.client_factory().read(board="board.worklog", last=1))
            print(f"SELF-TEST PASS: {args.member} token found, daemon {args.host}:{args.port} answered READ ({n} post)")
            return 0
    except Exception as e:
        print(f"x64base_mcp: {type(e).__name__}: {e}", file=sys.stderr)
        return 3
    if hasattr(sys.stdin, "reconfigure"):
        sys.stdin.reconfigure(encoding="utf-8")
        sys.stdout.reconfigure(encoding="utf-8", newline="\n")
    serve(server)
    return 0


if __name__ == "__main__":
    sys.exit(main())
