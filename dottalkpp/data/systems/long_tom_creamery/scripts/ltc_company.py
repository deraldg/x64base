"""Long Tom Creamery: the facts about the company. A made-up yogurt creamery near Eugene, Oregon, and a client of PSAP.

Everything here is invented: the company, its farms, its stores and its people. Prices rest on published figures where a comment names one; the
rest are guesses, and say so. The code that runs the year is in ../../company_kit, whose README lists every fact and what it does.
Not affiliated with or endorsed by SAP SE, or by any real creamery.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit import rules  # noqa: E402
from company_kit.taxes_2025 import oregon_business_tax  # noqa: E402

HERE = sys.modules[__name__]
MON, TUE, WED, THU, FRI = range(5)

# ---- the company
COMPANY, HQ, STATE = "Long Tom Creamery", "Veneta", "OR"
PLANT = "1000"
PLANTS = [(PLANT, "Veneta creamery", "Veneta", "OR")]
PLANT_CODES, MAIN_PLANT = {PLANT: "VEN"}, PLANT
PLACES = ("Tank and stores", "Cold room")
# (text, who answers for it, plant if it is in one, share of the overhead)
COST_CENTERS = [("Office", "General manager", None, .15), ("Making", "Lead yogurt maker", PLANT, .35), ("Filling and packing", "Filling lead", PLANT, .20),
                ("Quality", "Quality manager", PLANT, .05), ("Delivery", "Delivery lead", PLANT, .25)]
BOOKS_CENTER = PARCEL_CENTER = "Office"
COMPANY_FIELDS, MADE_BY = {}, "LTCGEN"

# ---- parts, and the one product so far
MILK, CULTURE, TUB, LID, YOGURT = "RM-MILK", "RM-CULTURE", "PK-TUB-32", "PK-LID-32", "FG-PLAIN-32"
# part: (kind, family, unit, pounds for one, text, supplier, planned price, for this many, lot)
# Milk: organic, $42 per hundred pounds, hauling included. US farms were paid $35 to $45 in early 2026 (nodpa.com); no Northwest figure was found.
# Tub and lid: about $0.42 and $0.13 plain in lots of thousands (thecarycompany.com). Printing is a guess on top. Culture: a guess, no price was found.
BOUGHT = {
    MILK:    ("PART", "MILK", "LB", 1.0, "Organic whole milk, raw", "FERNRIDGE", 42.00, 100, 1),
    CULTURE: ("PART", "CULTURE", "EA", 0.02, "Yogurt culture, one pouch for a vat", "CULTURES", 42.00, 1, 10),
    TUB:     ("PART", "PACKING", "EA", 0.08, "32 oz tub, printed", "PACKAGING", 430.00, 1000, 8000),
    LID:     ("PART", "PACKING", "EA", 0.02, "Lid for the 32 oz tub", "PACKAGING", 140.00, 1000, 8000),
}
VAT = 1_400         # tubs in one vat
MILK_A_TUB = 2.1    # pounds. 32 ounces of yogurt weigh about 2, and some stays in the pipes. A guess


def a_tub(for_a_vat, times=1):
    """One tub's share of what a vat takes, with the six decimals the recipe keeps. times: 60 when hours are written down as minutes."""
    return round(for_a_vat * times / VAT, 6) / times


MADE = {
    YOGURT: ("PRODUCT", "YOGURT", "Plain whole-milk yogurt, organic, 32 oz", 1, [(MILK, MILK_A_TUB, 0), (CULTURE, a_tub(1), 0), (TUB, 1, 1), (LID, 1, 1)],
             # hours for one tub, from hours for a vat. Guesses. The heat and the wait follow ift.org's description: 85 to 90 C for half an hour or more, cool to 40 to 44 C, 3 to 4 hours with the culture
             [("MAKE", "Heat, cool, add culture, let it set", a_tub(4.0, 60)), ("FILL", "Fill and lid", a_tub(6.0, 60)),
              ("PACK", "Print the date, pack, chill", a_tub(4.0, 60)), ("LOOK", "Taste, measure acid, send the lab sample", a_tub(1.0, 60))]),
}
MADE_AT = {YOGURT: [PLANT]}
USED_UP = ()
STOCK_ACCOUNT = {"PART": "140000", "MADEPART": "141000", "PRODUCT": "142000", "GOODS": "143000"}
LABOR_RATE = 30.00      # an hour in the planned cost, taxes and insurance included

