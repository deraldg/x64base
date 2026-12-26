#!/usr/bin/env python3
"""Compare the year just made with the recorded one, or record it.

    python -I orf_record.py            same rows as recorded? changes nothing
    python -I orf_record.py save       copy this run's reports to recorded/, for a commit

A run writes only under y2025/, which git ignores. recorded/ is what git keeps: the row counts and feed hashes,
and the last checked answers of x64base against SQLite.
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

ORF = Path(__file__).resolve().parent.parent
YEAR, KEPT = ORF / "y2025", ORF / "recorded"
CONTRACT = "s4style_contract.json"
FILES = {CONTRACT: YEAR / CONTRACT,
         "oracle_report.txt": YEAR / "proofs" / "oracle_report.txt",
         "books_oracle_report.txt": YEAR / "proofs" / "books_oracle_report.txt"}


def different(year: Path = YEAR, kept: Path = KEPT) -> list[str]:
    """The tables whose rows are not the recorded ones."""
    now, then = (json.loads((d / CONTRACT).read_text(encoding="utf-8"))["tables"] for d in (year, kept))
    return sorted(t for t in now.keys() | then.keys()
                  if now.get(t, {}).get("feed_sha256") != then.get(t, {}).get("feed_sha256"))


def main() -> int:
    if sys.argv[1:] == ["save"]:
        missing = [str(p) for p in FILES.values() if not p.exists()]
        if missing:
            print("STOP: run the whole of run_orf.ps1 first; missing " + ", ".join(missing))
            return 1
        for name, path in FILES.items():
            (KEPT / name).write_text(path.read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
        print("recorded/: written; commit it with the change that made these rows")
        return 0
    if sys.argv[1:]:
        print(__doc__)
        return 2
    changed = different()
    if changed:
        print(f"NOTE: the rows of {len(changed)} table(s) are not the recorded ones: {', '.join(changed)}")
        print("      Expected after a change to the generator; then record the run. Otherwise find out why.")
    else:
        print("same rows as the recorded year, table by table")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
