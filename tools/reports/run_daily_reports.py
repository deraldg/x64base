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

Runs each private daily report with --daily: the open-items + R backlog view,
the command contract inventory, and the check on Codex's 06:00 project-tracker
run (check_codex_tracker.py; the task runs at 06:30 so Codex has posted first).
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

import datetime as dt
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DAILY = ROOT / 'docs' / 'reports' / 'daily'
REPORTS = ['build_open_items_report.py', 'build_contract_inventory_report.py',
           'check_codex_tracker.py']


def main() -> int:
    DAILY.mkdir(parents=True, exist_ok=True)
    failed = 0
    with (DAILY / 'run.log').open('a', encoding='utf-8') as log:
        log.write(f'=== {dt.datetime.now().astimezone().isoformat(timespec="seconds")} '
                  f'({sys.executable})\n')
        for name in REPORTS:
            r = subprocess.run([sys.executable, str(HERE / name), '--root', str(ROOT),
                                '--daily'], cwd=ROOT, capture_output=True, text=True,
                               encoding='utf-8', errors='replace', timeout=600)
            status = 'ok' if r.returncode == 0 else f'FAILED exit {r.returncode}'
            log.write(f'{name}: {status}\n{r.stdout}{r.stderr}')
            print(f'{name}: {status}  {r.stdout.strip()}')
            failed += r.returncode != 0
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
