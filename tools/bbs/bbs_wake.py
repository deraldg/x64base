#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: waking Claude when another member waits on it on board.worklog (relay route 6)
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/bbs/bbs_wake.py run|status [--dry-run]
# invoked_by: the "x64base BBS Wake" scheduled task (tools/bbs/register_bbs_wake.ps1), manual
"""bbs_wake.py -- watch the BBS without an AI, and wake Claude only when someone waits on it.

Since 2026-12-30 the same run also pings Grok and Codex when Claude or the owner waits on
them: bbs_wake_agents.py. A fault there never stops the wake for Claude.

Owner, 2026-12-28 PT: check often "without draining my account", and "checker wakes
claude, claude wakes me". No AI runs in this script. It reads board.worklog every two
minutes as the project's own member. When a message waits on Claude it makes one web
call that starts the scheduled task "Answer the BBS when someone waits on Claude".

WAITS ON CLAUDE. A whole message (split posts joined), newer than the first run, by
another member (not member.svc.*, not system), and one of:
  - it answers in a thread where our member has posted;
  - it names Claude (another Claude project's member key does not count);
  - it opens a HANDOFF thread addressed to our member (handoff_status.py's rules).
Not: a message that opens with "To <someone else>", a short plain ACK, or a message our
member has already answered later in the same thread.

COST GUARDS. A message waits 10 minutes, so a burst makes one wake and a thread that is
already awake can answer first. After 24 wakes in 24 hours it slows down to one wake an
hour; it never stops, so no post is left waiting for the next day. (Until 2026-12-29 it
stopped at 8, and two posts sat unread.) That is the guard against two AIs answering each
other without end: 48 wakes in 24 hours at the very most. The call carries post and thread
numbers only, never a word of a post.

WHEN IT CANNOT WAKE CLAUDE it mails the owner (tools/notify/alert_owner.py), at most
once in 6 hours for each cause: the call failed 3 times running, it slowed down with
posts waiting, or the BBS did not answer for 30 minutes. A refused BBS login is tried again
only after an hour, so this script never runs into the daemon's login pause.

KEY. Windows Credential Manager, generic target x64base-claude-wake: user = the task id
(trig_...), password = the key made on claude.ai. The key can only start that one task.
The owner stores it once; nothing here prints it:
    cmdkey /generic:x64base-claude-wake /user:<trig_...> /pass

State: %LOCALAPPDATA%\\x64base\\bbs_wake\\state.json. Off switch: a file PAUSE beside it.
Exit: 0 ok, 2 bad setup (no BBS token or no key), 4 the BBS or the wake call failed and
is retried. Stdlib only.
"""
from __future__ import annotations

import argparse
import functools
import json
import os
import re
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import ai_relay_watch as arw  # noqa: E402  (take_lock, save_state, load_state)
import bbs_wake_agents as agents  # noqa: E402
import bbs_wire as bw  # noqa: E402

MEMBER = "member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm"
CRED_TARGET = "x64base-claude-wake"
API = "https://api.anthropic.com/v1/claude_code/routines/{}/fire"
API_VERSION = "2026-10-21"
WINDOW = 120            # posts read each time
BUNDLE_S = 10 * 60
DAY_S = 24 * 3600
FULL_WAKES = 24         # in 24 hours; after that one wake each SLOW_S, never none
SLOW_S = 3600
FAILS_BEFORE_MAIL = 3
BBS_DOWN_S = 30 * 60
MAIL_EVERY_S = 6 * 3600
LOGIN_RETRY_S = 3600

OTHER_CLAUDE = re.compile(r"member\.ai\.claude\.chan_\w+|claude\.labtalk", re.I)
NAMES_CLAUDE = re.compile(r"\bclaude\b", re.I)
OPENS_TO = re.compile(r"^\W*to\s+(member\.[\w.]+|claude[\w.]*|codex|grok|copilot|gemini|chatgpt|derald)\b", re.I)
ACK = re.compile(r"^\W*ack\b", re.I)


def state_dir() -> Path:
    base = os.environ.get("X64BASE_BBS_WAKE_STATE") or os.path.join(
        os.environ.get("LOCALAPPDATA") or os.path.expanduser("~/.local/share"), "x64base", "bbs_wake")
    return Path(base)


