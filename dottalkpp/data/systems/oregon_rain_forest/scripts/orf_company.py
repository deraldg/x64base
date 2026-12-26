"""Oregon Rain Forest LLC: the facts of the company, separate from the simulation.

Every weight, hour, cost, price and volume here is an ESTIMATE from the company plan, to be
corrected by someone who knows the boats. Change a number here and rebuild.

The company, its customers and its suppliers are fictional. The first words of the company
names were invented; that is not a legal check.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit import rules  # noqa: E402
from company_kit.taxes_2025 import oregon_business_tax  # noqa: E402

HERE = sys.modules[__name__]        # the kit's rules read the facts from here when they are asked, never before

COMPANY, HQ = "Oregon Rain Forest LLC", "Bend"
MEDFORD, PORTLAND = "1000", "1100"
PLANTS = [(MEDFORD, "Medford Boat Plant", "Medford", "OR"), (PORTLAND, "Portland Boat Plant", "Portland", "OR")]
MAIN_PLANT = MEDFORD        # it fills online and wholesale orders of goods, and the truck leaves from here
STATE = "OR"                # the state whose business tax we pay
PLACES = ("Parts and hulls", "Boats, trailers")     # the two places in each plant
MADE_BY = "ORFGEN"          # what wrote the entries in the books

LABOR_RATE = 35.00          # dollars an hour, at every Erg

# Material numbers. FG = finished boat, SF = made for our own boats, OP = option, TG = bought and resold, RM = bought to build with.
DRIFT, LAKE, SKIFF_FRESH, SKIFF_SALT = "FG-DB16", "FG-LB14", "FG-BS17-F", "FG-BS17-S"
SLED, RIVER, DORY = "FG-JS18", "FG-DE14", "FG-SD20"         # the jet sled, and the two wooden boats
DRIFT_HULL, LAKE_HULL, SKIFF_HULL, SLED_HULL = "SF-DB16-HULL", "SF-LB14-HULL", "SF-BS17-HULL", "SF-JS18-HULL"
SEAT, BENCH, FRESH_KIT, SALT_KIT = "SF-SEAT-ROW", "SF-BENCH-FRT", "SF-KIT-FRESH", "SF-KIT-SALT"
DRIFT_TRAILER, LAKE_TRAILER, SKIFF_TRAILER, SLED_TRAILER = "TG-TRL-DB16", "TG-TRL-LB14", "TG-TRL-BS17", "TG-TRL-JS18"
LAKE_MOTOR, SKIFF_MOTOR, SLED_MOTOR = "TG-MTR-09", "TG-MTR-60", "TG-MTR-115J"
ANCHOR, BOX_SEAT, OARS, FISH_BOX, CRAB_PULLER = "OP-ANCHOR", "OP-SEAT-BOX", "OP-OARS", "OP-FISH-BOX", "OP-CRAB-PULL"
BUILDERS_PLATE = "RM-BRASS-PLATE"       # numbered, one on each wooden boat

# The wood bay holds one boat at a time, so a customer takes the next opening: these are the days the year's wooden
# boats are ready. The dories come before the summer ocean season, the river boats before fall and winter steelhead.
OPENINGS = {"DE14": [(2, 21), (9, 5), (10, 24), (12, 12)], "SD20": [(4, 11), (5, 30), (7, 18)]}


def months_of(openings):
    """The openings as a season table: % of the year's boats in each month."""
    return [100 * sum(m == month for m, _day in openings) / len(openings) for month in range(1, 13)]


# The boats we sell. season: % of the year's requested deliveries, Jan..Dec. builds: the materials a customer can
# choose from, and how often. dealers: share of the year's boats sold wholesale. regulars: share of
# the direct orders that come from the river guides. last_year: boats sold in each month of 2024, before our data starts: the
# first forecast. It had more drift boats and fewer lake boats than 2025 turned out to have.
# goods: bought and sold with the boat, share of direct boats. options: share of direct boats ordered with each.
# base: the hull it is made from, welded to stock; None for a wooden boat, which is built to order from the first cut.
# ahead: how many days before the wanted day a customer orders, fewest and most. start: workdays from the first day of
# work to the wanted day. open: workdays from opening the run to starting it, so that wood can be bought for that one boat.
LINES = {
    "DB16": dict(plant=MEDFORD, base=DRIFT_HULL, a_year=90, season=[4, 8, 14, 16, 15, 12, 8, 6, 7, 5, 3, 2],
                 last_year=[4, 9, 16, 17, 16, 12, 8, 6, 6, 3, 2, 1],
                 builds={DRIFT: 1.0}, dealers=0.0, regulars=0.35, goods={DRIFT_TRAILER: 0.9},
                 options={ANCHOR: 0.5, OARS: 0.6, BOX_SEAT: 0.25}),
    "LB14": dict(plant=MEDFORD, base=LAKE_HULL, a_year=60, season=[1, 3, 10, 17, 21, 19, 13, 7, 3, 2, 1, 3],
                 last_year=[1, 2, 4, 7, 10, 10, 7, 4, 2, 1, 1, 2],
                 builds={LAKE: 1.0}, dealers=0.35, regulars=0.0, goods={LAKE_MOTOR: 0.9, LAKE_TRAILER: 0.9},
                 options={BOX_SEAT: 0.3}),
    "BS17": dict(plant=PORTLAND, base=SKIFF_HULL, a_year=45, season=[3, 4, 7, 10, 13, 15, 15, 13, 9, 5, 3, 3],
                 last_year=[2, 2, 4, 5, 7, 8, 7, 6, 3, 2, 1, 1],
                 builds={SKIFF_FRESH: 0.5, SKIFF_SALT: 0.5}, dealers=0.25, regulars=0.15,
                 goods={SKIFF_MOTOR: 0.95, SKIFF_TRAILER: 0.95},
                 options={BOX_SEAT: 0.3, FISH_BOX: 0.4, CRAB_PULLER: 0.35}),
    "JS18": dict(plant=PORTLAND, base=SLED_HULL, a_year=30, season=[5, 12, 17, 14, 9, 7, 9, 11, 8, 4, 2, 2],
                 last_year=[1, 3, 4, 4, 3, 2, 2, 3, 2, 1, 1, 1],
                 builds={SLED: 1.0}, dealers=0.0, regulars=0.4, goods={SLED_MOTOR: 0.95, SLED_TRAILER: 0.95},
                 options={ANCHOR: 0.5, BOX_SEAT: 0.3, FISH_BOX: 0.4}, start=12),
    "DE14": dict(plant=MEDFORD, base=None, a_year=len(OPENINGS["DE14"]), season=months_of(OPENINGS["DE14"]),
                 builds={RIVER: 1.0}, dealers=0.0, regulars=0.25, goods={}, options={}, ahead=(98, 154), start=36, open=25, openings=OPENINGS["DE14"]),
    "SD20": dict(plant=MEDFORD, base=None, a_year=len(OPENINGS["SD20"]), season=months_of(OPENINGS["SD20"]),
                 builds={DORY: 1.0}, dealers=0.0, regulars=0.0, goods={}, options={OARS: 0.7, FISH_BOX: 0.5, CRAB_PULLER: 0.5},
                 ahead=(98, 154), start=36, open=25, openings=OPENINGS["SD20"]),
}
AHEAD, START, OPEN = (35, 63), 8, 5     # for a line that does not say
PLANNED_ON = (11, 15)       # the day before the year when the first forecast was made
PLAN_AGAIN = (4, 7, 10)     # the months that start with a new forecast
BOATS = [m for line in LINES.values() for m in line["builds"]]
HULLS = [line["base"] for line in LINES.values() if line["base"]]
WOODEN = [m for line in LINES.values() if not line["base"] for m in line["builds"]]
OPTIONS = list(dict.fromkeys(m for line in LINES.values() for m in line["options"]))

