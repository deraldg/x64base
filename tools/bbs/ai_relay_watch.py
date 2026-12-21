#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: the web-AI drop folder watcher (relay route 3, ruling RL-f)
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/bbs/ai_relay_watch.py setup|run|status [--dry-run] [--no-bbs]
# invoked_by: the "x64base AI Relay" scheduled task (tools/bbs/register_ai_relay.ps1), manual
"""ai_relay_watch.py -- file web-AI answers the owner saves into a drop folder.

A hosted web AI (ChatGPT, Microsoft Copilot, Gemini, hosted Grok) cannot reach the
BBS. Before this, the owner pasted its answer into a Claude thread and a thread ran
relay_outside_ai.py. Now he saves the answer as one file:

    %USERPROFILE%\\Downloads\\ai-relay\\<ai>\\<slug>.txt        new board thread
    %USERPROFILE%\\Downloads\\ai-relay\\<ai>\\t<N>-<slug>.txt   reply in board thread N

<ai> is chatgpt, copilot, gemini or grok (or the full member key). Every couple of
minutes this script files each settled file VERBATIM, with relay_outside_ai.py's
provenance header, under dottalkpp/data/tmp/ai-relay/<member>/<date>_<slug>.md
(gitignored; the MCP server's read_log can read it), posts the pointer on
board.worklog as a service member (never the owner, never the AI), and moves the
source to <ai>\\done\\. A refused file goes to <ai>\\failed\\ with a .why.txt beside it.
A thread that wants the answer in the tree lands it in its own PR with
relay_outside_ai.py, as before.

Outbound: threads may leave a prompt (plus its context cookie) in <ai>\\outbox\\ for
the owner to copy; this script never reads or changes outbox.

Off switch: %LOCALAPPDATA%\\x64base\\ai_relay\\PAUSE. Exit: 0 ok, 2 bad setup, 3 a file
was refused, 4 a post failed (the file is filed; the post is retried next run).
Stdlib only.
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import re
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import relay_outside_ai as roa  # noqa: E402

ALIASES = {"chatgpt": "member.ai.chatgpt.openai", "copilot": "member.ai.copilot.microsoft",
           "gemini": "member.ai.gemini.google", "grok": "member.ai.grok.xai"}
# GitHub Copilot is hosted too, but it has its own nightly bridge (AIF-191).
WEB_MEMBERS = set(ALIASES.values())
POSTER = "member.svc.passes"
BOARD = "board.worklog"
PASS_ID = "PASS.AIRELAY"
EXTS = (".txt", ".md")
NAME_RE = re.compile(r"^(?:t(\d{1,9})-)?(.+)$")
SETTLE_S = 20
MAX_BYTES = 2 * 1024 * 1024


def drop_root() -> Path:
    base = os.environ.get("X64BASE_AI_RELAY_DROP") or os.path.join(
        os.environ.get("USERPROFILE") or os.path.expanduser("~"), "Downloads", "ai-relay")
    return Path(base)


def state_dir() -> Path:
    base = os.environ.get("X64BASE_AI_RELAY_STATE") or os.path.join(
        os.environ.get("LOCALAPPDATA") or os.path.expanduser("~/.local/share"), "x64base", "ai_relay")
    return Path(base)


def load_state(sd: Path) -> dict:
    p = sd / "state.json"
    return json.loads(p.read_text(encoding="utf-8")) if p.is_file() else {"items": {}}


def save_state(sd: Path, st: dict) -> None:
    sd.mkdir(parents=True, exist_ok=True)
    tmp = sd / "state.json.tmp"
    tmp.write_text(json.dumps(st, indent=1), encoding="utf-8")
    os.replace(tmp, sd / "state.json")


def member_of(folder: str) -> str | None:
    f = folder.lower()
    if f in ALIASES:
        return ALIASES[f]
    return f if f in WEB_MEMBERS else None


def parse_name(stem: str) -> tuple[int | None, str]:
    """'t542-Review of R4' -> (542, 'review-of-r4'). Raises ValueError for no usable slug."""
    m = NAME_RE.match(stem.strip())
    thread = int(m.group(1)) if m.group(1) else None
    slug = re.sub(r"[^a-z0-9]+", "-", m.group(2).lower()).strip("-")[:49].strip("-")
    if not roa.SLUG_RE.fullmatch(slug or ""):
        raise ValueError(f"no usable topic in the file name {stem!r}; name it like review-r4.txt")
    return thread, slug


def read_text(p: Path) -> str:
    raw = p.read_bytes()
    if raw[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return raw.decode("utf-16")
    try:
        return raw.decode("utf-8-sig")
    except UnicodeDecodeError:
        return raw.decode("cp1252", errors="replace")


def settled(p: Path, settle: float, now: float) -> bool:
    return now - p.stat().st_mtime >= settle


def target_for(root: Path, member: str, date: str, slug: str) -> Path:
    base = root / "dottalkpp" / "data" / "tmp" / "ai-relay" / member
    t = base / f"{date}_{slug}.md"
    n = 2
    while t.exists():
        t = base / f"{date}_{slug}-{n}.md"
        n += 1
    return t


def move_aside(p: Path, sub: str, stamp: str) -> Path:
    d = p.parent / sub
    d.mkdir(exist_ok=True)
    dest = d / f"{stamp}_{p.name}"
    os.replace(p, dest)
    return dest


def post_pointer(member: str, thread: int | None, subject: str, body: str, dry: bool,
                 client_factory=None) -> tuple[bool, str]:
    """-> (done, status line). done is False only when a retry could succeed."""
    import bbs_wire as bw
    if dry:
        return True, f"bbs: DRY RUN -- would {'reply in ' + str(thread) if thread else 'post'} as {member}"
    try:
        tok = bw.token_path(member)
        if not tok.is_file():
            return True, f"bbs: SKIPPED -- no token for {member} at {tok} (owner mints it with USER TOKEN {member})"
        factory = client_factory or bw.BbsClient
        client = factory(member, tok.read_text(encoding="utf-8").strip(), board=BOARD)
        pid = client.reply(thread, body) if thread else client.post(subject, body)
        return True, f"bbs: {'replied' if thread else 'posted'} #{pid} as {member}"
    except (OSError, ConnectionError) as e:       # daemon down: retry next run
        return False, f"bbs: FAILED (will retry) -- {type(e).__name__}: {e}"
    except Exception as e:                        # refused (permission, bad thread): do not loop
        return True, f"bbs: REFUSED -- {type(e).__name__}: {e}"


def ledger(root: Path, item: dict, dry: bool) -> str:
    """One SYSPASSRUN row through the AIF-193 Store (dogfood); best effort."""
    try:
        sys.path.insert(0, str(ROOT / "tools" / "passes"))
        import run_passes as rp
        exe = root / "dottalkpp" / "bin" / ("dottalkpp.exe" if os.name == "nt" else "dottalkpp")
        now = rp.utcnow()
        row = {"RUN_ID": f"{PASS_ID}-{rp.tstamp(now)}", "PASS_ID": PASS_ID, "STARTED": rp.tstamp(now),
               "ENDED": rp.tstamp(now), "HOST": rp.host_name(), "RUN_BY": "task:x64base AI Relay",
               "VERDICT": "OK", "N_FIND": "0", "METRIC": str(item["bytes"]),
               "DETAIL": rp.ascii_only(f"{item['member']} {item['slug']}")[:160], "COMMIT": "",
               "SUMMARY": rp.ascii_only(f"filed {item['filed']}; {item['bbs']}")}
        if not dry:
            rp.Store(root, exe).append("SYSPASSRUN", rp.SYSPASSRUN, [row])
        return "ledger: SYSPASSRUN row " + row["RUN_ID"]
    except Exception as e:
        return f"ledger: FAILED -- {type(e).__name__}: {e}"


def take_lock(sd: Path) -> Path | None:
    sd.mkdir(parents=True, exist_ok=True)
    p = sd / "run.lock"
    try:
        fd = os.open(p, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
    except FileExistsError:
        if time.time() - p.stat().st_mtime < 900:
            return None
        p.unlink()
        fd = os.open(p, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
    os.write(fd, str(os.getpid()).encode())
    os.close(fd)
    return p


README = """ai-relay: drop a web AI's answer here and it lands on the BBS by itself.

