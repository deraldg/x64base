#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: metadata
# owns: what the creamery's app looks like: its pages, buttons, menu and input forms
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""The screens, menu and input forms of the creamery's app, as rows. ltc_app.py writes them, with the kit's app_maker.py.

The words people read are all here and in ltc_app_reports.py. The rows' columns are explained in
dottalkpp/data/apps/README.md (screens and menu) and gui/uidef/uidef_work.hpp (input forms).
"""
from __future__ import annotations

import ltc_schema  # noqa: F401  (puts the kit on the path)
from company_kit import app_maker

TITLE = "Long Tom Creamery, yogurt and cheese near Veneta, Oregon (a made-up company)"

# ------------------------------------------------------------------ the pages
# (id, tab, list, buttons, [(id, tab, list below)]). A list starting V_ or R_ is one of ltc_app_reports.py; any other is a table,
# which can be edited on the page. A button is an input form's id.
STORES = ["NEWORDER", "LOAD", "INVOICE", "COLLECT"]
_order = lambda p: [(p + "_LINES", "Asked and sent", "V_ORDER_LINES"), (p + "_BATCHES", "Batches on the truck", "V_ORDER_BATCHES"), (p + "_MONEY", "In the books", "V_ORDER_BOOKS")]  # noqa: E731
TODAY = ("TODAY", "Today", "V_TODO", ["LAB", "MILK", "VAT", "WORK", "LOAD", "INVOICE", "ARRIVED", "THROW", "RECALL"], [])
SECTIONS = [
    ("MILKVATS", "Milk and vats", [
        ("COVER", "What to make next", "V_COVER", ["VAT", "WORK"], [("CV_BATCHES", "Its batches here", "V_PART_BATCHES")]),
        ("VATS", "Vats", "V_RUNS", ["VAT", "WORK", "SHEET"], [
            ("VA_STEPS", "Steps, Erg by Erg", "V_RUN_STEPS"), ("VA_PARTS", "What it takes", "V_RUN_PARTS"), ("VA_BATCHES", "Batches in and out", "V_RUN_BATCHES")]),
        ("MILKIN", "Milk", "V_MILK", ["MILK"], [("MI_INTO", "Vats it went into", "V_MILK_INTO")]),
        ("COOKBOOK", "Cookbook", "V_COOKBOOK", ["VAT"], [("CK_STEPS", "Steps", "V_BOM_STEPS"), ("CK_PARTS", "What goes in", "V_BOM_PARTS")])]),
    ("COLDROOM", "Cold room", [
        ("BATCHES", "Batches", "V_BATCHES", ["LAB", "THROW", "RECALL"], [("BA_WENT", "Stores that got some", "V_WENT_TO"), ("BA_OF", "Whose milk is in it", "V_MADE_OF")]),
        ("SHELF", "On the shelf", "V_SHELF", ["BUY", "THROW"], [("SH_MOVES", "In and out", "V_MOVES"), ("SH_OFFERS", "Who sells it", "V_OFFERS")])]),
    ("STORES", "Stores", [
        ("ORDERS", "Orders", "V_ORDERS", [*STORES, "CREDIT"], _order("OR")),
        ("CUSTOMERS", "Customers", "CUSTOMERS", ["NEWORDER"], [("CU_STANDING", "Every week", "V_STANDING"), ("CU_ORDERS", "Their orders", "V_THEIR_ORDERS")]),
        ("INVOICES", "Invoices", "V_INVOICES", ["INVOICE", "COLLECT", "PAPER"], _order("IN")[:1] + _order("IN")[2:]),
        ("CREDITS", "Expired tubs", "V_CREDITS", ["CREDIT"], []),
        ("PRICES", "Prices", "V_PRICES", ["NEWORDER"], [])]),
    ("BUYING", "Buying", [
        ("PURCHASES", "Purchases", "V_PURCHASES", ["BUY", "MILK", "ARRIVED", "BILL", "PAYBILL"], [("PU_LINES", "What is on it", "V_PURCHASE_LINES")]),
        ("BILLS", "Bills", "V_BILLS", ["BILL", "PAYBILL"], []),
        ("SUPPLIERS", "Farms and suppliers", "SUPPLIERS", ["BUY", "MILK"], [("SU_SELL", "What they sell us", "V_THEY_SELL"), ("SU_BUYS", "What we ordered", "V_THEIR_PURCHASES")])]),
    ("BOOKS", "The books", [
        ("ENTRIES", "What happened", "V_ENTRIES", [], [("EN_LINES", "Its lines", "V_ENTRY_LINES")]),
        ("ACCOUNTS", "Accounts", "V_ACCOUNTS", [], [("AC_LINES", "What went into it", "V_ACCOUNT_LINES")]),
        ("EQUIPMENT", "Equipment", "V_EQUIPMENT", [], [])]),
    ("PEOPLE", "People", [
        ("CREW", "Who works here", "V_PEOPLE", [], [("CR_WORK", "Steps they did", "V_THEIR_WORK"), ("CR_SKILLS", "Signed off for", "V_SKILLS"), ("CR_TIME", "Hours in 2025", "V_TIME")])]),
    ("REPORTS", "Reports", [
        ("RP_SALES", "Sales by product", "R_SALES", [], []),
        ("RP_PROFIT", "Profit and loss", "R_PROFIT", [], []),
        ("RP_OWNS", "What we own and owe", "R_OWNS", [], []),
        ("RP_CASH", "Cash by month", "R_CASH", [], []),
        ("RP_MILK", "Milk by month", "R_MILK", [], []),
        ("RP_FARMS", "Farms", "R_FARMS", [], []),
        ("RP_THROWN", "Thrown out", "R_THROWN", [], []),
        ("RP_LAB", "Lab results", "R_LAB", [], []),
        ("RP_SHORT", "Who got too little", "R_SHORT", [], []),
        ("RP_THEY_OWE", "Who owes us", "R_THEY_OWE", [], []),
        ("RP_WE_OWE", "Whom we owe", "R_WE_OWE", [], []),
        ("RP_ERGS", "Hours by Erg", "R_ERGS", [], [])]),
]
TIES = {**app_maker.TIES, "SALESORDER": [*app_maker.TIES["SALESORDER"], "V_ORDER_BATCHES"], "PART": [*app_maker.TIES["PART"], "V_PART_BATCHES"],
        "BATCH": ["V_MILK_INTO", "V_WENT_TO", "V_MADE_OF"], "RUN": [*app_maker.TIES["RUN"], "V_RUN_BATCHES"], "CUSTOMER": [*app_maker.TIES["CUSTOMER"], "V_STANDING"]}
HIDDEN = {"V_TODO": ["BATCH", "RUN", "SALESORDER", "PURCHASE", "SUPPLIER"]}

# ------------------------------------------------------------------ the input forms
# id: (title, button on the form, button on a page, what it does, [(field, caption, kind, choices, take, preset, needed, help)])
DAY = ("DAY", "Day", "date", "", "", "", "", "Leave it empty for the next open day in the books")
_on = lambda choices, caption="Order": ("ORDER", caption, "choice", choices, "SALESORDER", "", "Y", "")  # noqa: E731
_goods = lambda n, needed, choices, note="": [(f"PART{n}", "What" if n == 1 else "And", "choice", choices, "PART" if needed else "", "", needed, note),  # noqa: E731
                                              (f"QTY{n}", "How many", "number", "", "", "", needed, "")]
FORMS = {
    "MILK": ("Take the milk in", "It is in the tank", "Take milk in", "A farm's milk goes into the tank as a batch of its own, so that any tub can be traced back to it. We owe the farm for it from now on.", [
        ("FARM", "Farm", "choice", "C_FARMS", "SUPPLIER", "", "Y", ""), ("POUNDS", "Pounds on the scale", "number", "", "", "", "", "Leave it empty for what was asked for, or that farm's usual pickup"), DAY]),
    "VAT": ("Start a vat", "Start it", "Start a vat", "Opens a vat sheet: a copy of the recipe for a whole vat. Nothing is taken off the shelf until its first step is done.", [
        ("PART", "What to make", "choice", "C_PRODUCTS", "PART", "", "Y", "The one that runs out first is on top"), DAY]),
    "WORK": ("Do the next step", "Report it done", "Do the next step", "Takes what the step needs, the oldest batch first, and books the hours. The last step puts the tubs in the cold room and a sample in the lab.", [
        ("RUN", "Vat sheet", "choice", "C_RUNS", "RUN", "", "Y", ""), ("PERSON", "Who did it", "choice", "C_CREW", "", "", "", "Leave it empty for whoever is signed off for that Erg"),
        ("MINUTES", "Minutes it took", "number", "", "", "", "", "Leave it empty for the time in the recipe"),
        ("LOST", "Lost on the way", "number", "", "", "", "", "Tubs, cups or wheels, counted at the last step"), DAY]),
    "LAB": ("Write the lab answer", "Write it down", "Lab answer", "Until the lab has passed a batch, nothing of it may leave. A batch that failed is thrown out at once.", [
        ("BATCH", "Batch", "choice", "C_SAMPLES", "BATCH", "", "Y", ""), ("FAILED", "It failed", "check", "", "", "", "", "Leave it empty when the lab passed it"), DAY]),
    "THROW": ("Throw out what is too old", "Throw it out", "Throw out old", "Everything past its last good day leaves the tank and the cold room. Try it first to see what that is.", [DAY]),
    "RECALL": ("Follow one bad tub", "Follow it", "Recall", "From the number on a tub back to the milk, and on to every store that has something made from that milk. Changes nothing.", [
        ("BATCH", "Number on the tub", "choice", "C_BATCHES", "BATCH", "", "Y", "")]),
    "NEWORDER": ("New order", "Take the order", "New order", "For their standing order, pick only the store. The credit check is done here: over what we agreed, the order waits.", [
        ("CUSTOMER", "Store", "choice", "C_STORES", "CUSTOMER", "", "Y", ""),
        *[f for n in (1, 2, 3) for f in _goods(n, "", "C_GOODS", "Leave all of these empty for their standing order" if n == 1 else "")],
        ("WANTED", "Wanted on", "date", "", "", "", "", "Leave it empty for their next truck"), ("THEIR_NO", "Their own number", "text", "", "", "", "", "If they gave one"), DAY]),
    "LOAD": ("Load the truck", "It has left", "Load the truck", "Whole cases of what may leave, the oldest batch first. What is not there is dropped from the order.", [_on("C_LOAD"), DAY]),
    "INVOICE": ("Send the invoice", "Send it", "Send invoice", "For what was sent, not for what was ordered. The invoice opens in your browser, to print.", [_on("C_INVOICE"), DAY]),
    "COLLECT": ("Take the payment", "It is paid", "Take payment", "What is left on the invoice, less credits, goes into the bank.", [_on("C_COLLECT"), DAY]),
    "CREDIT": ("Credit for expired tubs", "Give it", "Expired tubs", "A store has four weeks to sell a tub. What expired on its shelf comes off the oldest invoice it has not paid.", [
        _on("C_OLD", "They came with order"), ("PART", "What", "choice", "C_YOGURTS", "", "", "Y", ""), ("QTY", "How many", "number", "", "", "", "Y", ""), DAY]),
    "BUY": ("Order supplies", "Order them", "Order supplies", "Culture, tubs, lids, honey and berries, at the price each supplier offers. Milk comes by itself.", [
        *_goods(1, "Y", "C_BUYABLE"), *_goods(2, "", "C_BUYABLE"), *_goods(3, "", "C_BUYABLE"), DAY]),
    "ARRIVED": ("Supplies arrived", "They are here", "Supplies arrived", "The whole purchase goes on the shelf. We owe the supplier for it, though the bill comes later.", [
        ("PURCHASE", "Purchase", "choice", "C_ARRIVE", "PURCHASE", "", "Y", ""), DAY]),
    "BILL": ("The bill came", "Book it", "Bill came", "For what arrived, at the price agreed.", [("PURCHASE", "Purchase", "choice", "C_BILL", "PURCHASE", "", "Y", ""), DAY]),
    "PAYBILL": ("Pay a bill", "Pay it", "Pay a bill", "The money leaves the bank.", [("BILL", "Bill", "choice", "C_PAY", "BILL", "", "Y", ""), DAY]),
    "PAPER": ("Print an invoice", "Show it", "Print invoice", "Opens the invoice in your browser, to print. Changes nothing.", [("INVOICE", "Invoice", "choice", "C_PAPER", "INVOICE", "", "Y", "")]),
    "SHEET": ("Print a vat sheet", "Show it", "Print vat sheet", "The paper that hangs on the vat. Opens in your browser. Changes nothing.", [("RUN", "Vat sheet", "choice", "C_SHEETS", "RUN", "", "Y", "")]),
}


def menus(do, line):
    """The company's own menus, between Edit and Go to. do(form, shortcut key) is a line of a menu."""
    return [
        ("&Make", [do("MILK", "Ctrl+M"), do("VAT"), do("WORK", "Ctrl+W"), line, do("LAB", "Ctrl+L"), do("THROW"), do("RECALL"), line, do("SHEET")]),
        ("&Stores", [do("NEWORDER", "Ctrl+N"), do("LOAD"), do("INVOICE"), do("COLLECT"), line, do("CREDIT"), line, do("PAPER")]),
        ("&Buy", [do("BUY"), do("ARRIVED"), line, do("BILL"), do("PAYBILL")])]
