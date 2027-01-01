"""Tests for build_contract_inventory_report.py against a throwaway git repo.

The window must come from COMMITS, not file times: the first test commits one
command file, then rewrites another without committing it, and asserts only the
committed one is reported. That is the defect the September page named in its
own footer, pinned so it cannot come back.
"""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
GEN = REPO / "tools" / "reports" / "build_contract_inventory_report.py"

HEADER = """// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: {owns}
// project: project.x64base.runtime
// lane: {lane}
// owner: member.derald
// status: supported
"""

CONTRACT = """
// @dottalk.usage v1
// owner: DOT|{cmd}
// command: {cmd}
// category: data
// status: supported
// summary:
//   Do the {cmd} thing.
// effect: execute
// mutates: table-data
// usage:
//   {cmd}
//   {cmd} ALL
{examples}// @dottalk.end
"""


def _write(root: Path, name: str, cmd: str, *, examples: bool, lane: str = "",
           owns: str = "") -> None:
    ex = f"// examples:\n//   {cmd} ALL\n" if examples else ""
    (root / "src" / "cli" / name).write_text(
        HEADER.format(owns=owns, lane=lane) + CONTRACT.format(cmd=cmd, examples=ex)
        + "\nint x;\n", encoding="utf-8")


SEED_DATE = "2020-01-15T12:00:00"


def _git(root: Path, *args: str) -> None:
    # Every commit is dated 2020, so "in the window" is decided by the window
    # argument alone and never by when the test happens to run.
    env = dict(os.environ, GIT_AUTHOR_DATE=SEED_DATE, GIT_COMMITTER_DATE=SEED_DATE)
    subprocess.run(["git", "-C", str(root), "-c", "user.name=t", "-c", "user.email=t@t",
                    *args], check=True, capture_output=True, env=env)


@unittest.skipUnless(shutil.which("git"), "git not available")
class ContractInventoryReportTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        base = Path(self._tmp.name)
        self.root, self.out = base / "tree", base / "out"
        (self.root / "src" / "cli").mkdir(parents=True)
        _git(self.root, "init", "-q")
        _write(self.root, "cmd_alpha.cpp", "ALPHA", examples=True, lane="AIF-001",
               owns="alpha")
        _write(self.root, "cmd_beta.cpp", "BETA", examples=False)
        (self.root / "src" / "cli" / "cmd_gamma.cpp").write_text("int g;\n", encoding="utf-8")
        _git(self.root, "add", "-A")
        _git(self.root, "commit", "-q", "-m", "seed")
        # A write that is NOT a commit: mtime moves, git log does not.
        _write(self.root, "cmd_beta.cpp", "BETA", examples=False, lane="x")

    def tearDown(self):
        self._tmp.cleanup()

    def _run(self, *args):
        r = subprocess.run([sys.executable, str(GEN), "--root", str(self.root),
                            "--out", str(self.out), "--daily-dir",
                            str(self.out / "daily"), *args],
                           capture_output=True, text=True, encoding="utf-8", timeout=120)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout, (self.out / "CONTRACT_INVENTORY_REPORT.html").read_text(
            encoding="utf-8")

    def test_window_and_gaps(self):
        out, page = self._run("--since", "2019-12-01")
        self.assertIn("(2 contract(s) in window, 3 file(s), 1 no example", out)
        self.assertIn("ALPHA", page)
        self.assertIn("ALPHA ALL", page)                     # example verbatim
        self.assertIn("No worked example in the contract", page)  # BETA
        self.assertIn("src/cli/cmd_gamma.cpp", page)          # no contract at all
        self.assertIn("empty lane:", page)                    # committed BETA header
        self.assertIn("RESTRICTED -- DO NOT PUBLISH", page)

    def test_uncommitted_write_is_not_in_window(self):
        # cmd_beta.cpp was rewritten moments ago (fresh mtime) but its last
        # COMMIT is 2020. A window opening in 2021 must therefore report nothing.
        out, _ = self._run("--since", "2021-01-01")
        self.assertIn("(0 contract(s) in window, 0 file(s)", out)

    def test_shareable_page(self):
        share = self.out / "share.html"
        self._run("--since", "2019-12-01", "--artifact", str(share))
        page = share.read_text(encoding="utf-8")
        self.assertTrue(page.startswith("<title>Command Contract Inventory</title>"))
        self.assertNotIn("<html", page.lower())          # the artifact host wraps it
        self.assertIn('data-kind="contract" data-ex="n"', page)   # BETA, no example
        self.assertIn("ALPHA ALL", page)
        self.assertIn("git log --since", page)
        self.assertNotIn("D:\\", page)                   # no local absolute paths

    def test_daily_records_one_row(self):
        self._run("--since", "2019-12-01", "--daily")
        self._run("--since", "2019-12-01", "--daily")
        hist = (self.out / "daily" / "contract_inventory_history.jsonl").read_text(
            encoding="utf-8").strip().splitlines()
        self.assertEqual(len(hist), 1)


if __name__ == "__main__":
    unittest.main()
