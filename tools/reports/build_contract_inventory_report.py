#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: generator
# owns: the weekly Command Contract Inventory page (the "commands changed" report)
# project: project.x64base.runtime
# lane: AIF-060
# owner: member.derald
# status: candidate
# entry: python tools/reports/build_contract_inventory_report.py
# invoked_by: tools/reports/run_daily_reports.py
"""build_contract_inventory_report.py -- the weekly Command Contract Inventory.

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

RESTRICTED -- registered as report.contract_inventory in labtalk/registries/portal.yaml.

    python tools/reports/build_contract_inventory_report.py
    python tools/reports/build_contract_inventory_report.py --since "14 days ago"
    python tools/reports/build_contract_inventory_report.py --daily

--daily also appends each command whose contract, status or newest commit changed
to the SYSCONTRACTCHG change log (tools/reports/contract_change_log.py).

--daily is the scheduled-run flag (its name predates the weekly cadence; the
change log's RUN_ID prefix and SOURCE value stay `daily` so its 1,000+ rows keep
one subject key). run_daily_reports.py runs it once a week, Mondays, with
--new-days 7 (owner, 2026-12-18 PT).

Read-only without --daily. Runs read-only git (ls-files, log) through
contract_inventory.py. --daily also appends to the change log's CSVs and rebuilds
its two tables under dottalkpp/data/metadata/reports (a lock file beside them).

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
import message_inventory as mi  # noqa: E402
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
    return dict(messages=collect_messages(root, since), payload=p, cards=cards, vol=vol_in, no_contract=no_contract,
                vol_cards=voluntary_cards(root, vol_in, window),
                files=files, headers=headers, window=window, since=since)


def voluntary_cards(root: Path, files: list[str], window: dict) -> list[dict]:
    """Parse voluntary blocks with the SAME contract parser, for display only.

    The engine miner never reads `@dottalk.usage.voluntary v1` (see
    contract_inventory.VOLUNTARY_MARKER), so these never count as contracts.
    Rendering their usage forms still helps the owner decide whether to promote
    one, so the marker is rewritten in memory and handed to contracts_in_text."""
    out = []
    for rel in files:
        try:
            text = (root / rel).read_text(encoding='utf-8', errors='replace')
        except OSError:
            continue
        text = text.replace(ci.VOLUNTARY_MARKER + ' v1', ci.MARKER)
        w = window.get(rel, {})
        for c in ci.contracts_in_text(rel, text):
            if not c.command:
                continue
            out.append(dict(file=rel, command=c.command, status=c.status,
                            category=c.category, summary=c.summary,
                            envelope=dict(sorted(c.envelope.items())),
                            sections=dict(c.sections), registered=True, voluntary=True,
                            window_last_date=w.get('last_date', ''),
                            window_commits=w.get('commits', 0),
                            window_last_subject=w.get('last_subject', '')))
    return out


def examples(r: dict) -> list[str]:
    s = r['sections']
    return s.get('EXAMPLES', []) + s.get('EXAMPLE', [])


def collect_messages(root: Path, since: str) -> dict:
    """Runtime messages in the same window (tools/fullstack_docs/message_inventory.py).

    The commands-changed view and the messages-changed view are one view: a
    command file that gained output text either routed it through the message
    catalog or hard-coded it, and the catalog store either has it or does not.
    A failure here is shown on the page, never allowed to sink the report.
    """
    try:
        return {'ok': True, **mi.payload(root, since, True)}
    except Exception as exc:  # noqa: BLE001 -- report, do not crash the daily run
        return {'ok': False, 'reason': f'{type(exc).__name__}: {exc}'}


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
                empty_owns=sum(1 for h in present if not h.get('owns')),
                **message_totals(d['messages']))


def tree_totals(d: dict, root: Path) -> dict:
    """Whole-tree counts, beside the window's: these fall when gaps are closed.

    The window counts above move with the calendar (a gap leaves the window
    after 7 days whether or not anyone fixed it), so they cannot show a backlog
    being paid off. Added 2026-12-16 PT after the owner asked whether the daily
    command audits help: no-example 10 -> 36 and empty-lane 15 -> 48 in two
    weeks, and no way to see from the page whether any of it was closed."""
    cards = [r for r in d['payload']['contracts'] if r['command']]
    files = sorted({r['file'] for r in cards})
    hdr = {f: header_fields(root, f) for f in files}
    present = [h for h in hdr.values() if h is not None]
    return dict(tree_contracts=len(cards),
                tree_no_examples=sum(1 for r in cards if not examples(r)),
                tree_not_supported=sum(1 for r in cards
                                       if (r['status'] or '').lower() != 'supported'),
                tree_unregistered=sum(1 for r in cards if not r['registered']),
                tree_empty_lane=sum(1 for h in present if not h.get('lane')),
                tree_no_header=sum(1 for h in hdr.values() if h is None))


def new_findings(root: Path, days: int = 1) -> dict:
    """FAIL and LIKELY_STALE files from the contract co-change audit over the
    last `days`: the short "act on this" list at the top of the page.

    Same checks as the weekly audit (tools/reports/build_contract_change_audit.py:
    file header, help row, usage contract, code changed but contract did not),
    run over one day so a gap is seen the day after it lands. A failure is shown
    on the page, never allowed to sink the report."""
    try:
        import build_contract_change_audit as cca
        r = cca.audit(root, 'HEAD', days, 20, None, with_drift=False)
    except Exception as exc:  # noqa: BLE001
        return {'ok': False, 'reason': f'{type(exc).__name__}: {exc}'}
    rows = [dict(path=f['path'], verdict=f['verdict'],
                 findings=[m for v, m in f['findings'] if v in ('FAIL', 'LIKELY_STALE')],
                 commits=f.get('commits', []))
            for f in r['files'] if f['verdict'] in ('FAIL', 'LIKELY_STALE')]
    return {'ok': True, 'days': days, 'rows': rows,
            'review': r['counts'].get('REVIEW', 0), 'head': r['provenance']['head']}


def message_totals(m: dict) -> dict:
    if not m.get('ok'):
        return {}
    it, dr = m['inventory']['totals'], m['drift']
    return dict(msg_drift=dr['count'], msg_missing=len(dr['missing_in_store']),
                msg_stale=len(dr['stale_text_hash']), msg_literals=it['literals'],
                msg_files_no_catalog=it['files_literals_no_catalog'])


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


def render_messages(m: dict) -> list[str]:
    b = ['<h2>Messages in changed files</h2>']
    if not m.get('ok'):
        return b + [f'<div class="note">Not measured: {e(m.get("reason"))}</div>']
    rows = [r for r in m['inventory']['files'] if not r['exempt']]
    rows.sort(key=lambda r: (-r['literals'], r['path']))
    dr = m['drift']
    b.append('<div class="small dim" style="margin-bottom:8px">Each source file '
             'committed in the window that prints text: how many catalog messages it '
             'uses (<code>MessageId::</code>) and how many output strings it hard-codes. '
             'Hard-coded text cannot be translated or audited. The count is a pattern '
             'match (cout/cerr/out()/throw with a literal), so treat it as a ratchet, '
             'not a census. Built by <code>message_inventory.py</code>.</div>')
    if rows:
        b.append('<table><tr><th>file</th><th>catalog refs</th><th>hard-coded</th>'
                 '<th>last commit</th></tr>' + ''.join(
                     f'<tr><td class="m small">{e(r["path"])}</td>'
                     f'<td>{e(r["message_refs"])}</td><td>{e(r["literals"])}</td>'
                     f'<td class="m small">{e(r.get("last_date", ""))}</td></tr>'
                     for r in rows) + '</table>')
    else:
        b.append('<div class="note">No file that prints text was committed in the '
                 'window.</div>')
    b.append('<h2>Message store drift</h2>')
    b.append(f'<div class="small dim" style="margin-bottom:8px">Compiled registry '
             f'(<code>src/help/helpdata_messages.*</code>) against the catalog the engine '
             f'loads (<code>dottalkpp/data/messaging</code>): {dr["registry_messages"]} '
             f'against {dr["store_messages"]} messages, {len(dr["missing_in_store"])} '
             f'missing in the store, {len(dr["stale_text_hash"])} stale text(s), '
             f'{len(dr["unreferenced_ids"])} id(s) nothing references.</div>')
    b.append('<table><tr><th>locale</th><th>registry</th><th>store</th>'
             '<th>missing in store</th><th>untranslated</th></tr>' + ''.join(
                 f'<tr><td class="m small">{e(loc)}</td><td>{e(v["registry"])}</td>'
                 f'<td>{e(v["store"])}</td><td>{e(len(v["missing_in_store"]))}</td>'
                 f'<td>{e(v["untranslated"])}</td></tr>'
                 for loc, v in sorted(dr['locales'].items())) + '</table>')
    for prefix, why in sorted(dr['exempt_surfaces'].items()):
        b.append(f'<div class="note small">Exempt: <code>{e(prefix)}</code> -- {e(why)}</div>')
    return b


def render(root: Path, d: dict, t: dict, hist: list[dict], today: dt.date, now: str) -> str:
    css, theme = borrowed(root)
    p, cards = d['payload'], d['cards']
    hd = p['provenance']['head']
    b = []

    nf = d.get('new_findings') or {}
    b.append('<h2>Act on this: new since yesterday</h2>')
    if not nf.get('ok'):
        b.append(f'<div class="note">The one-day contract audit did not run: '
                 f'{e(nf.get("reason", "not run"))}</div>')
    elif not nf['rows']:
        b.append(f'<div class="note">Nothing to act on: no FAIL and no stale contract in '
                 f'the last {nf["days"]} day(s) at {e(nf["head"])} '
                 f'({nf["review"]} file(s) changed a lot with the contract untouched '
                 f'-- worth a look, not a failure).</div>')
    else:
        b.append('<table><tr><th>verdict</th><th>file</th><th>finding</th><th>commits</th></tr>')
        for r in nf['rows']:
            b.append(f'<tr><td>{e(r["verdict"])}</td><td><code>{e(r["path"])}</code></td>'
                     f'<td>{"<br>".join(e(m) for m in r["findings"])}</td>'
                     f'<td>{e(", ".join(r["commits"][:3]))}</td></tr>')
        b.append('</table>')
        b.append(f'<div class="note small">Same checks as the weekly contract audit '
                 f'(tools/reports/build_contract_change_audit.py), over {nf["days"]} day(s) at '
                 f'{e(nf["head"])}. {nf["review"]} more file(s) changed a lot with the contract '
                 f'untouched.</div>')

    b.append('<h2>Whole tree (these fall when gaps are closed)</h2>')
    tkpi = [(t.get('tree_contracts', '?'), 'command contracts'),
            (t.get('tree_no_examples', '?'), 'with no worked example'),
            (t.get('tree_not_supported', '?'), 'not supported'),
            (t.get('tree_unregistered', '?'), 'not registered'),
            (t.get('tree_empty_lane', '?'), 'empty lane: header'),
            (t.get('tree_no_header', '?'), 'no @dottalk.file header')]
    b.append('<div class="grid">' + ''.join(
        f'<div class="kpi"><div class="n">{e(n)}</div><div class="l">{e(l)}</div></div>'
        for n, l in tkpi) + '</div>')
    prev_t = next((r for r in reversed(hist)
                   if r.get('date') < today.isoformat() and 'tree_no_examples' in r), None)
    if prev_t:
        b.append(f'<div class="note small">Last recorded day ({e(prev_t["date"])}): '
                 f'{prev_t.get("tree_no_examples")} with no example, '
                 f'{prev_t.get("tree_empty_lane")} empty lane, tree-wide.</div>')

    b.append('<h2>Changed in the window</h2>')
    kpi = [(t['files'], 'files changed'), (t['contracts'], 'commands under contract'),
           (t['voluntary'], 'voluntary -- not promised'),
           (t['no_contract'], 'cmd files with no contract'),
           (t['no_examples'], 'with no worked example'),
           (t['not_supported'], 'not supported'),
           (t['empty_lane'], 'empty lane: header'),
           (t.get('msg_drift', '?'), 'message store drift')]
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

    b.extend(render_messages(d['messages']))

    b.append('<h2>Trend</h2>')
    if hist:
        b.append('<table><tr><th>day</th><th>files</th><th>contracts</th><th>no example</th>'
                 '<th>voluntary</th><th>no contract</th><th>empty lane</th>'
                 '<th>msg drift</th><th>hard-coded text</th></tr>' + ''.join(
                     f'<tr><td class="m small">{e(r.get("date"))}</td><td>{e(r.get("files"))}</td>'
                     f'<td>{e(r.get("contracts"))}</td><td>{e(r.get("no_examples"))}</td>'
                     f'<td>{e(r.get("voluntary"))}</td><td>{e(r.get("no_contract"))}</td>'
                     f'<td>{e(r.get("empty_lane"))}</td>'
                     f'<td>{e(r.get("msg_drift", "--"))}</td>'
                     f'<td>{e(r.get("msg_literals", "--"))}</td></tr>'
                     for r in reversed(hist[-TREND_ROWS:])) + '</table>')
    else:
        b.append('<div class="note">No recorded days yet; the scheduled <code>--daily</code> '
                 f'run adds one row per run (weekly) to <code>docs/reports/daily/{HISTORY}</code>.</div>')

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
<div class="band priv">RESTRICTED -- DO NOT PUBLISH. Contract gaps and work in progress. Local use only. See docs/reports/REPORTS_PUBLICATION_NOTE_V1.md</div>
<h1>Command Contract Inventory</h1>
<div class="sub">Command contracts whose source was committed since <b>{e(d['since'])}</b>, as of
<b>{e(today)}</b>, newest first. Usage forms and examples are verbatim from each file's
<code>@dottalk.usage v1</code> block -- what the command itself prints for USAGE.</div>
{''.join(b)}
<div class="foot">Generated {e(now)}. Read-only -- regenerate with
<code>tools/reports/build_contract_inventory_report.py</code>.</div>
</div>{script}</body></html>"""