# What a part is, and the account its stock is kept in: bought to build with, made for a boat, made to sell, bought to resell.
STOCK_ACCOUNT = {"PART": "140000", "MADEPART": "141000", "PRODUCT": "142000", "GOODS": "143000"}

# part: (kind, family, unit, weight lb, text, supplier, standard price, price unit, order lot)
#   Purchase costs are estimates. Shops do not publish what they pay: motors, trailers and the anchor are about 20% off real list prices.
BOUGHT = {
    "RM-AL-PLATE":   ("PART", "ALUMINUM", "LB", 1.0, "5052 aluminum plate, hull", "OSTRELL", 3.40, 1, 500),
    "RM-AL-SHEET":   ("PART", "ALUMINUM", "LB", 1.0, "Aluminum sheet, seats", "OSTRELL", 3.30, 1, 100),
    "RM-AL-DIAMOND": ("PART", "ALUMINUM", "LB", 1.0, "Aluminum diamond plate, floor", "OSTRELL", 3.60, 1, 100),
    "RM-RAIL-GUN":   ("PART", "ALUMINUM", "FT", 0.9, "Gunwale rail", "OSTRELL", 4.10, 1, 100),
    "RM-EXT-CHINE":  ("PART", "ALUMINUM", "FT", 0.7, "Chine and frame extrusion", "OSTRELL", 3.60, 1, 100),
    "RM-WELD-WIRE":  ("PART", "WELDING", "LB", 1.0, "Welding wire", "OSTRELL", 7.00, 1, 20),
    "RM-WELD-GAS":   ("PART", "WELDING", "FT3", 0.1, "Welding gas", "CORVANE", 12.00, 100, 300),
    "RM-SEAT-ROPE":  ("PART", "SEATING", "FT", 0.02, "Seat rope", "HARLOWICK", 18.00, 100, 500),
    "RM-CUSHION":    ("PART", "SEATING", "EA", 3.0, "Bench cushion", "HARLOWICK", 34.00, 1, 10),
    "RM-SLIDE-SET":  ("PART", "SEATING", "EA", 4.0, "Seat slide set", "CORVANE", 28.00, 1, 10),
    "RM-FAST-SEAT":  ("PART", "FASTENER", "EA", 0.5, "Fastener set, seat", "CORVANE", 6.00, 1, 10),
    "RM-FAST-BOAT":  ("PART", "FASTENER", "EA", 2.0, "Fastener set, boat", "CORVANE", 18.00, 1, 10),
    "RM-EYE":        ("PART", "FASTENER", "EA", 0.6, "Bow and transom eye", "CORVANE", 7.00, 1, 10),
    "RM-HULL-PLATE": ("PART", "FASTENER", "EA", 0.1, "Hull number plate, blank", "CORVANE", 4.00, 1, 10),
    "RM-OAR-BLOCK":  ("PART", "FITTINGS", "EA", 1.0, "Oarlock block", "TAMREL", 9.00, 1, 10),
    "RM-OARLOCK":    ("PART", "FITTINGS", "EA", 2.0, "Oarlock", "TAMREL", 38.00, 1, 10),
    "RM-FOOT-BRACE": ("PART", "FITTINGS", "EA", 6.0, "Foot brace", "TAMREL", 45.00, 1, 5),
    "RM-GUARD":      ("PART", "FITTINGS", "FT", 0.3, "Gunwale guard", "TAMREL", 110.00, 100, 100),
    "RM-COATING":    ("PART", "FITTINGS", "GLL", 10.0, "Interior coating", "TAMREL", 62.00, 1, 5),
    "RM-PULLEY":     ("PART", "FITTINGS", "EA", 0.5, "Anchor pulley", "TAMREL", 14.00, 1, 15),
    "RM-ANCHOR-LINE": ("PART", "FITTINGS", "FT", 0.05, "Anchor line", "TAMREL", 55.00, 100, 300),
    "RM-ANCHOR":     ("PART", "FITTINGS", "EA", 30.0, "Anchor, 30 lb", "TAMREL", 95.00, 1, 5),
    "RM-CLEAT":      ("PART", "FITTINGS", "EA", 0.8, "Release cleat", "TAMREL", 34.00, 1, 5),
    "RM-ANCHOR-ARM": ("PART", "FITTINGS", "EA", 4.0, "Anchor arm", "TAMREL", 30.00, 1, 5),
    OARS:            ("GOODS", "OPTIONS", "EA", 24.0, "Oar set, two and a spare", "TAMREL", 390.00, 1, 5),
    "TG-VEST":       ("GOODS", "GEAR", "EA", 1.5, "Life vest, adult", "TAMREL", 38.00, 1, 24),
    "TG-BOTTLE":     ("GOODS", "GEAR", "EA", 1.0, "Insulated bottle", "TAMREL", 14.00, 1, 24),
    "TG-CANTEEN":    ("GOODS", "GEAR", "EA", 0.6, "Canteen", "TAMREL", 9.00, 1, 24),
    "TG-DRY-BAG":    ("GOODS", "GEAR", "EA", 1.2, "Dry bag", "TAMREL", 17.00, 1, 12),
    "TG-FIRST-AID":  ("GOODS", "GEAR", "EA", 1.8, "First aid kit", "TAMREL", 21.00, 1, 12),
    "RM-FOAM-LAKE":  ("PART", "FITTINGS", "EA", 12.0, "Flotation foam set, lake boat", "TAMREL", 140.00, 1, 5),
    "RM-FOAM-SKIFF": ("PART", "FITTINGS", "EA", 26.0, "Flotation foam set, bay skiff", "TAMREL", 260.00, 1, 5),
    "RM-WIRE-LAKE":  ("PART", "FITTINGS", "EA", 8.0, "Fuel line and light set", "TAMREL", 180.00, 1, 5),
    "RM-WIRE-SKIFF": ("PART", "FITTINGS", "EA", 85.0, "Fuel, steering and wiring set", "TAMREL", 1900.00, 1, 2),
    "RM-ANODE-MG":   ("PART", "FITTINGS", "EA", 1.0, "Magnesium anode, fresh water", "TAMREL", 24.00, 1, 10),
    "RM-ANODE-AL":   ("PART", "FITTINGS", "EA", 1.2, "Aluminum anode, salt water", "TAMREL", 27.00, 1, 15),
    "RM-FAST-ZINC":  ("PART", "FASTENER", "EA", 2.0, "Fastener set, plated", "CORVANE", 30.00, 1, 10),
    "RM-FAST-SS":    ("PART", "FASTENER", "EA", 2.0, "Fastener set, stainless", "CORVANE", 68.00, 1, 10),
    "RM-CONN-SEAL":  ("PART", "FITTINGS", "EA", 0.8, "Sealed connector set", "TAMREL", 60.00, 1, 5),
    FISH_BOX:        ("GOODS", "OPTIONS", "EA", 22.0, "Fish box", "TAMREL", 210.00, 1, 4),
    CRAB_PULLER:     ("GOODS", "OPTIONS", "EA", 28.0, "Crab pot puller", "TAMREL", 430.00, 1, 3),
    "RM-FOAM-SLED":  ("PART", "FITTINGS", "EA", 30.0, "Flotation foam set, jet sled", "TAMREL", 300.00, 1, 2),
    "RM-WIRE-SLED":  ("PART", "FITTINGS", "EA", 100.0, "Fuel, steering and wiring set, larger", "TAMREL", 2150.00, 1, 2),
    # Wood and its fittings. Bought for each boat when it is ordered, so there is no order lot.
    "RM-PLY-SIDE":   ("PART", "WOOD", "SHT", 25.0, "Marine plywood, 1/4 inch, sides", "ALDERVANE", 110.00, 1, 1),
    "RM-PLY-BOTTOM": ("PART", "WOOD", "SHT", 48.0, "Marine plywood, 1/2 inch, bottom", "ALDERVANE", 190.00, 1, 1),
    "RM-LUMBER":     ("PART", "WOOD", "BF", 2.6, "Frame lumber", "ALDERVANE", 9.00, 1, 1),
    "RM-WOOD-STRIP": ("PART", "WOOD", "FT", 0.5, "Gunwale and chine strip", "ALDERVANE", 4.50, 1, 1),
    "RM-EPOXY":      ("PART", "WOOD", "GLL", 9.0, "Epoxy", "ALDERVANE", 95.00, 1, 1),
    "RM-PAINT":      ("PART", "WOOD", "GLL", 8.0, "Paint and varnish", "ALDERVANE", 70.00, 1, 1),
    "RM-FAST-BRASS": ("PART", "FASTENER", "EA", 8.0, "Brass screw set", "CORVANE", 120.00, 1, 1),
    "RM-FAST-BRONZE": ("PART", "FASTENER", "EA", 24.0, "Bronze fastener set", "CORVANE", 340.00, 1, 1),
    "RM-LOCK-BRASS": ("PART", "FITTINGS", "EA", 3.0, "Brass oarlock and socket", "TAMREL", 48.00, 1, 1),
    "RM-LOCK-BRONZE": ("PART", "FITTINGS", "EA", 4.0, "Bronze oarlock and socket", "TAMREL", 70.00, 1, 1),
    "RM-EYE-BRONZE": ("PART", "FITTINGS", "EA", 1.2, "Bronze bow and transom eye", "TAMREL", 22.00, 1, 1),
    BUILDERS_PLATE:  ("PART", "FITTINGS", "EA", 0.3, "Builder's plate, numbered brass", "CORVANE", 18.00, 1, 1),
    LAKE_MOTOR:      ("GOODS", "MOTORS", "EA", 85.0, "Outboard motor, 9.9 hp", "WEXMERE", 2800.00, 1, 2),
    SKIFF_MOTOR:     ("GOODS", "MOTORS", "EA", 260.0, "Outboard motor, 60 hp", "WEXMERE", 7700.00, 1, 2),
    SLED_MOTOR:      ("GOODS", "MOTORS", "EA", 400.0, "Jet outboard motor, 115 hp", "WEXMERE", 12600.00, 1, 1),
    DRIFT_TRAILER:   ("GOODS", "TRAILERS", "EA", 480.0, "Drift boat trailer", "QUENNOCK", 2400.00, 1, 2),
    LAKE_TRAILER:    ("GOODS", "TRAILERS", "EA", 310.0, "Lake boat trailer", "QUENNOCK", 1600.00, 1, 2),
    SKIFF_TRAILER:   ("GOODS", "TRAILERS", "EA", 620.0, "Bay skiff trailer", "QUENNOCK", 2450.00, 1, 2),
    SLED_TRAILER:    ("GOODS", "TRAILERS", "EA", 720.0, "Jet sled trailer", "QUENNOCK", 3250.00, 1, 2),
}

