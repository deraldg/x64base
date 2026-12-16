#!/usr/bin/env python3
"""Tests for draft_news_milestones.py (the /news working-log drafter, 2026-12-10).

Fixtures are a tiny site and a tiny engine tree (ledger CSVs, proofs.yaml) in a
temp directory. Nothing here reads the real site, runs git against the real tree,
or starts the engine: approve runs with reseed=False.
"""
from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import accomplishments as L  # noqa: E402
import draft_news_milestones as N  # noqa: E402

GOOD = {"date": "2026-12-08", "title": "A thing was demonstrated",
        "summary": "It ran green twice.", "href": "/news", "tag": "engine",
        "state": "validated", "anchors": [{"akind": "spec", "ref": "EOF_SEMANTICS", "shown": True}]}
OLD = {"ACC_ID": "acc.20261207.old", "ACC_DATE": "20261207", "KIND": "engine", "STATE": "validated",
       "TITLE": "Old", "HREF": "", "WRITEUP": "", "NOTE": "", "VIEWS": "log", "SUMMARY": "Old."}


class DraftNewsTests(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.site = Path(self._tmp.name) / "site"
        (self.site / "content" / "news").mkdir(parents=True)
        (self.site / "content" / "docs").mkdir(parents=True)
        (self.site / "content" / "docs" / "a.mdx").write_text("x", encoding="utf-8")
        (self.site / "app" / "news").mkdir(parents=True)
        (self.site / "app" / "news" / "page.tsx").write_text("x", encoding="utf-8")
        self.engine = Path(self._tmp.name) / "engine"
        (self.engine / L.SCRIPTS_REL).mkdir(parents=True)
        (self.engine / L.PROOFS_REL).parent.mkdir(parents=True)
        (self.engine / L.PROOFS_REL).write_text(
            "proof_states:\n- id: validated\n- id: historical_review_needed\nproofs: []\n", encoding="utf-8")
        self.acc = self.engine / L.SCRIPTS_REL / L.ACC_CSV
        self.anch = self.engine / L.SCRIPTS_REL / L.ANCH_CSV
        L.write_csv(self.acc, L.ACC_COLS, [OLD])
        L.write_csv(self.anch, L.ANCH_COLS, [{"ACC_ID": "acc.20261207.old", "AKIND": "spec", "REPO": "",
                                               "REF": "MEM", "SHOWN": "T", "NOTE": ""}])

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def _draft(self, *cands: dict) -> Path:
        p = Path(self._tmp.name) / "draft.json"
        p.write_text(json.dumps({"candidates": list(cands)}), encoding="utf-8")
        return p

    def test_newest_date_comes_from_the_ledger(self) -> None:
        self.assertEqual("2026-12-07", N.newest_date(self.engine))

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

    def test_validate_refuses_an_entry_with_no_anchor(self) -> None:
        routes = N.site_routes(self.site)
        problems = " ".join(N.validate_entry(dict(GOOD, anchors=[]), routes))
        self.assertIn("no anchors", problems)
        problems = " ".join(N.validate_entry(dict(GOOD, anchors=[{"akind": "commit", "ref": "abc"}]), routes))
        self.assertIn("needs repo", problems)

    def _approve(self, draft: Path, dry_run: bool = False) -> int:
        return N.approve(self.engine, self.site, draft, dry_run=dry_run, reseed=False)

    def test_approve_appends_only_approved_entries_with_their_anchors(self) -> None:
        draft = self._draft(dict(GOOD, approve=True, evidence={"x": 1}),
                            dict(GOOD, title="Not this one", approve=False))
        self.assertEqual(0, self._approve(draft))
        rows = L.read_csv(self.acc, L.ACC_COLS)
        self.assertEqual(["Old", "A thing was demonstrated"], [r["TITLE"] for r in rows])
        new = rows[1]
        self.assertEqual("acc.20261208.a-thing-was-demonstrated", new["ACC_ID"])
        self.assertEqual("20261208", new["ACC_DATE"])
        self.assertEqual("log", new["VIEWS"])
        anchors = [a for a in L.read_csv(self.anch, L.ANCH_COLS) if a["ACC_ID"] == new["ACC_ID"]]
        self.assertEqual([("spec", "EOF_SEMANTICS", "T")], [(a["AKIND"], a["REF"], a["SHOWN"]) for a in anchors])

    def test_approve_refuses_duplicates_and_writes_nothing_on_failure(self) -> None:
        before = self.acc.read_text(encoding="utf-8")
        draft = self._draft(dict(GOOD, title="Old", date="2026-12-07", approve=True))
        self.assertEqual(2, self._approve(draft))
        self.assertEqual(before, self.acc.read_text(encoding="utf-8"))
        self.assertEqual(2, self._approve(self._draft(dict(GOOD, anchors=[], approve=True))))
        self.assertEqual(before, self.acc.read_text(encoding="utf-8"))

    def test_dry_run_writes_nothing(self) -> None:
        before = self.acc.read_text(encoding="utf-8")
        self.assertEqual(0, self._approve(self._draft(dict(GOOD, approve=True)), dry_run=True))
        self.assertEqual(before, self.acc.read_text(encoding="utf-8"))

    def test_release_candidates_carry_tag_anchors(self) -> None:
        cands = N.candidates([{"date": "2026-12-09", "key": "odbc-v0.4.0",
                               "tags": ["odbc-v0.4.0-lmdb", "odbc-v0.4.0-nolmdb"], "subjects": []}], [])
        self.assertEqual(["odbc-v0.4.0-lmdb", "odbc-v0.4.0-nolmdb"], [a["ref"] for a in cands[0]["anchors"]])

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
