#!/usr/bin/env python3
"""Tests for draft_news_milestones.py (the /news working-log drafter, 2026-12-10).

Fixtures are a tiny site in a temp directory. Nothing here reads the real site,
runs git against the real tree, or starts the engine.
"""
from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import draft_news_milestones as N  # noqa: E402

GOOD = {"date": "2026-12-08", "title": "A thing was demonstrated",
        "summary": "It ran green twice.", "href": "/news", "tag": "engine"}


class DraftNewsTests(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.site = Path(self._tmp.name) / "site"
        (self.site / "content" / "news").mkdir(parents=True)
        (self.site / "content" / "docs").mkdir(parents=True)
        (self.site / "content" / "docs" / "a.mdx").write_text("x", encoding="utf-8")
        (self.site / "app" / "news").mkdir(parents=True)
        (self.site / "app" / "news" / "page.tsx").write_text("x", encoding="utf-8")
        self.feed = self.site / "content" / "news" / "milestones.json"
        self.feed.write_text(json.dumps({"$comment": ["keep"], "items": [
            {"date": "2026-12-07", "title": "Old", "summary": "Old."}]}, indent=2) + "\n", encoding="utf-8")

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def _draft(self, *cands: dict) -> Path:
        p = Path(self._tmp.name) / "draft.json"
        p.write_text(json.dumps({"candidates": list(cands)}), encoding="utf-8")
        return p

    def test_newest_date(self) -> None:
        self.assertEqual("2026-12-07", N.newest_date(N.load_feed(self.site)))

    def test_routes_include_app_pages_and_content(self) -> None:
        routes = N.site_routes(self.site)
        self.assertIn("/news", routes)
        self.assertIn("/docs/a", routes)
        self.assertIn("/", routes)

    def test_validate_refuses_drafts_ids_paths_and_bad_href(self) -> None:
        routes = N.site_routes(self.site)
        self.assertEqual([], N.validate_entry(GOOD, routes))
        bad = dict(GOOD, title="DRAFT -- x", summary="AIF-186 changed src/xbase/dbf.cpp", href="/nowhere")
        problems = " ".join(N.validate_entry(bad, routes))
        for needle in ("DRAFT", "AIF-186", "src/xbase/dbf.cpp", "/nowhere"):
            self.assertIn(needle, problems)

    def test_approve_appends_only_approved_newest_first(self) -> None:
        draft = self._draft(dict(GOOD, approve=True, evidence={"x": 1}),
                            dict(GOOD, title="Not this one", approve=False))
        self.assertEqual(0, N.approve(self.site, draft, dry_run=False))
        feed = json.loads(self.feed.read_text(encoding="utf-8"))
        self.assertEqual(["A thing was demonstrated", "Old"], [i["title"] for i in feed["items"]])
        self.assertNotIn("evidence", feed["items"][0])
        self.assertNotIn("approve", feed["items"][0])
        self.assertEqual(["keep"], feed["$comment"])

    def test_approve_refuses_duplicates_and_writes_nothing_on_failure(self) -> None:
        before = self.feed.read_text(encoding="utf-8")
        draft = self._draft(dict(GOOD, title="Old", date="2026-12-07", approve=True))
        self.assertEqual(2, N.approve(self.site, draft, dry_run=False))
        self.assertEqual(before, self.feed.read_text(encoding="utf-8"))

    def test_dry_run_writes_nothing(self) -> None:
        before = self.feed.read_text(encoding="utf-8")
        self.assertEqual(0, N.approve(self.site, self._draft(dict(GOOD, approve=True)), dry_run=True))
        self.assertEqual(before, self.feed.read_text(encoding="utf-8"))

    def test_flavor_tags_group_into_one_release(self) -> None:
        self.assertEqual("odbc-v0.3.4", N.FLAVOR_SUFFIX.sub("", "odbc-v0.3.4-nolmdb"))
        self.assertEqual("odbc-v0.3.4", N.FLAVOR_SUFFIX.sub("", "odbc-v0.3.4-lmdb"))
        self.assertEqual("v1.3.0-beta", N.FLAVOR_SUFFIX.sub("", "v1.3.0-beta"))

    def test_landed_vocabulary(self) -> None:
        self.assertTrue(N.LANDED.search("runtime-proven; review-needed"))
        self.assertTrue(N.NOT_LANDED.search("CLAIMED; PLAN ONLY, not implemented"))
        self.assertFalse(N.LANDED.search("SCOPING; review-needed; no code changed"))


if __name__ == "__main__":
    unittest.main()
