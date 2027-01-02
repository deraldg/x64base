#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: how one person's pay for one period is worked out from time cards, rates and rules, without any table
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: cascade_payroll.py; tools/cascade_erp/generate_modules.py (the first payday of the sample data); gui/uidef/cascade_payroll_test.py
"""One pay slip, line by line. NOT TAX ADVICE: the rates are the real ones of 2026 and 2027, each with its source, simplified for teaching.

  HOURS       every hour on a time card is paid at the person's rate of that day, one line for each card. The card's own split into normal and
              extra hours is not used: what is overtime depends on the whole week, and is worked out here.
  OVERTIME    is a line of its own for a week: the extra half. Federal law asks for it over 40 hours in a week. In a factory, Oregon also asks for
              it over 10 hours in a day, and the larger of the two is owed. So the hours the federal law asks for are one line, and what Oregon
              asks for on top is another. They must stay apart: only the first is "qualified overtime" on a W-2 (an accountant should confirm this).
              It is paid in the period in which the week ends. A card that comes late changes its week, and the rest is paid then.
  A SALARY    is a year's pay in 24 parts, by weekday when it starts, ends or changes inside the period. No overtime.
  TIME OFF    sick time and vacation are paid at the normal rate. They are not worked, so they do not count for overtime.
  HELD BACK   taxes, and what Pay_Deductions says, after tax.
  ON TOP      what the company owes beside the pay.

The rates are rows of Pay_Rules. Only the bands of the two income taxes are here, because they are tables and not one number.
A new year: add its rows at the end of RULES, all of its taxes, also those that did not change, and its bands. What counts is the year of the PAYDAY.
Left out: tips, Social Security's extra 0.9% above $200,000, local taxes other than Lane Transit, and deductions before tax.
"""
from __future__ import annotations

import datetime as dt
import math
from collections import defaultdict

DAY = dt.timedelta(1)
PERIODS = 24                                # paydays in a year
YEAR_HOURS = 2080                           # a salary's hours in a year
LOOSE = 0.0000005

