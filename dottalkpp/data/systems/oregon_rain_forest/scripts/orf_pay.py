"""Oregon Rain Forest LLC: who did the work, the time cards, and the pay. generate_orf.py calls build() after the year has run.

  1. Who:   each finished step of a run gets one trained person. Nobody checks a boat they welded, fitted or built of wood.
  2. Time:  a card for each person and day. When the steps do not fit in the normal day, extra hours are added.
  3. Pay:   twice a month the cards and the rates become pay slips, and each slip's lines become a journal entry.
  4. Taxes: what was held back and what the company owes on top is paid over on the 15th of the next month.

The facts are in orf_people.py. The rates are real for 2025 but simplified for teaching. NOT TAX ADVICE.
"""
from __future__ import annotations

import datetime as dt
import math
import random
from collections import defaultdict

import orf_company as co
import orf_people as pp

DAY = dt.timedelta(days=1)
WORKED = ("WORK", "EXTRA")          # kinds of time that were spent working; the other kinds are paid days off
TRIES = 12                          # how often a plan may start again with the hard runs first
MAY_NOT_CHECK = ("WELD", "FIT", "WOOD")     # whoever did one of these in a run does not do its inspection


def cents(x):
    return math.floor(abs(x) * 100 + 0.5 + 1e-7) / 100 * (1 if x >= 0 else -1)


def date(text):
    return dt.date.fromisoformat(text)


# ---------------------------------------------------------------- taxes, one year's pay at a time
def band(bands, pay):
    over, tax, percent = next(b for b in reversed(bands) if pay >= b[0])
    return tax + (pay - over) * percent / 100


def federal_tax(pay, filing):
    return band(pp.FEDERAL[filing], pay)


def oregon_tax(pay, federal, filing, allowances):
    if pay > pp.OREGON_LIMIT:
        raise ValueError("Oregon's formulas change above $125,000 a year; add them before paying anyone that much")
    standard, low, (tax, over, percent) = pp.OREGON[filing]
    base = max(0.0, pay - min(federal, pp.OREGON_FEDERAL_CAP) - standard)
    held = band(low, base) if pay < 50_000 else tax + (base - over) * percent / 100
    return max(0.0, held - pp.OREGON_ALLOWANCE * allowances)


def applies(who, person):
    """Does a rule for this group cover this person?"""
    _name, _job, team, plant, _cc, _boss, _first, last, _skills = person
    return {"ALL": True, "ALLYEAR": last is None, "PORTLAND": plant == co.PORTLAND}.get(who, who == team)


# ---------------------------------------------------------------- the calendar of each person
def days_off(year, calendar, seed):
    """{(person, day): (kind, hours)} for paid days off, and nothing else."""
    rnd = random.Random(f"sick {seed}")     # its own dice, so the rest of the year stays as it was
    off = {}
    weekdays = [d for d in (dt.date(year, 1, 1) + DAY * i for i in range(366)) if d.year == year and d.weekday() < 5]
    for p, (*_x, first, last, _skills) in pp.PEOPLE.items():
        if last:
            continue
        for d in weekdays:
            if d not in calendar.index:
                off[p, d] = "HOLIDAY"
        for monday in pp.VACATION.get(p, []):
            off.update(week_off(p, monday, off))
        well = [d for d in weekdays if (p, d) not in off]
        off.update({(p, d): "SICK" for d in rnd.sample(well, rnd.randint(*pp.SICK_DAYS))})
    return off


def week_off(p, monday, off):
    days = [date(monday) + DAY * i for i in range(5)]
    return {(p, d): "VACATION" for d in days if (p, d) not in off}


def plan(runs, year, calendar, off):
    """Grant each builder two weeks of vacation when the others can cover for them. Returns the crew and the extra hours."""
    urgent = []
    best = assign(runs, year, calendar, off, urgent)
    if isinstance(best, str):
        raise SystemExit(f"STOP: {best} Hire, train, or build fewer boats.")
    for p, person in pp.PEOPLE.items():
        if p in pp.VACATION or person[7]:
            continue
        granted = 0
        for monday in pp.WEEKS_ASKED:
            week = week_off(p, monday, off)
            if granted == pp.VACATION_WEEKS or len(week) < 5:
                continue
            answer = assign(runs, year, calendar, {**off, **week}, tried := list(urgent))
            if not isinstance(answer, str):
                off.update(week)
                best, granted, urgent = answer, granted + 1, tried
        if granted < pp.VACATION_WEEKS:
            raise SystemExit(f"STOP: {person[0]} gets {granted} of {pp.VACATION_WEEKS} weeks of vacation. Hire or train someone.")
    return best