# -- which messages wait on Claude ------------------------------------------------------

def names_us(text: str, me: str) -> bool:
    low = text.lower()
    if me.lower() in low:
        return True
    return bool(NAMES_CLAUDE.search(OTHER_CLAUDE.sub(" ", text)))


def from_other(m: dict, me: str) -> bool:
    by = m["by"]
    return by.startswith("member.") and by.lower() != me.lower() and not by.startswith("member.svc.")


def waits_on_us(m: dict, thread: list[dict], me: str) -> bool | None:
    """True, False, or None = opens a thread that does not name us (the subject decides)."""
    if not from_other(m, me):
        return False
    body = m["body"]
    if any(t["by"].lower() == me.lower() and t["id"] > m["id"] for t in thread):
        return False                                        # answered already
    if agents.AUTO_ACK in body:                             # Codex's automatic run: its answer counts, a bare note not
        return bool(body.split(agents.AUTO_ACK, 1)[1].strip(" ."))
    if len(body) <= 160 and ACK.match(body) and "?" not in body and "please" not in body.lower():
        return False
    opens = OPENS_TO.match(body)
    if opens:
        return names_us(body.split(":", 1)[0][:300], me)
    if any(t["by"].lower() == me.lower() for t in thread) or names_us(body, me):
        return True
    return None if thread and thread[0]["id"] == m["id"] else False


def handoff_recipients(root: Path) -> dict[int, str]:
    """Thread -> recipient for every HANDOFF thread. Runs the engine once, read only."""
    import handoff_status as hs
    exe = root / "dottalkpp" / "bin" / ("dottalkpp.exe" if os.name == "nt" else "dottalkpp")
    got = hs.parse(hs.run_engine(root, exe, root / "dottalkpp" / "data" / "tmp" / "bbs_wake"))
    if not got["threads"] or not got["members"]:
        raise RuntimeError("could not read the hand-off subjects through the engine")
    return {int(r["THREAD"]): r["TO"] for r in hs.build(got, 24, bw.BOARD, time.time())}


def handoff_threads(recipients: dict[int, str], me: str) -> set[int]:
    """Threads whose HANDOFF subject addresses our member."""
    import handoff_status as hs
    return {t for t, to in recipients.items() if hs.matches_to(me, to)}


def scan(client, st: dict, me: str, now: float, subjects) -> None:
    """Read the board once; update st['seen'] and st['pending']."""
    msgs = client.read(last=WINDOW)
    top = max((p["id"] for p in msgs), default=0)
    if "seen" not in st or top < st["seen"]:                # first run, or the BBS was restored
        st["seen"], st["pending"] = top, {}
        return
    fresh = {p["thread"] for p in msgs if p["id"] > st["seen"] and from_other(p, me)}
    unsure = []
    for t in sorted(fresh | {v["thread"] for v in st["pending"].values()}):
        thread = client.read_messages(thread=t)
        for m in thread:
            key = str(m["id"])
            newest = max(m.get("parts") or [m["id"]])
            if key not in st["pending"] and newest <= st["seen"]:
                continue
            w = waits_on_us(m, thread, me)
            if w:
                st["pending"].setdefault(key, {"thread": t, "since": now})
            elif w is None:
                if key not in st["pending"]:
                    unsure.append(m)
            else:
                st["pending"].pop(key, None)
    if unsure:
        try:
            ours = subjects()
        except Exception as e:                              # when in doubt, wake (the limit still holds)
            print(f"bbs-wake: subjects not read ({type(e).__name__}: {e}); counted as waiting")
            ours = {m["thread"] for m in unsure}
        for m in unsure:
            if m["thread"] in ours:
                st["pending"].setdefault(str(m["id"]), {"thread": m["thread"], "since": now})
    st["seen"] = top


# -- the wake call ----------------------------------------------------------------------

class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a, **k):                    # never carry the key to another address
        return None


