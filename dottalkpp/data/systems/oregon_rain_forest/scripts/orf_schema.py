"""Oregon Rain Forest LLC: the bicycle ERP schema plus the fields a boat builder needs.

The 55 table definitions come from systems/s4style_erp/scripts/s4style_schema.py. They are
copied in memory and extended here, so the bicycle version never changes.

Fields added for the drift boat year (step 2 of the company plan):
  STPO.AUSCH          planned offcuts: aluminum bought beyond what ends up in the boat
  RESB.MEINS          unit of a component: pounds, feet, gallons, each
  EKPO.PEINH          price per 100 on a purchase order
  AFPO.KDAUF, KDPOS   the sales order item a boat is built for

Fictional company. Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are
trademarks of SAP SE.
"""
from __future__ import annotations

import copy
import sys
from pathlib import Path

BASE_SCRIPTS = Path(__file__).resolve().parents[2] / "s4style_erp" / "scripts"
sys.path.insert(0, str(BASE_SCRIPTS))
import s4style_schema as base  # noqa: E402

T = copy.deepcopy(base.T)
ORDER = list(T)


def add_field(table, name, typ, desc, null=False, after=None):
    cols = T[table]["cols"]
    at = [c[0] for c in cols].index(after) + 1 if after else len(cols)
    cols.insert(at, base.c(name, typ, desc, null))


def describe(table, name, desc):
    T[table]["cols"] = [(n, t, nul, desc if n == name else old) for n, t, nul, old in T[table]["cols"]]


add_field("STPO", "AUSCH", "N5.2", "Planned component scrap, percent (offcuts)")
add_field("RESB", "MEINS", "C3", "Unit", after="ENMNG")
add_field("EKPO", "PEINH", "I", "Price unit: NETPR buys this many units", after="NETPR")
add_field("AFPO", "KDAUF", "C10", "Sales order this boat is built for", null=True)
add_field("AFPO", "KDPOS", "C6", "Sales order item", null=True)
T["AFPO"]["fks"].append((["KDAUF", "KDPOS"], "VBAP", ["VBELN", "POSNR"]))

# Boats are built by hand, so the time fields carry labor instead of machine time.
describe("PLPO", "VGW02", "Labor minutes per base (hand work, no machine time)")
describe("AFRU", "ISM02", "Actual labor minutes")
describe("KONH", "KSCHL", "Condition type: PR00 price, MWST sales tax")
describe("KONH", "VAKEY", "Variable key (material, or country and state for tax)")
describe("KONP", "KBETR", "Rate (amount, or percent for MWST)")
