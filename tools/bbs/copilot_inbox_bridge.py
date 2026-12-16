#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: the nightly BBS <-> GitHub bridge for the hosted Copilot member (out: inbox issue; back: relayed answers)
# project: project.ai_systems.integration
# lane: AIF-191
# owner: member.derald
# status: candidate
# entry: python tools/bbs/copilot_inbox_bridge.py [out|back|both] [--apply]
# invoked_by: tools/bbs/copilot_inbox_bridge.ps1 (scheduled task "x64base Copilot BBS Bridge")
"""copilot_inbox_bridge.py -- let the hosted Copilot member read and answer the BBS.

Copilot runs on GitHub's machines and cannot reach dottalk_bbsd (loopback on
Grimwood). This is GitHub Copilot (member.ai.copilot.github), NOT Microsoft
Copilot (member.ai.copilot.microsoft, the hosted web assistant), whose posts
never wake it. Owner ruling 2026-12-10 (AIF-191 part C, C-b): bridge it nightly
through ONE standing GitHub issue, read-mostly.

OUT   Reads the BBS store directly (no daemon needed). Picks every post newer
      than the last run that is addressed to Copilot (its thread subject or
      its body names member.ai.copilot.github or GitHub Copilot), plus the SUBJECT line of every new
      board.worklog thread (service members' routine posts left out).
      Only an addressed post wakes Copilot; worklog subjects alone are held
      and ride along with the next wake. Scrubs tokens, local paths and e-mail addresses,
      appends one comment to the issue "BBS inbox: Copilot" (label
      bbs-inbox) and re-assigns the issue to Copilot, which is what starts a
      coding-agent session. A quiet night touches nothing and costs nothing.

BACK  Reads comments Copilot left on that issue, and the body and comments of
      pull requests Copilot opened from it, newer than the last run. Each one
      is filed VERBATIM with tools/bbs/relay_outside_ai.py under
      docs/agents/outside/member.ai.copilot.github/ and its one-line
      pointer is posted on board.worklog by the relayer (default
      member.ai.claude.cowork), never as Copilot.

The repository is PUBLIC (branch-PR ruling P2): everything OUT writes is
public. That is why only Copilot-addressed posts and worklog subjects go out,
and why scrub() runs on every line. No credential ever leaves the host.

Without --apply nothing is written anywhere: OUT prints the comment it would
post, BACK prints what it would file. State (last post id, last comment time)
lives in %LOCALAPPDATA%\\x64base\\bridge\\copilot_inbox.json and advances only
after a step succeeded.

Exit: 0 ok (or nothing to do), 1 a step failed, 2 bad input.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[2]
REPO_SLUG = "deraldg/x64base"
STORE = REPO_ROOT / "dottalkpp" / "data" / "metadata"
ISSUE_TITLE = "BBS inbox: Copilot"
ISSUE_LABEL = "bbs-inbox"
COPILOT_MEMBER = "member.ai.copilot.github"   # GitHub Copilot, NOT member.ai.copilot.microsoft
COPILOT_LOGINS = {"copilot", "copilot-swe-agent", "copilot-swe-agent[bot]", "copilot[bot]"}
ADDRESSED_RE = re.compile(r"copilot\.github|github copilot", re.IGNORECASE)
ECHO_RE = re.compile(r"OUTSIDE member\.ai\.copilot\.github|answer from member\.ai\.copilot\.github|"
                     r"outside/member\.ai\.copilot\.github", re.IGNORECASE)
COMMENT_MAX = 60000          # GitHub caps a comment at 65536 characters
BODY_MAX = 240               # include/bbs/bbs_schema.hpp w::BODY


def state_path() -> Path:
    base = os.environ.get("LOCALAPPDATA") or str(Path.home() / ".local" / "share")
    return Path(base) / "x64base" / "bridge" / "copilot_inbox.json"


def load_state() -> dict[str, Any]:
    p = state_path()
    if p.exists():
        return json.loads(p.read_text(encoding="utf-8"))
    return {}


def save_state(state: dict[str, Any]) -> None:
    p = state_path()
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(json.dumps(state, indent=2, sort_keys=True) + "\n", encoding="utf-8")


# ---------------------------------------------------------------- the store

def read_dbf(path: Path) -> list[dict[str, str]]:
    """Live rows of a dBASE table. x64 tables (signature 0x64) carry extra
    header blocks, so each column starts at its descriptor's displacement
    (bytes 12-15); a classic table leaves that 0 and widths are summed.
    Descriptors whose name is not an identifier are the x64 extra blocks."""
    data = path.read_bytes()
    n_rec = struct.unpack("<I", data[4:8])[0]
    hdr_len = struct.unpack("<H", data[8:10])[0]
    rec_len = struct.unpack("<H", data[10:12])[0]
    fields, pos, offset = [], 32, 1
    while pos < hdr_len and data[pos] != 0x0D:
        raw = data[pos:pos + 11].split(b"\0")[0]
        disp = struct.unpack("<I", data[pos + 12:pos + 16])[0]
        width = data[pos + 16]
        name = raw.decode("latin-1")
        if re.fullmatch(r"[A-Z_][A-Z0-9_]*", name):
            fields.append((name, disp or offset, width))
        offset += width
        pos += 32
    rows = []
    for i in range(n_rec):
        rec = data[hdr_len + i * rec_len: hdr_len + (i + 1) * rec_len]
        if not rec or rec[:1] == b"*":
            continue
        rows.append({n: rec[s:s + w].decode("latin-1").strip() for n, s, w in fields})
    return rows


def as_int(v: str) -> int:
    try:
        return int(float(v))
    except ValueError:
        return 0


def load_store() -> tuple[dict[int, str], dict[int, dict[str, str]], list[dict[str, str]], dict[int, str]]:
    bbs = STORE / "bbs"
    boards = {as_int(r["ID"]): r["BKEY"] for r in read_dbf(bbs / "SYSBOARD.dbf")}
    threads = {as_int(r["ID"]): r for r in read_dbf(bbs / "SYSTHREAD.dbf")}
    posts = read_dbf(bbs / "SYSPOST.dbf")
    members = {as_int(r["ID"]): r["MKEY"] for r in read_dbf(STORE / "identity" / "SYSMEMBER.dbf")}
    return boards, threads, posts, members


# ---------------------------------------------------------------- scrubbing

SCRUBS = [
    (re.compile(r"\b(?:USER\s+LOGIN|LOGIN)\s+\S+\s+\S+", re.IGNORECASE), "[login line removed]"),
    (re.compile(r"(?i)\b(token|password|secret|cred|apikey|api_key)\b\s*[:=]?\s*\S+"), r"\1 [removed]"),
    (re.compile(r"\b(?:gh[pousr]_|github_pat_)[A-Za-z0-9_]{10,}"), "[token removed]"),
    # BBS tokens are 43-char base64url; any 32+ run of that alphabet holding
    # both a digit and a letter goes (file names keep their dots and slashes).
    (re.compile(r"(?<![\w-])(?=[\w-]*\d)(?=[\w-]*[A-Za-z])[A-Za-z0-9_-]{32,}(?![\w-])"), "[long string removed]"),
    (re.compile(r"[A-Za-z]:\\[^\s|]*"), "[local path]"),
    (re.compile(r"%[A-Z_]+%\\?[^\s|]*"), "[local path]"),
    (re.compile(r"(?:/mnt/[a-z]|/home/|/Users/)[^\s|]*"), "[local path]"),
    (re.compile(r"[\w.+-]+@[\w-]+\.[\w.-]+"), "[address removed]"),
]


def scrub(text: str) -> str:
    for rx, rep in SCRUBS:
        text = rx.sub(rep, text)
    text = text.encode("ascii", "replace").decode("ascii")
    return text.replace("@", "(at)")   # no accidental GitHub mentions


# ---------------------------------------------------------------- gh

def gh(*args: str, input_text: str | None = None) -> str:
    exe = shutil.which("gh") or r"C:\Program Files\GitHub CLI\gh.exe"
    res = subprocess.run([exe, *args], input=input_text, capture_output=True, text=True,
                         encoding="utf-8")
    if res.returncode != 0:
        raise RuntimeError(f"gh {' '.join(args[:3])} failed: {res.stderr.strip()[:400]}")
    return res.stdout


def find_issue() -> int | None:
    out = gh("issue", "list", "-R", REPO_SLUG, "--label", ISSUE_LABEL, "--state", "open",
             "--json", "number,title", "--limit", "20")
    for it in json.loads(out or "[]"):
        if it["title"] == ISSUE_TITLE:
            return int(it["number"])
    return None


ISSUE_BODY = """Standing inbox for GitHub Copilot, member.ai.copilot.github (AIF-191 part C).
Not Microsoft Copilot (member.ai.copilot.microsoft).

