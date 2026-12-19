"""Tests for run_daily_reports.py: the command contract inventory is weekly.

Owner, 2026-12-18 PT: the "commands changed" report "runs daily but was designed
to be weekly". The launcher keeps its daily task; it runs the inventory only when
due (Monday, or the first run after a missed Monday), from the report's own
history file, with the pass runner's cadence rule.
"""

import datetime as dt
import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SPEC = importlib.util.spec_from_file_location(
    'run_daily_reports', REPO / 'tools' / 'reports' / 'run_daily_reports.py')
rdr = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(rdr)

FRI = dt.date(2026, 12, 18)
MON = dt.date(2026, 12, 21)


class Due(unittest.TestCase):
    def test_daily_always_due(self):
        self.assertIsNone(rdr.due('daily', FRI, FRI))

    def test_weekly_not_due_until_monday(self):
        for d in range(1, 3):  # Sat, Sun
            self.assertEqual(rdr.due('weekly:mon', FRI, FRI + dt.timedelta(days=d)), MON)

    def test_weekly_due_monday_and_after_missed_monday(self):
        self.assertIsNone(rdr.due('weekly:mon', FRI, MON))
        self.assertIsNone(rdr.due('weekly:mon', FRI, MON + dt.timedelta(days=2)))

    def test_weekly_once_per_week(self):
        self.assertEqual(rdr.due('weekly:mon', MON, MON + dt.timedelta(days=1)),
                         MON + dt.timedelta(days=7))

    def test_never_run_is_due(self):
        self.assertIsNone(rdr.due('weekly:mon', None, FRI))

    def test_inventory_is_weekly_with_week_window(self):
        row = [r for r in rdr.REPORTS if r[0] == 'build_contract_inventory_report.py'][0]
        self.assertEqual(row[1], 'weekly:mon')
        self.assertEqual(row[2], ['--new-days', '7'])


class LastRun(unittest.TestCase):
    def test_newest_date_from_history(self):
        with tempfile.TemporaryDirectory() as t:
            p = Path(t) / 'h.jsonl'
            p.write_text('\n'.join([json.dumps({'date': '2026-12-17'}),
                                    'not json', json.dumps({'date': '2026-12-18'}),
                                    json.dumps({'nodate': 1})]) + '\n', encoding='utf-8')
            self.assertEqual(rdr.last_run(Path(t), 'h.jsonl'), FRI)
            self.assertIsNone(rdr.last_run(Path(t), 'missing.jsonl'))
            self.assertIsNone(rdr.last_run(Path(t), None))



class ScheduleOf(unittest.TestCase):
    """build_reports.py --skip-weekly reads the cadence from here (one list, not two)."""

    def test_inventory_is_weekly_with_its_history(self):
        self.assertEqual(rdr.schedule_of('build_contract_inventory_report.py'),
                         ('weekly:mon', 'contract_inventory_history.jsonl'))

    def test_daily_and_unknown(self):
        self.assertEqual(rdr.schedule_of('build_open_items_report.py')[0], 'daily')
        self.assertIsNone(rdr.schedule_of('build_reports.py'))


if __name__ == '__main__':
    unittest.main()
