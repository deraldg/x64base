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

# ---- parts, and what it makes
MILK, CULTURE, TUB, LID, YOGURT = "RM-MILK", "RM-CULTURE", "PK-TUB-32", "PK-LID-32", "FG-PLAIN-32"
HONEY, BERRIES, CUP, CUP_LID, HONEY_TUB, BERRY_CUP, STRAINED = "RM-HONEY", "RM-BERRIES", "PK-CUP-6", "PK-LID-6", "FG-HONEY-32", "FG-BERRY-6", "FG-STRAINED-32"
RENNET, WRAP, CHEESE, WHEY = "RM-RENNET", "PK-WRAP", "FG-CHEESE-2LB", "BP-WHEY"
# part: (kind, family, unit, pounds for one, text, supplier, planned price, for this many, lot)
# Milk: organic, $42 per hundred pounds, hauling included. US farms were paid $35 to $45 in early 2026 (nodpa.com); no Northwest figure was found.
# Honey: Washington's averaged $4.36 a pound in 2025, Oregon's $2.09, the whole country's $3.05 (USDA, Honey, March 2026). It is not organic: almost none sold here is.
# Berries: organic blueberries, $3.22 a pound for 60 cases of 30 (webstaurantstore.com, autumn 2026). A plain 6 oz paper cup: $0.07 there. Printing and the lid: guesses.
# Tub and lid: about $0.42 and $0.13 plain in lots of thousands (thecarycompany.com). Printing is a guess on top. Culture: a guess, no price was found.
BOUGHT = {
    MILK:    ("PART", "MILK", "LB", 1.0, "Organic whole milk, raw", "FERNRIDGE", 42.00, 100, 1),
    CULTURE: ("PART", "CULTURE", "EA", 0.02, "Yogurt culture, one pouch for a vat", "CULTURES", 42.00, 1, 10),
    TUB:     ("PART", "PACKING", "EA", 0.08, "32 oz tub, printed", "PACKAGING", 430.00, 1000, 8000),
    LID:     ("PART", "PACKING", "EA", 0.02, "Lid for the 32 oz tub", "PACKAGING", 140.00, 1000, 8000),
    HONEY:   ("PART", "FRUIT", "LB", 1.0, "Honey, in a 60 lb pail", "BEES", 4.36, 1, 60),
    BERRIES: ("PART", "FRUIT", "LB", 1.0, "Organic blueberries, frozen, 30 lb case", "BERRYFARM", 3.22, 1, 30),
    CUP:     ("PART", "PACKING", "EA", 0.02, "6 oz cup, printed", "PACKAGING", 90.00, 1000, 5000),
    CUP_LID: ("PART", "PACKING", "EA", 0.01, "Lid for the 6 oz cup", "PACKAGING", 40.00, 1000, 5000),
    RENNET:  ("PART", "CULTURE", "EA", 0.02, "Cheese culture and rennet for a vat", "CULTURES", 65.00, 1, 2),      # a guess
    WRAP:    ("PART", "PACKING", "EA", 0.02, "Wax, wrap and label for a wheel", "PACKAGING", 900.00, 1000, 500),   # a guess
}
# How many come out of one vat. A vat takes about 2,900 pounds of milk. Berry cups fill half of one: a whole one would be two weeks of orders. Guesses
VAT = 1_400
VATS = {YOGURT: VAT, HONEY_TUB: 1_500, BERRY_CUP: 4_000, STRAINED: 300, CHEESE: 144}
MILK_A_TUB = 2.1    # pounds. 32 ounces of yogurt weigh about 2, and some stays in the pipes. A guess


def a_tub(for_a_vat, times=1, of=YOGURT):
    """One tub's share of what a vat takes, with the six decimals the recipe keeps. times: 60 when hours are written down as minutes."""
    return round(for_a_vat * times / VATS[of], 6) / times


def work(of, *steps):
    """[(Erg, what is done, hours for one)], from the hours for a vat"""
    return [(erg, text, a_tub(hours, 60, of)) for erg, text, hours in steps]


HEAT, STRAIN, STIR = "Heat, cool, add culture, let it set", "Strain, and let the whey run off", "Weigh the honey and stir it in"
CURD, PRESS = "Heat, add culture and rennet, cut", "Drain the whey, salt and press"
WAX = "Wax, date, turn on the shelf"
DATE, TASTE = "Print the date, pack, chill", "Taste, measure acid, send the lab sample"


