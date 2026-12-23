#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: the gate table in a lane pull request body: runs prepush_gate.py over the lane's commits and prints the result as Markdown
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python tools/git/pr_gate_table.py --base origin/development
# invoked_by: tools/git/New-LanePR.ps1, or by hand in a lane worktree
"""
Print the gate table for a lane pull request (branch-and-PR workflow, owner
ruling 2026-12-10; docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md).

It runs `tools/staging/prepush_gate.py --range <base>..HEAD` in the current
worktree, keeps the full output, and turns it into a Markdown table: one row
per gate section the gate printed, with PASS, BLOCKED, WARN or ADVISORY and the
first line that says why. The engine pin (HEAD, its date and subject) and the
gate's own exit code head the table. Rows the gate cannot produce -- the MSVC
build, REGRESSION CURATED SUITE, a WSL build -- are added with --row, so the
table never claims a run that did not happen.

It changes nothing: no git write, no network. Exit code is the gate's own, so a
caller can refuse to open a PR on a red gate.

  python tools/git/pr_gate_table.py --base origin/development
  python tools/git/pr_gate_table.py --base origin/development \
      --row "Build (MSVC pro-md)|PASS|cmake --build ... 0 errors|0"
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

SECTION = re.compile(r"^=== (.+?) ===\s*$")
VERDICT = re.compile(r"^\s*(?:prepush-gate:\s*)?(BLOCKED|WARN|ADVISORY|FAIL)\b\s*[-(]*\s*(.*)$")
RANK = {"PASS": 0, "ADVISORY": 1, "WARN": 2, "BLOCKED": 3, "FAIL": 3}


def git(root: Path, *args: str) -> str:
    out = subprocess.run(["git", "-C", str(root), *args],
                         capture_output=True, text=True)
    if out.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed: {out.stderr.strip()}")
    return out.stdout.strip()


def cell(text: str, limit: int = 140) -> str:
    text = " ".join(text.split()).replace("|", "\\|")
    return text if len(text) <= limit else text[: limit - 3] + "..."


def parse_sections(output: str) -> list[tuple[str, str, str]]:
    """[(section, verdict, first reason)] in the order the gate printed them."""
    rows: list[tuple[str, str, str]] = []
    name, verdict, why = "path inspection", "PASS", ""
    for line in output.splitlines():
        m = SECTION.match(line)
        if m:
            rows.append((name, verdict, why))
            name, verdict, why = m.group(1), "PASS", ""
            continue
        v = VERDICT.match(line)
        if v and RANK[v.group(1)] > RANK[verdict]:
            verdict, why = v.group(1), v.group(2)
        elif not why and line.strip().startswith("prepush-gate:"):
            why = line.strip()
    rows.append((name, verdict, why))
    return rows


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--base", default="origin/development",
                    help="ref the lane was cut from (default origin/development)")
    ap.add_argument("--row", action="append", default=[],
                    help='extra row "Gate|Result|Key output|Exit" (repeatable)')
    ap.add_argument("--log", help="also write the gate's full output to this file")
    args = ap.parse_args(argv)

    root = Path(git(Path.cwd(), "rev-parse", "--show-toplevel"))
    head = git(root, "log", "-1", "--format=%h|%cs|%s")
    short, date, subject = head.split("|", 2)
    branch = git(root, "branch", "--show-current")
    base_sha = git(root, "rev-parse", "--short", args.base)
    count = git(root, "rev-list", "--count", f"{args.base}..HEAD")

    gate = root / "tools" / "staging" / "prepush_gate.py"
    # One stream, unbuffered: the gate prints its reasons on stderr. Appended
    # after stdout they all landed under the last section, so a mass-change stop
    # was reported as "AIF-082 portal gates FAIL" with no reason (2026-12-22).
    proc = subprocess.run([sys.executable, "-u", str(gate), "--range", f"{args.base}..HEAD"],
                          cwd=str(root), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    output = proc.stdout or ""
    if args.log:
        Path(args.log).write_text(output, encoding="utf-8")

    overall = "PASS" if proc.returncode == 0 else "FAIL"
    print(f"Lane branch `{branch}` at **{short}** ({date}, \"{cell(subject, 80)}\"), "
          f"{count} commit(s) on top of `{args.base}` @ {base_sha}.")
    print()
    print("| Gate | Result | Key output | Exit |")
    print("| --- | --- | --- | --- |")
    print(f"| prepush_gate.py --range {args.base}..HEAD | {overall} | "
          f"overall | {proc.returncode} |")
    for name, verdict, why in parse_sections(output):
        print(f"| {cell(name, 60)} | {verdict} | {cell(why) or '-'} | - |")
    for extra in args.row:
        parts = [p.strip() for p in extra.split("|")]
        parts += ["-"] * (4 - len(parts))
        print("| " + " | ".join(cell(p) for p in parts[:4]) + " |")
    print()
    print("Rows not listed were not run. The MSVC build and REGRESSION CURATED SUITE "
          "appear only when the lane ran them.")
    return proc.returncode


if __name__ == "__main__":
    raise SystemExit(main())
