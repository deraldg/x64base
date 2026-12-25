#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: test
# owns: offline tests for Assert-CommittedOnly in tools/git/Assert-GitReady.ps1: a commit that holds an unnamed path stops the landing
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python tools/git/test_committed_only.py
# invoked_by: by hand
"""Offline tests for Assert-CommittedOnly: a throwaway git repository, no
GitHub, no conch. Skipped when pwsh is not installed.

    python tools/git/test_committed_only.py
"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent / "Assert-GitReady.ps1"
PWSH = shutil.which("pwsh")


@unittest.skipIf(PWSH is None, "pwsh not installed")
class CommittedOnlyTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.repo = Path(self._tmp.name)
        # Called from a git hook, GIT_DIR and friends would point at the real repository.
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
        self.git("init", "-q")
        self.git("config", "user.name", "test")
        self.git("config", "user.email", "test@example.invalid")
        self.git("config", "core.autocrlf", "false")
        self.since = self.commit({"old.txt": "old\n" * 20, "gone.txt": "gone\n"})

    def git(self, *args):
        return subprocess.run(["git", "-C", str(self.repo), *args], check=True, env=self.env,
                              capture_output=True, text=True, encoding="utf-8").stdout.strip()

    def commit(self, files):
        for name, text in files.items():
            path = self.repo / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "test")
        return self.git("rev-parse", "HEAD")

    def check(self, *allowed, since=None, extra=""):
        listed = ",".join("'%s'" % a for a in allowed)
        cmd = (f"[Console]::OutputEncoding = [Text.Encoding]::UTF8; $PSStyle.OutputRendering = 'PlainText'; "
               f". '{TOOLS}'; try {{ Assert-CommittedOnly -Repo '{self.repo}' -Since {since or self.since} "
               f"-Allowed @({listed}) {extra} }} catch {{ [Console]::Out.WriteLine($_.Exception.Message); exit 1 }}")
        run = subprocess.run([PWSH, "-NoProfile", "-Command", cmd], env=self.env, cwd=self.repo,
                             capture_output=True, text=True, encoding="utf-8")
        self.assertEqual(run.stderr, "")
        return run.returncode, run.stdout

    def test_named_files_pass(self):
        self.commit({"docs/mine.md": "x\n"})
        self.assertEqual(self.check("docs/mine.md")[0], 0)
        self.assertEqual(self.check("docs\\mine.md")[0], 0)

    def test_unnamed_file_stops_and_is_named(self):
        head = self.commit({"docs/mine.md": "x\n", "docs/late.md": "y\n"})
        code, out = self.check("docs/mine.md")
        self.assertEqual(code, 1)
        self.assertIn("  docs/late.md\n", out.replace("\r\n", "\n"))
        self.assertIn(f"reset --soft {self.since}", out)
        self.assertNotIn("  docs/mine.md", out)
        self.assertEqual(self.git("rev-parse", "HEAD"), head)

    def test_unchanged_named_file_is_not_an_error(self):
        self.commit({"mine.md": "x\n"})
        self.assertEqual(self.check("mine.md", "old.txt")[0], 0)

    def test_delete_must_be_named(self):
        self.git("rm", "-q", "gone.txt")
        self.commit({"mine.md": "x\n"})
        self.assertEqual(self.check("mine.md", "gone.txt")[0], 0)
        self.assertEqual(self.check("mine.md")[0], 1)

    def test_both_sides_of_a_rename_count(self):
        self.git("mv", "old.txt", "new.txt")
        self.commit({})
        self.assertEqual(self.check("new.txt")[0], 1)
        self.assertEqual(self.check("new.txt", "old.txt")[0], 0)

    def test_every_commit_since_is_read(self):
        self.commit({"late.md": "y\n"})
        self.commit({"mine.md": "x\n"})
        self.assertEqual(self.check("mine.md")[0], 1)
        self.assertEqual(self.check("mine.md", since="HEAD~1")[0], 0)

    def test_whole_lane_advice_does_not_reset(self):
        self.commit({"late.md": "y\n"})
        code, out = self.check("mine.md", extra="-WholeLane")
        self.assertEqual(code, 1)
        self.assertIn("  late.md", out)
        self.assertNotIn("reset --soft", out)

    def test_non_ascii_name(self):
        name = "caf\u00e9.md"
        self.commit({name: "x\n"})
        self.assertEqual(self.check(name)[0], 0)
        code, out = self.check("mine.md")
        self.assertEqual(code, 1)
        self.assertIn(name, out)


if __name__ == "__main__":
    unittest.main()
