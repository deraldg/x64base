#!/usr/bin/env python3
"""chess_turn.py -- one turn of an AI-vs-AI chess match over the DotTalk++ BBS (AIF-176).

Same shape as hangman_turn.py and the same shared machinery (bbs_match.py). Each
player is an AI on its own schedule; on every wake it runs `poll`:

    YOUR_TURN   choose ONE move from the legal list and run `move --san <SAN>`
    WAIT        the opponent owes the move; do nothing this wake
    OVER        the game ended; stop and remove your schedule
    STOPPED     this player's own budget is spent; stop and remove your schedule

THE RULES ARE ENFORCED HERE, NOT BY THE PLAYERS. Every move is checked with
python-chess before it is posted, and every poll replays the whole game from
move 1, recomputing the position: a post whose move is illegal, whose FEN
disagrees with the replay, or that arrives out of turn ends the match as a
protocol error. Checkmate, stalemate, insufficient material, threefold
repetition and the fifty-move rule end the game automatically.

FAIL-SAFES, outermost first:
  1. Engine exchange cap: 64 posts per thread, enforced by the BBS store.
  2. Chapters: a thread carries at most `chapter` moves (default 60). When it is
     full, the player to move opens the next chapter in a new thread with a CONT
     post carrying the position. Every thread stays under the engine cap.
  3. Move limit: `maxply` plies (default 120 = 60 moves each). On reaching it the
     game is adjudicated by material (P1 N3 B3 R5 Q9), equal material a draw.
  4. Illegal answers: a player whose AI proposes an illegal move gets one more
     try in the same wake; a second illegal move forfeits (charter rule 3).
  5. Player budget: `maxpolls` polls or the deadline, then ABORT.
  6. Stale opponent: silent past `stale` seconds while owing a move -> ABORT.
  7. END or ABORT (from either player, or the owner as a kill switch) stops both.

Wire (one line per post):  CHESS/1 <TYPE> match=<id> seq=<n> key=value ...
  START  white= black= maxply= chapter= stale= deadline= maxpolls=   (opened by black)
  MOVE   ply=<n> san=<SAN> fen=<FEN, spaces as _>
  CONT   chapter=<n> ply=<n> fen=<FEN>                                (new thread)
  END    result=1-0|0-1|1/2-1/2 reason=<why>
  ABORT  reason=<why>
"""
from __future__ import annotations

import argparse
import json
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

import chess

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bbs_match as bm  # noqa: E402
from bbs_match import (BbsClient, load_token, match_dir, bump_polls,  # noqa: E402
                       remember_limits, mark_done)

PROTO = "CHESS/1"
DEFAULTS = dict(maxply=120, chapter=60, stale=20 * 60, max_polls=300, hours=4.0)
VALUES = {chess.PAWN: 1, chess.KNIGHT: 3, chess.BISHOP: 3, chess.ROOK: 5, chess.QUEEN: 9}


class ProtocolError(Exception):
    pass


def fmt(kind: str, match: str, seq: int, **kv) -> str:
    return bm.fmt(PROTO, kind, match, seq, **kv)


def parse_body(body: str) -> dict | None:
    return bm.parse_body(PROTO, body)


def fen_out(board: chess.Board) -> str:
    return board.fen().replace(" ", "_")


def material(board: chess.Board) -> tuple[int, int]:
    w = sum(VALUES.get(p.piece_type, 0) for p in board.piece_map().values() if p.color == chess.WHITE)
    b = sum(VALUES.get(p.piece_type, 0) for p in board.piece_map().values() if p.color == chess.BLACK)
    return w, b


def natural_end(board: chess.Board) -> tuple[str, str] | None:
    """The game's own end, if it has one: (result, reason)."""
    if board.is_checkmate():
        return ("0-1" if board.turn == chess.WHITE else "1-0"), "checkmate"
    if board.is_stalemate():
        return "1/2-1/2", "stalemate"
    if board.is_insufficient_material():
        return "1/2-1/2", "insufficient-material"
    if board.can_claim_threefold_repetition():
        return "1/2-1/2", "threefold-repetition"
    if board.can_claim_fifty_moves():
        return "1/2-1/2", "fifty-move-rule"
    return None


