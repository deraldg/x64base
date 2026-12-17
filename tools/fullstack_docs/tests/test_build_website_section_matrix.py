#!/usr/bin/env python3
"""Tests for build_website_section_matrix.py (AIF-033 M2, the per-section matrix).

Fixtures are built in a temp directory: a tiny site (content/, scripts/), a page
manifest and an overrides file. Nothing here reads the real site.
"""
from __future__ import annotations

import csv
import io
import json
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import build_website_section_matrix as M  # noqa: E402


class SlugTests(unittest.TestCase):
    """The anchors must be the ids rehype-slug (github-slugger) writes."""

    def test_basic_lowercase_and_spaces(self) -> None:
        self.assertEqual("two-memo-backends", M.github_slug("Two memo backends"))

    def test_punctuation_dropped_spaces_not_collapsed(self) -> None:
        # "dBase III: the .DBT file" -> colon and dot dropped, each space its own '-'
        self.assertEqual("dbase-iii-the-dbt-file", M.github_slug("dBase III: the .DBT file"))
        self.assertEqual("a----b", M.github_slug("a -- b"))

    def test_hyphen_and_underscore_kept(self) -> None:
        self.assertEqual("dbf_64-and-x64-base", M.github_slug("DBF_64 and x64-base"))

    def test_parentheses_and_slashes(self) -> None:
        self.assertEqual("the-memo-reference-in-the-dbf-record",
                         M.github_slug("The memo reference (in the DBF record)"))
        self.assertEqual("guisui", M.github_slug("GUI/SUI"))

    def test_duplicates_counted_across_all_levels(self) -> None:
        s = M.Slugger()
        self.assertEqual(["notes", "notes-1", "notes-2"], [s.slug("Notes") for _ in range(3)])

    def test_heading_text_strips_inline_markup(self) -> None:
        self.assertEqual("SET DATE and DECIMALS",
                         M.heading_text("`SET DATE` and [DECIMALS](/docs/x)"))
        self.assertEqual("bold and em", M.heading_text("**bold** and *em*"))

    def test_code_fences_are_not_headings(self) -> None:
        text = "---\ntitle: x\n---\n\n## Real\n\n```\n## not a heading\n```\n\n### Sub\n"
        heads = M.parse_headings(text)
        self.assertEqual([("real", 2), ("sub", 3)], [(h["anchor"], h["level"]) for h in heads])

    def test_h1_and_h4_count_for_duplicates(self) -> None:
        # rehype-slug slugs every heading level with one slugger per page
        text = "# Usage\n\n## Usage\n\n#### Usage\n\n### Usage\n"
        anchors = [h["anchor"] for h in M.parse_headings(text)]
        self.assertEqual(["usage", "usage-1", "usage-2", "usage-3"], anchors)


def _site(tmp: Path, pages: dict[str, str], contracts: list | None = None,
          authority: dict | None = None) -> Path:
    site = tmp / "site"
    for route, body in pages.items():
        p = site / "content" / f"{route}.mdx"
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(textwrap.dedent(body), encoding="utf-8")
    (site / "scripts").mkdir(parents=True, exist_ok=True)
    (site / "scripts" / "site-freshness-contracts.json").write_text(
        json.dumps({"contracts": contracts or []}), encoding="utf-8")
    if authority is not None:
        (site / "scripts" / "auth.json").write_text(json.dumps(authority), encoding="utf-8")
    return site


def _manifest(tmp: Path, classes: dict[str, list], private: list | None = None) -> Path:
    import yaml
    data = {"classes": {k: {"pages": v} for k, v in classes.items()},
            "private": private or []}
    p = tmp / "manifest.yaml"
    p.write_text(yaml.safe_dump(data), encoding="utf-8")
    return p


def _overrides(tmp: Path, text: str) -> Path:
    p = tmp / "overrides.yaml"
    p.write_text(textwrap.dedent(text), encoding="utf-8")
    return p


