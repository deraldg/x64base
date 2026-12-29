#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: generator
# owns: generates the Cascade ERP display captions for tables and views from the measured sidecars
# project: project.x64base.runtime
# lane: AIF-201
# owner: member.derald
# status: candidate
# entry: python tools/cascade_erp/generate_display.py
# invoked_by: manual
"""Generate Cascade ERP's display properties (AIF-201 DESCRIBE, owner 2026-12-16).

Owner ruling 2026-12-16 (thread "Rough out a Cascade ERP sample app"): the sample
app's captions live on Cascade itself, tables AND views, so every client -- the
house GUI, ArcticTalk, ODBC (Access, DBeaver) -- shows the same labels.

Reads the measured sidecars systems/cascade_erp/meta/CASCADE_*.ddl.json (the
field facts; AIF-105 rule 12 keeps them the authority) and writes one
schema_json_v1 file per table and view under systems/cascade_erp/display/,
carrying only "display" blocks and the shared display domains. Those files are
what `DDL DISPLAY FROM ... TO ...` stores (scripts/cascade_erp_display.dts,
also generated here).

The rules, so a reader can predict every caption:
  - Caption = the field name with "_" as a space, sentence case; acronyms kept
    (ID, SO, PO, WO, AR, AP, GL, SKU, UOM, BOM, OT, FICA); Pct -> "%",
    OnHand -> "on hand", No -> "no."; CAPTIONS below overrides a few by name.
  - Domains (one definition, shared by every table):
      MONEY  N(20,6) amounts and prices   999,999,999.99  right, 14
      QTY    N(20,6) quantities and hours 99,999,999.99   right, 13
      PCT    N(20,6) percentages          9,999.99        right, 8
      MEASURE N(20,6) test readings       999,999.9999    right, 12
      KEY    N(20,0) record ids           99999999        right, 8
      COUNT  N(20,0) whole numbers        9999999         right, 7
      FLAG   N(20,0) 0/1 flags            9               right, 1
    Dates are C(10) ISO text in this mirror and are left as they are.

Stdlib only. Deterministic. GENERATED files -- edit this script, not them.
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SYSTEM_ROOT = REPO_ROOT / "dottalkpp" / "data" / "systems" / "cascade_erp"
META = SYSTEM_ROOT / "meta"
OUT = SYSTEM_ROOT / "display"
SCRIPT = SYSTEM_ROOT / "scripts" / "cascade_erp_display.dts"

DOMAINS = [
    {"name": "MONEY", "format": "999,999,999.99", "align": "right", "width": 14,
     "help": "An amount in dollars"},
    {"name": "QTY", "format": "99,999,999.99", "align": "right", "width": 13,
     "help": "A quantity in the item's unit of measure, or hours"},
    {"name": "PCT", "format": "9,999.99", "align": "right", "width": 8,
     "help": "A percentage"},
    {"name": "MEASURE", "format": "999,999.9999", "align": "right", "width": 12,
     "help": "A measured value in the test's unit"},
    {"name": "KEY", "format": "99999999", "align": "right", "width": 8,
     "help": "A record number"},
    {"name": "COUNT", "format": "9999999", "align": "right", "width": 7},
    {"name": "FLAG", "format": "9", "align": "right", "width": 1,
     "help": "1 = yes, 0 = no"},
]

ACRONYMS = {"ID", "SO", "PO", "WO", "AR", "AP", "GL", "SKU", "UOM", "BOM", "OT", "FICA"}
WORDS = {"Pct": "%", "OnHand": "on hand", "OnOrder": "on order", "No": "no.",
         "POLine": "PO line", "SOLine": "SO line", "TimeCard": "time card"}

# By field name, wherever it appears.
CAPTIONS = {
    "Customer_Name": "Customer",
    "Vendor_Name": "Vendor",
    "Description": "Description",
    "Line_Number": "Line",
    "Step_Number": "Step",
    "Tracking_No": "Tracking no.",
    "Is_Preferred": "Preferred",
    "Lead_Days": "Lead time (days)",
    "Days_Past_Due": "Days past due",
    "Run_Hours_Per": "Run hours per unit",
    "Capacity_Hours_Day": "Capacity (hours/day)",
    "Sales_Rep": "Sales rep",
    "Sales_Rep_ID": "Sales rep ID",
    "Pass_Fail": "Pass/fail",
    "Since_Date": "Customer since",
}

MONEY = re.compile(r"(Amount|Price|Cost|Total|Pay|Debit|Credit|Rate|Salary|Balance|"
                   r"^Net$|Subtotal|^Tax_|Deductions|Value$)")
QTY = re.compile(r"(Qty|Hours|Reorder_Point|Available)")
PCT = re.compile(r"Pct$")
MEASURE = re.compile(r"^(Measured_Value|Min_Value|Max_Value)$")
FLAG = {"Active", "Tax_Exempt", "Posted", "Is_Preferred", "Approved"}
KEY = re.compile(r"(_ID$|^Reports_To$|^Created_By$|^Approved_By$)")


def caption(name: str) -> str:
    if name in CAPTIONS:
        return CAPTIONS[name]
    out = []
    for i, w in enumerate(name.split("_")):
        if w.upper() in ACRONYMS and (w.isupper() or w == "Id"):
            out.append(w.upper())
        elif w in WORDS:
            out.append(WORDS[w])
        else:
            out.append(w.capitalize() if i == 0 else w.lower())
    text = " ".join(out)
    return text[0].upper() + text[1:]


def domain(f: dict) -> str | None:
    name, t, dec = f["name"], f["type"], int(f.get("decimals", 0))
    if t != "N":
        return None
    if dec > 0:
        if MEASURE.search(name):
            return "MEASURE"
        if PCT.search(name):
            return "PCT"
        if QTY.search(name):
            return "QTY"
        if MONEY.search(name):
            return "MONEY"
        return "QTY"
    if name in FLAG:
        return "FLAG"
    if KEY.search(name):
        return "KEY"
    return "COUNT"


def build(ddl: dict) -> dict:
    fields = []
    for f in ddl["fields"]:
        disp = {"caption": caption(f["name"])}
        d = domain(f)
        if d:
            disp["domain"] = d
        row = {"name": f["name"], "type": f["type"], "length": int(f["length"])}
        if f["type"] == "N":
            row["decimals"] = int(f.get("decimals", 0))
        row["display"] = disp
        fields.append(row)
    table = ddl["table"]
    return {
        "version": "1.0",
        "encoding": "UTF-8",
        "date_policy": "ISO",
        "null_policy": "EMPTY_AS_EMPTY",
        "logical_policy": "TF",
        "name": table,
        "table": table,
        "description": "GENERATED by tools/cascade_erp/generate_display.py -- display properties for "
                       + table + " (AIF-201). Edit the generator, not this file.",
        "fields": fields,
    }


def main() -> int:
    OUT.mkdir(exist_ok=True)
    # The domains are declared ONCE, in their own file, stored first. A domain
    # row records the file that declared it, so declaring the same domains in
    # every table's file would supersede all seven rows 43 times per run.
    (OUT / "CASCADE_ERP.domains.json").write_text(json.dumps({
        "version": "1.0", "encoding": "UTF-8", "date_policy": "ISO",
        "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF",
        "name": "CASCADE_ERP_DOMAINS",
        "description": "GENERATED by tools/cascade_erp/generate_display.py -- the display domains "
                       "every Cascade table shares (AIF-201). Edit the generator, not this file.",
        "domains": DOMAINS,
        "fields": [],
    }, indent=2, ensure_ascii=True) + "\n", encoding="utf-8", newline="\n")
    tables = []
    for p in sorted(META.glob("CASCADE_*.ddl.json")):
        ddl = json.loads(p.read_text(encoding="utf-8"))
        doc = build(ddl)
        (OUT / f"{ddl['table']}.display.json").write_text(
            json.dumps(doc, indent=2, ensure_ascii=True) + "\n", encoding="utf-8", newline="\n")
        tables.append(ddl["table"])
    lines = [
        "* GENERATED by tools/cascade_erp/generate_display.py -- do not hand-edit.",
        "* Stores Cascade ERP's display properties (captions, domains) in the",
        "* database's own catalog, systems/cascade_erp/schemas/SYSDISPFLD + SYSDISPDOM",
        "* (AIF-201 DESCRIBE). Re-running it changes nothing when nothing changed.",
        "* Run from the data root:  DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_display.dts",
        "SET ECHO OFF",
        "DDL DISPLAY FROM systems/cascade_erp/display/CASCADE_ERP.domains.json "
        "TO ../systems/cascade_erp/dbf/CASCADE_GL_Accounts.dbf",
    ]
    for t in tables:
        lines.append(f"DDL DISPLAY FROM systems/cascade_erp/display/{t}.display.json "
                     f"TO ../systems/cascade_erp/dbf/{t}.dbf")
    SCRIPT.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"generate_display: {len(tables)} display file(s), {SCRIPT.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