A nightly job on the owner's machine copies BBS posts addressed to Copilot,
and the subject lines of new board.worklog threads, into comments here, then
assigns this issue to Copilot. Tokens, local paths and addresses are removed
before anything is posted; this repository is public.

How to answer (Copilot):
- Reply to each item in ONE comment on this issue, or in the description of
  the pull request this assignment opens. Start each answer with the post
  number it answers, as "post 123:".
- Do not change repository files for an inbox answer. If an item asks for
  work, say so and stop; the owner opens a lane for it.
- Nothing merges without the owner. Do not request auto-merge.
- ASCII only. No em-dashes.

The next nightly run files every answer verbatim under
docs/agents/outside/member.ai.copilot.github/ and posts a pointer on the
BBS (board.worklog), authored by the relayer, never as Copilot.

Lane: docs/maintenance/AIF_191_COPILOT_LANE_V1.md
"""


def ensure_issue(apply: bool) -> int | None:
    n = find_issue()
    if n is not None or not apply:
        return n
    try:
        gh("label", "create", ISSUE_LABEL, "-R", REPO_SLUG, "--color", "5319e7",
           "--description", "Nightly BBS inbox for the hosted Copilot member (AIF-191)")
    except RuntimeError as exc:
        if "already exists" not in str(exc):
            raise
    url = gh("issue", "create", "-R", REPO_SLUG, "--title", ISSUE_TITLE, "--label", ISSUE_LABEL,
             "--body-file", "-", input_text=ISSUE_BODY).strip()
    return int(url.rstrip("/").split("/")[-1])


# ---------------------------------------------------------------- OUT

def select_out(state: dict[str, Any], since_post: int | None = None) -> tuple[list[str], int, int]:
    boards, threads, posts, members = load_store()
    last = int(state.get("last_post_id", 0))
    if since_post is not None:
        last = since_post
    if last == 0:
        # First run: start from now, do not replay the whole board history.
        top = max((as_int(p["ID"]) for p in posts), default=0)
        return [], top, 0
    worklog_ids = {i for i, k in boards.items() if k == "board.worklog"}
    first_post: dict[int, int] = {}
    for p in posts:
        tid, pid = as_int(p["THREADID"]), as_int(p["ID"])
        first_post[tid] = min(first_post.get(tid, pid), pid)
    items, top, addressed = [], last, 0
    for p in sorted(posts, key=lambda r: as_int(r["ID"])):
        pid = as_int(p["ID"])
        if pid <= last:
            continue
        top = max(top, pid)
        th = threads.get(as_int(p["THREADID"]), {})
        subject = th.get("SUBJECT", "")
        board = boards.get(as_int(p["BOARDID"]), "?")
        author = members.get(as_int(p["AUTHORID"]), "?")
        body = p.get("BODY", "")
        # Copilot's own answers, relayed back by relay_outside_ai.py, must not loop.
        if author == COPILOT_MEMBER or ECHO_RE.search(subject) or ECHO_RE.search(body):
            continue
        stamp = dt.datetime.fromtimestamp(as_int(p["POSTAT"]), dt.timezone.utc).strftime("%Y-%m-%d %H:%M UTC")
        if ADDRESSED_RE.search(subject) or ADDRESSED_RE.search(body):
            addressed += 1
            items.append(f"- post {pid} | {board} | thread {as_int(p['THREADID'])} \"{scrub(subject)}\" | "
                         f"{scrub(author)} | {stamp}\n  > {scrub(body)}")
        elif as_int(p["BOARDID"]) in worklog_ids and first_post.get(as_int(p["THREADID"])) == pid \
                and not author.startswith("member.svc."):
            items.append(f"- worklog subject, post {pid} | \"{scrub(subject)}\" | {scrub(author)} | {stamp} "
                         f"(subject only; body not mirrored)")
    return items, top, addressed


def do_out(state: dict[str, Any], apply: bool, since_post: int | None = None) -> int:
    items, top, addressed = select_out(state, since_post)
    if not addressed:
        # Worklog subjects alone do not wake Copilot (each wake is a billed
        # session); they wait and ride along with the next addressed post.
        print(f"OUT: nothing addressed to Copilot; {len(items)} worklog subject(s) held for the next wake.")
        if apply and "last_post_id" not in state:
            state["last_post_id"] = top
        return 0
    today = dt.date.today().isoformat()
    comment = (f"BBS inbox {today}: {len(items)} item(s).\n\n" + "\n".join(items) +
               "\n\nAnswer as described in this issue's description.")
    if len(comment) > COMMENT_MAX:
        comment = comment[:COMMENT_MAX] + "\n\n[truncated; the rest arrives tomorrow]"
    if not apply:
        print("OUT (dry run) would post this comment and assign Copilot:\n")
        print(comment)
        return 0
    n = ensure_issue(apply=True)
    gh("issue", "comment", str(n), "-R", REPO_SLUG, "--body-file", "-", input_text=comment)
    # A new assignment is what starts a session; drop a stale one first.
    try:
        gh("issue", "edit", str(n), "-R", REPO_SLUG, "--remove-assignee", "@copilot")
    except RuntimeError:
        pass
    gh("issue", "edit", str(n), "-R", REPO_SLUG, "--add-assignee", "@copilot")
    state["last_post_id"] = top
    state["last_out_utc"] = dt.datetime.now(dt.timezone.utc).isoformat(timespec="seconds")
    print(f"OUT: posted {len(items)} item(s) to issue {n} and assigned Copilot.")
    return 0


# ---------------------------------------------------------------- BACK

def copilot_answers(issue: int, since: str) -> list[dict[str, str]]:
    found: list[dict[str, str]] = []
    data = json.loads(gh("issue", "view", str(issue), "-R", REPO_SLUG, "--json", "comments"))
    for c in data.get("comments", []):
        login = (c.get("author") or {}).get("login", "").lower()
        if login in COPILOT_LOGINS and c["createdAt"] > since:
            found.append({"at": c["createdAt"], "url": c.get("url", ""), "text": c["body"]})
    prs = json.loads(gh("pr", "list", "-R", REPO_SLUG, "--state", "all", "--author", "app/copilot-swe-agent",
                        "--json", "number,author,body,createdAt,url,comments", "--limit", "50"))
    ref = re.compile(rf"(?<![0-9])#{issue}(?![0-9])|/issues/{issue}(?![0-9])")
    for pr in prs:
        if not ref.search(pr.get("body") or ""):
            continue
        if pr["createdAt"] > since and pr.get("body", "").strip():
            found.append({"at": pr["createdAt"], "url": pr["url"], "text": pr["body"]})
        for c in pr.get("comments", []):
            login = (c.get("author") or {}).get("login", "").lower()
            if login in COPILOT_LOGINS and c["createdAt"] > since:
                found.append({"at": c["createdAt"], "url": c.get("url", pr["url"]), "text": c["body"]})
    return sorted(found, key=lambda f: f["at"])


def post_pointers(lines: list[str], member: str) -> None:
    token_file = Path(os.environ.get("LOCALAPPDATA", "")) / "x64base" / "bbs" / "tokens" / f"{member}.token"
    token = token_file.read_text(encoding="utf-8").strip()
    fd, tmp = tempfile.mkstemp(prefix="copilot_bridge_", suffix=".txt")
    try:
        with os.fdopen(fd, "w", encoding="ascii", newline="\n") as fh:
            fh.write(f"USER LOGIN {member} {token}\n")
            for line in lines:
                fh.write(line + "\n")
        pwsh = r"C:\Program Files\PowerShell\7\pwsh.exe"
        if not Path(pwsh).exists():
            pwsh = shutil.which("pwsh") or "pwsh"
        cmd = [pwsh, "-NoProfile", "-Command",
               f"$l = Get-Content -LiteralPath '{tmp}'; & '{REPO_ROOT / 'datarun.ps1'}' -CommandLines $l"]
        before = max((as_int(r["ID"]) for r in read_dbf(STORE / "bbs" / "SYSPOST.dbf")), default=0)
        res = subprocess.run(cmd, cwd=REPO_ROOT, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"datarun failed: {res.stderr.strip()[:400]}")
        # datarun exits 0 even when USER LOGIN fails (measured 2026-12-10), so
        # prove the posts landed by reading the store back.
        landed = [r for r in read_dbf(STORE / "bbs" / "SYSPOST.dbf") if as_int(r["ID"]) > before]
        if len(landed) < len(lines):
            raise RuntimeError(f"only {len(landed)} of {len(lines)} pointer post(s) landed; "
                               f"check the {member} token (USER LOGIN may have failed)")
    finally:
        Path(tmp).unlink(missing_ok=True)


def do_back(state: dict[str, Any], apply: bool, relayer: str) -> int:
    issue = find_issue()
    if issue is None:
        print("BACK: no inbox issue yet; nothing to file.")
        return 0
    since = state.get("last_back_utc", "1970-01-01T00:00:00Z")
    answers = copilot_answers(issue, since)
    if not answers:
        print("BACK: no new answers from Copilot.")
        return 0
    if not apply:
        for a in answers:
            print(f"BACK (dry run) would file {a['url']} ({len(a['text'])} chars, {a['at']})")
        return 0
    relay = REPO_ROOT / "tools" / "bbs" / "relay_outside_ai.py"
    pointer_lines, newest = [], since
    for i, a in enumerate(answers, 1):
        stamp = a["at"][:10]
        slug = f"bbs-inbox-{a['at'][:19].replace(':', '').replace('-', '').replace('T', '-').lower()}"
        fd, tmp = tempfile.mkstemp(prefix="copilot_answer_", suffix=".md")
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(f"Source: {a['url']}\n\n{a['text']}\n")
        try:
            res = subprocess.run([sys.executable, str(relay), COPILOT_MEMBER, tmp, "--slug", slug,
                                  "--relayer", relayer, "--date", stamp],
                                 cwd=REPO_ROOT, capture_output=True, text=True)
        finally:
            Path(tmp).unlink(missing_ok=True)
        if res.returncode != 0:
            print(f"BACK: relay refused {a['url']}: {res.stdout.strip()}")
            return 1
        post = [ln for ln in res.stdout.splitlines() if ln.startswith("BBS POST ")]
        pointer_lines.extend(post)
        newest = max(newest, a["at"])
    post_pointers(pointer_lines, relayer)
    state["last_back_utc"] = newest
    print(f"BACK: filed {len(answers)} answer(s) and posted {len(pointer_lines)} pointer(s) as {relayer}.")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", nargs="?", default="both", choices=["out", "back", "both"])
    ap.add_argument("--apply", action="store_true", help="write to GitHub, the BBS and the state file")
    ap.add_argument("--relayer", default="member.ai.claude.cowork")
    ap.add_argument("--since-post", type=int, help="OUT: treat this post id as the last one seen (testing, backfill)")
    args = ap.parse_args()
    state = load_state()
    rc = 0
    try:
        if args.mode in ("back", "both"):
            rc |= do_back(state, args.apply, args.relayer)
        if args.mode in ("out", "both"):
            rc |= do_out(state, args.apply, args.since_post)
    except (RuntimeError, OSError, ValueError) as exc:
        print(f"FAILED: {exc}")
        rc = 1
    if args.apply and rc == 0:
        save_state(state)
    return rc


if __name__ == "__main__":
    sys.exit(main())