# ---- goods that don't wait
# Days a batch may be used or sent. Milk and culture: guesses; how long raw milk may be held in Oregon is still to be checked.
# Yogurt: we send it within two weeks, so that a store has the rest of its life to sell it. A guess
KEEPS = {MILK: 5, CULTURE: 90, YOGURT: 14}
# (weekday, farm, what, about how many): the cows don't care that Tuesday was slow. Monday's has the weekend's milk in it
PICKUPS = [(MON, "FERNRIDGE", MILK, 4_500), (MON, "ELMIRA", MILK, 3_000), (MON, "CROW", MILK, 1_500),
           (WED, "FERNRIDGE", MILK, 3_000), (WED, "ELMIRA", MILK, 2_000), (WED, "CROW", MILK, 1_000),
           (FRI, "FERNRIDGE", MILK, 3_000), (FRI, "ELMIRA", MILK, 2_000), (FRI, "CROW", MILK, 1_000)]
PICKUP_SWING = 0.04                         # up or down, share of a pickup
MADE_FROM = {(YOGURT, PLANT): (MILK, VAT)}  # a vat is started whenever there is milk for one
LOSES = {YOGURT: (0.5, 2.5)}                # % of a vat lost in filling: least, most. A guess
TESTED = {YOGURT: (2, 1.0)}                 # workdays until the lab answers, and % of batches that fail. A guess
OPENING_STOCK = {(MILK, PLANT): 5_900, (YOGURT, PLANT): 9_000}
DRYING, RUN_LOT, SENT_BY_TRUCK, TRUCK_COVER = {}, {}, {}, 0

# ---- the Ergs
WORK_CENTERS = [("MAKE", PLANT, "Vat room", 1), ("FILL", PLANT, "Filling line", 2), ("PACK", PLANT, "Packing and cold room", 2), ("LOOK", PLANT, "Quality", 3)]
ERG_KINDS = {"MAKE": ("MAKE", "Pasteurizer's license", "Vats, plate cooler, chart recorder"), "FILL": ("FILL", "Clean filling", "Filler, lidder"),
             "PACK": ("PACK", "Lifting, cold work", "Date printer, pallet jack"), "LOOK": ("CHECK", "Tasting, lab samples", "pH meter, thermometer")}
ERG_HOURS, ERG_SPOTS = 8.0, {("MAKE", PLANT): 3, ("PACK", PLANT): 2}
ASSEMBLY = "MAKE"
TAKES_IN = {"FILL": [TUB, LID]}
STEP_TAKES_IN = {}
STEP_MAKES = {"Heat, cool, add culture, let it set": "Yogurt in the vat", "Fill and lid": "Filled tubs, warm", "Print the date, pack, chill": "Dated tubs, not tested"}