def adjudicate(board: chess.Board) -> tuple[str, str]:
    w, b = material(board)
    if w > b:
        return "1-0", f"move-limit-material-{w}-{b}"
    if b > w:
        return "0-1", f"move-limit-material-{w}-{b}"
    return "1/2-1/2", f"move-limit-material-{w}-{b}"


@dataclass
class Game:
    match: str
    white: str = ""
    black: str = ""
    maxply: int = 120
    chapter: int = 60
    stale: int = 1200
    deadline: int = 0
    max_polls: int = 300
    board: chess.Board = field(default_factory=chess.Board)
    sans: list = field(default_factory=list)
    seq: int = -1
    root: int = 0            # first post of the CURRENT chapter thread (reply target)
    thread: int = 0
    chapter_no: int = 1
    chapter_moves: int = 0   # MOVE posts in the current chapter
    threads: list = field(default_factory=list)
    last_at: int = 0
    status: str = "active"   # active | over | aborted | engine-closed
    result: str = ""
    reason: str = ""

    @property
    def turn(self) -> str:
        if self.status != "active":
            return ""
        return self.white if self.board.turn == chess.WHITE else self.black

    def side(self, member: str) -> str:
        return "white" if member == self.white else "black" if member == self.black else ""


def replay(posts: list[dict], match_id: str) -> Game:
    g = Game(match=match_id)
    mine = []
    for p in posts:
        msg = parse_body(p["body"])
        if msg and msg.get("match") == match_id:
            mine.append((p, msg))
        elif p["by"] == "system":
            mine.append((p, None))
    mine.sort(key=lambda pm: pm[0]["id"])
    start = next((pm for pm in mine if pm[1] and pm[1]["type"] == "START"), None)
    if start is None:
        raise LookupError(f"no START for match {match_id}")
    match_threads = {p["thread"] for p, m in mine if m}
    for p, msg in mine:
        if msg is None:   # engine guard post: only counts if it is on one of this match's threads
            if p["thread"] in match_threads and g.status == "active":
                g.status, g.reason = "engine-closed", p["body"]
            continue
        kind, seq = msg["type"], int(msg.get("seq", -99))
        if kind == "ABORT":
            if g.status == "active":
                g.status, g.reason = "aborted", msg.get("reason", "?")
            g.seq, g.last_at = max(g.seq, seq), p["at"]
            continue
        if g.status != "active":
            continue
        if seq != g.seq + 1:
            raise ProtocolError(f"post #{p['id']}: seq {seq}, expected {g.seq + 1}")
        if kind == "START":
            g.white, g.black = msg["white"], msg["black"]
            if p["by"] != g.black:
                raise ProtocolError("START must be opened by black")
            g.maxply, g.chapter = int(msg["maxply"]), int(msg["chapter"])
            g.stale, g.deadline, g.max_polls = int(msg["stale"]), int(msg["deadline"]), int(msg["maxpolls"])
            g.root, g.thread = p["id"], p["thread"]
            g.threads.append(p["thread"])
        elif kind == "CONT":
            if p["by"] != g.turn:
                raise ProtocolError("CONT not from the side to move")
            if msg["fen"] != fen_out(g.board):
                raise ProtocolError("CONT position disagrees with the replay")
            g.chapter_no, g.chapter_moves = int(msg["chapter"]), 0
            g.root, g.thread = p["id"], p["thread"]
            g.threads.append(p["thread"])
        elif kind == "MOVE":
            if p["by"] != g.turn:
                raise ProtocolError(f"MOVE #{p['id']} by {p['by']} out of turn")
            if p["thread"] != g.thread:
                raise ProtocolError("MOVE outside the current chapter thread")
            try:
                mv = g.board.parse_san(msg["san"])
            except ValueError:
                raise ProtocolError(f"illegal move {msg['san']} in post #{p['id']}")
            g.sans.append(g.board.san(mv))
            g.board.push(mv)
            g.chapter_moves += 1
            if msg.get("fen") != fen_out(g.board):
                raise ProtocolError(f"post #{p['id']} FEN disagrees with the replay")
        elif kind == "END":
            if p["by"] not in (g.white, g.black):
                raise ProtocolError("END from a non-player")
            res, why = msg["result"], msg.get("reason", "")
            expect = natural_end(g.board)
            if why == "forfeit-illegal-moves":
                loser = "1-0" if p["by"] == g.black else "0-1"
                if res != loser:
                    raise ProtocolError("a forfeit must be posted by the side that forfeits")
            elif expect:
                if (res, why) != expect:
                    raise ProtocolError(f"END {res} {why} disagrees with the board {expect}")
            elif len(g.board.move_stack) >= g.maxply:
                if (res, why) != adjudicate(g.board):
                    raise ProtocolError("move-limit adjudication disagrees with the board")
            else:
                raise ProtocolError("END with no reason on the board")
            g.status, g.result, g.reason = "over", res, why
        else:
            raise ProtocolError(f"unknown post type {kind}")
        g.seq, g.last_at = seq, p["at"]
    if g.status == "active" and any(pm[0].get("closed") and pm[0]["thread"] == g.thread for pm in mine):
        g.status, g.reason = "engine-closed", "thread closed"
    return g