MADE = {
    YOGURT: ("PRODUCT", "YOGURT", "Plain whole-milk yogurt, organic, 32 oz", 1, [(MILK, MILK_A_TUB, 0), (CULTURE, a_tub(1), 0), (TUB, 1, 1), (LID, 1, 1)],
             # hours for one tub, from hours for a vat. Guesses. The heat and the wait follow ift.org's description: 85 to 90 C for half an hour or more, cool to 40 to 44 C, 3 to 4 hours with the culture
             work(YOGURT, ("MAKE", HEAT, 4.0), ("FILL", "Fill and lid", 6.0), ("PACK", DATE, 4.0), ("LOOK", TASTE, 1.0))),
    # a little less milk, and 2.4 ounces of honey. The honey is 7% of the tub and not organic, so the label may only say "made with organic milk"
    HONEY_TUB: ("PRODUCT", "YOGURT", "Honey yogurt, organic milk, 32 oz", 1, [(MILK, 1.96, 0), (CULTURE, a_tub(1, of=HONEY_TUB), 0), (HONEY, 0.15, 1), (TUB, 1, 1), (LID, 1, 1)],
                work(HONEY_TUB, ("MAKE", HEAT, 4.0), ("MAKE", STIR, 1.0), ("FILL", "Fill and lid", 6.0), ("PACK", DATE, 4.0), ("LOOK", TASTE, 1.0))),
    # an ounce of berries under five ounces of yogurt
    BERRY_CUP: ("PRODUCT", "YOGURT", "Berry yogurt, organic, 6 oz cup", 1, [(MILK, 0.33, 0), (CULTURE, a_tub(.5, of=BERRY_CUP), 0), (BERRIES, 0.0625, 2), (CUP, 1, 1), (CUP_LID, 1, 1)],
                work(BERRY_CUP, ("MAKE", HEAT, 3.0), ("FILL", "Fill cups: berries, then yogurt, lid", 8.0), ("PACK", DATE, 4.0), ("LOOK", TASTE, 1.0))),
    # 4 pounds of milk for a pound of strained yogurt at a plant in New York (npr.org, 2012)
    STRAINED: ("PRODUCT", "YOGURT", "Strained yogurt, organic, 32 oz", 1, [(MILK, 8.0, 0), (CULTURE, a_tub(1, of=STRAINED), 0), (TUB, 1, 1), (LID, 1, 1)],
               work(STRAINED, ("MAKE", HEAT, 4.0), ("MAKE", STRAIN, 3.0), ("FILL", "Fill and lid", 2.5), ("PACK", DATE, 1.5), ("LOOK", TASTE, 1.0))),
    # A hundred pounds of ordinary milk make about 9.7 pounds of cheddar (agproud.com, on the federal formula): 20.5 pounds for a wheel of 2. Whey is the rest.
    # The turning and wiping of three months is in the hours of wrapping. Hours: guesses
    CHEESE: ("PRODUCT", "CHEESE", "Aged cheese, organic, 2 lb wheel", 1, [(MILK, 20.5, 0), (RENNET, a_tub(1, of=CHEESE), 0), (WRAP, 1, 0)],
             work(CHEESE, ("MAKE", CURD, 5.0), ("MAKE", PRESS, 3.0), ("PACK", WAX, 6.0), ("LOOK", TASTE, 1.0))),
}
MAKES = tuple(MADE)      # four yogurts and a cheese
YOGURTS = MAKES[:-1]
# What else comes out: pounds of whey for one tub or wheel. {what: (kind, family, unit, pounds for one, text, planned cost, for this many)}
# Whey carries what it brings in, and the cheese or yogurt carries the rest: that is how a by-product is usually booked (accountingtools.com).
# A dollar for a hundred pounds, fetched by the farm that feeds it to pigs: a guess. A creamery in North Dakota gave its whey away to a university's pigs (ndsu.edu)
ALSO_MAKES = {STRAINED: {WHEY: 6.0}, CHEESE: {WHEY: 18.5}}
BYPRODUCTS = {WHEY: ("PRODUCT", "WHEY", "LB", 1.0, "Whey, for feed", 1.00, 100)}
MADE_AT = {m: [PLANT] for m in MAKES}
USED_UP = ()
STOCK_ACCOUNT = {"PART": "140000", "MADEPART": "141000", "PRODUCT": "142000", "GOODS": "143000"}
LABOR_RATE = 30.00      # an hour in the planned cost, taxes and insurance included

