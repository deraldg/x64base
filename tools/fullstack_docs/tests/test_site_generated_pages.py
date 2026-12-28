"""The site generators that nothing used to run (AIF-214, 2026-12-28)."""
from __future__ import annotations

import contextlib
import io
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

import yaml

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(ROOT / "tools" / "reports"))

import regression_index as ri  # noqa: E402
import run_fullstack_docs as rf  # noqa: E402
import site_generated_pages as sgp  # noqa: E402


def quiet(fn, *a, **k):
    with contextlib.redirect_stdout(io.StringIO()):
        return fn(*a, **k)


class Refresh(unittest.TestCase):
    """The check -> write -> check rule, with the generators played by a fake."""

    def run_with(self, exits, write):
        calls = []

        def runner(_root, tool, args):
            calls.append(args)
            return exits.pop(0), "output"
        res = quiet(sgp.refresh, ROOT, Path("/site"), [sgp.GENERATORS[0]], write, runner)
        return res["regression-list"], calls

    def test_current_page_is_never_written(self):
        state, calls = self.run_with([0], True)
        self.assertEqual("CURRENT", state)
        self.assertEqual(1, len(calls))

    def test_check_mode_reports_and_does_not_write(self):
        state, calls = self.run_with([1], False)
        self.assertEqual("BEHIND", state)
        self.assertEqual(1, len(calls))

    def test_write_mode_rewrites_and_proves_it(self):
        state, calls = self.run_with([1, 0, 0], True)
        self.assertEqual("REWRITTEN", state)
        self.assertIn("--write-mdx", calls[1])
        self.assertIn("--check-mdx", calls[2])

    def test_a_write_that_does_not_fix_the_page_fails(self):
        # the write's own exit 0 is not the proof; the second check is
        self.assertEqual("FAILED", self.run_with([1, 0, 1], True)[0])


class Declared(unittest.TestCase):
    def test_every_generator_exists_and_is_declared_in_the_manifest(self):
        text = (HERE.parent / "website_content_manifest.yaml").read_text(encoding="utf-8")
        parts = {p["path"]: p for p in yaml.safe_load(text)["generated_parts"]}
        for g in sgp.GENERATORS:
            self.assertTrue((ROOT / g.tool).is_file(), g.tool)
            self.assertIn(g.tool, text, f"{g.id}: generator not named in the manifest")
        for out in (sgp.REGRESSION_PAGE, sgp.CAPABILITIES):
            self.assertIn(out, parts)
            self.assertEqual("generated_pages", parts[out]["check"]["id"])


class RegressionBlock(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.page = Path(t.name) / "page.mdx"
        self.page.write_text(f"intro\n{ri.MDX_BEGIN}\nold\n{ri.MDX_END}\nend\n", encoding="utf-8")

    def test_old_block_is_behind_and_written_block_is_current(self):
        self.assertTrue(ri.check_mdx(ROOT, self.page))
        ri.write_mdx(ROOT, "a" * 40, self.page)
        self.assertEqual([], ri.check_mdx(ROOT, self.page))
        self.assertTrue(self.page.read_text(encoding="utf-8").endswith("end\n"))

    def test_a_new_commit_alone_is_not_drift(self):
        for sha in ("b" * 40, "development"):
            ri.write_mdx(ROOT, sha, self.page)
            self.assertEqual([], ri.check_mdx(ROOT, self.page))

    def test_one_missing_spec_is_drift(self):
        ri.write_mdx(ROOT, "c" * 40, self.page)
        lines = self.page.read_text(encoding="utf-8").splitlines(True)
        spec = next(i for i, line in enumerate(lines) if line.startswith("- **"))
        self.page.write_text("".join(lines[:spec] + lines[spec + 1:]), encoding="utf-8")
        self.assertTrue(ri.check_mdx(ROOT, self.page))

    def test_page_without_the_markers_is_reported(self):
        self.page.write_text("no block", encoding="utf-8")
        self.assertIn("no generated block", ri.check_mdx(ROOT, self.page)[0])


class CapabilityFile(unittest.TestCase):
    def test_check_reads_the_file_and_does_not_write_it(self):
        tool = [sys.executable, str(ROOT / "tools/reports/engine_capabilities.py"), "--root", str(ROOT)]
        with tempfile.TemporaryDirectory() as t:
            f = Path(t) / "caps.json"
            f.write_text("{}\n", encoding="utf-8")
            self.assertEqual(1, subprocess.run([*tool, "--check", str(f)], capture_output=True).returncode)
            self.assertEqual("{}\n", f.read_text(encoding="utf-8"))
            subprocess.run([*tool, "--out", str(f)], capture_output=True, check=True)
            self.assertEqual(0, subprocess.run([*tool, "--check", str(f)], capture_output=True).returncode)


class Stages(unittest.TestCase):
    """The run's own stages act on what the tool prints and returns."""

    def ctx(self, tmp):
        site = Path(tmp) / "site"
        page = site / "content" / "docs" / "dev" / "coined-vocabulary-index.mdx"
        page.parent.mkdir(parents=True)
        page.write_text("x", encoding="utf-8")
        return mock.Mock(site_root=str(site), wt=ROOT, py=sys.executable, base="abc")

    def catalogs(self, tool_exit, printed):
        def fake(cmd, cwd, log, stdout_to=None, env=None):
            if rf.SITE_PAGES_TOOL in cmd:
                self.assertIn("write", cmd)
                stdout_to.write_text(printed, encoding="utf-8")
                return tool_exit
            return 0
        with tempfile.TemporaryDirectory() as t, mock.patch.object(rf, "run", fake), \
                mock.patch.object(rf, "_refresh_command_figure",
                                  return_value={"redrawn": False, "check_exit": 0}):
            log = []
            verdict, facts = rf.st_catalogs(self.ctx(t), Path(t), log)
        return verdict, facts, "\n".join(log)

    def test_catalogs_records_each_page_and_says_to_commit(self):
        verdict, facts, log = self.catalogs(0, "CURRENT   stem-pages  a\nREWRITTEN regression-list   b\n")
        self.assertEqual("PASS", verdict)
        self.assertEqual({"stem-pages": "CURRENT", "regression-list": "REWRITTEN"}, facts["generated"])
        self.assertIn("commit them in the site worktree", log)

    def test_catalogs_fails_when_a_page_stays_behind(self):
        self.assertEqual("FAIL", self.catalogs(1, "FAILED    capabilities  c\n")[0])


if __name__ == "__main__":
    unittest.main()