# made by us; the weight is worked out from the parts, see weight(): (kind, family, text, days in the shop, parts, work steps)
#   part = (material, quantity for one, offcut %);  step = (Erg kind, text, hours for one)
MADE = {
    DRIFT_HULL: ("MADEPART", "HULLS", "16 ft drift boat hull, welded", 5,
           [("RM-AL-PLATE", 245, 25), ("RM-RAIL-GUN", 36, 0), ("RM-EXT-CHINE", 32, 0),
            ("RM-WELD-WIRE", 5, 0), ("RM-WELD-GAS", 150, 0)],
           [("CUT", "Cut and form plate", 6.0), ("WELD", "Weld hull", 22.0), ("INSP", "Leak test and inspect", 2.0)]),
    LAKE_HULL: ("MADEPART", "HULLS", "14 ft lake boat hull, welded", 4,
                [("RM-AL-PLATE", 170, 25), ("RM-RAIL-GUN", 30, 0), ("RM-EXT-CHINE", 20, 0),
                 ("RM-WELD-WIRE", 4, 0), ("RM-WELD-GAS", 120, 0)],
                [("CUT", "Cut and form plate", 4.0), ("WELD", "Weld hull", 16.0), ("INSP", "Leak test and inspect", 2.0)]),
    SKIFF_HULL: ("MADEPART", "HULLS", "17 ft bay skiff hull, welded", 8,
                 [("RM-AL-PLATE", 385, 25), ("RM-RAIL-GUN", 38, 0), ("RM-EXT-CHINE", 80, 0),
                  ("RM-WELD-WIRE", 9, 0), ("RM-WELD-GAS", 270, 0)],
                 [("CUT", "Cut and form plate", 10.0), ("WELD", "Weld hull", 39.0), ("INSP", "Leak test and inspect", 3.0)]),
    SLED_HULL: ("MADEPART", "HULLS", "18 ft jet sled hull, welded", 9,
                [("RM-AL-PLATE", 450, 25), ("RM-RAIL-GUN", 40, 0), ("RM-EXT-CHINE", 90, 0),
                 ("RM-WELD-WIRE", 10, 0), ("RM-WELD-GAS", 300, 0)],
                [("CUT", "Cut and form plate", 11.0), ("WELD", "Weld hull", 46.0), ("INSP", "Leak test and inspect", 3.0)]),
    SEAT: ("MADEPART", "SEATS", "Rower's seat", 3,
           [("RM-AL-SHEET", 12, 20), ("RM-SEAT-ROPE", 40, 0), ("RM-FAST-SEAT", 1, 0)],
           [("CUT", "Cut and bend seat frame", 0.5), ("SEAT", "Weld frame and lace rope", 1.0)]),
    BENCH: ("MADEPART", "SEATS", "Front bench", 3,
            [("RM-AL-SHEET", 22, 20), ("RM-CUSHION", 2, 0), ("RM-SLIDE-SET", 1, 0)],
            [("CUT", "Cut and bend bench", 0.5), ("SEAT", "Weld bench, fit cushions and slide", 1.5)]),
    FRESH_KIT: ("MADEPART", "KITS", "Freshwater kit", 1,
                [("RM-ANODE-MG", 2, 0), ("RM-FAST-ZINC", 1, 0)], [("ASSY", "Pack kit", 0.25)]),
    SALT_KIT: ("MADEPART", "KITS", "Saltwater kit", 1,
               [("RM-ANODE-AL", 3, 0), ("RM-FAST-SS", 1, 0), ("RM-CONN-SEAL", 1, 0)], [("ASSY", "Pack kit", 0.25)]),
    ANCHOR: ("PRODUCT", "OPTIONS", "Anchor system", 2,
             [("RM-PULLEY", 3, 0), ("RM-ANCHOR-LINE", 50, 0), ("RM-ANCHOR", 1, 0), ("RM-CLEAT", 1, 0),
              ("RM-ANCHOR-ARM", 1, 0)],
             [("ASSY", "Assemble and test anchor system", 0.5)]),
    BOX_SEAT: ("PRODUCT", "OPTIONS", "Storage seat", 3,
               [("RM-AL-SHEET", 30, 20), ("RM-CUSHION", 1, 0), ("RM-FAST-SEAT", 1, 0)],
               [("CUT", "Cut and bend box", 1.0), ("SEAT", "Weld box, fit lid and cushion", 2.0)]),
    DRIFT: ("PRODUCT", "BOATS", "16 ft drift boat, complete", 4,
           [(DRIFT_HULL, 1, 0), (SEAT, 1, 0), (BENCH, 1, 0), ("RM-AL-DIAMOND", 60, 15), ("RM-OAR-BLOCK", 4, 0),
            ("RM-OARLOCK", 2, 0), ("RM-FOOT-BRACE", 1, 0), ("RM-GUARD", 36, 0), ("RM-COATING", 1, 0),
            ("RM-EYE", 3, 0), ("RM-HULL-PLATE", 2, 0), ("RM-FAST-BOAT", 1, 0)],
           [("COAT", "Coat interior", 3.0), ("ASSY", "Final assembly", 10.0), ("INSP", "Final inspection", 1.0)]),
    LAKE: ("PRODUCT", "BOATS", "14 ft lake boat, complete", 4,
           [(LAKE_HULL, 1, 0), (BENCH, 2, 0), ("RM-AL-DIAMOND", 40, 15), ("RM-FOAM-LAKE", 1, 0), ("RM-WIRE-LAKE", 1, 0),
            (FRESH_KIT, 1, 0), ("RM-COATING", 1, 0), ("RM-GUARD", 30, 0), ("RM-EYE", 3, 0), ("RM-HULL-PLATE", 2, 0),
            ("RM-FAST-BOAT", 1, 0)],
           [("COAT", "Coat interior", 2.0), ("ASSY", "Final assembly", 7.0), ("INSP", "Final inspection", 1.0)]),
}
for _boat, _kit, _water in ((SKIFF_FRESH, FRESH_KIT, "freshwater"), (SKIFF_SALT, SALT_KIT, "saltwater")):
    MADE[_boat] = ("PRODUCT", "BOATS", f"17 ft bay skiff, {_water} build", 7,       # the kit is the only difference
                   [(SKIFF_HULL, 1, 0), (BENCH, 2, 0), ("RM-AL-DIAMOND", 90, 15), ("RM-WIRE-SKIFF", 1, 0),
                    ("RM-FOAM-SKIFF", 1, 0), (_kit, 1, 0), ("RM-COATING", 2, 0), ("RM-HULL-PLATE", 2, 0)],
                   [("COAT", "Coat interior", 5.0), ("ASSY", "Final assembly and rigging", 26.0), ("TEST", "Water test", 3.0),
                    ("INSP", "Final inspection", 2.0)])