# ---- goods that don't wait
# Days a batch may be used or sent. Milk and culture: guesses; how long raw milk may be held in Oregon is still to be checked.
# Yogurt: we send it within two weeks, so that a store has the rest of its life to sell it. A guess
KEEPS = {MILK: 5, CULTURE: 90, BERRIES: 365, RENNET: 180, **{m: 14 for m in YOGURTS}, CHEESE: 365, WHEY: 7}
AGES = {CHEESE: 90}      # days before it may be sold. The law asks 60 days at 35 F or more, but only of cheese from raw milk (21 CFR 133); ours is for the taste. A guess
# (weekday, farm, what, about how many): the cows don't care that Tuesday was slow. Monday's has the weekend's milk in it
PICKUPS = [(MON, "FERNRIDGE", MILK, 4_500), (MON, "ELMIRA", MILK, 3_000), (MON, "CROW", MILK, 1_500),
           (WED, "FERNRIDGE", MILK, 3_000), (WED, "ELMIRA", MILK, 2_000), (WED, "CROW", MILK, 1_000),
           (FRI, "FERNRIDGE", MILK, 3_000), (FRI, "ELMIRA", MILK, 2_000), (FRI, "CROW", MILK, 1_000)]
PICKUP_SWING = 0.04                         # up or down, share of a pickup
MADE_FROM = {(m, PLANT): (MILK, VATS[m]) for m in MAKES}     # a vat is started whenever there is milk for one, of the yogurt that would run out first
# Cheese is made from the milk that yogurt does not need: when even the yogurt that would run out first has this many usual weeks here or on its way. A guess
LEFTOVER = {CHEESE: 1.0}
LOSES = {**{m: (0.5, 2.5) for m in YOGURTS}, CHEESE: (0.0, 2.0)}      # % of a vat lost in filling: least, most. A guess
TESTED = {m: (2, 1.0) for m in MAKES}                 # workdays until the lab answers, and % of batches that fail. A guess
OPENING_STOCK = {(MILK, PLANT): 5_900, (YOGURT, PLANT): 5_600, (HONEY_TUB, PLANT): 1_400, (BERRY_CUP, PLANT): 4_800, (STRAINED, PLANT): 300}
DRYING, RUN_LOT, SENT_BY_TRUCK, TRUCK_COVER = {}, {}, {}, 0

# ---- the Ergs
WORK_CENTERS = [("MAKE", PLANT, "Vat room", 1), ("FILL", PLANT, "Filling line", 2), ("PACK", PLANT, "Packing and cold room", 2), ("LOOK", PLANT, "Quality", 3)]
ERG_KINDS = {"MAKE": ("MAKE", "Pasteurizer's license", "Vats, plate cooler, chart recorder"), "FILL": ("FILL", "Clean filling", "Filler, lidder"),
             "PACK": ("PACK", "Lifting, cold work", "Date printer, pallet jack"), "LOOK": ("CHECK", "Tasting, lab samples", "pH meter, thermometer")}
ERG_HOURS, ERG_SPOTS = 8.0, {("MAKE", PLANT): 3, ("PACK", PLANT): 2}
ASSEMBLY = "MAKE"
TAKES_IN = {"FILL": [TUB, LID, CUP, CUP_LID, BERRIES], "PACK": [WRAP]}
STEP_TAKES_IN = {STIR: [HONEY]}
STEP_MAKES = {HEAT: "Yogurt in the vat", STIR: "Honey yogurt in the vat", STRAIN: "Strained yogurt, and whey", CURD: "Curd in its whey", PRESS: "Pressed wheels, and whey", WAX: "Waxed wheels, not tested", "Fill and lid": "Filled tubs, warm",
              "Fill cups: berries, then yogurt, lid": "Filled cups, warm", DATE: "Dated tubs or cups, not tested"}

