#!/usr/bin/env python3
"""build_contract_inventory_report.py -- the daily Command Contract Inventory.

WHAT IT RENDERS
  Every command contract whose source file was COMMITTED in the window (default
  the last seven days), newest first: status, category / effect / mutates, the
  usage forms and the worked examples verbatim from the @dottalk.usage v1
  block. Then the gaps worth deciding: contracts with no example, voluntary
  blocks ("offered, not promised"), changed command files with no contract at
  all, and empty `lane:` / `owns:` fields in the @dottalk.file header.

  The layout follows the hand-built inventory of 2026-09-13. Its two foundations
  do not: that page cut its window by file mtime and took its census from a
  filesystem walk, and its own footer said so.

NOTHING IS RE-PARSED HERE
  The census, the window and the contract parse come from
  tools/fullstack_docs/contract_inventory.py (gather + to_payload): census by
  `git ls-files`, window by `git log --since`, extractor ported from
  helpdata_source_miner.cpp. The @dottalk.file header fields come from
  tools/fullstack_docs/source_census.py (BLOCK_RE + parse_banner_fields). This
  file only selects and renders. If either parser is corrected, this page is
  corrected with it, which is the reason it imports them.

PRIVATE -- registered as report.contract_inventory in labtalk/registries/portal.yaml.

    python tools/reports/build_contract_inventory_report.py
    python tools/reports/build_contract_inventory_report.py --since "14 days ago"
    python tools/reports/build_contract_inventory_report.py --daily

Read-only. Runs read-only git (ls-files, log) through contract_inventory.py;
takes no lock and writes to no store.

Owner: member.derald . steward: member.ai.claude.cowork . lane: AIF-060 . status: candidate
"""
from __future__ import annotations

import argparse
import datetime as dt
import html
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DEFAULT_ROOT = HERE.parents[1]
REPORT = 'CONTRACT_INVENTORY_REPORT.html'
HISTORY = 'contract_inventory_history.jsonl'
CMD_FILE = re.compile(r'^src/cli/cmd_[^/]+\.cpp$')
TREND_ROWS = 30

sys.path.insert(0, str(HERE.parent / 'fullstack_docs'))
import contract_inventory as ci  # noqa: E402
import source_census as sc  # noqa: E402

e = lambda s: html.escape(str(s), quote=False)


# ------------------------------------------------------------------ collect
def header_fields(root: Path, rel: str) -> dict | None:
    """The @dottalk.file v1 banner, or None when the file carries none."""
    try:
        text = (root / rel).read_text(encoding='utf-8', errors='replace')
    except OSError:
        return None
    m = sc.BLOCK_RE.search(text.replace('\r\n', '\n'))
    return sc.parse_banner_fields(m.group(0)) if m else None


def collect(root: Path, since: str) -> dict:
    census, window, items, files_with, vol = ci.gather(root, since)
    p = ci.to_payload(root, since, census, window, items, files_with, vol)

    cards = [r for r in p['contracts'] if r['in_window'] and r['command']]
    cards.sort(key=lambda r: (r['window_last_date'], r['command']), reverse=True)
    contract_files = {r['file'] for r in cards}

    tracked = set(census)
    vol_in = sorted(f for f in vol if f in window)
    changed_cmd = sorted(f for f in window if CMD_FILE.match(f) and f in tracked)
    no_contract = [f for f in changed_cmd if f not in contract_files and f not in vol_in]

    files = sorted(contract_files | set(vol_in) | set(changed_cmd))
    headers = {f: header_fields(root, f) for f in files}
    return dict(payload=p, cards=cards, vol=vol_in, no_contract=no_contract,
                files=files, headers=headers, window=window, since=since)


def examples(r: dict) -> list[str]:
    s = r['sections']
    return s.get('EXAMPLES', []) + s.get('EXAMPLE', [])


def totals(d: dict) -> dict:
    cards, hdr = d['cards'], d['headers']
    present = [h for h in hdr.values() if h is not None]
    return dict(files=len(d['files']), contracts=len(cards), voluntary=len(d['vol']),
                no_contract=len(d['no_contract']),
                no_examples=sum(1 for r in cards if not examples(r)),
                not_supported=sum(1 for r in cards
                                  if (r['status'] or '').lower() != 'supported'),
                unregistered=sum(1 for r in cards if not r['registered']),
                no_header=sum(1 for h in hdr.values() if h is None),
                empty_lane=sum(1 for h in present if not h.get('lane')),
                empty_owns=sum(1 for h in present if not h.get('owns')))


