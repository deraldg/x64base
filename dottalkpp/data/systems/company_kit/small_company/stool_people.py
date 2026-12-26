"""Kit Test Stool Company: three made-up people and their pay. What each fact means: ../../oregon_rain_forest/scripts/orf_people.py."""
from __future__ import annotations

import sys
from pathlib import Path

from stool_company import SHOP

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit.taxes_2025 import OREGON_RULES, oregon_tax  # noqa: E402

START, OLD = "2025-01-01", "2024-12-02"
PEOPLE = {
    "P01": ("Test Person One", "Owner", "OFFICE", None, 0, None, START, None, {}),
    "P02": ("Test Person Two", "Stool maker", "FLOOR", SHOP, 1, "P01", START, None, {"WOOD": OLD, "FINISH": OLD, "CHECK": OLD}),
    "P03": ("Test Person Three", "Stool maker", "FLOOR", SHOP, 1, "P01", START, None, {"WOOD": OLD, "FINISH": OLD, "CHECK": OLD}),
}
PAY = {"P01": [(START, "YEAR", 48_000.00, "SINGLE", 1)], "P02": [(START, "HOUR", 20.00, "SINGLE", 1)], "P03": [(START, "HOUR", 20.00, "MARRIED", 2)]}
DAY_HOURS, EXTRA_PAY = 8.0, 1.5
MOST_EXTRA_WEEKDAY, MOST_EXTRA_SATURDAY, MOST_EXTRA_WEEK = 2.0, 8.0, 14.0
SICK_DAYS = (0, 0)      # too kind to the test: with one of the two makers away, nobody is left who may inspect the other's stools
VACATION = {"P01": ["2025-07-07"], "P02": [], "P03": []}
VACATION_WEEKS, WEEKS_ASKED = 0, []     # for the same reason. A real company of this size needs a third maker
RULES = OREGON_RULES
STATE_TAX = oregon_tax
PLANT_GROUPS = {"PORTLAND": []}     # the TriMet tax is for work done in Portland, and nobody here does any
MAY_NOT_CHECK = ("WOOD",)
