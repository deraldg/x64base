#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: Cascade V2's scheduling steps: shifts for people, times for jobs, training, and the calendar that shows both
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_scheduling_test.py
"""Cascade V2's scheduling, for people and for production. It works on the app's own copy, beside cascade_payroll.py. How anything gets its time is in
cascade_schedule_rules.py, one engine for both. People_Shifts has the people, Shop_Schedule has the jobs, and nothing is in both. The steps:

  SHIFTS      somebody works at a work center, on one day or on the weekdays of some weeks. Days they are off are left out. Refused: two places at once, and what
              Oregon does not allow in a factory. It says what each week costs with its overtime, and what the shift does for the jobs.
  OFF SHIFT   takes somebody's shifts away again, and says which jobs that hurts.
  COPY        the shifts of a week once more, in another week, by the same rules.
  TRAINED     somebody may run a work center, from a day on and maybe until a day. Only then do their hours there count for jobs. Without it they can be there to learn.
  JOBS        gives every step of every open work order its time, from a day on. What was planned from that day on is replaced, what is before it stays.
  MOVE        puts one step at a time, and everything else goes around it. It says which orders are ready later or sooner. Or lets the step go again.
  CALENDAR    jobs and people of a week, side by side, as a page.

Hours on time cards count in a week before shifts do: a day that has a card is a day that was worked. Parts count from the day after they are expected.
Nothing here posts in the books, writes a time card, or changes the due date of a work order.
"""
from __future__ import annotations

import datetime as dt
import html
import math
from collections import defaultdict

import cascade_schedule_rules as cal
from cascade_books import typed
from cascade_pay_rules import terms_on, week_of, weekdays
from cascade_payroll import Paymaster
from cascade_places import SMALL, num, whole
from cascade_purchasing import usd
from cascade_supply import WO_DONE, as_day, days
from company_kit.steps import Refused

FAR = dt.timedelta(366)


