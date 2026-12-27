"""The public onboarding page gives an AI with only a link enough to start.

Built from the real sources, because the failure that matters is a real rule
file or manifest row going missing. It needs no BBS or identity tables.
"""

import html
import importlib.util
import re
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
REPORTS = REPO / "tools" / "reports"
if str(REPORTS) not in sys.path:
    sys.path.insert(0, str(REPORTS))

DEPS = importlib.util.find_spec("yaml") is not None
if DEPS:
    import public_onboarding as page
    import stage_public
    from public_redact import public_text

# The site's own guard, as in test_build_reports_public_redact.py.
SITE_GUARD = (
    re.compile(r"(^|[^A-Za-z])([A-Za-z]:[\\/][^`\"'<>\r\n)]*)", re.MULTILINE),
    re.compile(r"\b(AppData|codex-clipboard|Local[\\/]Temp)\b", re.I),
)


@unittest.skipUnless(DEPS, "pyyaml not installed")
class PublicOnboardingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.body = page.body(REPO)
        cls.published, _hits = public_text(cls.body, True)

    def test_every_manifest_row_is_listed_once_with_its_address_as_text(self):
        order = self.body.split('id="order"', 1)[1].split('id="tier-1-seed"', 1)[0]
        for _step, path, _required in page.bootstrap.MANIFEST:
            url = page.raw_url(path)
            self.assertEqual(order.count(f'href="{url}"'), 1, path)
            self.assertIn(f">{url}</code>", order)

    def test_rules_come_before_state(self):
        paths = [path for path, _required in page.reading_order()]
        self.assertEqual(paths[:3], [page.FRONT_DOOR, page.SEED, page.LAWS])
        self.assertLess(paths.index(page.LAWS), paths.index(page.STATE))
        self.assertEqual(sorted(paths), sorted(row[1] for row in page.bootstrap.MANIFEST))

    def test_both_rule_files_are_printed_in_full(self):
        printed = [html.unescape(t) for t in re.findall(r"<pre[^>]*>(.*?)</pre>", self.body, re.S)]
        sources = [(REPO / p).read_bytes().decode("utf-8-sig") for p in (page.SEED, page.LAWS)]
        self.assertEqual(printed, sources)

    def test_direction_is_the_one_the_front_door_states(self):
        words, said_on = page.direction(REPO)
        self.assertIn(html.escape(words), self.body)
        self.assertIn(said_on, self.body)

    def test_the_retired_target_page_is_not_offered(self):
        self.assertNotIn("CURRENT_TARGET.md</code></a>", self.body)

    def test_published_text_passes_both_guards(self):
        for pattern, why in stage_public.LEAK_PATTERNS:
            self.assertIsNone(pattern.search(self.published), why)
        for pattern in SITE_GUARD:
            found = [m.group(0) for m in pattern.finditer(self.published)]
            self.assertEqual(found, [])

    def test_a_missing_rule_file_stops_the_build(self):
        with tempfile.TemporaryDirectory() as empty, self.assertRaises(OSError):
            page.body(Path(empty))


if __name__ == "__main__":
    unittest.main()
