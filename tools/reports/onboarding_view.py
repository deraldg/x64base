"""Render the local Portal's read-only overview from the onboarding sources."""

from __future__ import annotations

import base64
import hashlib
from html import escape
from pathlib import Path
import re
import sys


ROOT = Path(__file__).resolve().parents[2]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))
from labtalk.ai_portal import recall  # noqa: E402


ONBOARDING_PATH = "/AI/onboarding"
SEED = "labtalk/ai_portal/AI_TIER1_SEED_V1.md"
LAWS = "labtalk/ai_portal/AI_AGENT_LAWS_SEED_V1.md"
SNAPSHOT = "labtalk/ai_portal/TIER0_STATE.md"
READERS = {
    SEED: ("tier-1-seed", "Tier 1 Seed"),
    LAWS: ("agent-laws", "Agent Laws"),
    SNAPSHOT: ("tier-0-snapshot", "Tier 0 snapshot"),
}

# The website's theme rules, applied here. Light is the default (owner ruling
# 2026-08-11), html.dark overrides it, and the light / dark / system choice lives
# in localStorage["theme"], the one key the website, reports and console share.
# The palette copies the tokens in the site's app/globals.css. Rules below the two
# palette blocks use var() only: a literal colour there would be wrong in one theme.
STYLE = """
:root {
  color-scheme: light;
  --bg: #f6f9fc; --fg: #0a1320; --muted: #374960; --card: #ffffff;
  --border: #d0ddeb; --brand: #0a7d8a; --orange: #b45913; --green: #15803d;
}
html.dark {
  color-scheme: dark;
  --bg: #050c14; --fg: #e9f0ff; --muted: #96aac8; --card: #0c1624;
  --border: #1e2e48; --brand: #60c8d4; --orange: #ff9540; --green: #4ade80;
}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);
font:16px/1.55 Inter,ui-sans-serif,system-ui,-apple-system,"Segoe UI",sans-serif}
header{display:flex;align-items:center;justify-content:space-between;gap:1rem;background:var(--card);
border-bottom:1px solid var(--border);padding:.75rem max(1rem,calc((100% - 66rem)/2))}
main{max-width:68rem;margin:auto;padding:1.75rem 1rem 4rem}
h1,h2{line-height:1.18}h1{margin:.35rem 0}h2{margin:.2rem 0 .65rem}
a{color:var(--brand);text-underline-offset:.18em}
.theme{border:1px solid var(--brand);border-radius:.5rem;background:var(--card);color:var(--fg);
padding:.2rem .65rem;font:inherit;font-size:.84rem;cursor:pointer}
.theme:hover{background:var(--brand);color:var(--bg)}
.badge{display:inline-block;border:1px solid var(--green);border-radius:999px;padding:.15rem .65rem;
background:var(--card);color:var(--green);font-size:.84rem}
.intro,.meta{color:var(--muted)}.jump{display:flex;flex-wrap:wrap;gap:.5rem 1.2rem;margin:.9rem 0}
section,.order{background:var(--card);border:1px solid var(--border);border-radius:.8rem;padding:1.2rem;margin-top:1rem}
.order ol{display:flex;flex-wrap:wrap;gap:.35rem 2.4rem;margin:.4rem 0 0;padding-left:1.4rem}
.state{border-left:3px solid var(--green);background:var(--bg);padding:.6rem .9rem;border-radius:0 .4rem .4rem 0}
.state.differs{border-left-color:var(--orange)}
details{border-top:1px solid var(--border);margin-top:.7rem;padding-top:.7rem}
summary{cursor:pointer;font-weight:600;color:var(--brand)}
summary:hover{text-decoration:underline}
summary:focus-visible,a:focus-visible,button:focus-visible{outline:2px solid var(--brand);outline-offset:3px}
li{margin:.25rem 0}code{overflow-wrap:anywhere}small{display:block;color:var(--muted)}
code,pre{font-family:"JetBrains Mono",ui-monospace,Consolas,monospace;font-size:.88em}
pre{padding:1rem;background:var(--bg);border-radius:.5rem;border:1px solid var(--border);
white-space:pre-wrap;overflow-wrap:anywhere;max-height:35rem;overflow:auto}
"""

