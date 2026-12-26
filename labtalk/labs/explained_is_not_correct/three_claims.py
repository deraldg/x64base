#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: labtalk
# layer: lab
# owns: three readings with an explanation each, and a second measurement that tests the explanation
# project: project.labtalk.campus
# owner: member.derald
# status: candidate
# entry: python labtalk/labs/explained_is_not_correct/three_claims.py
# invoked_by: labtalk/lessons/career/explained_is_not_correct_v0.md
"""Three claims for the lesson "Explained Is Not Correct".

    python three_claims.py            what was measured, and the explanation somebody gave for it
    python three_claims.py --check    the same, then a second measurement that tests the explanation

Every reading is real: the program makes a small git repository in a temporary folder, runs git
there, prints what git printed, and removes the folder. It changes nothing else. Needs git.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

PAGE = """<script>
if (matchMedia('(prefers-color-scheme: dark)').matches) { note('dark') }
</script>
<style>
:root { color-scheme: light }
.night { color-scheme: dark }
</style>
"""


def git(repo: Path, *args: str) -> tuple[int, str]:
    env = dict(os.environ, GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1")
    r = subprocess.run(["git", "-C", str(repo), *args], capture_output=True, text=True, env=env)
    return r.returncode, r.stdout.rstrip()


def make_repo(repo: Path) -> None:
    def need(*args: str) -> None:
        rc, _ = git(repo, *args)
        if rc:
            raise RuntimeError(f"git {' '.join(args)} failed")
    need("init", "-q")
    need("config", "status.showUntrackedFiles", "no")
    (repo / "page.html").write_text(PAGE, encoding="ascii", newline="\n")
    (repo / ".gitignore").write_text("*.log\n", encoding="ascii", newline="\n")
    need("add", "page.html", ".gitignore")
    need("-c", "user.name=lab", "-c", "user.email=lab@example.invalid", "commit", "-q", "-m", "start")
    (repo / "report.txt").write_text("new work\n", encoding="ascii", newline="\n")
    (repo / "run.log").write_text("started\n", encoding="ascii", newline="\n")


def style_part(repo: Path) -> str:
    """Only the lines between <style> and </style>, which are the ones that set a color scheme."""
    lines = (repo / "page.html").read_text(encoding="ascii").splitlines()
    first, last = lines.index("<style>"), lines.index("</style>")
    return "\n".join(f"{n}:{line}" for n, line in enumerate(lines, 1) if first < n - 1 < last)


def claims(repo: Path) -> list[dict]:
    """Each claim: how it was measured, the explanation, the second measurement, and whether it held."""
    status = git(repo, "status", "--porcelain")[1]
    status_all = git(repo, "status", "--porcelain", "-uall")[1]
    grep = git(repo, "grep", "-n", "color-scheme: ", "--", "page.html")[1]
    style = style_part(repo)
    tracked = git(repo, "ls-files", "run.log")[1]
    rc, rule = git(repo, "check-ignore", "-v", "run.log")
    return [
        {"command": "git status --porcelain", "reading": status,
         "says": "Git lists every change, and it lists none. So nobody has added a file here.",
         "second": "git status --porcelain -uall", "answer": status_all, "held": status_all == ""},
        {"command": "git grep -n \"color-scheme: \" -- page.html", "reading": grep,
         "says": "Dark is on line 2 and light is on line 5. Styles apply in order, so the page sets dark first.",
         "second": "read only the lines between <style> and </style>", "answer": style,
         "held": "dark" in style.splitlines()[0]},
        {"command": "git ls-files run.log", "reading": tracked,
         "says": "Git does not know run.log. An ignore rule in .gitignore keeps log files out.",
         "second": "git check-ignore -v run.log", "answer": rule, "held": rc == 0},
    ]


def show(text: str) -> str:
    return "\n".join("    " + line for line in text.splitlines()) or "    (nothing)"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", action="store_true", help="also run the second measurement")
    a = ap.parse_args(argv)
    try:
        with tempfile.TemporaryDirectory() as t:
            repo = Path(t)
            make_repo(repo)
            rows = claims(repo)
    except (OSError, RuntimeError) as e:
        print(f"three_claims: {e}. Is git installed?")
        return 2
    for n, c in enumerate(rows, 1):
        print(f"Claim {n}\n  Measured: {c['command']}\n{show(c['reading'])}\n  Explained: {c['says']}")
        if a.check:
            print(f"  Second measurement: {c['second']}\n{show(c['answer'])}")
            print(f"  The explanation {'held' if c['held'] else 'did NOT hold'}.")
        print()
    if not a.check:
        print("For each claim, write down how sure you are that the explanation is right, from 0 to 100.")
        print("Then run this again with --check.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