# ------------------------------------------------------- shareable artifact
# The owner's own 2026-09-13 page design (teal on paper, Bitter / IBM Plex),
# kept so the shared copy looks like the one he already circulates. Self-contained:
# no house CSS, no gateway nav, only a Google Fonts link. Written by --artifact.
ART_CSS = """
:root{--paper:#f3f6f5;--card:#ffffff;--ink:#15201f;--muted:#5d6b6a;--rule:#d6dfdd;
--rule2:#e9efee;--accent:#2f6f6a;--ok:#2f6f6a;--warn:#8a6316;--gap:#8f3b32;
--okbg:#e2efed;--warnbg:#f6ecd9;--gapbg:#f7e5e2;--mono:#f1f5f4}
@media (prefers-color-scheme:dark){:root:not([data-theme="light"]){--paper:#101716;
--card:#18211f;--ink:#e4edeb;--muted:#94a5a3;--rule:#2b3937;--rule2:#222e2c;--accent:#6fb5ae;
--ok:#6fb5ae;--warn:#d6a85a;--gap:#e08a7e;--okbg:#1c2f2d;--warnbg:#302718;--gapbg:#32201e;
--mono:#131b1a;color-scheme:dark}}
:root[data-theme="dark"]{--paper:#101716;--card:#18211f;--ink:#e4edeb;--muted:#94a5a3;
--rule:#2b3937;--rule2:#222e2c;--accent:#6fb5ae;--ok:#6fb5ae;--warn:#d6a85a;--gap:#e08a7e;
--okbg:#1c2f2d;--warnbg:#302718;--gapbg:#32201e;--mono:#131b1a;color-scheme:dark}
*{box-sizing:border-box}
body{background:var(--paper);color:var(--ink);font-family:"IBM Plex Sans",-apple-system,
BlinkMacSystemFont,"Segoe UI",sans-serif;font-size:15px;line-height:1.55;margin:0;
padding-block:40px;padding-left:max(16px,env(safe-area-inset-left,0px));
padding-right:max(16px,env(safe-area-inset-right,0px));-webkit-font-smoothing:antialiased}
.wrap{max-width:980px;margin:0 auto;display:flex;flex-direction:column;gap:34px}
h1,h2,h3{font-family:Bitter,Georgia,serif;text-wrap:balance;margin:0}
h1{font-size:31px;font-weight:700;letter-spacing:-.01em}
h2{font-size:20px}
.eyebrow{font-family:"IBM Plex Mono",Consolas,monospace;font-size:11px;letter-spacing:.13em;
text-transform:uppercase;color:var(--accent);margin:0 0 8px}
.lede{color:var(--muted);max-width:66ch;margin:10px 0 0}
code{font-family:"IBM Plex Mono",Consolas,monospace;font-size:.88em;color:var(--ink)}
.stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:1px;
background:var(--rule);border:1px solid var(--rule);border-radius:3px;overflow:hidden}
.stat{background:var(--card);padding:16px 18px}
.stat b{display:block;font-family:Bitter,Georgia,serif;font-size:29px;font-weight:700;
line-height:1.05;font-variant-numeric:tabular-nums}
.stat span{display:block;font-size:12.5px;color:var(--muted);margin-top:3px}
.stat.flag b{color:var(--gap)}
.tools{display:flex;flex-wrap:wrap;gap:10px;align-items:center}
.tools input{flex:1 1 220px;min-width:0;font:inherit;padding:9px 12px;border:1px solid var(--rule);
border-radius:3px;background:var(--card);color:var(--ink)}
.tools input:focus-visible,.tools button:focus-visible{outline:2px solid var(--accent);outline-offset:1px}
.tools button{font:inherit;font-size:13px;padding:8px 13px;cursor:pointer;border:1px solid var(--rule);
border-radius:3px;background:var(--card);color:var(--muted)}
.tools button[aria-pressed="true"]{background:var(--accent);border-color:var(--accent);color:var(--card)}
.list{display:flex;flex-direction:column;gap:16px}
.cmd{background:var(--card);border:1px solid var(--rule);border-radius:3px;padding:18px 20px 20px;min-width:0}
.chead{display:flex;flex-wrap:wrap;align-items:baseline;gap:9px}
.chead h3{font-size:19px;font-family:"IBM Plex Mono",Consolas,monospace;font-weight:600}
.src{margin-left:auto;font-family:"IBM Plex Mono",Consolas,monospace;font-size:11.5px;color:var(--muted)}
.src i{font-style:normal;padding:0 6px;opacity:.5}
.pill{font-family:"IBM Plex Mono",Consolas,monospace;font-size:10.5px;letter-spacing:.05em;
text-transform:uppercase;padding:3px 7px;border-radius:2px;white-space:nowrap}
.s-sup{background:var(--okbg);color:var(--ok)}
.s-oth{background:var(--warnbg);color:var(--warn)}
.k-con{border:1px solid var(--rule);color:var(--muted)}
.k-vol,.k-gap{background:var(--gapbg);color:var(--gap)}
.sum{color:var(--muted);font-size:13.5px;margin:11px 0 0;max-width:72ch}
.meta{margin:12px 0 0;display:flex;flex-wrap:wrap;gap:4px 22px}
.mrow{display:flex;gap:7px;font-size:12px}
.mrow dt{font-family:"IBM Plex Mono",Consolas,monospace;color:var(--muted)}
.mrow dd{margin:0}
.panes{display:grid;grid-template-columns:1fr 1fr;gap:14px;margin-top:15px}
@media (max-width:720px){.panes{grid-template-columns:1fr}}
.pane{min-width:0}
.pane h4{font-family:"IBM Plex Mono",Consolas,monospace;font-size:10.5px;letter-spacing:.12em;
text-transform:uppercase;color:var(--muted);margin:0 0 7px;font-weight:600}
.pane pre{margin:0;padding:12px 13px;background:var(--mono);border:1px solid var(--rule2);
border-radius:2px;font-family:"IBM Plex Mono",Consolas,monospace;font-size:12.5px;line-height:1.6;
overflow-x:auto;white-space:pre}
.nogap{margin:0;padding:12px 13px;border:1px dashed var(--gap);border-radius:2px;font-size:12.5px;
color:var(--gap);background:var(--gapbg)}
.plain{background:var(--card);border:1px solid var(--rule);border-radius:3px;padding:14px 18px;
font-size:13.5px}
.plain ul{margin:6px 0 0;padding-left:18px}
footer{border-top:1px solid var(--rule);padding-top:18px;color:var(--muted);font-size:12.5px;max-width:70ch}
footer b{color:var(--ink)}
.empty{color:var(--muted);font-size:13.5px}
@media (prefers-reduced-motion:reduce){*{transition:none!important}}
"""