MADE[SLED] = ("PRODUCT", "BOATS", "18 ft jet sled, complete", 9,
              [(SLED_HULL, 1, 0), (BENCH, 2, 0), ("RM-AL-DIAMOND", 110, 15), ("RM-WIRE-SLED", 1, 0), ("RM-FOAM-SLED", 1, 0),
               (FRESH_KIT, 1, 0), ("RM-COATING", 2, 0), ("RM-EYE", 3, 0), ("RM-HULL-PLATE", 2, 0)],
              [("COAT", "Coat interior", 6.0), ("ASSY", "Final assembly and rigging", 38.0), ("TEST", "Water test", 4.0),
               ("INSP", "Final inspection", 2.0)])


DRYING = {"Sand, paint and varnish": 3}      # workdays that go by between coats
KEEPS = {}      # days a part is good after it came in or was made. Nothing here is kept in batches yet, paint and glue included
PICKUPS, PICKUP_SWING, MADE_FROM, LOSES, TESTED = [], 0.0, {}, {}, {}       # nothing comes unasked, waits for a test or gets lost
STANDING, STANDING_SEASON, STANDING_SWING, STANDING_AHEAD, STANDING_PACK, SENDS_WHAT_IT_HAS = {}, [], 0.0, 0, 1, False      # and no standing orders
AGES, LEFTOVER, ALSO_MAKES, BYPRODUCTS, STANDING_FROM = {}, {}, {}, {}, {}       # nothing has to age, uses up what others leave, or comes out beside something else
TAKES_BACK = {}     # and no credits for what went bad at a customer