IRS15, IRS15T = "irs.gov Publication 15, 2026", "irs.gov Publication 15-T, 2026, standard"
OR_TAX, OR_COMBINED = "oregon.gov/dor 150-206-436, 2026", "oregon.gov/dor 150-211-155-2, 2026"
BOLI = "oregon.gov/boli, overtime in manufacturing"
# 2027, looked up on 2027-01-02
IRS15_27, IRS15T_27 = "irs.gov Publication 15, 2027", "irs.gov Publication 15-T, 2027, standard"
OR_TAX_27, OED_27 = "oregon.gov/dor 150-206-436, 2027", "Oregon Employment Department, 2026-11-16"
WBF_27 = "OAR 436-070-0010, WCD Order 26-072, from 2027-01-01"
# The rows Pay_Rules starts with: (code, name, law, who pays, how, rate, limit, from, source).
#   how: PAY = percent of pay, up to the limit in a year; HOUR = dollars for each hour worked; TABLE = the bands below;
#        WEEK and DAY = the extra percent for hours over the limit; MOST and LEAST = a limit that somebody is told about
RULES = [
    ("OT_WEEK", "Overtime, over 40 hours in a week", "FEDERAL", "COMPANY", "WEEK", 50, 40, "2026-01-01", "Fair Labor Standards Act, section 7"),
    ("OT_DAY", "Overtime, over 10 hours in a day", "OREGON", "COMPANY", "DAY", 50, 10, "2026-01-01", BOLI),
    ("MAX_DAY", "Most hours in a day in a factory", "OREGON", "", "MOST", 0, 13, "2026-01-01", BOLI),
    ("MAX_WEEK", "Most hours in a week without consent", "OREGON", "", "MOST", 0, 55, "2026-01-01", BOLI),
    ("MIN_WAGE", "Lowest pay for an hour", "OREGON", "", "MOST", 0, 15.05, "2025-07-01", "oregon.gov/boli, standard counties"),
    ("MIN_WAGE", "Lowest pay for an hour", "OREGON", "", "MOST", 0, 15.55, "2026-07-01", "oregon.gov/boli, standard counties"),
    ("SICK", "Sick time in a year, hours", "COMPANY", "", "MOST", 0, 40, "2026-01-01", "Cascade's own rule, made up"),
    ("VACATION", "Vacation in a year, hours", "COMPANY", "", "MOST", 0, 80, "2026-01-01", "Cascade's own rule, made up"),
    ("UNPAID", "Time off without pay", "COMPANY", "", "MOST", 0, 0, "2026-01-01", "Cascade's own rule, made up"),
    ("FEDTAX", "Federal income tax", "FEDERAL", "PERSON", "TABLE", 0, 0, "2026-01-01", IRS15T),
    ("ORTAX", "Oregon income tax", "OREGON", "PERSON", "TABLE", 0, 0, "2026-01-01", OR_TAX),
    ("SOCSEC", "Social Security", "FEDERAL", "PERSON", "PAY", 6.2, 184500, "2026-01-01", IRS15),
    ("MEDICARE", "Medicare", "FEDERAL", "PERSON", "PAY", 1.45, 0, "2026-01-01", IRS15),
    ("TRANSIT", "Oregon statewide transit tax", "OREGON", "PERSON", "PAY", .1, 0, "2026-01-01", OR_COMBINED),
    ("LEAVE", "Paid Leave Oregon", "OREGON", "PERSON", "PAY", .6, 184500, "2026-01-01", OR_COMBINED),
    ("INJURY", "Workers' Benefit Fund, half", "OREGON", "PERSON", "HOUR", .009, 0, "2026-01-01", OR_COMBINED),
    ("SOCSEC_C", "Social Security, company's half", "FEDERAL", "COMPANY", "PAY", 6.2, 184500, "2026-01-01", IRS15),
    ("MEDICARE_C", "Medicare, company's half", "FEDERAL", "COMPANY", "PAY", 1.45, 0, "2026-01-01", IRS15),
    ("FEDJOB", "Federal unemployment tax", "FEDERAL", "COMPANY", "PAY", .6, 7000, "2026-01-01", "irs.gov Topic 759"),
    ("ORJOB", "Oregon unemployment tax, new employer", "OREGON", "COMPANY", "PAY", 2.4, 56700, "2026-01-01", "Oregon Employment Department, 2025-11-18"),
    ("LANE", "Lane Transit tax", "OREGON", "COMPANY", "PAY", .8, 0, "2026-01-01", OR_COMBINED),
    ("INJURY_C", "Workers' Benefit Fund, company's half", "OREGON", "COMPANY", "HOUR", .009, 0, "2026-01-01", OR_COMBINED),
    # new rules go at the end: pay lines know a rule by its number
    ("MAX_WEEK_OK", "Most hours in a week, agreed in writing", "OREGON", "", "MOST", 0, 60, "2026-01-01", BOLI),
    ("REST", "Hours of rest after 8 hours of work", "OREGON", "", "LEAST", 0, 10, "2026-01-01", BOLI),
    # 2027: every tax has a row, also when it did not change, so that each has a source of its own year
    ("FEDTAX", "Federal income tax", "FEDERAL", "PERSON", "TABLE", 0, 0, "2027-01-01", IRS15T_27),
    ("ORTAX", "Oregon income tax", "OREGON", "PERSON", "TABLE", 0, 0, "2027-01-01", OR_TAX_27),
    ("SOCSEC", "Social Security", "FEDERAL", "PERSON", "PAY", 6.2, 192300, "2027-01-01", IRS15_27),
    ("MEDICARE", "Medicare", "FEDERAL", "PERSON", "PAY", 1.45, 0, "2027-01-01", IRS15_27),
    ("TRANSIT", "Oregon statewide transit tax", "OREGON", "PERSON", "PAY", .1, 0, "2027-01-01", "oregon.gov/dor statewide transit tax, still .001"),
    ("LEAVE", "Paid Leave Oregon", "OREGON", "PERSON", "PAY", .6, 192300, "2027-01-01", OED_27),
    # the whole is 2.4 cents an hour: 2.2 for the fund, and .2 that is new, for the Bureau of Labor and Industries (BOLI)
    ("INJURY", "Workers' Benefit Fund and BOLI, half", "OREGON", "PERSON", "HOUR", .012, 0, "2027-01-01", WBF_27),
    ("SOCSEC_C", "Social Security, company's half", "FEDERAL", "COMPANY", "PAY", 6.2, 192300, "2027-01-01", IRS15_27),
    ("MEDICARE_C", "Medicare, company's half", "FEDERAL", "COMPANY", "PAY", 1.45, 0, "2027-01-01", IRS15_27),
    ("FEDJOB", "Federal unemployment tax", "FEDERAL", "COMPANY", "PAY", .6, 7000, "2027-01-01", "irs.gov Publication 926, 2027"),
    ("ORJOB", "Oregon unemployment tax, new employer", "OREGON", "COMPANY", "PAY", 2.1, 58600, "2027-01-01", OED_27),
    ("LANE", "Lane Transit tax", "OREGON", "COMPANY", "PAY", .8, 0, "2027-01-01", "oregon.gov/dor 150-211-155-2: 2026 and beyond, .0080"),
    ("INJURY_C", "Workers' Benefit Fund and BOLI, company", "OREGON", "COMPANY", "HOUR", .012, 0, "2027-01-01", WBF_27),
]
# What is owed for a payday, by who it goes to: (name, the rules in it, when it is due: the 15th of the NEXT month, or the end of the month after the QUARTER)
OWED = [
    ("Federal income tax and Social Security", ("FEDTAX", "SOCSEC", "MEDICARE", "SOCSEC_C", "MEDICARE_C"), "NEXT"),
    ("Oregon income tax", ("ORTAX",), "NEXT"),
    ("Oregon statewide transit tax", ("TRANSIT",), "QUARTER"),
    ("Paid Leave Oregon", ("LEAVE",), "QUARTER"),
    ("Workers' Benefit Fund", ("INJURY", "INJURY_C"), "QUARTER"),
    ("Federal unemployment tax", ("FEDJOB",), "QUARTER"),
    ("Oregon unemployment tax", ("ORJOB",), "QUARTER"),
    ("Lane Transit tax", ("LANE",), "QUARTER"),
]