ART_JS = """<script>(function(){var cards=[].slice.call(document.querySelectorAll('#list .cmd')),
q=document.getElementById('q'),empty=document.getElementById('empty'),mode='all',
b={all:document.getElementById('f-all'),noex:document.getElementById('f-noex'),
vol:document.getElementById('f-vol')};if(!q)return;
function apply(){var t=q.value.trim().toLowerCase(),n=0;cards.forEach(function(c){
var ok=(!t||c.dataset.q.indexOf(t)!==-1)&&(mode==='all'||(mode==='noex'&&c.dataset.ex==='n')
||(mode==='vol'&&c.dataset.kind!=='contract'));c.hidden=!ok;if(ok)n++});empty.hidden=n!==0}
q.addEventListener('input',apply);Object.keys(b).forEach(function(k){b[k].addEventListener('click',
function(){mode=k;Object.keys(b).forEach(function(j){b[j].setAttribute('aria-pressed',String(j===k))});
apply()})})})();</script>"""


def art_card(r: dict, hdr: dict | None) -> str:
    ex = examples(r)
    vol = r.get('voluntary', False)
    st = r['status'] or 'no status'
    name = Path(r['file']).name
    rows = [('category', r['category'])] + [
        (k.lower().replace('_', '-'), v) for k, v in r['envelope'].items()]
    meta = ''.join(f'<div class="mrow"><dt>{e(k)}</dt><dd>{e(v)}</dd></div>'
                   for k, v in rows if v)
    usage = r['sections'].get('USAGE', []) + r['sections'].get('SYNTAX', [])
    upane = (f'<div class="pane"><h4>Usage</h4><pre>{e(chr(10).join(usage))}</pre></div>'
             if usage else '<div class="pane"><h4>Usage</h4><p class="nogap">No usage '
             'forms in the block.</p></div>')
    epane = (f'<div class="pane"><h4>Examples</h4><pre>{e(chr(10).join(ex))}</pre></div>'
             if ex else '<div class="pane"><h4>Examples</h4><p class="nogap">No worked '
             'example in the contract. Usage forms only -- a reader gets the shape and not '
             'a line they can type.</p></div>')
    kind = ('<span class="pill k-vol">voluntary -- not under contract</span>' if vol
            else '<span class="pill k-con">@dottalk.usage v1</span>')
    extra = '' if r.get('registered', True) else \
        '<span class="pill k-gap">contract, not registered</span>'
    q = ' '.join([r['command'], name, r['summary'] or '']).lower()
    return (f'<article class="cmd" data-q="{html.escape(q)}" '
            f'data-kind="{"voluntary" if vol else "contract"}" data-ex="{"y" if ex else "n"}">'
            f'<header class="chead"><h3>{e(r["command"])}</h3>'
            f'<span class="pill {"s-sup" if st.lower() == "supported" else "s-oth"}">'
            f'{e(st)}</span>{kind}{extra}'
            f'<span class="src">{e(name)}<i>&middot;</i>{e(r["window_last_date"])}</span>'
            f'</header>'
            + (f'<p class="sum">{e(r["summary"])}</p>' if r['summary'] else '')
            + (f'<dl class="meta">{meta}</dl>' if meta else '')
            + f'<div class="panes">{upane}{epane}</div></article>')


