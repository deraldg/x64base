#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: tool
# owns: the append-only contract change log -- SYSCONTRACTCHG / SYSCONTRACTRUN x64 tables and their log CSVs
# project: project.x64base.runtime
# lane: AIF-060
# owner: member.derald
# status: review-needed
# entry: python tools/reports/contract_change_log.py --help
# invoked_by: build_contract_change_audit.py --weekly, build_contract_inventory_report.py --daily, manual
"""contract_change_log.py -- one append-only record of which contracts changed, run to run.

WHY (owner request 2026-12-10). The Monday contract audit kept a dated report per
run, but its history file held only counts, and the daily Command Contract
Inventory rewrote its history row in place. Neither recorded WHICH file or
command changed; the answer lived only inside each run's own report. This log is
that answer, kept as x64base tables and read through the engine (dogfooding,
like SYSACCOMP and SYSBUILDOPT).

THE LOG (dottalkpp/data/metadata/reports/, gitignored: machine-local, run output,
inside the nightly data.zip backup):
  SYSCONTRACTCHG  one row per CHANGE of a subject's state, never one per sighting
    CHG_NO N(8)       1, 2, 3 ... in append order
    LOGGED D          the run's date
    RUN_ID C(32)      weekly.20261214T070000 / daily.20261211T063000
    SOURCE C(8)       weekly (the co-change audit) | daily (the command inventory)
    SCOPE C(8)        cpp | script (weekly) | command (daily)
    PATH C(96)        the source file
    COMMAND C(32)     the command (daily); blank for weekly rows
    LAST_SHA C(12)    newest commit on the file in the run's window
    LAST_DATE D       that commit's date
    VERDICT C(16)     weekly: OK REVIEW LIKELY_STALE FAIL;
                      daily: CONTRACT VOLUNTARY NO_CONTRACT
    CTR_MOVED C(3)    weekly: yes/no, the audit's "contract moved with the code";
                      daily: new (first sighting), yes (usage contract text
                      differs from the last logged row), no
    STATUS C(16)      the contract's status field (daily)
    CTR_HASH C(12)    sha1 of the usage contract as parsed (daily)
    FINDINGS C(200)   weekly findings, "; "-joined, cut at 200 (the table's width)
  SYSCONTRACTRUN  one row per run, including runs that logged nothing
    RUN_ID, SOURCE, RUN_DATE D, RUN_TS C(25), HEAD C(12), SEEN N(6), ADDED N(6), REPORT C(120)
    (SEEN = subjects the run observed, ADDED = rows it added to SYSCONTRACTCHG)

THE RULE. A subject is (SOURCE, SCOPE, PATH, COMMAND). Its state is
(LAST_SHA, VERDICT, CTR_MOVED-for-weekly, STATUS, CTR_HASH, FINDINGS). A run adds a
row only when that state differs from the subject's LAST LOGGED row, so the
7-day windows overlapping from run to run add nothing, and a rerun at the same
head adds nothing. A run row is always added.

APPEND-ONLY. The two CSVs are opened in append mode and never rewritten; the
tables are rebuilt from them (scripts/metadata/SYSCONTRACTCHG_SEED_v1.dts) after
every append. `check` reads both tables through SQLSEL and fails when they
disagree with the CSVs, or when the CSV numbering has a gap.

MODES
  backfill  log past weekly runs from their dated JSONs, oldest first (idempotent)
  rebuild   rebuild both tables from the CSVs
  check     tables == CSVs, CHG_NO contiguous (exit 1 otherwise; 2 = engine unreadable)
  show      print the log for one path or command (substring match)

The report scripts call log_weekly()/log_daily(); a failure here is written to their
run.log and never changes their exit code.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import hashlib
import importlib.util
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
DEFAULT_ROOT = HERE.parents[1]
DATA_REL = Path('dottalkpp') / 'data'
LOG_REL = DATA_REL / 'metadata' / 'reports'
SEED_REL = DATA_REL / 'scripts' / 'metadata' / 'SYSCONTRACTCHG_SEED_v1.dts'
WORK_REL = DATA_REL / 'tmp' / 'contract_change_log'
CHG_CSV = 'SYSCONTRACTCHG_LOG_v1.csv'
RUN_CSV = 'SYSCONTRACTRUN_LOG_v1.csv'
LOCK = '.contract_change_log.lock'
DEFAULT_EXE = 'dottalkpp/bin/dottalkpp.exe'

CHG_COLS = ['CHG_NO', 'LOGGED', 'RUN_ID', 'SOURCE', 'SCOPE', 'PATH', 'COMMAND', 'LAST_SHA',
            'LAST_DATE', 'VERDICT', 'CTR_MOVED', 'STATUS', 'CTR_HASH', 'FINDINGS']
RUN_COLS = ['RUN_ID', 'SOURCE', 'RUN_DATE', 'RUN_TS', 'HEAD', 'SEEN', 'ADDED', 'REPORT']
# The widths in the seed script. IMPORT truncates a wider value WITHOUT a warning
# (measured 2026-12-10 on SYSACCOMP), so values are cut here, visibly, first.
WIDTH = {'RUN_ID': 32, 'SOURCE': 8, 'SCOPE': 8, 'PATH': 96, 'COMMAND': 32, 'LAST_SHA': 12,
         'VERDICT': 16, 'CTR_MOVED': 3, 'STATUS': 16, 'CTR_HASH': 12, 'FINDINGS': 200,
         'RUN_TS': 25, 'HEAD': 12, 'REPORT': 120}
STATE = ('LAST_SHA', 'VERDICT', 'CTR_MOVED', 'STATUS', 'CTR_HASH', 'FINDINGS')

DTS_READ = """SET TALK OFF
SETPATH DBF metadata/reports
WORKSPACE CLOSE
SELECT 0
USE SYSCONTRACTCHG
SQLSEL SELECT {chg} FROM SYSCONTRACTCHG
WORKSPACE CLOSE
SELECT 0
USE SYSCONTRACTRUN
SQLSEL SELECT {run} FROM SYSCONTRACTRUN
WORKSPACE CLOSE
QUIT
""".format(chg=', '.join(CHG_COLS), run=', '.join(RUN_COLS))


# --------------------------------------------------------------------------
# values
# --------------------------------------------------------------------------
def clean(col: str, value) -> str:
    """ASCII, one line, no ' | ' (the SQLSEL column separator), cut to the width."""
    s = '' if value is None else str(value)
    s = s.encode('ascii', 'replace').decode('ascii')
    s = re.sub(r'\s+', ' ', s).replace('|', '/').strip()
    w = WIDTH.get(col)
    return s[:w].rstrip() if w else s


def ymd(date: str) -> str:
    """2026-12-05 -> 20261205, the only form IMPORT takes for a D field."""
    d = (date or '')[:10]
    if not re.fullmatch(r'\d{4}-\d{2}-\d{2}', d):
        raise ValueError('not a date: %r' % date)
    return d.replace('-', '')


def subject(r: dict) -> tuple:
    return (r['SOURCE'], r['SCOPE'], r['PATH'], r['COMMAND'])


def state(r: dict) -> tuple:
    return tuple(r[c] for c in STATE)


def contract_hash(card: dict) -> str:
    body = {k: card.get(k) for k in ('command', 'status', 'category', 'summary',
                                      'envelope', 'sections')}
    raw = json.dumps(body, sort_keys=True, default=list).encode('utf-8')
    return hashlib.sha1(raw).hexdigest()[:12]


# --------------------------------------------------------------------------
# observations from each report
# --------------------------------------------------------------------------
def _newest(commits: list[str]) -> tuple[str, str]:
    """['59335e08c 2026-12-05', ...] (newest first) -> (sha, date)."""
    sha, _, date = (commits[0] if commits else '').partition(' ')
    return sha, date


def weekly_observations(payload: dict) -> list[dict]:
    out = []
    for scope, key in (('cpp', 'files'), ('script', 'scripts')):
        for f in payload.get(key) or []:
            sha, date = _newest(f.get('commits') or [])
            findings = '; '.join('%s: %s' % tuple(x) if isinstance(x, (list, tuple)) and len(x) == 2
                                 else str(x) for x in f.get('findings') or [])
            moved = f.get('contract_changed')
            out.append(dict(SCOPE=scope, PATH=f['path'], COMMAND='', LAST_SHA=sha,
                            LAST_DATE=date, VERDICT=f.get('verdict', ''),
                            CTR_MOVED='' if moved is None else ('yes' if moved else 'no'),
                            STATUS='', CTR_HASH='', FINDINGS=findings))
    return out


def last_commits(root: Path, since: str) -> dict[str, tuple[str, str]]:
    """path -> (short sha, date) of the newest commit touching it since `since`."""
    raw = subprocess.run(['git', '--no-optional-locks', '-C', str(root), 'log',
                          '--since=%s' % since, '--date=short',
                          '--pretty=format:%x01%h%x02%ad', '--name-only'],
                         capture_output=True, text=True, encoding='utf-8',
                         errors='replace', check=True).stdout
    out: dict[str, tuple[str, str]] = {}
    cur = None
    for line in raw.splitlines():
        if line.startswith('\x01'):
            cur = tuple(line[1:].split('\x02', 1))
            continue
        p = line.strip()
        if p and cur and p not in out:
            out[p] = cur
    return out


def daily_observations(d: dict, shas: dict[str, tuple[str, str]]) -> list[dict]:
    """d is build_contract_inventory_report.collect(). CTR_MOVED is filled at append."""
    out = []

    def add(path, command, verdict, card):
        sha, date = shas.get(path, ('', ''))
        out.append(dict(SCOPE='command', PATH=path, COMMAND=command or '', LAST_SHA=sha,
                        LAST_DATE=date or (card or {}).get('window_last_date', ''),
                        VERDICT=verdict, CTR_MOVED='', STATUS=(card or {}).get('status', ''),
                        CTR_HASH=contract_hash(card) if card else '', FINDINGS=''))
    for c in d.get('cards') or []:
        add(c['file'], c['command'], 'CONTRACT', c)
    for c in d.get('vol_cards') or []:
        add(c['file'], c['command'], 'VOLUNTARY', c)
    for f in d.get('no_contract') or []:
        add(f, '', 'NO_CONTRACT', None)
    return out


# --------------------------------------------------------------------------
# the CSVs (append-only)
# --------------------------------------------------------------------------
def log_dir(root: Path) -> Path:
    return root / LOG_REL


def ensure_csvs(root: Path) -> None:
    d = log_dir(root)
    d.mkdir(parents=True, exist_ok=True)
    for name, cols in ((CHG_CSV, CHG_COLS), (RUN_CSV, RUN_COLS)):
        p = d / name
        if not p.exists():
            with p.open('w', encoding='ascii', newline='') as fh:
                csv.writer(fh, lineterminator='\n').writerow(cols)


def read_csv(path: Path, cols: list[str]) -> list[dict]:
    with path.open(encoding='ascii', newline='') as fh:
        r = csv.DictReader(fh)
        if r.fieldnames != cols:
            raise ValueError('%s: header %s != %s' % (path.name, r.fieldnames, cols))
        return [dict(row) for row in r]


def _append(path: Path, cols: list[str], rows: list[dict]) -> None:
    with path.open('a', encoding='ascii', newline='') as fh:
        w = csv.DictWriter(fh, fieldnames=cols, lineterminator='\n')
        for r in rows:
            w.writerow(r)


class _Lock:
    """O_EXCL lock beside the CSVs: the daily (06:30) and Monday (07:00) runs may meet."""

    def __init__(self, root: Path, wait: float = 300.0):
        self.path = log_dir(root) / LOCK
        self.wait = wait

    def __enter__(self):
        deadline = time.monotonic() + self.wait
        while True:
            try:
                fd = os.open(self.path, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
                os.write(fd, str(os.getpid()).encode('ascii'))
                os.close(fd)
                return self
            except FileExistsError:
                if time.monotonic() > deadline:
                    raise TimeoutError('%s held for %.0fs; remove it if no run is active'
                                       % (self.path, self.wait))
                time.sleep(0.5)

    def __exit__(self, *exc):
        try:
            self.path.unlink()
        except OSError:
            pass


def append_run(root: Path, source: str, run_ts: str, head: str, report: str,
               observations: list[dict]) -> tuple[str, int, int]:
    """Append the rows whose state changed, then one run row. Returns (run_id, seen, logged).

    A run already in the run log (same RUN_ID) is skipped whole, which makes backfill
    and an accidental double call idempotent."""
    ensure_csvs(root)
    d = log_dir(root)
    stamp = dt.datetime.fromisoformat(run_ts)
    run_id = clean('RUN_ID', '%s.%s' % (source, stamp.strftime('%Y%m%dT%H%M%S')))
    with _Lock(root):
        runs = read_csv(d / RUN_CSV, RUN_COLS)
        if any(r['RUN_ID'] == run_id for r in runs):
            return run_id, len(observations), 0
        chg = read_csv(d / CHG_CSV, CHG_COLS)
        last = {}
        for r in chg:
            last[subject(r)] = r
        n = max((int(r['CHG_NO']) for r in chg), default=0)
        new = []
        for o in observations:
            row = {c: clean(c, o.get(c, '')) for c in CHG_COLS}
            row.update(SOURCE=source, RUN_ID=run_id, LOGGED=stamp.strftime('%Y%m%d'))
            row['LAST_DATE'] = ymd(row['LAST_DATE'] or stamp.date().isoformat())
            prev = last.get(subject(row))
            if source == 'daily':
                row['CTR_MOVED'] = ('new' if prev is None or not prev['CTR_HASH'] else
                                    'yes' if prev['CTR_HASH'] != row['CTR_HASH'] else 'no')
                if not row['CTR_HASH']:
                    row['CTR_MOVED'] = ''
                if prev is not None and state(prev)[:2] + state(prev)[3:] == \
                        state(row)[:2] + state(row)[3:]:
                    continue    # same sha, verdict, status and contract: nothing changed
            elif prev is not None and state(prev) == state(row):
                continue
            n += 1
            row['CHG_NO'] = str(n)
            last[subject(row)] = row
            new.append(row)
        _append(d / CHG_CSV, CHG_COLS, new)
        _append(d / RUN_CSV, RUN_COLS, [{
            'RUN_ID': run_id, 'SOURCE': source, 'RUN_DATE': stamp.strftime('%Y%m%d'),
            'RUN_TS': clean('RUN_TS', stamp.isoformat(timespec='seconds')),
            'HEAD': clean('HEAD', head), 'SEEN': str(len(observations)),
            'ADDED': str(len(new)), 'REPORT': clean('REPORT', report)}])
    return run_id, len(observations), len(new)


# --------------------------------------------------------------------------
# the tables
# --------------------------------------------------------------------------
def resolve_exe(root: Path, exe: str | None) -> Path:
    p = Path(exe or DEFAULT_EXE)
    return p if p.is_absolute() else root / p


def run_engine(root: Path, exe: Path, script_text: str, name: str) -> str:
    work = root / WORK_REL
    work.mkdir(parents=True, exist_ok=True)
    script = work / ('%s.dts' % name)
    script.write_text(script_text, encoding='ascii', newline='\r\n')
    r = subprocess.run([str(exe), '--script', str(script.resolve())], cwd=root / DATA_REL,
                       capture_output=True, timeout=600)
    text = (r.stdout + r.stderr).decode('utf-8', 'replace')
    (work / ('%s.log' % name)).write_text(text, encoding='utf-8')
    return text


def rebuild(root: Path, exe: Path) -> tuple[int, str]:
    if not exe.exists():
        return 2, 'rebuild: no engine at %s; the CSVs are current, the tables are not' % exe
    ensure_csvs(root)
    with _Lock(root):
        text = run_engine(root, exe, 'DOTSCRIPT %s\nQUIT\n' % (root / SEED_REL).resolve().as_posix(),
                          'rebuild')
        want = (len(read_csv(log_dir(root) / CHG_CSV, CHG_COLS)),
                len(read_csv(log_dir(root) / RUN_CSV, RUN_COLS)))
    got = [int(n) for n in re.findall(r'Imported (\d+) records from metadata/reports/SYSCONTRACT', text)]
    # An empty CSV imports nothing and may say so differently; count it as 0.
    if len(got) != 2 and want == (0, 0):
        return 0, 'rebuild: both logs empty'
    if len(got) != 2:
        return 2, 'rebuild: expected two IMPORT lines, saw %d (log: %s)' % (
            len(got), (WORK_REL / 'rebuild.log').as_posix())
    if tuple(got) != want:
        return 2, 'rebuild: imported %s, the CSVs hold %s' % (got, list(want))
    return 0, 'rebuild: SYSCONTRACTCHG %d rows, SYSCONTRACTRUN %d rows' % tuple(got)


def _parse_select():
    spec = importlib.util.spec_from_file_location(
        'accomplishments', HERE.parent / 'fullstack_docs' / 'accomplishments.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.parse_select


def check(root: Path, exe: Path, from_log: Path | None = None) -> tuple[int, list[str]]:
    d = log_dir(root)
    chg = read_csv(d / CHG_CSV, CHG_COLS)
    runs = read_csv(d / RUN_CSV, RUN_COLS)
    errs = []
    nums = [int(r['CHG_NO']) for r in chg]
    if nums != list(range(1, len(nums) + 1)):
        errs.append('CHG_NO is not 1..%d in order: the log was edited' % len(nums))
    ids = {r['RUN_ID'] for r in runs}
    for r in chg:
        if r['RUN_ID'] not in ids:
            errs.append('CHG_NO %s names run %s, which is not in the run log' % (r['CHG_NO'], r['RUN_ID']))
    try:
        text = from_log.read_text(encoding='utf-8') if from_log else run_engine(root, exe, DTS_READ, 'read')
        parse = _parse_select()
        t_chg, t_run = parse(text, CHG_COLS), parse(text, RUN_COLS)
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        return 2, ['tables unreadable: %s' % exc]

    def norm(rows, cols):
        out = []
        for r in rows:
            n = {}
            for c in cols:
                v = (r.get(c) or '').strip()
                if c in ('LOGGED', 'LAST_DATE', 'RUN_DATE'):
                    v = v.replace('-', '').replace('/', '')
                if c in ('CHG_NO', 'SEEN', 'ADDED') and v:
                    v = str(int(float(v)))
                n[c] = v
            out.append(n)
        return sorted(out, key=lambda x: tuple(x[c] for c in cols))
    if norm(t_chg, CHG_COLS) != norm(chg, CHG_COLS):
        errs.append('SYSCONTRACTCHG (%d rows) differs from %s (%d rows); run rebuild'
                    % (len(t_chg), CHG_CSV, len(chg)))
    if norm(t_run, RUN_COLS) != norm(runs, RUN_COLS):
        errs.append('SYSCONTRACTRUN (%d rows) differs from %s (%d rows); run rebuild'
                    % (len(t_run), RUN_CSV, len(runs)))
    return (1 if errs else 0), errs


# --------------------------------------------------------------------------
# entry points for the two reports (best effort: never raise)
# --------------------------------------------------------------------------
def _finish(root: Path, exe: str | None, msg: str) -> str:
    rc, rmsg = rebuild(root, resolve_exe(root, exe))
    return msg + ('; ' + rmsg if rmsg else '')


def log_weekly(root: Path, payload: dict, report: str, exe: str | None = None) -> str:
    try:
        prov = payload['provenance']
        run_id, seen, logged = append_run(root, 'weekly', prov['generated'], prov.get('head', ''),
                                          report, weekly_observations(payload))
        return _finish(root, exe, 'change log: %s seen %d, logged %d' % (run_id, seen, logged))
    except Exception as exc:  # noqa: BLE001 -- the audit's own result must stand
        return 'change log: FAILED %s: %s' % (type(exc).__name__, exc)


def log_daily(root: Path, d: dict, report: str, exe: str | None = None) -> str:
    try:
        head = subprocess.run(['git', '--no-optional-locks', '-C', str(root), 'rev-parse',
                               '--short=12', 'HEAD'], capture_output=True, text=True).stdout.strip()
        now = dt.datetime.now().astimezone().isoformat(timespec='seconds')
        obs = daily_observations(d, last_commits(root, d.get('since') or '7 days ago'))
        run_id, seen, logged = append_run(root, 'daily', now, head, report, obs)
        return _finish(root, exe, 'change log: %s seen %d, logged %d' % (run_id, seen, logged))
    except Exception as exc:  # noqa: BLE001
        return 'change log: FAILED %s: %s' % (type(exc).__name__, exc)


# --------------------------------------------------------------------------
# CLI
# --------------------------------------------------------------------------
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('mode', choices=['backfill', 'rebuild', 'check', 'show'])
    ap.add_argument('--root', default=str(DEFAULT_ROOT))
    ap.add_argument('--exe', default=None, help='engine, relative to --root (default %s)' % DEFAULT_EXE)
    ap.add_argument('--weekly-dir', default='docs/reports/weekly',
                    help='backfill: where the dated CONTRACT_CHANGE_AUDIT_*.json live')
    ap.add_argument('--from-log', default=None, help='check: read a saved engine log instead of running')
    ap.add_argument('pattern', nargs='?', default='', help='show: a path or command substring')
    a = ap.parse_args(argv)
    root = Path(a.root).resolve()
    exe = resolve_exe(root, a.exe)

    if a.mode == 'backfill':
        wd = Path(a.weekly_dir)
        wd = wd if wd.is_absolute() else root / wd
        files = sorted(wd.glob('CONTRACT_CHANGE_AUDIT_*.json'),
                       key=lambda p: json.loads(p.read_text(encoding='ascii'))['provenance']['generated'])
        for p in files:
            payload = json.loads(p.read_text(encoding='ascii'))
            prov = payload['provenance']
            rel = p.relative_to(root).as_posix() if p.is_relative_to(root) else str(p)
            run_id, seen, logged = append_run(root, 'weekly', prov['generated'], prov.get('head', ''),
                                              rel.replace('.json', '.md'), weekly_observations(payload))
            print('%s: seen %d, logged %d' % (run_id, seen, logged))
        rc, msg = rebuild(root, exe)
        print(msg)
        return rc
    if a.mode == 'rebuild':
        rc, msg = rebuild(root, exe)
        print(msg)
        return rc
    if a.mode == 'check':
        rc, errs = check(root, exe, Path(a.from_log) if a.from_log else None)
        for e in errs:
            print('FAIL: ' + e)
        if rc == 0:
            print('check: tables match the logs')
        return rc
    ensure_csvs(root)
    q = a.pattern.lower()
    for r in read_csv(log_dir(root) / CHG_CSV, CHG_COLS):
        if q in r['PATH'].lower() or q in r['COMMAND'].lower():
            print('%5s %s %-6s %-7s %-12s %-9s %-11s moved=%-3s %s %s' % (
                r['CHG_NO'], r['LOGGED'], r['SOURCE'], r['SCOPE'], r['VERDICT'], r['LAST_SHA'],
                r['LAST_DATE'], r['CTR_MOVED'], r['PATH'], r['COMMAND']))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