# The bands of the two income taxes, year by year. A payday uses those of its own year, and of no other.
# FEDERAL: withholding in a year, when box 2(c) of the W-4 is not ticked: what is taken off first, and (over, tax on that much, percent of the rest)
FEDERAL = {
    2026: {
        "SINGLE": (8600, [(0, 0, 0), (7500, 0, 10), (19900, 1240, 12), (57900, 5800, 22), (113200, 17966, 24), (209275, 41024, 32), (263725, 58448, 35), (648100, 192979.25, 37)]),
        "MARRIED": (12900, [(0, 0, 0), (19300, 0, 10), (44100, 2480, 12), (120100, 11600, 22), (230700, 35932, 24), (422850, 82048, 32), (531750, 116896, 35), (788000, 206583.5, 37)]),
    },
    2027: {
        "SINGLE": (8600, [(0, 0, 0), (8000, 0, 10), (20800, 1280, 12), (60025, 5987, 22), (117125, 18549, 24), (216325, 42357, 32), (272550, 60349, 35), (669375, 199237.75, 37)]),
        "MARRIED": (12900, [(0, 0, 0), (20300, 0, 10), (45900, 2560, 12), (124350, 11974, 22), (238550, 37098, 24), (436950, 84714, 32), (549400, 120698, 35), (813950, 213290.5, 37)]),
    },
}
# OREGON: withholding in a year: the standard amount, the bands for pay under $50,000, and those for $50,000 and up
OREGON = {
    2026: {
        "SINGLE": (2910, [(0, 263, 4.75), (4550, 479, 6.75), (11400, 941, 8.75)], [(11400, 678, 8.75), (125000, 10618, 9.9)]),
        "MARRIED": (5820, [(0, 263, 4.75), (9100, 695, 6.75), (22800, 1620, 8.75)], [(22800, 1357, 8.75), (250000, 21237, 9.9)]),
    },
    2027: {
        "SINGLE": (3000, [(0, 272, 4.75), (4700, 495, 6.75), (11750, 971, 8.75)], [(11750, 699, 8.75), (125000, 10608, 9.9)]),
        "MARRIED": (6000, [(0, 272, 4.75), (9400, 719, 6.75), (23500, 1671, 8.75)], [(23500, 1399, 8.75), (250000, 21218, 9.9)]),
    },
}
ALLOWANCE = {2026: 263, 2027: 272}
# how much federal tax Oregon lets somebody take off: (from this much pay, at most)
FEDERAL_OFF = {
    2026: {"SINGLE": [(0, 8750), (125000, 7000), (130000, 5250), (135000, 3500), (140000, 1750), (145000, 0)],
           "MARRIED": [(0, 8750), (250000, 7000), (260000, 5250), (270000, 3500), (280000, 1750), (290000, 0)]},
    2027: {"SINGLE": [(0, 9000), (125000, 7200), (130000, 5400), (135000, 3600), (140000, 1800), (145000, 0)],
           "MARRIED": [(0, 9000), (250000, 7200), (260000, 5400), (270000, 3600), (280000, 1800), (290000, 0)]},
}
TAX_YEARS = tuple(sorted(FEDERAL))          # the years that somebody looked up. A payday of another year is refused