def _wooden(text, parts, hours):
    """A wooden boat goes from board to boat in one run. Two of its steps wait for paint and glue to dry."""
    return ("PRODUCT", "BOATS", text, 32, [*parts, (BUILDERS_PLATE, 1, 0), ("RM-HULL-PLATE", 2, 0)],
            [(erg, step, h) for (erg, step), h in zip((
                ("WOOD", "Lay out and cut panels and frames"), ("WOOD", "Set up frames, stem and transom"),
                ("WOOD", "Bend on and fasten sides and bottom"), ("WOOD", "Fit gunwales and seats"),
                ("COAT", "Sand, paint and varnish"), ("WOOD", "Fit metal fittings and builder's plate"),
                ("INSP", "Leak test and final inspection")), hours)])


MADE[RIVER] = _wooden("14 ft river double-ender, complete",
                      [("RM-PLY-SIDE", 2.4, 25), ("RM-PLY-BOTTOM", 1.6, 25), ("RM-LUMBER", 48, 25), ("RM-WOOD-STRIP", 64, 0),
                       ("RM-EPOXY", 2, 0), ("RM-FAST-BRASS", 1, 0), ("RM-PAINT", 2, 0), ("RM-LOCK-BRASS", 2, 0)],
                      (22.0, 30.0, 38.0, 26.0, 24.0, 6.0, 4.0))
MADE[DORY] = _wooden("20 ft surf dory, complete",
                     [("RM-PLY-SIDE", 4, 25), ("RM-PLY-BOTTOM", 3.2, 25), ("RM-LUMBER", 104, 25), ("RM-WOOD-STRIP", 90, 0),
                      ("RM-EPOXY", 5, 0), ("RM-FAST-BRONZE", 1, 0), ("RM-PAINT", 4, 0), ("RM-LOCK-BRONZE", 2, 0), ("RM-EYE-BRONZE", 3, 0)],
                     (26.0, 34.0, 44.0, 26.0, 28.0, 7.0, 5.0))

USED_UP = ("RM-WELD-GAS",)      # needed for the job, but not in the boat when it leaves


def weight(m):
    return rules.weight(HERE, m)


# Where each thing is made. Medford makes the seats and benches for both plants; a truck takes them to Portland.
MADE_AT = {m: [MEDFORD] for m in MADE}
MADE_AT.update({m: [PORTLAND] for m in (SKIFF_HULL, SKIFF_FRESH, SKIFF_SALT, SALT_KIT, SLED_HULL, SLED)})
MADE_AT[FRESH_KIT] = [MEDFORD, PORTLAND]
SENT_TO_PORTLAND = [BENCH, BOX_SEAT, ANCHOR]
SENT_BY_TRUCK = {PORTLAND: SENT_TO_PORTLAND}
TRUCK_COVER = 24            # days of Portland's needs the weekly truck keeps on its shelf

# List prices. Boats, motors, the drift boat's and skiff's trailers and the anchor system were compared with real ones; the
# rest are guesses. Real sellers, links, and who found them: PSEUDO_SAP_BUILD_HISTORY_V1.md, sections 9 and 15.
PRICES = {DRIFT: 6400.00, LAKE: 7000.00, SKIFF_FRESH: 17500.00, SKIFF_SALT: 17850.00, SLED: 24000.00, RIVER: 14000.00, DORY: 19500.00,
          LAKE_MOTOR: 3400.00, SKIFF_MOTOR: 9300.00, SLED_MOTOR: 15300.00, DRIFT_TRAILER: 3000.00, LAKE_TRAILER: 2000.00, SKIFF_TRAILER: 3000.00, SLED_TRAILER: 4000.00,
          ANCHOR: 700.00, BOX_SEAT: 520.00, OARS: 640.00, FISH_BOX: 340.00, CRAB_PULLER: 690.00,
          "TG-VEST": 64.00, "TG-BOTTLE": 26.00, "TG-CANTEEN": 17.00, "TG-DRY-BAG": 32.00, "TG-FIRST-AID": 39.00}
# Trading goods, bought and resold as they are: (chance a boat order adds some, how many per boat, pieces a counter sale takes)
GEAR = {"TG-VEST": (0.6, 3, 2), "TG-BOTTLE": (0.35, 2, 2), "TG-CANTEEN": (0.2, 2, 1), "TG-DRY-BAG": (0.3, 1, 1),
        "TG-FIRST-AID": (0.4, 1, 1)}
COUNTER_SALES = {MEDFORD: 160, PORTLAND: 110}      # a year, over each plant's counter, in its boats' season

