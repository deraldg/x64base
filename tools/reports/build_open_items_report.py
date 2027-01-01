#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: generator
# owns: the daily open-items view over the pre-push gate advisories
# project: project.x64base.runtime
# lane: AIF-060
# owner: member.derald
# status: candidate
# entry: python tools/reports/build_open_items_report.py
# invoked_by: tools/reports/run_daily_reports.py
"""build_open_items_report.py -- the daily view over the two advisories the
pre-push gate prints and nobody reads twice.

WHAT IT RENDERS
  1. Open items  -- coordination/OPEN_ITEMS.md, every row past its NEXT LOOK
     date first, oldest overdue at the top, then the rows still parked.
  2. R backlog   -- R-numbers cited in the tree with no row in
     docs/ai-friendly/R_RULING_REGISTER_V1.md, each with where it is cited.
  3. Trend       -- one row per recorded day, so "27 due" can be read as
     rising, falling or stuck. Recorded only by --daily; a page view never
     writes anything.

WHY IT IMPORTS RATHER THAN RE-PARSES
  The gate and this page must be unable to disagree. The open-items rows come
  from check_open_items.parse() and the R population from next_r's declared()
  and cited_map() -- the same functions r_collision_gate.py imports, for the
  same reason (its docstring: two implementations of "which numbers are taken"
  is two answers to one question). If the gate's parser changes, this page
  changes with it.

WHY THE DAILY OUTPUT IS GITIGNORED
  docs/reports/daily/ holds the dated snapshots and the history file. Committed,
  they would dirty a shared working tree every morning and turn a scheduled
  read-only report into a daily write to tracked state. They are local record,
  like the BBS daemon's log.

RESTRICTED -- registered as report.open_items in labtalk/registries/portal.yaml.
  Rows name internal paths, unpushed state and owner decisions in progress.
  build_reports.py --public skips it.

    python tools/reports/build_open_items_report.py            # -> docs/reports/OPEN_ITEMS_REPORT.html
    python tools/reports/build_open_items_report.py --daily    # + dated snapshot + history row
    python tools/reports/build_open_items_report.py --out DIR --today 2026-12-01

Read-only over the tree. Standard library only (no yaml), like the gates it
reads, so any interpreter the scheduler hands it can run it. Runs no git.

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
REPORT = 'OPEN_ITEMS_REPORT.html'
HISTORY = 'open_items_history.jsonl'
TREND_ROWS = 30

e = lambda s: html.escape(str(s), quote=False)


# ------------------------------------------------------------------ sources
def load_sources(root: Path):
    """Import the gate's own parsers. Returns (open_items_mod, next_r_mod).

    The CODE comes from the checkout this script lives in; the DATA from --root.
    That keeps the parsers and the generator one version, and lets the tests
    point --root at a fixture tree."""
    sys.path.insert(0, str(HERE.parent / 'coordination'))
    import check_open_items  # noqa: E402
    import next_r  # noqa: E402
    # next_r resolves ROOT from its own file. Point it at --root so a report
    # built against another clone reads that clone, not this one.
    next_r.ROOT = root
    next_r.REGISTER = root / 'docs' / 'ai-friendly' / 'R_RULING_REGISTER_V1.md'
    return check_open_items, next_r


def open_items(root: Path, coi, today: dt.date) -> dict:
    path = root / coi.REGISTER
    if not path.is_file():
        return dict(present=False, due=[], parked=[], malformed=[], total=0)
    rows, malformed = coi.parse(path)
    due, parked = [], []
    for oid, raised, nxt, where, text in rows:
        try:
            born, when = dt.date.fromisoformat(raised), dt.date.fromisoformat(nxt)
        except ValueError:
            malformed.append((0, f'{oid}: unparseable date'))
            continue
        item = dict(id=oid, raised=born, next=when, where=where, text=text,
                    age=(today - born).days, overdue=(today - when).days)
        (due if when <= today else parked).append(item)
    # Same "due" test as the gate (when <= today); sorted for reading, not counting.
    due.sort(key=lambda i: (-i['overdue'], i['id']))
    parked.sort(key=lambda i: (i['next'], i['id']))
    return dict(present=True, due=due, parked=parked, malformed=malformed, total=len(rows))


def r_backlog(nr) -> dict:
    if not nr.REGISTER.is_file():
        return dict(present=False)
    reg = nr.declared()
    cmap = nr.cited_map()
    where: dict[int, list[str]] = {}
    for rel, nums in cmap.items():
        for n in nums:
            where.setdefault(n, []).append(rel)
    cite = set(where)
    undeclared = sorted(cite - reg)
    return dict(present=True, declared=len(reg), cited=len(cite), files=len(cmap),
                highest=max(reg | cite or {0}), undeclared=undeclared,
                where={n: sorted(where[n]) for n in undeclared})


# ------------------------------------------------------------------ history
def read_history(path: Path) -> list[dict]:
    if not path.is_file():
        return []
    out = []
    for line in path.read_text(encoding='utf-8', errors='replace').splitlines():
        line = line.strip()
        if not line:
            continue
        try:
            out.append(json.loads(line))
        except json.JSONDecodeError:
            continue  # a torn line is skipped, not fatal; the rest still reads
    return sorted(out, key=lambda r: r.get('date', ''))


def snapshot(today: dt.date, oi: dict, rb: dict) -> dict:
    return dict(date=today.isoformat(), total=oi['total'], due=len(oi['due']),
                malformed=len(oi['malformed']),
                oldest_overdue=max((i['overdue'] for i in oi['due']), default=0),
                r_undeclared=len(rb.get('undeclared', [])) if rb.get('present') else None,
                r_highest=rb.get('highest'))


def record(path: Path, snap: dict) -> list[dict]:
    """Upsert today's row. Re-running the same day replaces, never duplicates."""
    rows = [r for r in read_history(path) if r.get('date') != snap['date']]
    rows.append(snap)
    rows.sort(key=lambda r: r['date'])
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(''.join(json.dumps(r, sort_keys=True) + '\n' for r in rows),
                    encoding='utf-8')
    return rows


