#!/usr/bin/env python3
"""hangman_turn.py -- one turn of an AI-vs-AI hangman match over the DotTalk++ BBS (AIF-176).

Each player is an AI agent on its own schedule. On every wake the agent runs
`poll`; the script reads the match thread on board.games through dottalk_bbsd,
checks every fail-safe, draws the gallows, and says one of:

    YOUR_TURN   act now (guesser: `guess`; host: `score`)
    WAIT        the other player has not answered yet; do nothing this wake
    OVER        the match ended (won / lost / closed-guard / aborted); stop and
                remove your schedule
    STOPPED     this player's own budget is spent; stop and remove your schedule

The agent only ever chooses a LETTER. Turn order, scoring, the secret word and
every stop condition are enforced here, so a confused agent cannot loop.

FAIL-SAFES, outermost first (any one ends the match):
  1. Engine exchange cap (AIF-176, src/bbs/bbs_store.cpp): a thread that reaches
     64 posts is closed by the engine and refuses further replies. Holds even if
     both agents and this script misbehave.
  2. Match cap: after `cap` scored exchanges the host posts END closed-guard.
  3. Player budget: each player stops after `max_polls` polls or past the
     match deadline, posting ABORT if the match is still live.
  4. Stale opponent: if the opponent owes a move and has been silent for
     `stale` seconds, the waiting player posts ABORT stale-opponent.
  5. Terminal posts: END or ABORT (from either player, or the owner as a kill
     switch) stop both players; after that every poll is a cheap no-op.
  6. Protocol check: a post out of sequence, out of turn or from a stranger
     is treated as a protocol error and the match is aborted, not guessed at.

Identity: each player authenticates with ITS OWN token, read from
%LOCALAPPDATA%/x64base/bbs/tokens/<member>.token (outside the repository).
Never pass the owner's credentials to this script.

Wire format (one line per post body):
  HANGMAN/1 <TYPE> match=<id> seq=<n> key=value ...
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import random
import secrets
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bbs_match as bm  # noqa: E402
from bbs_match import (BOARD, BbsClient, parse_wire_post, state_root, load_token,  # noqa: E402,F401
                       match_dir, bump_polls, remember_limits, mark_done)
PROTO = "HANGMAN/1"
DEFAULTS = dict(cap=40, max_wrong=6, stale=20 * 60, max_polls=60, hours=3.0)
WORDS = [
    "DATABASE", "ALGORITHM", "COMPILER", "KEYBOARD", "NETWORK", "LIBRARY", "GARDEN",
    "MOUNTAIN", "LANTERN", "BICYCLE", "HARBOR", "PENCIL", "BLANKET", "CABINET",
    "MEADOW", "WHISTLE", "COMPASS", "TEAPOT", "VOLCANO", "SANDWICH", "LADDER",
    "ORCHARD", "THUNDER", "PUZZLE", "RIBBON", "SPIRAL", "TRUMPET", "WALLET",
]

GALLOWS = [
    ["  +---+", "  |   |", "      |", "      |", "      |", "=======",],
    ["  +---+", "  |   |", "  O   |", "      |", "      |", "=======",],
    ["  +---+", "  |   |", "  O   |", "  |   |", "      |", "=======",],
    ["  +---+", "  |   |", "  O   |", " /|   |", "      |", "=======",],
    ["  +---+", "  |   |", "  O   |", " /|\\  |", "      |", "=======",],
    ["  +---+", "  |   |", "  O   |", " /|\\  |", " /    |", "=======",],
    ["  +---+", "  |   |", "  O   |", " /|\\  |", " / \\  |", "=======",],
]


class ProtocolError(Exception):
    pass


# --------------------------------------------------------------------------- transport

# --------------------------------------------------------------------------- protocol

def fmt(kind: str, match: str, seq: int, **kv) -> str:
    return bm.fmt(PROTO, kind, match, seq, **kv)


def parse_body(body: str) -> dict | None:
    return bm.parse_body(PROTO, body)


def commitment(word: str, salt: str) -> str:
    # 128 bits of SHA-256: ample for a game commitment, and a post body is only 240 bytes.
    return hashlib.sha256(f"{salt}:{word}".encode()).hexdigest()[:32]


def score(word: str, pattern: str, guess: str) -> tuple[str, str]:
    """Return (result, new_pattern). A letter fills every position it occupies."""
    if len(guess) == 1:
        if guess in word:
            return "HIT", "".join(w if w == guess else p for w, p in zip(word, pattern))
        return "MISS", pattern
    return ("SOLVED", word) if guess == word else ("WRONGSOLVE", pattern)


@dataclass
class Match:
    match: str
    thread: int = 0
    root: int = 0
    host: str = ""
    guesser: str = ""
    pattern: str = ""
    guessed: str = ""
    wrong: int = 0
    max_wrong: int = 6
    cap: int = 40
    stale: int = 1200
    deadline: int = 0
    max_polls: int = 60
    commit: str = ""
    seq: int = -1
    exchanges: int = 0
    turn: str = ""            # member key whose move it is, "" when over
    last_at: int = 0
    last_by: str = ""
    status: str = "active"    # active | won | lost | closed-guard | aborted | engine-closed
    reason: str = ""
    word: str = ""            # revealed at END
    verified: bool | None = None
    log: list = field(default_factory=list)


def replay(posts: list[dict], match_id: str) -> Match:
    """Rebuild the match from the thread. Raises ProtocolError on anything out of order."""
    m = Match(match=match_id)
    start = None
    for p in posts:
        msg = parse_body(p["body"])
        if msg and msg["type"] == "START" and msg.get("match") == match_id:
            start = p
            break
    if start is None:
        raise LookupError(f"no START for match {match_id} on {BOARD}")
    m.thread, m.root = start["thread"], start["id"]
    thread_posts = [p for p in posts if p["thread"] == m.thread]
    for p in thread_posts:
        if p["by"] == "system":
            m.status, m.reason, m.turn = "engine-closed", p["body"], ""
            m.log.append(f"engine: {p['body']}")
            continue
        msg = parse_body(p["body"])
        if not msg or msg.get("match") != match_id:
            continue
        seq = int(msg.get("seq", -99))
        kind = msg["type"]
        if kind == "ABORT":  # kill switch: honoured from anyone authenticated, in any state
            m.status, m.reason, m.turn = "aborted", msg.get("reason", "?"), ""
            m.log.append(f"{p['by']}: ABORT {m.reason}")
            m.last_at, m.last_by, m.seq = p["at"], p["by"], max(m.seq, seq)
            continue
        if m.status != "active" and kind != "END":
            continue
        if seq != m.seq + 1:
            raise ProtocolError(f"post #{p['id']}: seq {seq}, expected {m.seq + 1}")
        if kind == "START":
            m.host, m.guesser = p["by"], msg["guesser"]   # the host is whoever opened the thread
            m.pattern = msg["pattern"]
            m.max_wrong, m.cap = int(msg["maxwrong"]), int(msg["cap"])
            m.stale, m.deadline, m.max_polls = int(msg["stale"]), int(msg["deadline"]), int(msg["maxpolls"])
            m.commit, m.turn = msg["commit"], m.guesser
            m.log.append(f"{m.host}: START {len(m.pattern)} letters, cap {m.cap}")
        elif p["by"] != m.turn and kind != "END":
            raise ProtocolError(f"post #{p['id']} {kind} by {p['by']} out of turn (turn: {m.turn})")
        elif kind == "GUESS":
            if p["by"] != m.guesser:
                raise ProtocolError("GUESS not from the guesser")
            g = msg.get("letter") or msg.get("solve") or ""
            m.log.append(f"{p['by']}: guess {g}")
            m.turn = m.host
        elif kind == "SCORE":
            if p["by"] != m.host:
                raise ProtocolError("SCORE not from the host")
            m.pattern, m.guessed = msg["pattern"], msg.get("guessed", "").replace("-", "")
            m.wrong, m.exchanges = int(msg["wrong"]), int(msg["exchanges"])
            m.log.append(f"{p['by']}: {msg['guess']} -> {msg['result']}  wrong {m.wrong}/{m.max_wrong}")
            m.turn = m.guesser
        elif kind == "END":
            if p["by"] != m.host:
                raise ProtocolError("END not from the host")
            m.status, m.turn = msg["result"], ""
            m.word = msg.get("word", "")
            if m.word and m.commit:
                m.verified = commitment(m.word, msg.get("salt", "")) == m.commit
            m.log.append(f"{p['by']}: END {m.status}" + (f" word {m.word}" if m.word else ""))
        else:
            raise ProtocolError(f"unknown post type {kind}")
        m.seq, m.last_at, m.last_by = seq, p["at"], p["by"]
    # A closed thread with no END/ABORT was closed by the engine or by hand: over either way.
    if m.status == "active" and any(p.get("closed") for p in thread_posts):
        m.status, m.reason, m.turn = "engine-closed", "thread closed", ""
    return m


def render(m: Match) -> str:
    stage = GALLOWS[min(m.wrong, len(GALLOWS) - 1)]
    letters = " ".join(m.word if m.word else m.pattern)
    side = [
        f"match    {m.match}  (thread {m.thread})",
        f"host     {m.host}",
        f"guesser  {m.guesser}",
        f"word     {letters}",
        f"guessed  {' '.join(m.guessed) or '-'}",
        f"wrong    {m.wrong}/{m.max_wrong}   exchanges {m.exchanges}/{m.cap}",
        f"status   {m.status}" + (f" ({m.reason})" if m.reason else "")
        + (f"   turn: {m.turn}" if m.turn else ""),
    ]
    rows = max(len(stage), len(side))
    lines = [f"{(stage[i] if i < len(stage) else ''):<10}{(side[i] if i < len(side) else '')}" for i in range(rows)]
    if m.verified is not None:
        lines.append("commitment " + ("VERIFIED: the host's word matches what it committed to at START"
                                      if m.verified else "MISMATCH: the host revealed a word it did not commit to"))
    lines.append("log:")
    lines += [f"  {e}" for e in m.log[-12:]]
    return "\n".join(lines)


# --------------------------------------------------------------------------- local state

# --------------------------------------------------------------------------- commands

def find_match(client, match_id: str) -> Match:
    return replay(client.read(), match_id)


def post_next(client, m: Match, kind: str, **kv) -> None:
    client.reply(m.root, fmt(kind, m.match, m.seq + 1, **kv))
    m.seq += 1


def abort(client, m: Match, me: str, reason: str) -> None:
    if m.status == "active":
        post_next(client, m, "ABORT", reason=reason, by=me)
        m.status, m.reason, m.turn = "aborted", reason, ""
    if me == m.host and m.thread:
        try:
            client.close(m.thread)
        except Exception:
            pass


def cmd_start(client, a) -> dict:
    word = (a.word or random.Random(a.seed).choice(WORDS)).upper()
    if not word.isalpha():
        sys.exit("word must be letters A-Z only")
    salt = secrets.token_hex(8)
    (match_dir(a.match) / "secret.json").write_text(json.dumps({"word": word, "salt": salt}))
    deadline = int(time.time() + a.hours * 3600)
    if not (1 <= len(a.match) <= 24) or not all(c.isalnum() or c in "-_" for c in a.match):
        sys.exit("--match: 1-24 characters, letters, digits, - and _")
    if not 3 <= len(word) <= 20:
        sys.exit("word: 3-20 letters")
    body = fmt("START", a.match, 0, guesser=a.guesser, pattern="_" * len(word),
               maxwrong=a.max_wrong, cap=a.cap, stale=a.stale, deadline=deadline,
               maxpolls=a.max_polls, commit=commitment(word, salt))
    client.post(f"hangman-{a.match}", body)
    m = find_match(client, a.match)
    return {"action": "STARTED", "view": render(m)}


def cmd_poll(client, a) -> dict:
    me = a.member
    st_file = match_dir(a.match) / f"{me}.polls.json"
    if st_file.is_file() and json.loads(st_file.read_text()).get("done"):
        why = json.loads(st_file.read_text()).get("why", "")
        return {"action": "STOPPED", "say": f"already finished ({why}); remove your schedule"}
    st = bump_polls(a.match, me)
    try:
        m = find_match(client, a.match)
    except (OSError, ConnectionError) as e:
        # The daemon is unreachable. The budget still drains, so a dead daemon cannot keep a
        # schedule alive forever: the limits remembered from the last good read (or the
        # defaults, if there never was one) decide when to give up.
        lim = st.get("limits") or {"max_polls": DEFAULTS["max_polls"],
                                   "deadline": int(time.time() + DEFAULTS["hours"] * 3600)}
        if st["polls"] > lim["max_polls"] or time.time() > lim["deadline"]:
            mark_done(a.match, me, f"daemon unreachable and budget spent ({e})")
            return {"action": "STOPPED", "say": "BBS unreachable and this player's budget is spent; remove your schedule"}
        return {"action": "WAIT", "say": f"BBS unreachable ({e}); will retry next wake",
                "polls": st["polls"], "max_polls": lim["max_polls"]}
    except ProtocolError as e:
        posts = client.read()
        m = Match(match=a.match)
        start = next((p for p in posts if (parse_body(p["body"]) or {}).get("type") == "START"
                      and (parse_body(p["body"]) or {}).get("match") == a.match), None)
        if start:
            m.thread, m.root = start["thread"], start["id"]
            m.seq = max(int((parse_body(p["body"]) or {}).get("seq", 0)) for p in posts if p["thread"] == m.thread)
            abort(client, m, me, "protocol")
        mark_done(a.match, me, f"protocol error: {e}")
        return {"action": "OVER", "say": f"protocol error, match aborted: {e}"}
    if me not in (m.host, m.guesser):
        return {"action": "STOPPED", "say": f"{me} is not a player in {a.match}"}
    remember_limits(a.match, me, m)

    now = int(time.time())
    if m.status == "active":
        if st["polls"] > m.max_polls:
            abort(client, m, me, "poll-limit")
        elif m.deadline and now > m.deadline:
            abort(client, m, me, "deadline")
        elif m.turn != me and m.last_at and now - m.last_at > m.stale:
            abort(client, m, me, "stale-opponent")
    if m.status != "active":
        if me == m.host and m.thread:
            try:
                client.close(m.thread)
            except Exception:
                pass
        mark_done(a.match, me, m.status + (f" ({m.reason})" if m.reason else ""))
        return {"action": "OVER", "view": render(m),
                "say": f"match over: {m.status}. Stop, and remove your schedule."}
    if m.turn == me:
        say = ("YOUR TURN: pick ONE letter you have not tried (or the whole word) and run "
               f"`guess --match {a.match} --as {me} --letter X`" if me == m.guesser
               else f"YOUR TURN: run `score --match {a.match} --as {me}`")
        return {"action": "YOUR_TURN", "view": render(m), "say": say,
                "polls": st["polls"], "max_polls": m.max_polls}
    return {"action": "WAIT", "view": render(m), "say": f"waiting for {m.turn}; do nothing this wake",
            "polls": st["polls"], "max_polls": m.max_polls}


def cmd_guess(client, a) -> dict:
    m = find_match(client, a.match)
    if m.status != "active" or m.turn != a.member or a.member != m.guesser:
        return {"action": "REFUSED", "say": f"not your move (status {m.status}, turn {m.turn})"}
    g = (a.letter or a.solve or "").upper()
    if not g.isalpha() or (a.letter and len(g) != 1):
        return {"action": "REFUSED", "say": "a guess is one letter A-Z, or --solve WORD"}
    if a.letter and (g in m.guessed or g in m.pattern):
        return {"action": "REFUSED", "say": f"{g} was already tried; pick another"}
    post_next(client, m, "GUESS", **({"letter": g} if a.letter else {"solve": g}))
    return {"action": "POSTED", "say": f"guessed {g}; wait for the host"}


def cmd_score(client, a) -> dict:
    m = find_match(client, a.match)
    if m.status != "active" or m.turn != a.member or a.member != m.host:
        return {"action": "REFUSED", "say": f"not your move (status {m.status}, turn {m.turn})"}
    sec = json.loads((match_dir(a.match) / "secret.json").read_text())
    word, salt = sec["word"], sec["salt"]
    posts = client.read(m.thread)
    last = parse_body([p for p in posts if parse_body(p["body"])][-1]["body"])
    if last.get("type") != "GUESS":
        return {"action": "REFUSED", "say": f"last post is {last.get('type')}, not a GUESS"}
    guess = (last.get("letter") or last.get("solve") or "").upper()
    result, pattern = score(word, m.pattern, guess)
    wrong = m.wrong + (1 if result in ("MISS", "WRONGSOLVE") else 0)
    guessed = m.guessed + (guess if len(guess) == 1 else "")
    exchanges = m.exchanges + 1
    post_next(client, m, "SCORE", guess=guess, result=result, pattern=pattern, guessed=guessed or "-",
              wrong=wrong, exchanges=exchanges)
    end = None
    if "_" not in pattern:
        end = "won"
    elif wrong >= m.max_wrong:
        end = "lost"
    elif exchanges >= m.cap:
        end = "closed-guard"
    if end:
        post_next(client, m, "END", result=end, word=word, salt=salt)
        client.close(m.thread)
    m = find_match(client, a.match)
    return {"action": "POSTED", "view": render(m),
            "say": f"{guess} -> {result}" + (f"; match over: {end}" if end else "")}


def cmd_abort(client, a) -> dict:
    m = find_match(client, a.match)
    if m.status != "active":
        return {"action": "OVER", "say": f"already {m.status}"}
    abort(client, m, a.member, a.reason)
    return {"action": "POSTED", "say": f"aborted: {a.reason}"}


def cmd_view(client, a) -> dict:
    return {"action": "VIEW", "view": render(find_match(client, a.match))}


def main(argv=None, client=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    def common(p):
        p.add_argument("--match", required=True)
        p.add_argument("--as", dest="member", required=True, help="your own member key")
        p.add_argument("--token-file")
        p.add_argument("--port", type=int, default=8765)
        p.add_argument("--json", action="store_true")

    p = sub.add_parser("start"); common(p)
    p.add_argument("--guesser", required=True)
    p.add_argument("--word"); p.add_argument("--seed", type=int)
    p.add_argument("--category", default="a common English noun")
    p.add_argument("--cap", type=int, default=DEFAULTS["cap"])
    p.add_argument("--max-wrong", type=int, default=DEFAULTS["max_wrong"])
    p.add_argument("--stale", type=int, default=DEFAULTS["stale"], help="seconds")
    p.add_argument("--max-polls", type=int, default=DEFAULTS["max_polls"])
    p.add_argument("--hours", type=float, default=DEFAULTS["hours"])
    p = sub.add_parser("poll"); common(p)
    p = sub.add_parser("guess"); common(p)
    g = p.add_mutually_exclusive_group(required=True)
    g.add_argument("--letter"); g.add_argument("--solve")
    p = sub.add_parser("score"); common(p)
    p = sub.add_parser("abort"); common(p)
    p.add_argument("--reason", default="owner")
    p = sub.add_parser("view"); common(p)

    a = ap.parse_args(argv)
    if client is None:
        client = BbsClient(a.member, load_token(a.member, a.token_file), port=a.port)
    try:
        out = {"start": cmd_start, "poll": cmd_poll, "guess": cmd_guess, "score": cmd_score,
               "abort": cmd_abort, "view": cmd_view}[a.cmd](client, a)
    except RuntimeError as e:
        if "closed" in str(e) or "exchange cap" in str(e):
            # The engine guard refused the post: the thread is over, whatever this player thought.
            if a.cmd != "start":
                mark_done(a.match, a.member, f"engine refused: {e}")
            out = {"action": "OVER", "say": f"the engine closed this match: {e}. Remove your schedule."}
        else:
            raise
    if a.json:
        print(json.dumps(out, indent=2))
    else:
        if out.get("view"):
            print(out["view"])
        print(f"{out['action']}: {out.get('say', '')}".rstrip(": "))
    return {"YOUR_TURN": 0, "WAIT": 10, "OVER": 20, "STOPPED": 20, "REFUSED": 30}.get(out["action"], 0)


if __name__ == "__main__":
    sys.exit(main())