def cents(x):
    """To the cent, halves away from 0."""
    return math.floor(abs(x) * 100 + .5 + 1e-7) / 100 * (1 if x >= 0 else -1)


def band(bands, pay):
    over, tax, percent = next(b for b in reversed(bands) if pay >= b[0])
    return tax + (pay - over) * percent / 100


def federal_tax(pay, filing, year):
    off, bands = FEDERAL[year][filing]
    return band(bands, max(0.0, pay - off))


def oregon_tax(pay, federal, filing, allowances, year):
    # three allowances or more use the married bands, and a high pay has no allowances
    way = "MARRIED" if filing == "MARRIED" or allowances >= 3 else "SINGLE"
    standard, low, high = OREGON[year][way]
    most = next(m for over, m in reversed(FEDERAL_OFF[year][filing]) if pay >= over)
    base = max(0.0, pay - min(federal, most) - standard)
    if pay > (200000 if filing == "MARRIED" else 100000):
        allowances = 0
    return max(0.0, (band(low, base) if pay < 50000 else band([(0, 0, 0), *high], base)) - ALLOWANCE[year] * allowances)


def week_of(day):
    """The Sunday a week begins on."""
    return day - DAY * ((day.weekday() + 1) % 7)


def weekdays(first, last):
    return [d for d in (first + DAY * i for i in range((last - first).days + 1)) if d.weekday() < 5]


def rules_on(rows, day):
    """{code: its row, the newest that counts on a day}. rows: dicts with code, name, law, payer, how, rate, limit, start."""
    out = {}
    for r in sorted(rows, key=lambda r: r["start"]):
        if r["start"] <= str(day):
            out[r["code"]] = r
    return out


def not_of(rules, year):
    """The taxes of a year whose row in rules is of another year. A table of rules from before that year was added has some, and last year's rate must not be used in silence."""
    return [r["name"] for c, r in rules.items() if r["start"] < f"{year}-01-01" and any(c == x[0] and x[4] in ("PAY", "HOUR", "TABLE") and x[7] == f"{year}-01-01" for x in RULES)]


def first_rules():
    """RULES as the rows of Pay_Rules, for rules_on()."""
    return [dict(id=n, code=c, name=name, law=law, payer=payer, how=how, rate=rate, limit=limit, start=start) for n, (c, name, law, payer, how, rate, limit, start, _source) in enumerate(RULES, 1)]


def terms_on(terms, day):
    """What somebody is paid on a day: the newest of terms that has begun, or None."""
    return next((t for t in sorted(terms, key=lambda t: (t["start"], t["id"]), reverse=True) if t["start"] <= str(day)), None)


