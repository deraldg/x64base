"""A --public build writes only reports marked public or internal (AIF-213, R155 item 213.6).

"private" and "restricted" are one mark spelled two ways. Before this rule the builder
looked for the single word "private", so any other word -- the second spelling, a typo,
no mark, an unreadable registry -- published the report.

The end-to-end part runs the real builder and the stager's dry run on a temp root with
one made-up row per BBS and identity table, so it needs no live data. Its access report
is a real one: member keys, permissions and the connection recipe.
"""

import importlib.util
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
TOOLS = REPO / "tools" / "reports"
sys.path.insert(0, str(TOOLS))
import report_sensitivity as rs  # noqa: E402

HAVE_YAML = importlib.util.find_spec("yaml") is not None
ACCESS = "BBS_ACCESS_REPORT.html"
WITHHELD = (ACCESS, "AIF_RULINGS_REPORT.html", "OPEN_ITEMS_REPORT.html",
            "CONTRACT_INVENTORY_REPORT.html", "coordination_view.py")
PUBLISHED = {"index.html", "AI_PORTAL_REPORT.html", "BBS_BOARDS_REPORT.html",
             "PROCESS_DIAGRAMS.html", "onboarding.html"}


def _registry(*items):
    return {"sections": [{"id": "portal.reports", "items": list(items)}]}


class Rule(unittest.TestCase):
    def _allowed(self, *marks):
        items = [{"path": "../docs/reports/X.html", **({} if m is None else {"sensitivity": m})}
                 for m in marks]
        return rs.is_publishable(rs.marks_from(_registry(*items)), "X.html")

    def test_only_public_and_internal_are_published(self):
        for mark in ("public", "internal", " Internal "):
            self.assertTrue(self._allowed(mark), mark)
        for mark in ("private", "restricted", "RESTRICTED", "privat", "", None, True, ["public"]):
            self.assertFalse(self._allowed(mark), repr(mark))

    def test_no_entry_is_withheld(self):
        self.assertFalse(rs.is_publishable({}, "X.html"))
        self.assertFalse(self._allowed())

    def test_two_entries_must_both_allow_it(self):
        self.assertFalse(self._allowed("internal", "restricted"))
        self.assertFalse(self._allowed("internal", None))

    def test_only_the_reports_section_counts(self):
        data = {"sections": [{"id": "portal.docs", "items": [
            {"path": "X.html", "sensitivity": "public"}]}]}
        self.assertFalse(rs.is_publishable(rs.marks_from(data), "X.html"))

    def test_malformed_registry_marks_nothing(self):
        for data in (None, [], "x", {"sections": None}, {"sections": [None, {"id": "portal.reports"}]},
                     _registry(None, {"path": 3, "sensitivity": "public"})):
            self.assertEqual(rs.marks_from(data), {})


@unittest.skipUnless(HAVE_YAML, "pyyaml not installed")
class TrackedRegistry(unittest.TestCase):
    def test_what_is_published_and_what_is_not(self):
        marks = rs.load_marks(REPO)
        for name in PUBLISHED:
            self.assertEqual(rs.why_withheld(marks, name), "", name)
        for name in WITHHELD:
            self.assertIn(name, marks)
            self.assertNotEqual(rs.why_withheld(marks, name), "", name)

    def test_marks_are_the_feed_contract_words(self):
        # One vocabulary (R155, 213.6): "private" is retired as a mark and refused here.
        import yaml
        spec = importlib.util.spec_from_file_location(
            "validate_portal_feeds", REPO / "labtalk/ai_portal/validate_portal_feeds.py")
        feeds = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = feeds
        spec.loader.exec_module(feeds)
        self.assertEqual(set(feeds.SENSITIVITY_RANK), {"public", "internal", "restricted"})
        data = yaml.safe_load((REPO / rs.REGISTRY).read_text(encoding="utf-8"))
        wrong = [f"{i.get('id')}: {i.get('sensitivity')}" for s in data["sections"]
                 if s.get("id") == "portal.reports" for i in s["items"]
                 if i.get("sensitivity") not in feeds.SENSITIVITY_RANK]
        self.assertEqual(wrong, [], "mark each report public, internal or restricted")

    def test_withheld_reports_are_not_tracked(self):
        # The repository is public, so a tracked copy is a published copy.
        try:
            out = subprocess.run(["git", "-C", str(REPO), "ls-files", "docs/reports"],
                                 capture_output=True, text=True, timeout=60)
        except OSError:
            self.skipTest("git not available")
        if out.returncode != 0:
            self.skipTest("not a git checkout")
        tracked = {Path(p).name for p in out.stdout.splitlines()}
        self.assertEqual(tracked & set(WITHHELD), set())


def _x64_table(path: Path, row: dict) -> None:
    """One-record table in the layout build_reports.read_dbf() reads."""
    fields, record, offset = b"", b" ", 1
    for name, value in row.items():
        width = max(len(value), 4)
        fields += name.encode().ljust(11, b"\0") + b"C" + struct.pack("<II", offset, width) + b"\0" * 12
        record += value.encode().ljust(width)
        offset += width
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"\x64\0\0\0" + struct.pack("<IHH", 1, 96 + len(fields) + 1, offset)
                     + b"\0" * 84 + fields + b"\r" + record)


