#!/usr/bin/env python3
"""Tests for milestones.py and home_cards.py (full-stack run 3 finish, DQ-0065).

Units are built in memory and the trees are tiny temp folders: nothing here runs
git against the real tree, calls gh, or starts the engine.
"""
from __future__ import annotations

import csv
import json
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import home_cards as H  # noqa: E402
import milestones as M  # noqa: E402

MATRIX_COLS = ["route", "section_anchor", "url", "level", "heading", "content_kind", "update_by",
               "legacy_class", "source_of_record", "stale_trigger", "freshness_contract",
               "last_reconciled_commit", "last_reconciled_date"]


def pr(n, date="2026-12-16", title="t", items=(), added=(), changed=(), anchors=(), commits=()):
    p = M.PR(number=n, sha=f"{n:04d}abcdef0123", date=date, title=title)
    p.items, p.added, p.changed = list(items), list(added), list(changed) or list(added)
    p.new_anchor_rows, p.commits = list(anchors), set(commits)
    return p


def units(*prs):
    return M.build_units(list(prs))


class TitrateTests(unittest.TestCase):
    def test_new_command_is_a_milestone(self):
        u = units(pr(1, added=["src/cli/cmd_odbc.cpp"]))
        M.titrate(u, {})
        self.assertEqual(u[0].klass, "milestone")
        self.assertIn("new command ODBC", u[0].why)

    def test_new_anchor_row_and_lane_claim_are_milestones(self):
        a = units(pr(2, anchors=["ANCHOR-X"]))
        b = units(pr(3, added=["coordination/aif/AIF-205.claim"]))
        M.titrate(a, {})
        M.titrate(b, {})
        self.assertEqual((a[0].klass, b[0].klass), ("milestone", "milestone"))

    def test_feature_item_is_notable_and_doc_item_routine(self):
        q = {"DQ-0001": {"KIND": "feature", "STATUS": "done"}, "DQ-0002": {"KIND": "doc", "STATUS": "done"}}
        u = units(pr(4, items=["DQ-0001"]), pr(5, items=["DQ-0002"]))
        M.titrate(u, q)
        self.assertEqual({x.key: x.klass for x in u}, {"DQ-0001": "notable", "DQ-0002": "routine"})

    def test_site_impact_overrides_the_rule(self):
        q = {"DQ-0063": {"KIND": "doc", "STATUS": "done", "SITE_IMPACT": "routine"}}
        u = units(pr(6, items=["DQ-0063"], anchors=["ANCHOR-Y"]))
        M.titrate(u, q)
        self.assertEqual(u[0].klass, "routine")
        self.assertIn("SITE_IMPACT", u[0].why)

    def test_open_item_is_later_not_due(self):
        q = {"DQ-0009": {"KIND": "feature", "STATUS": "doing"}}
        u = units(pr(7, items=["DQ-0009"]))
        M.titrate(u, q)
        self.assertFalse(u[0].due)
        self.assertTrue(u[0].covered)


class LinkTests(unittest.TestCase):
    def test_item_line_and_title_rule(self):
        self.assertEqual(M.declared_items("x\nItem: DQ-0044\n"), ["DQ-0044"])
        self.assertEqual([g for m in M.TITLE_ITEM.finditer("Cascade app: rows (DQ-0057)")
                          for g in m.groups() if g], ["DQ-0057"])
        # an item merely mentioned in a title is not a link
        self.assertEqual([g for m in M.TITLE_ITEM.finditer("Dev queue: DQ-0047 next")
                          for g in m.groups() if g], [])


class CoverTests(unittest.TestCase):
    def test_news_by_commit_prefix_and_card_by_path(self):
        u = units(pr(8, added=["src/sqld/sqld_main.cpp"], commits=["deadbeef1234"]))
        M.titrate(u, {})
        anchors = [{"ACC_ID": "acc.a", "AKIND": "commit", "REPO": "ccode", "REF": "deadbeef1"}]
        cards = [{"anchor_id": "ANCHOR-SQLD-XWP", "paths": ["src/sqld/"]}]
        M.cover(u, [], anchors, cards)
        self.assertEqual((u[0].news, u[0].cards), (["acc.a"], ["ANCHOR-SQLD-XWP"]))

    def test_unlinked_milestone_needs_news_only(self):
        u = units(pr(9, added=["src/cli/cmd_agent.cpp"]))
        M.titrate(u, {})
        M.cover(u, [], [], [])
        self.assertFalse(u[0].covered)
        self.assertFalse(u[0].needs_card)
        u[0].news = ["acc.b"]
        self.assertTrue(u[0].covered)

    def test_drafts_are_unapproved_and_anchored(self):
        u = units(pr(10, added=["src/cli/cmd_x.cpp"]))
        M.titrate(u, {})
        d = M.drafts(u)
        self.assertEqual(len(d), 1)
        self.assertFalse(d[0]["approve"])
        self.assertEqual(d[0]["anchors"][0]["ref"], "0010abcde")


