"""Oregon Rain Forest LLC: the facts about its people and their pay. The rules that use them are in orf_pay.py.

Everyone here is made up, and so is every rate of pay. There are no Social Security numbers, bank numbers, birth
dates or home addresses, on purpose: a teaching company does not need them, and a real one should keep them apart.

The tax rates are the real ones for 2025, each with its source. They are simplified for teaching. NOT TAX ADVICE.
"""
from __future__ import annotations

from orf_company import MEDFORD, PORTLAND

# Kinds of Erg a person can be trained for (ERGS.KIND)
CUT, WELD, SEAT, COAT, FIT, TEST, CHECK, WOOD = "CUT", "WELD", "SEAT", "COAT", "FIT", "TEST", "CHECK", "WOOD"

# id: (name, job, team, plant or None for the Bend office, index of the home cost center in orf_company.COST_CENTERS,
#      boss, first day, last day or None, {skill: day it was signed off})
# Teams: OFFICE sits at a desk, FLOOR works in a plant. The insurance rate for injuries at work differs.
# Support people: seven in the Bend office, two warehouse leads and a shop helper, as in the plan.
START = "2025-01-01"
OLD = "2024-12-02"          # signed off before the year began
PEOPLE = {
    "P01": ("Maren Quillfen", "General manager", "OFFICE", None, 0, None, START, None, {}),
    "P02": ("Tobias Dunlark", "Controller", "OFFICE", None, 1, "P01", START, None, {}),
    "P03": ("Odessa Fernlow", "Sales manager", "OFFICE", None, 2, "P01", START, None, {}),
    "P04": ("Ruben Marrowby", "Planner", "OFFICE", None, 3, "P01", START, None, {}),
    "P05": ("Lena Hasprill", "Warehouse lead, Medford", "FLOOR", MEDFORD, 4, "P04", START, None, {}),
    "P06": ("Idris Colvane", "Warehouse lead, Portland", "FLOOR", PORTLAND, 5, "P04", START, None, {CHECK: OLD}),
    "P07": ("Greta Stonwick", "Welding lead, Medford", "FLOOR", MEDFORD, 7, "P01", START, None,
            {WELD: OLD, CUT: OLD, CHECK: OLD}),
    "P08": ("Anselm Brightmoor", "Assembly lead, Medford", "FLOOR", MEDFORD, 10, "P01", START, None,
            {FIT: OLD, COAT: OLD, SEAT: OLD, CHECK: OLD}),
    "P09": ("Noor Tamsett", "Cutter and seat maker", "FLOOR", MEDFORD, 6, "P07", START, None,
            {CUT: OLD, SEAT: OLD, COAT: OLD, FIT: OLD, WELD: OLD, CHECK: "2025-06-16"}),
    "P10": ("Halden Wrenfield", "Welding lead, Portland", "FLOOR", PORTLAND, 13, "P01", START, None,
            {WELD: OLD, CUT: OLD, TEST: OLD, CHECK: OLD}),
    "P11": ("Callista Rowmere", "Rigging lead, Portland", "FLOOR", PORTLAND, 15, "P01", START, None,
            {FIT: OLD, COAT: OLD, TEST: OLD, CUT: OLD, WELD: OLD, CHECK: OLD}),
    "P12": ("Joss Penhallet", "Seasonal welder", "FLOOR", MEDFORD, 7, "P07", "2025-02-17", "2025-06-27",
            {WELD: "2025-02-17", CUT: "2025-02-17"}),
    "P13": ("Mirela Ashcombe", "Seasonal boat fitter", "FLOOR", MEDFORD, 10, "P08", "2025-03-03", "2025-05-30",
            {FIT: "2025-03-03", COAT: "2025-03-03", SEAT: "2025-03-03"}),
    "P14": ("Emeric Sallowfield", "Seasonal boat fitter", "FLOOR", PORTLAND, 15, "P11", "2025-03-17", "2025-09-12",
            {FIT: "2025-03-17", COAT: "2025-03-17", CUT: "2025-03-17", TEST: "2025-05-01"}),
    "P15": ("Tavish Cedarholt", "Wooden boat builder", "FLOOR", MEDFORD, 18, "P01", START, None, {WOOD: OLD, COAT: OLD, FIT: OLD, SEAT: OLD}),
    "P16": ("Wilma Thornbeck", "Welder", "FLOOR", PORTLAND, 13, "P10", START, None, {WELD: OLD, CUT: OLD, CHECK: OLD, FIT: OLD}),
    "P17": ("Oswin Larkmere", "Boat rigger", "FLOOR", PORTLAND, 15, "P11", START, None, {FIT: OLD, COAT: OLD, TEST: OLD, CHECK: OLD}),
    "P18": ("Fenna Millrose", "Bookkeeper", "OFFICE", None, 1, "P02", START, None, {}),
    "P19": ("Corwin Ashdell", "Buyer", "OFFICE", None, 3, "P04", START, None, {}),
    "P20": ("Zelda Marchbank", "Orders and online store", "OFFICE", None, 2, "P03", START, None, {}),
    "P21": ("Bram Hollowell", "Shop helper and driver", "FLOOR", MEDFORD, 4, "P04", START, None, {FIT: OLD, SEAT: OLD}),
}

