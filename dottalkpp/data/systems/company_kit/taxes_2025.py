"""Taxes in 2025: on pay, the federal ones and Oregon's, and Oregon's tax on a business. The rates are the real ones, each with its source, simplified for teaching.
NOT TAX ADVICE.

A company in Oregon puts OREGON_RULES in its RULES, with its own insurance after them, and says STATE_TAX = oregon_tax and business_tax = oregon_business_tax. A company in
another state needs that state's rules and formulas beside these.
"""
from __future__ import annotations

IRS15 = "irs.gov/pub/irs-prior/p15--2025.pdf"
IRS15T = "irs.gov Publication 15-T, 2025, standard withholding"
OR_FORMULAS = "oregon.gov/dor withholding-tax-formulas_206-436_2025.pdf"
OR_COMBINED = "oregon.gov/dor combined-payroll_211-155-2_2025.pdf"
OED = "Oregon Employment Dept press release, 2024-11-15"
# rule: (name, who pays, PER, rate, ceiling a year or None, who it applies to, account, source)
#   PER: PAY = percent of pay, HOUR = dollars for each hour worked, MONTH = dollars a month, TABLE = the formulas below
#   who it applies to: ALL, ALLYEAR, a team, or a group of plants the company names in PLANT_GROUPS (TriMet: those in PORTLAND)
#   Paid leave for family or illness: the company's own 0.4% is left out, for a company with fewer than 25 people
OREGON_RULES = {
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


def band(bands, pay):
    over, tax, percent = next(b for b in reversed(bands) if pay >= b[0])
    return tax + (pay - over) * percent / 100


def federal_tax(pay, filing):
    return band(FEDERAL[filing], pay)


def oregon_tax(pay, federal, filing, allowances):
    if pay > OREGON_LIMIT:
        raise ValueError("Oregon's formulas change above $125,000 a year; add them before paying anyone that much")
    standard, low, (tax, over, percent) = OREGON[filing]
    base = max(0.0, pay - min(federal, OREGON_FEDERAL_CAP) - standard)
    held = band(low, base) if pay < 50_000 else tax + (base - over) * percent / 100
    return max(0.0, held - OREGON_ALLOWANCE * allowances)


# Oregon's Corporate Activity Tax: a flat amount plus a percent of what is over the threshold, after a subtraction.
# https://www.oregon.gov/dor/programs/businesses/Pages/corporate-activity-tax.aspx. Below $5,000 there is nothing to
# pay during the year; it is due on April 15 of the next one. Simplified, and not tax advice.
OREGON_BUSINESS_TAX = dict(flat=250.0, percent=0.57, over=1_000_000.0, subtract_percent=35.0)


def oregon_business_tax(oregon_sales, all_sales, cost_of_goods, labor):
    """The tax on a year: Oregon sales, less 35% of Oregon's share of the larger of cost of goods and labor."""
    t = OREGON_BUSINESS_TAX
    counted = oregon_sales - t["subtract_percent"] / 100 * max(cost_of_goods, labor) * oregon_sales / all_sales
    return round(t["flat"] + t["percent"] / 100 * (counted - t["over"]), 2) if counted > t["over"] else 0.0