class PageTests(unittest.TestCase):
    def _tree(self, rows):
        tmp = Path(tempfile.mkdtemp())
        (tmp / M.MATRIX_REL).parent.mkdir(parents=True)
        with (tmp / M.MATRIX_REL).open("w", encoding="utf-8", newline="") as fh:
            w = csv.DictWriter(fh, fieldnames=MATRIX_COLS)
            w.writeheader()
            for r in rows:
                w.writerow({c: r.get(c, "") for c in MATRIX_COLS})
        (tmp / M.TOPICS_REL).write_text(
            "topic,unit_terms,page_terms\nodbc,odbc,odbc\n", encoding="ascii")
        return tmp

    def _page(self, route, heading, reconciled="", kind="dynamic", cls="maintained"):
        return [{"route": route, "level": "0", "heading": "(page)", "content_kind": kind,
                 "update_by": "manual", "legacy_class": cls, "last_reconciled_date": reconciled},
                {"route": route, "level": "2", "heading": heading}]

    def test_page_on_the_topic_is_pending_until_restamped(self):
        root = self._tree(self._page("docs/x/faq", "Can I use ODBC?"))
        u = units(pr(11, date="2026-12-16", title="ODBC command", added=["src/cli/cmd_odbc.cpp"]))
        M.titrate(u, {})
        got = M.pending_pages(root, u, M.read_topics(root))
        self.assertEqual([g["route"] for g in got], ["docs/x/faq"])
        root2 = self._tree(self._page("docs/x/faq", "Can I use ODBC?", reconciled="2026-12-17"))
        self.assertEqual(M.pending_pages(root2, u, M.read_topics(root2)), [])

    def test_routes_news_static_and_routine_are_ignored(self):
        rows = (self._page("docs/odbc/other", "Intro")             # topic only in the route
                + self._page("news/odbc-day", "ODBC")               # a dated post
                + self._page("docs/y", "ODBC", kind="static"))      # not kept current
        root = self._tree(rows)
        u = units(pr(12, title="ODBC command", added=["src/cli/cmd_odbc.cpp"]))
        M.titrate(u, {})
        self.assertEqual(M.pending_pages(root, u, M.read_topics(root)), [])
        r = units(pr(13, title="ODBC typo"))
        M.titrate(r, {})
        root3 = self._tree(self._page("docs/z", "ODBC"))
        self.assertEqual(M.pending_pages(root3, r, M.read_topics(root3)), [])


class HomeCardTests(unittest.TestCase):
    def _tree(self, summary='summary: "Short and plain."', manifest=True):
        tmp = Path(tempfile.mkdtemp())
        (tmp / H.SELECTION_REL).parent.mkdir(parents=True)
        (tmp / H.SELECTION_REL).write_text(
            "anchor_id,order,menu_label,chapter_file,chosen\n"
            "ANCHOR-A,1,A thing,docs/ch/dev-99-a.md,owner\n", encoding="ascii")
        (tmp / H.ANCHOR_MAP_REL).write_text(
            "anchor_id,layer_label,state,evidence_paths\nANCHOR-A,Binding surface,observed,src/a/\n",
            encoding="utf-8")
        (tmp / "docs" / "ch").mkdir(parents=True)
        (tmp / "docs/ch/dev-99-a.md").write_text(
            f"# DEV-99 A `Thing` & More\n\n```yaml\npage_id: DEV-99\n{summary}\n```\n", encoding="utf-8")
        (tmp / H.MANIFEST_REL).parent.mkdir(parents=True)
        (tmp / H.MANIFEST_REL).write_text(
            "    source_file: docs/ch/dev-99-a.md\n" if manifest else "", encoding="utf-8")
        (tmp / "tools/manualgen/assemble_manual.py").write_text(
            (H.ROOT / "tools/manualgen/assemble_manual.py").read_text(encoding="utf-8"), encoding="utf-8")
        return tmp

    def test_card_is_derived_from_the_chapter(self):
        doc, problems = H.build(self._tree())
        self.assertEqual(problems, [])
        c = doc["cards"][0]
        self.assertEqual((c["title"], c["summary"], c["chapter"]), ("A `Thing` & More", "Short and plain.", "DEV-99"))
        self.assertTrue(c["href"].endswith("#dev-99-a-thing--more"))

    def test_unpublished_chapter_and_long_summary_fail(self):
        _, p1 = H.build(self._tree(manifest=False))
        _, p2 = H.build(self._tree(summary='summary: "' + "x" * 201 + '"'))
        self.assertTrue(any("not in" in p for p in p1))
        self.assertTrue(any("at most" in p for p in p2))

    def test_export_then_check(self):
        root = self._tree()
        (root / H.EXPORT_REL).parent.mkdir(parents=True)
        self.assertEqual(H.main(["export", "--root", str(root)]), 0)
        self.assertEqual(H.main(["check", "--root", str(root)]), 0)
        json.loads((root / H.EXPORT_REL).read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
