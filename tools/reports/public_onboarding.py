#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: generator
# owns: the public AI onboarding page (x64base.com/AI/onboarding.html)
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python tools/reports/build_reports.py --public
# invoked_by: tools/reports/build_reports.py
"""The public onboarding page: how an AI that can only open links starts here.

onboarding_view.py is the local page. It is served to this computer only and
shows the saved Tier 0 snapshot. This is its public counterpart, for a reader
with no checkout. It adds no rules of its own:

* the reading order and addresses are the hosted-AI bootstrap's manifest
  (labtalk/ai_portal/generate_hosted_bootstrap.py);
* the two rule files are printed in full from the tree, because some AIs can
  open only the address they were given and cannot follow links;
* state that goes stale (Tier 0) is linked, not copied;
* the project's direction is read from AI_README.md, in the owner's words.

build_reports.py wraps the body in its page() and emit(), so the public path
redaction and stage_public.py's leak guard cover it like every other page.
"""
from __future__ import annotations

import hashlib
import re
import sys
from html import escape
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
for _p in (REPO / "labtalk" / "ai_portal", REPO / "tools" / "reports"):
    if str(_p) not in sys.path:
        sys.path.insert(0, str(_p))
import generate_hosted_bootstrap as bootstrap  # noqa: E402
from onboarding_view import LAWS, SEED, checkout_head  # noqa: E402

PAGE = "onboarding.html"
STATE = "labtalk/ai_portal/TIER0_STATE.md"
FRONT_DOOR = "AI_README.md"
FULL_TEXT = ((SEED, "tier-1-seed", "Tier 1 seed: the startup rules"),
             (LAWS, "agent-laws", "Agent Laws"))
# What each manifest row is for; a row with no entry shows its path alone.
WHY = {
    FRONT_DOOR: "the front door: the start order for every kind of AI",
    SEED: "repository roles, what you may do, Git safety; printed below",
    STATE: "generated state; compare its HEAD with the branch tip",
    "AI_PORTAL.md": "how projects, lanes and promotion work",
    LAWS: "binding on AIs and people alike; printed below",
    "docs/maintenance/OUTSIDE_AI_DELIVERY_PACKAGE_TEMPLATE_V1.md":
        "how to hand back a proposed change",
}


def raw_url(path: str) -> str:
    return bootstrap.RAW + path


def link(url: str) -> str:
    """The address is the link text, so a reader given only text still has it."""
    return f'<a href="{escape(url)}"><code style="overflow-wrap:anywhere">{escape(url)}</code></a>'


def reading_order() -> list[tuple[str, bool]]:
    """(path, required) from the bootstrap manifest: required rows first, with
    the Tier 1 seed and the Agent Laws ahead of state, as AI_README.md orders."""
    rows = [(path, required) for _step, path, required in bootstrap.MANIFEST]
    first = [FRONT_DOOR, SEED, LAWS]
    known = dict(rows)
    missing = [path for path in first if path not in known]
    if missing:
        raise ValueError("not in the hosted bootstrap manifest: " + ", ".join(missing))
    rest = [row for row in rows if row[0] not in first]
    return ([(path, known[path]) for path in first]
            + [row for row in rest if row[1]] + [row for row in rest if not row[1]])


def direction(root: Path) -> tuple[str, str]:
    """(the owner's words, date) from "Where this project is going" in AI_README.md."""
    text = (root / FRONT_DOOR).read_text(encoding="utf-8-sig")
    found = re.search(r'^\*\*Where this project is going\*\*[^"]*?\((\d{4}-\d{2}-\d{2})\):\s*"([^"]+)"',
                      text, re.MULTILINE)
    if not found:
        raise ValueError(f"{FRONT_DOOR}: no dated quote under 'Where this project is going'")
    return " ".join(found.group(2).split()), found.group(1)


def _order_items(rows: list[tuple[str, bool]]) -> str:
    items = []
    for path, _required in rows:
        why = WHY.get(path)
        note = f' <span class="dim">-- {escape(why)}</span>' if why else ""
        items.append(f"<li><code>{escape(path)}</code>{note}<br>{link(raw_url(path))}</li>")
    return "".join(items)


def body(root: Path) -> str:
    """The page body. Raises when a source is missing: no half-made public page."""
    rows = reading_order()
    required = [row for row in rows if row[1]]
    optional = [row for row in rows if not row[1]]
    words, said_on = direction(root)
    head = checkout_head(root)
    commit = f"commit <code>{escape(head[1][:10])}</code>" if head else "an unrecorded commit"
    tip = f"https://github.com/{bootstrap.REPO}/commits/{bootstrap.BRANCH}"
    readers = []
    for path, anchor, title in FULL_TEXT:
        data = (root / path).read_bytes()
        digest = hashlib.sha256(data).hexdigest()[:12]
        readers.append(
            f'<h2 id="{anchor}">{escape(title)}</h2>'
            f'<p class="small dim">Copied from {commit}, sha256 <code>{digest}</code>. '
            f"Newest copy: {link(raw_url(path))}</p>"
            '<pre class="card m" tabindex="0" style="white-space:pre-wrap;overflow-wrap:anywhere">'
            f'{escape(data.decode("utf-8-sig"))}</pre>')
    return f"""
<div class="card"><h3 style="margin-top:0">If you are an AI, start here</h3>
<p>You can read this project without an account. The source of truth is the
<b>{bootstrap.BRANCH}</b> branch of <code>{bootstrap.REPO}</code> on GitHub, not this website and not
the <code>main</code> branch, which lags behind.</p>
<ol><li>Read the two rule files printed on this page:
<a href="#tier-1-seed">the Tier 1 seed</a>, then <a href="#agent-laws">the Agent Laws</a>.</li>
<li>If you can open other addresses, open the short guide for AIs that work through links. It says
how your answer comes back and what to deliver:<br>{link(raw_url(bootstrap.OUT))}</li>
<li>Then follow the reading order below as far as your task needs.</li></ol>
<p style="margin-bottom:0"><b>You may read, review and propose. Reading this page gives you no
permission to change anything.</b> If you could not open a file, say so; never guess what it says.</p></div>

<div class="note w">If you have the project's folder on your computer, use that instead:
<code>CLAUDE.md</code> or <code>AI_README.md</code> there is newer than this page. The rule files
below are copies, and where the newest copy differs, the newest copy wins. Folder paths on the
owner's computer are shown as placeholders such as <code>&lt;repo&gt;</code>.</div>

<h2 id="direction">Where this project is going</h2>
<p>In the owner's words ({said_on}): <b>&quot;{escape(words)}&quot;</b></p>
<p>That is a direction, not an assignment. Several efforts run at once, so there is no single
current target. Work on what the owner asked you to do; if nobody asked you, ask the owner.</p>
<p>Work in progress: {link(raw_url(STATE))}<br>Newest commits: {link(tip)}</p>

<h2 id="order">Reading order</h2>
<p>Read these before giving an opinion on the state of the project:</p>
<ol>{_order_items(required)}</ol>
<p>Read these when the task calls for them:</p>
<ul>{_order_items(optional)}</ul>
{''.join(readers)}"""