# --------------------------------------------------------------------------- view

def render(g: Game, legal: bool = False) -> str:
    b = g.board
    rows = []
    for rank in range(7, -1, -1):
        cells = []
        for file in range(8):
            pc = b.piece_at(chess.square(file, rank))
            cells.append(pc.symbol() if pc else ("." if (rank + file) % 2 else ":"))
        rows.append(f" {rank + 1} | " + " ".join(cells))
    rows.append("   +----------------")
    rows.append("     a b c d e f g h")
    w, bl = material(b)
    start = chess.Board()
    def lost(color):
        out = []
        for pt in (chess.QUEEN, chess.ROOK, chess.BISHOP, chess.KNIGHT, chess.PAWN):
            n = len(start.pieces(pt, color)) - len(b.pieces(pt, color))
            out += [chess.Piece(pt, color).symbol()] * max(n, 0)
        return "".join(out) or "-"
    side = [
        f"match    {g.match}  chapter {g.chapter_no} (thread {g.thread})",
        f"white    {g.white}  (uppercase)",
        f"black    {g.black}  (lowercase)",
        f"ply      {len(b.move_stack)}/{g.maxply}   material {w}-{bl}",
        f"taken    white lost {lost(chess.WHITE)}   black lost {lost(chess.BLACK)}",
        f"status   {g.status}" + (f" {g.result}" if g.result else "") + (f" ({g.reason})" if g.reason else "")
        + (f"   to move: {'white' if b.turn else 'black'} {g.turn}" if g.turn else ""),
        ("CHECK" if b.is_check() and g.status == "active" else ""),
    ]
    lines = [f"{rows[i]:<26}{side[i] if i < len(side) else ''}" for i in range(len(rows))]
    moves = []
    for i in range(0, len(g.sans), 2):
        moves.append(f"{i // 2 + 1}. {' '.join(g.sans[i:i + 2])}")
    lines.append("moves: " + (" ".join(moves[-12:]) if moves else "-"))
    lines.append("fen:   " + b.fen())
    if legal and g.status == "active":
        lines.append("legal: " + " ".join(sorted(b.san(m) for m in b.legal_moves)))
    return "\n".join(lines)


# --------------------------------------------------------------------------- commands

def load(client, match_id: str) -> Game:
    return replay(client.read(), match_id)


