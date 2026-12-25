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
    ("R06 sales by material group: boats, options, trailers, gear",
     "SELECT m.MATKL, SUM(r.FKIMG), SUM(r.NETWR) FROM VBRP AS r JOIN MARA AS m ON m.MATNR = r.MATNR GROUP BY m.MATKL"),
    ("R07 sales tax by the customer's state",
     "SELECT k.REGIO, COUNT(*), SUM(v.MWSBK) FROM VBRK AS v JOIN KNA1 AS k ON k.KUNNR = v.KUNRG GROUP BY k.REGIO"),
    ("R08 labor charged by cost center",
     "SELECT RCNTR, SUM(HSL) FROM ACDOCA WHERE RACCT = '0000940000' AND RCNTR IS NOT NULL GROUP BY RCNTR"),
    ("R09 orders by channel and sales office",
     "SELECT k.VTWEG, t.BEZEI, COUNT(*), SUM(k.NETWR) FROM VBAK AS k JOIN TVKBT AS t ON t.VKBUR = k.VKBUR "
     "GROUP BY k.VTWEG, t.BEZEI"),
    ("R10 deposits still owed, by sales order",
     "SELECT KDAUF, SUM(HSL) FROM ACDOCA WHERE RACCT = '0000212000' AND AUGBL IS NULL GROUP BY KDAUF"),
    ("R11 options sold under a boat (UEPOS)",
     "SELECT o.MATNR, COUNT(*), SUM(o.NETWR) FROM VBAP AS o JOIN VBAP AS b ON b.VBELN = o.VBELN AND b.POSNR = o.UEPOS "
     "GROUP BY o.MATNR"),
    ("R12 hull numbers with the customer who has the boat",
     "SELECT j.SERNR, c.NAME1, s.DATUM FROM OBJK AS j JOIN SER01 AS s ON s.OBKNR = j.OBKNR "
     "JOIN KNA1 AS c ON c.KUNNR = s.KUNDE"),
    ("R13 sent by truck from Medford to Portland, by day (movement type 301)",
     "SELECT BUDAT, MATNR, WERKS, SHKZG, SUM(MENGE), SUM(DMBTR) FROM MATDOC WHERE BWART = '301' "
     "GROUP BY BUDAT, MATNR, WERKS, SHKZG"),
    ("R14 wholesale orders by buyer and credit status, beside the credit limit",
     "SELECT c.NAME1, l.CREDIT_LIMIT, k.CMGST, COUNT(*), SUM(k.NETWR) FROM VBAK AS k JOIN KNA1 AS c ON c.KUNNR = k.KUNNR "
     "JOIN UKMBP_CMS_SGM AS l ON l.PARTNER = k.KUNNR WHERE k.VTWEG = '30' GROUP BY c.NAME1, l.CREDIT_LIMIT, k.CMGST"),
    ("R15 parts of the two bay skiff builds",
     "SELECT p.IDNRK, a.MATNR, p.MENGE FROM STPO AS p JOIN MAST AS a ON a.STLNR = p.STLNR "
     "WHERE a.MATNR = 'FG-BS17-F' OR a.MATNR = 'FG-BS17-S'"),
    ("R16 orders by plant and material group",
     "SELECT p.WERKS, m.MATKL, SUM(p.KWMENG), SUM(p.NETWR) FROM VBAP AS p JOIN MARA AS m ON m.MATNR = p.MATNR "
     "GROUP BY p.WERKS, m.MATKL"),
    ("R17 what wholesale buyers owe at year end",
     "SELECT a.KUNNR, SUM(a.HSL) FROM ACDOCA AS a JOIN UKMBP_CMS_SGM AS l ON l.PARTNER = a.KUNNR "
     "WHERE a.RACCT = '0000121000' AND a.AUGBL IS NULL GROUP BY a.KUNNR"),
]

if __name__ == "__main__":
    s4style_oracle.BUNDLE = HERE.parent
    s4style_oracle.PAIRS = s4style_oracle.PAIRS + OWN
    if "--sf" not in sys.argv:
        sys.argv += ["--sf", "y2025"]
    raise SystemExit(s4style_oracle.main())
