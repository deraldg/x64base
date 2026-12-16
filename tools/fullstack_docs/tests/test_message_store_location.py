#!/usr/bin/env python3
"""Where message_inventory.py finds the message store (2026-12-10).

A fresh lane worktree has no dottalkpp/data/messaging/*.dbf (local, untracked
state), and the pre-commit literal check died there with a FileNotFoundError
traceback. find_store() now uses this tree's store, else the main checkout's,
else reports the store as missing; it never guesses.
Run: python -m unittest tools/fullstack_docs/tests/test_message_store_location.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "fullstack_docs"))
import message_inventory as mi  # noqa: E402
import run_fullstack_tests as rft  # noqa: E402


def git(cwd: Path, *args: str) -> None:
    # A clean environment: under a pre-commit hook GIT_DIR/GIT_INDEX_FILE point at
    # the real repository, and `git -C <tmp> init/commit` would act on THAT
    # (2026-12-16: core.bare=true on Grimwood and a stray commit "x" on a lane).
    env = dict(os.environ)
    rft.scrub_hook_git_env(env)
    subprocess.run(["git", "-C", str(cwd), "-c", "user.email=t@t", "-c", "user.name=t", *args],
                   check=True, capture_output=True, env=env)


def make_store(root: Path) -> Path:
    d = root / mi.STORE_DIR
    d.mkdir(parents=True)
    (d / "SYSTEM_MESSAGES.dbf").write_bytes(b"")
    return d


class StoreLocation(unittest.TestCase):
    def test_own_store_wins(self):
        with tempfile.TemporaryDirectory() as t:
            d = make_store(Path(t))
            self.assertEqual(mi.find_store(Path(t)), d)

    def test_no_store_anywhere_is_none_and_read_raises(self):
        with tempfile.TemporaryDirectory() as t:
            self.assertIsNone(mi.find_store(Path(t)))
            with self.assertRaises(mi.StoreMissing):
                mi.read_store(Path(t))

    def test_worktree_falls_back_to_main_checkout(self):
        with tempfile.TemporaryDirectory() as t:
            main, wt = Path(t) / "main", Path(t) / "wt"
            main.mkdir()
            git(main, "init", "-q")
            (main / "README").write_text("x")
            git(main, "add", "README")
            git(main, "commit", "-qm", "x", "--no-verify")
            store = make_store(main)                    # untracked, like the real one
            git(main, "worktree", "add", "-q", str(wt))
            self.assertFalse((wt / mi.STORE_DIR).exists())
            self.assertEqual(mi.find_store(wt).resolve(), store.resolve())


if __name__ == "__main__":
    unittest.main()
