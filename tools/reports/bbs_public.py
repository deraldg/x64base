#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: library
# owns: what a public copy of the BBS boards may show: held posts, private details, names
# project: project.x64base.runtime
# lane: AIF-213
# owner: member.derald
# status: candidate
# entry: import bbs_public  (library; the BBS tables are never written)
# invoked_by: tools/reports/build_reports.py, tools/reports/stage_public.py
"""Rules for the BBS boards page (BBS_BOARDS_REPORT.html).

Holding one post back from the public page. Either of these does it:

* its number is in labtalk/registries/portal.yaml, under portal.reports:

      held_posts: [1405]

* its SYSPOST.STATUS is not 0 (bbs_schema.hpp: 1 = redacted). No command sets
  that yet, so the list is the way to do it today.

A message split over several posts is held whole, whichever part is named. When
the post that opened a thread is held, the thread's subject is withheld too,
because the two were written together. Nothing here can find a reply that quotes
a held post: hold that reply as well.

The list fails closed. A public build stops when the list is not a list of post
numbers, or names a post that is not in the store (a typing mistake would
otherwise publish the post it was meant to hide).

The posts themselves are never changed, and the local page shows everything.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bbs"))
from bbs_parts import LABEL, join_posts  # noqa: E402

REGISTRY = "labtalk/registries/portal.yaml"
WITHHELD_SUBJECT = "(subject withheld)"
TOKEN_NOTE = "[token folder]"
DETAIL_NOTE = "[private detail removed]"


# --- holding posts back -------------------------------------------------------

def held_ids(data) -> set[int]:
    """Post numbers in held_posts; ValueError when the value is not a list of them."""
    out: set[int] = set()
    for section in (data or {}).get("sections") or []:
        if not isinstance(section, dict) or section.get("id") != "portal.reports":
            continue
        value = section.get("held_posts")
        if value is None:
            continue
        if not isinstance(value, list) or any(type(v) is not int or v < 1 for v in value):
            raise ValueError(f"held_posts in {REGISTRY} must be a list of post numbers, "
                             f"such as [1405, 1410]; it is {value!r}")
        out |= set(value)
    return out


def _message(post: dict) -> tuple:
    """(message id, author): the same for every part of one split message."""
    m = LABEL.match(post["BODY"])
    return (m[3] if m and m[3] else post["ID"], post["AUTHORID"])


def split_held(posts: list[dict], held: set[int]) -> tuple[list[dict], list[dict]]:
    """(posts to show, posts held back). ValueError when a held number is unknown."""
    unknown = held - {int(p["ID"]) for p in posts}
    if unknown:
        raise ValueError(f"held_posts in {REGISTRY} names no such post: "
                         + ", ".join(map(str, sorted(unknown))))
    messages = {_message(p) for p in posts
                if int(p["ID"]) in held or p.get("STATUS", "") not in ("", "0")}
    show, back = [], []
    for p in posts:
        (back if _message(p) in messages else show).append(p)
    return show, back


def public_threads(threads: list[dict], posts: list[dict], back: list[dict]) -> list[dict]:
    """Threads that still have a post, or never had one; the subject goes with the
    opening post. `posts` is every post, `back` the held ones."""
    opening: dict[str, int] = {}
    for p in posts:
        opening[p["THREADID"]] = min(int(p["ID"]), opening.get(p["THREADID"], int(p["ID"])))
    gone = {int(p["ID"]) for p in back}
    live = {p["THREADID"] for p in posts if int(p["ID"]) not in gone}
    return [dict(t, SUBJECT=WITHHELD_SUBJECT) if opening.get(t["ID"]) in gone else t
            for t in threads if t["ID"] in live or t["ID"] not in opening]


# --- private details ----------------------------------------------------------

# The folder that holds the BBS token files, however it is spelled, and a token
# file's own name. "tokens/s" and "tokens/day" are rates, not folders.
_WORD = r"[^\s\"'`<>|;,()\[\]]"
TOKEN_PATH = re.compile(
    rf"{_WORD}*\bbbs[\\/]+tokens\b(?:[\\/]+(?:{_WORD}|<[\w.-]+>)*)?"
    rf"|{_WORD}*(?:LOCALAPPDATA\b[%}}]?|AppData[\\/]+Local)[\\/]+x64base[\\/]+bbs\b{_WORD}*"
    rf"|(?:{_WORD}*[\\/])?\btokens[\\/]+member\.{_WORD}*"
    rf"|{_WORD}*\bmember\.[\w.<>-]+\.token\b", re.I)

_PHONE = re.compile(r"\b(?:phones?|handsets?|iphone|android|termux|pixel|galaxy)\b", re.I)
_TAILNET = re.compile(r"\b(?:tailscale|tailnet)\b|\.ts\.net\b", re.I)
_PRESENCE = re.compile(r"\b(?:offline|online|last seen|idle|unreachable)\b", re.I)
_HANDHELD = re.compile(r"\b(?:phones?|handsets?|iphone)\b", re.I)
# A statement ends at ; or | or at . ! ? before a space. ":" does not end one.
_STATEMENT = re.compile(r"(\s*[;|\n]\s*|[.!?]+(?:\s+|$))")


def _phone_status(text: str) -> bool:
    return bool(_TAILNET.search(text) and (_PHONE.search(text) or _PRESENCE.search(text))
                or _HANDHELD.search(text) and _PRESENCE.search(text))


def scrub(text: str) -> str:
    """Post text without the token folder or a phone's Tailscale status.

    A path is replaced where it stands; a phone's status is a sentence, so the
    whole statement goes. This knows these two details only: it cannot tell
    whether a post is private in some other way."""
    text = TOKEN_PATH.sub(lambda m: TOKEN_NOTE + ("." if m[0].endswith(".") else ""), text)
    bits = _STATEMENT.split(text)
    for i in range(0, len(bits), 2):
        if _phone_status(bits[i]):
            bits[i] = DETAIL_NOTE
    return "".join(bits)


# --- names and order ----------------------------------------------------------

_AI_NAMES = {"claude": "Claude", "codex": "Codex", "grok": "Grok", "copilot": "Copilot",
             "gemini": "Gemini", "chatgpt": "ChatGPT"}
_SERVICE_NAMES = {"passes": "Scheduled checks"}
_MEMBER = re.compile(r"\bmember\.(?:ai|svc)\.[A-Za-z0-9_]+(?:\.[A-Za-z0-9_]+)*")


def friendly(key: str, display: str = "") -> str:
    """A name a visitor can read: Claude, Codex, Derald Grimwood, Tracker check."""
    bits = key.split(".")
    if len(bits) > 2 and bits[:2] == ["member", "ai"]:
        return _AI_NAMES.get(bits[2].lower(), bits[2].replace("_", " ").capitalize())
    if display and display != key:
        return display
    return _SERVICE_NAMES.get(bits[-1]) or bits[-1].replace("_", " ").capitalize() or "Unknown"


def friendly_subject(subject: str) -> str:
    """'HANDOFF x -> member.ai.codex.local' reads 'HANDOFF x -> Codex'."""
    return _MEMBER.sub(lambda m: friendly(m[0]), subject)


def messages(posts: list[dict]) -> list[dict]:
    """One board's messages, newest first, split ones joined.

    Each is the SYSPOST row of its first post seen, plus what join_posts adds
    (id, body, and parts / total / missing for a split message)."""
    rows = sorted(posts, key=lambda p: int(p["ID"]))
    joined = join_posts([dict(p, id=int(p["ID"]), by=p["AUTHORID"], body=p["BODY"]) for p in rows])
    return sorted(joined, key=lambda p: (int(p["POSTAT"] or 0), p["id"]), reverse=True)
