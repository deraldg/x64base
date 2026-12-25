"""Oregon Rain Forest LLC: the facts of the company, separate from the simulation.

Every weight, hour, cost, price and volume here is an ESTIMATE from the company plan, to be
corrected by someone who knows the boats. Change a number here and rebuild.

The company, its customers and its suppliers are fictional. The first words of the company
names were invented; that is not a legal check.
"""
from __future__ import annotations

COMPANY, HQ = "Oregon Rain Forest LLC", "Bend"
MEDFORD, PORTLAND = "1000", "1100"
PLANTS = [(MEDFORD, "Medford Boat Plant", "Medford", "OR"), (PORTLAND, "Portland Boat Plant", "Portland", "OR")]

LABOR_RATE = 35.00          # dollars an hour, every work center
BOATS_A_YEAR = 90
TRAILER_SHARE = 0.9         # nine boats in ten leave with a trailer
SEASON = [4, 8, 14, 16, 15, 12, 8, 6, 7, 5, 3, 2]   # % of the year's requested deliveries, Jan..Dec

BOAT, HULL, SEAT, BENCH, TRAILER = "FG-DB16", "SF-DB16-HULL", "SF-SEAT-ROW", "SF-BENCH-FRT", "TG-TRL-DB16"
ANCHOR, BOX_SEAT, OARS = "OP-ANCHOR", "OP-SEAT-BOX", "OP-OARS"

# material: (type, group, unit, weight lb, text, supplier, standard price, price unit, order lot)
BOUGHT = {
    "RM-AL-PLATE":   ("ROH", "ALUMINUM", "LB", 1.0, "Aluminum plate and sheet, hull", "OSTRELL", 3.40, 1, 500),
    "RM-AL-SHEET":   ("ROH", "ALUMINUM", "LB", 1.0, "Aluminum sheet, seats", "OSTRELL", 3.30, 1, 100),
    "RM-AL-DIAMOND": ("ROH", "ALUMINUM", "LB", 1.0, "Aluminum diamond plate, floor", "OSTRELL", 3.60, 1, 100),
    "RM-RAIL-GUN":   ("ROH", "ALUMINUM", "FT", 0.9, "Gunwale rail", "OSTRELL", 4.10, 1, 100),
    "RM-EXT-CHINE":  ("ROH", "ALUMINUM", "FT", 0.7, "Chine and frame extrusion", "OSTRELL", 3.60, 1, 100),
    "RM-WELD-WIRE":  ("ROH", "WELDING", "LB", 1.0, "Welding wire", "OSTRELL", 7.00, 1, 20),
    "RM-WELD-GAS":   ("ROH", "WELDING", "FT3", 0.1, "Welding gas", "CORVANE", 12.00, 100, 300),
    "RM-SEAT-ROPE":  ("ROH", "SEATING", "FT", 0.02, "Seat rope", "HARLOWICK", 18.00, 100, 500),
    "RM-CUSHION":    ("ROH", "SEATING", "EA", 3.0, "Bench cushion", "HARLOWICK", 34.00, 1, 10),
    "RM-SLIDE-SET":  ("ROH", "SEATING", "EA", 4.0, "Seat slide set", "CORVANE", 28.00, 1, 10),
    "RM-FAST-SEAT":  ("ROH", "FASTENER", "EA", 0.5, "Fastener set, seat", "CORVANE", 6.00, 1, 10),
    "RM-FAST-BOAT":  ("ROH", "FASTENER", "EA", 2.0, "Fastener set, boat", "CORVANE", 18.00, 1, 10),
    "RM-EYE":        ("ROH", "FASTENER", "EA", 0.6, "Bow and transom eye", "CORVANE", 7.00, 1, 10),
    "RM-HULL-PLATE": ("ROH", "FASTENER", "EA", 0.1, "Hull number plate, blank", "CORVANE", 4.00, 1, 10),
    "RM-OAR-BLOCK":  ("ROH", "FITTINGS", "EA", 1.0, "Oarlock block", "TAMREL", 9.00, 1, 10),
    "RM-OARLOCK":    ("ROH", "FITTINGS", "EA", 2.0, "Oarlock", "TAMREL", 38.00, 1, 10),
    "RM-FOOT-BRACE": ("ROH", "FITTINGS", "EA", 6.0, "Foot brace", "TAMREL", 45.00, 1, 5),
    "RM-GUARD":      ("ROH", "FITTINGS", "FT", 0.3, "Gunwale guard", "TAMREL", 110.00, 100, 100),
    "RM-COATING":    ("ROH", "FITTINGS", "GLL", 10.0, "Interior coating", "TAMREL", 62.00, 1, 5),
    "RM-PULLEY":     ("ROH", "FITTINGS", "EA", 0.5, "Anchor pulley", "TAMREL", 14.00, 1, 15),
    "RM-ANCHOR-LINE": ("ROH", "FITTINGS", "FT", 0.05, "Anchor line", "TAMREL", 55.00, 100, 300),
    "RM-ANCHOR":     ("ROH", "FITTINGS", "EA", 30.0, "Anchor, 30 lb", "TAMREL", 62.00, 1, 5),
    "RM-CLEAT":      ("ROH", "FITTINGS", "EA", 0.8, "Release cleat", "TAMREL", 34.00, 1, 5),
    "RM-ANCHOR-ARM": ("ROH", "FITTINGS", "EA", 4.0, "Anchor arm", "TAMREL", 30.00, 1, 5),
    OARS:            ("HAWA", "OPTIONS", "EA", 24.0, "Oar set, two and a spare", "TAMREL", 390.00, 1, 5),
    "TG-VEST":       ("HAWA", "GEAR", "EA", 1.5, "Life vest, adult", "TAMREL", 38.00, 1, 24),
    "TG-BOTTLE":     ("HAWA", "GEAR", "EA", 1.0, "Insulated bottle", "TAMREL", 14.00, 1, 24),
    "TG-CANTEEN":    ("HAWA", "GEAR", "EA", 0.6, "Canteen", "TAMREL", 9.00, 1, 24),
    "TG-DRY-BAG":    ("HAWA", "GEAR", "EA", 1.2, "Dry bag", "TAMREL", 17.00, 1, 12),
    "TG-FIRST-AID":  ("HAWA", "GEAR", "EA", 1.8, "First aid kit", "TAMREL", 21.00, 1, 12),
    TRAILER:         ("HAWA", "TRAILERS", "EA", 480.0, "Drift boat trailer", "QUENNOCK", 3700.00, 1, 2),
}

