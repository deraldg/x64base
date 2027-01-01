#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the one scheduling engine of Cascade V2: times on a calendar, the rules for people and the rules for jobs, without any table
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: cascade_scheduling.py; gui/uidef/cascade_scheduling_test.py
"""One calendar for people and for jobs. A time is a number of minutes, and a span is (begin, end). The two meet at a work center and a day.

  BOTH        nothing is in two places at once: not a person, and not a work center, which works on one job at a time.

  PEOPLE      a shift of 6 hours or more has half an hour for a meal, not paid and not worked, that is over 5 hours after the shift began.
              Oregon's rules for factories: no more than 13 hours of work in any 24, 10 hours of rest after 8 hours of work or more, and no more than 55
              hours in a week, or 60 when the person agreed in writing. Shifts less than an hour apart count as one. What a week costs comes from the
              rules that Payroll pays by (cascade_pay_rules.py), before anybody has worked it.

  JOBS        the steps of a work order come one after the other. A step needs its setup time once, and its time for each piece that is still to come.
              It is worked on only while somebody who is trained for the work center is there, and no more hours in a day than the center has. It can wait
              over a meal, a night or a weekend, but no other job comes between. Nothing starts before its parts are here.
              The job that is due first goes first, then the one with the lower priority number. A step that somebody put at a time stays there.

What it does not do: look for the best order of the jobs, or move a shift by itself. It says what a plan does, and somebody decides.
"""
from __future__ import annotations

import datetime as dt
import math
import re
from collections import defaultdict

from cascade_pay_rules import overtime

DAY = 1440
MEAL, MEAL_FROM, MEAL_BY = 30, 360, 300     # minutes: how long, for shifts of how much, and when it is over
JOIN = 60                                   # shifts less than this apart are one


# ------------------------------------------------------------------ times
def at(day, minute=0):
    return day.toordinal() * DAY + minute


