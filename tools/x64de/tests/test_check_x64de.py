# @dottalk.file v1
# subsystem: coordination
# layer: test
# owns: tests for tools/x64de/check_x64de.py (root script banners, process table)
# project: project.coordination
# lane:
# owner: member.derald
# status: candidate
# entry: python -m pytest tools/x64de/tests -q
# invoked_by: manual
"""Each test builds a tiny git repo and runs the check against it."""
from __future__ import annotations

import subprocess
import sys
from pathlib import Path

CHECK = Path(__file__).resolve().parents[1] / "check_x64de.py"
HEADER = "PROCESS,STEP,TITLE,WHO,COMMAND,SCRIPT,PROOF,NOTE\n"
GOOD = "# @dottalk.file v1\n# subsystem: x\n# status: candidate\n# entry: .\\a.ps1\nparam()\n"
RETIRED = "# @dottalk.file v1\n# subsystem: x\n# status: retired\nWrite-Host hi\n"


def make(tmp: Path, files: dict[str, str]) -> Path:
    for rel, text in files.items():
        p = tmp / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")
    subprocess.run(["git", "init", "-q", str(tmp)], check=True)
    subprocess.run(["git", "-C", str(tmp), "add", "-A"], check=True)
    return tmp


def run(root: Path) -> tuple[int, str]:
    p = subprocess.run([sys.executable, str(CHECK), "--root", str(root)],
                       capture_output=True, text=True)
    return p.returncode, p.stdout


def table(*rows: str) -> str:
    return HEADER + "".join(r + "\n" for r in rows)


def test_clean_repo_passes(tmp_path):
    root = make(tmp_path, {
        "a.ps1": GOOD,
        "#requires.ps1": "#Requires -Version 5.1\n" + GOOD,
        "coordination/X64DE_PROCESSES.csv": table(
            "land,1,Pick,anyone,.\\a.ps1,a.ps1,prints one item,",
            "land,2,Land,anyone,run it,,PR URL,"),
    })
    rc, out = run(root)
    assert rc == 0, out
    assert "root scripts 2 bannered 2" in out


def test_unbannered_root_script_fails(tmp_path):
    root = make(tmp_path, {"a.ps1": GOOD, "b.ps1": "param()\n",
                           "coordination/X64DE_PROCESSES.csv": table()})
    rc, out = run(root)
    assert rc == 1
    assert "without @dottalk.file banner: b.ps1" in out


def test_subfolder_scripts_are_not_root_scripts(tmp_path):
    root = make(tmp_path, {"a.ps1": GOOD, "tools/x.ps1": "param()\n",
                           "coordination/X64DE_PROCESSES.csv": table()})
    rc, out = run(root)
    assert rc == 0, out


def test_step_gap_and_empty_column_fail(tmp_path):
    root = make(tmp_path, {"a.ps1": GOOD, "coordination/X64DE_PROCESSES.csv": table(
        "sync,1,Preview,owner,.\\a.ps1,a.ps1,lists,",
        "sync,3,Sync,owner,,a.ps1,HEAD ok,")})
    rc, out = run(root)
    assert rc == 1
    assert "COMMAND is empty" in out
    assert "not 1..2" in out


def test_retired_or_untracked_script_fails(tmp_path):
    root = make(tmp_path, {"a.ps1": GOOD, "old.ps1": RETIRED,
                           "coordination/X64DE_PROCESSES.csv": table(
                               "build,1,Old,anyone,.\\old.ps1,old.ps1,ok,",
                               "build,2,Gone,anyone,.\\gone.ps1,gone.ps1,ok,")})
    rc, out = run(root)
    assert rc == 1
    assert "old.ps1 is retired" in out
    assert "gone.ps1 is not a tracked file" in out


def test_missing_process_table_fails(tmp_path):
    root = make(tmp_path, {"a.ps1": GOOD})
    rc, out = run(root)
    assert rc == 1
    assert "process table missing" in out