# ------------------------------------------------------------------- render
def inline_md(s: str) -> str:
    """Escape, then the two markdown forms the register actually uses."""
    t = e(s)
    t = re.sub(r'`([^`]+)`', r'<code>\1</code>', t)
    t = re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', t)
    t = re.sub(r'(?<![*\w])\*([^*\n]+?)\*(?![*\w])', r'<i>\1</i>', t)
    return t


def headline(text: str, limit: int = 170) -> str:
    """The row's own bold lead if it opens with one, else its first sentence."""
    m = re.match(r'\s*\*\*(.+?)\*\*', text)
    h = m.group(1) if m else re.split(r'(?<=[.!?])\s', text, maxsplit=1)[0]
    h = h.replace('`', '')
    return h if len(h) <= limit else h[:limit].rsplit(' ', 1)[0] + ' ...'


def borrowed(root: Path):
    """CSS + theme script lifted from build_reports.py, as build_rulings_report
    does, so every report page shares one source of style."""
    src = root / 'tools' / 'reports' / 'build_reports.py'
    css, theme = '', ''
    if src.is_file():
        t = src.read_text(encoding='utf-8', errors='replace')
        m = re.search(r'^CSS\s*=\s*"""(.*?)"""', t, re.S | re.M)
        css = m.group(1) if m else ''
        m = re.search(r'^THEME_SCRIPT\s*=\s*\((.*?)\)\s*$', t, re.S | re.M)
        theme = ''.join(re.findall(r'"([^"]*)"', m.group(1))) if m else ''
    if not css:
        css = ('body{background:#0f1419;color:#dfe7ef;font-family:sans-serif}'
               '.wrap{max-width:1080px;margin:0 auto;padding:32px 22px}')
    return css, theme