def overtime(hours, rules, factory):
    """hours: {day: hours} of one week. Returns (hours the federal law asks the extra half for, hours Oregon asks for on top)."""
    week = max(0.0, sum(hours.values()) - rules["OT_WEEK"]["limit"])
    days = sum(max(0.0, h - rules["OT_DAY"]["limit"]) for h in hours.values()) if factory else 0.0
    return round(week, 6), round(max(0.0, days - week), 6)


def slip(first, last, rules, terms, new, old=(), had=None, off=(), held=(), before=0.0, left=None):
    """One person's pay for a period, as lines.

    rules       rules_on(the payday): its bands are those of the year that the row of the federal income tax is from
    new, old    time cards: dicts of id, day, hours, job. new ones are paid now, old ones were paid on an earlier payday
    had         {(week, rule code): hours of overtime paid already}
    off         time off: dicts of id, kind, text, hours, and terms' day
    held        Pay_Deductions: dicts of kind, amount
    before      pay earlier in the same year
    left        the last day of somebody who left"""
    lines, had = [], had or {}
    how = terms_on(terms, left or last) or (sorted(terms, key=lambda t: t["start"])[0] if terms else None)
    if how is None:
        return []

    def line(kind, text, amount, hours=0.0, rate=0.0, rule=None, **more):
        lines.append(dict(kind=kind, text=text, hours=round(hours, 6), rate=round(rate, 6), amount=cents(amount), rule=rule, **more))

    # the hours, a line for each card
    for c in sorted(new, key=lambda c: (c["day"], c["id"])):
        t = terms_on(terms, c["day"]) or how
        rate = t["rate"] if t["type"] == "HOURLY" else 0.0
        line("WORK", f"Worked {c['day']:%a} {c['day']}" + ("" if rate else ", in the salary"), c["hours"] * rate, c["hours"], rate, card=c["id"], job=c["job"])
    # the extra half, for each week that is over by the end of the period
    weeks = defaultdict(list)
    for c in [*new, *old]:
        weeks[week_of(c["day"])].append(c)
    for sunday, cards in sorted(weeks.items()):
        if sunday + DAY * 6 > last or not (sunday + DAY * 6 >= first or any(c in new for c in cards)):
            continue
        each, money = defaultdict(float), 0.0
        for c in cards:
            t = terms_on(terms, c["day"]) or how
            if t["type"] == "HOURLY":
                each[c["day"]] += c["hours"]
                money += c["hours"] * t["rate"]
        if not each:
            continue
        factory = any((terms_on(terms, d) or how)["extra"] == "FACTORY" for d in each)
        for code, due, why in zip(("OT_WEEK", "OT_DAY"), overtime(each, rules, factory), (
                f"{sum(each.values()):g} hours in the week of {sunday}", f"Days over {rules['OT_DAY']['limit']:g} hours, week of {sunday}")):
            due = round(due - had.get((str(sunday), code), 0.0), 6)
            if abs(due) > LOOSE:
                rate = money / sum(each.values()) * rules[code]["rate"] / 100
                line("PREMIUM", why, due * rate, due, rate, rule=rules[code], week=str(sunday))
    # a salary, by the weekdays of each rate in it
    days, parts = weekdays(first, last), {}
    for d in days:
        t = terms_on(terms, d)
        if t and t["type"] == "SALARY" and (left is None or d <= left):
            parts.setdefault(t["id"], [t, 0])[1] += 1
    for t, n in parts.values():
        line("SALARY", "A part of the year's salary" + ("" if n == len(days) else f", {n} of {len(days)} days"), t["rate"] / PERIODS * n / len(days), rate=t["rate"])
    # time off
    for x in off:
        t = terms_on(terms, x["day"]) or how
        unpaid, yearly = x["kind"] == "UNPAID", t["type"] == "SALARY"
        rate = t["rate"] / YEAR_HOURS if yearly else t["rate"]
        pays = (-1 if unpaid else 0) if yearly else (0 if unpaid else 1)
        line("OFF", x["text"] + (", in the salary" if yearly and not unpaid else ""), pays * x["hours"] * rate, x["hours"], rate, leave=x["id"], unpaid=unpaid)
    pay = cents(sum(x["amount"] for x in lines))
    if pay <= 0:
        return lines
    worked = sum(x["hours"] for x in lines if x["kind"] == "WORK" and x["rate"])
    if parts:
        worked += 8 * sum(n for _t, n in parts.values()) - sum(x["hours"] for x in off)
    year = int(rules["FEDTAX"]["start"][:4])
    federal = cents(federal_tax(pay * PERIODS, how["filing"], year) / PERIODS)
    for code, r in rules.items():
        if r["how"] not in ("PAY", "HOUR", "TABLE"):
            continue
        taxed = max(0.0, min(pay, r["limit"] - before)) if r["limit"] else pay
        amount = taxed * r["rate"] / 100 if r["how"] == "PAY" else max(0.0, worked) * r["rate"] if r["how"] == "HOUR" else federal if code == "FEDTAX" else \
            oregon_tax(pay * PERIODS, federal * PERIODS, how["filing"], how["allowances"], year) / PERIODS
        if cents(amount):
            line("HELD" if r["payer"] == "PERSON" else "COMPANY", r["name"], amount, worked if r["how"] == "HOUR" else 0, r["rate"], rule=r)
    for x in held:
        line("HELD", x["kind"], x["amount"])
    return lines


