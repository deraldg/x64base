"""The manual's back-matter glossary (MAN-BM-GLOSSARY) and the website's Vocabulary
Index list the same terms.

Both are projections of two maintained sources -- labtalk/ai_portal/AI_GLOSSARY_V1.md
and docs/glossary/glossary_master_v0.csv -- read through glossary_sync.load. Built
2026-12-14 on owner card ("Build it, move the 7 terms in"). These checks compare the
two RENDERED outputs, not the shared reader, so a projection that drops or invents a
term fails even if the reader is right.
"""

from __future__ import annotations

import re
import sys
import unittest
from pathlib import Path


MANUALGEN_ROOT = Path(__file__).resolve().parents[1]
REPO_ROOT = MANUALGEN_ROOT.parents[1]
sys.path.insert(0, str(MANUALGEN_ROOT))
sys.path.insert(0, str(REPO_ROOT / "tools" / "fullstack_docs"))

import assemble_manual as am  # noqa: E402
import glossary_sync  # noqa: E402

BOLD_ROW = re.compile(r"^\| \*\*(?P<term>.+?)\*\* \|")
BOLD_BULLET = re.compile(r"^- \*\*(?P<term>.+?)\*\* -- ")

# The seven terms moved out of the assembler's hand-written stub into the CSV.
MOVED = {"CDX", "LMDB", "DBF", "FPT", "WAL", "RECNO", "MDO"}


def _unescape(s: str) -> str:
    return s.replace("&lt;", "<").replace("&gt;", ">").replace("\\|", "|")


def site_terms() -> list[str]:
    """Terms of the site index, from the coined and product tables (not aliases/legacy)."""
    out, keep = [], True
    for line in glossary_sync.render(REPO_ROOT).splitlines():
        if line.startswith("## "):
            keep = not line.startswith(("## Aliases", "## Legacy"))
        m = BOLD_ROW.match(line)
        if keep and m:
            out.append(_unescape(m.group("term")))
    return out


def manual_terms() -> tuple[str, list[str]]:
    body = am.gen_glossary({})
    return body, [_unescape(m.group("term")) for m in map(BOLD_BULLET.match, body.splitlines()) if m]


class GlossaryBackmatter(unittest.TestCase):
    def test_same_terms_as_site_index(self):
        _, manual = manual_terms()
        site = site_terms()
        self.assertTrue(site, "site index rendered no terms")
        self.assertEqual(sorted(manual), sorted(site))

    def test_moved_terms_present_once(self):
        _, manual = manual_terms()
        for t in sorted(MOVED):
            self.assertEqual(manual.count(t), 1, t)

    def test_no_review_stubs_and_no_raw_html(self):
        body, _ = manual_terms()
        self.assertNotIn("_definition", body)  # the old "_definition -- review_" stubs
        self.assertIsNone(re.search(r"<[A-Za-z/][^>]*>", body), "raw HTML-like token in glossary")

    def test_heading_and_sections(self):
        body, _ = manual_terms()
        self.assertTrue(body.startswith("## Glossary"))
        self.assertIn("### Coined house terms", body)
        self.assertIn("### Product terms", body)


if __name__ == "__main__":
    unittest.main()