def render_artifact(d: dict, t: dict, today: dt.date) -> str:
    p = d['payload']
    hd = p['provenance']['head']
    cards = d['cards'] + d['vol_cards']
    cards.sort(key=lambda r: (r['window_last_date'], r['command']), reverse=True)
    dates = sorted(r['window_last_date'] for r in cards if r['window_last_date'])
    span = f'{dates[0]} &rarr; {today}' if dates else str(today)
    hdrs = [h for h in d['headers'].values() if h is not None]
    stats = [(t['files'], 'files changed', False),
             (t['contracts'], 'under <code>usage v1</code> contract', False),
             (t['voluntary'], 'voluntary &mdash; not promised', True),
             (t['no_examples'], 'contracts with no worked example', True),
             (t['not_supported'], 'not <code>supported</code>', True)]
    stat_html = ''.join(f'<div class="stat{" flag" if flag and n else ""}"><b>{n}</b>'
                        f'<span>{label}</span></div>' for n, label, flag in stats)
    nocon = ''
    if d['no_contract']:
        nocon = ('<section class="plain"><b>Command files changed with no contract.</b> '
                 'Neither <code>@dottalk.usage v1</code> nor a voluntary block:<ul>'
                 + ''.join(f'<li><code>{e(f)}</code></li>' for f in d['no_contract'])
                 + '</ul></section>')
    vols = ', '.join(f'<code>{e(r["command"])}</code>' for r in d['vol_cards'])
    gaps = []
    if vols:
        gaps.append(f'{vols} carry <code>@dottalk.usage.voluntary</code> &mdash; offered, not '
                    'promised &mdash; so they cannot be documented as contract without a ruling.')
    gaps.append(f'{t["no_examples"]} of {t["contracts"]} contracts declare usage forms and no '
                'example.')
    if hdrs:
        gaps.append(f'{t["empty_lane"]} of {len(hdrs)} files in the window have an empty '
                    f'<code>lane:</code> in their <code>@dottalk.file v1</code> header; '
                    f'{t["empty_owns"]} have an empty <code>owns:</code>.')
    body = ''.join(art_card(r, d['headers'].get(r['file'])) for r in cards) or \
        '<p class="empty">No command contract was committed in the window.</p>'
    return f"""<title>Command Contract Inventory</title>
<meta name="claude:viewport-fit-sides" content="cover">
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Bitter:wght@500;700&family=IBM+Plex+Mono:wght@400;600&family=IBM+Plex+Sans:wght@400;500;600&display=swap">
<style>{ART_CSS}</style>
<div class="wrap">
<header>
  <p class="eyebrow">x64base &middot; dottalkpp &middot; {span}</p>
  <h1>Command contracts touched this week</h1>
  <p class="lede">Every command contract whose source file was committed since
  <code>{e(d['since'])}</code>, with its <code>@dottalk.usage v1</code> block read straight out of
  the file. Usage forms and examples are verbatim &mdash; what the command itself prints for
  <code>USAGE</code>. Sorted newest first.</p>
</header>
<section class="stats">{stat_html}</section>
<div class="tools">
  <label for="q" style="position:absolute;left:-9999px">Filter commands</label>
  <input id="q" type="search" placeholder="Filter by command, file or summary&hellip;" autocomplete="off">
  <button id="f-all" aria-pressed="true">All</button>
  <button id="f-noex" aria-pressed="false">No examples</button>
  <button id="f-vol" aria-pressed="false">Not under contract</button>
</div>
<p class="empty" id="empty" hidden>Nothing matches that filter.</p>
<div class="list" id="list">{body}</div>
{nocon}
<footer>
  <p><b>How this list was built.</b> Census from <code>git ls-files</code>, window from
  <code>git log --since="{e(d['since'])}"</code>, cut at commit <code>{e(hd['sha'][:12])}</code>
  ({e(hd['date'][:10])}). Neither uses file modification time, which the September cut did.
  A command whose behaviour changed through an edit to a file it depends on is still missed:
  the window is per file. Regenerated weekly (Mondays) on the maintainer's machine.</p>
  <p><b>The gaps worth deciding first.</b> {' '.join(gaps)}</p>
</footer>
</div>
{ART_JS}"""