PAGE = """\
---
title: T
---

Intro checked against engine commit `abc1234def` (2026-12-01).

## Alpha

text

### Beta

more

## Gamma
"""


class DeriveTests(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.no_m1 = self.tmp / "missing_m1.md"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def derive(self, site, manifest, overrides=None):
        return M.derive(site, manifest, overrides or (self.tmp / "none.yaml"), self.no_m1)

    def test_sections_inherit_page_values(self) -> None:
        site = _site(self.tmp, {"docs/a": PAGE})
        man = _manifest(self.tmp, {"derived": [{"path": "docs/a", "contract": ["src/a.cpp"]}]})
        rows, findings = self.derive(site, man)
        self.assertEqual([], findings)
        self.assertEqual(["", "alpha", "beta", "gamma"], [r["section_anchor"] for r in rows])
        for r in rows:
            self.assertEqual(("dynamic", "ai", "derived"),
                             (r["content_kind"], r["update_by"], r["legacy_class"]))
            self.assertIn("src/a.cpp", r["source_of_record"])
            self.assertEqual("abc1234de", r["last_reconciled_commit"])
            self.assertEqual("2026-12-01", r["last_reconciled_date"])
        self.assertEqual("https://x64base.com/docs/a/#beta", rows[2]["url"])

    def test_default_mapping(self) -> None:
        self.assertEqual(("dynamic", "automatic"), M.default_kind_update("generated", False))
        self.assertEqual(("dynamic", "automatic"), M.default_kind_update("derived", True))
        self.assertEqual(("dynamic", "ai"), M.default_kind_update("derived", False))
        self.assertEqual(("dynamic", "manual"), M.default_kind_update("maintained", False))
        self.assertEqual(("dynamic", "manual"), M.default_kind_update("maintained_current", False))
        self.assertEqual(("dynamic", "automatic"), M.default_kind_update("reported", False))
        self.assertEqual(("static", "manual"), M.default_kind_update("static", False))

    def test_section_override_beats_page_and_page_override_beats_class(self) -> None:
        site = _site(self.tmp, {"docs/a": PAGE})
        man = _manifest(self.tmp, {"maintained": ["docs/a"]})
        ov = _overrides(self.tmp, """\
            pages:
              docs/a: {source_of_record: "docs/a.md", update_by: ai}
            sections:
              "docs/a#beta": {content_kind: static, update_by: manual}
            """)
        rows, findings = self.derive(site, man, ov)
        self.assertEqual([], findings)
        by = {r["section_anchor"]: r for r in rows}
        self.assertEqual(("dynamic", "ai"), (by["alpha"]["content_kind"], by["alpha"]["update_by"]))
        self.assertEqual(("static", "manual"), (by["beta"]["content_kind"], by["beta"]["update_by"]))
        self.assertEqual("docs/a.md", by["gamma"]["source_of_record"])

    def test_unclassified_page_is_a_finding(self) -> None:
        site = _site(self.tmp, {"docs/a": PAGE, "docs/new": PAGE})
        man = _manifest(self.tmp, {"static": ["docs/a"]})
        _rows, findings = self.derive(site, man)
        self.assertTrue(any("unclassified page" in f and "docs/new" in f for f in findings))

    def test_bad_values_and_missing_source_are_findings(self) -> None:
        site = _site(self.tmp, {"docs/a": PAGE})
        man = _manifest(self.tmp, {"maintained": ["docs/a"]})
        ov = _overrides(self.tmp, """\
            sections:
              "docs/a#alpha": {update_by: robot}
            """)
        _rows, findings = self.derive(site, man, ov)
        self.assertTrue(any("unclassified update_by 'robot'" in f for f in findings))
        self.assertTrue(any("without a source_of_record: docs/a" in f for f in findings))

    def test_static_needs_no_source(self) -> None:
        site = _site(self.tmp, {"about/x": PAGE})
        man = _manifest(self.tmp, {"static": ["about/x"]})
        _rows, findings = self.derive(site, man)
        self.assertEqual([], findings)

    def test_override_for_vanished_anchor_is_a_finding(self) -> None:
        site = _site(self.tmp, {"about/x": PAGE})
        man = _manifest(self.tmp, {"static": ["about/x"]})
        ov = _overrides(self.tmp, """\
            sections:
              "about/x#gone": {update_by: ai}
            """)
        _rows, findings = self.derive(site, man, ov)
        self.assertTrue(any("no longer exists: about/x#gone" in f for f in findings))

    def test_local_only_and_private_pages_are_skipped(self) -> None:
        site = _site(self.tmp, {"about/x": PAGE, "lab/y": PAGE, "portal/overview": PAGE})
        man = _manifest(self.tmp, {"static": ["about/x"]}, private=["portal/overview"])
        rows, findings = self.derive(site, man)
        self.assertEqual([], findings)
        self.assertEqual({"about/x"}, {r["route"] for r in rows})

    def _app(self, site: Path, *routes: str) -> None:
        for r in routes:
            d = site / "app" if r == "/" else site / "app" / r
            d.mkdir(parents=True, exist_ok=True)
            (d / "page.tsx").write_text("export default function P() { return null; }\n", encoding="utf-8")

    def _app_manifest(self, classes: dict, app_routes: list) -> Path:
        import yaml
        p = self.tmp / "manifest.yaml"
        p.write_text(yaml.safe_dump({"classes": {k: {"pages": v} for k, v in classes.items()},
                                     "app_routes": app_routes}), encoding="utf-8")
        return p

    def test_generated_routes_get_one_page_row_per_artifact_item(self) -> None:
        # DQ-0040: /schemas/<family>/ pages are listed by a site artifact.
        import yaml
        site = _site(self.tmp, {"about/x": PAGE})
        self._app(site, "schemas", "schemas/[family]")
        art = site / "public" / "artifacts" / "cat.json"
        art.parent.mkdir(parents=True, exist_ok=True)
        art.write_text(json.dumps({"families": [{"slug": "schema-a"}, {"slug": "catalog-b"}]}), encoding="utf-8")
        man = self.tmp / "manifest.yaml"
        man.write_text(yaml.safe_dump({
            "classes": {"static": {"pages": ["about/x"]}},
            "app_routes": [{"path": "schemas", "class": "maintained", "source": "x"}],
            "generated_routes": [{"template": "schemas/[family]", "class": "generated",
                                  "generator": "site:scripts/derive.mjs", "source": "cat",
                                  "params": {"artifact": "public/artifacts/cat.json",
                                             "list": "families", "key": "slug"}}]}), encoding="utf-8")
        rows, findings = self.derive(site, man)
        self.assertEqual([], findings)
        pages = {r["route"]: r for r in rows if r["level"] == "0"}
        self.assertEqual({"about/x", "schemas", "schemas/schema-a", "schemas/catalog-b"}, set(pages))
        self.assertEqual(("dynamic", "automatic"), (pages["schemas/schema-a"]["content_kind"],
                                                     pages["schemas/schema-a"]["update_by"]))
        self.assertEqual("https://x64base.com/schemas/catalog-b/", pages["schemas/catalog-b"]["url"])
        art.unlink()
        _, findings = self.derive(site, man)
        self.assertTrue(any("artifact is missing" in f for f in findings), findings)

    def test_staged_reports_get_one_page_row_each(self) -> None:
        # DQ-0043 (owner 2026-12-16 PT "normalize"): the /AI/ pages are staged
        # HTML under public/, seen by neither walk, so they had no row at all.
        import yaml
        site = _site(self.tmp, {"about/x": PAGE})
        ai = site / "public" / "AI"
        ai.mkdir(parents=True, exist_ok=True)
        (ai / "index.html").write_text("<h2>x</h2>", encoding="utf-8")
        man = self.tmp / "manifest.yaml"
        man.write_text(yaml.safe_dump({
            "classes": {"static": {"pages": ["about/x"]}},
            "staged_reports": [
                {"path": "AI/index.html", "class": "generated", "update_by": "manual",
                 "review_every_days": 14, "generator": "g.py", "source": "s",
                 "stale_trigger": "any refresh"}]}), encoding="utf-8")
        rows, findings = self.derive(site, man)
        self.assertEqual([], findings)
        pages = {r["route"]: r for r in rows if r["level"] == "0"}
        row = pages["AI/index.html"]
        self.assertEqual(("dynamic", "manual"), (row["content_kind"], row["update_by"]))
        self.assertEqual("https://x64base.com/AI/index.html", row["url"])
        self.assertIn("at least every 14 days", row["stale_trigger"])
        self.assertFalse(any(r["route"] == "AI/index.html" and r["level"] != "0" for r in rows))
        (ai / "index.html").unlink()
        _, findings = self.derive(site, man)
        self.assertTrue(any("not in the site's public/ tree" in f for f in findings), findings)

    def test_app_routes_get_one_page_row_each(self) -> None:
        # 2026-12-10: the walker saw .mdx only, so /news had no row at all.
        site = _site(self.tmp, {"about/x": PAGE})
        self._app(site, "/", "news", "news/[category]", "reports", "(group)/inside")
        man = self._app_manifest({"static": ["about/x"]}, [
            {"path": "/", "class": "static"},
            {"path": "news", "class": "maintained_current", "source": "site:content/news/milestones.json"},
            {"path": "inside", "class": "static"},
        ])
        rows, findings = self.derive(site, man)
        self.assertEqual([], findings)
        pages = {r["route"]: r for r in rows if r["level"] == "0"}
        self.assertEqual({"about/x", "/", "news", "inside"}, set(pages))
        self.assertEqual("https://x64base.com/", pages["/"]["url"])
        self.assertEqual(("dynamic", "manual"), (pages["news"]["content_kind"], pages["news"]["update_by"]))
        self.assertFalse(any(r["route"] == "news" and r["level"] != "0" for r in rows))

    def test_unclassified_app_route_is_a_finding(self) -> None:
        site = _site(self.tmp, {"about/x": PAGE})
        self._app(site, "news")
        man = self._app_manifest({"static": ["about/x"]}, [{"path": "gone", "class": "static"}])
        _rows, findings = self.derive(site, man)
        self.assertTrue(any("unclassified app route" in f and "news" in f for f in findings))
        self.assertTrue(any("names no static app page.tsx: gone" in f for f in findings))

    def test_dynamic_app_route_needs_a_source(self) -> None:
        site = _site(self.tmp, {"about/x": PAGE})
        self._app(site, "news")
        man = self._app_manifest({"static": ["about/x"]}, [{"path": "news", "class": "maintained"}])
        _rows, findings = self.derive(site, man)
        self.assertTrue(any("without a source_of_record: news" in f for f in findings))

    def test_freshness_contract_located_to_its_section(self) -> None:
        page = PAGE.replace("more", "The suite has 42 specs.")
        site = _site(self.tmp, {"docs/a": page},
                     contracts=[{"id": "spec-count", "target": "content/docs/a.mdx",
                                 "authority": "scripts/auth.json",
                                 "mustContain": ["The suite has {n} specs."]}],
                     authority={"n": 42})
        man = _manifest(self.tmp, {"maintained": [{"path": "docs/a", "source": "docs/a.md"}]})
        rows, _ = self.derive(site, man)
        by = {r["section_anchor"]: r for r in rows}
        self.assertEqual("spec-count", by[""]["freshness_contract"])
        self.assertEqual("spec-count", by["beta"]["freshness_contract"])
        # Alpha's body runs to Gamma, so it contains Beta's text too (H3 nests in H2)
        self.assertEqual("spec-count", by["alpha"]["freshness_contract"])
        self.assertEqual("", by["gamma"]["freshness_contract"])
        self.assertIn("site:scripts/auth.json", by[""]["source_of_record"])


class CheckAndStaleTests(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.site = _site(self.tmp, {"docs/a": PAGE, "about/x": PAGE})
        self.man = _manifest(self.tmp, {
            "derived": [{"path": "docs/a", "contract": ["src/cli/cmd_a.cpp", "include/a"]}],
            "static": ["about/x"],
        })
        self.ov = self.tmp / "none.yaml"
        self.csv = self.tmp / "m.csv"
        self.md = self.tmp / "m.md"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def run_main(self, *extra: str) -> int:
        return M.main(["--site-root", str(self.site), "--manifest", str(self.man),
                       "--overrides", str(self.ov), "--csv", str(self.csv),
                       "--md", str(self.md), *extra])

    def test_write_then_check_passes(self) -> None:
        self.assertEqual(0, self.run_main("--write"))
        self.assertEqual(0, self.run_main("--check"))
        rows = list(csv.DictReader(io.StringIO(self.csv.read_text(encoding="utf-8"))))
        self.assertEqual(M.COLUMNS, list(rows[0].keys()))
        self.assertEqual(8, len(rows))
        self.assertIn("Rows: 8 (2 pages, 6 sections)", self.md.read_text(encoding="utf-8"))

    def test_check_fails_on_new_section_and_vanished_anchor(self) -> None:
        self.assertEqual(0, self.run_main("--write"))
        p = self.site / "content" / "docs" / "a.mdx"
        p.write_text(p.read_text(encoding="utf-8").replace("## Gamma", "## Delta"), encoding="utf-8")
        self.assertEqual(2, self.run_main("--check"))

    def test_check_fails_on_unclassified_page(self) -> None:
        self.assertEqual(0, self.run_main("--write"))
        (self.site / "content" / "docs" / "b.mdx").write_text(PAGE, encoding="utf-8")
        self.assertEqual(2, self.run_main("--check"))
        self.assertEqual(2, self.run_main("--write"))  # refuses to write unclassified rows

    def test_stale_report_groups_by_update_by(self) -> None:
        rows, _ = M.derive(self.site, self.man, self.ov, self.tmp / "none.md")
        hits = M.stale_report(rows, ["src/cli/cmd_a.cpp", "include/a/x.hpp", "src/other.cpp"])
        self.assertEqual({"ai"}, set(hits))
        self.assertEqual(4, len(hits["ai"]))
        self.assertEqual(["include/a/x.hpp", "src/cli/cmd_a.cpp"], hits["ai"][0][1])
        self.assertEqual({}, dict(M.stale_report(rows, ["src/other.cpp"])))

    def test_stale_report_cli(self) -> None:
        self.assertEqual(0, self.run_main("--stale-report", "--changed-paths", "src\\cli\\cmd_a.cpp"))

    def test_markdown_view_is_ascii_csv_keeps_heading_verbatim(self) -> None:
        page = PAGE.replace("## Gamma", "## 2026 \u2014 \u201cGamma\u201d")
        (self.site / "content" / "docs" / "a.mdx").write_text(page, encoding="utf-8")
        self.assertEqual(0, self.run_main("--write"))
        md = self.md.read_text(encoding="utf-8")
        self.assertTrue(md.isascii())
        self.assertIn('2026 -- "Gamma"', md)
        self.assertIn("2026 \u2014 \u201cGamma\u201d", self.csv.read_text(encoding="utf-8"))
        self.assertIn("#2026--gamma", md)

    def test_path_matching(self) -> None:
        self.assertTrue(M._matches("include/a", "include/a/b.hpp"))
        self.assertFalse(M._matches("include/a", "include/ab.hpp"))
        self.assertTrue(M._matches("src/*.cpp", "src/x.cpp"))
        self.assertTrue(M._matches("settings.hpp", "include/cli/settings.hpp"))
        self.assertFalse(M._matches("site:scripts/x.json", "scripts/x.json"))


if __name__ == "__main__":
    unittest.main()
