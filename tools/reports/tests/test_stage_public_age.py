"""stage_public.py --check reports OVERDUE when the staged /AI/ snapshot is older
than its review cadence (owner 2026-12-16 PT, DEV_QUEUE.csv DQ-0043).

The /AI/ pages are refreshed by hand from time to time; the website content
manifest's staged_reports: block carries `review_every_days`. A staged index with
no "Generated YYYY-MM-DD" stamp is overdue too: snapshots must carry dates.
"""

import datetime
import importlib.util
import io
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SPEC = importlib.util.spec_from_file_location(
    "stage_public", REPO / "tools" / "reports" / "stage_public.py")
sp = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(sp)

TODAY = datetime.date(2026, 12, 17)


def _site(tmp, index_text):
    site = Path(tmp) / "AI"
    site.mkdir()
    (site / "index.html").write_text(index_text, encoding="utf-8")
    return site


class StagedSnapshotAge(unittest.TestCase):
    def test_manifest_sets_a_cadence(self):
        self.assertIsInstance(sp.review_every_days(REPO), int)

    def test_fresh_snapshot_is_not_overdue(self):
        with tempfile.TemporaryDirectory() as tmp:
            site = _site(tmp, "<div>Generated 2026-12-14 04:18 UTC from live state</div>")
            lines, overdue = sp.check_age(REPO, site, TODAY)
        self.assertFalse(overdue)
        self.assertIn("2026-12-14", lines[0])

    def test_old_snapshot_is_overdue(self):
        days = sp.review_every_days(REPO)
        old = TODAY - datetime.timedelta(days=days + 1)
        with tempfile.TemporaryDirectory() as tmp:
            site = _site(tmp, "<div>Generated %s 04:18 UTC</div>" % old.isoformat())
            lines, overdue = sp.check_age(REPO, site, TODAY)
        self.assertTrue(overdue)
        self.assertIn("OVERDUE", lines[0])

    def test_undated_snapshot_is_overdue(self):
        with tempfile.TemporaryDirectory() as tmp:
            site = _site(tmp, "<div>no date here</div>")
            lines, overdue = sp.check_age(REPO, site, TODAY)
        self.assertTrue(overdue)
        self.assertIn("carries no", lines[0])

    def test_overdue_alone_makes_check_exit_3(self):
        days = sp.review_every_days(REPO)
        old = TODAY - datetime.timedelta(days=days + 1)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "repo"
            (root / "docs" / "ai-friendly").mkdir(parents=True)
            (root / "tools" / "fullstack_docs").mkdir(parents=True)
            (root / "docs" / "ai-friendly" / "AI_INTERACTION_INTAKE_QUEUE_V1.md").write_text(
                "| AIF-001 | x |\n", encoding="utf-8")
            (root / "tools" / "fullstack_docs" / "website_content_manifest.yaml").write_text(
                "staged_reports:\n  - {path: AI/index.html, review_every_days: %d}\n" % days,
                encoding="utf-8")
            site = _site(tmp, "Generated %s" % old.isoformat())
            (site / "AI_PORTAL_REPORT.html").write_text(
                '<a href="x">AIF-001</a>', encoding="utf-8")
            with redirect_stdout(io.StringIO()) as out:
                rc = sp.check_staged(root, site, TODAY)
        self.assertEqual(rc, 3)
        self.assertIn("OVERDUE", out.getvalue())
        self.assertIn("CURRENT", out.getvalue())


if __name__ == "__main__":
    unittest.main()
