"""Oregon Rain Forest LLC: the tables of the boat builder.

They start as a copy, in memory, of the 55 tables in systems/s4style_erp/scripts/s4style_schema.py, so the bicycle
version never changes. The owner decided (2026-12-25) that this company moves to our own plain names, one area at a
time. Production has moved: its 13 S/4-style tables are taken out here and 7 of ours put in. So have parts and stock:
8 taken out, 5 put in. And buying: 12 taken out, 6 put in. And customers and sales: 14 taken out, 9 put in. And the books:
6 taken out, 4 put in. And the company itself: 2 taken out, 1 put in. People and pay are our own from the start, 8 tables, and so is EQUIPMENT. So none of the
55 is left; what we still use of that file is its way to describe a table. orf_sap_map.py says how to read SAP's tables from ours.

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


def add_table(name, module, kind, desc, pk, cols, fks=()):
    T[name] = dict(name=name, module=module, kind=kind, desc=desc, pk=list(pk),
                   cols=[base.c(*col) for col in cols], fks=[(list(a), p, list(b)) for a, p, b in fks])


# ---- the company itself, in our own names
for sap_name in ("T001", "TVKO"):
    del T[sap_name]
add_table("COMPANY", "FI", "config", "The company itself: one row", ["NAME"], [
    ("NAME", "C30", "Name"), ("CITY", "C25", "City of the main office"), ("STATE", "C3", "State"), ("MONEY", "C3", "The money it keeps its books in"),
    ("HULLCODE", "C3", "How each of its hull numbers starts")])

# ---- the books, in our own names: what the other tables point at. The entries are at the end, because they point at the rest
for sap_name in ("SKA1", "SKAT", "SKB1", "CSKS", "BKPF", "ACDOCA"):
    del T[sap_name]
add_table("ACCOUNTS", "FI", "config", "Accounts: what the books count", ["ACCOUNT"], [
    ("ACCOUNT", "C6", "Account"), ("NAME", "C50", "Name"),
    ("KIND", "C7", "What we OWN or OWE, the OWNERS' share, INCOME, COST, or INSIDE: hours between Ergs and runs")])
add_table("COSTCENTERS", "FI", "master", "Cost centers: each part of the company that costs money", ["COSTCENTER"], [
    ("COSTCENTER", "C10", "Cost center"), ("NAME", "C40", "Name"), ("LEAD", "C20", "The job that answers for it")])

# ---- parts and stock, in our own names
for sap_name in ("MARA", "MAKT", "MARC", "MARD", "MBEW", "MATDOC", "T001L", "T001W"):
    del T[sap_name]
add_table("PLANTS", "MM", "config", "Plants: where we build", ["PLANT"], [
    ("PLANT", "C4", "Plant"), ("NAME", "C30", "Name"), ("CITY", "C25", "City"), ("STATE", "C3", "State")])
add_table("PLACES", "MM", "config", "Places in a plant where stock is kept", ["PLANT", "PLACE"], [
    ("PLANT", "C4", "Plant"), ("PLACE", "C4", "Place"), ("NAME", "C16", "Name")], [(["PLANT"], "PLANTS", ["PLANT"])])
add_table("PARTS", "MM", "master", "Parts: everything we buy, make or sell", ["PART"], [
    ("PART", "C40", "Part"), ("NAME", "C40", "Name"),
    ("KIND", "C8", "PART to build with, MADEPART for a boat, PRODUCT to sell, GOODS to resell"),
    ("FAMILY", "C9", "What it belongs with: BOATS, MOTORS, GEAR"), ("UNIT", "C3", "Unit it is counted in"),
    ("WEIGHT", "N13.3", "Pounds for one unit; for what we make, the sum of its parts"), ("ADDED", "D", "Day it was added")])
add_table("STOCK", "MM", "master", "Stock: one part at one plant, how many, where from and what one costs", ["PART", "PLANT"], [
    ("PART", "C40", "Part"), ("PLANT", "C4", "Plant"), ("PLACE", "C4", "Place it is kept"), ("ON_HAND", "N15.3", "How many are there"),
    ("KEEP_MIN", "N13.3", "Make a batch when fewer are free; empty when planned another way", True),
    ("SOURCE", "C5", "BUY for the shelf, ORDER for one order at a time, MAKE, or TRUCK from the other plant"),
    ("MAKE_DAYS", "I", "Days in the shop", True), ("COST", "N11.2", "Standard cost"), ("COST_PER", "I", "of this many units")],
    [(["PART"], "PARTS", ["PART"]), (["PLANT", "PLACE"], "PLACES", ["PLANT", "PLACE"])])

# ---- buying, in our own names
for sap_name in ("LFA1", "LFB1", "LFM1", "EINA", "EINE", "EBAN", "EKKO", "EKPO", "EKET", "EKBE", "RBKP", "RSEG"):
    del T[sap_name]
add_table("SUPPLIERS", "MM", "master", "Suppliers: who we buy from", ["SUPPLIER"], [
    ("SUPPLIER", "C10", "Supplier"), ("NAME", "C40", "Name"), ("STREET", "C35", "Street"), ("CITY", "C25", "City"),
    ("STATE", "C3", "State"), ("ZIP", "C10", "Zip code"), ("PAY_DAYS", "I", "Days we have to pay a bill"), ("ADDED", "D", "Day it was added")])
add_table("OFFERS", "MM", "master", "Offers: what a supplier sells us, for how much and how soon", ["SUPPLIER", "PART"], [
    ("SUPPLIER", "C10", "Supplier"), ("PART", "C40", "Part"), ("PRICE", "N11.2", "Price"), ("PRICE_PER", "I", "for this many units"),
    ("DAYS", "I", "Days from order to arrival")], [(["SUPPLIER"], "SUPPLIERS", ["SUPPLIER"]), (["PART"], "PARTS", ["PART"])])
add_table("PURCHASES", "MM", "transaction", "Purchases: from the day the shop asks to the day it is due", ["PURCHASE"], [
    ("PURCHASE", "C10", "Purchase"), ("SUPPLIER", "C10", "Supplier"), ("PLANT", "C4", "Plant it comes to"),
    ("ASKED", "D", "Day the shop asked for it"), ("ORDERED", "D", "Day it was ordered; empty until then", True),
    ("DUE", "D", "Day it should arrive")], [(["SUPPLIER"], "SUPPLIERS", ["SUPPLIER"]), (["PLANT"], "PLANTS", ["PLANT"])])
add_table("PURCH_LINES", "MM", "transaction", "The lines of a purchase", ["PURCHASE", "LINE"], [
    ("PURCHASE", "C10", "Purchase"), ("LINE", "I", "Line"), ("PART", "C40", "Part"), ("QTY", "N15.3", "How many"),
    ("PRICE", "N11.2", "Price agreed"), ("PRICE_PER", "I", "for this many units")],
    [(["PURCHASE"], "PURCHASES", ["PURCHASE"]), (["PART"], "PARTS", ["PART"])])
add_table("BILLS", "MM", "transaction", "Bills: what suppliers ask us to pay", ["BILL"], [
    ("BILL", "C10", "Bill"), ("SUPPLIER", "C10", "Who sent it"), ("DAY", "D", "Day it came")],
    [(["SUPPLIER"], "SUPPLIERS", ["SUPPLIER"])])
add_table("BILL_LINES", "MM", "transaction", "The lines of a bill, each for a line of a purchase", ["BILL", "LINE"], [
    ("BILL", "C10", "Bill"), ("LINE", "I", "Line"), ("PURCHASE", "C10", "Purchase"), ("PURCH_LINE", "I", "Its line"),
    ("QTY", "N15.3", "How many they bill"), ("AMOUNT", "N15.2", "What they ask for it")],
    [(["BILL"], "BILLS", ["BILL"]), (["PURCHASE", "PURCH_LINE"], "PURCH_LINES", ["PURCHASE", "LINE"])])

# ---- customers and sales, in our own names
for sap_name in ("BUT000", "KNA1", "KNB1", "KNVV", "KONH", "KONP", "VBAK", "VBAP", "VBEP", "VBFA", "LIKP", "LIPS", "VBRK", "VBRP"):
    del T[sap_name]
add_table("CHANNELS", "SD", "config", "Channels: the ways we sell", ["CHANNEL"], [
    ("CHANNEL", "C9", "DIRECT, ONLINE or WHOLESALE"), ("NAME", "C20", "Name"), ("SHIPPING", "N11.2", "What an order pays for shipping")])
add_table("OUTLETS", "SD", "config", "Outlets: where we sell. Each belongs to one channel", ["OUTLET"], [
    ("OUTLET", "C9", "Outlet"), ("NAME", "C20", "Name"), ("CHANNEL", "C9", "Its channel")], [(["CHANNEL"], "CHANNELS", ["CHANNEL"])])
add_table("SALESTAX", "SD", "config", "Sales tax by the customer's state", ["STATE"], [
    ("STATE", "C3", "State"), ("PERCENT", "N5.2", "Percent of the sale; 0 where there is none"), ("FROM_DAY", "D", "First day it counts")])
add_table("PRICES", "SD", "master", "Prices: what one piece costs in a channel", ["CHANNEL", "PART"], [
    ("CHANNEL", "C9", "Channel"), ("PART", "C40", "Part"), ("PRICE", "N11.2", "Price of one"), ("FROM_DAY", "D", "First day it counts")],
    [(["CHANNEL"], "CHANNELS", ["CHANNEL"]), (["PART"], "PARTS", ["PART"])])
add_table("CUSTOMERS", "SD", "master", "Customers: who buys from us", ["CUSTOMER"], [
    ("CUSTOMER", "C10", "Customer"), ("NAME", "C40", "Name"), ("KIND", "C8", "FAMILY, WEB, COUNTER, GUIDE, MARINA, SHOP or CAMP"),
    ("STREET", "C35", "Street"), ("CITY", "C25", "City"), ("STATE", "C3", "State"), ("ZIP", "C10", "Zip code"),
    ("PAY_DAYS", "I", "Days to pay a wholesale invoice; empty for who can't buy wholesale", True),
    ("CREDITLIMIT", "N15.2", "The most they may owe us; empty for who can't buy wholesale", True), ("ADDED", "D", "Day they were added")],
    [(["STATE"], "SALESTAX", ["STATE"])])
add_table("ORDERS", "SD", "transaction", "Orders: who ordered, where, and the day they want it", ["SALESORDER"], [
    ("SALESORDER", "C10", "Sales order"), ("CUSTOMER", "C10", "Customer"), ("OUTLET", "C9", "Where it was taken"),
    ("PLANT", "C4", "Plant that sends it"), ("DAY", "D", "Day it came in"), ("WANTED", "D", "Day the customer wants it"),
    ("THEIR_NO", "C20", "The customer's own order number, if they gave one", True), ("SHIPPING", "N11.2", "Shipping charged"),
    ("CREDIT", "C8", "Wholesale credit check: PASSED, BLOCKED, or RELEASED after a block; else empty", True)],
    [(["CUSTOMER"], "CUSTOMERS", ["CUSTOMER"]), (["OUTLET"], "OUTLETS", ["OUTLET"]), (["PLANT"], "PLANTS", ["PLANT"])])
add_table("ORDER_LINES", "SD", "transaction", "The lines of an order", ["SALESORDER", "LINE"], [
    ("SALESORDER", "C10", "Sales order"), ("LINE", "I", "Line"), ("PART", "C40", "Part"), ("QTY", "N15.3", "How many"),
    ("PRICE", "N11.2", "Price agreed for one"), ("FOR_LINE", "I", "For an option: the line of the boat it goes on", True)],
    [(["SALESORDER"], "ORDERS", ["SALESORDER"]), (["PART"], "PARTS", ["PART"]),
     (["FOR_LINE", "SALESORDER"], "ORDER_LINES", ["LINE", "SALESORDER"])])
add_table("INVOICES", "SD", "transaction", "Invoices: what we ask a customer to pay, one for a whole order", ["INVOICE"], [
    ("INVOICE", "C10", "Invoice, and its number in the journal"), ("SALESORDER", "C10", "The order it bills"), ("DAY", "D", "Day it was sent"),
    ("TAX", "N15.2", "Sales tax charged")], [(["SALESORDER"], "ORDERS", ["SALESORDER"])])

# ---- production, in our own names
for sap_name in ("CRHD", "STKO", "MAST", "STPO", "PLKO", "MAPL", "PLPO", "AUFK", "AFKO", "AFPO", "RESB", "AFVC", "AFRU"):
    del T[sap_name]
add_table("ERGS", "PP", "master", "Ergs: places where a crew turns inputs into an output", ["ERG"], [
    ("ERG", "C12", "Erg"), ("NAME", "C40", "Name"), ("PLANT", "C4", "Plant"), ("KIND", "C8", "Kind of work"),
    ("SPOTS", "I", "Jobs it can hold at once"), ("HOURS", "N5.2", "Hours open a day"),
    ("SKILL", "C40", "Skill the crew needs"), ("TOOLS", "C40", "Main tools"), ("COSTCENTER", "C10", "Cost center")],
    [(["PLANT"], "PLANTS", ["PLANT"]), (["COSTCENTER"], "COSTCENTERS", ["COSTCENTER"])])
add_table("BOMS", "PP", "master", "BOMs: how one thing is made in one plant", ["BOM"], [
    ("BOM", "C8", "BOM"), ("PART", "C40", "What it makes"), ("PLANT", "C4", "Plant"),
    ("VERSION", "I", "Version, 1 for the first"), ("FROM_DAY", "D", "First day a run may use it")],
    [(["PART", "PLANT"], "STOCK", ["PART", "PLANT"])])
add_table("BOM_STEPS", "PP", "master", "The steps of a BOM: from Erg to Erg", ["BOM", "STEP"], [
    ("BOM", "C8", "BOM"), ("STEP", "I", "Step"), ("ERG", "C12", "Erg that does it"), ("WORK", "C40", "What is done"),
    ("MINUTES", "N9.3", "Labor minutes for one"), ("MAKES", "C40", "What it hands to the next step")],
    [(["BOM"], "BOMS", ["BOM"]), (["ERG"], "ERGS", ["ERG"])])
add_table("BOM_LINES", "PP", "master", "What a BOM is made of, and the step that takes each one in", ["BOM", "LINE"], [
    ("BOM", "C8", "BOM"), ("LINE", "I", "Line"), ("PART", "C40", "Part"), ("QTY", "N13.3", "Quantity for one"),
    ("OFFCUT", "N5.2", "Planned offcuts, percent"), ("STEP", "I", "Step that takes it in")],
    [(["BOM", "STEP"], "BOM_STEPS", ["BOM", "STEP"]), (["PART"], "PARTS", ["PART"])])
add_table("RUNS", "PP", "transaction", "Runs: one job in the shop", ["RUN"], [
    ("RUN", "C12", "Run"), ("BOM", "C8", "BOM"), ("QTY", "N15.3", "How many"), ("OPENED", "D", "Day it was opened"),
    ("START_DAY", "D", "Planned start"), ("DUE_DAY", "D", "Planned finish"),
    ("SALESORDER", "C10", "Sales order this boat is built for", True), ("ORDERLINE", "I", "Its line", True)],
    [(["BOM"], "BOMS", ["BOM"]), (["SALESORDER", "ORDERLINE"], "ORDER_LINES", ["SALESORDER", "LINE"])])
add_table("HULLS", "PP", "transaction", "Hull numbers: one for each boat we finish", ["HULL"], [
    ("HULL", "C12", "Hull number"), ("RUN", "C12", "Run that built the boat")], [(["RUN"], "RUNS", ["RUN"])])
add_table("RUN_STEPS", "PP", "transaction", "The steps of a run; the reported columns stay empty until a step is done", ["RUN", "STEP"], [
    ("RUN", "C12", "Run"), ("STEP", "I", "Step"), ("DONE_DAY", "D", "Day it was done", True),
    ("MINUTES", "N13.3", "Labor minutes it took", True), ("GOOD", "N15.3", "Good pieces", True),
    ("SCRAP", "N15.3", "Scrapped pieces", True), ("REPORT", "C10", "Report number, named in the journal", True)],
    [(["RUN"], "RUNS", ["RUN"])])
add_table("RUN_PARTS", "PP", "transaction", "The parts set aside for a run", ["RUN", "LINE"], [
    ("RUN", "C12", "Run"), ("LINE", "I", "Line"), ("PART", "C40", "Part"), ("QTY", "N15.3", "Quantity needed, with offcuts"),
    ("STEP", "I", "Step that takes it in")], [(["RUN"], "RUNS", ["RUN"]), (["PART"], "PARTS", ["PART"])])
add_table("MOVES", "MM", "transaction", "Moves: a part going on or off the shelf", ["MOVE", "LINE"], [
    ("MOVE", "C10", "Move"), ("LINE", "I", "Line"), ("DAY", "D", "Day"),
    ("KIND", "C8", "OPENING, BOUGHT, BUILT, USED, SHIPPED or TRUCKED"), ("PART", "C40", "Part"), ("PLANT", "C4", "Plant"),
    ("PLACE", "C4", "Place"), ("QTY", "N15.3", "Quantity: plus onto the shelf, minus off it"),
    ("VALUE", "N15.2", "At standard cost, with the same sign"), ("PURCHASE", "C10", "Purchase it came on", True),
    ("PURCH_LINE", "I", "Its line", True), ("RUN", "C12", "Run that used it or built it", True),
    ("SALESORDER", "C10", "Order it was sent for", True), ("ORDERLINE", "I", "Its line", True)],
    [(["PART", "PLANT"], "STOCK", ["PART", "PLANT"]), (["RUN"], "RUNS", ["RUN"]),
     (["PURCHASE", "PURCH_LINE"], "PURCH_LINES", ["PURCHASE", "LINE"]), (["SALESORDER", "ORDERLINE"], "ORDER_LINES", ["SALESORDER", "LINE"])])

# ---- people and pay, in our own names. Who may read which: PEOPLE.md
add_table("PEOPLE", "HR", "master", "People: everyone who works here", ["PERSON"], [
    ("PERSON", "C6", "Person"), ("NAME", "C40", "Name"), ("JOB", "C40", "Job"), ("TEAM", "C6", "OFFICE or FLOOR"),
    ("PLANT", "C4", "Plant; empty for the Bend office", True), ("COSTCENTER", "C10", "Home cost center"),
    ("BOSS", "C6", "Who they report to", True), ("FIRST_DAY", "D", "First day"),
    ("LAST_DAY", "D", "Last day; empty for people who stay", True)], [(["PLANT"], "PLANTS", ["PLANT"]), (["COSTCENTER"], "COSTCENTERS", ["COSTCENTER"]), (["BOSS"], "PEOPLE", ["PERSON"])])
add_table("SKILLS", "HR", "master", "The kinds of Erg a person is trained for", ["PERSON", "KIND"], [
    ("PERSON", "C6", "Person"), ("KIND", "C8", "Kind of work, as in ERGS"), ("SIGNED_OFF", "D", "Day they were signed off")],
    [(["PERSON"], "PEOPLE", ["PERSON"])])
add_table("RUN_CREW", "HR", "transaction", "Who did each step of a run", ["RUN", "STEP"], [
    ("RUN", "C12", "Run"), ("STEP", "I", "Step"), ("PERSON", "C6", "Person")],
    [(["RUN", "STEP"], "RUN_STEPS", ["RUN", "STEP"]), (["PERSON"], "PEOPLE", ["PERSON"])])
add_table("TIMECARDS", "HR", "transaction", "Hours by person, day and kind of time", ["PERSON", "DAY", "KIND"], [
    ("PERSON", "C6", "Person"), ("DAY", "D", "Day"), ("KIND", "C8", "WORK, EXTRA, HOLIDAY, VACATION or SICK"),
    ("HOURS", "N5.2", "Hours")], [(["PERSON"], "PEOPLE", ["PERSON"])])
add_table("PAYRATES", "HR", "master", "PRIVATE: what a person is paid, and their tax choices, from a day on", ["PERSON", "FROM_DAY"], [
    ("PERSON", "C6", "Person"), ("FROM_DAY", "D", "First day it counts"), ("PER", "C4", "HOUR or YEAR"),
    ("RATE", "N11.2", "Dollars"), ("FILING", "C8", "Tax filing: SINGLE or MARRIED"), ("ALLOWANCES", "I", "Oregon allowances")],
    [(["PERSON"], "PEOPLE", ["PERSON"])])
add_table("PAYRULES", "HR", "config", "Taxes and insurance on pay: the rate, who pays, and the source", ["RULE"], [
    ("RULE", "C8", "Rule"), ("NAME", "C40", "Name"), ("PAID_BY", "C8", "PERSON (held back) or COMPANY (on top)"),
    ("PER", "C8", "PAY percent, HOUR or MONTH dollars, TABLE formula"), ("RATE", "N9.4", "Rate"),
    ("CEILING", "N11.2", "Pay a year it stops at", True), ("APPLIES_TO", "C8", "Who it covers"),
    ("ACCOUNT", "C6", "Account it goes to"), ("SOURCE", "C80", "Where the rate comes from")], [(["ACCOUNT"], "ACCOUNTS", ["ACCOUNT"])])
add_table("PAYRUNS", "HR", "transaction", "Pay runs: twice a month, everyone at once", ["PAYRUN"], [
    ("PAYRUN", "C8", "Pay run"), ("FIRST_DAY", "D", "First day it pays for"), ("LAST_DAY", "D", "Last day it pays for"),
    ("PAY_DAY", "D", "Day the money goes out")])
add_table("PAYLINES", "HR", "transaction", "PRIVATE: the lines of each pay slip", ["PAYRUN", "PERSON", "LINE"], [
    ("PAYRUN", "C8", "Pay run"), ("PERSON", "C6", "Person"), ("LINE", "I", "Line"),
    ("KIND", "C8", "A kind of time (TIMECARDS) or a rule (PAYRULES)"), ("HOURS", "N7.2", "Hours, on time lines", True),
    ("AMOUNT", "N11.2", "Dollars")], [(["PAYRUN"], "PAYRUNS", ["PAYRUN"]), (["PERSON"], "PEOPLE", ["PERSON"])])

# ---- the books: equipment and the entries
add_table("EQUIPMENT", "FI", "master", "The machines and vehicles the shop owns", ["ITEM"], [
    ("ITEM", "C6", "Item"), ("NAME", "C40", "What it is"), ("COSTCENTER", "C10", "Cost center that uses it"),
    ("FROM_DAY", "D", "Day it came on the books"), ("WORTH", "N11.2", "What it was worth that day"),
    ("YEARS", "I", "Years it has left from that day")], [(["COSTCENTER"], "COSTCENTERS", ["COSTCENTER"])])
add_table("ENTRIES", "FI", "transaction", "Entries: one event in the books", ["ENTRY"], [
    ("ENTRY", "C10", "Entry; an invoice's entry has the invoice's number"), ("DAY", "D", "Day"),
    ("KIND", "C10", "What happened: MOVE, HOURS, INVOICE, BILL, PAID, RECEIVED and so on"),
    ("SOURCE", "C12", "The paper it came from, or the month or year it is for", True), ("MADE_BY", "C10", "What wrote it")])
add_table("ENTRY_LINES", "FI", "transaction", "The lines of an entry, which add up to zero", ["ENTRY", "LINE"], [
    ("ENTRY", "C10", "Entry"), ("LINE", "I", "Line"), ("ACCOUNT", "C6", "Account"),
    ("AMOUNT", "N15.2", "Dollars: plus is a debit, minus a credit"), ("QTY", "N15.3", "How many, with a sign", True),
    ("PART", "C40", "Part it is about", True), ("PLANT", "C4", "Plant it is about", True), ("COSTCENTER", "C10", "Cost center", True),
    ("RUN", "C12", "Run", True), ("SALESORDER", "C10", "Order, and so the customer", True),
    ("PURCHASE", "C10", "Purchase, and so the supplier", True), ("PURCH_LINE", "I", "Its line", True),
    ("BILL", "C10", "Bill we owe or pay", True), ("SETTLED_BY", "C10", "Entry that settled it; empty while it is open", True)],
    [(["ENTRY"], "ENTRIES", ["ENTRY"]), (["ACCOUNT"], "ACCOUNTS", ["ACCOUNT"]), (["PART"], "PARTS", ["PART"]), (["PLANT"], "PLANTS", ["PLANT"]),
     (["COSTCENTER"], "COSTCENTERS", ["COSTCENTER"]), (["RUN"], "RUNS", ["RUN"]), (["SALESORDER"], "ORDERS", ["SALESORDER"]),
     (["PURCHASE", "PURCH_LINE"], "PURCH_LINES", ["PURCHASE", "LINE"]), (["BILL"], "BILLS", ["BILL"]), (["SETTLED_BY"], "ENTRIES", ["ENTRY"])])

ORDER = list(T)     # every table comes after those it points at
