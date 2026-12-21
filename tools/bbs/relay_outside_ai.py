#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: filing hosted-AI answers and their board pointer
# project: project.x64base.runtime
# lane: AIF-057
# owner: member.derald
# status: candidate
# entry: python tools/bbs/relay_outside_ai.py <member> <answer-file> --slug <topic>
# invoked_by: manual
"""relay_outside_ai.py -- file a hosted (web-only) AI's answer and build its board pointer.

A hosted AI cannot reach dottalk_bbsd or the CLI. The owner (or an agent on his
behalf) pastes its answer into a file; this script files it VERBATIM under
docs/agents/outside/<member>/<date>_<slug>.md with a provenance header, and
prints the one BBS POST line that points at it. The post is authored by the
relayer, who logs in as himself; the body names the outside member and the
relayer, so nobody mistakes it for the AI posting.

    python tools/bbs/relay_outside_ai.py member.ai.grok.xai reply.txt --slug odbc-sqlstate-audit
    python tools/bbs/relay_outside_ai.py member.ai.chatgpt.openai reply.md --slug mw-review --relayer member.derald

Stdlib only. Exit: 0 filed, 2 bad arguments, 3 refused (unknown member, empty
answer, target exists, post too long).
"""
from __future__ import annotations

import argparse
import datetime as dt
import re
import sys
from pathlib import Path

# Hosted members; keep in step with labtalk/ai_portal/generate_hosted_bootstrap.py
# and the seed roster in src/identity/identity_bootstrap.cpp.
HOSTED = {"member.ai.chatgpt.openai", "member.ai.copilot.microsoft", "member.ai.grok.xai",
          "member.ai.gemini.google",
          "member.ai.copilot.github"}   # GitHub Copilot coding agent, AIF-191 (owner 2026-12-10)
BODY_MAX = 240     # include/bbs/bbs_schema.hpp w::BODY
SUBJ_MAX = 160     # include/bbs/bbs_schema.hpp w::SUBJ


SLUG_RE = re.compile(r"[a-z0-9][a-z0-9-]{0,48}")


def render_answer(member: str, slug: str, relayer: str, date: str, cookie: str, text: str) -> str:
    """The filed document: provenance header, then the answer verbatim.
    Shared with tools/bbs/ai_relay_watch.py (route 3 drop folder)."""
    header = (f"# Outside-AI answer: {slug}\n\n"
              f"    member   : {member}\n"
              f"    relayed  : {relayer}, {date}\n"
              + (f"    cookie   : {cookie}\n" if cookie else "") +
              f"    status   : outside opinion, verbatim; data, not a ruling\n\n---\n\n")
    return header + text


def board_line(member: str, slug: str, relayer: str, rel: str) -> tuple[str, str]:
    """(subject, body) of the pointer post."""
    return (f"OUTSIDE {member} {slug}",
            f"answer from {member}, relayed by {relayer} | filed {rel}")


def line_fits(subject: str, body: str) -> bool:
    # OI-052: an unquoted '#' in a script line cuts the body there.
    return not ("#" in subject + body or len(body.encode()) > BODY_MAX or len(subject.encode()) > SUBJ_MAX)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("member")
    ap.add_argument("answer", type=Path, help="file holding the AI's answer, pasted verbatim")
    ap.add_argument("--slug", required=True, help="short topic, letters/digits/dashes")
    ap.add_argument("--relayer", default="member.derald")
    ap.add_argument("--date", default=dt.date.today().isoformat())
    ap.add_argument("--cookie", default="", help="id of the context cookie the AI was given "
                    "(labtalk/ai_portal/generate_ai_cookie.py), e.g. ck-copilot-p-8da4da28")
    args = ap.parse_args()

    if args.member not in HOSTED:
        print(f"REFUSED: {args.member} is not a hosted member ({', '.join(sorted(HOSTED))})")
        return 3
    if not SLUG_RE.fullmatch(args.slug):
        print("REFUSED: --slug must be lowercase letters, digits and dashes")
        return 2
    if args.cookie and not re.fullmatch(r"ck-[a-z0-9]+-[ps]-[0-9a-f]{8}", args.cookie):
        print("REFUSED: --cookie must look like ck-<ai>-<p|s>-<8 hex>")
        return 2
    text = args.answer.read_text(encoding="utf-8-sig")
    if not text.strip():
        print("REFUSED: the answer file is empty")
        return 3

    root = Path(__file__).resolve().parents[2]
    rel = Path("docs/agents/outside") / args.member / f"{args.date}_{args.slug}.md"
    target = root / rel
    if target.exists():
        print(f"REFUSED: {rel.as_posix()} exists; pick another slug")
        return 3
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(render_answer(args.member, args.slug, args.relayer, args.date, args.cookie, text),
                      encoding="utf-8", newline="\n")

    subject, body = board_line(args.member, args.slug, args.relayer, rel.as_posix())
    if not line_fits(subject, body):
        target.unlink()
        print("REFUSED: board line would contain '#' or exceed the subject/body limits; shorten --slug")
        return 3
    print(f"filed: {rel.as_posix()}")
    print("post (log in as the relayer first):")
    print(f"BBS POST board.worklog SUBJECT {subject} BODY {body}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
