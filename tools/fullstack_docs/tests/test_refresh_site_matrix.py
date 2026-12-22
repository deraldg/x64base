#!/usr/bin/env python3
"""Tests for refresh_site_matrix.py: the engine CSV goes first, then the site copy."""
import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import refresh_site_matrix as R  # noqa: E402


def git(tree, *args):
    subprocess.run(["git", "-C", str(tree), "-c", "user.name=t", "-c", "user.email=t@example.com", *args],
                   check=True, capture_output=True)


class RefreshTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root, self.site = Path(tmp.name) / "engine", Path(tmp.name) / "site"
        self.new_csv = "route\nold\n"
        self.calls = []
        for tree, files in ((self.root, R.ENGINE_FILES), (self.site, R.SITE_FILES)):
            for f in files:
                (tree / f).parent.mkdir(parents=True, exist_ok=True)
        self.write_engine()
        self.write_site()
        for tree in (self.root, self.site):
            git(tree, "init", "-q")
            self.commit(tree)

    def write_engine(self):
        for f in R.ENGINE_FILES:
            (self.root / f).write_bytes(self.new_csv.encode())

    def write_site(self):
        sha = hashlib.sha256((self.root / R.ENGINE_FILES[0]).read_bytes()).hexdigest()
        (self.site / R.SITE_FILES[0]).write_text(json.dumps({"source_sha256_lf": sha}), encoding="utf-8")

    def commit(self, tree):
        git(tree, "add", "-A")
        git(tree, "commit", "-q", "-m", "x")

    def run_tool(self, cmd, cwd=None):
        self.calls.append("site" if cwd else "engine")
        self.write_site() if cwd else self.write_engine()
        return SimpleNamespace(returncode=0)

    def refresh(self):
        self.calls.clear()
        which, R.shutil.which = R.shutil.which, lambda name: name
        try:
            return R.refresh(self.site, self.root, run=self.run_tool)
        finally:
            R.shutil.which = which

    def test_nothing_changed_leaves_the_site_alone(self):
        self.assertEqual((self.refresh(), self.calls), (0, ["engine"]))

    def test_engine_first_then_site(self):
        self.new_csv = "route\nold\nnew\n"
        self.assertEqual((self.refresh(), self.calls), (1, ["engine"]))
        self.commit(self.root)
        self.assertEqual((self.refresh(), self.calls), (1, ["engine", "site"]))
        self.commit(self.site)
        self.assertEqual((self.refresh(), self.calls), (0, ["engine"]))

    def test_generator_failure_stops(self):
        self.assertEqual(R.refresh(self.site, self.root, run=lambda *a, **k: SimpleNamespace(returncode=2)), 2)


if __name__ == "__main__":
    unittest.main()
