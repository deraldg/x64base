#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: backup
# layer: test
# owns: unit tests of project_files.py, with a repository and a key made for the test
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/backup_tools/test_project_files.py
# invoked_by: tools/checks/pr/Check-VERSIONED-Windows.ps1
"""Everything here is made up: no real repository, key or project file is touched."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import project_files as pf  # noqa: E402


class ProjectFiles(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        self.addCleanup(t.cleanup)
        self.b = Path(t.name).resolve()
        for p in (mock.patch.dict(os.environ, {"X64BASE_BACKUP_HOME": str(self.b / "home")}),
                  mock.patch.object(pf, "PART", 1000)):
            p.start()
            self.addCleanup(p.stop)
        self.url = str(self.b / "remote.git")
        subprocess.run(["git", "init", "-q", "--bare", self.url], check=True)
        self.put("plan.md", "first plan")
        self.put("deep/er/picture.png", os.urandom(5000).hex())
        self.to = self.b / "copy"

    def put(self, name, text):
        p = self.b / "cloud" / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)

    def got(self, name="files/plan.md"):
        return (self.to / name).read_text()

    def send(self, notes=None):
        return pf.send(self.b / "cloud", notes, self.url)

    def branch(self):
        return subprocess.run(["git", "-C", self.url, "log", "-p", "--binary", "--format=%B", pf.BRANCH],
                              capture_output=True, check=True).stdout

    def test_there_and_back(self):
        self.put("web.tar.gz", "package")
        self.put("web.part01", "package")
        self.put("my.token", "secret")
        notes = self.b / "notes"
        notes.mkdir()
        (notes / "rule.md").write_text("a note")
        pf.setup(self.to, self.url)
        self.assertIn("2 files and 1 notes", self.send(notes))
        n, last = pf.fetch(self.url)
        self.assertEqual(n, 1)
        self.assertIsNotNone(last)
        self.assertEqual((self.got(), self.got("notes/rule.md")), ("first plan", "a note"))
        self.assertEqual(self.got("files/deep/er/picture.png"), (self.b / "cloud/deep/er/picture.png").read_text())
        self.assertEqual(sum(p.is_file() for p in self.to.rglob("*")), 3)

    def test_the_branch_shows_no_name_no_text_and_no_key(self):
        pf.setup(self.to, self.url)
        self.send()
        seen = self.branch()
        self.assertIn(b"BEGIN CERTIFICATE", seen)
        for never in (b"plan", b"picture", b"PRIVATE"):
            self.assertNotIn(never, seen)

    def test_only_what_is_new_goes_and_nothing_is_deleted(self):
        pf.setup(self.to, self.url)
        self.send()
        self.assertEqual(self.send(), "nothing new")
        pf.fetch(self.url)
        (self.b / "cloud/deep/er/picture.png").unlink()
        self.put("plan.md", "the second plan")
        self.assertIn("1 files and 0 notes", self.send())
        self.assertEqual(pf.fetch(self.url)[0], 1)
        self.assertEqual(self.got(), "the second plan")
        self.assertTrue((self.to / "files/deep/er/picture.png").is_file())
        self.assertEqual(pf.fetch(self.url)[0], 0)

    def test_a_pack_that_was_changed_on_the_way_is_refused(self):
        pf.setup(self.to, self.url)
        self.send()
        with tempfile.TemporaryDirectory() as t:
            b = pf.Branch(t, self.url)
            part = next(n for n in b.names() if n.endswith("part.001"))
            b.push({part: b.read(part)[:-1] + b"?"}, "damage")
        with self.assertRaisesRegex(pf.PackError, "damaged"):
            pf.fetch(self.url)
        self.assertEqual(list(self.to.iterdir()), [])
        self.assertEqual(pf.load()["done"], [])

    def test_only_the_owner_can_read_the_key(self):
        pf.setup(self.to, self.url)
        key = self.b / "home" / "project_files_key.pem"
        if os.name != "nt":
            self.assertEqual(key.stat().st_mode & 0o777, 0o600)
            return
        said = subprocess.run(["icacls", str(key)], capture_output=True, text=True, check=True).stdout
        self.assertEqual(said.count(":("), 3, said)       # the owner, SYSTEM, Administrators
        self.assertNotIn("(I)", said, "nothing inherited from the folder")

    def test_setup_again_keeps_the_key(self):
        pf.setup(self.to, self.url)
        self.send()
        pf.setup(self.to, self.url)
        self.assertEqual(pf.fetch(self.url)[0], 1)

    def test_nothing_is_sent_without_a_key_or_from_an_empty_folder(self):
        with self.assertRaisesRegex(pf.PackError, "setup"):
            self.send()
        (self.b / "empty").mkdir()
        with self.assertRaisesRegex(pf.PackError, "empty"):
            pf.send(self.b / "empty", None, self.url)


if __name__ == "__main__":
    unittest.main()