def added(lines, *kinds):
    """What lines of some kinds add up to. A difference that a payroll service reported counts with its own kind."""
    return cents(sum(x["amount"] for x in lines if x["kind"].removeprefix("SVC ") in kinds))


PAY = ("WORK", "PREMIUM", "SALARY", "OFF")


def totals(lines):
    """The one row of Payroll_Runs that the lines of a slip add up to."""
    of = lambda *codes: cents(sum(x["amount"] for x in lines if x["rule"] and x["rule"]["code"] in codes))  # noqa: E731
    gross, held = added(lines, *PAY), added(lines, "HELD")
    federal, state, social = of("FEDTAX"), of("ORTAX"), of("SOCSEC", "MEDICARE")
    extra = sum(x["hours"] for x in lines if x["kind"] == "PREMIUM")
    return dict(Hours_Regular=round(sum(x["hours"] for x in lines if x["kind"] in ("WORK", "OFF") and not x.get("unpaid")) - extra, 6), Hours_OT=round(extra, 6), Gross_Pay=gross, Tax_Federal=federal, Tax_State=state, Tax_FICA=social,
                Deductions=cents(held - federal - state - social), Net_Pay=cents(gross - held))


def due_on(day, when):
    """When something held back on a payday has to be paid."""
    month = day.month + 1 if when == "NEXT" else (day.month - 1) // 3 * 3 + 5        # the 15th of the next month, or the day before the 1st of the second month after the quarter
    first = dt.date(day.year + (month - 1) // 12, (month - 1) % 12 + 1, 1)
    return first + DAY * 14 if when == "NEXT" else first - DAY


def owed(slips, day):
    """What is owed for a payday, by who it goes to: [(name, dollars, due)]. slips: the lines of every slip."""
    each, other = defaultdict(float), defaultdict(float)
    for x in (x for lines in slips for x in lines if x["kind"].removeprefix("SVC ") in ("HELD", "COMPANY")):
        if x["rule"]:
            each[x["rule"]["code"]] += x["amount"]
        else:
            other[x["text"]] += x["amount"]
    known = [c for _n, codes, _w in OWED for c in codes]
    out = [(name, cents(sum(each[c] for c in codes)), due_on(day, when)) for name, codes, when in OWED]
    out += [(code, cents(v), due_on(day, "NEXT")) for code, v in each.items() if code not in known] + [(name, cents(v), due_on(day, "NEXT")) for name, v in other.items()]
    return [x for x in out if x[1]]


def shares(slips):
    """What goes to which account: pay for hours on work orders, all other pay, and what the company owes on top."""
    every = [x for lines in slips for x in lines]
    jobs = cents(sum(x["amount"] for x in every if x["kind"] == "WORK" and x.get("job")))
    return jobs, cents(added(every, *PAY) - jobs), added(every, "COMPANY"), added(every, "HELD")
