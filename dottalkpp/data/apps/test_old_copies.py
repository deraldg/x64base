#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: tests of what happens to an app's older set-aside copies, on made-up folders
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: python dottalkpp/data/apps/test_old_copies.py
# invoked_by: tools/checks/pr/Check-OLDCOPIES-Windows.ps1
"""Tests of Clear-OldCopyIndexes.ps1 and clear_old_copy_indexes.sh, in a temporary folder."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
PWSH = shutil.which("pwsh") or ("/opt/pwsh/pwsh" if Path("/opt/pwsh/pwsh").exists() else None)


def files(root: Path) -> dict:
    return {p.relative_to(root).as_posix(): p.read_bytes() for p in root.rglob("*") if p.is_file()}


class Rules:
    """What both scripts must do."""

    def setUp(self):
        self._t = tempfile.TemporaryDirectory()
        self.app = Path(self._t.name).resolve() / "an app [1]"      # a space and brackets, as in a real path
        self.app.mkdir()

    def tearDown(self):
        self._t.cleanup()

    def copy(self, name):
        c = self.app / name
        for f in ("dbf/T.dbf", "dbf/T.cdx", "schemas/S.dbf", "tables.stamp", "T.kix/K/stamp.txt", "T.kix/K/data.mdb",
                  "T.cdx.d/data.mdb", "T.cdx.d/lock.mdb", "U.cdx.d/data.mdb"):
            p = c / f
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(f"{name} {f}".encode() * 9)
        return c

    def test_only_the_newest_old_copy_keeps_its_indexes(self):
        old = [self.copy(f"data.old-{d}") for d in ("20261228-142135", "20261228-145701", "20261231-220639")]
        now, other = self.copy("data"), self.copy("data.old-mine")
        before = {c: files(c) for c in (*old, now, other)}
        said = self.run_it()
        for c in (old[2], now, other):
            self.assertEqual(files(c), before[c])
        for c in old[:2]:
            self.assertEqual(files(c), {k: v for k, v in before[c].items() if ".cdx.d/" not in k})
            self.assertFalse(list(c.glob("*.cdx.d")))
            self.assertIn(c.name, said)
        self.assertEqual(self.run_it().strip(), "")                 # nothing left to do

    def test_one_old_copy_or_none_is_left_alone(self):
        self.assertEqual(self.run_it().strip(), "")
        c = self.copy("data.old-20261228-142135")
        before = files(c)
        self.assertEqual(self.run_it().strip(), "")
        self.assertEqual(files(c), before)

    def test_an_index_folder_with_something_else_in_it_stays(self):
        c = self.copy("data.old-20261228-142135")
        self.copy("data.old-20261231-220639")
        (c / "T.cdx.d" / "notes.txt").write_text("mine")
        (c / "U.cdx.d" / "deeper").mkdir()
        before = files(c)
        self.run_it()
        self.assertEqual(files(c), before)

    def test_links_are_not_followed(self):
        outside = Path(self._t.name).resolve() / "live"
        (outside / "T.cdx.d").mkdir(parents=True)
        (outside / "T.cdx.d" / "data.mdb").write_bytes(b"live")
        c = self.copy("data.old-20261228-142135")
        self.copy("data.old-20261231-220639")
        links = [c / "V.cdx.d", self.app / "data.old-20261201-000000"]
        targets = [outside / "T.cdx.d", outside]
        for path, target in zip(links, targets):
            if os.name == "nt":
                subprocess.run(["cmd", "/c", "mklink", "/J", str(path), str(target)], check=True, capture_output=True)  # live-link-ok: made-up folders
            else:
                path.symlink_to(target, target_is_directory=True)  # live-link-ok: made-up folders
        try:
            self.run_it()
            self.assertEqual(files(outside), {"T.cdx.d/data.mdb": b"live"})
            self.assertTrue(all(p.exists() for p in links))
        finally:
            for p in links:
                os.rmdir(p) if os.name == "nt" else p.unlink()


@unittest.skipUnless(PWSH, "PowerShell 7 is not here")
class PowerShell(Rules, unittest.TestCase):
    def run_it(self):
        r = subprocess.run([PWSH, "-NoProfile", "-File", str(HERE / "Clear-OldCopyIndexes.ps1"), "-AppDir", str(self.app)],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r.stdout

    @unittest.skipUnless(os.name == "nt", "only Windows refuses to delete an open file")
    def test_an_index_in_use_is_a_warning(self):
        c = self.copy("data.old-20261228-142135")
        self.copy("data.old-20261231-220639")
        with open(c / "T.cdx.d" / "data.mdb", "rb"):
            self.run_it()
        self.assertTrue((c / "T.cdx.d" / "data.mdb").exists())
        self.assertFalse((c / "U.cdx.d").exists())


@unittest.skipIf(os.name == "nt", "the Linux launcher")
class Bash(Rules, unittest.TestCase):
    def run_it(self):
        r = subprocess.run(["bash", str(HERE / "clear_old_copy_indexes.sh"), str(self.app)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r.stdout


if __name__ == "__main__":
    unittest.main()
