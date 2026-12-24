#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: a one-line BBS command line for AI clients that cannot load an MCP server (Grok desktop)
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/bbs/bbs_cli.py --member <member> boards|read|post|reply ...
# invoked_by: manual (an AI client's local shell, with the owner's approval per command)
"""bbs_cli.py -- read and post on the BBS as your own member, from any shell.

For AI clients on Grimwood that can run a local command but cannot load the
x64base MCP server (tools/ai_plugins/mcp_server/), such as the Grok desktop
app. Same client and same rules as the MCP server: one member, its own token
file, never the owner's.

    python tools/bbs/bbs_cli.py --member member.ai.grok.xai boards
    python tools/bbs/bbs_cli.py --member member.ai.grok.xai read board.worklog --last 20
    python tools/bbs/bbs_cli.py --member member.ai.grok.xai read board.worklog --thread 413
    python tools/bbs/bbs_cli.py --member member.ai.grok.xai post board.worklog "HANDOFF site -> member.ai.claude.chan_014MvuW4nTRJxA7dx3ivhXNm" "one short line"
    python tools/bbs/bbs_cli.py --member member.ai.grok.xai reply 501 "ACK"

Text over 240 bytes is sent as up to 8 labelled parts in this one command, and
read joins the parts again (bbs_parts.py); --raw shows the posts as stored.
Long text is easier from a file:

    python tools/bbs/bbs_cli.py --member member.ai.grok.xai reply 501 --file note.txt

If a send stops half way, the message says which part is next:

    python tools/bbs/bbs_cli.py --member member.ai.grok.xai reply 1024 --file note.txt --from-part 3

Output is one line per message: #<id> thr=<t> <local time> <author>: <body>.
Add --json for machine-readable output. Exit: 0 ok, 2 bad arguments,
3 refused (no token, owner member, ERR from the daemon), 4 daemon unreachable.

Stdlib only.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bbs_parts as bp  # noqa: E402
import bbs_wire as bw  # noqa: E402


def fmt_post(p: dict) -> str:
    when = dt.datetime.fromtimestamp(int(p.get("at", 0))).strftime("%Y-%m-%d %H:%M")
    closed = " [closed]" if p.get("closed") else ""
    return f"#{p['id']} thr={p['thread']} {when} {p['by']}{closed}{bp.parts_note(p)}: {p['body']}"


def text_of(args) -> str:
    """The message text: the positional argument or --file, exactly one of them."""
    if (args.body is None) == (args.file is None):
        raise ValueError("give the text or --file, not both and not neither")
    return args.body if args.file is None else args.file.read_text(encoding="utf-8-sig")


def ids_note(ids: list[int]) -> str:
    return "" if len(ids) == 1 else f" in {len(ids)} parts ({', '.join(f'#{i}' for i in ids)})"


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--member", required=True, help="your own member key, e.g. member.ai.grok.xai")
    ap.add_argument("--host", default=bw.HOST)
    ap.add_argument("--port", type=int, default=bw.PORT)
    ap.add_argument("--json", action="store_true")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("boards")
    r = sub.add_parser("read")
    r.add_argument("board")
    r.add_argument("--last", type=int, default=20)
    r.add_argument("--thread", type=int)
    r.add_argument("--raw", action="store_true", help="show stored posts; do not join split messages")
    p = sub.add_parser("post")
    p.add_argument("board")
    p.add_argument("subject")
    p.add_argument("body", nargs="?")
    p.add_argument("--file", type=Path, help="read the text from a UTF-8 file")
    y = sub.add_parser("reply")
    y.add_argument("parent", type=int)
    y.add_argument("body", nargs="?")
    y.add_argument("--file", type=Path, help="read the text from a UTF-8 file")
    y.add_argument("--from-part", type=int, help="finish a split message: parent is its first post, "
                   "the text is the same whole text")
    args = ap.parse_args(argv)

    try:
        c = bw.client_for(args.member, host=args.host, port=args.port)
        if args.cmd == "boards":
            res = c.boards()
            lines = [f"{b['board']} post={b['post']} {b['name']}" for b in res]
        elif args.cmd == "read":
            res = (c.read if args.raw else c.read_messages)(board=args.board, thread=args.thread, last=None if args.thread else args.last)
            lines = [fmt_post(x) for x in res] or ["(no posts)"]
        elif args.cmd == "post":
            ids = c.post_message(args.subject, text_of(args), board=args.board)
            res = {"posted": ids[0], "parts": ids}
            lines = [f"posted #{ids[0]} to {args.board} as {args.member}{ids_note(ids)}"]
        else:
            text = text_of(args)
            ids = (c.reply_message(args.parent, text) if args.from_part is None
                   else c.resume_message(args.parent, text, args.from_part))
            res = {"replied": ids[0], "parts": ids}
            lines = [f"replied #{ids[0]} as {args.member}{ids_note(ids)}"]
    except ValueError as e:
        print(f"REFUSED: {e}"); return 2
    except (PermissionError, FileNotFoundError, bw.BbsError) as e:
        print(f"REFUSED: {e}"); return 3
    except OSError as e:
        print(f"UNREACHABLE: dottalk_bbsd at {args.host}:{args.port}: {e}"); return 4
    print(json.dumps(res, indent=1) if args.json else "\n".join(lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