# made in Medford: (type, group, weight lb, text, days in the shop, parts, work steps)
#   part = (material, quantity for one, offcut %);  step = (work center, text, hours for one)
MADE = {
    HULL: ("HALB", "HULLS", 291.0, "16 ft drift boat hull, welded", 5,
           [("RM-AL-PLATE", 245, 25), ("RM-RAIL-GUN", 36, 0), ("RM-EXT-CHINE", 32, 0),
            ("RM-WELD-WIRE", 5, 0), ("RM-WELD-GAS", 150, 0)],
           [("CUT", "Cut and form plate", 6.0), ("WELD", "Weld hull", 22.0), ("INSP", "Leak test and inspect", 2.0)]),
    SEAT: ("HALB", "SEATS", 13.0, "Rower's seat", 3,
           [("RM-AL-SHEET", 12, 20), ("RM-SEAT-ROPE", 40, 0), ("RM-FAST-SEAT", 1, 0)],
           [("CUT", "Cut and bend seat frame", 0.5), ("SEAT", "Weld frame and lace rope", 1.0)]),
    BENCH: ("HALB", "SEATS", 32.0, "Front bench", 3,
            [("RM-AL-SHEET", 22, 20), ("RM-CUSHION", 2, 0), ("RM-SLIDE-SET", 1, 0)],
            [("CUT", "Cut and bend bench", 0.5), ("SEAT", "Weld bench, fit cushions and slide", 1.5)]),
    ANCHOR: ("FERT", "OPTIONS", 38.0, "Anchor system", 2,
             [("RM-PULLEY", 3, 0), ("RM-ANCHOR-LINE", 50, 0), ("RM-ANCHOR", 1, 0), ("RM-CLEAT", 1, 0),
              ("RM-ANCHOR-ARM", 1, 0)],
             [("ASSY", "Assemble and test anchor system", 0.5)]),
    BOX_SEAT: ("FERT", "OPTIONS", 40.0, "Storage seat", 3,
               [("RM-AL-SHEET", 30, 20), ("RM-CUSHION", 1, 0), ("RM-FAST-SEAT", 1, 0)],
               [("CUT", "Cut and bend box", 1.0), ("SEAT", "Weld box, fit lid and cushion", 2.0)]),
    BOAT: ("FERT", "BOATS", 440.0, "16 ft drift boat, complete", 4,
           [(HULL, 1, 0), (SEAT, 1, 0), (BENCH, 1, 0), ("RM-AL-DIAMOND", 60, 15), ("RM-OAR-BLOCK", 4, 0),
            ("RM-OARLOCK", 2, 0), ("RM-FOOT-BRACE", 1, 0), ("RM-GUARD", 36, 0), ("RM-COATING", 1, 0),
            ("RM-EYE", 3, 0), ("RM-HULL-PLATE", 2, 0), ("RM-FAST-BOAT", 1, 0)],
           [("COAT", "Coat interior", 3.0), ("ASSY", "Final assembly", 10.0), ("INSP", "Final inspection", 1.0)]),
}
PRICES = {BOAT: 6400.00, TRAILER: 4600.00, ANCHOR: 480.00, BOX_SEAT: 520.00, OARS: 640.00, "TG-VEST": 64.00, "TG-BOTTLE": 26.00, "TG-CANTEEN": 17.00,
          "TG-DRY-BAG": 32.00, "TG-FIRST-AID": 39.00}
