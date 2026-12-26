"""Long Tom Creamery: fourteen made-up people and their pay. None is based on anyone real, the owner included. What each fact means: ../../company_kit/pay.py.

Pay is a guess held against published wages: around Eugene, production work averaged $24.12 an hour in May 2025, driving $22.41 and
bookkeeping $25.01 (bls.gov). The tax rates are the real ones for 2025, in company_kit/taxes_2025.py. NOT TAX ADVICE.
"""
from __future__ import annotations

import sys
from pathlib import Path

from ltc_company import PLANT

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit.taxes_2025 import OREGON_RULES, oregon_tax  # noqa: E402

START, OLD = "2025-01-01", "2024-11-01"
MAKE, FILL, PACK, CHECK = "MAKE", "FILL", "PACK", "CHECK"
# id: (name, job, team, plant or None for the office, index of the home cost center, boss, first day, last day or None, {skill: day it was signed off})
PEOPLE = {
    "P01": ("Clara Belle Hazelwood", "Owner and general manager", "OFFICE", None, 0, None, START, None, {}),
    "P02": ("Casper Lindqvist", "Bookkeeper", "OFFICE", None, 0, "P01", START, None, {}),
    "P03": ("Renata Oakes", "Milk and supplies buyer", "OFFICE", None, 0, "P01", START, None, {}),
    "P04": ("Tobias Fenn", "Delivery lead", "OFFICE", None, 0, "P01", START, None, {}),
    "P05": ("Ingrid Vale", "Quality manager", "FLOOR", PLANT, 3, "P01", START, None, {CHECK: OLD}),
    "P06": ("Marcus Tull", "Lead yogurt maker", "FLOOR", PLANT, 1, "P01", START, None, {MAKE: OLD, FILL: OLD, CHECK: OLD}),
    "P07": ("Delia Rourke", "Yogurt maker", "FLOOR", PLANT, 1, "P06", START, None, {MAKE: OLD, FILL: OLD}),
    "P08": ("Hollis Brandt", "Yogurt maker", "FLOOR", PLANT, 1, "P06", START, None, {MAKE: OLD, PACK: OLD, CHECK: OLD}),
    "P09": ("Priya Sandoval", "Filling lead", "FLOOR", PLANT, 2, "P01", START, None, {FILL: OLD, PACK: OLD, CHECK: OLD}),
    "P10": ("Jonah Whitlock", "Filler", "FLOOR", PLANT, 2, "P09", START, None, {FILL: OLD, PACK: OLD}),
    "P11": ("Mavis Teller", "Packer", "FLOOR", PLANT, 2, "P09", START, None, {FILL: OLD, PACK: OLD}),
    "P12": ("Anton Greaves", "Packer and cleaner", "FLOOR", PLANT, 2, "P09", START, None, {PACK: OLD}),
    "P13": ("Lucia Penrose", "Driver", "FLOOR", PLANT, 4, "P04", START, None, {}),
    "P14": ("Wendell Askew", "Driver", "FLOOR", PLANT, 4, "P04", START, None, {}),
}
# id: [(from, HOUR or YEAR, dollars, tax filing, Oregon allowances)]
PAY = {
    "P01": [(START, "YEAR", 76_000.00, "MARRIED", 2)], "P02": [(START, "HOUR", 24.50, "SINGLE", 1)], "P03": [(START, "HOUR", 24.50, "MARRIED", 2)],
    "P04": [(START, "YEAR", 54_000.00, "SINGLE", 1)], "P05": [(START, "YEAR", 56_000.00, "MARRIED", 2)], "P06": [(START, "HOUR", 27.00, "MARRIED", 3)],
    "P07": [(START, "HOUR", 23.50, "SINGLE", 1)], "P08": [(START, "HOUR", 23.50, "SINGLE", 1)], "P09": [(START, "HOUR", 24.50, "MARRIED", 2)],
    "P10": [(START, "HOUR", 20.50, "SINGLE", 1)], "P11": [(START, "HOUR", 20.50, "MARRIED", 2)], "P12": [(START, "HOUR", 20.00, "SINGLE", 1)],
    "P13": [(START, "HOUR", 22.00, "MARRIED", 2)], "P14": [(START, "HOUR", 22.00, "SINGLE", 1)],
}
DAY_HOURS, EXTRA_PAY = 8.0, 1.5
MOST_EXTRA_WEEKDAY, MOST_EXTRA_SATURDAY, MOST_EXTRA_WEEK = 2.0, 8.0, 14.0
SICK_DAYS = (0, 5)
VACATION = {      # people whose work no run waits for choose their weeks; the others get theirs when someone can cover (pay.py)
    "P01": ["2025-08-04", "2025-08-11"], "P02": ["2025-10-06", "2025-10-13"], "P03": ["2025-09-08", "2025-09-15"],
    "P04": ["2025-07-14", "2025-07-21"], "P13": ["2025-06-16", "2025-06-23"], "P14": ["2025-08-18", "2025-08-25"],
}
WEEKS_ASKED = ["2025-07-07", "2025-01-13", "2025-02-03", "2025-03-10", "2025-04-07", "2025-05-05", "2025-06-02", "2025-06-16", "2025-07-21", "2025-08-04",
               "2025-08-18", "2025-09-08", "2025-09-22", "2025-10-06", "2025-10-20", "2025-11-03", "2025-11-17", "2025-12-08", "2025-02-17", "2025-03-24"]
VACATION_WEEKS = 2
RULES = {
    **OREGON_RULES,
    "COMP-F": ("Injury insurance, plant and trucks", "COMPANY", "PAY", 3.0, None, "FLOOR", "621000", "Our estimate"),
    "COMP-O": ("Injury insurance, office", "COMPANY", "PAY", 0.2, None, "OFFICE", "621000", "Our estimate"),
    "HEALTH": ("Health insurance", "COMPANY", "MONTH", 550.00, None, "ALLYEAR", "622000", "Our estimate"),
}
STATE_TAX = oregon_tax
PLANT_GROUPS = {"PORTLAND": []}     # the TriMet tax is for work done in Portland, and nobody here works there
MAY_NOT_CHECK = (MAKE,)
