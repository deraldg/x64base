"""Oregon Rain Forest LLC: the bicycle ERP schema plus the fields a boat builder needs.

The 55 table definitions come from systems/s4style_erp/scripts/s4style_schema.py. They are
copied in memory and extended here, so the bicycle version never changes.

Fields added for the drift boat year (steps 2 and 3 of the company plan):
  STPO.AUSCH          planned offcuts: aluminum bought beyond what ends up in the boat
  RESB.MEINS          unit of a component: pounds, feet, gallons, each
  EKPO.PEINH          price per 100 on a purchase order
  AFPO.KDAUF, KDPOS   the sales order item a boat is built for
  VBAP.UEPOS          the boat an option belongs to
  VBAK.VKBUR          where the order was taken
Fields and tables added for wholesale (step 4):
  VBAK.CMGST          result of the credit check
  UKMBP_CMS_SGM       a customer's credit limit
Tables added in step 3: SER01, SER05, OBJK (hull numbers), TVTWT, TVKBT (names of the channels and sales offices).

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

add_field("VBAP", "UEPOS", "C6", "Higher-level item: the boat this option belongs to", null=True)
add_field("VBAK", "VKBUR", "C4", "Sales office where the order was taken", after="SPART")


add_field("VBAK", "CMGST", "C1", "Credit check: A passed, B blocked, D released later; blank = no check", null=True)


def add_table(name, module, kind, desc, pk, cols, fks=()):
    T[name] = dict(name=name, module=module, kind=kind, desc=desc, pk=list(pk),
                   cols=[base.c(*col) for col in cols], fks=[(list(a), p, list(b)) for a, p, b in fks])


add_table("TVTWT", "SD", "config", "Distribution channel names", ["SPRAS", "VTWEG"], [
    ("SPRAS", "C1", "Language"), ("VTWEG", "C2", "Distribution channel"), ("VTEXT", "C20", "Name")])
add_table("TVKBT", "SD", "config", "Sales office names", ["SPRAS", "VKBUR"], [
    ("SPRAS", "C1", "Language"), ("VKBUR", "C4", "Sales office"), ("BEZEI", "C20", "Name")])
add_table("SER05", "PP", "transaction", "Serial number header for a production order", ["OBKNR"], [
    ("OBKNR", "C10", "Object list"), ("PPAUFNR", "C12", "Production order"), ("PPPOSNR", "C4", "Order item"),
    ("PPWERK", "C4", "Plant")], [(["PPAUFNR", "PPPOSNR"], "AFPO", ["AUFNR", "POSNR"])])
add_table("SER01", "LE", "transaction", "Serial number header for a delivery item", ["OBKNR"], [
    ("OBKNR", "C10", "Object list"), ("LIEF_NR", "C10", "Delivery"), ("POSNR", "C6", "Delivery item"),
    ("DATUM", "D", "Date"), ("KUNDE", "C10", "Customer"), ("ANZSN", "I", "Number of serial numbers")],
    [(["LIEF_NR", "POSNR"], "LIPS", ["VBELN", "POSNR"]), (["KUNDE"], "KNA1", ["KUNNR"])])
add_table("OBJK", "PP", "transaction", "Object list: the serial (hull) numbers of a run or a delivery",
          ["OBKNR", "OBZAE"], [
    ("OBKNR", "C10", "Object list (SER05 or SER01)"), ("OBZAE", "I", "Counter"), ("MATNR", "C40", "Material"),
    ("SERNR", "C18", "Serial number: the hull number"), ("TASER", "C5", "Header table: SER05 or SER01")],
    [(["MATNR"], "MARA", ["MATNR"])])
add_table("UKMBP_CMS_SGM", "FI", "master", "Credit limit per customer and credit segment", ["PARTNER", "CREDIT_SGMNT"], [
    ("PARTNER", "C10", "Business partner (the customer)"), ("CREDIT_SGMNT", "C10", "Credit segment"),
    ("CREDIT_LIMIT", "N15.2", "Credit limit")], [(["PARTNER"], "BUT000", ["PARTNER"])])
ORDER = list(T)     # the new tables follow their parents

# Boats are built by hand, so the time fields carry labor instead of machine time.
describe("PLPO", "VGW02", "Labor minutes per base (hand work, no machine time)")
describe("AFRU", "ISM02", "Actual labor minutes")
describe("KONH", "KSCHL", "Condition type: PR00 price, HD00 shipping, MWST sales tax")
describe("KONH", "VAKEY", "Variable key (channel and material, channel, or country and state for tax)")
describe("VBAP", "NETWR", "Net value (the first item of an online order carries the shipping charge)")
describe("KONP", "KBETR", "Rate (amount, or percent for MWST)")
describe("MATDOC", "BWART", "Movement type: 561 initial, 101 GR, 261 GI order, 301 plant to plant, 601 GI delivery")
