#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: gate
# owns: x64de step 1 check: every tracked root *.ps1 carries an @dottalk.file banner with a
#       status, and every step in coordination/X64DE_PROCESSES.csv is complete and names a
#       tracked, non-retired script
# project: project.coordination
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/x64de/check_x64de.py [--root <repo>] [--list]
# invoked_by: tools/gates/run_gates.py
"""check_x64de.py -- the x64base development environment (x64de) registry check.

x64de (DQ-0064, owner rulings 2026-12-17 PT; docs/maintenance/DEVTALK_SCOPING_V1.md)
is the framework that knows the process: which scripts exist, which are current,
and the ordered steps of each process. Its registry is not a new list:

  scripts    the @dottalk.file banner each script already carries (status,
             entry, invoked_by), harvested into the x64 table SYSSCRIPT by
             tools/fullstack_docs/source_census.py --emit-sysscript
  processes  coordination/X64DE_PROCESSES.csv, one row per ordered step

This check fails when the registry drifts:

  1. a tracked *.ps1 at the repo root has no banner, or its banner has no
     status (the 57-scripts-with-no-list problem it was built for);
  2. a process step is missing PROCESS, STEP, TITLE, COMMAND or PROOF, or a
     process's steps are not numbered 1..n;
  3. a step's SCRIPT is not a tracked file, or names a script whose banner
     says status: retired.

Stdlib only. Exit: 0 clean, 1 drift found, 2 bad arguments or no git.
"""
from __future__ import annotations

import argparse
import csv
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

PROCESS_CSV = "coordination/X64DE_PROCESSES.csv"
REQUIRED = ("PROCESS", "STEP", "TITLE", "COMMAND", "PROOF")
BANNER_WINDOW = 20      # the banner opens a comment within the first lines


def tracked(root: Path) -> set[str]:
    out = subprocess.run(["git", "-C", str(root), "ls-files", "-z"],
                         capture_output=True, check=True).stdout
    return {p.decode("utf-8", "replace") for p in out.split(b"\0") if p}


def banner(path: Path) -> dict[str, str] | None:
    """The @dottalk.file fields of a script, or None when it has no banner."""
    try:
        lines = path.read_text(encoding="utf-8-sig", errors="replace").splitlines()
    except OSError:
        return None
    for i, line in enumerate(lines[:BANNER_WINDOW]):
        if line.startswith("# @dottalk.file"):
            fields: dict[str, str] = {}
            for rest in lines[i + 1:]:
                if not rest.startswith("#"):
                    break
                body = rest[1:].strip()
                key, sep, val = body.partition(":")
                if sep and key and " " not in key:
                    fields[key.strip()] = val.strip()
            return fields
    return None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=str(Path(__file__).resolve().parents[2]))
    ap.add_argument("--list", action="store_true", help="print every root script with its status")
    args = ap.parse_args()
    root = Path(args.root).resolve()
    try:
        files = tracked(root)
    except (OSError, subprocess.CalledProcessError) as exc:
        print(f"ERROR: git ls-files failed under {root}: {exc}")
        return 2

    problems: list[str] = []

    # 1. root scripts
    root_ps1 = sorted(p for p in files if "/" not in p and p.lower().endswith(".ps1"))
    status_of: dict[str, str] = {}
    for name in root_ps1:
        b = banner(root / name)
        if b is None:
            problems.append(f"root script without @dottalk.file banner: {name}")
            continue
        st = b.get("status", "")
        if not st:
            problems.append(f"root script banner has no status: {name}")
        status_of[name] = st
        if args.list:
            print(f"  {st or '-':14} {name}")
    counts = Counter(status_of.values())

    # 2 + 3. process table
    steps = 0
    csv_path = root / PROCESS_CSV
    if PROCESS_CSV not in files and not csv_path.is_file():
        problems.append(f"process table missing: {PROCESS_CSV}")
    else:
        with csv_path.open(newline="", encoding="utf-8") as fh:
            rows = list(csv.DictReader(fh))
        by_proc: dict[str, list[int]] = defaultdict(list)
        for n, row in enumerate(rows, start=2):
            steps += 1
            where = f"{PROCESS_CSV}:{n}"
            for col in REQUIRED:
                if not (row.get(col) or "").strip():
                    problems.append(f"{where}: {col} is empty")
            try:
                by_proc[row.get("PROCESS", "").strip()].append(int(row.get("STEP", "")))
            except ValueError:
                problems.append(f"{where}: STEP is not a number")
            script = (row.get("SCRIPT") or "").strip()
            if script:
                if script not in files:
                    problems.append(f"{where}: SCRIPT {script} is not a tracked file")
                else:
                    b = banner(root / script) or {}
                    if b.get("status", "").startswith("retired"):
                        problems.append(f"{where}: SCRIPT {script} is retired")
        for proc, nums in sorted(by_proc.items()):
            if sorted(nums) != list(range(1, len(nums) + 1)):
                problems.append(f"{PROCESS_CSV}: process {proc!r} steps are {sorted(nums)}, not 1..{len(nums)}")

    summary = ", ".join(f"{k or 'none'} {v}" for k, v in sorted(counts.items()))
    print(f"x64de: root scripts {len(root_ps1)} bannered {len(status_of)} ({summary}); "
          f"process steps {steps}")
    for p in problems:
        print(f"  FAIL {p}")
    if problems:
        print(f"x64de: {len(problems)} problem(s)")
        return 1
    print("x64de: OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
