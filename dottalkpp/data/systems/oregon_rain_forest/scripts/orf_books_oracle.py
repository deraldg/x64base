#!/usr/bin/env python3
"""The books asked twice: SQLSEL over the x64 tables, and SQLite over the source file. The answers must match.

    .venv312\\Scripts\\python.exe -I dottalkpp\\data\\systems\\oregon_rain_forest\\scripts\\orf_books_oracle.py

Runs after the tables are built (run_orf.ps1). Same method and options as orf_oracle.py; its own report is
y2025/proofs/books_oracle_report.txt, and orf_oracle.py's report is left as it was.
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import orf_books  # noqa: E402
import orf_oracle  # noqa: E402,F401  (puts the bicycle scripts on the path)
import s4style_oracle  # noqa: E402

BANK = "110000"


def line_question(number, name, accounts):
    where = " OR ".join(f"ACCOUNT = '{a}'" for a in accounts)
    return f"B{number:02d} {name}", f"SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE {where}"


PAIRS = [line_question(i, name, accounts) for i, (name, (accounts, _sign)) in enumerate(orf_books.ALL_LINES.items(), 1)]
PAIRS += [
    ("B50 the opening day, by account", "SELECT l.ACCOUNT, SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN ENTRIES AS e ON e.ENTRY = l.ENTRY "
     "WHERE e.DAY = '2025-01-01' GROUP BY l.ACCOUNT"),
    ("B51 every account by day", "SELECT l.ACCOUNT, e.DAY, SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN ENTRIES AS e ON e.ENTRY = l.ENTRY GROUP BY l.ACCOUNT, e.DAY"),
    ("B52 cash by what happened, by the account on the other side",
     "SELECT e.KIND, o.ACCOUNT, SUM(o.AMOUNT) FROM ENTRY_LINES AS o JOIN ENTRY_LINES AS b ON b.ENTRY = o.ENTRY JOIN ENTRIES AS e ON e.ENTRY = o.ENTRY "
     f"WHERE b.ACCOUNT = '{BANK}' AND o.ACCOUNT <> '{BANK}' GROUP BY e.KIND, o.ACCOUNT"),
    ("B53 parts and hours in builds not finished on the last day",
     "SELECT SUM(a.AMOUNT) FROM ENTRY_LINES AS a WHERE (a.ACCOUNT = '510000' OR a.ACCOUNT = '940000') AND a.RUN IS NOT NULL AND a.RUN NOT IN "
     "(SELECT m.RUN FROM ENTRY_LINES AS m WHERE m.ACCOUNT = '520000' AND m.RUN IS NOT NULL)"),
    ("B54 labor put into builds", "SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT = '940000' AND RUN IS NOT NULL"),
    ("B55 sales and cost by what we sell",
     "SELECT p.FAMILY, a.ACCOUNT, SUM(a.AMOUNT) FROM ENTRY_LINES AS a JOIN PARTS AS p ON p.PART = a.PART "
     "WHERE a.ACCOUNT = '400000' OR a.ACCOUNT = '500000' GROUP BY p.FAMILY, a.ACCOUNT"),
]


def main() -> int:
    s4style_oracle.BUNDLE = HERE.parent
    s4style_oracle.PAIRS = PAIRS
    if "--sf" not in sys.argv:
        sys.argv += ["--sf", "y2025"]
    proofs = HERE.parent / sys.argv[sys.argv.index("--sf") + 1] / "proofs"
    shared, mine = proofs / "oracle_report.txt", proofs / "books_oracle_report.txt"
    before = shared.read_bytes() if shared.exists() else None
    try:
        return s4style_oracle.main()        # writes to the shared name
    finally:
        if shared.exists() and shared.read_bytes() != before:
            shared.replace(mine)
        if before is not None:
            shared.write_bytes(before)


if __name__ == "__main__":
    raise SystemExit(main())