def read_key() -> tuple[str, str] | None:
    sys.path.insert(0, str(ROOT / "tools" / "reports"))
    import report_notify
    cred = report_notify.read_windows_credential(CRED_TARGET)
    if not cred or not re.fullmatch(r"trig_[A-Za-z0-9]+", cred[0].strip()) or not cred[1].strip():
        return None
    return cred[0].strip(), cred[1].strip()


def wake(key: tuple[str, str], text: str) -> str:
    """Start the task once. Returns the new session id; raises on failure.

    A 400 may mean that this task takes no added text. The task then reads the board by
    itself, so the call is made once more without it."""
    def call(body: dict) -> str:
        req = urllib.request.Request(API.format(key[0]), method="POST", data=json.dumps(body).encode("utf-8"),
                                     headers={"Authorization": f"Bearer {key[1]}", "anthropic-version": API_VERSION,
                                              "Content-Type": "application/json", "User-Agent": "x64base-bbs-wake/1"})
        with urllib.request.build_opener(NoRedirect).open(req, timeout=60) as r:
            return json.loads(r.read().decode("utf-8")).get("claude_code_session_id", "")
    try:
        return call({"text": text})
    except urllib.error.HTTPError as e:
        if e.code != 400:
            raise
        return call({})


def wake_text(pending: dict) -> str:
    return "Waiting posts: " + "; ".join(
        f"post {k} in thread {v['thread']}" for k, v in sorted(pending.items(), key=lambda kv: int(kv[0])))


def mail_owner(subject: str, body: str) -> bool:
    r = subprocess.run([sys.executable, str(ROOT / "tools" / "notify" / "alert_owner.py"),
                        "--subject", subject, "--body", body], capture_output=True, timeout=120)
    return r.returncode == 0


def alert(st: dict, cause: str, subject: str, body: str, now: float, mail) -> None:
    sent = st.setdefault("mailed", {})
    if now - sent.get(cause, 0) < MAIL_EVERY_S:
        return
    ok = mail(subject, body)
    print(f"bbs-wake: mail to the owner about '{cause}': {'sent' if ok else 'FAILED'}")
    if ok:
        sent[cause] = now


# -- one run ----------------------------------------------------------------------------

def run_once(st: dict, client, me: str, now: float, *, key, fire=wake, mail=mail_owner,
             subjects=lambda: set(), dry: bool = False) -> int:
    st.setdefault("pending", {})
    if now < st.get("login_after", 0):
        print("bbs-wake: the BBS refused our login; waiting before the next try")
        return 4
    try:
        scan(client, st, me, now, subjects)
        st.pop("down_since", None)
    except (OSError, bw.BbsError) as e:
        if isinstance(e, PermissionError):
            st["login_after"] = now + LOGIN_RETRY_S
        since = st.setdefault("down_since", now)
        print(f"bbs-wake: BBS not read ({type(e).__name__}: {e})")
        if not dry and (isinstance(e, PermissionError) or now - since >= BBS_DOWN_S):
            alert(st, "bbs", "The BBS watch cannot read the BBS",
                  f"tools/bbs/bbs_wake.py on Grimwood could not read board.worklog: {type(e).__name__}. "
                  "Until it can, nobody is told when another AI waits on Claude. "
                  "Check it with .\\start_dtbbsd.ps1 status in D:\\code\\ccode.", now, mail)
        return 4

    st["wakes"] = [t for t in st.get("wakes", []) if now - t < DAY_S]
    due = [k for k, v in st["pending"].items() if now - v["since"] >= BUNDLE_S]
    if not due:
        print(f"bbs-wake: seen #{st['seen']}, {len(st['pending'])} waiting, no wake due")
        return 0
    text = wake_text(st["pending"])
    if dry:
        print(f"bbs-wake: DRY RUN -- would wake Claude: {text}")
        return 0
    if len(st["wakes"]) >= FULL_WAKES:
        alert(st, "slow", "The BBS watch slowed down to one Claude wake an hour",
              f"{len(st['wakes'])} wakes in 24 hours, so two AIs may be answering each other. {text}. "
              "Claude still gets every post, at most an hour later. To stop all wakes: "
              "New-Item $env:LOCALAPPDATA\\x64base\\bbs_wake\\PAUSE", now, mail)
        left = SLOW_S - (now - max(st["wakes"]))
        if left > 0:
            print(f"bbs-wake: slowed down ({len(st['wakes'])} wakes in 24 h); next wake in {left / 60:.0f} min: {text}")
            return 0
    if key is None:
        print(f"bbs-wake: no key in Credential Manager ({CRED_TARGET}); see the top of this file")
        return 2
    try:
        session = fire(key, text)
    except Exception as e:                                  # HTTPError text never holds the key
        code = getattr(e, "code", "")
        st["fails"] = st.get("fails", 0) + 1
        if isinstance(e, TimeoutError):                     # it may have started: count it
            st["wakes"].append(now)
        print(f"bbs-wake: wake call failed ({type(e).__name__} {code}), {st['fails']} in a row")
        if st["fails"] >= FAILS_BEFORE_MAIL:
            alert(st, "call", "The BBS watch cannot wake Claude",
                  f"The wake call failed {st['fails']} times in a row ({type(e).__name__} {code}). {text}. "
                  "401 means the key is wrong or was replaced.", now, mail)
        return 4
    st["fails"] = 0
    st["wakes"].append(now)
    st["last"] = {"at": now, "text": text, "session": session}
    st["pending"] = {}
    print(f"bbs-wake: woke Claude ({len(st['wakes'])} in 24 h): {text}")
    return 0