class Scheduler(Paymaster):
    """The steps of scheduling, beside the others'."""
    T = [*Paymaster.T, "CASCADE_Shop_Schedule", "CASCADE_Training_Records"]

    # ---- reading
    def centers(self):
        return {whole(n): dict(name=name, most=math.floor(num(hours) * 60 + SMALL)) for n, name, hours in self.ask(
            "SELECT Center_ID, Center_Name, Capacity_Hours_Day FROM CASCADE_Work_Centers WHERE Status = 'ACTIVE' ORDER BY Center_ID")}

    def center(self, n):
        found = self.centers().get(n)
        if not found:
            raise Refused("There is no such work center")
        return found["name"]

    @staticmethod
    def one(who, center, day, begin, hours, agreed=False, n=None):
        """A shift, with the times its hours are worked at."""
        end, spans = cal.shift(cal.at(day, begin), hours)
        return dict(id=n, who=who, center=center, day=day, begin=cal.at(day, begin), end=end, spans=spans, hours=hours, agreed=agreed)

    def shifts(self, who=None, first=None, last=None):
        found = self.ask("SELECT Shift_ID, Employee_ID, Center_ID, Shift_Date, Start_Time, Planned_Hours, In_Writing FROM CASCADE_People_Shifts WHERE Shift_ID > 0" + (f" AND Employee_ID = {who}" if who else "")
                         + (f" AND Shift_Date >= '{first}'" if first else "") + (f" AND Shift_Date <= '{last}'" if last else "") + " ORDER BY Shift_Date, Start_Time, Shift_ID")
        return [self.one(whole(e), whole(c), as_day(d), cal.minute(t) or 0, num(h), bool(num(w)), whole(n)) for n, e, c, d, t, h, w in found]

    def training(self):
        """{(person, work center): [(from, until)]}"""
        out = defaultdict(list)
        for e, c, a, b in self.ask("SELECT Employee_ID, Center_ID, Completed_Date, Expiry_Date FROM CASCADE_Training_Records WHERE Center_ID > 0"):
            if a:
                out[whole(e), whole(c)].append((a, b or "9999-12-31"))
        return out

    def counts(self, shifts):
        """What keeps a shift's hours from counting for jobs: {its place in the list: why}"""
        able, off = self.training(), {(x["who"], x["day"]) for x in self.days_off()}
        here = {whole(n) for n, in self.ask("SELECT Employee_ID FROM CASCADE_Employees WHERE Status = 'ACTIVE'")}
        why = {}
        for k, s in enumerate(shifts):
            if (s["who"], s["day"]) in off:
                why[k] = "off"
            elif s["who"] not in here:
                why[k] = "left"
            elif not any(a <= str(s["day"]) <= b for a, b in able[s["who"], s["center"]]):
                why[k] = "learning"
        return why

    def cover(self, shifts):
        """{work center: when somebody who is trained for it is there}"""
        out, not_these = defaultdict(list), self.counts(shifts)
        for k, s in enumerate(shifts):
            if k not in not_these:
                out[s["center"]] += s["spans"]
        return {c: cal.union(x) for c, x in out.items()}

    # ---- the jobs
    def jobs(self, start):
        """The open work orders, the one that is due first first: what is still to be done, and when its parts are here."""
        out = []
        for n, no, item, sku, qty, due, first, rank, so, wanted, customer in self.ask(
                "SELECT w.WO_ID, w.WO_Number, w.Item_ID, i.SKU, w.Qty_Ordered, w.Due_Date, w.Start_Date, w.Priority, COALESCE(s.SO_Number, ''), COALESCE(s.Required_Date, ''), COALESCE(c.Customer_Name, '') FROM CASCADE_Work_Orders w "
                "JOIN CASCADE_Items i ON i.Item_ID = w.Item_ID LEFT JOIN CASCADE_Sales_Orders s ON s.SO_ID = w.SO_ID LEFT JOIN CASCADE_Customers c ON c.Customer_ID = s.Customer_ID "
                f"WHERE w.Status NOT IN ({', '.join(repr(s) for s in (*WO_DONE, 'DRAFT'))}) ORDER BY w.WO_ID"):
            out.append(dict(id=whole(n), no=no, item=whole(item), sku=sku, qty=num(qty), due=due or "9999-12-31", first=first or "", priority=num(rank), so=so, wanted=wanted, customer=customer, steps=[], short=[], waits=None))
        out.sort(key=lambda j: (j["due"], j["priority"], j["id"]))
        by = {j["id"]: j for j in out}
        lost = defaultdict(float)
        for o, w, c, state, hours, good, bad, says, setup, run in self.ask(
                "SELECT o.WO_Op_ID, o.WO_ID, o.Center_ID, o.Status, o.Actual_Hours, o.Qty_Good, o.Qty_Scrap, COALESCE(r.Operation, ''), COALESCE(r.Setup_Hours, 0), COALESCE(r.Run_Hours_Per, 0) "
                "FROM CASCADE_WO_Operations o LEFT JOIN CASCADE_Routings r ON r.Routing_ID = o.Routing_ID ORDER BY o.WO_ID, o.Step_Number"):
            if (w := whole(w)) in by:
                left = by[w]["qty"] - lost[w] - num(good) - num(bad)
                lost[w] += num(bad)
                if state != "COMPLETED" and left > SMALL:
                    need = (0 if num(hours) else num(setup)) + left * num(run)
                    by[w]["steps"].append(dict(id=whole(o), center=whole(c), says=says, left=left, need=max(1, math.ceil(round(need * 60, 6))), pin=None))
        out = [j for j in out if j["steps"]]
        # parts: what is on the shelf goes to the order that is due first, then what is coming, in the order it comes
        shelf, items, parts = self.stock(start), self.items(), defaultdict(list)
        coming = defaultdict(list)
        for i, day, qty, no in sorted(self.open_work(items, start, start + FAR)[1], key=lambda x: (x[1], x[3])):
            coming[i].append([day, qty, no])
        for w, i, need, got in self.ask("SELECT WO_ID, Item_ID, Qty_Required, Qty_Issued FROM CASCADE_WO_Materials ORDER BY WO_Material_ID"):
            parts[whole(w)].append((whole(i), num(need) - num(got)))
        for j in out:
            ready = max(start, as_day(j["first"]) if j["first"] else start)
            for i, left in parts[j["id"]]:
                take = min(max(0.0, left), max(0.0, shelf.get(i, 0.0)))
                shelf[i] = shelf.get(i, 0.0) - take
                left -= take
                for c in coming[i]:
                    if left > SMALL and c[1] > SMALL and c[2] != j["no"]:
                        take = min(left, c[1])
                        c[1] -= take
                        left -= take
                        if (day := max(c[0], start) + dt.timedelta(1)) > ready:
                            ready, j["waits"] = day, f"{items[i]['sku']} of {c[2]}"
                if left > SMALL:
                    j["short"].append(f"{left:g} of {items[i]['sku'] if i in items else i}")
            j["ready"] = None if j["short"] else cal.at(ready)
        return out

    def pins(self, start):
        """{step: when somebody put it}"""
        out = {}
        for o, d, t in self.ask(f"SELECT WO_Op_ID, Schedule_Date, Start_Time FROM CASCADE_Shop_Schedule WHERE Pinned = 1 AND Schedule_Date >= '{start}' ORDER BY Schedule_Date, Start_Time"):
            out.setdefault(whole(o), cal.at(as_day(d), cal.minute(t) or 0))
        return out

    def lay_out(self, start, shifts=None, pins=None):
        """The jobs on the calendar from a day on. Nothing is written."""
        jobs, centers = self.jobs(start), self.centers()
        pins = self.pins(start) if pins is None else pins
        for j in jobs:
            for s in j["steps"]:
                s["pin"] = pins.get(s["id"])
        cover = self.cover(self.shifts(first=start - dt.timedelta(1)) if shifts is None else shifts)
        most = defaultdict(int, {n: c["most"] for n, c in centers.items()})
        placed, done, out, lost = cal.plan(jobs, cover, most, cal.at(start))
        return dict(start=start, jobs=jobs, placed=placed, done=done, out=out, lost=lost, cover=cover, centers=centers, pins=pins)

    def planned_from(self):
        """The first day of what is planned and not done, or None when no job has a time yet."""
        found = self.ask("SELECT MIN(s.Schedule_Date) FROM CASCADE_Shop_Schedule s JOIN CASCADE_WO_Operations o ON o.WO_Op_ID = s.WO_Op_ID WHERE o.Status <> 'COMPLETED'")
        return as_day(found[0][0]) if found and found[0][0] else None

    def save_jobs(self, got):
        """What replaces the schedule from its first day on."""
        old = len(self.ask(f"SELECT Schedule_ID FROM CASCADE_Shop_Schedule WHERE Schedule_Date >= '{got['start']}'"))
        rows = []
        for j in got["jobs"]:
            for s in j["steps"]:
                for a, b in cal.by_day(got["placed"].get(s["id"], [])):
                    rows.append(dict(WO_ID=j["id"], WO_Op_ID=s["id"], Center_ID=s["center"], Schedule_Date=str(cal.day_of(a)), Start_Time=cal.clock(a), End_Time=cal.clock(b, True), Planned_Hours=round((b - a) / 60, 6),
                                     Pinned=int(s["id"] in got["pins"] and s["id"] not in got["lost"])))
        rows.sort(key=lambda r: (r["Schedule_Date"], r["Start_Time"], r["Center_ID"]))
        return [*([(f"DELETE FROM CASCADE_Shop_Schedule WHERE Schedule_Date >= '{got['start']}'", old)] if old else []), *self.rows("Shop_Schedule", rows)]

    @staticmethod
    def late(j, t):
        """Days after its due date that a job is ready."""
        return max(0, (cal.day_of(t - 1) - as_day(j["due"])).days)

    def ready(self, got, j):
        if j["id"] not in got["done"]:
            return None
        t = got["done"][j["id"]]
        return f"{cal.day_of(t - 1)} {cal.clock(t, True)}"

    def why_not(self, got, j):
        """Why a job has no time."""
        _j, step, why = next(x for x in got["out"] if x[0] == j["id"])
        if why == "PARTS":
            return f"{j['no']} waits for parts that nobody has ordered: {', '.join(j['short'])}"
        s = next(s for s in j["steps"] if s["id"] == step)
        return f"{j['no']} needs {s['need'] / 60:.3g} hours of {got['centers'].get(s['center'], dict(name='a work center that is closed'))['name']}, and nobody who is trained for it has enough shifts there"

    def told(self, got):
        """The plan in lines, and how much of each work center it uses."""
        said, late = [], [j for j in got["jobs"] if j["id"] in got["done"] and self.late(j, got["done"][j["id"]])]
        for j in got["jobs"]:
            if t := got["done"].get(j["id"]):
                n = self.late(j, t)
                said.append(f"  {j['no']}, {j['qty']:g} of {j['sku']}: ready {self.ready(got, j)}" + (f", {days(n)} late" if n else "") + (f", for {j['so']} of {j['customer']}, wanted on {j['wanted']}" if n and j["so"] else "")
                            + (f". It waited for {j['waits']}" if n and j["waits"] else ""))
        if stuck := [j for j in got["jobs"] if j["id"] not in got["done"]]:
            said += ["Not on the calendar:", *(f"  {self.why_not(got, j)}" for j in stuck)]
        if got["lost"]:
            named = {s["id"]: f"{s['says']} of {j['no']}" for j in got["jobs"] for s in j["steps"]}
            said.append("These could not stay where somebody had put them: " + ", ".join(named[n] for n in got["lost"]))
        return [f"{len(got['done'])} work orders are on the calendar from {got['start']}" + (f", {len(late)} of them late" if late else ", all of them in time"), *said]

    def moved(self, was, now):
        """What changes between two plans, in lines."""
        said, old = [], {j["id"]: j for j in was["jobs"]}
        for j in now["jobs"]:
            a, b = was["done"].get(j["id"]), now["done"].get(j["id"])
            if a == b or j["id"] not in old:
                continue
            n = self.late(j, b) if b else 0
            end = (f", {days(n)} late" if n else ", in time") if b else ""
            who = f" ({j['so']} of {j['customer']})" if j["so"] else ""
            said.append(f"  {j['no']}{who}: " + (f"ready {self.ready(now, j)}{end}, " + (f"and {'later' if b > a else 'sooner'} than {self.ready(was, j)}" if a else "and had no time before") if b else f"has no time any more, and was ready {self.ready(was, j)}"))
        count = lambda got: sum(self.late(j, got["done"][j["id"]]) > 0 for j in got["jobs"] if j["id"] in got["done"]) + len(got["jobs"]) - len(got["done"])  # noqa: E731
        return [*said, f"Late or without a time: {count(now)}, and {count(was)} before"] if said else []

    def for_jobs(self, before, after):
        """What other shifts would do for the jobs. Only when jobs have been scheduled."""
        start = self.planned_from()
        if start is None:
            return []
        said = self.moved(self.lay_out(start, before), self.lay_out(start, after))
        return ["For the jobs, when they are scheduled again:", *said] if said else ["No job would be ready sooner or later"]

    # ---- shifts
    def week_hours(self, who, shifts):
        """{Sunday: {day: hours}}. A day with a time card has the card's hours."""
        out, cards = defaultdict(lambda: defaultdict(float)), defaultdict(float)
        for d, r, o in self.ask(f"SELECT Work_Date, Hours_Regular, Hours_OT FROM CASCADE_Time_Cards WHERE Employee_ID = {who}"):
            cards[as_day(d)] += num(r) + num(o)
        for s in shifts:
            if s["day"] not in cards:
                out[week_of(s["day"])][s["day"]] += s["hours"]
        for d, h in cards.items():
            if week_of(d) in out:
                out[week_of(d)][d] = h
        return out

    def check(self, who, name, old, new):
        """Refuses new shifts that may not be, and says what each of their weeks costs."""
        center = {n: c["name"] for n, c in self.centers().items()}
        for k, s in enumerate(new):
            if other := next((o for o in [*old, *new[:k]] if o["begin"] < s["end"] and s["begin"] < o["end"]), None):
                raise Refused(f"{name} is at {center.get(other['center'], 'another work center')} on {other['day']} already, from {cal.clock(other['begin'])} to {cal.clock(other['end'], True)}")
        every, said = [*old, *new], []
        terms = self.terms(who)[who]
        agreed = {week_of(s["day"]) for s in every if s["agreed"]}
        before, after = self.week_hours(who, old), self.week_hours(who, every)
        rules = self.rules(new[0]["day"])
        pay = terms_on(terms, new[0]["day"])
        if pay is None:
            raise Refused(f"{name} does not work here yet on {new[0]['day']}")
        if pay["extra"] == "FACTORY":
            as_law = lambda some: cal.law([(s["begin"], s["end"], s["spans"]) for s in some], rules)  # noqa: E731
            had = as_law(old)
            if wrong := next((w for w in as_law(every) if w not in had), None):
                raise Refused(f"{name}, {wrong[0]}: {wrong[1]}. Oregon does not allow it in a factory")
        touched = sorted({week_of(s["day"]) for s in new})
        for sunday in touched:
            hours = after[sunday]
            if pay["extra"] == "FACTORY" and (wrong := cal.week_wrong(sunday, sum(hours.values()), rules, sunday in agreed)):
                raise Refused(f"{name}: {wrong}")
            t = terms_on(terms, sunday + dt.timedelta(6)) or pay
            if t["type"] == "SALARY":
                said.append(f"  Week of {sunday}: {sum(hours.values()):g} hours, on a salary")
                continue
            total, extra, federal, oregon = cal.week_price(hours, t["rate"], rules, t["extra"] == "FACTORY")
            was = cal.week_price(before[sunday], t["rate"], rules, t["extra"] == "FACTORY")[0]
            said.append(f"  Week of {sunday}: {sum(hours.values()):g} hours, {usd(total)} before taxes, {usd(total - was)} more than now" + (f". {federal + oregon:g} hours are overtime, and cost {usd(extra)} extra" if extra else ""))
        return said

    def shift_rows(self, shifts):
        return self.rows("People_Shifts", [dict(Employee_ID=s["who"], Center_ID=s["center"], Shift_Date=str(s["day"]), Start_Time=cal.clock(s["begin"]), End_Time=cal.clock(s["end"], True), Planned_Hours=s["hours"], In_Writing=int(s["agreed"])) for s in shifts])

    def plan_shifts(self, who, center, first, last, start, hours, agreed=False):
        name, where = self.person(who, "Whoever works"), self.center(center)
        last = last or first
        self.dated(first)
        begin = cal.minute(start)
        if begin is None:
            raise Refused(f"{start or 'Nothing'} is not a time. Write it as 07:00")
        if not 0 < hours <= 16:
            raise Refused("How many hours of work? More than 0, and at most 16")
        if last < first or (last - first).days > 92:
            raise Refused("The last day comes after the first, and at most three months after it")
        every = [first] if first == last else weekdays(first, last)
        off = {x["day"] for x in self.days_off(who)}
        on = [d for d in every if d not in off]
        if not on:
            raise Refused(f"{name} is off then" if every else "There is no working day in between. For a weekend, plan a day at a time")
        old = self.shifts()
        new = [self.one(who, center, d, begin, hours, agreed) for d in on]
        cost = self.check(who, name, [s for s in old if s["who"] == who], new)
        learning = [k for k, why in self.counts(new).items() if why == "learning"]
        said = [f"{name} works at {where}, {cal.clock(new[0]['begin'])} to {cal.clock(new[0]['end'], True)}, " + (str(on[0]) if len(on) == 1 else f"{len(on)} days from {on[0]} to {on[-1]}")]
        if new[0]["end"] - new[0]["begin"] > sum(b - a for a, b in new[0]["spans"]):
            said.append(f"With half an hour for a meal, not paid, at {cal.clock(new[0]['spans'][0][1])}")
        if gone := sorted(off & set(every)):
            said.append("Left out, they are off: " + ", ".join(map(str, gone)))
        if learning:
            said.append(f"On {len(learning)} of these days {name} is not trained for {where}. They can be there to learn, but no job counts on it")
        said += ["What it costs:", *cost, *self.for_jobs(old, [*old, *new])]
        self.data.write(self.shift_rows(new))
        return said

    def take_off(self, who, first, last=None, center=None):
        found = self.ask(f"SELECT First_Name, Last_Name FROM CASCADE_Employees WHERE Employee_ID = {who}")
        name, last = " ".join(found[0]) if found else "Nobody", last or first
        self.dated(first)
        every = self.shifts()
        gone = [s for s in every if s["who"] == who and first <= s["day"] <= last and center in (None, s["center"])]
        if not gone:
            raise Refused(f"{name} has no shift then")
        ids = {s["id"] for s in gone}
        said = self.for_jobs(every, [s for s in every if s["id"] not in ids])
        listed = sorted(ids)
        self.data.write([(f"DELETE FROM CASCADE_People_Shifts WHERE Shift_ID IN ({', '.join(map(str, listed[k:k + 50]))})", len(listed[k:k + 50])) for k in range(0, len(listed), 50)])
        return [f"{name}: {len(gone)} shifts are taken off, {sum(s['hours'] for s in gone):g} hours, from {gone[0]['day']} to {gone[-1]['day']}", *said]

    def copy_week(self, day, to):
        source, goal = week_of(day), week_of(to)
        self.dated(goal)
        if source == goal:
            raise Refused("That is the same week")
        every, by, left_out, cost = self.shifts(), defaultdict(list), [], []
        names = {whole(n): f"{a} {b}" for n, a, b in self.ask("SELECT Employee_ID, First_Name, Last_Name FROM CASCADE_Employees WHERE Status = 'ACTIVE'")}
        off = {(x["who"], x["day"]) for x in self.days_off()}
        for s in every:
            if week_of(s["day"]) == source:
                if s["who"] not in names:
                    left_out.append("somebody who has left")
                elif (s["who"], d := s["day"] + (goal - source)) in off:
                    left_out.append(f"{names[s['who']]} on {d}, who is off")
                else:
                    by[s["who"]].append(self.one(s["who"], s["center"], d, s["begin"] % cal.DAY, s["hours"]))
        if not by:
            raise Refused(f"There is no shift in the week of {source}" + (" that can be copied" if left_out else ""))
        for who, new in sorted(by.items()):
            cost += [f"  {names[who]}.{x[1:]}" for x in self.check(who, names[who], [s for s in every if s["who"] == who], new)]
        new = [s for some in by.values() for s in some]
        said = self.for_jobs(every, [*every, *new])
        self.data.write(self.shift_rows(sorted(new, key=lambda s: (s["begin"], s["who"]))))
        return [f"{len(new)} shifts of {len(by)} people, from the week of {source} to the week of {goal}", *([f"Left out: {', '.join(dict.fromkeys(left_out))}"] if left_out else []), *cost, *said]

    # ---- training
    def trained(self, who, course, center, done, until=None):
        name, where, course = self.person(who, "Whoever was trained"), self.center(center), typed(course.strip(), "The name of the training")
        self.dated(done)
        if not course or len(course) > 40:
            raise Refused("Write what the training is called, in at most 40 letters")
        if until and until < done:
            raise Refused(f"It cannot end on {until}, before {done}")
        self.data.write(self.rows("Training_Records", [dict(Employee_ID=who, Course_Name=course, Center_ID=center, Completed_Date=str(done), Expiry_Date=str(until) if until else None)]))
        able = self.training()
        others = [e for (e, c), when in able.items() if c == center and e != who and any(a <= str(done) <= b for a, b in when)]
        return [f"{name} may run {where} from {done} on" + (f", until {until}" if until else ""), f"{len(others) + 1} " + ("people are" if others else "person is") + " trained for it then"]

    # ---- jobs
    def schedule(self, start):
        self.dated(start)
        got = self.lay_out(start)
        if not got["jobs"]:
            raise Refused("No work order has anything left to do")
        if not got["done"]:
            raise Refused("No job can have a time. " + ". ".join(self.why_not(got, j) for j in got["jobs"]))
        self.data.write(self.save_jobs(got))
        self.shown = got
        return self.told(got)

    def move_job(self, step, day=None, start="", back=False):
        begins = self.planned_from()
        if begins is None:
            raise Refused("No job has a time yet. Schedule the jobs first")
        was = self.lay_out(begins)
        found = next(((j, s) for j in was["jobs"] for s in j["steps"] if s["id"] == step), None)
        if not found:
            raise Refused("That step has nothing left to do")
        (j, s), pins = found, dict(was["pins"])
        name, where = f"{s['says']} of {j['no']}", was["centers"].get(s["center"], dict(name="its work center"))["name"]
        if back:
            if step not in pins:
                raise Refused(f"Nobody has put {name} at a time")
            del pins[step]
            self.dated(begins)
        else:
            t = cal.minute(start)
            if day is None or t is None:
                raise Refused("Say which day and what time, such as 07:00")
            self.dated(day)
            if day < begins:
                raise Refused(f"The jobs are planned from {begins} on. Use that day or a later one")
            pins[step] = t = cal.at(day, t)
        now = self.lay_out(begins, pins=pins)
        if step in now["lost"]:
            if j["ready"] is None:
                raise Refused(self.why_not(was, j))
            there = was["cover"].get(s["center"], [])
            if not cal.inside(there, t, t + 1):
                nexts = [a for a, b in there if b > t]
                raise Refused(f"Nobody who is trained for {where} is there at {cal.clock(t)} on {day}" + (f". The next time is {cal.day_of(nexts[0])} {cal.clock(nexts[0])}" if nexts else ""))
            raise Refused(f"{name} cannot begin at {cal.clock(t)} on {day}: its parts or the step before are not ready, another job was put there, or {where} has no hours left")
        self.data.write(self.save_jobs(now))
        self.shown, self.marked = now, step
        spans = now["placed"].get(step)
        return [f"{name} " + (f"is at {where} from {cal.day_of(spans[0][0])} {cal.clock(spans[0][0])} to {cal.day_of(spans[-1][1] - 1)} {cal.clock(spans[-1][1], True)}" if spans else "has no time now") + (", where the rules put it" if back else ", and stays there"),
                *(["What that does:", *said] if (said := self.moved(was, now)) else ["No work order is ready sooner or later"])]

    # ---- the calendar
    def week_page(self, day, got=None, marked=None):
        """A week as HTML: for each work center and day the jobs, and under them the people. got: a plan that may not be saved yet, drawn in place of what is saved."""
        sunday = week_of(day)
        week, centers = [sunday + dt.timedelta(n) for n in range(7)], self.centers()
        people = self.shifts(first=sunday - dt.timedelta(1), last=week[-1])
        why, cover = self.counts(people), self.cover(people)
        names = {whole(n): f"{a} {b}" for n, a, b in self.ask("SELECT Employee_ID, First_Name, Last_Name FROM CASCADE_Employees")}
        jobs, first = [], got["start"] if got else None
        for o, no, c, d, a, b, pin, says, due in self.ask("SELECT s.WO_Op_ID, w.WO_Number, s.Center_ID, s.Schedule_Date, s.Start_Time, s.Planned_Hours, s.Pinned, COALESCE(r.Operation, ''), w.Due_Date FROM CASCADE_Shop_Schedule s "
                                                         "JOIN CASCADE_Work_Orders w ON w.WO_ID = s.WO_ID JOIN CASCADE_WO_Operations o ON o.WO_Op_ID = s.WO_Op_ID LEFT JOIN CASCADE_Routings r ON r.Routing_ID = o.Routing_ID "
                                                         f"WHERE s.Schedule_Date >= '{sunday}' AND s.Schedule_Date <= '{week[-1]}' ORDER BY s.Schedule_Date, s.Start_Time"):
            if first is None or as_day(d) < first:
                t = cal.at(as_day(d), cal.minute(a) or 0)
                jobs.append((t, t + round(num(b) * 60), whole(c), no, says, due, bool(num(pin)), whole(o)))
        for j in got["jobs"] if got else ():
            for s in j["steps"]:
                jobs += [(a, b, s["center"], j["no"], s["says"], j["due"], s["id"] in got["pins"] and s["id"] not in got["lost"], s["id"]) for a, b in cal.by_day(got["placed"].get(s["id"], [])) if cal.day_of(a) in week]
        ends = [x for s in people for x in ((s["begin"] % cal.DAY, s["begin"] % cal.DAY + s["end"] - s["begin"]))] + [x for j in jobs for x in (j[0] % cal.DAY, j[0] % cal.DAY + j[1] - j[0])]
        low, high = min([360, *ends]) // 60 * 60, min(cal.DAY, -(-max([1020, *ends]) // 60) * 60)

        def line(a, b, day, kind, text, parts=None):
            zero = cal.at(day)
            bar = "".join(f"<i style='left:{(max(x, zero + low) - zero - low) / (high - low) * 100:.1f}%;width:{max(.8, (min(y, zero + high) - max(x, zero + low)) / (high - low) * 100):.1f}%'></i>" for x, y in parts or [(a, b)] if y > zero + low and x < zero + high)
            return f"<div class='b {kind}'><span>{cal.clock(a)} {html.escape(text)}</span><u>{bar}</u></div>"
        rows = []
        for c, about in centers.items():
            cells = []
            for d in week:
                here = [(k, s) for k, s in enumerate(people) if s["center"] == c and s["begin"] < cal.at(d) + cal.DAY and s["end"] > cal.at(d)]
                mine = [j for j in jobs if j[2] == c and cal.day_of(j[0]) == d]
                there = cal.inside(cover.get(c, []), cal.at(d), cal.at(d) + cal.DAY)
                text = []
                for a, b, _c, no, says, due, pin, step in sorted(mine):
                    alone = cal.inside(cover.get(c, []), a, b) < b - a
                    late = due and str(d) > due
                    text.append(line(a, b, d, "job" + (" late" if late else "") + (" alone" if alone else "") + (" marked" if step == marked else ""), f"{no} {says}" + (", put here" if pin else "") + (", late" if late else "") + (", NOBODY THERE" if alone else "")))
                text += [line(max(s["begin"], cal.at(d)), s["end"], d, "who" + (" not" if k in why else ""), names.get(s["who"], "?") + (f", {why[k]}" if k in why else ""), s["spans"]) for k, s in here]
                work = sum(j[1] - j[0] for j in mine)
                cells.append(f"<td>{f'<em>{work / 60:.3g} of {min(there, about['most']) / 60:.3g} h</em>' if there or work else ''}{''.join(text)}")
            rows.append(f"<tr><th>{html.escape(about['name'])}<br><small>{about['most'] / 60:g} h a day at most</small>{''.join(cells)}")
        cost = []
        by = defaultdict(list)
        for k, s in enumerate(people):
            if s["day"] >= sunday and why.get(k) != "left":
                by[s["who"]].append(s)
        terms, rules = self.terms(), self.rules(sunday)
        for who, some in sorted(by.items(), key=lambda x: names.get(x[0], "")):
            hours, t = self.week_hours(who, some)[sunday], terms_on(terms[who], week[-1])
            if t is None:
                continue
            total, extra, federal, oregon = cal.week_price(hours, t["rate"], rules, t["extra"] == "FACTORY") if t["type"] == "HOURLY" else (0, 0, 0, 0)
            cost.append(f"<tr><td>{html.escape(names.get(who, '?'))}<td>{sum(hours.values()):g}<td>{f'{federal + oregon:g}' if extra else ''}<td>{usd(extra) if extra else ''}<td>{usd(total) if total else 'salary'}")
        return (STYLE + f"<p>{'<b>Only what the step would do, or has done.</b> ' if got else ''}Each day goes from {cal.clock(low)} to {cal.clock(high, True)}. <span class='key job'>jobs</span> <span class='key late'>after their due date</span> <span class='key who'>people</span> "
                "<span class='key not'>people no job counts on</span><br>The number on top: hours of jobs, of the hours that somebody trained is there.</p>"
                "<div class=scroll><table class=cal><tr><th>" + "".join(f"<th>{d:%a} {d}" for d in week) + "".join(rows) + "</table></div>"
                + ("<h2>People's week</h2><table class=money><tr><th>Who<th>Hours<th>Overtime<th>Extra for it<th>Pay before taxes" + "".join(cost) + "</table>" if cost else "<p>Nobody has a shift in this week.</p>"))


STYLE = """<style>body{max-width:100rem}.scroll{overflow-x:auto}.cal{table-layout:fixed;min-width:68rem}.cal th:first-child{width:8rem}.cal th,.cal td{border:1px solid #cdd8d2;font-size:.8rem;padding:.3rem}.cal em{display:block;font-style:normal;color:#4a5a53;text-align:right}
.b{margin:.25rem 0;line-height:1.25}.b u{display:block;position:relative;height:6px;background:#eef3f0;border-radius:3px;text-decoration:none}.b i{position:absolute;top:0;height:6px;border-radius:3px;background:#1f5c9c}
.who i{background:#3f8f5f}.late i{background:#b3261e}.late span{color:#b3261e}.not i{background:#a9b3ae}.not span{color:#5c6a64}.alone{outline:2px dashed #b3261e}.marked{outline:2px solid #1f5c9c;outline-offset:2px}
.key{padding:0 .5rem;border-radius:3px;color:#fff;background:#1f5c9c}.key.who{background:#35794f}.key.late{background:#b3261e}.key.not{background:#5c6a64}</style>"""
