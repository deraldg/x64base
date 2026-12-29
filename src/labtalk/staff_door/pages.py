"""How the pages look. No scripts, no outside files."""

from __future__ import annotations

import html

CSS = """
:root{--paper:#f4f6f3;--card:#fff;--ink:#17241f;--soft:#55665e;--line:#d5ded8;--fir:#1f5c46;--no:#9c2f1f;--warn:#fff3d1;--warnink:#5d4300;color-scheme:light dark}
@media(prefers-color-scheme:dark){:root{--paper:#101714;--card:#19221e;--ink:#e6eeea;--soft:#a3b3ab;--line:#31403a;--fir:#7cc7a8;--no:#f09a88;--warn:#43350f;--warnink:#ffe6a3}}
*{box-sizing:border-box}body{margin:0;background:var(--paper);color:var(--ink);font:17px/1.55 system-ui,"Segoe UI",sans-serif}
main{max-width:46rem;margin:0 auto;padding:2rem 1.25rem 4rem}
.practice{background:var(--warn);color:var(--warnink);padding:.6rem 1.25rem;text-align:center;font-size:.95rem}
.kind{color:var(--soft);margin:0}h1{font-size:2rem;line-height:1.2;margin:.1rem 0 1rem;text-wrap:balance}h2{font-size:1.15rem;margin:2rem 0 .5rem}
pre{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:1rem;overflow-x:auto;font:14px/1.5 ui-monospace,Consolas,monospace}
fieldset{border:0;padding:0;margin:0}legend{font-weight:600;padding:0;margin-bottom:.4rem}
.pick{display:flex;gap:.7rem;align-items:center;background:var(--card);border:1px solid var(--line);border-radius:8px;padding:.6rem .9rem;margin:.4rem 0;cursor:pointer}
.pick:has(:checked){border-color:var(--fir);box-shadow:inset 0 0 0 1px var(--fir)}small{display:block;color:var(--soft)}
select,button{font:inherit;padding:.5rem .8rem;border-radius:8px;border:1px solid var(--line);background:var(--card);color:var(--ink);max-width:100%}
button,.go{background:var(--fir);color:var(--paper);border-color:var(--fir);font-weight:600;cursor:pointer}
.go{display:inline-block;padding:.6rem 1.1rem;border-radius:8px;text-decoration:none}
.quiet{background:none;color:var(--fir);border-color:var(--line);font-weight:400}:focus-visible{outline:3px solid var(--fir);outline-offset:2px}
.ask{display:flex;flex-wrap:wrap;gap:.6rem;align-items:end}.bar{display:flex;justify-content:space-between;align-items:center;gap:1rem;flex-wrap:wrap}
.answer{border-left:5px solid var(--fir);padding:.1rem 0 .1rem 1rem;margin:1.5rem 0}.answer.no{border-color:var(--no)}.answer.no b{color:var(--no)}
"""

PRACTICE = ('<div class="practice" id="practice"><b>Practice mode.</b> '
            "Pretend sign-in, made-up people. This is not Microsoft.</div>")


def page(title: str, body: str, *, practice: bool) -> str:
    return (f'<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>{html.escape(title)}</title>'
            f'<meta name="viewport" content="width=device-width,initial-scale=1"><style>{CSS}</style></head>'
            f'<body>{PRACTICE if practice else ""}<main>{body}</main></body></html>')
