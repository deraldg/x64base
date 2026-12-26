"""Kit Test Stool Company: the smallest company the kit can run. One plant, one product, six bought parts.

It is a test, not a sample company: it shows that the kit works for something that is not a boat, and it is the shortest list of
the facts a new company must bring. An empty list means the company does not do that. Everything here is made up, prices and
hours included, and nobody has compared them with a real shop. What each fact means: ../../oregon_rain_forest/scripts/orf_company.py.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit import rules  # noqa: E402
from company_kit.taxes_2025 import oregon_business_tax  # noqa: E402

HERE = sys.modules[__name__]

# ---- the company
COMPANY, HQ, STATE = "Kit Test Stool Company", "Salem", "OR"
SHOP = "2000"
PLANTS = [(SHOP, "Salem Stool Shop", "Salem", "OR")]
PLANT_CODES, MAIN_PLANT = {SHOP: "SAL"}, SHOP
PLACES = ("Wood and seats", "Stools")
COST_CENTERS = [("Office", "Owner", None, .4), ("Woodwork", "Stool maker", SHOP, .4), ("Finishing", "Stool maker", SHOP, .2)]
BOOKS_CENTER = PARCEL_CENTER = "Office"
COMPANY_FIELDS, MADE_BY = {}, "STOOLGEN"

# ---- what it sells
STOOL, SEAT = "FG-STOOL", "SF-SEAT"
LINES = {"STOOL": dict(plant=SHOP, base=SEAT, a_year=600, season=[6, 6, 7, 8, 9, 9, 8, 8, 8, 9, 11, 11],
                       last_year=[30, 38, 40, 50, 55, 52, 50, 47, 48, 55, 66, 60], builds={STOOL: 1.0},
                       dealers=0.0, regulars=0.0, goods={}, options={})}
AHEAD, START, OPEN = (10, 20), 4, 2
PLANNED_ON, PLAN_AGAIN = (12, 1), (4, 7, 10)
PRICES = {STOOL: 390.00}
GEAR = {}
SERIALS = serial_number = None      # a stool has no number of its own
WARRANTY_PERCENT = 1.0

# ---- parts and building
BOUGHT = {
    "RM-OAK":    ("PART", "WOOD", "BF", 3.6, "Oak board", "TIMBER", 8.50, 1, 100),
    "RM-DOWEL":  ("PART", "WOOD", "FT", 0.3, "Oak dowel, legs", "TIMBER", 2.20, 1, 100),
    "RM-GLUE":   ("PART", "FINISH", "OZ", 0.06, "Wood glue", "SUPPLY", 30.00, 100, 200),
    "RM-OIL":    ("PART", "FINISH", "OZ", 0.05, "Wood oil", "SUPPLY", 90.00, 100, 200),
    "RM-SANDER": ("PART", "FINISH", "EA", 0.05, "Sanding disc", "SUPPLY", 0.80, 1, 100),
    "RM-FOOT":   ("PART", "FINISH", "EA", 0.02, "Felt foot", "SUPPLY", 0.25, 1, 500),
}
MADE = {
    SEAT: ("MADEPART", "SEATS", "Round seat, glued and turned", 2, [("RM-OAK", 3, 20), ("RM-GLUE", 2, 0)],
           [("WOOD", "Glue and turn seat", 1.5)]),
    STOOL: ("PRODUCT", "STOOLS", "Three-legged oak stool", 3,
            [(SEAT, 1, 0), ("RM-DOWEL", 7, 10), ("RM-GLUE", 1, 0), ("RM-SANDER", 2, 0), ("RM-OIL", 4, 0), ("RM-FOOT", 3, 0)],
            [("WOOD", "Turn legs and join", 2.0), ("FINISH", "Sand and oil", 0.75), ("LOOK", "Sit on it and look", 0.1)]),
}
MADE_AT = {SEAT: [SHOP], STOOL: [SHOP]}
USED_UP = ("RM-SANDER",)
STOCK_ACCOUNT = {"PART": "140000", "MADEPART": "141000", "PRODUCT": "142000", "GOODS": "143000"}
DRYING, RUN_LOT, SENT_BY_TRUCK, TRUCK_COVER = {}, {}, {}, 0
KEEPS = {}      # nothing spoils; try_stools.py also runs a year in which some of it does
PICKUPS, PICKUP_SWING, MADE_FROM, LOSES, TESTED = [], 0.0, {}, {}, {}       # nothing comes unasked, waits for a test or gets lost
STANDING, STANDING_SEASON, STANDING_SWING, STANDING_AHEAD, STANDING_PACK, SENDS_WHAT_IT_HAS = {}, [], 0.0, 0, 1, False      # and no standing orders
AGES, LEFTOVER, ALSO_MAKES, BYPRODUCTS, STANDING_FROM = {}, {}, {}, {}, {}       # nothing has to age, uses up what others leave, or comes out beside something else
TAKES_BACK = {}     # and no credits for what went bad at a customer
OPENING_STOCK = {(SEAT, SHOP): 40}
LABOR_RATE = 35.00

# ---- the Ergs
WORK_CENTERS = [("WOOD", SHOP, "Woodwork", 1), ("FINISH", SHOP, "Finishing", 2), ("LOOK", SHOP, "Inspection", 2)]
ERG_KINDS = {"WOOD": ("WOOD", "Woodworking", "Lathe, clamps"), "FINISH": ("FINISH", "Sanding, oiling", "Sander, rags"),
             "LOOK": ("CHECK", "Trained inspector", "Level floor, checklist")}
ERG_HOURS, ERG_SPOTS = 8.0, {("WOOD", SHOP): 2}
ASSEMBLY = "WOOD"
TAKES_IN = {"FINISH": ["RM-SANDER", "RM-OIL", "RM-FOOT"]}
STEP_TAKES_IN = {}
STEP_MAKES = {"Turn legs and join": "Stool in bare wood", "Sand and oil": "Oiled stool, not looked at"}

# ---- where it sells: over its own counter, to people, and nowhere else
CHANNELS = {"DIRECT": "Direct sales"}
OUTLETS = {"SHOP": ("Shop counter", "DIRECT")}
COUNTER_OUTLET, OUTLET_MIX = {SHOP: "SHOP"}, ({"plant": 1}, {"plant": 1})
TRADE_DESK = WEB = None
COUNTERS, COUNTER_SALES = {}, {}
ONLINE_ORDERS, ONLINE_SEASON, REPEAT_BUYERS, SHIPPING, PARCEL_COST = 0, [0] * 12, 0.0, 0.0, 0.0
DEPOSIT_PERCENT = 30

# ---- who it deals with
SUPPLIERS = {"TIMBER": ("Kit Test Timber", "Eugene", "OR", "97401", 14, "NT30", 1.02),
             "SUPPLY": ("Kit Test Supply", "Tacoma", "WA", "98402", 10, "NT30", 0.98)}
TOWNS = [("Salem", "OR", "97301", 6), ("Portland", "OR", "97201", 3), ("Vancouver", "WA", "98660", 1)]
SHOPPER_TOWNS = []
# the bicycle version has too few names for 600 buyers
MORE_FIRST = ["Alma", "Curt", "Dell", "Edie", "Ford", "Gwen", "Hank", "Iris", "Jude", "Kay", "Lyle", "Mona"]
MORE_LAST = ["Abbott", "Barlow", "Crane", "Dunn", "Ellis", "Frost", "Greer", "Holt", "Ives", "Judd", "Keene", "Lund", "Marsh", "Nye", "Orr", "Pratt", "Quill", "Rusk"]
REGULARS, REGULAR_KIND, REGULAR_TERMS, REGULARS_AT_COUNTER = [], None, None, 0.0
TRADE_KINDS, TRADE_BUYERS, TRADE_DISCOUNT, DEALER = {}, {}, {}, None

# ---- money and taxes
OPENING_CASH, OWNERS_PUT_IN, OVERHEAD = 40_000.00, 30_000.00, 30_000
EQUIPMENT, EQUIPMENT_YEARS = [("Lathe and band saw", "Woodwork", 9_000)], 10
LOAN, LOAN_PERCENT, LOAN_MONTHS = 6_000.00, 8.0, 36
ERP_FEE = 100.00
TAX_PERCENT = {"OR": 0.0, "WA": 9.0}
TAX_RETURNS = {"WA": (3, 31)}
ACCOUNT_NAMES = {}
business_tax = oregon_business_tax


def loan_payments():
    return rules.loan_payments(LOAN, LOAN_PERCENT, LOAN_MONTHS)


worn_off = rules.worn_off


# ---- what follows from the facts
def weight(m):
    return rules.weight(HERE, m)


def erg_name(code, plant):
    return rules.erg_name(HERE, code, plant)


def takes_at(m, part):
    return rules.takes_at(HERE, m, part)


def step_makes(m, i):
    return rules.step_makes(HERE, m, i)