# ---- what it sells, and to whom. No season forecast yet: the milk decides how much is made
LINES, GEAR = {}, {}
AHEAD, START, OPEN = (0, 0), 0, 0
PLANNED_ON, PLAN_AGAIN = (12, 1), ()
SERIALS = serial_number = None
WARRANTY_PERCENT = 0.0
PRICES = {YOGURT: 5.70}             # on the shelf. Advertised organic tubs averaged $5.67 in October 2026 (ams.usda.gov)
TRADE_DISCOUNT = {"YOGURT": 30}     # % a store keeps: $3.99 to us. Stores usually keep 25 to 30% on dairy (agmrc.org)
CHANNELS = {"DIRECT": "Direct sales", "WHOLESALE": "Wholesale"}
OUTLETS = {"DESK": ("Standing orders", "WHOLESALE"), "COUNTER": ("Creamery counter", "DIRECT")}
TRADE_DESK, WEB = "DESK", None
COUNTER_OUTLET, OUTLET_MIX = {PLANT: "COUNTER"}, ({"plant": 1}, {"plant": 1})
COUNTERS, COUNTER_SALES = {}, {}
ONLINE_ORDERS, ONLINE_SEASON, REPEAT_BUYERS, SHIPPING, PARCEL_COST = 0, [0] * 12, 0.0, 0.0, 0.0
DEPOSIT_PERCENT = 0
# kind: (what CUSTOMERS calls it, orders without a standing order, season, goods). Everyone has a standing order
TRADE_KINDS = {kind: (kind.upper(), 0, [0] * 12, {}) for kind in ("coop", "grocer", "cafe", "school")}
# name: (kind, city, state, postal code, terms, credit limit, most days late)
TRADE_BUYERS = {
    "Kettle Row Food Co-op": ("coop", "Eugene", "OR", "97401", "NT15", 14_000, 3),
    "Blackberry Alley Market": ("grocer", "Eugene", "OR", "97402", "NT30", 16_000, 5),
    "Millrace Pantry": ("grocer", "Springfield", "OR", "97477", "NT30", 14_000, 8),
    "Hazel Street Grocers": ("grocer", "Eugene", "OR", "97405", "NT30", 18_000, 4),
    "Three Rivers Co-op": ("coop", "Corvallis", "OR", "97330", "NT15", 12_000, 2),
    "Marysfield Foods": ("grocer", "Corvallis", "OR", "97333", "NT30", 14_000, 6),
    "Oakfern Natural Market": ("grocer", "Albany", "OR", "97321", "NT30", 12_000, 10),
    "Capitol Hollow Co-op": ("coop", "Salem", "OR", "97301", "NT15", 12_000, 3),
    "Santiam Table Foods": ("grocer", "Salem", "OR", "97302", "NT30", 16_000, 5),
    "Dayflower Grocers": ("grocer", "Portland", "OR", "97214", "NT30", 24_000, 5),
    "Eastbank Food Co-op": ("coop", "Portland", "OR", "97202", "NT15", 18_000, 2),
    "Northgate Pantry": ("grocer", "Portland", "OR", "97217", "NT30", 20_000, 12),
    "Tillbrook Market": ("grocer", "Beaverton", "OR", "97005", "NT30", 18_000, 4),
    "Copperleaf Foods": ("grocer", "Newberg", "OR", "97132", "NT30", 9_000, 7),
    "Sandpiper Grocery": ("grocer", "Florence", "OR", "97439", "NT30", 8_000, 9),
    "Umbermill Market": ("grocer", "Cottage Grove", "OR", "97424", "NT30", 8_000, 5),
    "Lantern Cafe": ("cafe", "Eugene", "OR", "97401", "NT15", 2_000, 6),
    "Second Crumb Bakery Cafe": ("cafe", "Eugene", "OR", "97403", "NT15", 2_000, 4),
    "Willow Bend School Kitchens": ("school", "Eugene", "OR", "97402", "NT30", 12_000, 0),
    "Fern Prairie School Kitchens": ("school", "Junction City", "OR", "97448", "NT30", 7_000, 0),
}
# name: (weekday, {what: how many tubs in a usual week}). Guesses. Eugene twice a week would be better; one truck, one day each for now
STANDING = {
    "Kettle Row Food Co-op": (TUE, {YOGURT: 720}), "Blackberry Alley Market": (TUE, {YOGURT: 600}), "Millrace Pantry": (TUE, {YOGURT: 480}),
    "Hazel Street Grocers": (FRI, {YOGURT: 660}), "Three Rivers Co-op": (WED, {YOGURT: 600}), "Marysfield Foods": (WED, {YOGURT: 480}),
    "Oakfern Natural Market": (WED, {YOGURT: 360}), "Capitol Hollow Co-op": (WED, {YOGURT: 600}), "Santiam Table Foods": (WED, {YOGURT: 540}),
    "Dayflower Grocers": (THU, {YOGURT: 900}), "Eastbank Food Co-op": (THU, {YOGURT: 900}), "Northgate Pantry": (THU, {YOGURT: 660}),
    "Tillbrook Market": (THU, {YOGURT: 600}), "Copperleaf Foods": (THU, {YOGURT: 300}), "Sandpiper Grocery": (FRI, {YOGURT: 240}),
    "Umbermill Market": (FRI, {YOGURT: 240}), "Lantern Cafe": (TUE, {YOGURT: 48}), "Second Crumb Bakery Cafe": (FRI, {YOGURT: 48}),
    "Willow Bend School Kitchens": (MON, {YOGURT: 360}), "Fern Prairie School Kitchens": (MON, {YOGURT: 180}),
}
STANDING_SEASON = [9.0, 8.9, 8.8, 8.5, 8.2, 7.9, 7.7, 7.7, 8.4, 8.5, 8.2, 8.2]      # % of a year: less in summer, while the cows give the same. A guess
STANDING_SWING, STANDING_AHEAD, STANDING_PACK = 0.15, 2, 6      # share up or down; workdays between the call and the truck; tubs in a case
SENDS_WHAT_IT_HAS = True
# "They want credit for tubs that expired on their shelf": days after the truck came, % of deliveries where a store asks, and % of the tubs: least, most. Guesses
TAKES_BACK = {YOGURT: (28, 20.0, (2, 10))}