def render(root: Path, today: dt.date, oi: dict, rb: dict, hist: list[dict],
           now: str) -> str:
    css, theme = borrowed(root)
    due, parked = oi['due'], oi['parked']
    b = []

    kpi = [(len(due), 'items past NEXT LOOK'), (oi['total'], 'items in register'),
           (max((i['overdue'] for i in due), default=0), 'days, most overdue')]
    if rb.get('present'):
        kpi += [(len(rb['undeclared']), 'R-numbers with no register row'),
                (f"R{rb['highest']}", 'highest R in use')]
    b.append('<div class="grid">' + ''.join(
        f'<div class="kpi"><div class="n">{e(n)}</div><div class="l">{e(l)}</div></div>'
        for n, l in kpi) + '</div>')

    prev = next((r for r in reversed(hist) if r.get('date') < today.isoformat()), None)
    if prev:
        d = len(due) - prev.get('due', 0)
        word = 'up' if d > 0 else 'down' if d < 0 else 'unchanged'
        b.append(f'<div class="note">Since the last recorded day ({e(prev["date"])}): '
                 f'items due <b>{word}</b>{f" by {abs(d)}" if d else ""} '
                 f'({prev.get("due")} &rarr; {len(due)}).</div>')

    # ---- 1. open items
    b.append('<h2 id="due">Open items past their NEXT LOOK date</h2>')
    if not oi['present']:
        b.append('<div class="note">No <code>coordination/OPEN_ITEMS.md</code> -- '
                 'nothing parked.</div>')
    elif not due:
        b.append('<div class="note">None due. Every parked item is still inside the '
                 'date its owner asked to hear about it.</div>')
    else:
        b.append('<div class="small dim" style="margin-bottom:8px">Advisory, never '
                 'blocking: each row was deferred by choice. Do the work, or move the '
                 'NEXT LOOK date and say why in the row. RAISED never moves, so a long '
                 'snooze stays visible. Click a row for its full text.</div>')
        b.append('<table><tr><th>id</th><th>where</th><th>overdue</th><th>raised</th>'
                 '<th>item</th></tr>')
        for i in due:
            od = 'due today' if i['overdue'] == 0 else f"{i['overdue']}d"
            cls = 'bad' if i['overdue'] > 30 else 'warn' if i['overdue'] > 0 else 'acc'
            b.append(
                f'<tr><td class="m" style="white-space:nowrap">{e(i["id"])}</td><td class="small">{e(i["where"])}</td>'
                f'<td><span class="pill {cls}">{e(od)}</span>'
                f'<div class="dim small">look {e(i["next"])}</div></td>'
                f'<td class="m small">{e(i["raised"])}<div class="dim small">'
                f'{i["age"]}d ago</div></td>'
                f'<td class="small"><details><summary>{e(headline(i["text"]))}</summary>'
                f'<div style="margin-top:6px">{inline_md(i["text"])}</div></details></td></tr>')
        b.append('</table>')

    if parked:
        b.append('<h2>Still parked</h2><table><tr><th>id</th><th>where</th>'
                 '<th>next look</th><th>item</th></tr>')
        for i in parked:
            b.append(
                f'<tr><td class="m" style="white-space:nowrap">{e(i["id"])}</td><td class="small">{e(i["where"])}</td>'
                f'<td class="m small">{e(i["next"])}<div class="dim small">in '
                f'{-i["overdue"]}d</div></td>'
                f'<td class="small"><details><summary>{e(headline(i["text"]))}</summary>'
                f'<div style="margin-top:6px">{inline_md(i["text"])}</div></details></td></tr>')
        b.append('</table>')

    if oi['malformed']:
        b.append('<div class="note w"><b>Rows that look like items but do not parse</b> '
                 '-- reported, not skipped, so the register cannot look healthier for being '
                 'broken.<ul>' + ''.join(
                     f'<li class="small m">{"line " + str(n) if n else "row"}: {e(raw)}</li>'
                     for n, raw in oi['malformed']) + '</ul></div>')

    # ---- 2. R backlog
    b.append('<h2>R-numbers cited with no register row</h2>')
    if not rb.get('present'):
        b.append('<div class="note">No <code>R_RULING_REGISTER_V1.md</code> -- section '
                 'skipped.</div>')
    elif not rb['undeclared']:
        b.append('<div class="note">None. Every R-number cited in the scanned tree has a '
                 'register row.</div>')
    else:
        b.append(f'<div class="small dim" style="margin-bottom:8px">{rb["declared"]} declared, '
                 f'{rb["cited"]} cited across {rb["files"]} scanned file(s). These predate '
                 'the register; they are reserved and never reusable. Back-filling a row '
                 '(marked <code>backfill</code>) is welcome and never required. New rulings '
                 'take <code>python tools/coordination/next_r.py</code>.</div>')
        b.append('<details><summary class="small">'
                 f'{len(rb["undeclared"])} number(s) -- show where each is cited</summary>'
                 '<table><tr><th>R</th><th>cited in</th></tr>')
        for n in rb['undeclared']:
            files = rb['where'][n]
            shown = ''.join(f'<div class="m small">{e(f)}</div>' for f in files[:4])
            more = (f'<div class="dim small">+{len(files) - 4} more</div>'
                    if len(files) > 4 else '')
            b.append(f'<tr><td class="m">R{n}</td><td>{shown}{more}</td></tr>')
        b.append('</table></details>')

    # ---- 3. trend
    b.append('<h2>Trend</h2>')
    if hist:
        b.append('<table><tr><th>day</th><th>due</th><th>in register</th>'
                 '<th>most overdue</th><th>R no row</th><th>highest R</th></tr>')
        for r in reversed(hist[-TREND_ROWS:]):
            b.append(f'<tr><td class="m small">{e(r.get("date"))}</td>'
                     f'<td>{e(r.get("due"))}</td><td>{e(r.get("total"))}</td>'
                     f'<td>{e(r.get("oldest_overdue"))}d</td>'
                     f'<td>{e("--" if r.get("r_undeclared") is None else r["r_undeclared"])}</td>'
                     f'<td class="m">R{e(r.get("r_highest"))}</td></tr>')
        b.append('</table>')
    else:
        b.append('<div class="note">No recorded days yet. The scheduled daily run '
                 '(<code>--daily</code>) adds one row per day to '
                 f'<code>docs/reports/daily/{HISTORY}</code>; a page view never writes.</div>')

    b.append('<div class="note"><b>Regenerate</b><br><pre class="m" style="margin:7px 0 0">'
             'python tools/reports/build_open_items_report.py</pre>'
             '<div class="small dim" style="margin-top:7px">Same parsers as the pre-push gate '
             '(<code>check_open_items.py</code>, <code>next_r.py</code>), so the page and the '
             'gate cannot disagree. Read-only; runs no git.</div></div>')

    return f"""<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>DotTalk++ AI -- Open Items and R Backlog</title>
<style>{css}</style><script>{theme}</script></head><body><div class="wrap" data-pagefind-body>
<div class="band priv">RESTRICTED -- DO NOT PUBLISH. Deferred work, internal paths and owner decisions in progress. Local use only. See docs/reports/REPORTS_PUBLICATION_NOTE_V1.md</div>
<h1>Open Items and R Backlog</h1>
<div class="sub">The two advisories the pre-push gate prints, as of <b>{e(today)}</b>.
Generated from <code>coordination/OPEN_ITEMS.md</code> and
<code>docs/ai-friendly/R_RULING_REGISTER_V1.md</code> -- nothing on this page is hand-entered.</div>
{''.join(b)}
<div class="foot">Generated {e(now)}. Read-only -- regenerate with
<code>tools/reports/build_open_items_report.py</code>.</div>
</div></body></html>"""