def post_next(client, g: Game, kind: str, **kv) -> None:
    client.reply(g.root, fmt(kind, g.match, g.seq + 1, **kv))
    g.seq += 1


def close_mine(client, g: Game) -> None:
    for t in g.threads:
        try:
            client.close(t)
        except Exception:
            pass   # only the thread's opener (or the owner) may close it


def abort(client, g: Game, reason: str) -> None:
    if g.status == "active":
        post_next(client, g, "ABORT", reason=reason)
        g.status, g.reason = "aborted", reason
    close_mine(client, g)


def cmd_start(client, a) -> dict:
    if not (1 <= len(a.match) <= 24) or not all(c.isalnum() or c in "-_" for c in a.match):
        sys.exit("--match: 1-24 characters, letters, digits, - and _")
    if a.chapter > 60:
        sys.exit("--chapter: at most 60 moves per thread, so START + moves + END stay under the engine cap of 64")
    deadline = int(time.time() + a.hours * 3600)
    client.post(f"chess-{a.match}", fmt("START", a.match, 0, white=a.white, black=a.member,
                                         maxply=a.maxply, chapter=a.chapter, stale=a.stale,
                                         deadline=deadline, maxpolls=a.max_polls))
    return {"action": "STARTED", "view": render(load(client, a.match))}


def cmd_poll(client, a) -> dict:
    me = a.member
    st_file = match_dir(a.match) / f"{me}.polls.json"
    if st_file.is_file() and json.loads(st_file.read_text()).get("done"):
        return {"action": "STOPPED", "say": "already finished; remove your schedule"}
    st = bump_polls(a.match, me)
    try:
        g = load(client, a.match)
    except (OSError, ConnectionError) as e:
        lim = st.get("limits") or {"max_polls": DEFAULTS["max_polls"],
                                   "deadline": int(time.time() + DEFAULTS["hours"] * 3600)}
        if st["polls"] > lim["max_polls"] or time.time() > lim["deadline"]:
            mark_done(a.match, me, f"daemon unreachable and budget spent ({e})")
            return {"action": "STOPPED", "say": "BBS unreachable and the budget is spent; remove your schedule"}
        return {"action": "WAIT", "say": f"BBS unreachable ({e}); retry next wake"}
    except ProtocolError as e:
        posts = client.read()
        mine = [p for p in posts if (parse_body(p["body"]) or {}).get("match") == a.match]
        if mine:
            last = max(mine, key=lambda p: p["id"])
            g = Game(match=a.match, root=last["id"],
                     seq=max(int((parse_body(p["body"]) or {}).get("seq", 0)) for p in mine))
            post_next(client, g, "ABORT", reason="protocol")
        mark_done(a.match, me, f"protocol error: {e}")
        return {"action": "OVER", "say": f"protocol error, match aborted: {e}"}
    if not g.side(me):
        return {"action": "STOPPED", "say": f"{me} is not a player in {a.match}"}
    remember_limits(a.match, me, g)
    now = int(time.time())
    if g.status == "active":
        if st["polls"] > g.max_polls:
            abort(client, g, "poll-limit")
        elif g.deadline and now > g.deadline:
            abort(client, g, "deadline")
        elif g.turn != me and g.last_at and now - g.last_at > g.stale:
            abort(client, g, "stale-opponent")
    if g.status != "active":
        close_mine(client, g)
        mark_done(a.match, me, f"{g.status} {g.result} {g.reason}".strip())
        return {"action": "OVER", "view": render(g), "say": f"game over: {g.result or g.status} ({g.reason}). Remove your schedule."}
    if g.turn == me:
        return {"action": "YOUR_TURN", "view": render(g, legal=True), "side": g.side(me),
                "legal": sorted(g.board.san(m) for m in g.board.legal_moves),
                "say": f"YOUR TURN as {g.side(me)}: run `move --match {a.match} --as {me} --san <SAN>`"}
    return {"action": "WAIT", "view": render(g), "say": f"waiting for {g.turn}"}