@unittest.skipUnless(HAVE_YAML, "pyyaml not installed")
class PublicBuild(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory(prefix="dottalk-sensitivity-")
        cls.base = Path(cls._tmp.name)
        cls.root = cls.base / "root"
        for folder in ("labtalk/registries", "labtalk/ai_portal", "docs/ai-friendly",
                       "coordination", "tools/reports"):
            shutil.copytree(REPO / folder, cls.root / folder,
                            ignore=shutil.ignore_patterns("__pycache__"))
        (cls.root / "tools" / "manualgen").mkdir()  # public_redact.py borrows its path rules
        shutil.copy2(REPO / "tools/manualgen/assemble_manual.py", cls.root / "tools/manualgen")
        (cls.root / "tools" / "bbs").mkdir()  # bbs_public.py joins split posts with this
        shutil.copy2(REPO / "tools/bbs/bbs_parts.py", cls.root / "tools/bbs")
        for doc in REPO.glob("*.md"):
            shutil.copy2(doc, cls.root / doc.name)
        # Every column the builder names, so a new one does not need an edit here.
        source = "".join((TOOLS / f).read_text(encoding="utf-8") for f in ("build_reports.py", "bbs_public.py"))
        names = set(re.findall(r"""\[['"]([A-Z0-9_]+)['"]\]""", source))
        row = {n: "1" for n in sorted(names) if not n.startswith("SYS") and len(n) <= 10}
        for table in ("bbs/SYSBOARD", "bbs/SYSTHREAD", "bbs/SYSPOST", "identity/SYSMEMBER",
                      "identity/SYSROLE", "identity/SYSPERM", "identity/SYSMEMROLE",
                      "identity/SYSROLEPERM", "identity/SYSUSER", "identity/SYSGRANT"):
            _x64_table(cls.root / "dottalkpp" / "data" / "metadata" / f"{table}.dbf", row)
        cls.portal = cls.root / rs.REGISTRY
        cls.original = cls.portal.read_text(encoding="utf-8")

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def _remark(self, mark: str) -> None:
        """Give the access report this sensitivity line."""
        text, n = re.subn(r"(BBS_ACCESS_REPORT\.html\s+status: generated\n)\s+sensitivity: \w+",
                          lambda m: m.group(1) + mark, self.original)
        self.assertEqual(n, 1)
        self.portal.write_text(text, encoding="utf-8")

    def _build(self, *extra):
        out = self.base / "out"
        shutil.rmtree(out, ignore_errors=True)
        r = subprocess.run([sys.executable, str(TOOLS / "build_reports.py"), "--root", str(self.root),
                            "--out", str(out), *extra], capture_output=True, text=True,
                           encoding="utf-8", errors="replace", timeout=120)
        return r, {p.name for p in out.glob("*.html")}, out

    def test_every_non_public_mark_keeps_the_report_out(self):
        for mark in ("        sensitivity: private", "        sensitivity: restricted",
                     "        sensitivity: restrictd", "        # no mark"):
            with self.subTest(mark=mark.strip()):
                self._remark(mark)
                r, pages, out = self._build("--public")
                self.assertEqual(r.returncode, 0, r.stderr[-800:])
                self.assertEqual(pages, PUBLISHED)
                self.assertNotIn(ACCESS, (out / "index.html").read_text(encoding="utf-8"))

    def test_unreadable_registry_publishes_nothing(self):
        self.portal.write_text(self.original + "\nbroken: [\n", encoding="utf-8")
        _r, pages, _out = self._build("--public")
        self.assertEqual(pages, set())

    def test_internal_build_still_writes_it(self):
        self._remark("        sensitivity: restricted")
        r, pages, _out = self._build()
        self.assertEqual(r.returncode, 0, r.stderr[-800:])
        self.assertIn(ACCESS, pages)

    def _stage_dry_run(self):
        site = self.base / "site" / "public" / "AI"
        site.parent.mkdir(parents=True, exist_ok=True)
        r = subprocess.run([sys.executable, str(self.root / "tools/reports/stage_public.py"),
                            "--root", str(self.root), "--site", str(site)], capture_output=True,
                           text=True, encoding="utf-8", errors="replace", timeout=120)
        self.assertFalse(site.exists(), "a dry run must not write the site")
        return r

    def test_stager_accepts_the_guarded_build(self):
        self._remark("        sensitivity: restricted")
        r = self._stage_dry_run()
        self.assertEqual(r.returncode, 0, r.stdout[-800:] + r.stderr[-800:])
        self.assertIn("guards passed", r.stdout)

    def test_stager_refuses_a_report_the_build_let_through(self):
        self.portal.write_text(self.original, encoding="utf-8")
        builder = self.root / "tools/reports/build_reports.py"
        real = builder.read_bytes()
        try:
            builder.write_text("import sys, pathlib\n"
                               "out = pathlib.Path(sys.argv[sys.argv.index('--out') + 1])\n"
                               "(out / 'OPEN_ITEMS_REPORT.html').write_text('x')\n", encoding="utf-8")
            r = self._stage_dry_run()
        finally:
            builder.write_bytes(real)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("OPEN_ITEMS_REPORT.html present", r.stdout)


if __name__ == "__main__":
    unittest.main()