DEPOSIT_PERCENT = 30        # of a boat order's net value, paid within days of ordering
CHANNELS = {"DIRECT": "Direct sales", "ONLINE": "Online store", "WHOLESALE": "Wholesale"}
MEDFORD_COUNTER, PORTLAND_COUNTER, BEND, SHOWS, TRADE_DESK, WEB = "MEDFORD", "PORTLAND", "BEND", "SHOWS", "TRADEDESK", "WEB"
OUTLETS = {MEDFORD_COUNTER: ("Medford counter", "DIRECT"), PORTLAND_COUNTER: ("Portland counter", "DIRECT"),
           BEND: ("Bend showroom", "DIRECT"), SHOWS: ("Shows and demo days", "DIRECT"),
           TRADE_DESK: ("Wholesale desk", "WHOLESALE"), WEB: ("Online store", "ONLINE")}
COUNTER_OUTLET = {MEDFORD: MEDFORD_COUNTER, PORTLAND: PORTLAND_COUNTER}
# where direct boat orders are taken: in show season (January to May), and the rest of the year. "plant" is the
# counter of the plant that builds the boat.
OUTLET_MIX = ({SHOWS: 50, "plant": 30, BEND: 20}, {"plant": 60, BEND: 40})
ONLINE_ORDERS = 300         # a year: trading goods only, paid in full when ordering, sent by parcel
ONLINE_SEASON = [4, 4, 7, 9, 11, 13, 12, 9, 6, 5, 8, 12]
REPEAT_BUYERS = 0.25        # online orders from someone who has bought before
SHIPPING, PARCEL_COST = 9.50, 8.75      # charged per online order; paid to the carrier per parcel
# First three characters of a hull number: a placeholder, not a code assigned to any builder. The zero is
# deliberate, so that it does not read as one.
BUILDER_CODE = "0RF"
COMPANY_FIELDS = {"HULLCODE": BUILDER_CODE}     # what only our COMPANY table has
SERIALS = ("HULLS", "HULL")     # the table and field for the number each finished boat gets


def serial_number(count, day):
    """A hull number. Twelve characters: builder, serial, month and year built, model year."""
    return f"{BUILDER_CODE}{count:05d}{'ABCDEFGHIJKL'[day.month - 1]}{day.year % 10}{day.year % 100:02d}"


COUNTERS = {MEDFORD: ("Counter sales, Medford", "Medford", "OR", "97501"),      # one account a plant for walk-in buyers
            PORTLAND: ("Counter sales, Portland", "Portland", "OR", "97201")}
# made in batches, to stock: {(material, plant): (batch, make more when fewer than this are free)}
RUN_LOT = {(SEAT, MEDFORD): (10, 6), (BENCH, MEDFORD): (10, 18), (ANCHOR, MEDFORD): (5, 4), (BOX_SEAT, MEDFORD): (5, 4),
           (FRESH_KIT, MEDFORD): (5, 4), (FRESH_KIT, PORTLAND): (5, 4), (SALT_KIT, PORTLAND): (5, 3)}
OPENING_STOCK = {       # bought parts and goods are worked out from their lead time
    (DRIFT_HULL, MEDFORD): 20, (LAKE_HULL, MEDFORD): 14, (SKIFF_HULL, PORTLAND): 8, (SLED_HULL, PORTLAND): 8, (SEAT, MEDFORD): 12, (BENCH, MEDFORD): 24,
    (BENCH, PORTLAND): 16, (ANCHOR, MEDFORD): 7, (ANCHOR, PORTLAND): 3, (BOX_SEAT, MEDFORD): 6, (BOX_SEAT, PORTLAND): 2, (FRESH_KIT, MEDFORD): 6,
    (FRESH_KIT, PORTLAND): 6, (SALT_KIT, PORTLAND): 4}

# Wholesale: a trade price, 30 or 45 days to pay, and a credit limit.
TRADE_DISCOUNT = {"BOATS": 15, "GEAR": 30}      # % off list; nothing else is sold wholesale
# kind: (what CUSTOMERS calls it, orders of goods a year from all of them, season, {good: (chance an order has it, pieces)})
TRADE_KINDS = {
    "marina": ("MARINA", 40, [4, 8, 14, 16, 16, 14, 10, 6, 4, 3, 2, 3],
               {"TG-VEST": (0.7, (6, 12)), "TG-BOTTLE": (0.4, (12,)), "TG-DRY-BAG": (0.4, (6, 12)), "TG-FIRST-AID": (0.4, (6,))}),
    "shop":   ("SHOP", 40, [4, 12, 18, 14, 10, 8, 8, 10, 6, 4, 4, 2],
               {"TG-VEST": (0.4, (6,)), "TG-BOTTLE": (0.6, (12, 24)), "TG-DRY-BAG": (0.6, (6, 12))}),
    "guide":  ("GUIDE", 16, [2, 10, 24, 22, 14, 10, 6, 4, 4, 2, 1, 1],
               {"TG-VEST": (0.9, (6, 12)), "TG-DRY-BAG": (0.4, (6,)), "TG-FIRST-AID": (0.5, (6,))}),
    "camp":   ("CAMP", 34, [0, 2, 6, 10, 18, 24, 20, 12, 5, 2, 1, 0],
               {"TG-BOTTLE": (0.8, (12, 24)), "TG-CANTEEN": (0.7, (12, 24)), "TG-FIRST-AID": (0.3, (6,))}),
}
# name: (kind, city, state, postal code, terms, credit limit, most days late). The river guides who already buy
# direct also have a wholesale account, with GUIDE_TRADE as their terms.
TRADE_BUYERS = {
    "Brackwell Marina": ("marina", "Coos Bay", "OR", "97420", "NT30", 54_000, 4),
    "Sorrelby Boat Center": ("marina", "Portland", "OR", "97217", "NT45", 72_000, 6),
    "Tarnmere Boats and Motors": ("marina", "Klamath Falls", "OR", "97601", "NT30", 48_000, 25),
    "Holvane Lake Marina": ("marina", "Vancouver", "WA", "98660", "NT45", 48_000, 10),
    "Caddisfen Fly Shop": ("shop", "Maupin", "OR", "97037", "NT30", 2_500, 3),
    "Rifflemoor Tackle": ("shop", "Roseburg", "OR", "97470", "NT30", 2_000, 20),
    "Spinnerlow Outdoors": ("shop", "Boise", "ID", "83702", "NT30", 2_500, 8),
    "Netherbrook Fly and Tackle": ("shop", "Redding", "CA", "96001", "NT30", 2_000, 5),
    "Pinemarrow Campground Store": ("camp", "Sisters", "OR", "97759", "NT30", 1_500, 5),
    "Lakefallow Resort": ("camp", "La Pine", "OR", "97739", "NT30", 2_000, 15),
    "Duskwater Camp Store": ("camp", "Astoria", "OR", "97103", "NT30", 1_500, 3),
}
GUIDE_TRADE = ("NT30", 3_000, 12)
DEALER = "marina"           # the kind that buys boats wholesale