# id: [(from day, BY the HOUR or a YEAR, rate, tax filing, Oregon allowances)]. A raise is a new row, so the old pay stays known.
PAY = {
    "P01": [(START, "YEAR", 80_400.00, "MARRIED", 2)], "P02": [(START, "YEAR", 64_800.00, "SINGLE", 1)],
    "P03": [(START, "YEAR", 72_600.00, "MARRIED", 2)], "P04": [(START, "YEAR", 57_000.00, "SINGLE", 1)],
    "P05": [(START, "HOUR", 20.25, "SINGLE", 1)], "P06": [(START, "HOUR", 20.10, "MARRIED", 2)],
    "P07": [(START, "HOUR", 26.75, "MARRIED", 2)], "P08": [(START, "HOUR", 25.50, "SINGLE", 1)],
    "P09": [(START, "HOUR", 22.75, "SINGLE", 1), ("2025-07-01", "HOUR", 24.00, "SINGLE", 1)],     # signed off as an inspector
    "P10": [(START, "HOUR", 26.75, "SINGLE", 1)], "P11": [(START, "HOUR", 25.50, "MARRIED", 2)],
    "P12": [("2025-02-17", "HOUR", 24.50, "SINGLE", 1)], "P13": [("2025-03-03", "HOUR", 21.50, "SINGLE", 1)],
    "P14": [("2025-03-17", "HOUR", 21.50, "SINGLE", 1)],
    "P15": [(START, "HOUR", 27.00, "MARRIED", 2)], "P16": [(START, "HOUR", 25.00, "SINGLE", 1)], "P17": [(START, "HOUR", 23.50, "MARRIED", 2)],
    "P18": [(START, "YEAR", 48_000.00, "SINGLE", 1)], "P19": [(START, "YEAR", 52_800.00, "MARRIED", 2)],
    "P20": [(START, "YEAR", 44_400.00, "SINGLE", 1)], "P21": [(START, "HOUR", 18.50, "SINGLE", 1)],
}

DAY_HOURS = 8.0
EXTRA_PAY = 1.5             # for every extra hour: a little more generous than the law, which counts by the week
# Extra hours stop at 10 hours a day and 54 a week. Oregon's limit in a factory is 55 a week without written consent
# (oregon.gov/boli, overtime in manufacturing); one hour is kept back for rounding.
MOST_EXTRA_WEEKDAY, MOST_EXTRA_SATURDAY, MOST_EXTRA_WEEK = 2.0, 8.0, 14.0
HEALTH_A_MONTH = 550.00     # the company pays it for people who stay all year. An estimate
# Paid days off. Year-round people also get the calendar's holidays paid. Two weeks of vacation each:
VACATION = {
    "P01": ["2025-08-04", "2025-08-11"], "P02": ["2025-10-06", "2025-10-13"], "P03": ["2025-11-10", "2025-11-17"],
    "P04": ["2025-09-08", "2025-09-15"], "P05": ["2025-10-20", "2025-10-27"], "P06": ["2025-11-24", "2025-12-01"],
    "P18": ["2025-07-14", "2025-11-17"], "P19": ["2025-08-18", "2025-12-15"], "P20": ["2025-09-22", "2025-10-20"], "P21": ["2025-07-07", "2025-09-08"],
}
# The builders ask for these weeks, in this order. A week is granted when the others can cover the work that is due.
WEEKS_ASKED = ["2025-01-06", "2025-10-20", "2025-11-17", "2025-01-13", "2025-10-06", "2025-12-15", "2025-01-27", "2025-12-08",
               "2025-09-22", "2025-02-03", "2025-11-03", "2025-08-18", "2025-07-07", "2025-02-10", "2025-12-22", "2025-07-21",
               "2025-09-08", "2025-08-04", "2025-06-16", "2025-01-20", "2025-10-13", "2025-10-27", "2025-11-10", "2025-12-01"]
