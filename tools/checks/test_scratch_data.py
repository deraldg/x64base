#!/usr/bin/env python3
"""Tests of scratch_data.py, in a clone made up in a temporary folder."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import scratch_data as sd  # noqa: E402


def link(path: Path, target: Path) -> None:
    if os.name == "nt":
        subprocess.run(["cmd", "/c", "mklink", "/J", str(path), str(target)],  # live-link-ok: a made-up clone
                       check=True, capture_output=True)
    else:
        path.symlink_to(target, target_is_directory=True)  # live-link-ok: a made-up clone


def unlink(path: Path) -> None:
    os.rmdir(path) if os.name == "nt" else path.unlink()


class Scratch(unittest.TestCase):
    def setUp(self):
        self._t = tempfile.TemporaryDirectory()
        self.root = Path(self._t.name).resolve() / "ccode"
        self.live = self.root / "dottalkpp" / "data"
        for f in ("dbf/A.dbf", "dbf/A.dbf.lock", "dbf/lmdb/x.mdb", "metadata/SYSCMD.dbf",
                  "metadata/identity/SYSCRED.dbf", "metadata/bbs/SYSPOST.dbf"):
            p = self.live / f
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(f)

    def tearDown(self):
        self._t.cleanup()

    def files(self, d: Path) -> list[str]:
        return sorted(p.relative_to(d).as_posix() for p in d.rglob("*") if p.is_file())

    def test_empty_by_default(self):
        data = sd.make(self.root, "t", [])
        self.assertTrue(data.is_dir())
        self.assertEqual(self.files(data), [])
        self.assertEqual(data.parent.parent, self.root.parent / "ccode.scratch")

    def test_a_copy_is_a_copy(self):
        data = sd.make(self.root, "t", ["dbf"])
        self.assertEqual(self.files(data), ["dbf/A.dbf"])
        (data / "dbf" / "A.dbf").write_text("changed")
        self.assertEqual((self.live / "dbf" / "A.dbf").read_text(), "dbf/A.dbf")

    def test_logins_and_bbs_only_when_named(self):
        self.assertEqual(self.files(sd.make(self.root, "a", ["metadata"])), ["metadata/SYSCMD.dbf"])
        self.assertEqual(self.files(sd.make(self.root, "b", ["metadata/bbs"])), ["metadata/bbs/SYSPOST.dbf"])

    def test_a_link_in_the_source_is_skipped(self):
        link(self.live / "dbf" / "mem", self.live / "metadata")
        self.assertEqual(self.files(sd.make(self.root, "t", ["dbf"])), ["dbf/A.dbf"])
        unlink(self.live / "dbf" / "mem")

    def test_remove(self):
        data = sd.make(self.root, "t", ["dbf"])
        sd.remove(self.root, data)
        self.assertFalse(data.parent.exists())
        self.assertTrue((self.live / "dbf" / "A.dbf").exists())

    def test_remove_refuses(self):
        data = sd.make(self.root, "t", [])
        link(data / "live", self.live)
        with self.assertRaises(sd.Refused):
            sd.remove(self.root, data)
        self.assertTrue((self.live / "dbf" / "A.dbf").exists())
        unlink(data / "live")
        for other in (self.live, self.root, self.root.parent / "ccode.scratch"):
            with self.assertRaises(sd.Refused):
                sd.remove(self.root, other)

    def test_bad_requests(self):
        for name, folders in (("../x", []), ("t", ["../.."]), ("t", ["nope"]), ("t", [""])):
            with self.assertRaises(sd.Refused):
                sd.make(self.root, name, folders)


if __name__ == "__main__":
    unittest.main()