# ---- what it sells, and to whom. No season forecast yet: the milk decides how much is made
LINES, GEAR = {}, {}
AHEAD, START, OPEN = (0, 0), 0, 0
PLANNED_ON, PLAN_AGAIN = (12, 1), ()
SERIALS = serial_number = None
WARRANTY_PERCENT = 0.0
# On the shelf. Advertised organic yogurt averaged, in 2026 (ams.usda.gov): 32 oz tub $5.67 in October; 4 to 6 oz cup $1.85 to $2.25 between July and October;
# strained (they call it Greek) 32 oz $4.66 to $8.49. We take the top of that, because the milk alone in one of our tubs costs $3.36. Honey: a guess, no price was found
# Cheese: a pound of organic mild cheddar was $13.14 at a food co-op (montavilla.coop), and an Oregon cheddar aged 13 months $32.22 (igourmet.com), both seen in 2026.
# Three months lies between: $18 a pound. Whey: a dollar for a hundred pounds, a guess
PRICES = {YOGURT: 5.70, HONEY_TUB: 6.70, BERRY_CUP: 2.00, STRAINED: 8.49, CHEESE: 36.00, WHEY: 0.01}
TRADE_DISCOUNT = {"YOGURT": 30, "CHEESE": 30, "WHEY": 0}     # % a store keeps: $3.99 to us. Stores usually keep 25 to 30% on dairy (agmrc.org)
CHANNELS = {"DIRECT": "Direct sales", "WHOLESALE": "Wholesale"}
OUTLETS = {"DESK": ("Standing orders", "WHOLESALE"), "COUNTER": ("Creamery counter", "DIRECT")}
TRADE_DESK, WEB = "DESK", None
COUNTER_OUTLET, OUTLET_MIX = {PLANT: "COUNTER"}, ({"plant": 1}, {"plant": 1})
COUNTERS, COUNTER_SALES = {}, {}
ONLINE_ORDERS, ONLINE_SEASON, REPEAT_BUYERS, SHIPPING, PARCEL_COST = 0, [0] * 12, 0.0, 0.0, 0.0
DEPOSIT_PERCENT = 0
# kind: (what CUSTOMERS calls it, orders without a standing order, season, goods). Everyone has a standing order
TRADE_KINDS = {kind: (kind.upper(), 0, [0] * 12, {}) for kind in ("coop", "grocer", "cafe", "school", "farm")}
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
    "Odd Sow Farm": ("farm", "Monroe", "OR", "97456", "NT30", 500, 4),
}
# name: (weekday, {what: how many in a usual week}). Guesses. Eugene twice a week would be better; one truck, one day each for now
STANDING = {
    "Kettle Row Food Co-op": (TUE, {YOGURT: 462, HONEY_TUB: 120, BERRY_CUP: 384, STRAINED: 36}),
    "Blackberry Alley Market": (TUE, {YOGURT: 390, HONEY_TUB: 96, BERRY_CUP: 324, STRAINED: 24}),
    "Millrace Pantry": (TUE, {YOGURT: 312, HONEY_TUB: 72, BERRY_CUP: 264}),
    "Hazel Street Grocers": (FRI, {YOGURT: 426, HONEY_TUB: 108, BERRY_CUP: 324, STRAINED: 24}),
    "Three Rivers Co-op": (WED, {YOGURT: 384, HONEY_TUB: 96, BERRY_CUP: 324, STRAINED: 36}),
    "Marysfield Foods": (WED, {YOGURT: 312, HONEY_TUB: 72, BERRY_CUP: 264}),
    "Oakfern Natural Market": (WED, {YOGURT: 234, HONEY_TUB: 60, BERRY_CUP: 204, STRAINED: 12}),
    "Capitol Hollow Co-op": (WED, {YOGURT: 384, HONEY_TUB: 96, BERRY_CUP: 324, STRAINED: 36}),
    "Santiam Table Foods": (WED, {YOGURT: 348, HONEY_TUB: 84, BERRY_CUP: 264}),
    "Dayflower Grocers": (THU, {YOGURT: 570, HONEY_TUB: 144, BERRY_CUP: 444, STRAINED: 24}),
    "Eastbank Food Co-op": (THU, {YOGURT: 570, HONEY_TUB: 150, BERRY_CUP: 444, STRAINED: 48}),
    "Northgate Pantry": (THU, {YOGURT: 420, HONEY_TUB: 108, BERRY_CUP: 324, STRAINED: 24}),
    "Tillbrook Market": (THU, {YOGURT: 384, HONEY_TUB: 96, BERRY_CUP: 324, STRAINED: 12}),
    "Copperleaf Foods": (THU, {YOGURT: 198, HONEY_TUB: 48, BERRY_CUP: 144}),
    "Sandpiper Grocery": (FRI, {YOGURT: 162, HONEY_TUB: 36, BERRY_CUP: 144}),
    "Umbermill Market": (FRI, {YOGURT: 162, HONEY_TUB: 36, BERRY_CUP: 144}),
    "Lantern Cafe": (TUE, {YOGURT: 30, HONEY_TUB: 18, STRAINED: 12}),
    "Second Crumb Bakery Cafe": (FRI, {YOGURT: 30, HONEY_TUB: 18, STRAINED: 12}),
    "Willow Bend School Kitchens": (MON, {YOGURT: 222, BERRY_CUP: 600}),
    "Fern Prairie School Kitchens": (MON, {YOGURT: 114, BERRY_CUP: 300}),
}
CHEESES = {"Kettle Row Food Co-op": 12, "Blackberry Alley Market": 6, "Hazel Street Grocers": 6, "Three Rivers Co-op": 12, "Capitol Hollow Co-op": 12, "Dayflower Grocers": 12,
           "Eastbank Food Co-op": 18, "Northgate Pantry": 6, "Tillbrook Market": 6}
