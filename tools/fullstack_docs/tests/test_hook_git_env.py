#!/usr/bin/env python3
"""The suite must not act on the real repository when a commit hook runs it (2026-12-16).

A pre-commit hook in a linked worktree exports GIT_DIR=<main>/.git/worktrees/<wt>
and GIT_INDEX_FILE. A test that made a scratch repository with `git -C <tmp> init`
then re-initialised the main repository instead: core.bare became true and every
script in the main checkout stopped with "not a git work tree" (Grimwood,
D:\\code\\ccode, 2026-12-16). These tests rebuild that exact situation in a temp
directory: one shows the hazard is real, the other that scrub_hook_git_env()
removes it.
Run: python -m unittest tools/fullstack_docs/tests/test_hook_git_env.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import run_fullstack_tests as rft  # noqa: E402

ID = ["-c", "user.email=t@t", "-c", "user.name=t"]


def git(env: dict, *args: str) -> subprocess.CompletedProcess:
    return subprocess.run(["git", *ID, *args], env=env, capture_output=True, text=True)


class HookGitEnv(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        t = Path(self._tmp.name)
        self.main, self.wt, self.scratch = t / "main", t / "wt", t / "scratch"
        clean = dict(os.environ)
        rft.scrub_hook_git_env(clean)
        self.clean = clean
        for args in (["init", "-q", str(self.main)],
                     ["-C", str(self.main), "commit", "-q", "--allow-empty", "-m", "base"],
                     ["-C", str(self.main), "worktree", "add", "-q", str(self.wt)]):
            r = git(clean, *args)
            self.assertEqual(r.returncode, 0, r.stderr)
        gitdir = git(clean, "-C", str(self.wt), "rev-parse", "--absolute-git-dir").stdout.strip()
        # What git exports to a pre-commit hook in that worktree.
        self.hook = dict(clean, GIT_DIR=gitdir, GIT_INDEX_FILE=os.path.join(gitdir, "index"))

    def tearDown(self):
        self._tmp.cleanup()

    def main_is_bare(self) -> bool:
        r = git(self.clean, "-C", str(self.main), "config", "--get", "core.bare")
        return r.stdout.strip() == "true"

    def test_inherited_hook_env_reinitialises_the_real_repo(self):
        self.assertFalse(self.main_is_bare())
        git(self.hook, "init", "-q", str(self.scratch))
        self.assertTrue(self.main_is_bare(),
                        "hazard not reproduced: git no longer follows GIT_DIR here")

    def test_scrubbed_env_leaves_the_real_repo_alone(self):
        env = dict(self.hook)
        removed = rft.scrub_hook_git_env(env)
        self.assertEqual(sorted(removed), ["GIT_DIR", "GIT_INDEX_FILE"])
        r = git(env, "init", "-q", str(self.scratch))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse(self.main_is_bare())
        self.assertTrue((self.scratch / ".git").is_dir())


if __name__ == "__main__":
    unittest.main()
