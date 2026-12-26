#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: checks
# layer: test
# owns: tests for the merged-PR check runner (a scratch git repo with real merge commits)
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/checks/test_run_merged_checks.py
# invoked_by: manual, check scripts
"""Builds a scratch repository whose `development` has real "Merge pull request #N"
commits, points origin at itself, and drives run_merged_checks with a fake runner
(no pwsh needed). Covers: baseline replays nothing, a merged check runs once,
two scripts in one merge both run, a merge without a check is skipped, PAUSE,
the lock, and the verdict parser on real summary shapes."""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import run_merged_checks as rmc  # noqa: E402

RL3_SUMMARY = """noise
==== Record-level write locks R3 check summary ====
R3 PR present                    PASS
Two apps, table locks            PASS two clients over one server (48 passed, 0 failed, 0 finding(s))
  ODBC nolmdb                    FAIL (exit 1) exit=1 gate FAIL -- PASS 252, FAIL 3
Full log: D:\\code\\ccode\\dottalkpp\\data\\tmp\\rl3_check.log
"""


def g(repo: Path, *a: str) -> str:
    return subprocess.run(["git", "-C", str(repo), *a], check=True, capture_output=True, text=True).stdout


class Repo:
    def __init__(self, base: Path):
        self.r = base / "repo"
        self.r.mkdir()
        g(self.r, "init", "-q", "-b", "development")
        g(self.r, "config", "user.email", "t@example.invalid")
        g(self.r, "config", "user.name", "t")
        (self.r / "README").write_text("x\n")
        g(self.r, "add", ".")
        g(self.r, "commit", "-q", "-m", "init")
        g(self.r, "remote", "add", "origin", str(self.r))
        self.n = 0

    def merge_pr(self, files: dict[str, str]) -> str:
        self.n += 1
        br = f"claude/lane-{self.n}"
        g(self.r, "checkout", "-q", "-b", br)
        for p, t in files.items():
            (self.r / p).parent.mkdir(parents=True, exist_ok=True)
            (self.r / p).write_text(t)
        g(self.r, "add", ".")
        g(self.r, "commit", "-q", "-m", f"lane {self.n}")
        g(self.r, "checkout", "-q", "development")
        g(self.r, "merge", "-q", "--no-ff", br, "-m", f"Merge pull request #{100 + self.n} from deraldg/{br}")
        g(self.r, "fetch", "-q", "origin", "development")
        return g(self.r, "rev-parse", "HEAD").strip()


def args(**kw):
    base = dict(member=rmc.POSTER, dry_run=False, no_bbs=True, no_fetch=False)
    base.update(kw)
    return argparse.Namespace(**base)


