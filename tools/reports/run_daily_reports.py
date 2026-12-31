#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: launcher
# owns: the one entry point the daily reports scheduled task calls
# project: project.x64base.runtime
# lane: AIF-060
# owner: member.derald
# status: candidate
# entry: python tools/reports/run_daily_reports.py
# invoked_by: task:DotTalkDailyReports
"""run_daily_reports.py -- the one entry point the daily scheduled task calls.

Runs each restricted report that is DUE with --daily: the open-items + R backlog
view and the check on Codex's 06:00 project-tracker run (check_codex_tracker.py;
the task runs at 06:30 so Codex has posted first) every day, and the command
contract inventory (the "commands changed" report) once a week.

WEEKLY, NOT DAILY (owner, 2026-12-18 PT: "it runs daily but was designed to be
weekly"). The inventory's window is seven days, so a daily run rendered six days
of overlap and added a SYSCONTRACTCHG run row every morning. It is due on Monday,
or on the first run after a missed Monday, judged from the last date in its own
history file (contract_inventory_history.jsonl), with the same cadence rule the
pass runner uses (tools/passes/run_passes.py next_due, cadence "weekly:mon").
Its "act on this" list then covers the whole week (--new-days 7), not one day.
A report that is not due is logged as skipped. --all runs every report now.
Each writes its live page (or dated note) to docs/reports/, a
dated snapshot and one history row to docs/reports/daily/ (gitignored). Output
of every run is appended to docs/reports/daily/run.log, because a scheduled task
has no console and a failure nobody can read is a failure nobody fixes.

One report failing does not stop the other. Exit 0 when all succeeded, 1 when
any failed (the task scheduler records it as the last run result).

Register the task (Windows, once, unelevated is enough -- it runs as you):
    see the schedule note under report.open_items in labtalk/registries/portal.yaml

    python tools/reports/run_daily_reports.py
"""
from __future__ import annotations

import argparse
import datetime as dt
import importlib.util
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DAILY = ROOT / 'docs' / 'reports' / 'daily'
# (script, cadence in the pass catalog's words, extra args, history file or None)
REPORTS = [
    ('build_open_items_report.py', 'daily', [], None),
    ('build_contract_inventory_report.py', 'weekly:mon', ['--new-days', '7'],
     'contract_inventory_history.jsonl'),
    ('check_codex_tracker.py', 'daily', [], None),
]


def schedule_of(script: str) -> tuple[str, str | None] | None:
    """(cadence, history file) that REPORTS gives a script, or None if it is not here.

    build_reports.py --skip-weekly reads this, so the live gateway skips exactly the
    reports this runner does not run daily, and no second cadence list exists."""
    for name, cadence, _extra, history in REPORTS:
        if name == script:
            return cadence, history
    return None


def _next_due():
    """next_due() from the pass runner, so a report and a pass agree on "weekly"."""
    path = ROOT / 'tools' / 'passes' / 'run_passes.py'
    spec = importlib.util.spec_from_file_location('run_passes_cadence', path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.next_due


def last_run(daily: Path, history: str | None) -> dt.date | None:
    """The newest date recorded in a report's history file, or None."""
    if not history or not (daily / history).is_file():
        return None
    dates = []
    for line in (daily / history).read_text(encoding='utf-8', errors='replace').splitlines():
        try:
            dates.append(dt.date.fromisoformat(json.loads(line)['date']))
        except (ValueError, KeyError, TypeError):
            continue
    return max(dates) if dates else None


def due(cadence: str, last: dt.date | None, today: dt.date) -> dt.date | None:
    """None when the report is due today, else the date it next falls due."""
    if cadence == 'daily':
        return None
    nd = _next_due()(cadence, last)
    return None if nd is None or nd <= today else nd


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--all', action='store_true',
                    help='run every report now, weekly ones included')
    a = ap.parse_args(argv)
    DAILY.mkdir(parents=True, exist_ok=True)
    today = dt.date.today()
    failed = 0
    with (DAILY / 'run.log').open('a', encoding='utf-8') as log:
        log.write(f'=== {dt.datetime.now().astimezone().isoformat(timespec="seconds")} '
                  f'({sys.executable})\n')
        for name, cadence, extra, history in REPORTS:
            nd = None if a.all else due(cadence, last_run(DAILY, history), today)
            if nd is not None:
                msg = f'{name}: skipped ({cadence}; next due {nd.isoformat()})'
                log.write(msg + '\n')
                print(msg)
                continue
            r = subprocess.run([sys.executable, str(HERE / name), '--root', str(ROOT),
                                '--daily', *extra], cwd=ROOT, capture_output=True, text=True,
                               encoding='utf-8', errors='replace', timeout=600)
            status = 'ok' if r.returncode == 0 else f'FAILED exit {r.returncode}'
            log.write(f'{name}: {status}\n{r.stdout}{r.stderr}')
            print(f'{name}: {status}  {r.stdout.strip()}')
            failed += r.returncode != 0
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