# Same logic as the no-flash script in the site's app/layout.tsx and in
# build_reports.py. It runs before the stylesheet so the first paint is right.
THEME_SCRIPT = (
    "(function(){try{var t=localStorage.getItem('theme')||'light';"
    "var d=t==='dark'||(t==='system'&&window.matchMedia("
    "'(prefers-color-scheme: dark)').matches);"
    "document.documentElement.classList.toggle('dark',d);}catch(e){}})();"
)
TOGGLE_SCRIPT = """(function(){
var order=['light','dark','system'],button=document.getElementById('theme');
var media=window.matchMedia('(prefers-color-scheme: dark)'),mode='light';
function show(){
document.documentElement.classList.toggle('dark',mode==='dark'||(mode==='system'&&media.matches));
var next=order[(order.indexOf(mode)+1)%3];
button.textContent='Theme: '+mode;
button.setAttribute('aria-label','Theme is '+mode+'. Switch to '+next+'.');
}
try{mode=localStorage.getItem('theme')||'light';}catch(e){}
if(order.indexOf(mode)<0)mode='light';
button.addEventListener('click',function(){
mode=order[(order.indexOf(mode)+1)%3];
try{localStorage.setItem('theme',mode);}catch(e){}
show();
});
media.addEventListener('change',show);
show();button.hidden=false;
})();"""


def _csp_hash(script: str) -> str:
    digest = hashlib.sha256(script.encode("utf-8")).digest()
    return f"'sha256-{base64.b64encode(digest).decode('ascii')}'"


# Only the two scripts above may run; everything else stays denied.
CONTENT_SECURITY_POLICY = (
    "default-src 'none'; style-src 'unsafe-inline'; "
    f"script-src {_csp_hash(THEME_SCRIPT)} {_csp_hash(TOGGLE_SCRIPT)}; "
    "frame-ancestors 'none'; form-action 'none'"
)


def source_file(root: Path, relative: str) -> Path:
    """Read only fixed sources within the local repository."""
    path = (root / relative).resolve()
    if not path.is_relative_to(root.resolve()) or not path.is_file():
        raise FileNotFoundError(relative)
    return path


def reader(root: Path, relative: str, *, expanded: bool = False) -> str:
    anchor, title = READERS[relative]
    try:
        text = source_file(root, relative).read_text(encoding="utf-8-sig")
        content = f'<pre tabindex="0">{escape(text)}</pre>'
    except (OSError, UnicodeError):
        content = '<p role="status">Source unavailable in this checkout.</p>'
    opened = " open" if expanded else ""
    return (
        f'<details id="{anchor}"{opened}><summary>{title}</summary>'
        f'<p class="meta"><code>{relative}</code></p>{content}</details>'
    )


def checkout_head(root: Path) -> tuple[str, str] | None:
    """Return (branch, commit) by reading Git's files, without running git."""
    try:
        git_dir = root / ".git"
        if git_dir.is_file():
            git_dir = root / git_dir.read_text(encoding="utf-8").split(":", 1)[1].strip()
        common = git_dir
        if (git_dir / "commondir").is_file():
            common = git_dir / (git_dir / "commondir").read_text(encoding="utf-8").strip()
        head = (git_dir / "HEAD").read_text(encoding="utf-8").strip()
        if not head.startswith("ref: "):
            return "detached HEAD", head
        ref = head[5:]
        branch = ref.removeprefix("refs/heads/")
        if (common / ref).is_file():
            return branch, (common / ref).read_text(encoding="utf-8").strip()
        for line in (common / "packed-refs").read_text(encoding="utf-8").splitlines():
            commit, _, name = line.partition(" ")
            if name == ref:
                return branch, commit
    except (OSError, UnicodeError, IndexError):
        pass
    return None


def snapshot_status(root: Path) -> str:
    """Compare the commit recorded in the saved snapshot with this checkout."""
    try:
        text = source_file(root, SNAPSHOT).read_text(encoding="utf-8-sig")
    except (OSError, UnicodeError):
        return ""
    fields = dict(re.findall(r"^[ \t]+(branch|HEAD|generated_utc)[ \t]*:[ \t]*(\S+)", text, re.MULTILINE))
    current = checkout_head(root)
    if current is None or not re.fullmatch(r"[0-9a-f]{7,64}", fields.get("HEAD", "")):
        return ('<p class="state differs" role="status">The snapshot could not be compared '
                "with this checkout.</p>")
    branch, commit = current
    recorded = (f"commit <code>{escape(fields['HEAD'])}</code> on "
                f"<code>{escape(fields.get('branch', 'unknown'))}</code>, "
                f"generated {escape(fields.get('generated_utc', 'at an unknown time'))}")
    if commit.startswith(fields["HEAD"]) and fields.get("branch") == branch:
        return f'<p class="state" role="status">The snapshot matches this checkout: {recorded}.</p>'
    return (f'<p class="state differs" role="status"><strong>The snapshot is not from this commit.</strong> '
            f"It records {recorded}. This checkout is at <code>{escape(commit[:10])}</code> on "
            f"<code>{escape(branch)}</code>. To refresh it, run "
            r"<code>.\tools\staging\refresh-tier0.ps1</code>.</p>")