# --------------------------------------------------------------------- main
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--root', default=None)
    ap.add_argument('--out', default=None, help='output dir (default <root>/docs/reports)')
    ap.add_argument('--daily', action='store_true',
                    help='also write a dated snapshot and record today in the history')
    ap.add_argument('--daily-dir', default=None,
                    help='snapshot + history dir (default <root>/docs/reports/daily)')
    ap.add_argument('--today', default=None, help='override today (YYYY-MM-DD), for tests')
    a = ap.parse_args(argv)

    root = Path(a.root).resolve() if a.root else DEFAULT_ROOT
    out = Path(a.out) if a.out else root / 'docs' / 'reports'
    daily = Path(a.daily_dir) if a.daily_dir else root / 'docs' / 'reports' / 'daily'
    today = dt.date.fromisoformat(a.today) if a.today else dt.date.today()
    now = dt.datetime.now().astimezone().strftime('%Y-%m-%d %H:%M %Z')

    coi, nr = load_sources(root)
    oi = open_items(root, coi, today)
    rb = r_backlog(nr)
    hist_path = daily / HISTORY
    hist = (record(hist_path, snapshot(today, oi, rb)) if a.daily
            else read_history(hist_path))

    page = render(root, today, oi, rb, hist, now)
    out.mkdir(parents=True, exist_ok=True)
    (out / REPORT).write_text(page, encoding='utf-8')
    if a.daily:
        (daily / f'OPEN_ITEMS_{today.isoformat()}.html').write_text(page, encoding='utf-8')

    r_part = f", {len(rb['undeclared'])} R no row" if rb.get('present') else ''
    print(f"wrote {REPORT}  ({len(oi['due'])} due of {oi['total']}{r_part}"
          f"{', recorded ' + today.isoformat() if a.daily else ''})")
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