# key: (name, city, state, postal code, lead days, terms, price against standard)
SUPPLIERS = {
    "OSTRELL":   ("Ostrell Aluminum", "Spokane", "WA", "99201", 28, "NT30", 1.02),
    "QUENNOCK":  ("Quennock Trailers", "Boise", "ID", "83702", 35, "NT30", 1.00),
    "TAMREL":    ("Tamrel Marine Supply", "Tacoma", "WA", "98402", 21, "NT30", 0.98),
    "HARLOWICK": ("Harlowick Upholstery", "Salem", "OR", "97301", 14, "NT30", 1.01),
    "CORVANE":   ("Corvane Fasteners", "Reno", "NV", "89501", 10, "NT45", 0.97),
    "WEXMERE":   ("Wexmere Outboards", "Stockton", "CA", "95202", 30, "NT30", 1.00),      # a US distributor
    "ALDERVANE": ("Aldervane Marine Lumber", "Coos Bay", "OR", "97420", 14, "NT30", 1.01),
}
GUIDES = [("Fernlap River Guides", "Grants Pass", "OR", "97526"), ("Quillrock Outfitters", "Bend", "OR", "97701"),
          ("Dunmarrow Drift Trips", "Roseburg", "OR", "97470"), ("Tolvane Fishing Guides", "Maupin", "OR", "97037"),
          ("Wrenlock River Trips", "Tillamook", "OR", "97141"), ("Osterfen Outfitters", "Lewiston", "ID", "83501"),
          ("Hathmoor Guide Service", "Yakima", "WA", "98901"), ("Pellgrove Anglers", "Redding", "CA", "96001")]
REGULARS, REGULAR_KIND, REGULAR_TERMS = GUIDES, "guide", GUIDE_TRADE      # businesses that buy direct again and again
REGULARS_AT_COUNTER = 0.2   # share of counter sales that are theirs
TOWNS = [("Medford", "OR", "97501", 5), ("Bend", "OR", "97701", 5), ("Portland", "OR", "97201", 5),
         ("Salem", "OR", "97301", 4), ("Corvallis", "OR", "97330", 3), ("Roseburg", "OR", "97470", 3),
         ("Grants Pass", "OR", "97526", 3), ("Hood River", "OR", "97031", 2), ("Vancouver", "WA", "98660", 2),
         ("Yakima", "WA", "98901", 1), ("Boise", "ID", "83702", 1), ("Redding", "CA", "96001", 1)]
SHOPPER_TOWNS = TOWNS + [("Astoria", "OR", "97103", 3), ("Seattle", "WA", "98101", 3), ("Missoula", "MT", "59801", 1),
                         ("Sacramento", "CA", "95814", 2)]
MORE_FIRST = ["Alma", "Curt", "Dell", "Edie", "Ford", "Gwen", "Hank", "Iris", "Jude", "Kay"]
MORE_LAST = ["Abbott", "Barlow", "Crane", "Dunn", "Ellis", "Frost", "Greer", "Holt", "Ives", "Judd", "Keene", "Lund"]
# Sales tax by the customer's state. Oregon and Montana have none. The others are round sample rates, not tax advice.
TAX_PERCENT = {"OR": 0.0, "WA": 9.0, "ID": 6.0, "CA": 8.0, "MT": 0.0}
# When each state wants the tax: (months in one return, day of the next month it is due; 31 is its last day).
# Washington: monthly from $4,801 of tax a year, by the 25th, https://dor.wa.gov/file-pay-taxes/filing-frequencies-due-dates
# Idaho: by the 20th; quarterly is only for under $750 a quarter, https://tax.idaho.gov/taxes/sales-use/stfiling/
# California: quarterly, https://cdtfa.ca.gov/taxes-and-fees/sales-use-tax-returns-filing-dates.htm
TAX_RETURNS = {"WA": (1, 25), "ID": (1, 20), "CA": (3, 31)}

# The names of accounts that say what we make, or whose tax it is. The other accounts are in company_kit/generate.py.
ACCOUNT_NAMES = {
    "141000": "Hulls, seats and kits", "142000": "Finished boats and options", "144000": "Unfinished boats",
    "212000": "Customer deposits on boats not delivered", "222000": "Oregon business tax owed", "545000": "Change in unfinished boats",
    "660000": "Oregon business tax",
}

# cost center: (text, who answers for it, plant if it is in one, share of overhead)
COST_CENTERS = [
    ("Management", "General manager", None, .08), ("Finance", "Controller", None, .04),
    ("Sales", "Sales manager", None, .09), ("Purchasing, planning", "Planner", None, .04),
    ("Medford warehouse", "Warehouse lead", MEDFORD, .09), ("Portland warehouse", "Warehouse lead", PORTLAND, .08),
    ("Medford cutting", "Cutting lead", MEDFORD, .07), ("Medford welding", "Welding lead", MEDFORD, .10),
    ("Medford seat shop", "Seat shop lead", MEDFORD, .04), ("Medford coating", "Coating lead", MEDFORD, .04),
    ("Medford assembly", "Assembly lead", MEDFORD, .05), ("Medford inspection", "Inspector", MEDFORD, .02),
    ("Portland cutting", "Cutting lead", PORTLAND, .05), ("Portland welding", "Welding lead", PORTLAND, .08),
    ("Portland coating", "Coating lead", PORTLAND, .02), ("Portland assembly", "Rigging lead", PORTLAND, .04),
    ("Portland water test", "Test lead", PORTLAND, .01), ("Portland inspection", "Inspector", PORTLAND, .02), ("Medford wood bay", "Wooden boat builder", MEDFORD, .04)]
