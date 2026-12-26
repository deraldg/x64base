#!/usr/bin/env python3
"""Make Long Tom Creamery's year 2025 in SQLite. company_kit/generate.py says how a year goes; the facts are in ltc_company.py and ltc_people.py.

    python -I generate_ltc.py --out ../y2025 [--seed 1959]

Fictional company. Not affiliated with or endorsed by SAP SE.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ltc_company as co  # noqa: E402
import ltc_people  # noqa: E402
from ltc_schema import T  # noqa: E402  (also puts the kit on the path)
from company_kit.generate import make_year  # noqa: E402


def main(argv=None) -> int:
    return make_year(co, ltc_people, T, "generate_ltc.py", argv)


if __name__ == "__main__":
    raise SystemExit(main())