# ------------------------------------------------------------------ history
def read_history(path: Path) -> list[dict]:
    if not path.is_file():
        return []
    rows = []
    for line in path.read_text(encoding='utf-8', errors='replace').splitlines():
        try:
            rows.append(json.loads(line))
        except json.JSONDecodeError:
            continue
    return sorted(rows, key=lambda r: r.get('date', ''))


def record(path: Path, snap: dict) -> list[dict]:
    rows = [r for r in read_history(path) if r.get('date') != snap['date']] + [snap]
    rows.sort(key=lambda r: r['date'])
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(''.join(json.dumps(r, sort_keys=True) + '\n' for r in rows),
                    encoding='utf-8')
    return rows


# ------------------------------------------------------------------- render
def borrowed(root: Path):
    src = root / 'tools' / 'reports' / 'build_reports.py'
    css, theme = '', ''
    if src.is_file():
        t = src.read_text(encoding='utf-8', errors='replace')
        m = re.search(r'^CSS\s*=\s*"""(.*?)"""', t, re.S | re.M)
        css = m.group(1) if m else ''
        m = re.search(r'^THEME_SCRIPT\s*=\s*\((.*?)\)\s*$', t, re.S | re.M)
        theme = ''.join(re.findall(r'"([^"]*)"', m.group(1))) if m else ''
    return css or 'body{font-family:sans-serif}.wrap{max-width:1080px;margin:0 auto}', theme


EXTRA_CSS = """
.ctl{display:flex;flex-wrap:wrap;gap:8px;margin:6px 0 14px}
.ctl button{font:inherit;font-size:.85rem;padding:5px 12px;border-radius:999px;cursor:pointer;
  border:1px solid currentColor;background:transparent;color:inherit;opacity:.7}
.ctl button[aria-pressed=true]{opacity:1;font-weight:600}
.cmd[hidden]{display:none}
.forms{margin:6px 0 0;padding:8px 10px;border-radius:6px;white-space:pre-wrap;
  font:12.5px/1.5 ui-monospace,Menlo,Consolas,monospace}
.kv{display:flex;flex-wrap:wrap;gap:4px 14px;margin:6px 0}
"""


def render_card(r: dict, hdr: dict | None) -> str:
    ex = examples(r)
    env = r['envelope']
    flags = []
    if not ex:
        flags.append('x')
    if (r['status'] or '').lower() != 'supported':
        flags.append('s')
    if not r['registered']:
        flags.append('u')
    st = (r['status'] or 'no status')
    stcls = 'ok' if st.lower() == 'supported' else 'warn'
    kv = [('category', r['category'])] + [
        (k.lower().replace('_', '-'), v) for k, v in env.items()]
    kv_html = ''.join(f'<span class="small"><span class="dim">{e(k)}</span> '
                      f'<code>{e(v)}</code></span>' for k, v in kv if v)
    usage = r['sections'].get('USAGE', []) + r['sections'].get('SYNTAX', [])
    usage_html = (f'<div class="small dim" style="margin-top:8px">Usage</div>'
                  f'<pre class="forms m">{e(chr(10).join(usage))}</pre>') if usage else ''
    ex_html = (f'<div class="small dim" style="margin-top:8px">Examples</div>'
               f'<pre class="forms m">{e(chr(10).join(ex))}</pre>') if ex else (
        '<div class="note w small" style="margin-top:8px">No worked example in the contract. '
        'Usage forms only -- a reader gets the shape and not a line they can type.</div>')
    reg = ('' if r['registered'] else
           ' <span class="pill bad">contract, not registered</span>')
    hdr_bits = []
    if hdr is None:
        hdr_bits.append('no @dottalk.file header')
    else:
        if not hdr.get('lane'):
            hdr_bits.append('empty lane:')
        if not hdr.get('owns'):
            hdr_bits.append('empty owns:')
    hdr_html = (f' <span class="pill warn">{e(", ".join(hdr_bits))}</span>'
                if hdr_bits else '')
    subj = r['window_last_subject']
    subj_html = f' &middot; <span class="dim">{e(subj[:110])}</span>' if subj else ''
    summ_html = f'<div style="margin-top:6px">{e(r["summary"])}</div>' if r['summary'] else ''
    return (
        f'<div class="card cmd" data-f="{" ".join(flags)}">'
        f'<h3 style="margin-top:0"><span class="m">{e(r["command"])}</span> '
        f'<span class="pill {stcls}">{e(st)}</span> '
        f'<span class="dim small">@dottalk.usage v1</span>{reg}{hdr_html}</h3>'
        f'<div class="small"><code>{e(r["file"])}</code> &middot; {e(r["window_last_date"])} '
        f'&middot; {r["window_commits"]} commit(s){subj_html}</div>'
        f'{summ_html}'
        f'<div class="kv">{kv_html}</div>{usage_html}{ex_html}</div>')