BOOKS_CENTER, PARCEL_CENTER = "Finance", "Medford warehouse"      # who carries the loan and the ERP fee, and who pays the parcel carrier
# An Erg is what SAP calls a work center (Derald's name, 2026-12-25): a place where a crew turns inputs into an
# output that the next Erg takes in. The Ergs themselves go to ERGS, the steps done there to BOM_STEPS, and the
# parts each step takes in to BOM_LINES.
WORK_CENTERS = [    # (code, plant, text, index of its cost center)
    ("CUT", MEDFORD, "Cutting", 6), ("WELD", MEDFORD, "Welding", 7), ("SEAT", MEDFORD, "Seat shop", 8),
    ("COAT", MEDFORD, "Coating", 9), ("ASSY", MEDFORD, "Final assembly", 10), ("INSP", MEDFORD, "Inspection", 11),
    ("CUT", PORTLAND, "Cutting", 12), ("WELD", PORTLAND, "Welding", 13), ("COAT", PORTLAND, "Coating", 14),
    ("ASSY", PORTLAND, "Final assembly and rigging", 15), ("TEST", PORTLAND, "Water test", 16), ("INSP", PORTLAND, "Inspection", 17),
    ("WOOD", MEDFORD, "Wood bay", 18)]
ERG_KINDS = {       # code: (short name, skill it needs, main tools)
    "CUT": ("CUT", "Read plans, run shear and brake", "Shear, press brake, router table"),
    "WELD": ("WELD", "Aluminum welding", "Welders, hull jigs, overhead hoist"),
    "SEAT": ("SEAT", "Light welding, upholstery", "Bench welder, lacing frame"),
    "WOOD": ("WOOD", "Wooden boat building", "Band saw, planes, clamps, steam box"),
    "COAT": ("COAT", "Surface preparation, spraying", "Spray booth, sanders"),
    "ASSY": ("FIT", "Fitting, wiring, rigging", "Hand tools, boat cradles, hoist"),
    "TEST": ("TEST", "Boat handling", "Launch trailer, gauges"),
    "INSP": ("CHECK", "Trained inspector", "Leak test tank, checklist"),
}
ERG_HOURS = 8.0             # hours a day an Erg is open
ERG_SPOTS = {("WELD", MEDFORD): 2, ("ASSY", MEDFORD): 2, ("WELD", PORTLAND): 2, ("ASSY", PORTLAND): 2}        # boats or batches worked on at once; one everywhere else
# Which Erg takes a part in. Anything not named here goes in at final assembly.
ASSEMBLY = "ASSY"
TAKES_IN = {
    "CUT": ["RM-AL-PLATE", "RM-AL-SHEET"],
    "WELD": ["RM-RAIL-GUN", "RM-EXT-CHINE", "RM-WELD-WIRE", "RM-WELD-GAS"],
    "SEAT": ["RM-SEAT-ROPE", "RM-FAST-SEAT", "RM-CUSHION", "RM-SLIDE-SET"],
    "COAT": [*HULLS, "RM-COATING"],
}
# On a wooden boat one Erg does several steps, so here the step itself is named.
STEP_TAKES_IN = {
    "Lay out and cut panels and frames": ["RM-PLY-SIDE", "RM-PLY-BOTTOM", "RM-LUMBER"],
    "Bend on and fasten sides and bottom": ["RM-EPOXY", "RM-FAST-BRASS", "RM-FAST-BRONZE"],
    "Fit gunwales and seats": ["RM-WOOD-STRIP"], "Sand, paint and varnish": ["RM-PAINT"],
    "Fit metal fittings and builder's plate": ["RM-LOCK-BRASS", "RM-LOCK-BRONZE", "RM-EYE-BRONZE", "RM-HULL-PLATE", BUILDERS_PLATE],
}
# What each step hands to the next one. The last step of anything makes the thing itself.
STEP_MAKES = {
    "Cut and form plate": "Cut hull panels", "Weld hull": "Welded hull, not tested", "Cut and bend seat frame": "Cut seat frame",
    "Cut and bend bench": "Cut bench", "Cut and bend box": "Cut storage box", "Coat interior": "Coated hull",
    "Final assembly": "Assembled boat", "Final assembly and rigging": "Rigged boat", "Water test": "Water-tested boat",
    "Lay out and cut panels and frames": "Cut panels and frames", "Set up frames, stem and transom": "Frames standing",
    "Bend on and fasten sides and bottom": "Closed hull", "Fit gunwales and seats": "Boat in bare wood",
    "Sand, paint and varnish": "Painted boat", "Fit metal fittings and builder's plate": "Finished boat, not tested",
}


PLANT_CODES = {MEDFORD: "MED", PORTLAND: "POR"}        # how the short name of an Erg starts, such as MED-WELD


def erg_name(code, plant):
    return rules.erg_name(HERE, code, plant)


def takes_at(m, part):
    return rules.takes_at(HERE, m, part)


def step_makes(m, i):
    return rules.step_makes(HERE, m, i)


OVERHEAD = 400_000          # a year, for the whole company: rent, power, insurance and the rest
OPENING_CASH = 350_000.00
OWNERS_PUT_IN = 250_000.00      # an estimate; the rest of the owners' share on January 1 is profit kept from earlier years


business_tax = oregon_business_tax       # the state's, worked out in company_kit/taxes_2025.py

# ---- what it costs to have a shop. All of it is our estimate, with no source (BOOKS_PLAN.md)
# equipment: (what it is, cost center, what it was worth on January 1). It wears out evenly over the years below.
EQUIPMENT = [
    ("Plate shear and press brake", "Medford cutting", 55_000), ("Welders", "Medford welding", 42_000),
    ("Coating booth", "Medford coating", 18_000), ("Forklift", "Medford warehouse", 22_000),
    ("Delivery truck", "Medford warehouse", 35_000), ("Plate shear and press brake", "Portland cutting", 30_000),
    ("Welders", "Portland welding", 28_000), ("Coating booth", "Portland coating", 10_000),
    ("Forklift", "Portland warehouse", 20_000), ("Hull jig for the jet sled", "Portland welding", 15_000),
    ("Woodworking machines and molds", "Medford wood bay", 25_000)]
EQUIPMENT_YEARS = 10
LOAN, LOAN_PERCENT, LOAN_MONTHS = 150_000.00, 8.0, 84       # the same payment every month, part interest and part paying back
ERP_FEE = 2_000.00          # a month, to PSAP
WARRANTY_PERCENT = 1.0      # of a boat's price, set aside when it is invoiced, for repairs later


def loan_payments():
    return rules.loan_payments(LOAN, LOAN_PERCENT, LOAN_MONTHS)


worn_off = rules.worn_off
