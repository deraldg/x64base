"""Public /AI/ render redacts local drive paths; the internal render does not.

Owner card 2026-12-14 UTC: "Redact paths in the public render". The sample is the
shape that blocked stage_public.py: a lane entry naming D:\\dev\\..., board posts
naming D:\\code\\ccode\\..., and a user-profile path.
"""

import importlib.util
import re
import sys
import unittest
from pathlib import Path

REPORTS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPORTS))


def _deps_ok() -> bool:
    return importlib.util.find_spec("yaml") is not None


SAMPLE = (
    "<td>external corpus at <code>D:\\dev\\vfp-corpus</code> (not vendored)</td>\n"
    "<p>never modify D:\\code\\ccode. Task: open D:\\code\\ccode_codex\\CMakeLists.txt</p>\n"
    "<p>token at C:\\Users\\someone\\AppData\\Local\\x64base</p>\n"
    "<p>REPORT=C:\\Users\\someone\\AppData\\Local\\Temp\\contract_audit_test.md</p>\n"
)

# The site's public-content guard path rules ("Windows absolute path" and
# "temporary local artifact path"), copied from x64base-site
# scripts/check-public-content.mjs; the site build refuses a page that matches.
SITE_GUARD = (
    re.compile(r"(^|[^A-Za-z])([A-Za-z]:[\\/][^`\"'<>\r\n)]*)"),
    re.compile(r"\b(AppData|codex-clipboard|Local[\\/]Temp)\b", re.I),
)


@unittest.skipUnless(_deps_ok(), "pyyaml not installed")
class PublicRedactTests(unittest.TestCase):
    def setUp(self):
        import public_redact
        self.pr = public_redact

    def test_internal_render_unchanged(self):
        out, hits = self.pr.public_text(SAMPLE, public=False)
        self.assertEqual(out, SAMPLE)
        self.assertEqual(hits, [])

    def test_public_render_redacted(self):
        out, hits = self.pr.public_text(SAMPLE, public=True)
        self.assertEqual(len(hits), 7)
        self.assertNotIn("D:\\dev", out)
        self.assertNotIn("D:\\code", out)
        self.assertNotIn("C:\\Users", out)
        self.assertIn("&lt;dev&gt;\\vfp-corpus", out)
        self.assertIn("never modify &lt;code-root&gt;\\ccode.", out)
        self.assertIn("&lt;code-root&gt;\\ccode_codex\\CMakeLists.txt", out)
        self.assertIn("token at %LOCALAPPDATA%\\x64base", out)
        self.assertIn("REPORT=&lt;temp&gt;\\contract_audit_test.md", out)

    def test_public_render_passes_the_stage_guard(self):
        spec = importlib.util.spec_from_file_location("stage_public", REPORTS / "stage_public.py")
        sp = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(sp)
        out, _ = self.pr.public_text(SAMPLE, public=True)
        self.assertEqual([why for rx, why in sp.LEAK_PATTERNS if rx.search(out)], [])
        self.assertTrue([why for rx, why in sp.LEAK_PATTERNS if rx.search(SAMPLE)])

    def test_public_render_passes_the_site_guard(self):
        out, _ = self.pr.public_text(SAMPLE, public=True)
        self.assertEqual([rx.pattern for rx in SITE_GUARD if rx.search(out)], [])
        self.assertTrue(all(rx.search(SAMPLE) for rx in SITE_GUARD))


if __name__ == "__main__":
    unittest.main()