# Trading goods, bought and resold as they are: (chance a boat order adds some, how many per boat, pieces a counter sale takes)
GEAR = {"TG-VEST": (0.6, 3, 2), "TG-BOTTLE": (0.35, 2, 2), "TG-CANTEEN": (0.2, 2, 1), "TG-DRY-BAG": (0.3, 1, 1),
        "TG-FIRST-AID": (0.4, 1, 1)}
COUNTER_SALES = 160         # a year, over the counter at the Medford plant, following the same season

DEPOSIT_PERCENT = 30        # of a boat order's net value, paid within days of ordering
CHANNELS = {"10": "Direct sales", "20": "Online store"}
MEDFORD_COUNTER, BEND, SHOWS, WEB = "0100", "0200", "0300", "0900"
OFFICES = {MEDFORD_COUNTER: "Medford counter", BEND: "Bend showroom", SHOWS: "Shows and demo days", WEB: "Online store"}
# where boat orders are taken: in show season (January to May), and the rest of the year
OFFICE_MIX = ({SHOWS: 50, MEDFORD_COUNTER: 30, BEND: 20}, {MEDFORD_COUNTER: 60, BEND: 40})
ONLINE_ORDERS = 300         # a year: trading goods only, paid in full when ordering, sent by parcel
ONLINE_SEASON = [4, 4, 7, 9, 11, 13, 12, 9, 6, 5, 8, 12]
REPEAT_BUYERS = 0.25        # online orders from someone who has bought before
SHIPPING, PARCEL_COST = 9.50, 8.75      # charged per online order; paid to the carrier per parcel
# First three characters of a hull number: a placeholder, not a code assigned to any builder. The zero is
# deliberate, so that it does not read as one.
BUILDER_CODE = "0RF"
COUNTER = ("Counter sales, Medford", "Medford", "OR", "97501")      # one account for walk-in buyers
RUN_LOT = {SEAT: 10, BENCH: 10, ANCHOR: 5, BOX_SEAT: 5}        # made in batches, to stock
OPTIONS = {ANCHOR: 0.5, OARS: 0.6, BOX_SEAT: 0.25}      # share of boats ordered with each option
OPENING_STOCK = {HULL: 20, SEAT: 12, BENCH: 12, ANCHOR: 5, BOX_SEAT: 4, TRAILER: 8}   # bought parts are worked out from their lead time

# key: (name, city, state, postal code, lead days, terms, price against standard)
SUPPLIERS = {
    "OSTRELL":   ("Ostrell Aluminum", "Spokane", "WA", "99201", 28, "NT30", 1.02),
    "QUENNOCK":  ("Quennock Trailers", "Boise", "ID", "83702", 35, "NT30", 1.00),
    "TAMREL":    ("Tamrel Marine Supply", "Tacoma", "WA", "98402", 21, "NT30", 0.98),
    "HARLOWICK": ("Harlowick Upholstery", "Salem", "OR", "97301", 14, "NT30", 1.01),
    "CORVANE":   ("Corvane Fasteners", "Reno", "NV", "89501", 10, "NT45", 0.97),
}
GUIDES = [("Fernlap River Guides", "Grants Pass", "OR", "97526"), ("Quillrock Outfitters", "Bend", "OR", "97701"),
          ("Dunmarrow Drift Trips", "Roseburg", "OR", "97470"), ("Tolvane Fishing Guides", "Maupin", "OR", "97037"),
          ("Wrenlock River Trips", "Tillamook", "OR", "97141"), ("Osterfen Outfitters", "Lewiston", "ID", "83501"),
          ("Hathmoor Guide Service", "Yakima", "WA", "98901"), ("Pellgrove Anglers", "Redding", "CA", "96001")]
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

# cost center: (text, who answers for it, share of support salaries, share of shop wages, share of overhead)
COST_CENTERS = [
    ("Management", "General manager", .25, 0, .10), ("Finance", "Controller", .20, 0, .05),
    ("Sales", "Sales manager", .20, 0, .10), ("Purchasing, planning", "Planner", .20, 0, .05),
    ("Medford warehouse", "Warehouse lead", .15, 0, .15), ("Cutting", "Cutting lead", 0, .15, .12),
    ("Welding", "Welding lead", 0, .46, .18), ("Seat shop", "Seat shop lead", 0, .05, .05),
    ("Coating", "Coating lead", 0, .06, .08), ("Final assembly", "Assembly lead", 0, .21, .08),
    ("Inspection", "Inspector", 0, .07, .04)]
WORK_CENTERS = [("CUT", "Cutting", 5), ("WELD", "Welding", 6), ("SEAT", "Seat shop", 7), ("COAT", "Coating", 8),
                ("ASSY", "Final assembly", 9), ("INSP", "Inspection", 10)]   # last = index of its cost center

# The plan's yearly support salaries and overhead for all five boats; the drift boat carries a fifth.
DRIFT_BOAT_SHARE = 0.20
SUPPORT_SALARIES, OVERHEAD = 880_000 * DRIFT_BOAT_SHARE, 400_000 * DRIFT_BOAT_SHARE
SHOP_WAGES = 156_000        # about 4,460 paid hours at the labor rate
OPENING_CASH = 200_000.00
