"""Oregon Rain Forest LLC: the tables of the boat builder.

They start as a copy, in memory, of the 55 tables in systems/s4style_erp/scripts/s4style_schema.py, so the bicycle
version never changes. The owner decided (2026-12-25) that this company moves to our own plain names, one area at a
time. Production has moved: its 13 S/4-style tables are taken out here and 7 of ours put in. orf_sap_map.py says how
to read SAP's tables from ours.

Fields added to the tables that still have SAP's names:
  EKPO.PEINH          price per 100 on a purchase order
  VBAP.UEPOS          the boat an option belongs to
  VBAK.VKBUR          where the order was taken
  VBAK.CMGST          result of the credit check
Tables added to those: SER01, SER05, OBJK (hull numbers), TVTWT, TVKBT (names of the channels and sales offices),
UKMBP_CMS_SGM (a customer's credit limit).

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


add_field("EKPO", "PEINH", "I", "Price unit: NETPR buys this many units", after="NETPR")
add_field("VBAP", "UEPOS", "C6", "Higher-level item: the boat this option belongs to", null=True)
add_field("VBAK", "VKBUR", "C4", "Sales office where the order was taken", after="SPART")
add_field("VBAK", "CMGST", "C1", "Credit check: A passed, B blocked, D released later; blank = no check", null=True)


def add_table(name, module, kind, desc, pk, cols, fks=()):
    T[name] = dict(name=name, module=module, kind=kind, desc=desc, pk=list(pk),
                   cols=[base.c(*col) for col in cols], fks=[(list(a), p, list(b)) for a, p, b in fks])


# ---- production, in our own names
for sap_name in ("CRHD", "STKO", "MAST", "STPO", "PLKO", "MAPL", "PLPO", "AUFK", "AFKO", "AFPO", "RESB", "AFVC", "AFRU"):
    del T[sap_name]
add_table("ERGS", "PP", "master", "Ergs: places where a crew turns inputs into an output", ["ERG"], [
    ("ERG", "C12", "Erg"), ("NAME", "C40", "Name"), ("PLANT", "C4", "Plant"), ("KIND", "C8", "Kind of work"),
    ("SPOTS", "I", "Jobs it can hold at once"), ("HOURS", "N5.2", "Hours open a day"),
    ("SKILL", "C40", "Skill the crew needs"), ("TOOLS", "C40", "Main tools"), ("COSTCENTER", "C10", "Cost center")],
    [(["PLANT"], "T001W", ["WERKS"])])
add_table("BOMS", "PP", "master", "BOMs: how one thing is made in one plant", ["BOM"], [
    ("BOM", "C8", "BOM"), ("PART", "C40", "What it makes"), ("PLANT", "C4", "Plant"),
    ("VERSION", "I", "Version, 1 for the first"), ("FROM_DAY", "D", "First day a run may use it")],
    [(["PART", "PLANT"], "MARC", ["MATNR", "WERKS"])])
add_table("BOM_STEPS", "PP", "master", "The steps of a BOM: from Erg to Erg", ["BOM", "STEP"], [
    ("BOM", "C8", "BOM"), ("STEP", "I", "Step"), ("ERG", "C12", "Erg that does it"), ("WORK", "C40", "What is done"),
    ("MINUTES", "N9.3", "Labor minutes for one"), ("MAKES", "C40", "What it hands to the next step")],
    [(["BOM"], "BOMS", ["BOM"]), (["ERG"], "ERGS", ["ERG"])])
add_table("BOM_LINES", "PP", "master", "What a BOM is made of, and the step that takes each one in", ["BOM", "LINE"], [
    ("BOM", "C8", "BOM"), ("LINE", "I", "Line"), ("PART", "C40", "Part"), ("QTY", "N13.3", "Quantity for one"),
    ("OFFCUT", "N5.2", "Planned offcuts, percent"), ("STEP", "I", "Step that takes it in")],
    [(["BOM", "STEP"], "BOM_STEPS", ["BOM", "STEP"]), (["PART"], "MARA", ["MATNR"])])
add_table("RUNS", "PP", "transaction", "Runs: one job in the shop", ["RUN"], [
    ("RUN", "C12", "Run"), ("BOM", "C8", "BOM"), ("QTY", "N15.3", "How many"), ("OPENED", "D", "Day it was opened"),
    ("START_DAY", "D", "Planned start"), ("DUE_DAY", "D", "Planned finish"),
    ("SALESORDER", "C10", "Sales order this boat is built for", True), ("ORDERLINE", "C6", "Its line", True)],
    [(["BOM"], "BOMS", ["BOM"]), (["SALESORDER", "ORDERLINE"], "VBAP", ["VBELN", "POSNR"])])
add_table("RUN_STEPS", "PP", "transaction", "The steps of a run; the reported columns stay empty until a step is done", ["RUN", "STEP"], [
    ("RUN", "C12", "Run"), ("STEP", "I", "Step"), ("DONE_DAY", "D", "Day it was done", True),
    ("MINUTES", "N13.3", "Labor minutes it took", True), ("GOOD", "N15.3", "Good pieces", True),
    ("SCRAP", "N15.3", "Scrapped pieces", True), ("REPORT", "C10", "Report number, named in the journal", True)],
    [(["RUN"], "RUNS", ["RUN"])])
add_table("RUN_PARTS", "PP", "transaction", "The parts set aside for a run", ["RUN", "LINE"], [
    ("RUN", "C12", "Run"), ("LINE", "I", "Line"), ("PART", "C40", "Part"), ("QTY", "N15.3", "Quantity needed, with offcuts"),
    ("STEP", "I", "Step that takes it in")], [(["RUN"], "RUNS", ["RUN"]), (["PART"], "MARA", ["MATNR"])])

add_table("TVTWT", "SD", "config", "Distribution channel names", ["SPRAS", "VTWEG"], [
    ("SPRAS", "C1", "Language"), ("VTWEG", "C2", "Distribution channel"), ("VTEXT", "C20", "Name")])
add_table("TVKBT", "SD", "config", "Sales office names", ["SPRAS", "VKBUR"], [
    ("SPRAS", "C1", "Language"), ("VKBUR", "C4", "Sales office"), ("BEZEI", "C20", "Name")])
add_table("SER05", "PP", "transaction", "Serial number header for a production order", ["OBKNR"], [
    ("OBKNR", "C10", "Object list"), ("PPAUFNR", "C12", "Production order"), ("PPPOSNR", "C4", "Order item"),
    ("PPWERK", "C4", "Plant")], [(["PPAUFNR"], "RUNS", ["RUN"])])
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

describe("KONH", "KSCHL", "Condition type: PR00 price, HD00 shipping, MWST sales tax")
describe("KONH", "VAKEY", "Variable key (channel and material, channel, or country and state for tax)")
describe("VBAP", "NETWR", "Net value (the first item of an online order carries the shipping charge)")
describe("KONP", "KBETR", "Rate (amount, or percent for MWST)")
describe("MATDOC", "BWART", "Movement type: 561 initial, 101 GR, 261 GI order, 301 plant to plant, 601 GI delivery")
