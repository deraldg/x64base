"""The website's theme rules, shared by the pages the local gateway renders itself.

Light is the default (owner ruling 2026-08-11), html.dark overrides it, and the
light / dark / system choice lives in localStorage["theme"], the one key the
website, reports and console share. The palette copies the tokens in the site's
app/globals.css. A rule outside the two palette blocks uses var() only: a literal
colour there would be wrong in one theme.

build_reports.py keeps its own copy because two report builders lift its CSS as
text, and static/PROCESS_DIAGRAMS.html is copied to the site verbatim.
tests/test_site_theme.py fails when either copy drifts from this one.
"""

from __future__ import annotations

from html import escape


PALETTE = """
:root {
  color-scheme: light;
  --bg: #f6f9fc; --fg: #0a1320; --muted: #374960; --card: #ffffff;
  --border: #d0ddeb; --brand: #0a7d8a; --orange: #b45913; --green: #15803d; --red: #b93030;
}
html.dark {
  color-scheme: dark;
  --bg: #050c14; --fg: #e9f0ff; --muted: #96aac8; --card: #0c1624;
  --border: #1e2e48; --brand: #60c8d4; --orange: #ff9540; --green: #4ade80; --red: #f87171;
}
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

TOGGLE_BUTTON = '<button id="theme" class="theme" type="button" hidden>Theme</button>'
TOGGLE_CSS = """.theme{border:1px solid var(--brand);border-radius:.5rem;background:var(--card);color:var(--fg);
padding:.2rem .65rem;font:inherit;font-size:.84rem;cursor:pointer}
.theme:hover{background:var(--brand);color:var(--bg)}
"""

PAGE_CSS = """
body{margin:0;background:var(--bg);color:var(--fg);line-height:1.5;
font-family:Inter,ui-sans-serif,system-ui,-apple-system,"Segoe UI",sans-serif}
.wrap{max-width:64rem;margin:0 auto;padding:1rem 1rem 3rem}
a{color:var(--brand)}.default{color:var(--green)}.explicit{color:var(--orange)}
code{background:var(--card);border:1px solid var(--border);border-radius:3px;padding:0 3px;overflow-wrap:anywhere}
details{margin:.4rem 0}summary{cursor:pointer;padding:2px 0}li{margin:.35rem 0}
"""


def page(title: str, body: str) -> str:
    """A small themed page. `body` is trusted HTML; `title` is escaped."""
    return (
        '<!doctype html><html lang="en"><head><meta charset="utf-8">'
        '<meta name="viewport" content="width=device-width, initial-scale=1">'
        f"<title>{escape(title)}</title><script>{THEME_SCRIPT}</script>"
        f"<style>{PALETTE}{PAGE_CSS}</style></head>"
        f'<body><div class="wrap">{body}</div></body></html>'
    )
