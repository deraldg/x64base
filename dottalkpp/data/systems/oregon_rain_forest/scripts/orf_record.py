#!/usr/bin/env python3
"""Compare the year just made with the recorded one, or record it.

    python -I orf_record.py            same rows as recorded? changes nothing
    python -I orf_record.py save       copy this run's reports to recorded/, for a commit

A run writes only under y2025/, which git ignores. recorded/ is what git keeps: the row counts and feed hashes,
and the last checked answers of x64base against SQLite.
"""
from __future__ import annotations

import sys
from pathlib import Path

ORF = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ORF.parent))
from company_kit import record  # noqa: E402

YEAR, KEPT = ORF / "y2025", ORF / "recorded"
FILES = {record.CONTRACT: YEAR / record.CONTRACT,
         "oracle_report.txt": YEAR / "proofs" / "oracle_report.txt",
         "books_oracle_report.txt": YEAR / "proofs" / "books_oracle_report.txt"}

if __name__ == "__main__":
    raise SystemExit(record.main(FILES, YEAR, KEPT, "run_orf.ps1", __doc__))