VACATION_WEEKS = 2
SICK_DAYS = (0, 5)          # days a year-round person is out sick: fewest, most. Oregon lets people save up 40 hours a year

IRS15 = "irs.gov/pub/irs-prior/p15--2025.pdf"
IRS15T = "irs.gov Publication 15-T, 2025, standard withholding"
OR_FORMULAS = "oregon.gov/dor withholding-tax-formulas_206-436_2025.pdf"
OR_COMBINED = "oregon.gov/dor combined-payroll_211-155-2_2025.pdf"
OED = "Oregon Employment Dept press release, 2024-11-15"
# rule: (name, who pays, PER, rate, ceiling a year or None, who it applies to, account, source)
#   PER: PAY = percent of pay, HOUR = dollars for each hour worked, MONTH = dollars a month, TABLE = the formulas below
#   Paid leave for family or illness: the company's own 0.4% is left out, because it has fewer than 25 people
RULES = {
    "FEDTAX": ("Federal income tax", "PERSON", "TABLE", 0, None, "ALL", "221000", IRS15T),
    "ORTAX": ("Oregon income tax", "PERSON", "TABLE", 0, None, "ALL", "221000", OR_FORMULAS),
    "SOCSEC": ("Social Security", "PERSON", "PAY", 6.2, 176_100, "ALL", "221000", IRS15),
    "MEDICARE": ("Medicare", "PERSON", "PAY", 1.45, None, "ALL", "221000", IRS15),
    "TRANSIT": ("Oregon statewide transit tax", "PERSON", "PAY", 0.1, None, "ALL", "221000", OR_COMBINED),
    "LEAVE": ("Paid Leave Oregon", "PERSON", "PAY", 0.6, 176_100, "ALL", "221000", OR_COMBINED),
    "INJURY": ("Workers' Benefit Fund, half", "PERSON", "HOUR", 0.01, None, "ALL", "221000", OR_COMBINED),
    "SOCSEC-C": ("Social Security, company's half", "COMPANY", "PAY", 6.2, 176_100, "ALL", "621000", IRS15),
    "MEDIC-C": ("Medicare, company's half", "COMPANY", "PAY", 1.45, None, "ALL", "621000", IRS15),
    "FEDJOB": ("Federal unemployment tax", "COMPANY", "PAY", 0.6, 7_000, "ALL", "621000", "irs.gov Topic 759"),
    "ORJOB": ("Oregon unemployment tax, new employer", "COMPANY", "PAY", 2.4, 54_300, "ALL", "621000", OED),
    "TRIMET": ("TriMet transit tax, Portland", "COMPANY", "PAY", 0.8237, None, "PORTLAND", "621000", OR_COMBINED),
    "INJURY-C": ("Workers' Benefit Fund, half", "COMPANY", "HOUR", 0.01, None, "ALL", "621000", OR_COMBINED),
    "COMP-F": ("Injury insurance, shop floor", "COMPANY", "PAY", 3.0, None, "FLOOR", "621000", "Our estimate"),
    "COMP-O": ("Injury insurance, office", "COMPANY", "PAY", 0.2, None, "OFFICE", "621000", "Our estimate"),
    "HEALTH": ("Health insurance", "COMPANY", "MONTH", HEALTH_A_MONTH, None, "ALLYEAR", "622000", "Our estimate"),
}
# Federal withholding, a year: (over this much pay, tax on that much, percent on the rest)
FEDERAL = {
    "SINGLE": [(0, 0, 0), (6_400, 0, 10), (18_325, 1_192.50, 12), (54_875, 5_578.50, 22), (109_750, 17_651, 24)],
    "MARRIED": [(0, 0, 0), (17_100, 0, 10), (40_950, 2_385, 12), (114_050, 11_157, 22), (223_800, 35_302, 24)],
}
# Oregon withholding, a year. Take the federal tax (at most $8,500) and a standard amount off the pay, then use the bands.
# Good for pay up to $125,000 a year; above that Oregon's formulas change.
OREGON_FEDERAL_CAP, OREGON_ALLOWANCE, OREGON_LIMIT = 8_500, 256, 125_000
OREGON = {
    "SINGLE": (2_835, [(0, 256, 4.75), (4_400, 465, 6.75), (11_100, 917, 8.75)], (661, 11_100, 8.75)),
    "MARRIED": (5_670, [(0, 256, 4.75), (8_800, 674, 6.75), (22_200, 1_579, 8.75)], (1_323, 22_200, 8.75)),
}       # standard amount, bands for pay under $50,000, the one band for $50,000 and up