def render(root: Path, d: dict, t: dict, hist: list[dict], today: dt.date, now: str) -> str:
    css, theme = borrowed(root)
    p, cards = d['payload'], d['cards']
    hd = p['provenance']['head']
    b = []

    kpi = [(t['files'], 'files changed'), (t['contracts'], 'commands under contract'),
           (t['voluntary'], 'voluntary -- not promised'),
           (t['no_contract'], 'cmd files with no contract'),
           (t['no_examples'], 'with no worked example'),
           (t['not_supported'], 'not supported'),
           (t['empty_lane'], 'empty lane: header')]
    b.append('<div class="grid">' + ''.join(
        f'<div class="kpi"><div class="n">{e(n)}</div><div class="l">{e(l)}</div></div>'
        for n, l in kpi) + '</div>')

    prev = next((r for r in reversed(hist) if r.get('date') < today.isoformat()), None)
    if prev:
        b.append(f'<div class="note small">Last recorded day ({e(prev["date"])}): '
                 f'{prev.get("contracts")} contract(s) in window, '
                 f'{prev.get("no_examples")} with no example.</div>')

    b.append('<h2>Command contracts touched in the window</h2>')
    if cards:
        b.append('<div class="ctl" id="ctl">'
                 '<button data-k="" aria-pressed="true">All</button>'
                 '<button data-k="x" aria-pressed="false">No examples</button>'
                 '<button data-k="s" aria-pressed="false">Not supported</button>'
                 '<button data-k="u" aria-pressed="false">Not registered</button></div>'
                 '<div id="cards">')
        b.extend(render_card(r, d['headers'].get(r['file'])) for r in cards)
        b.append('</div><div class="note small" id="none" hidden>Nothing matches that '
                 'filter.</div>')
    else:
        b.append('<div class="note">No file carrying a command contract was committed '
                 'in the window.</div>')

    if d['vol']:
        b.append('<h2>Voluntary -- offered, not promised</h2>'
                 '<div class="small dim" style="margin-bottom:8px">These files carry '
                 '<code>@dottalk.usage.voluntary v1</code>, which the engine miner never '
                 'reads. They reach no store and no page. Documenting one as contract needs '
                 'an owner ruling first.</div><table><tr><th>file</th><th>last commit</th></tr>'
                 + ''.join(f'<tr><td class="m small">{e(f)}</td><td class="m small">'
                           f'{e(d["window"][f]["last_date"])}</td></tr>' for f in d['vol'])
                 + '</table>')
    if d['no_contract']:
        b.append('<h2>Command files changed with no contract</h2>'
                 '<div class="small dim" style="margin-bottom:8px">A '
                 '<code>src/cli/cmd_*.cpp</code> file committed in the window carrying neither '
                 '<code>@dottalk.usage v1</code> nor a voluntary block. Some are helpers; the '
                 'rest are commands a reader cannot get a USAGE for.</div><table>'
                 '<tr><th>file</th><th>last commit</th></tr>'
                 + ''.join(f'<tr><td class="m small">{e(f)}</td><td class="m small">'
                           f'{e(d["window"][f]["last_date"])}</td></tr>'
                           for f in d['no_contract']) + '</table>')

    gaps = [(f, h) for f, h in d['headers'].items()
            if h is None or not h.get('lane') or not h.get('owns')]
    b.append('<h2>@dottalk.file header gaps</h2>')
    no_hdr = f', and {t["no_header"]} file(s) carry no header' if t['no_header'] else ''
    if gaps:
        b.append(f'<div class="small dim" style="margin-bottom:8px">{t["empty_lane"]} of '
                 f'{len(d["files"]) - t["no_header"]} header(s) in the window have an empty '
                 f'<code>lane:</code>, {t["empty_owns"]} an empty <code>owns:</code>{no_hdr}. '
                 'Fields read by <code>source_census.py</code>.</div>'
                 '<details><summary class="small">show files</summary><table>'
                 '<tr><th>file</th><th>lane</th><th>owns</th></tr>'
                 + ''.join(
                     f'<tr><td class="m small">{e(f)}</td>'
                     + ('<td colspan="2" class="small">no header</td>' if h is None else
                        f'<td class="small">{e(h.get("lane") or "--")}</td>'
                        f'<td class="small">{e(h.get("owns") or "--")}</td>')
                     + '</tr>' for f, h in gaps)
                 + '</table></details>')
    else:
        b.append('<div class="note">Every file in the window has a header with '
                 '<code>lane:</code> and <code>owns:</code> filled.</div>')

    b.append('<h2>Trend</h2>')
    if hist:
        b.append('<table><tr><th>day</th><th>files</th><th>contracts</th><th>no example</th>'
                 '<th>voluntary</th><th>no contract</th><th>empty lane</th></tr>' + ''.join(
                     f'<tr><td class="m small">{e(r.get("date"))}</td><td>{e(r.get("files"))}</td>'
                     f'<td>{e(r.get("contracts"))}</td><td>{e(r.get("no_examples"))}</td>'
                     f'<td>{e(r.get("voluntary"))}</td><td>{e(r.get("no_contract"))}</td>'
                     f'<td>{e(r.get("empty_lane"))}</td></tr>'
                     for r in reversed(hist[-TREND_ROWS:])) + '</table>')
    else:
        b.append('<div class="note">No recorded days yet; the scheduled <code>--daily</code> '
                 f'run adds one row per day to <code>docs/reports/daily/{HISTORY}</code>.</div>')

    b.append('<div class="note"><b>How this list was built</b><br><span class="small">'
             f'Census from <code>git ls-files</code>; window from '
             f'<code>git log --since="{e(d["since"])}"</code>, cut at '
             f'<code>{e(hd["sha"][:12])}</code> ({e(hd["date"])}). Neither uses file mtime. '
             'A command whose behaviour changed through an edit to a file it depends on is '
             'still missed: the window is per file, not per behaviour. Parsers: '
             '<code>contract_inventory.py</code> (a port of the engine miner) and '
             '<code>source_census.py</code>.</span><pre class="m" style="margin:7px 0 0">'
             'python tools/reports/build_contract_inventory_report.py</pre></div>')

    script = """<script>(function(){var c=document.getElementById('ctl');if(!c)return;
var bs=c.querySelectorAll('button'),cs=document.querySelectorAll('.cmd'),no=document.getElementById('none');
bs.forEach(function(b){b.onclick=function(){var k=b.dataset.k,n=0;
bs.forEach(function(x){x.setAttribute('aria-pressed',String(x===b))});
cs.forEach(function(el){var on=!k||(' '+el.dataset.f+' ').indexOf(' '+k+' ')>=0;el.hidden=!on;if(on)n++});
no.hidden=n>0;}})})();</script>"""

    return f"""<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>DotTalk++ AI -- Command Contract Inventory</title>
<style>{css}{EXTRA_CSS}</style><script>{theme}</script></head><body><div class="wrap" data-pagefind-body>
<div class="band priv">PRIVATE -- DO NOT PUBLISH. Contract gaps and work in progress. Local use only. See docs/reports/REPORTS_PUBLICATION_NOTE_V1.md</div>
<h1>Command Contract Inventory</h1>
<div class="sub">Command contracts whose source was committed since <b>{e(d['since'])}</b>, as of
<b>{e(today)}</b>, newest first. Usage forms and examples are verbatim from each file's
<code>@dottalk.usage v1</code> block -- what the command itself prints for USAGE.</div>
{''.join(b)}
<div class="foot">Generated {e(now)}. Read-only -- regenerate with
<code>tools/reports/build_contract_inventory_report.py</code>.</div>
</div>{script}</body></html>"""


