#!/usr/bin/env python3
"""SET PATH case gate (AIF-145 ruling S-7, owner 2026-12-09).

A DotScript `SET PATH <slot> <value>` stores the value in the case it was
written. Windows forgives a wrong case; Linux and WSL open a different (usually
missing) folder. 613 lines in 180 tracked scripts said `DBF/SANDBOX` while git
tracks `dbf/sandbox` when this was found. The owner ruled: fix the spelling to
the on-disk case, and gate it -- no case-insensitive matching in the engine,
which would hide the defect on Windows and still break on Linux.

A relative SET PATH value resolves under DATA (cmd_setpath_command.cpp,
resolve_setpath_target), so each component is looked up under
dottalkpp/data, case-blind, and compared with the spelling on disk. A
component that does not exist on disk at all (a folder the script itself
creates later) is not judged. Absolute paths and macro values are skipped.

  setpath_case_gate.py                 check every tracked .dts/.dot under DATA
  setpath_case_gate.py FILE...         check only these files
  setpath_case_gate.py --apply [FILE...]   rewrite to the on-disk case

Exit 0 clean (or applied), 1 mismatches found in check mode.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys

DATA_REL = "dottalkpp/data"
SET_PATH_RE = re.compile(
    r"^(?P<pre>\s*SET\s*PATH\s+(?P<slot>[A-Za-z_]+)\s+(?:=\s*|TO\s+)?)"
    r"(?P<val>[^\s&]+)", re.IGNORECASE)
SCRIPT_EXT = (".dts", ".dot")


def repo_root() -> str:
    return subprocess.run(["git", "rev-parse", "--show-toplevel"],
                          capture_output=True, text=True, check=True).stdout.strip()


def tracked_scripts(root: str) -> list[str]:
    out = subprocess.run(["git", "ls-files", "--", DATA_REL],
                         capture_output=True, text=True, cwd=root, check=True).stdout
    return [p for p in out.splitlines() if p.lower().endswith(SCRIPT_EXT)]


_listing: dict[str, dict[str, str]] = {}


def disk_name(parent: str, name: str) -> str | None:
    """The on-disk spelling of `name` inside `parent`, case-blind, or None."""
    if parent not in _listing:
        try:
            _listing[parent] = {e.lower(): e for e in os.listdir(parent)}
        except OSError:
            _listing[parent] = {}
    return _listing[parent].get(name.lower())


def fix_value(data_root: str, value: str) -> str:
    """Return value with each component respelled to its on-disk case."""
    if value.startswith(("$", "&", "/", "\\", '"', "'")) or re.match(r"^[A-Za-z]:", value):
        return value
    sep = "\\" if "\\" in value and "/" not in value else "/"
    parts = re.split(r"[\\/]", value)
    cur = data_root
    out = []
    for i, part in enumerate(parts):
        if part in ("", ".", ".."):
            out.append(part)
            cur = os.path.normpath(os.path.join(cur, part)) if part else cur
            continue
        real = disk_name(cur, part)
        if real is None:          # not on disk: not judged, and stop descending
            out.extend(parts[i:])
            break
        out.append(real)
        cur = os.path.join(cur, real)
    return sep.join(out)


def scan(root: str, files: list[str], apply: bool) -> int:
    data_root = os.path.join(root, *DATA_REL.split("/"))
    found = 0
    for rel in files:
        path = os.path.join(root, rel)
        try:
            with open(path, "r", encoding="utf-8", errors="surrogateescape", newline="") as f:
                text = f.read()
        except OSError:
            continue
        lines = text.splitlines(keepends=True)
        changed = False
        for n, line in enumerate(lines):
            m = SET_PATH_RE.match(line)
            if not m or m.group("slot").upper() in ("RESET",):
                continue
            val = m.group("val")
            good = fix_value(data_root, val)
            if good == val:
                continue
            found += 1
            if apply:
                lines[n] = line[:m.start("val")] + good + line[m.end("val"):]
                changed = True
            else:
                print(f"{rel}:{n + 1}: SET PATH {m.group('slot')} {val}  -> on disk: {good}")
        if apply and changed:
            with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
                f.write("".join(lines))
    return found


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("files", nargs="*")
    ap.add_argument("--apply", action="store_true")
    args = ap.parse_args()
    root = repo_root()
    files = [f.replace("\\", "/") for f in args.files] or tracked_scripts(root)
    files = [f for f in files if f.lower().endswith(SCRIPT_EXT)]
    n = scan(root, files, args.apply)
    if args.apply:
        print(f"setpath-case: respelled {n} SET PATH value(s) to the on-disk case")
        return 0
    if n:
        print(f"setpath-case: {n} SET PATH value(s) differ in case from the folder on disk "
              f"(breaks on Linux/WSL). Fix: python tools/staging/setpath_case_gate.py --apply FILE",
              file=sys.stderr)
        return 1
    print(f"setpath-case: PASS ({len(files)} script(s))")
    return 0


if __name__ == "__main__":
    sys.exit(main())