# ---- who it buys from
# key: (name, city, state, postal code, lead days, terms, price against plan). All three farms get the same price
SUPPLIERS = {
    "FERNRIDGE": ("Marsh Hawk Dairy", "Elmira", "OR", "97437", 1, "NT15", 1.00),
    "ELMIRA":    ("Two Gates Farm", "Monroe", "OR", "97456", 1, "NT15", 1.00),
    "CROW":      ("Quiet Heifer Dairy", "Crow", "OR", "97487", 1, "NT15", 1.00),
    "PACKAGING": ("Tamrock Packaging", "Tualatin", "OR", "97062", 14, "NT30", 1.01),
    "CULTURES":  ("Lactis House Cultures", "Madison", "WI", "53703", 10, "NT30", 0.99),
}
TOWNS = [("Eugene", "OR", "97401", 1)]
SHOPPER_TOWNS, MORE_FIRST, MORE_LAST = [], [], []
REGULARS, REGULAR_KIND, REGULAR_TERMS, REGULARS_AT_COUNTER, DEALER = [], None, None, 0.0, None

# ---- money and taxes
OPENING_CASH, OWNERS_PUT_IN = 150_000.00, 300_000.00
OVERHEAD = 230_000          # rent, power, truck, insurance, cleaning. A guess
# A 2019 study has batch pasteurizers at $18,000 to $54,000 (utia.tennessee.edu, CPA 365). The rest are guesses
EQUIPMENT = [("Vat pasteurizers, three", "Making", 150_000), ("Raw milk tank and cooler", "Making", 90_000), ("Filling and lidding line", "Filling and packing", 160_000),
             ("Cold room", "Filling and packing", 90_000), ("Lab bench and meters", "Quality", 15_000), ("Refrigerated truck", "Delivery", 95_000)]
EQUIPMENT_YEARS = 10
LOAN, LOAN_PERCENT, LOAN_MONTHS = 200_000.00, 7.5, 84
ERP_FEE = 300.00
TAX_PERCENT, TAX_RETURNS = {"OR": 0.0}, {}
ACCOUNT_NAMES = {"140000": "Milk, culture and tubs", "142000": "Yogurt", "144000": "Yogurt being made", "222000": "Oregon business tax owed",
                 "540000": "Made above or below the planned cost", "545000": "Change in yogurt being made", "550000": "Milk and yogurt thrown out", "660000": "Oregon business tax"}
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
