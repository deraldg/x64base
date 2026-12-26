"""Compare the year just made with the recorded one, or record it. A company says where its files are.

A run writes only under its year's folder, which git ignores. The recorded folder is what git keeps: the row counts and
feed hashes, and the last checked answers of x64base against SQLite.
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

CONTRACT = "s4style_contract.json"          # the feed script's name for it


def different(year: Path, kept: Path) -> list[str]:
    """The tables whose rows are not the recorded ones."""
    now, then = (json.loads((d / CONTRACT).read_text(encoding="utf-8"))["tables"] for d in (year, kept))
    return sorted(t for t in now.keys() | then.keys()
                  if now.get(t, {}).get("feed_sha256") != then.get(t, {}).get("feed_sha256"))


def main(files: dict[str, Path], year: Path, kept: Path, run: str, usage: str) -> int:
    """files: recorded name -> where a run writes it. run: the script that makes all of them. usage: what to print for a wrong word."""
    if sys.argv[1:] == ["save"]:
        missing = [str(p) for p in files.values() if not p.exists()]
        if missing:
            print(f"STOP: run the whole of {run} first; missing " + ", ".join(missing))
            return 1
        for name, path in files.items():
            (kept / name).write_text(path.read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
        print(f"{kept.name}/: written; commit it with the change that made these rows")
        return 0
    if sys.argv[1:]:
        print(usage)
        return 2
    changed = different(year, kept)
    if changed:
        print(f"NOTE: the rows of {len(changed)} table(s) are not the recorded ones: {', '.join(changed)}")
        print("      Expected after a change to the generator; then record the run. Otherwise find out why.")
    else:
        print("same rows as the recorded year, table by table")
    return 0
