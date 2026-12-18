# @dottalk.file v1
# subsystem: coordination
# layer: test
# owns: tests for the root front door x64de.ps1 (list, show, run, refuse placeholders, scripts)
# project: project.coordination
# lane:
# owner: member.derald
# status: candidate
# entry: python -m pytest tools/x64de/tests -q
# invoked_by: manual
"""Each test copies x64de.ps1 into a tiny git repo with its own process table
and runs it with pwsh. Skipped when pwsh is not installed."""
from __future__ import annotations

import shutil
import subprocess
from pathlib import Path

import pytest

FRONT = Path(__file__).resolve().parents[3] / "x64de.ps1"
PWSH = shutil.which("pwsh")
pytestmark = pytest.mark.skipif(PWSH is None, reason="pwsh not installed")

HEADER = "PROCESS,STEP,TITLE,WHO,COMMAND,SCRIPT,PROOF,NOTE\n"
HELLO = ("# @dottalk.file v1\n# subsystem: x\n# status: candidate\n# entry: .\\hello.ps1\n"
         "Set-Content -LiteralPath ran.txt -Value ok\n")
FAILS = "# @dottalk.file v1\n# subsystem: x\n# status: experimental\nexit 7\n"
OLD = "# @dottalk.file v1\n# subsystem: x\n# status: retired\nparam()\n"


def make(tmp: Path) -> Path:
    files = {
        "hello.ps1": HELLO,
        "fails.ps1": FAILS,
        "old.ps1": OLD,
        "bare.ps1": "param()\n",
        "coordination/X64DE_PROCESSES.csv": HEADER
        + "land,1,Say hello,anyone,./hello.ps1,hello.ps1,ran.txt says ok,first\n"
        + "land,2,Fill me,anyone,./hello.ps1 -Lane <lane>,hello.ps1,PR URL,\n"
        + "land,3,Fail,anyone,./fails.ps1,fails.ps1,exit 0,\n"
        + "sync,1,Preview,owner,./hello.ps1,hello.ps1,nothing changes,\n",
    }
    for rel, text in files.items():
        p = tmp / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")
    shutil.copy(FRONT, tmp / "x64de.ps1")
    subprocess.run(["git", "init", "-q", str(tmp)], check=True)
    subprocess.run(["git", "-C", str(tmp), "add", "-A"], check=True)
    return tmp


def run(root: Path, *args: str) -> tuple[int, str]:
    p = subprocess.run([PWSH, "-NoProfile", "-File", str(root / "x64de.ps1"), *args],
                       capture_output=True, text=True, cwd=root.parent)
    return p.returncode, p.stdout + p.stderr


def test_no_verb_lists_processes(tmp_path):
    rc, out = run(make(tmp_path))
    assert rc == 0, out
    assert "land          3 steps, starting: Say hello" in out
    assert "sync          1 steps" in out


def test_process_shows_steps_in_order(tmp_path):
    rc, out = run(make(tmp_path), "land")
    assert rc == 0, out
    assert out.index("land 1. Say hello") < out.index("land 2. Fill me") < out.index("land 3. Fail")


def test_step_shows_one_step_without_running(tmp_path):
    root = make(tmp_path)
    rc, out = run(root, "land", "-Step", "1")
    assert rc == 0, out
    assert "proof:   ran.txt says ok" in out and "note:    first" in out
    assert not (root / "ran.txt").exists()


def test_run_executes_from_repo_root(tmp_path):
    root = make(tmp_path)
    rc, out = run(root, "land", "-Step", "1", "-Run")
    assert rc == 0, out
    assert (root / "ran.txt").read_text(encoding="utf-8").strip() == "ok"
    assert "land 1 finished" in out


def test_run_refuses_placeholder(tmp_path):
    root = make(tmp_path)
    rc, out = run(root, "land", "-Step", "2", "-Run")
    assert rc == 3, out
    assert "not run" in out and not (root / "ran.txt").exists()


def test_run_passes_failure_exit_code(tmp_path):
    rc, out = run(make(tmp_path), "land", "-Step", "3", "-Run")
    assert rc == 7, out


def test_bad_verb_step_and_run_without_step(tmp_path):
    root = make(tmp_path)
    assert run(root, "nope")[0] == 1
    assert run(root, "land", "-Step", "9")[0] == 1
    assert run(root, "land", "-Run")[0] == 1


def test_scripts_lists_banner_status(tmp_path):
    rc, out = run(make(tmp_path), "scripts")
    assert rc == 0, out
    assert "(no banner) 1" in out and "retired 1" in out and "candidate 2" in out
    rc, out = run(make(tmp_path / "b"), "scripts", "-Status", "retired")
    assert "old.ps1" in out and "hello.ps1" not in out.split("root scripts:")[0]