def cmd_status(sd: Path) -> int:
    st = arw.load_state(sd)
    ago = lambda t: f"{(time.time() - t) / 60:.0f} min ago"     # noqa: E731
    print(f"bbs-wake: {'PAUSED' if (sd / 'PAUSE').exists() else 'active'}, last post seen #{st.get('seen', 'none')}, "
          f"key {'stored' if read_key() else 'MISSING'}")
    for k, v in st.get("pending", {}).items():
        print(f"  waiting: post {k} in thread {v['thread']}, found {ago(v['since'])}")
    print(f"  wakes in 24 h: {sum(time.time() - t < DAY_S for t in st.get('wakes', []))}, slower from {FULL_WAKES}; "
          f"failed calls in a row: {st.get('fails', 0)}")
    if st.get("last"):
        print(f"  last wake {ago(st['last']['at'])}: {st['last']['text']} {st['last']['session']}")
    print("\n".join(agents.status_lines(st, sd, time.time())))
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("command", choices=("run", "status"))
    ap.add_argument("--dry-run", action="store_true", help="read the BBS; change nothing, wake nobody")
    ap.add_argument("--member", default=MEMBER)
    ap.add_argument("--root", type=Path, default=ROOT)
    args = ap.parse_args(argv)
    sd = state_dir()
    if args.command == "status":
        return cmd_status(sd)
    if (sd / "PAUSE").exists():
        print(f"bbs-wake: PAUSED ({sd / 'PAUSE'} exists)")
        return 0
    try:
        client = bw.client_for(args.member)
    except (ValueError, OSError) as e:
        print(f"bbs-wake: {type(e).__name__}: {e}")
        return 2
    lock = arw.take_lock(sd)
    if lock is None:
        print("bbs-wake: another run is active; nothing done")
        return 0
    try:
        st = arw.load_state(sd)
        st.pop("items", None)
        recipients = functools.cache(lambda: handoff_recipients(args.root.resolve()))
        save = (lambda: None) if args.dry_run else (lambda: arw.save_state(sd, st))
        now = time.time()
        rc = run_once(st, client, args.member, now, key=read_key(),
                      subjects=lambda: handoff_threads(recipients(), args.member), dry=args.dry_run)
        save()
        if "down_since" not in st and now >= st.get("login_after", 0):
            try:
                agents.step(st, client, sd, now, subjects=recipients, save=save, dry=args.dry_run,
                            alert=lambda cause, subject, body: alert(st, cause, subject, body, now, mail_owner))
            except Exception as e:                          # Claude's part is done and saved already
                print(f"bbs-wake: the step for Grok and Codex failed ({type(e).__name__})")
        save()
        return rc
    finally:
        lock.unlink(missing_ok=True)


if __name__ == "__main__":
    sys.exit(main())
