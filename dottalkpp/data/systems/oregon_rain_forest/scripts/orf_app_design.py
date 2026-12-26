#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: metadata
# owns: what the boat company's app looks like: its pages, buttons, menu and input forms
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""The screens, menu and input forms of the boat company's app, as rows. orf_app.py writes them, with the kit's app_maker.py.

The words people read are all here and in orf_app_reports.py. The rows' columns are explained in
dottalkpp/data/apps/README.md (screens and menu) and gui/uidef/uidef_work.hpp (input forms).
"""
from __future__ import annotations

import orf_schema  # noqa: F401  (puts the kit on the path)
from company_kit.app_maker import TIES  # noqa: F401  (the boats need no other)

TITLE = "Oregon Rain Forest LLC, small boats for Oregon's waters (a made-up company)"

# ------------------------------------------------------------------ the pages
# (id, tab, list, buttons, [(id, tab, list below)]). A list starting V_ or R_ is one of orf_app_reports.py; any other is a table,
# which can be edited on the page. A button is an input form's id.
SELL, SHOP = ["NEWORDER", "DEPOSIT", "OPEN", "WORK", "DELIVER", "INVOICE", "COLLECT"], ["WORK", "MAKE", "TRUCK", "TRAVELER"]
_order = lambda p: [(p + "_LINES", "What is on it", "V_ORDER_LINES"), (p + "_STEPS", "Steps, Erg by Erg", "V_ORDER_STEPS"),  # noqa: E731
                    (p + "_PARTS", "Parts", "V_ORDER_PARTS"), (p + "_MONEY", "In the books", "V_ORDER_BOOKS")]
TODAY = ("TODAY", "Today", "V_TODO", ["NEWORDER", "DEPOSIT", "CHECK", "BUYMISSING", "OPEN", "WORK", "DELIVER", "INVOICE", "COLLECT"], _order("TD"))
SECTIONS = [
    ("SELLING", "Selling", [
        ("ORDERS", "Orders", "V_ORDERS", SELL, _order("OR")),
        ("CUSTOMERS", "Customers", "CUSTOMERS", ["NEWCUSTOMER", "NEWORDER"], [("CU_ORDERS", "Their orders", "V_THEIR_ORDERS")]),
        ("INVOICES", "Invoices", "V_INVOICES", ["INVOICE", "COLLECT", "PAPER"], _order("IN")[:1] + _order("IN")[3:]),
        ("PRICES", "Prices", "V_PRICES", ["NEWORDER"], [])]),
    ("SHOP", "The shop", [
        ("QUEUE", "What waits at each Erg", "V_QUEUE", SHOP, [("QU_WAIT", "Waiting here", "V_WAITING")]),
        ("TRAVELERS", "Travelers", "V_RUNS", SHOP, [("TR_STEPS", "Steps, Erg by Erg", "V_RUN_STEPS"), ("TR_PARTS", "Parts", "V_RUN_PARTS")]),
        ("COOKBOOK", "Cookbook", "V_COOKBOOK", ["MAKE"], [("CK_STEPS", "Steps", "V_BOM_STEPS"), ("CK_PARTS", "Parts", "V_BOM_PARTS")]),
        ("HULLS", "Boats built", "V_HULLS", [], [])]),
    ("PARTS", "Parts", [
        ("SHELF", "On the shelf", "V_SHELF", ["BUY", "MAKE", "TRUCK"], [("SH_MOVES", "In and out", "V_MOVES"), ("SH_OFFERS", "Who sells it", "V_OFFERS")]),
        ("PURCHASES", "Purchases", "V_PURCHASES", ["BUY", "ARRIVED", "BILL", "PAYBILL"], [("PU_LINES", "What is on it", "V_PURCHASE_LINES")]),
        ("BILLS", "Bills", "V_BILLS", ["BILL", "PAYBILL"], []),
        ("SUPPLIERS", "Suppliers", "SUPPLIERS", ["BUY"], [("SU_SELL", "What they sell us", "V_THEY_SELL"), ("SU_BUYS", "What we ordered", "V_THEIR_PURCHASES")])]),
    ("BOOKS", "The books", [
        ("ENTRIES", "What happened", "V_ENTRIES", [], [("EN_LINES", "Its lines", "V_ENTRY_LINES")]),
        ("ACCOUNTS", "Accounts", "V_ACCOUNTS", [], [("AC_LINES", "What went into it", "V_ACCOUNT_LINES")]),
        ("EQUIPMENT", "Equipment", "V_EQUIPMENT", [], [])]),
    ("PEOPLE", "People", [
        ("CREW", "Who works here", "V_PEOPLE", [], [("CR_WORK", "Steps they did", "V_THEIR_WORK"), ("CR_SKILLS", "Signed off for", "V_SKILLS"), ("CR_TIME", "Hours in 2025", "V_TIME")])]),
    ("REPORTS", "Reports", [
        ("RP_BOATS", "Sales by boat", "R_BOATS", [], []),
        ("RP_PROFIT", "Profit and loss", "R_PROFIT", [], []),
        ("RP_OWNS", "What we own and owe", "R_OWNS", [], []),
        ("RP_CASH", "Cash by month", "R_CASH", [], []),
        ("RP_THEY_OWE", "Who owes us", "R_THEY_OWE", [], []),
        ("RP_WE_OWE", "Whom we owe", "R_WE_OWE", [], []),
        ("RP_TO_BUY", "Parts to buy or make", "R_TO_BUY", [], []),
        ("RP_COMING", "Parts on their way", "R_COMING", [], []),
        ("RP_LATE", "Late boats", "R_LATE", [], []),
        ("RP_GUESS", "Forecast and orders", "R_GUESS", [], []),
        ("RP_ERGS", "Hours by Erg", "R_ERGS", [], [])]),
]

# ------------------------------------------------------------------ the input forms
# id: (title, button on the form, button on a page, what it does, [(field, caption, kind, choices, take, preset, needed, help)])
DAY = ("DAY", "Day", "date", "", "", "", "", "Leave it empty for the next open day in the books")
_on = lambda choices, caption="Order": ("ORDER", caption, "choice", choices, "SALESORDER", "", "Y", "")  # noqa: E731
FORMS = {
    "NEWORDER": ("New order", "Take the order", "New order", "Writes the order at today's prices. Nothing is promised to the shop until the deposit is in.", [
        ("CUSTOMER", "Customer", "choice", "C_CUSTOMERS", "CUSTOMER", "", "Y", "Not in the list? Add them first, with New customer"),
        ("BOAT", "Boat", "choice", "C_BOATS", "", "", "Y", ""),
        ("OUTLET", "Taken at", "choice", "C_OUTLETS", "", "", "", "Leave it empty for the counter of the plant that builds the boat"),
        ("WANTED", "Wanted by", "date", "", "", "", "", "Leave it empty for six weeks from now"),
        ("TRAILER", "With its trailer", "check", "", "", "", "", ""),
        ("MOTOR", "With its motor", "check", "", "", "", "", ""),
        ("OPTION1", "Option", "choice", "C_OPTIONS", "", "", "", ""),
        ("OPTION2", "Another option", "choice", "C_OPTIONS", "", "", "", ""),
        ("GEAR", "Gear", "choice", "C_GEAR", "", "", "", ""),
        ("GEAR_QTY", "How many", "number", "", "", "1", "", ""), DAY]),
    "NEWCUSTOMER": ("New customer", "Add the customer", "New customer", "Someone who buys direct. Wholesale customers need a credit check, which this app does not do.", [
        ("NAME", "Name", "text", "", "", "", "Y", ""), ("STREET", "Street", "text", "", "", "", "Y", ""), ("CITY", "City", "text", "", "", "", "Y", ""),
        ("STATE", "State", "choice", "C_STATES", "", "OR", "Y", "Where we have sales tax set up"), ("ZIP", "Zip code", "text", "", "", "", "Y", ""),
        ("GUIDE", "Is a fishing guide", "check", "", "", "", "", "")]),
    "DEPOSIT": ("Take the deposit", "Take the deposit", "Take deposit", "30 percent of the order goes into the bank. The company owes the customer a boat for it until the invoice.", [_on("C_DEPOSIT"), DAY]),
    "CHECK": ("Are the parts there?", "Look", "Check parts", "Compares what the order still needs with the shelf, less what other boats were promised. Changes nothing.", [_on("C_UNSENT")]),
    "BUYMISSING": ("Order the parts that are missing", "Order them", "Order missing parts", "A purchase for each supplier, for what is short and not on its way yet.", [_on("C_UNSENT", "For order"), DAY]),
    "OPEN": ("Open the traveler", "Open it", "Open traveler", "Starts the boat: a copy of its recipe goes to the first Erg.", [_on("C_OPEN"), DAY]),
    "WORK": ("Do the next step", "Report it done", "Do the next step", "Takes the step's parts off the shelf, and books the hours. The last step puts the boat on the shelf and gives it its hull number.", [
        ("RUN", "Traveler", "choice", "C_RUNS", "RUN", "", "Y", ""), ("PERSON", "Who did it", "choice", "C_CREW", "", "", "", "Leave it empty for whoever is signed off for that Erg"),
        ("MINUTES", "Minutes it took", "number", "", "", "", "", "Leave it empty for the time in the recipe"), DAY]),
    "DELIVER": ("Deliver the boat", "It is delivered", "Deliver", "The boat and all that goes with it leave the shelf.", [_on("C_DELIVER"), DAY]),
    "INVOICE": ("Send the invoice", "Send it", "Send invoice", "Books the sale and the sales tax, and uses up the deposit. The invoice opens in your browser, to print.", [_on("C_INVOICE"), DAY]),
    "COLLECT": ("Take the payment", "It is paid", "Take payment", "What is left on the invoice goes into the bank.", [_on("C_COLLECT"), DAY]),
    "MAKE": ("Make something for the shelf", "Open its traveler", "Make for the shelf", "Hulls, seats, kits and options. A boat is made for an order.", [
        ("BOM", "What to make", "choice", "C_MAKE", "BOM", "", "Y", ""), ("QTY", "How many", "number", "", "", "1", "Y", "Hulls one at a time"), DAY]),
    "TRUCK": ("Send the truck to Portland", "Send it", "Send the truck", "Medford makes the seats and options for both plants.", [
        ("PART1", "What", "choice", "C_TRUCK", "PART", "", "Y", ""), ("QTY1", "How many", "number", "", "", "1", "Y", ""),
        ("PART2", "And", "choice", "C_TRUCK", "", "", "", ""), ("QTY2", "How many", "number", "", "", "1", "", ""), DAY]),
    "BUY": ("Order parts", "Order them", "Order parts", "A purchase for each supplier, at the price they offer.", [
        ("PLANT", "For the plant in", "choice", "C_PLANTS", "PLANT", "1000", "Y", ""),
        ("PART1", "Part", "choice", "C_BUYABLE", "PART", "", "Y", ""), ("QTY1", "How many", "number", "", "", "", "Y", "In the unit beside the part"),
        ("PART2", "Another part", "choice", "C_BUYABLE", "", "", "", ""), ("QTY2", "How many", "number", "", "", "", "", ""),
        ("PART3", "Another part", "choice", "C_BUYABLE", "", "", "", ""), ("QTY3", "How many", "number", "", "", "", "", ""), DAY]),
    "ARRIVED": ("Parts arrived", "They are here", "Parts arrived", "The whole purchase goes on the shelf. We owe the supplier for it, though the bill comes later.", [
        ("PURCHASE", "Purchase", "choice", "C_ARRIVE", "PURCHASE", "", "Y", ""), DAY]),
    "BILL": ("The bill came", "Book it", "Bill came", "For what arrived, at the price agreed.", [("PURCHASE", "Purchase", "choice", "C_BILL", "PURCHASE", "", "Y", ""), DAY]),
    "PAYBILL": ("Pay a bill", "Pay it", "Pay a bill", "The money leaves the bank.", [("BILL", "Bill", "choice", "C_PAY", "BILL", "", "Y", ""), DAY]),
    "PAPER": ("Print an invoice", "Show it", "Print invoice", "Opens the invoice in your browser, to print. Changes nothing.", [("INVOICE", "Invoice", "choice", "C_PAPER", "INVOICE", "", "Y", "")]),
    "TRAVELER": ("Print a traveler", "Show it", "Print traveler", "The paper that goes through the shop with the job. Opens in your browser. Changes nothing.", [("RUN", "Traveler", "choice", "C_RUNS", "RUN", "", "Y", "")]),
}


def menus(do, line):
    """The company's own menus, between Edit and Go to. do(form, shortcut key) is a line of a menu."""
    return [
        ("&Sell", [do("NEWORDER", "Ctrl+N"), do("NEWCUSTOMER"), line, do("DEPOSIT"), do("DELIVER"), do("INVOICE"), do("COLLECT"), line, do("PAPER")]),
        ("S&hop", [do("CHECK"), do("OPEN"), do("WORK", "Ctrl+W"), line, do("MAKE"), do("TRUCK"), line, do("TRAVELER")]),
        ("&Buy", [do("BUY"), do("BUYMISSING"), do("ARRIVED"), line, do("BILL"), do("PAYBILL")])]