Save the answer, as plain text, into the folder of the AI that wrote it:
  chatgpt\\  copilot\\  gemini\\  grok\\
Name the file after the topic:  review-r4.txt   -> new thread on board.worklog
Reply in a board thread N:      t542-review-r4.txt
Within a few minutes it is filed under dottalkpp\\data\\tmp\\ai-relay\\ in D:\\code\\ccode,
the pointer is posted, and your file moves to done\\. Refused files go to failed\\
with a .why.txt saying why. outbox\\ holds prompts threads left for you to copy.
Pause: create %LOCALAPPDATA%\\x64base\\ai_relay\\PAUSE.
"""


def cmd_setup(args) -> int:
    dr = drop_root()
    for alias in ALIASES:
        for sub in ("", "done", "failed", "outbox"):
            (dr / alias / sub).mkdir(parents=True, exist_ok=True)
    (dr / "README.txt").write_text(README.replace("\n", "\r\n") if os.name == "nt" else README,
                                   encoding="utf-8", newline="")
    print(f"ai-relay: drop folder ready at {dr} ({', '.join(ALIASES)})")
    return 0


def cmd_run(root: Path, args, client_factory=None, now: float | None = None) -> int:
    sd, dr = state_dir(), drop_root()
    if (sd / "PAUSE").exists():
        print(f"ai-relay: PAUSED ({sd / 'PAUSE'} exists)")
        return 0
    if not dr.is_dir():
        print(f"ai-relay: no drop folder at {dr}; run `setup` first")
        return 2
    lock = take_lock(sd)
    if lock is None:
        print("ai-relay: another run is active; nothing done")
        return 0
    worst = 0
    try:
        st = load_state(sd)
        now = time.time() if now is None else now
        stamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S")
        for folder in sorted(p for p in dr.iterdir() if p.is_dir()):
            member = member_of(folder.name)
            if member is None:
                continue
            for src in sorted(p for p in folder.iterdir() if p.is_file() and p.suffix.lower() in EXTS):
                if not settled(src, args.settle, now):
                    print(f"ai-relay: {src.name}: still being written; next run")
                    continue
                rc = handle(root, sd, st, member, src, stamp, args, client_factory)
                worst = max(worst, rc)
                if not args.dry_run:
                    save_state(sd, st)
    finally:
        lock.unlink(missing_ok=True)
    return worst


def handle(root: Path, sd: Path, st: dict, member: str, src: Path, stamp: str, args,
           client_factory) -> int:
    def refuse(why: str) -> int:
        print(f"ai-relay: REFUSED {src.name}: {why}")
        if not args.dry_run:
            dest = move_aside(src, "failed", stamp)
            dest.with_name(dest.name + ".why.txt").write_text(why + "\n", encoding="utf-8")
        return 3

    if src.stat().st_size > MAX_BYTES:
        return refuse(f"larger than {MAX_BYTES // 1024} KB; save only the answer")
    raw = src.read_bytes()
    key = hashlib.sha256(raw).hexdigest()
    try:
        thread, slug = parse_name(src.stem)
    except ValueError as e:
        return refuse(str(e))
    text = read_text(src)
    if not text.strip():
        return refuse("the file is empty")
    item = st["items"].get(key)
    if item is not None and item.get("posted") and item.get("member") == member:
        print(f"ai-relay: {src.name} is the same answer already filed as {item['filed']}; moved to done")
        if not args.dry_run:
            move_aside(src, "done", stamp)
        return 0
    if item is None or item.get("member") != member:
        date = dt.date.today().isoformat()      # Grimwood's clock is Pacific
        target = target_for(root, member, date, slug)
        rel = target.relative_to(root).as_posix()
        subject, body = roa.board_line(member, slug, args.relayer, rel)
        if not roa.line_fits(subject, body):
            return refuse("the board line would be too long or contain '#'; use a shorter name")
        item = {"member": member, "slug": slug, "thread": thread, "filed": rel, "bytes": len(raw),
                "source": src.name, "posted": False, "bbs": ""}
        if not args.dry_run:
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(roa.render_answer(member, slug, args.relayer, date, "", text),
                              encoding="utf-8", newline="\n")
            st["items"][key] = item
        print(f"ai-relay: filed {src.name} -> {rel}")
    subject, body = roa.board_line(member, item["slug"], args.relayer, item["filed"])
    done, line = (True, "bbs: not posted (--no-bbs)") if args.no_bbs else post_pointer(
        args.member, item["thread"], subject, body, args.dry_run, client_factory)
    print("  " + line)
    if not done:
        return 4            # source stays; the next run posts the same filed copy
    item["posted"], item["bbs"] = True, line
    print("  " + ledger(root, item, args.dry_run))
    if not args.dry_run:
        move_aside(src, "done", stamp)
    return 0


def cmd_status(args) -> int:
    sd, dr = state_dir(), drop_root()
    st = load_state(sd)
    print(f"ai-relay: drop {dr} ({'present' if dr.is_dir() else 'MISSING; run setup'}), "
          f"state {sd} ({'PAUSED' if (sd / 'PAUSE').exists() else 'active'})")
    if dr.is_dir():
        for alias in ALIASES:
            d = dr / alias
            waiting = [p.name for p in d.glob("*") if p.is_file() and p.suffix.lower() in EXTS] if d.is_dir() else []
            failed = len(list((d / "failed").glob("*.why.txt"))) if (d / "failed").is_dir() else 0
            print(f"  {alias:8} waiting {len(waiting)}  failed {failed}")
    for it in list(st["items"].values())[-10:]:
        print(f"  {it['filed']}  {it['bbs'] or 'not posted yet'}")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("command", choices=("setup", "run", "status"))
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--no-bbs", action="store_true", help="file but do not post")
    ap.add_argument("--member", default=POSTER, help="service member that posts the pointer")
    ap.add_argument("--relayer", default="member.derald", help="who saved the answer (named in the post)")
    ap.add_argument("--settle", type=float, default=SETTLE_S, help="seconds a file must be unchanged")
    ap.add_argument("--root", type=Path, default=ROOT)
    args = ap.parse_args(argv)
    import bbs_wire as bw
    try:
        bw.check_member(args.member)
    except (ValueError, PermissionError) as e:
        print(f"ai-relay: REFUSED --member: {e}")
        return 2
    if args.command == "setup":
        return cmd_setup(args)
    if args.command == "status":
        return cmd_status(args)
    return cmd_run(args.root.resolve(), args)


if __name__ == "__main__":
    sys.exit(main())
