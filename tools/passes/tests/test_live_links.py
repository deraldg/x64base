#!/usr/bin/env python3
"""Tests of live_links.py, with real links (junctions on Windows) in a temporary folder."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import live_links as ll  # noqa: E402


def link(path: Path, target: Path) -> None:
    if os.name == "nt":
        subprocess.run(["cmd", "/c", "mklink", "/J", str(path), str(target)],  # live-link-ok: a made-up tree
                       check=True, capture_output=True)
    else:
        path.symlink_to(target, target_is_directory=True)  # live-link-ok: a made-up tree


def unlink(path: Path) -> None:
    os.rmdir(path) if os.name == "nt" else path.unlink()


class LiveLinks(unittest.TestCase):
    def setUp(self):
        self._t = tempfile.TemporaryDirectory()
        base = Path(self._t.name).resolve()
        self.live, self.scratch = base / "code" / "ccode", base / "temp"
        self.data = self.live / "dottalkpp" / "data"
        self.data.mkdir(parents=True)
        (self.data / "SYSPOST.dbf").write_text("x")
        (self.scratch / "lockproto").mkdir(parents=True)
        self.links = []

    def tearDown(self):
        for p in reversed(self.links):          # never leave a link for the cleanup to follow
            unlink(p)
        self._t.cleanup()

    def make(self, name: str, target: Path) -> Path:
        p = self.scratch / name
        link(p, target)
        self.links.append(p)
        return p

    def check(self):
        return ll.check(self.live, [self.scratch], [self.live])

    def test_the_link_of_2026_12_27_is_found(self):
        p = self.make("lockproto/data", self.data)
        verdict, metric, _, finds = self.check()
        self.assertEqual((verdict, metric), ("FAIL", 1.0))
        self.assertIn(str(p), finds[0]["text"])
        self.assertLessEqual(len(finds[0]["key"]), 100)

    def test_a_link_to_a_parent_of_live_data_is_found(self):
        self.make("lockproto/code", self.live.parent)
        self.assertEqual(self.check()[0], "FAIL")

    def test_a_link_through_another_link_is_found(self):
        hop = self.live.parent.parent / "hop"
        link(hop, self.data)
        self.make("lockproto/via", hop)
        self.assertEqual(self.check()[0], "FAIL")
        unlink(hop)

    def test_links_that_do_no_harm(self):
        (self.scratch / "copy").mkdir()
        self.make("lockproto/other", self.scratch / "copy")
        (self.live / "node_modules").mkdir()
        self.make("lockproto/node_modules", self.live / "node_modules")
        verdict, _, summary, finds = self.check()
        self.assertEqual((verdict, finds), ("OK", []))
        self.assertIn("2 link(s)", summary)

    def test_it_never_looks_inside_a_link(self):
        self.make("lockproto/data", self.data)
        _, _, seen = ll.scan([self.scratch])
        self.assertEqual(seen, 2)               # the scratch folder and lockproto

    def test_scratch_inside_the_live_tree(self):
        tmp = self.live / "tmp"
        tmp.mkdir()
        p = tmp / "data"
        link(p, self.data)
        self.links.append(p)
        self.assertEqual(ll.check(self.live, [tmp], [self.live])[0], "FAIL")

    def test_nothing_readable_is_an_error_not_ok(self):
        with self.assertRaises(OSError):
            ll.check(self.live, [self.scratch / "missing"], [self.live])


if __name__ == "__main__":
    unittest.main()