class Tests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        os.environ["X64BASE_CHECKS_STATE"] = str(base / "state")
        self.repo = Repo(base)
        self.ran: list[str] = []

    def tearDown(self):
        os.environ.pop("X64BASE_CHECKS_STATE", None)
        self.tmp.cleanup()

    def runner(self, script: Path):
        self.ran.append(script.name)
        text = script.read_text()
        return (1 if "FAIL" in text else 0), text

    def test_verdicts(self):
        self.assertEqual(rmc.verdict_of(RL3_SUMMARY, 0)[0], "FAIL")
        ok = "==== X check summary ====\nA   PASS\nB   PASS (12 passed, 0 failed)\n"
        v, block = rmc.verdict_of(ok, 0)
        self.assertEqual((v, rmc.counts(block)), ("OK", (2, 0)))
        self.assertEqual(rmc.verdict_of("no summary at all", 1)[0], "FAIL")
        self.assertEqual(rmc.verdict_of("no summary at all", 0)[0], "REVIEW")
        self.assertEqual(rmc.verdict_of("==== s summary ====\nScript stopped  PR 9 is not merged yet\n", 1)[0], "REVIEW")

    def test_zero_fail_count_is_not_a_fail(self):
        # PR 606 (Check-S1PROBE) was graded FAIL on 2026-12-20 by these two lines
        s1 = ("==== Index-assisted selection S1 check summary ====\n"
              "Build (Release)            PASS\n"
              "ODBC regression nolmdb     PASS exit=0 gate PASS -- PASS 258, EXPECTED-RED 3, "
              "KNOWN-GAP 0, GAP-CLOSED 0, FAIL 0, SKIP 0\n"
              "ODBC regression lmdb       PASS exit=0 gate PASS -- PASS 266, FAIL=0, SKIP 0\n"
              "Curated suite              PASS (39/39) 0 FAIL\n")
        v, block = rmc.verdict_of(s1, 0)
        self.assertEqual((v, rmc.counts(block)), ("OK", (4, 0)))
        for real in ("X   FAIL", "X   FAIL 2", "X   FAIL: 1 of 3", "X   PASS 3, FAIL 1", "X FAILED (exit 1)"):
            self.assertEqual(rmc.verdict_of("==== s summary ====\nA PASS\n" + real + "\n", 0)[0], "FAIL", real)

    def test_baseline_then_new_merge_runs_once(self):
        self.repo.merge_pr({"tools/checks/pr/Check-OLD-Windows.ps1": "==== o summary ====\nx PASS\n"})
        r = self.repo.r
        self.assertEqual(rmc.cmd_baseline(r, args()), 0)
        self.assertEqual(rmc.cmd_run(r, args(), runner=self.runner), 0)
        self.assertEqual(self.ran, [], "baseline must not replay old checks")
        self.repo.merge_pr({"tools/checks/pr/Check-NEW-Windows.ps1": "==== n summary ====\nx PASS\n",
                            "tools/checks/pr/Check-TWO-Windows.ps1": "==== t summary ====\ny FAIL\n"})
        self.repo.merge_pr({"docs/other.md": "no check here\n"})
        self.assertEqual(rmc.cmd_run(r, args(), runner=self.runner), 4)
        self.assertEqual(sorted(n.split("_")[0] for n in self.ran), ["Check-NEW-Windows", "Check-TWO-Windows"])
        self.assertEqual(rmc.cmd_run(r, args(), runner=self.runner), 0)
        self.assertEqual(len(self.ran), 2, "a check runs once")
        latest = json.loads((r / "dottalkpp/data/tmp/checks/latest.json").read_text())
        self.assertEqual({x["verdict"] for x in latest}, {"OK", "FAIL"})
        self.assertTrue(all(x["pr"] == 102 for x in latest))

    def test_no_baseline_refuses(self):
        self.assertEqual(rmc.cmd_run(self.repo.r, args(), runner=self.runner), 2)

    def test_pause_and_lock(self):
        r = self.repo.r
        rmc.cmd_baseline(r, args())
        self.repo.merge_pr({"tools/checks/pr/Check-P-Windows.ps1": "==== p summary ====\nx PASS\n"})
        sd = rmc.state_dir()
        (sd / "PAUSE").write_text("")
        self.assertEqual(rmc.cmd_run(r, args(), runner=self.runner), 0)
        self.assertEqual(self.ran, [])
        (sd / "PAUSE").unlink()
        (sd / "run.lock").write_text("123")
        self.assertEqual(rmc.cmd_run(r, args(), runner=self.runner), 0)
        self.assertEqual(self.ran, [])
        (sd / "run.lock").unlink()
        rmc.cmd_run(r, args(), runner=self.runner)
        self.assertEqual(len(self.ran), 1)
        self.assertFalse((sd / "run.lock").exists())

    def test_only_pr_folder_scripts(self):
        r = self.repo.r
        rmc.cmd_baseline(r, args())
        self.repo.merge_pr({"tmp/Check-X-Windows.ps1": "x", "tools/checks/run_me.ps1": "x",
                            "tools/checks/pr/notacheck.ps1": "x"})
        rmc.cmd_run(r, args(), runner=self.runner)
        self.assertEqual(self.ran, [])

    def test_dry_run_runs_nothing(self):
        r = self.repo.r
        rmc.cmd_baseline(r, args())
        self.repo.merge_pr({"tools/checks/pr/Check-D-Windows.ps1": "==== d summary ====\nx PASS\n"})
        rmc.cmd_run(r, args(dry_run=True), runner=self.runner)
        self.assertEqual(self.ran, [])
        rmc.cmd_run(r, args(), runner=self.runner)
        self.assertEqual(len(self.ran), 1)

    def test_only_the_newest_copy_of_a_script_runs(self):
        r = self.repo.r
        rmc.cmd_baseline(r, args())
        w = "tools/checks/pr/Check-W-Windows.ps1"
        self.repo.merge_pr({w: "broken, FAIL\n"})
        self.repo.merge_pr({"tools/checks/pr/Check-V-Windows.ps1": "==== v summary ====\nx PASS\n"})
        self.repo.merge_pr({w: "==== w summary ====\nx PASS\n"})
        self.assertEqual(rmc.cmd_run(r, args(), runner=self.runner), 0)
        self.assertEqual([n.split("_")[0] for n in self.ran], ["Check-V-Windows", "Check-W-Windows"])
        self.assertEqual(rmc.cmd_run(r, args(), runner=self.runner), 0)
        self.assertEqual(len(self.ran), 2, "the replaced copy is marked seen")

    def test_a_check_that_hangs_is_stopped_with_its_children(self):
        # The child holds the output open after its parent is gone, as node did.
        out, pid = Path(self.tmp.name) / "hang.log", Path(self.tmp.name) / "pid"
        child = f"import os,time; open({str(pid)!r},'w').write(str(os.getpid())); time.sleep(60)"
        parent = f"import subprocess,sys; print('started',flush=True); subprocess.run([sys.executable,'-c',{child!r}])"
        t = time.time()
        code, text = rmc.run_script([sys.executable, "-c", parent], Path(self.tmp.name), out, 3)
        self.assertLess(time.time() - t, 30)
        self.assertEqual((code, rmc.verdict_of(text, code)[0]), (124, "FAIL"))
        self.assertIn("started", text)
        if os.name != "nt":
            with self.assertRaises(ProcessLookupError):
                for _ in range(50):
                    os.kill(int(pid.read_text()), 0)
                    time.sleep(0.1)

    def test_a_check_that_reads_its_input_gets_none(self):
        out = Path(self.tmp.name) / "in.log"
        code, text = rmc.run_script([sys.executable, "-c", "import sys; print(repr(sys.stdin.read()))"],
                                    Path(self.tmp.name), out, 20)
        self.assertEqual((code, text.strip()), (0, "''"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