# --------------------------------------------------------------------- main
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--root', default=None)
    ap.add_argument('--out', default=None, help='output dir (default <root>/docs/reports)')
    ap.add_argument('--since', default='7 days ago', help='git log --since window')
    ap.add_argument('--new-days', type=int, default=1,
                    help='window of the "act on this" list (contract co-change audit), days')
    ap.add_argument('--daily', action='store_true',
                    help='also write a dated snapshot and record today in the history')
    ap.add_argument('--daily-dir', default=None)
    ap.add_argument('--artifact', default=None, metavar='PATH',
                    help='also write the self-contained shareable page, in the 2026-09-13 '
                         'page design, to PATH; --daily writes it to the daily dir')
    a = ap.parse_args(argv)

    root = Path(a.root).resolve() if a.root else DEFAULT_ROOT
    out = Path(a.out) if a.out else root / 'docs' / 'reports'
    daily = Path(a.daily_dir) if a.daily_dir else root / 'docs' / 'reports' / 'daily'
    today = dt.date.today()
    now = dt.datetime.now().astimezone().strftime('%Y-%m-%d %H:%M %Z')

    d = collect(root, a.since)
    d['new_findings'] = new_findings(root, a.new_days)
    t = totals(d)
    t.update(tree_totals(d, root))
    if d['new_findings'].get('ok'):
        rows = d['new_findings']['rows']
        t['new_fail'] = sum(1 for r in rows if r['verdict'] == 'FAIL')
        t['new_stale'] = sum(1 for r in rows if r['verdict'] == 'LIKELY_STALE')
    hist_path = daily / HISTORY
    hist = (record(hist_path, dict(date=today.isoformat(), since=a.since, **t)) if a.daily
            else read_history(hist_path))

    page = render(root, d, t, hist, today, now)
    out.mkdir(parents=True, exist_ok=True)
    (out / REPORT).write_text(page, encoding='utf-8')
    if a.daily:
        (daily / f'CONTRACTS_{today.isoformat()}.html').write_text(page, encoding='utf-8')
    art = Path(a.artifact) if a.artifact else (
        daily / 'CONTRACT_INVENTORY_SHARE.html' if a.daily else None)
    if art:
        art.parent.mkdir(parents=True, exist_ok=True)
        art.write_text(render_artifact(d, t, today), encoding='utf-8')
    nf = d['new_findings']
    print('act-on-this: ' + (f"{t.get('new_fail', 0)} FAIL, {t.get('new_stale', 0)} stale in "
                             f"{nf['days']} day(s)" if nf.get('ok') else 'not run -- ' + nf['reason']))
    print(f"whole tree: {t['tree_contracts']} contract(s), {t['tree_no_examples']} no example, "
          f"{t['tree_empty_lane']} empty lane")
    print(f"wrote {REPORT}  ({t['contracts']} contract(s) in window, {t['files']} file(s), "
          f"{t['no_examples']} no example{', recorded ' + today.isoformat() if a.daily else ''})")
    if a.daily:
        # Which commands changed, day to day: SYSCONTRACTCHG (contract_change_log.py).
        # Best effort: a failure is printed (run_daily_reports.py logs it), never fatal.
        if str(HERE) not in sys.path:
            sys.path.insert(0, str(HERE))
        import contract_change_log as ccl
        print(ccl.log_daily(root, d, f'docs/reports/daily/CONTRACTS_{today.isoformat()}.html'))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