for _name, _wheels in CHEESES.items():
    STANDING[_name][1][CHEESE] = _wheels
# The farm fetches the whey once a week and takes what there is. It asks for more than we have most weeks
STANDING["Odd Sow Farm"] = (FRI, {WHEY: 6_000})
STANDING_FROM = {CHEESE: (4, 15)}       # the first wheels are made in January and are old enough in April
STANDING_SEASON = [9.0, 8.9, 8.8, 8.5, 8.2, 7.9, 7.7, 7.7, 8.4, 8.5, 8.2, 8.2]      # % of a year: less in summer, while the cows give the same. A guess
STANDING_SWING, STANDING_AHEAD, STANDING_PACK = 0.15, 2, 6      # share up or down; workdays between the call and the truck; tubs or cups in a case
SENDS_WHAT_IT_HAS = True
# "They want credit for tubs that expired on their shelf": days after the truck came, % of deliveries where a store asks, and % of the tubs: least, most. Guesses
TAKES_BACK = {m: (28, 20.0, (2, 10)) for m in YOGURTS}

# ---- who it buys from
# key: (name, city, state, postal code, lead days, terms, price against plan). All three farms get the same price
SUPPLIERS = {
    "FERNRIDGE": ("Marsh Hawk Dairy", "Elmira", "OR", "97437", 1, "NT15", 1.00),
    "ELMIRA":    ("Two Gates Farm", "Monroe", "OR", "97456", 1, "NT15", 1.00),
    "CROW":      ("Quiet Heifer Dairy", "Crow", "OR", "97487", 1, "NT15", 1.00),
    "PACKAGING": ("Tamrock Packaging", "Tualatin", "OR", "97062", 14, "NT30", 1.01),
    "BEES":      ("Fern Hollow Honey", "Dallas", "OR", "97338", 7, "NT30", 1.00),
    "BERRYFARM": ("Three Creeks Berries", "Salem", "OR", "97305", 7, "NT30", 1.02),
    "CULTURES":  ("Lactis House Cultures", "Madison", "WI", "53703", 10, "NT30", 0.99),
}
TOWNS = [("Eugene", "OR", "97401", 1)]
SHOPPER_TOWNS, MORE_FIRST, MORE_LAST = [], [], []
REGULARS, REGULAR_KIND, REGULAR_TERMS, REGULARS_AT_COUNTER, DEALER = [], None, None, 0.0, None

# ---- money and taxes
OPENING_CASH, OWNERS_PUT_IN = 150_000.00, 300_000.00
OVERHEAD = 230_000          # rent, power, truck, insurance, cleaning. A guess
# A 2019 study has batch pasteurizers at $18,000 to $54,000 (utia.tennessee.edu, CPA 365). The rest are guesses
EQUIPMENT = [("Vat pasteurizers, three", "Making", 150_000), ("Raw milk tank and cooler", "Making", 90_000), ("Filling and lidding line", "Filling and packing", 160_000), ("Cup filler", "Filling and packing", 30_000),
             ("Strainer", "Making", 25_000), ("Cheese press and molds", "Making", 20_000), ("Aging room and shelves", "Making", 35_000),
             ("Cold room", "Filling and packing", 90_000), ("Lab bench and meters", "Quality", 15_000), ("Refrigerated truck", "Delivery", 95_000)]
EQUIPMENT_YEARS = 10
LOAN, LOAN_PERCENT, LOAN_MONTHS = 200_000.00, 7.5, 84
ERP_FEE = 300.00
TAX_PERCENT, TAX_RETURNS = {"OR": 0.0}, {}
ACCOUNT_NAMES = {"140000": "Milk, culture and tubs", "142000": "Yogurt, cheese and whey", "144000": "Yogurt and cheese being made", "222000": "Oregon business tax owed",
                 "540000": "Made above or below the planned cost", "545000": "Change in yogurt and cheese being made", "550000": "Milk, yogurt and cheese thrown out", "660000": "Oregon business tax"}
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
