#!/usr/bin/env python3
"""SQLSEL over the Oregon Rain Forest x64 tables against SQLite over the source file.

    .venv312\\Scripts\\python.exe -I dottalkpp\\data\\systems\\oregon_rain_forest\\scripts\\orf_oracle.py

Runs the bicycle version's oracle (s4style_oracle.py) on this bundle: its questions, then the
boat builder's own. --engine <path> runs a given dottalkpp binary instead of datarun.ps1.
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "s4style_erp" / "scripts"))
import s4style_oracle  # noqa: E402

OWN = [
    ("R01 boats built per sales order item (AFPO.KDAUF, KDPOS)",
     "SELECT p.VBELN, p.KWMENG, COUNT(*) FROM VBAP AS p JOIN AFPO AS f ON f.KDAUF = p.VBELN AND f.KDPOS = p.POSNR "
     "GROUP BY p.VBELN, p.KWMENG"),
    ("R02 runs for stock (NULL sales order) by material",
     "SELECT MATNR, COUNT(*), SUM(PSMNG) FROM AFPO WHERE KDAUF IS NULL GROUP BY MATNR"),
    ("R03 planned offcuts by component",
     "SELECT IDNRK, MEINS, SUM(MENGE), SUM(MENGE * AUSCH * 0.01) FROM STPO WHERE AUSCH > 0 GROUP BY IDNRK, MEINS"),
    ("R04 parts issued by material and unit",
     "SELECT MATNR, MEINS, SUM(ENMNG) FROM RESB GROUP BY MATNR, MEINS"),
    ("R05 purchases by price unit", "SELECT PEINH, COUNT(*), SUM(NETWR) FROM EKPO GROUP BY PEINH"),
    ("R06 sales by material group: boats, trailers, gear",
     "SELECT m.MATKL, SUM(r.FKIMG), SUM(r.NETWR) FROM VBRP AS r JOIN MARA AS m ON m.MATNR = r.MATNR GROUP BY m.MATKL"),
    ("R07 sales tax by the customer's state",
     "SELECT k.REGIO, COUNT(*), SUM(v.MWSBK) FROM VBRK AS v JOIN KNA1 AS k ON k.KUNNR = v.KUNRG GROUP BY k.REGIO"),
    ("R08 labor charged by cost center",
     "SELECT RCNTR, SUM(HSL) FROM ACDOCA WHERE RACCT = '0000940000' AND RCNTR IS NOT NULL GROUP BY RCNTR"),
]

if __name__ == "__main__":
    s4style_oracle.BUNDLE = HERE.parent
    s4style_oracle.PAIRS = s4style_oracle.PAIRS + OWN
    if "--sf" not in sys.argv:
        sys.argv += ["--sf", "y2025"]
    raise SystemExit(s4style_oracle.main())