def day_of(t):
    return dt.date.fromordinal(t // DAY)


def clock(t, end=False):
    """08:30. The end of a day is 24:00 and not the next day's 00:00."""
    m = t % DAY
    return "24:00" if end and m == 0 else f"{m // 60:02d}:{m % 60:02d}"


def minute(text):
    """The minutes of 8, 8:30, 08:30 or 0830, or None."""
    m = re.fullmatch(r"(\d{1,2})(?::?(\d{2}))?", text.strip())
    if not m or int(m[1]) > 23 or int(m[2] or 0) > 59:
        return None
    return int(m[1]) * 60 + int(m[2] or 0)


def union(spans):
    out = []
    for a, b in sorted(s for s in spans if s[1] > s[0]):
        if out and a <= out[-1][1]:
            out[-1] = (out[-1][0], max(out[-1][1], b))
        else:
            out.append((a, b))
    return out


def by_day(spans):
    """The same spans, cut at midnight."""
    out = []
    for a, b in spans:
        while a // DAY < (b - 1) // DAY:
            cut = (a // DAY + 1) * DAY
            out.append((a, cut))
            a = cut
        out.append((a, b))
    return out


def inside(spans, a, b):
    """Minutes of spans between a and b."""
    return sum(max(0, min(b, y) - max(a, x)) for x, y in spans)


def hit(span, others):
    """The first of others that is at the same time, or None."""
    return next((o for o in others if o[0] < span[1] and span[0] < o[1]), None)


# ------------------------------------------------------------------ people
def shift(begin, hours):
    """(when it ends, the spans that are worked) of a shift with so many paid hours."""
    work = math.ceil(round(hours * 60, 6))
    if work < MEAL_FROM:
        return begin + work, [(begin, begin + work)]
    meal = begin + min(work // 2, MEAL_BY - MEAL)
    return begin + work + MEAL, [(begin, meal), (meal + MEAL, begin + work + MEAL)]


def law(shifts, rules):
    """What Oregon does not allow in a factory, but for the hours of a week: see week_wrong(). shifts: one person's [(begin, end, worked spans)]. Returns [(day, what is wrong)]."""
    wrong, every = [], sorted(s for _a, _b, spans in shifts for s in spans)
    most, rest = rules["MAX_DAY"]["limit"], rules["REST"]["limit"]
    for a in sorted({x for x, _y in every} | {y - DAY for _x, y in every}):         # the 24 hours that hold the most begin or end with a span
        if (got := inside(every, a, a + DAY)) > most * 60:
            wrong.append((day_of(a + DAY - 1), f"{got / 60:g} hours of work in 24, and the most is {most:g}"))
            break
    whole = []                              # shifts that are close together are one
    for a, b, spans in sorted(shifts):
        worked = sum(y - x for x, y in spans)
        if whole and a - whole[-1][1] < JOIN:
            whole[-1] = (whole[-1][0], max(b, whole[-1][1]), whole[-1][2] + worked)
        else:
            whole.append((a, b, worked))
    for (_a, b, worked), (c, _d, _w) in zip(whole, whole[1:]):
        if worked >= 480 and c - b < rest * 60:
            wrong.append((day_of(c), f"{(c - b) / 60:.3g} hours of rest after {worked / 60:g} hours of work, and it takes {rest:g}"))
    return wrong


def week_wrong(sunday, hours, rules, agreed):
    """What is wrong with so many hours in a week, or nothing."""
    usual, most = rules["MAX_WEEK"]["limit"], rules["MAX_WEEK_OK"]["limit"]
    if hours > most + 1e-6:
        return f"{hours:g} hours in the week of {sunday}, and nobody may work more than {most:g}"
    if hours > usual + 1e-6 and not agreed:
        return f"{hours:g} hours in the week of {sunday}. More than {usual:g} only when they agreed in writing"
    return ""


def week_price(hours, rate, rules, factory):
    """What the hours of a week cost before taxes, {day: hours}: (pay, of it the extra for overtime, hours of overtime by federal law, and more by Oregon's)."""
    federal, oregon = overtime(hours, rules, factory)
    extra = rate * (federal * rules["OT_WEEK"]["rate"] + oregon * rules["OT_DAY"]["rate"]) / 100
    return sum(hours.values()) * rate + extra, extra, federal, oregon


# ------------------------------------------------------------------ jobs
def fill(cover, busy, ready, need, most):
    """The first time from ready on that a job of so many minutes fits at a work center, as the spans it is worked on. None when it does not fit.
    cover: when a trained person is there. busy: the spans of other jobs. most: minutes of work in a day."""
    used = defaultdict(int)
    for a, b in by_day(busy):
        used[a // DAY] += b - a
    while True:
        out, left = [], need
        for a, b in by_day(cover):
            a = max(a, ready)
            b = min(b, a + most - used[a // DAY] - sum(y - x for x, y in out if x // DAY == a // DAY), a + left)
            if b > a:
                out.append((a, b))
                left -= b - a
                if not left:
                    break
        if not out:
            return None
        other = hit((out[0][0], out[-1][1]), sorted(busy))
        if other is None:
            return None if left else out
        ready = other[1]                    # nothing comes between the parts of a step: begin after the other job


def plan(jobs, cover, most, start):
    """jobs: dicts of id, due, priority, ready (the first minute it may start, or None when its parts are not coming) and steps: dicts of id, center, need (minutes),
    pin (a minute, or None). Returns ({step: its spans}, {job: when it is ready}, [(job, step, why it has no time)], [steps whose pin could not stay])."""
    lost = []
    while True:
        placed, done, out, busy = {}, {}, [], defaultdict(list)
        again = None
        for j in jobs:                      # what somebody put at a time goes first
            for s in j["steps"]:
                if s["pin"] is not None and s["id"] not in lost:
                    spans = fill(cover.get(s["center"], []), busy[s["center"]], s["pin"], s["need"], most[s["center"]]) if s["pin"] >= start and j["ready"] is not None else None
                    if not spans or spans[0][0] != s["pin"]:
                        again = s["id"]
                        break
                    placed[s["id"]] = spans
                    busy[s["center"]] += spans
            if again:
                break
        for j in sorted(jobs, key=lambda j: (j["due"], j["priority"], j["id"])) if not again else ():
            if j["ready"] is None:
                out.append((j["id"], None, "PARTS"))
                continue
            t = max(start, j["ready"])
            for s in j["steps"]:
                if s["id"] not in placed:
                    spans = fill(cover.get(s["center"], []), busy[s["center"]], t, s["need"], most[s["center"]])
                    if not spans:
                        out.append((j["id"], s["id"], "PEOPLE"))
                        for x in j["steps"]:        # its other steps take nobody's time
                            busy[x["center"]] = [b for b in busy[x["center"]] if b not in placed.get(x["id"], ())]
                        break
                    placed[s["id"]] = spans
                    busy[s["center"]] += spans
                elif placed[s["id"]][0][0] < t:
                    again = s["id"]         # the step before is not done by then
                    break
                t = placed[s["id"]][-1][1]
            else:
                done[j["id"]] = t
            if again:
                break
        if not again:
            stuck = {s["id"] for j in jobs if j["id"] not in done for s in j["steps"]}
            return {k: v for k, v in placed.items() if k not in stuck}, done, out, lost
        lost.append(again)
