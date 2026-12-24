#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: part labels for a BBS message split over several posts: split, label, and join back
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: import bbs_parts  (library; pure functions, no I/O)
# invoked_by: tools/bbs/bbs_wire.py, tools/bbs/bbs_cli.py, tools/ai_plugins/mcp_server/x64base_mcp.py, tools/bbs/handoff_status.py
"""bbs_parts.py -- connectors for a message that needs more than one BBS post.

A post body holds 240 bytes. Owner 2026-12-24 PT: split messages should carry
connectors "like tcp packets". The label is the first thing in each body:

    #1024  [part 1/3] first text ...
    #1025  [part 2/3 of 1024] more text ...
    #1027  [part 3/3 of 1024] the rest

The first part's post id is the message id, so nothing new is stored and the
daemon is unchanged. Author + "2/3" would not be enough: several Grok bots post
as one member, and two of their messages can interleave in one thread.

No '#' in the label: an unquoted '#' cuts a body in a script line (OI-052).
Old hand-typed counts ("1/2", "[2/24]") and Codex's "FINDING 1/5" posts lack the
word "part" and are never joined.

Stdlib only.
"""
from __future__ import annotations

import re

MAX_PARTS = 8           # longer text belongs in a file with a pointer post
ID_WIDTH = 10           # room kept for the message id, so parts are sized before it is known
LABEL = re.compile(r"\[part (\d{1,2})/(\d{1,2})(?: of (\d+))?\] ")


def label(i: int, n: int, msg_id: int | None = None) -> str:
    return f"[part {i}/{n}] " if i == 1 else f"[part {i}/{n} of {msg_id}] "


def one_line(text: str) -> str:
    """The wire carries one line per post; a line break becomes ' | '."""
    return " | ".join(" ".join(ln.split()) for ln in (text or "").splitlines() if ln.strip())


def split_text(text: str, limit: int, max_parts: int = MAX_PARTS) -> list[str]:
    """Unlabelled chunks: [text] when it fits one post, else pieces that fit once labelled.

    Breaks between words, so member keys and links stay whole; only a word longer
    than a whole part is cut. Raises ValueError when empty or over max_parts."""
    line = one_line(text)
    if not line:
        raise ValueError("empty text")
    if len(line.encode("utf-8")) <= limit:
        return [line]
    room = limit - len(label(max_parts, max_parts, 10 ** ID_WIDTH - 1))
    chunks: list[str] = []
    cur = ""
    for word in line.split(" "):
        joined = f"{cur} {word}" if cur else word
        if len(joined.encode("utf-8")) <= room:
            cur = joined
            continue
        if cur:
            chunks.append(cur)
        while len(word.encode("utf-8")) > room:
            k = room
            while len(word[:k].encode("utf-8")) > room:
                k -= 1
            chunks.append(word[:k])
            word = word[k:]
        cur = word
    chunks.append(cur)
    if len(chunks) > max_parts:
        raise ValueError(f"{len(line.encode('utf-8'))} bytes needs {len(chunks)} parts; the limit is {max_parts}. "
                         f"Put the detail in a file or lane doc and post a pointer.")
    return chunks


def join_posts(posts: list[dict]) -> list[dict]:
    """Posts (dicts with id, by, body) with labelled parts merged into one entry each.

    A merged entry is a copy of the message's first post seen, with id = the message
    id, body = the text in part order with a note where a part is absent, and
    parts / total / missing added. A part belongs to a message only when its author
    is the same. The first copy of a repeated part wins. Other posts pass through
    untouched, in their place."""
    out: list[dict] = []
    seen: dict[tuple, dict] = {}
    for p in posts:
        m = LABEL.match(p.get("body", ""))
        i, n = (int(m[1]), int(m[2])) if m else (0, 0)
        # The label is well formed when only part 1 omits the message id.
        if not m or not 1 <= i <= n or n < 2 or (i == 1) != (m[3] is None):
            out.append(p)
            continue
        msg = p["id"] if i == 1 else int(m[3])
        key = (msg, n, p.get("by"))
        e = seen.get(key)
        if e is None:
            e = seen[key] = dict(p, id=msg, total=n, _got={})
            out.append(e)
        e["_got"].setdefault(i, (p["id"], p["body"][m.end():]))
    for e in seen.values():
        got = e.pop("_got")
        e["parts"] = [got[i][0] for i in sorted(got)]
        e["missing"] = [i for i in range(1, e["total"] + 1) if i not in got]
        e["body"] = " ".join(got[i][1] if i in got else f"[MISSING part {i} of {e['total']}]"
                             for i in range(1, e["total"] + 1))
    return out


def parts_note(post: dict) -> str:
    """' [4 parts]' or ' [2 of 4 parts, MISSING 3,4]'; '' for a plain post."""
    if "total" not in post:
        return ""
    if not post["missing"]:
        return f" [{post['total']} parts]"
    return (f" [{len(post['parts'])} of {post['total']} parts, MISSING "
            + ",".join(map(str, post["missing"])) + "]")
