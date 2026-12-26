"""Oregon Rain Forest LLC: the tables of the boat builder. They are the kit's (company_kit/tables.py), with our words for what
we make, and one table only a boat builder needs: the hull numbers.

All 41 have our own plain names. The owner decided that (2026-12-25), and they moved one area at a time from a copy of the
bicycle version's 55 tables, which never changed. orf_sap_map.py says how to read SAP's tables from ours.

Fictional company. Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are
trademarks of SAP SE.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit.tables import base, for_company, table  # noqa: E402, F401  (also puts the bicycle scripts on the path)

T = for_company(
    words={
        ("PARTS", "KIND"): "PART to build with, MADEPART for a boat, PRODUCT to sell, GOODS to resell",
        ("PARTS", "FAMILY"): "What it belongs with: BOATS, MOTORS, GEAR",
        ("CUSTOMERS", "KIND"): "FAMILY, WEB, COUNTER, GUIDE, MARINA, SHOP or CAMP",
        ("ORDER_LINES", "FOR_LINE"): "For an option: the line of the boat it goes on",
        ("RUNS", "SALESORDER"): "Sales order this boat is built for",
        ("PEOPLE", "PLANT"): "Plant; empty for the Bend office",
        ("PAYRATES", "ALLOWANCES"): "Oregon allowances",
    },
    columns=[("COMPANY", "HULLCODE", "C3", "How each of its hull numbers starts")],
    more=[("RUNS", table("HULLS", "PP", "transaction", "Hull numbers: one for each boat we finish", ["HULL"], [
        ("HULL", "C12", "Hull number"), ("RUN", "C12", "Run that built the boat")], [(["RUN"], "RUNS", ["RUN"])]))])
ORDER = list(T)     # every table comes after those it points at