def inventory(nodes: list[dict], *, in_recall_order: bool = False) -> str:
    items = []
    ordered = nodes if in_recall_order else sorted(
        nodes, key=lambda item: (item.get("label") or item["id"]).casefold()
    )
    for node in ordered:
        label = escape(node.get("label") or node["id"])
        source = escape(node["path"])
        anchor = escape(node.get("anchor") or "")
        extra = f" &mdash; {anchor}" if anchor else ""
        items.append(f'<li>{label}<small><code>{source}</code>{extra}</small></li>')
    tag = "ol" if in_recall_order else "ul"
    return f"<{tag}>" + "".join(items) + f"</{tag}>"


def counts(nodes: list[dict]) -> str:
    files = len({node["path"] for node in nodes})
    return f"{len(nodes)} indexed entries across {files} source files"


def render(root: Path) -> str:
    source_file(root, recall.REGISTRY)
    graph = recall.load(root)
    tiers = {
        tier: [node for node in graph["nodes"] if str(node.get("tier")) == str(tier)]
        for tier in (0, 1, 2)
    }
    order = []
    for entry in graph["entry_path"]:
        relative = entry["path"]
        if relative in READERS:
            anchor, title = READERS[relative]
            order.append(f'<li><a href="#{anchor}">{title}</a></li>')
        else:
            order.append(f'<li><code>{escape(relative)}</code></li>')
    triggers = []
    for trigger in graph["triggers"]:
        nodes = [node for _, _, node in recall.walk(graph, trigger["id"])]
        label = escape(trigger.get("label") or trigger["id"])
        triggers.append(
            f'<details><summary>{label}</summary>{inventory(nodes, in_recall_order=True)}</details>'
        )
    tier1 = [node for node in tiers[1] if node["path"] not in {SEED, LAWS}]
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="robots" content="noindex, nofollow">
<title>AI Portal Onboarding | DotTalk++</title>
<script>{THEME_SCRIPT}</script><style>{STYLE}</style></head>
<body><header><span><a href="/AI/">AI Portal</a> / Onboarding</span>
<button id="theme" class="theme" type="button" hidden>Theme</button></header><main>
<span class="badge">Local only &middot; Read-only</span>
<h1>AI Portal Onboarding</h1>
<p class="intro">One guide to the startup rules, the current checkout, and the references you need for a task.</p>
<nav class="jump" aria-label="Jump to a tier">
<a href="#tier-1">Tier 1: Startup rules</a>
<a href="#tier-0">Tier 0: Current state</a>
<a href="#tier-2">Tier 2: Reference</a></nav>
<div class="order"><strong>Read in this order</strong><ol>{''.join(order)}</ol>
<p class="meta">Use Tier 2 as needed after the startup reads.</p></div>
<section id="tier-1"><h2>Tier 1 &mdash; Startup rules</h2>
<p>Repository roles, authorization, safety rules, and the checks to make before you act.</p>
{reader(root, SEED)}{reader(root, LAWS)}
<details><summary>Tier 1 reference index &middot; {counts(tiers[1])}</summary>
<p class="meta">The index count includes the seed and laws above.</p>
{inventory(tier1)}</details></section>
<section id="tier-0"><h2>Tier 0 &mdash; Current state</h2>
<p>Branch and target, lane claims, handoff guidance, and recorded staleness warnings.</p>
<p class="meta">This is the saved, generated snapshot. Reloading this page reads the file again;
it does not regenerate the snapshot.</p>{snapshot_status(root)}{reader(root, SNAPSHOT, expanded=True)}</section>
<section id="tier-2"><h2>Tier 2 &mdash; Reference on demand</h2>
<p>Procedures, design decisions, and evidence indexed by the Recall graph.</p>
<details><summary>Browse by task ({len(triggers)} Recall triggers)</summary>
{''.join(triggers)}</details>
<details><summary>All Tier 2 entries &middot; {counts(tiers[2])}</summary>
{inventory(tiers[2])}</details></section>
</main><script>{TOGGLE_SCRIPT}</script></body></html>"""