def normal_days(p, year, calendar, off):
    first, last = date(pp.PEOPLE[p][6]), date(pp.PEOPLE[p][7] or f"{year}-12-31")
    return [d for d in calendar.days if max(first, dt.date(year, 1, 1)) <= d <= last and (p, d) not in off]


# ---------------------------------------------------------------- who does what
def assign(runs, year, calendar, off, urgent):
    """Give every reported step one person, and work out the extra hours. Runs due first are placed first. A run that
    finds nobody becomes urgent: it is placed before the others, and the whole plan starts again. When that does not
    help either, the answer is a sentence that says who is missing."""
    for _try in range(TRIES):
        answer = place(runs, year, calendar, off, urgent)
        if len(answer) == 2:
            return answer
        run, _why, _no = answer
        if run in urgent:
            urgent.remove(run)
        urgent.insert(0, run)
    return answer[1]


def place(runs, year, calendar, off, urgent):
    """One try at a plan: (crew, extra hours), or (run, what is missing, None)."""
    free, extra, crew = defaultdict(float), defaultdict(float), []
    room = defaultdict(float)           # extra hours still allowed, by person and day
    week = defaultdict(lambda: pp.MOST_EXTRA_WEEK)      # and by person and Monday

    def spare(p, days):
        """Extra hours a person can still work in these days."""
        by_week = defaultdict(float)
        for d in days:
            by_week[d - DAY * d.weekday()] += room[p, d]
        return sum(min(h, week[p, monday]) for monday, h in by_week.items())

    for p, person in pp.PEOPLE.items():
        if not person[8]:
            continue
        for d in normal_days(p, year, calendar, off):
            free[p, d] = pp.DAY_HOURS
            room[p, d] = pp.MOST_EXTRA_WEEKDAY
            if d.weekday() == 4 and (p, d + DAY) not in off and (d + DAY).year == year and str(d) != person[7]:
                room[p, d + DAY] = pp.MOST_EXTRA_SATURDAY
    done = sorted((r for r in runs if r["reports"]), key=lambda r: (
        urgent.index(r["aufnr"]) if r["aufnr"] in urgent else len(urgent), r["reports"][-1]["DONE_DAY"], r["aufnr"]))
    for run in done:
        report_days = sorted({date(rep["DONE_DAY"]) for rep in run["reports"]})
        begins = dict(zip(report_days, [run["began"]] + [d + DAY for d in report_days]))    # a step has the days since the last report
        did = {}
        steps = [(i, co.ERG_KINDS[code][0], rep["MINUTES"] / 60, date(rep["DONE_DAY"])) for i, ((code, _t, _h), rep)
                 in enumerate(zip(co.MADE[run["mat"]][5], run["reports"]), 1)]
        for step, kind, hours, end in sorted(steps, key=lambda s: (s[1] == "CHECK", -s[2])):     # the inspection is given out last
            best, span = None, [begins[end] + DAY * i for i in range((end - begins[end]).days + 1)]
            for p, person in pp.PEOPLE.items():
                if person[3] != run["plant"] or kind not in person[8] or date(person[8][kind]) > run["began"]:
                    continue
                if kind == "CHECK" and any(did.get(k) == p for k in MAY_NOT_CHECK):
                    continue
                normal = sum(free[p, d] for d in span)
                if normal + spare(p, span) >= hours - 1e-9:
                    rank = (max(0.0, hours - normal), -normal, p)
                    best = min(best, rank) if best else rank
            if not best:
                return run["aufnr"], (f"nobody at plant {run['plant']} has {hours:.1f} free hours for {kind} in run "
                                      f"{run['aufnr']}, {span[0]} to {end}."), None
            p, left = best[2], hours
            for d in span:
                use = min(left, free[p, d])
                free[p, d], left = free[p, d] - use, left - use
            for d in span:
                monday = d - DAY * d.weekday()
                use = min(left, room[p, d], week[p, monday])
                week[p, monday] -= use
                room[p, d], extra[p, d], left = room[p, d] - use, extra[p, d] + use, left - use
            did[kind] = p
            crew.append((run["aufnr"], step, p))
    return sorted(crew), {k: math.ceil(v * 4 - 1e-6) / 4 for k, v in extra.items() if v > 1e-6}


