#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: staging
# layer: gate
# owns: refusing new script lines that make a junction or symbolic link
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/staging/check_scratch_links.py [--range A..B]
# invoked_by: tools/staging/prepush_gate.py
"""check_scratch_links.py -- a script must not link a scratch folder to live data.

A cleaner followed such a link on 2026-12-27 and deleted 23,780 live files. The rule is
in CLAUDE.md and AGENTS.md, "Never link to live data"; tools/checks/scratch_data.py makes
a copy instead. A static check cannot know where a link will point, so every new line that
makes one is refused, unless it says why it is safe: append `live-link-ok: <reason>` in a
comment on the line. ADDED lines only. Links typed at a prompt are found by the daily
PASS.LIVELINKS.

Exit codes: 0 clean, 2 at least one such line, 1 git failed.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SUFFIXES = (".ps1", ".psm1", ".py", ".sh", ".bat", ".cmd")
MAKES_LINK = re.compile(
    r"\bmklink\b|-(?:ItemType|Type)\s+['\"]?(?:Junction|SymbolicLink)\b|\bos\.symlink\s*\(|\.symlink_to\s*\("
    r"|\bCreateJunction\s*\(|\bln\s+-[a-zA-Z]*s", re.I)
ESCAPE = re.compile(r"live-link-ok:\s*\S")
SELF = {"tools/staging/check_scratch_links.py", "tools/staging/test_check_scratch_links.py"}


def makes_link(line: str) -> bool:
    text = line.strip()
    if text.startswith(("#", "REM ", "rem ", "::")) or ESCAPE.search(line):
        return False
    return bool(MAKES_LINK.search(line))


def offenders(diff: str) -> list[tuple[str, int, str]]:
    out, path, n = [], "", 0
    for raw in diff.splitlines():
        if raw.startswith("+++ "):
            path = raw[6:] if raw.startswith("+++ b/") else ""
        elif raw.startswith("@@"):
            n = int(re.search(r"\+(\d+)", raw).group(1))
        elif raw.startswith("+"):
            if path and path not in SELF and makes_link(raw[1:]):
                out.append((path, n, raw[1:].strip()))
            n += 1
    return out


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Refuse new script lines that make a link.")
    ap.add_argument("--range", dest="rng", default=None)
    a = ap.parse_args(argv)
    args = ["diff", "-U0"] + ([a.rng] if a.rng else ["--cached"]) + ["--"] + [f"*{s}" for s in SUFFIXES]
    r = subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode != 0:
        print(f"scratch-links: git diff failed: {r.stderr.strip()[:200]}", file=sys.stderr)
        return 1
    bad = offenders(r.stdout)
    for path, n, text in bad:
        print(f"{path}:{n}: makes a link: {text[:140]}")
    if bad:
        print("scratch-links: FAIL. Use tools/checks/scratch_data.py for a copy, or append "
              "`live-link-ok: <reason>` in a comment when the target is not live data.")
        return 2
    print("scratch-links: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
