"""Which days a company works, and how a year's orders spread over its months."""
from __future__ import annotations

import datetime as dt

DAY = dt.timedelta(days=1)


def holidays(year):
    """New Year, Independence Day, Thanksgiving (fourth Thursday of November), Christmas."""
    nov1 = dt.date(year, 11, 1)
    thanks = nov1 + dt.timedelta(days=(3 - nov1.weekday()) % 7 + 21)
    return {dt.date(year, 1, 1), dt.date(year, 7, 4), thanks, dt.date(year, 12, 25)}


class Calendar:
    def __init__(self, first, last):
        off = set().union(*(holidays(y) for y in range(first.year, last.year + 1)))
        self.days = []
        day = first
        while day <= last:
            if day.weekday() < 5 and day not in off:
                self.days.append(day)
            day += DAY
        self.index = {day: i for i, day in enumerate(self.days)}

    def on_or_after(self, day):
        while day not in self.index:
            day += DAY
        return day

    def add(self, day, n):
        return self.days[max(0, self.index[self.on_or_after(day)] + n)]


def by_season(n, season):
    """n of anything, such as orders, spread over 12 months by a season table, largest remainders first."""
    exact = [n * s / 100 for s in season]
    out = [int(x) for x in exact]
    for m in sorted(range(12), key=lambda m: (out[m] - exact[m], m))[:n - sum(out)]:
        out[m] += 1
    return out
