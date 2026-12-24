#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: tool
# owns: the daily check on Codex's 6:00 project-tracker run
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/reports/check_codex_tracker.py
# invoked_by: tools/reports/run_daily_reports.py
"""check_codex_tracker.py -- the daily check on Codex's 6:00 project-tracker run.

Codex runs a desktop automation (refresh-project-tracker, daily 06:00 local) that
refreshes the project tracker, posts a short report to board.worklog and emails
the owner. This script is the owner's independent check on that run, so the
project notices a missed or wrong report, and so the job can be taken over if
Codex is ever dropped (runbook:
docs/maintenance/CODEX_DAILY_TRACKER_TAKEOVER_RUNBOOK_V1.md).

Deterministic, no AI, stdlib only. Each run:

  1. READ   board.worklog (LAST 100) as its own SERVICE member and pick today's
            tracker post: author contains "codex", posted today (local), body
            carries the tracker page link (chatgpt.com/space/...) or the word
            "tracker". Codex's other worklog posts (lane notes) carry neither.
            None -> MISSING.
  2. PARSE  the numbers the report carries: CTest passed/total, memo gaps,
            contract-audit failures, and any "waiting on" text. Digits or the
            words one..ten. Nothing parsed -> UNPARSED (the format changed).
  3. JUDGE  against yesterday's row and the local truth:
            CTEST_RED     passed < total, or passed dropped since the last row
            NEW_FAILURES  memo gaps or audit failures went up
            AUDIT_MISMATCH  audit failures differ from the newest contract audit:
                          the later of the weekly history row
                          (docs/reports/weekly/contract_change_audit_history.jsonl)
                          and the newest CONTRACT-AUDIT post on the board (a by-hand
                          audit run posts but writes no history row)
            STALE         the same nonzero gaps/failures, or the same waiting-on
                          text, for STALE_DAYS reports in a row
            and, for the findings (AIF-208, owner 2026-12-23 PT: "close the gap
            between reporting problems and assigning work"): Codex posts one
            FINDING post per open finding, naming its dev-queue item, and the
            summary says how many ("Findings: N"). Each is looked up in
            coordination/DEV_QUEUE.csv under --root:
            FINDING_COUNT   no "Findings: N" in the summary, or fewer FINDING
                            posts than it says
            UNQUEUED        the finding has no DQ number
            UNKNOWN_DQ      its number is not in the dev queue
            UNASSIGNED      its item is live but has no OWNER
            CLOSED_DQ       its item is done or dropped, yet it is still reported
            QUEUE_UNREAD    DEV_QUEUE.csv could not be read
  4. RECORD docs/reports/daily/CODEX_TRACKER_CHECK_<date>.md (raw post included,
            so a reviewer sees what Codex actually said) and one row in
            codex_tracker_check_history.jsonl. Both gitignored with the rest of
            docs/reports/daily/.
  5. NOTIFY one board.worklog post every day (subject TRACKER-CHECK), and an
            email ONLY when the state is not OK. Both best effort via
            report_notify.py; a notifier failure is logged, never fatal.

States: OK, ATTENTION (any flag), MISSING (no report today), ERROR (could not
read the board). Exit 0 when the check itself ran, whatever it found; 1 only
when it could not run, so the scheduled task's last result means "the checker
is broken", not "Codex had a bad day".

Called by run_daily_reports.py (DotTalkDailyReports task, 06:30) with
--root <tree> --daily. By hand:

    & $py12 .\\tools\\reports\\check_codex_tracker.py --daily --notify-dry-run

The service member's token lives outside git in
%LOCALAPPDATA%\\x64base\\bbs\\tokens\\member.svc.tracker_check.token
(owner mints it: USER ADD ... SERVICE; USER GRANT bbs.read / bbs.post; USER TOKEN).

Owner: member.derald . steward: member.ai.claude . status: candidate
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DEFAULT_ROOT = HERE.parents[1]
DAILY = 'docs/reports/daily'
WEEKLY_HISTORY = 'docs/reports/weekly/contract_change_audit_history.jsonl'
HISTORY = 'codex_tracker_check_history.jsonl'
STALE_DAYS = 3
TRACKER_MARKERS = ('chatgpt.com/space/', 'tracker')
READ_LAST = 100
DEV_QUEUE = 'coordination/DEV_QUEUE.csv'

# One post per finding, for example:
#   FINDING 1/3 | DQ-0249 | JOINORDER needs a Windows rerun
#   FINDING 2/3 | NO-DQ | Android: 5 of 72 tests fail on the phone
FINDING_START = re.compile(r'^\s*FINDING\b', re.I)
FINDING = re.compile(r'^\s*FINDING\s+(\d+)\s*/\s*(\d+)\s*\|\s*([^|]*?)\s*\|\s*(.+)$', re.I)
FINDING_TOTAL = re.compile(r'\bfindings\s*[:=]\s*(\d+)', re.I)
DQ_ID = re.compile(r'^DQ-\d{4}$', re.I)

WORDS = {'no': 0, 'zero': 0, 'none': 0, 'one': 1, 'two': 2, 'three': 3, 'four': 4,
         'five': 5, 'six': 6, 'seven': 7, 'eight': 8, 'nine': 9, 'ten': 10}
NUM = r'(\d+|' + '|'.join(WORDS) + r')'


def asc(s: str) -> str:
    return s.encode('ascii', 'replace').decode('ascii')


def num(tok: str) -> int:
    tok = tok.lower()
    return int(tok) if tok.isdigit() else WORDS[tok]


# ------------------------------------------------------------------ 1. read
def read_board(member: str, board: str, client_factory=None) -> list[dict]:
    """Newest READ_LAST posts of the board, parsed. Raises on any failure."""
    sys.path.insert(0, str(HERE.parent / 'bbs'))
    import bbs_wire as bm
    tok = bm.state_root() / 'tokens' / ('%s.token' % member)
    if not tok.is_file():
        raise FileNotFoundError('no token for %s at %s (owner mints it with USER TOKEN %s)'
                                % (member, tok, member))
    factory = client_factory or bm.BbsClient
    client = factory(member, tok.read_text(encoding='utf-8').strip(), board=board)
    lines = client._ok(client._session(['BBS READ %s LAST %d' % (board, READ_LAST)])[0])
    return [p for p in (bm.parse_wire_post(l) for l in lines[1:]) if p]


def local_midnight_epoch(day: dt.date) -> int:
    return int(dt.datetime.combine(day, dt.time()).astimezone().timestamp())


def pick_tracker_post(posts: list[dict], day: dt.date) -> tuple[dict | None, int]:
    """(newest tracker post by Codex on `day`, count of Codex posts that day)."""
    lo, hi = local_midnight_epoch(day), local_midnight_epoch(day + dt.timedelta(days=1))
    codex = [p for p in posts if 'codex' in p.get('by', '').lower()
             and lo <= int(p.get('at', 0)) < hi]
    tracker = [p for p in codex if not FINDING_START.match(p.get('body', ''))
               and any(k in p.get('body', '').lower() for k in TRACKER_MARKERS)]
    return (max(tracker, key=lambda p: p['id']) if tracker else None), len(codex)


# ------------------------------------------------------------------ 2. parse
def parse_metrics(body: str) -> dict:
    m: dict = {}
    t = body.replace('\u2011', '-').replace('\u2010', '-')
    g = (re.search(r'(\d+)\s*/\s*(\d+)\s*(?:ctest|tests?)', t, re.I)
         or re.search(r'ctest\D{0,20}(\d+)\s*/\s*(\d+)', t, re.I))
    if g:
        m['ctest_passed'], m['ctest_total'] = int(g.group(1)), int(g.group(2))
    g = re.search(NUM + r'\s+memo[- ]gaps?', t, re.I)
    if g:
        m['memo_gaps'] = num(g.group(1))
    g = (re.search(NUM + r'\s+(?:contract[- ])?audit[- ]fail(?:ure)?s?', t, re.I)
         or re.search(r'contract[- ]audit\D{0,20}FAIL\s*=\s*(\d+)', t, re.I))
    if g:
        m['audit_fails'] = num(g.group(1))
    g = re.search(r'waiting on (?:derald|user|owner)\s*[:=\-]?\s*([^|\n]+)', t, re.I)
    if g:
        w = re.split(r'\s*https?://', g.group(1))[0]
        m['waiting_on'] = w.strip().rstrip('.').strip()
    return m


def pick_findings(posts: list[dict], day: dt.date) -> list[dict]:
    """Codex's FINDING posts of `day`: [{post_id, n, total, dq, text}], in order.

    A second set the same day replaces the first (newest post per number, and only
    numbers within the newest set's total). A FINDING post that does not fit the
    format is kept with n 0 and no DQ, so a typing slip is flagged, not lost."""
    lo, hi = local_midnight_epoch(day), local_midnight_epoch(day + dt.timedelta(days=1))
    good: dict[int, dict] = {}
    bad: list[dict] = []
    total = 0
    for p in sorted(posts, key=lambda p: p['id']):
        body = p.get('body', '')
        if not ('codex' in p.get('by', '').lower() and lo <= int(p.get('at', 0)) < hi
                and FINDING_START.match(body)):
            continue
        g = FINDING.match(body)
        if not g:
            bad.append({'post_id': p['id'], 'n': 0, 'total': 0, 'dq': None,
                        'text': body.strip()})
            continue
        n, total = int(g.group(1)), int(g.group(2))
        dq = g.group(3).upper()
        good[n] = {'post_id': p['id'], 'n': n, 'total': total,
                   'dq': dq if DQ_ID.match(dq) else None, 'text': g.group(4).strip()}
    return [good[n] for n in sorted(good) if n <= total] + bad


def read_queue(root: Path) -> dict:
    """DQ id -> dev-queue item, through the queue's own reader. Raises on failure."""
    sys.path.insert(0, str(HERE.parent / 'git'))
    import dev_queue
    return {i.item: i for i in dev_queue.read_items(root / DEV_QUEUE)}


def judge_findings(body: str, findings: list[dict], queue: dict | None) -> list[str]:
    """Flags for findings that nobody has queued or taken. Fills status/owner in place."""
    flags: list[str] = []
    g = FINDING_TOTAL.search(body)
    if g is None:
        flags.append('FINDING_COUNT: the summary does not say "Findings: N" (%d FINDING '
                     'post(s) seen)' % len(findings))
    elif int(g.group(1)) != len(findings):
        flags.append('FINDING_COUNT: the summary says %s, %d FINDING post(s) seen'
                     % (g.group(1), len(findings)))
    if queue is None and any(f['dq'] for f in findings):
        flags.append('QUEUE_UNREAD: %s could not be read, DQ numbers not checked' % DEV_QUEUE)
    for f in findings:
        what = '#%s %s' % (f['post_id'], f['text'][:80])
        if not f['dq']:
            flags.append('UNQUEUED: %s' % what)
            continue
        if queue is None:
            continue
        item = queue.get(f['dq'])
        if item is None:
            flags.append('UNKNOWN_DQ: %s is not in the dev queue: %s' % (f['dq'], what))
            continue
        f['status'], f['owner'] = item.status, item.owner
        if item.status in ('done', 'dropped'):
            flags.append('CLOSED_DQ: %s is %s but still reported: %s' % (f['dq'], item.status,
                                                                        what))
        elif not item.owner:
            flags.append('UNASSIGNED: %s has no owner: %s' % (f['dq'], what))
    return flags


def local_audit_fails(root: Path, posts: list[dict] | None = None
                      ) -> tuple[int | None, str | None]:
    """(FAIL count, source) of the newest contract audit, or (None, None).

    Two producers: the --weekly run writes a history row; any run with
    --notify-bbs posts 'RUN=CONTRACT-AUDIT-<date> | STATE=FAIL=<n> ...'. The later
    one wins, because that is the number a reader of the board saw last."""
    best: tuple[float, int, str] | None = None
    f = root / WEEKLY_HISTORY
    if f.is_file():
        rows = [l for l in f.read_text(encoding='utf-8').splitlines() if l.strip()]
        try:
            r = json.loads(rows[-1])
            when = dt.datetime.fromisoformat(r['generated']).timestamp() \
                if r.get('generated') else 0.0
            best = (when, int(r['FAIL']), 'weekly audit %s' % r.get('date'))
        except (ValueError, KeyError, IndexError):
            pass
    for p in posts or []:
        g = re.search(r'RUN=CONTRACT-AUDIT-(\S+)\s*\|\s*STATE=FAIL=(\d+)', p.get('body', ''))
        if g and (best is None or p.get('at', 0) > best[0]):
            best = (float(p['at']), int(g.group(2)), 'BBS #%s, audit %s' % (p['id'], g.group(1)))
    return (best[1], best[2]) if best else (None, None)


def load_history(daily: Path) -> list[dict]:
    f = daily / HISTORY
    if not f.is_file():
        return []
    out = []
    for l in f.read_text(encoding='utf-8').splitlines():
        try:
            out.append(json.loads(l))
        except ValueError:
            pass
    return out


# ------------------------------------------------------------------ 3. judge
def judge(metrics: dict, history: list[dict], audit_local: int | None,
          audit_date: str | None) -> list[str]:
    flags: list[str] = []
    prev = next((h for h in reversed(history) if h.get('state') in ('OK', 'ATTENTION')
                 and h.get('metrics')), None)
    pm = prev['metrics'] if prev else {}
    if not metrics:
        flags.append('UNPARSED: no CTest, memo-gap or audit numbers found; the report '
                     'format may have changed')
    if 'ctest_passed' in metrics:
        p, t = metrics['ctest_passed'], metrics['ctest_total']
        if p < t:
            flags.append('CTEST_RED: %d/%d passed' % (p, t))
        if 'ctest_passed' in pm and p < pm['ctest_passed']:
            flags.append('CTEST_DROP: %d passed, was %d on %s' % (p, pm['ctest_passed'],
                                                                 prev['date']))
    for k, label in (('memo_gaps', 'memo gaps'), ('audit_fails', 'audit failures')):
        if k in metrics and k in pm and metrics[k] > pm[k]:
            flags.append('NEW_FAILURES: %s %d, was %d on %s' % (label, metrics[k], pm[k],
                                                               prev['date']))
    if 'audit_fails' in metrics and audit_local is not None \
            and metrics['audit_fails'] != audit_local:
        flags.append('AUDIT_MISMATCH: report says %d contract-audit failures, newest '
                     'audit (%s) says FAIL=%d' % (metrics['audit_fails'], audit_date,
                                                  audit_local))
    # STALE: the same open count (or waiting-on text) in the last STALE_DAYS reports
    recent = [h.get('metrics') or {} for h in history[-(STALE_DAYS - 1):]] + [metrics]
    if len(recent) >= STALE_DAYS and all(h for h in recent):
        for k, label in (('memo_gaps', 'memo gaps'), ('audit_fails', 'audit failures')):
            vals = [h.get(k) for h in recent]
            if vals[-1] and len(set(vals)) == 1:
                flags.append('STALE: %d %s unchanged for %d reports' % (vals[-1], label,
                                                                       STALE_DAYS))
        w = [h.get('waiting_on') for h in recent]
        if w[-1] and w[-1].lower() not in ('none', 'nothing') and len(set(w)) == 1:
            flags.append('STALE: waiting on Derald unchanged for %d reports: %s'
                         % (STALE_DAYS, w[-1]))
    return flags


# ------------------------------------------------------------------ 4+5
def run(root: Path, day: dt.date, member: str, board: str, posts: list[dict] | None,
        read_error: str | None) -> dict:
    daily = root / DAILY
    by_date: dict = {}
    for h in load_history(daily):          # a re-run the same day replaces, never stacks
        if h.get('date', '') < day.isoformat():
            by_date[h['date']] = h
    history = [by_date[d] for d in sorted(by_date)]
    audit_local, audit_date = local_audit_fails(root, posts)
    rec: dict = {'date': day.isoformat(),
                 'checked': dt.datetime.now().astimezone().isoformat(timespec='seconds'),
                 'board': board, 'flags': [], 'metrics': {}}
    if read_error is not None:
        rec.update(state='ERROR', flags=['READ_FAILED: %s' % read_error])
        return rec
    post, n_codex = pick_tracker_post(posts or [], day)
    if post is None:
        lo = local_midnight_epoch(day)
        seen = ['#%s' % p['id'] for p in posts or []
                if 'codex' in p.get('by', '').lower() and p.get('at', 0) >= lo]
        rec.update(state='MISSING', codex_posts_today=n_codex, codex_post_ids=seen,
                   flags=['MISSING: no Codex tracker post on %s today (%d other Codex '
                          'post(s) today: %s)' % (board, n_codex, ' '.join(seen) or '-')])
        return rec
    metrics = parse_metrics(post['body'])
    flags = judge(metrics, history, audit_local, audit_date)
    findings = pick_findings(posts or [], day)
    try:
        queue = read_queue(root)
    except Exception:   # flagged by judge_findings, never fatal
        queue = None
    flags += judge_findings(post['body'], findings, queue)
    rec.update(state='ATTENTION' if flags else 'OK', flags=flags, metrics=metrics,
               findings=findings,
               post_id=post['id'], post_by=post['by'],
               post_at=dt.datetime.fromtimestamp(post['at']).astimezone()
               .isoformat(timespec='seconds'),
               body_sha=hashlib.sha256(post['body'].encode('utf-8')).hexdigest()[:12],
               body=post['body'], audit_local=audit_local, audit_local_date=audit_date)
    return rec


def headline(rec: dict) -> str:
    if rec['state'] == 'OK':
        return 'OK: Codex tracker #%s read, nothing flagged' % rec.get('post_id')
    if rec['state'] == 'ATTENTION':
        return 'ATTENTION: Codex tracker #%s, %d flag(s)' % (rec.get('post_id'),
                                                            len(rec['flags']))
    if rec['state'] == 'MISSING':
        return 'MISSING: no Codex tracker post today'
    return 'ERROR: could not read %s' % rec['board']


def render_md(rec: dict) -> str:
    out = ['# Codex tracker check, %s' % rec['date'], '',
           '**%s**' % headline(rec), '',
           'Checked %s. Deterministic, no AI. Generator: '
           '`tools/reports/check_codex_tracker.py`. Takeover runbook: '
           '`docs/maintenance/CODEX_DAILY_TRACKER_TAKEOVER_RUNBOOK_V1.md`.' % rec['checked'], '']
    if rec.get('post_id') is not None:
        out += ['## What Codex posted', '',
                '- post #%s on %s by %s at %s' % (rec['post_id'], rec['board'],
                                                  rec['post_by'], rec['post_at']), '',
                '```', rec.get('body', ''), '```', '']
    out += ['## Numbers read', '']
    m = rec.get('metrics') or {}
    if 'ctest_passed' in m:
        out.append('- CTest: %d/%d' % (m['ctest_passed'], m['ctest_total']))
    for k, label in (('memo_gaps', 'memo gaps'), ('audit_fails', 'contract-audit failures'),
                     ('waiting_on', 'waiting on Derald')):
        if k in m:
            out.append('- %s: %s' % (label, m[k]))
    if rec.get('audit_local') is not None:
        out.append('- newest contract audit (%s): FAIL=%d' % (rec['audit_local_date'],
                                                          rec['audit_local']))
    if not m:
        out.append('- none')
    if rec.get('post_id') is not None:
        out += ['', '## Findings', '']
        out += ['- %s | %s | %s | %s (#%s)' % (f['dq'] or 'no DQ', f.get('status') or '-',
                                              f.get('owner') or 'no owner', f['text'],
                                              f['post_id'])
                for f in rec.get('findings') or []] or ['- none posted']
    out += ['', '## Flags', '']
    out += ['- %s' % f for f in rec['flags']] or ['- none']
    return '\n'.join(out) + '\n'


def notify(root: Path, rec: dict, member: str, board: str, dry: bool) -> list[str]:
    import report_notify as rn
    flags = '; '.join(rec['flags']) or 'none'
    body = 'RUN=TRACKER-CHECK-%s | STATE=%s | SAW=%s | FLAGS=%s' % (
        rec['date'], rec['state'],
        ('#%s by %s' % (rec['post_id'], rec['post_by'])) if rec.get('post_id') else 'nothing',
        flags)
    out = [rn.post_bbs(member, board, 'TRACKER-CHECK', asc(body), dry_run=dry)]
    if rec['state'] != 'OK':
        out.append(rn.send_email(root, asc('[x64base] Codex tracker check %s: %s'
                                           % (rec['date'], headline(rec))),
                                 asc(render_md(rec)), dry_run=dry))
    else:
        out.append('email: not sent (state OK; email only on a problem)')
    return out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', default=str(DEFAULT_ROOT))
    ap.add_argument('--daily', action='store_true',
                    help='write the dated note and history row, post to the BBS and '
                         'email on a problem (what the scheduled task runs)')
    ap.add_argument('--date', help='check this local date (YYYY-MM-DD) instead of today')
    ap.add_argument('--member', default='member.svc.tracker_check',
                    help='SERVICE member to read and post as; its own token must exist')
    ap.add_argument('--board', default='board.worklog')
    ap.add_argument('--notify-dry-run', action='store_true',
                    help='show what would be posted/emailed, send nothing')
    a = ap.parse_args(argv)
    root = Path(a.root).resolve()
    sys.path.insert(0, str(HERE))
    day = dt.date.fromisoformat(a.date) if a.date else dt.date.today()

    posts, err = None, None
    try:
        posts = read_board(a.member, a.board)
    except Exception as e:   # daemon down, token missing, auth refused
        err = '%s: %s' % (type(e).__name__, e)
    rec = run(root, day, a.member, a.board, posts, err)

    print(headline(rec))
    for f in rec['flags']:
        print('  ' + f)
    if a.daily:
        daily = root / DAILY
        daily.mkdir(parents=True, exist_ok=True)
        (daily / ('CODEX_TRACKER_CHECK_%s.md' % rec['date'])).write_text(
            render_md(rec), encoding='utf-8')
        row = {k: v for k, v in rec.items() if k != 'body'}
        with (daily / HISTORY).open('a', encoding='utf-8') as h:
            h.write(json.dumps(row, sort_keys=True) + '\n')
    if a.daily or a.notify_dry_run:
        for line in notify(root, rec, a.member, a.board, a.notify_dry_run):
            print(line)
    return 1 if rec['state'] == 'ERROR' else 0


if __name__ == '__main__':
    raise SystemExit(main())