# --------------------------------------------------------------------- main
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--root', default=None)
    ap.add_argument('--out', default=None, help='output dir (default <root>/docs/reports)')
    ap.add_argument('--since', default='7 days ago', help='git log --since window')
    ap.add_argument('--daily', action='store_true',
                    help='also write a dated snapshot and record today in the history')
    ap.add_argument('--daily-dir', default=None)
    a = ap.parse_args(argv)

    root = Path(a.root).resolve() if a.root else DEFAULT_ROOT
    out = Path(a.out) if a.out else root / 'docs' / 'reports'
    daily = Path(a.daily_dir) if a.daily_dir else root / 'docs' / 'reports' / 'daily'
    today = dt.date.today()
    now = dt.datetime.now().astimezone().strftime('%Y-%m-%d %H:%M %Z')

    d = collect(root, a.since)
    t = totals(d)
    hist_path = daily / HISTORY
    hist = (record(hist_path, dict(date=today.isoformat(), since=a.since, **t)) if a.daily
            else read_history(hist_path))

    page = render(root, d, t, hist, today, now)
    out.mkdir(parents=True, exist_ok=True)
    (out / REPORT).write_text(page, encoding='utf-8')
    if a.daily:
        (daily / f'CONTRACTS_{today.isoformat()}.html').write_text(page, encoding='utf-8')
    print(f"wrote {REPORT}  ({t['contracts']} contract(s) in window, {t['files']} file(s), "
          f"{t['no_examples']} no example{', recorded ' + today.isoformat() if a.daily else ''})")
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