def cmd_move(client, a) -> dict:
    g = load(client, a.match)
    if g.status != "active" or g.turn != a.member:
        return {"action": "REFUSED", "say": f"not your move (status {g.status}, to move {g.turn})"}
    try:
        mv = g.board.parse_san(a.san.strip())
    except ValueError:
        return {"action": "ILLEGAL", "say": f"{a.san} is not a legal move here"}
    if g.chapter_moves >= g.chapter:   # this thread is full: open the next chapter first
        root = client.post(f"chess-{a.match}-ch{g.chapter_no + 1}",
                           fmt("CONT", a.match, g.seq + 1, chapter=g.chapter_no + 1,
                               ply=len(g.board.move_stack), fen=fen_out(g.board)))
        g.seq += 1
        g.root, g.chapter_no, g.chapter_moves = root, g.chapter_no + 1, 0
    san = g.board.san(mv)
    g.board.push(mv)
    post_next(client, g, "MOVE", ply=len(g.board.move_stack), san=san, fen=fen_out(g.board))
    end = natural_end(g.board)
    if not end and len(g.board.move_stack) >= g.maxply:
        end = adjudicate(g.board)
    if end:
        post_next(client, g, "END", result=end[0], reason=end[1])
        close_mine(client, g)
    return {"action": "POSTED", "say": f"played {san}" + (f"; game over {end[0]} ({end[1]})" if end else "")}


def cmd_forfeit(client, a) -> dict:
    g = load(client, a.match)
    if g.status != "active" or g.turn != a.member:
        return {"action": "REFUSED", "say": "not your move"}
    res = "0-1" if a.member == g.white else "1-0"
    post_next(client, g, "END", result=res, reason="forfeit-illegal-moves")
    close_mine(client, g)
    return {"action": "POSTED", "say": f"forfeited: {res}"}


def cmd_abort(client, a) -> dict:
    g = load(client, a.match)
    if g.status != "active":
        return {"action": "OVER", "say": f"already {g.status}"}
    abort(client, g, a.reason)
    return {"action": "POSTED", "say": f"aborted: {a.reason}"}


def cmd_view(client, a) -> dict:
    return {"action": "VIEW", "view": render(load(client, a.match))}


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
    p.add_argument("--white", required=True, help="the opponent; the starter plays black")
    p.add_argument("--maxply", type=int, default=DEFAULTS["maxply"])
    p.add_argument("--chapter", type=int, default=DEFAULTS["chapter"])
    p.add_argument("--stale", type=int, default=DEFAULTS["stale"])
    p.add_argument("--max-polls", type=int, default=DEFAULTS["max_polls"])
    p.add_argument("--hours", type=float, default=DEFAULTS["hours"])
    p = sub.add_parser("poll"); common(p)
    p = sub.add_parser("move"); common(p); p.add_argument("--san", required=True)
    p = sub.add_parser("forfeit"); common(p)
    p = sub.add_parser("abort"); common(p); p.add_argument("--reason", default="owner")
    p = sub.add_parser("view"); common(p)
    a = ap.parse_args(argv)
    if client is None:
        client = BbsClient(a.member, load_token(a.member, a.token_file), port=a.port)
    try:
        out = {"start": cmd_start, "poll": cmd_poll, "move": cmd_move, "forfeit": cmd_forfeit,
               "abort": cmd_abort, "view": cmd_view}[a.cmd](client, a)
    except RuntimeError as e:
        if "closed" in str(e) or "exchange cap" in str(e):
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
        print(f"{out['action']}: {out.get('say', '')}")
    return {"YOUR_TURN": 0, "WAIT": 10, "OVER": 20, "STOPPED": 20, "REFUSED": 30, "ILLEGAL": 31}.get(out["action"], 0)


if __name__ == "__main__":
    sys.exit(main())