def time_cards(year, calendar, off, extra):
    cards = {}
    for p in pp.PEOPLE:
        for d in normal_days(p, year, calendar, off):
            cards[p, d, "WORK"] = pp.DAY_HOURS
    cards.update({(p, d, kind): pp.DAY_HOURS for (p, d), kind in off.items()})
    cards.update({(p, d, "EXTRA"): h for (p, d), h in extra.items()})
    return dict(sorted(cards.items()))


# ---------------------------------------------------------------- the pay
def pay_runs(year, calendar):
    """(pay run, first day, last day, pay day) twice a month. Pay day is the last workday of the period."""
    out = []
    for m in range(1, 13):
        end = dt.date(year + m // 12, m % 12 + 1, 1) - DAY
        for half, a, z in (("A", dt.date(year, m, 1), dt.date(year, m, 15)), ("B", dt.date(year, m, 16), end)):
            out.append((f"{year}-{m:02d}{half}", a, z, max(d for d in calendar.days if d <= z)))
    return out


def terms_on(p, day):
    return [t for t in pp.PAY[p] if date(t[0]) <= day][-1]


def slip(p, first, last, cards, so_far):
    """One person's pay slip for one period: [(kind, hours, amount)]. so_far: pay earlier in the year."""
    person = pp.PEOPLE[p]
    hours = defaultdict(float)
    for (who, d, kind), h in cards.items():
        if who == p and first <= d <= last:
            hours[kind] += h
    if not hours:
        return []
    _from, per, rate, filing, allowances = terms_on(p, last)
    normal = sum(h for k, h in hours.items() if k != "EXTRA")
    lines, half = [], cents(rate / 24)
    for kind in sorted(hours, key=lambda k: (k == "WORK", k)):      # normal work last: it takes up a salary's odd cent
        if per == "HOUR":
            lines.append((kind, hours[kind], cents(hours[kind] * rate * (pp.EXTRA_PAY if kind == "EXTRA" else 1))))
        elif kind == "WORK":
            lines.append((kind, hours[kind], cents(half - sum(a for _k, _h, a in lines))))
        else:
            lines.append((kind, hours[kind], cents(half * hours[kind] / normal)))
    if per == "YEAR" and "WORK" not in hours:       # away the whole period: the last line takes up the odd cent
        kind, h, amount = lines[-1]
        lines[-1] = (kind, h, cents(amount + half - sum(a for _k, _h, a in lines)))
    pay = cents(sum(a for _k, _h, a in lines))
    worked = sum(hours[k] for k in WORKED)
    federal = cents(federal_tax(pay * 24, filing) / 24)
    for rule, (_name, _payer, by, rate, ceiling, who, _account, _source) in pp.RULES.items():
        if not applies(who, person):
            continue
        taxed = pay if ceiling is None else max(0.0, min(pay, ceiling - so_far))
        amount = {"PAY": taxed * rate / 100, "HOUR": worked * rate, "MONTH": rate / 2,
                  "TABLE": federal if rule == "FEDTAX" else oregon_tax(pay * 24, federal * 24, filing, allowances) / 24}[by]
        if cents(amount):
            lines.append((rule, None, cents(amount)))
    return lines


def split(amount, weights):
    """Share an amount over the cost centers, to the cent."""
    whole, left, out = sum(weights.values()), amount, []
    for k, w in sorted(weights.items())[:-1]:
        out.append((k, cents(amount * w / whole)))
        left -= out[-1][1]
    return out + [(sorted(weights)[-1], cents(left))]


def build(W, runs, calendar, year, seed, center_of_erg, centers, post):
    """Write the people tables and post the pay. post(day, kind, key, lines) makes one journal entry."""
    off = days_off(year, calendar, seed)
    crew, extra = plan(runs, year, calendar, off)
    cards = time_cards(year, calendar, off, extra)
    end = dt.date(year, 12, 31)
    for p, (name, job, team, plant, cc, boss, first, last, skills) in pp.PEOPLE.items():
        W.add("PEOPLE", PERSON=p, NAME=name, JOB=job, TEAM=team, PLANT=plant, COSTCENTER=centers[cc], BOSS=boss,
              FIRST_DAY=first, LAST_DAY=last)
        for kind, day in skills.items():
            W.add("SKILLS", PERSON=p, KIND=kind, SIGNED_OFF=day)
        for day, per, rate, filing, allowances in pp.PAY[p]:
            W.add("PAYRATES", PERSON=p, FROM_DAY=day, PER=per, RATE=rate, FILING=filing, ALLOWANCES=allowances)
    for rule, (name, payer, by, rate, ceiling, who, account, source) in pp.RULES.items():
        W.add("PAYRULES", RULE=rule, NAME=name, PAID_BY=payer, PER=by, RATE=rate, CEILING=ceiling, APPLIES_TO=who,
              ACCOUNT=account, SOURCE=source)
    for run, step, p in crew:
        W.add("RUN_CREW", RUN=run, STEP=step, PERSON=p)
    for (p, d, kind), h in cards.items():
        W.add("TIMECARDS", PERSON=p, DAY=d.isoformat(), KIND=kind, HOURS=h)

    # minutes each person reported, by day and cost center: the books charge the pay to where the work was done
    where = defaultdict(lambda: defaultdict(float))
    who = {(run, step): p for run, step, p in crew}
    for r in runs:
        for i, (rep, (code, _t, _h)) in enumerate(zip(r["reports"], co.MADE[r["mat"]][5]), 1):
            where[who[r["aufnr"], i], date(rep["DONE_DAY"])][center_of_erg[code, r["plant"]]] += rep["MINUTES"]
    so_far, owed = defaultdict(float), defaultdict(float)
    entries = []
    for key, first, last, payday in pay_runs(year, calendar):
        W.add("PAYRUNS", PAYRUN=key, FIRST_DAY=first.isoformat(), LAST_DAY=last.isoformat(), PAY_DAY=payday.isoformat())
        costs, paid, held = defaultdict(float), 0.0, 0.0
        for p, person in pp.PEOPLE.items():
            lines = slip(p, first, last, cards, so_far[p])
            weights = defaultdict(float)
            for (who_, d), minutes in where.items():
                if who_ == p and first <= d <= last:
                    for k, m in minutes.items():
                        weights[k] += m
            for i, (kind, h, amount) in enumerate(lines, 1):
                W.add("PAYLINES", PAYRUN=key, PERSON=p, LINE=i, KIND=kind, HOURS=h, AMOUNT=amount)
                rule = pp.RULES.get(kind)
                if rule and rule[1] == "PERSON":
                    paid, held = paid - amount, held + amount
                    continue
                account = rule[6] if rule else "620000" if kind in WORKED else "623000"
                for k, share in split(amount, weights or {centers[person[4]]: 1}):
                    costs[account, k] += share
                if rule:
                    held += amount
                else:
                    paid, so_far[p] = paid + amount, so_far[p] + amount
        owed[first.month] += held
        entries.append((payday, "PAYRUN", key, [dict(acct=a, amt=cents(v), COSTCENTER=k) for (a, k), v in sorted(costs.items())]
                        + [dict(acct="110000", amt=-cents(paid)), dict(acct="221000", amt=-cents(held))]))
    for month, amount in owed.items():
        day = calendar.on_or_after(dt.date(year + month // 12, month % 12 + 1, 15))
        if day <= end:
            entries.append((day, "PAYTAX", f"{year}-{month:02d}",
                            [dict(acct="221000", amt=cents(amount)), dict(acct="110000", amt=-cents(amount))]))
    for day, kind, key, lines in sorted(entries, key=lambda e: (e[0], e[1])):
        post(day, kind, key, lines)
