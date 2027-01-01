#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's HR: hiring, changing a job or pay, time off, hours and their approval, and leaving
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; cascade_payroll.py; gui/uidef/cascade_payroll_test.py
"""Cascade V2's human resources. It works on the app's own copy, beside cascade_materials.py. The rules:

  HIRE        a new person, with a job, a boss, and what they are paid from their first day. Nobody is paid less than Oregon's lowest pay.
  CHANGE      another job, department, boss or pay from a day on. What was true before stays: a new rate is a new row of Pay_Rates. Nobody approves
              their own. Not from a day that is paid already.
  TIME OFF    sick time, vacation, or time off without pay, by the day. Somebody else approves it. Cascade's own limits for a year are rows of Pay_Rules.
  HOURS       hours that are not on a work order. Hours on one come from Production ("Work was done"). Both are time cards, and the time card is the
              only place where hours are. A card can be put right until it is approved.
  APPROVE     somebody else says that the cards are right. Payroll pays approved cards only. It warns of a day or a week longer than a factory in Oregon may ask for.
  LEFT        the last day of somebody. Their people get another boss. Payroll still pays what is owed to them, on the next payday.

Job_History keeps who was hired, changed and left, when, why, and who said so. Nothing here posts in the books.
"""
from __future__ import annotations

from collections import defaultdict

from cascade_books import typed
from cascade_materials import Keeper
from cascade_pay_rules import rules_on, terms_on, week_of, weekdays
from cascade_places import SMALL, num, whole
from cascade_purchasing import usd
from cascade_supply import as_day
from company_kit.steps import Refused

FILINGS, TYPES = ("SINGLE", "MARRIED"), ("HOURLY", "SALARY")
FACTORY = ("OPS", "QA")                     # the departments that Oregon's factory rules are used for


class People(Keeper):
    """HR's steps, beside the others'."""
    T = [*Keeper.T, *(f"CASCADE_{t}" for t in ("Pay_Rates", "Pay_Rules", "Pay_Periods", "Pay_Lines", "Payroll_Runs", "Leave_Requests", "Job_History", "People_Shifts"))]
    PAID = "CASCADE_Pay_Lines l JOIN CASCADE_Payroll_Runs r ON r.Payroll_ID = l.Payroll_ID JOIN CASCADE_Pay_Periods p ON p.Period_Start = r.Period_Start"

    # ---- reading
    def rules(self, day):
        return rules_on([dict(id=whole(n), code=c, name=name, law=law or "", payer=payer or "", how=how, rate=num(rate), limit=num(limit), start=start) for n, c, name, law, payer, how, rate, limit, start in self.ask(
            "SELECT Pay_Rule_ID, Rule_Code, Rule_Name, Law, Paid_By, How, Rate, Limit_Amount, From_Date FROM CASCADE_Pay_Rules ORDER BY Pay_Rule_ID")], day)

    def terms(self, who=None):
        """{person: what they are paid, every row of it}"""
        out = defaultdict(list)
        for n, e, kind, rate, filing, allowances, extra, start in self.ask("SELECT Pay_Rate_ID, Employee_ID, Pay_Type, Pay_Rate, Filing, Allowances, Overtime_Rule, From_Date FROM CASCADE_Pay_Rates"
                                                                            + (f" WHERE Employee_ID = {who}" if who else "") + " ORDER BY Pay_Rate_ID"):
            out[whole(e)].append(dict(id=whole(n), type=kind, rate=num(rate), filing=filing, allowances=int(num(allowances)), extra=extra or "", start=start))
        return out

    def paid_cards(self):
        """The time cards that were on a payday."""
        return {whole(n) for n, in self.ask(f"SELECT l.TimeCard_ID FROM {self.PAID} WHERE p.Status = 'PAID' AND l.TimeCard_ID > 0")}

    def paid_until(self):
        found = self.ask("SELECT MAX(Period_End) FROM CASCADE_Pay_Periods WHERE Status = 'PAID'")
        return found[0][0] if found and found[0][0] else ""

    def not_paid(self, day):
        if str(day) <= (last := self.paid_until()):
            raise Refused(f"Everything until {last} is paid already. Use a later day")

    def department(self, n):
        found = self.ask(f"SELECT Dept_Code, Dept_Name, Manager_ID FROM CASCADE_Departments WHERE Dept_ID = {n} AND Active = 1")
        if not found:
            raise Refused("There is no such department")
        return found[0][0], found[0][1], whole(found[0][2])

    def good_pay(self, kind, rate, day):
        if kind not in TYPES:
            raise Refused("Somebody is paid by the hour, HOURLY, or by the year, SALARY")
        if not 0 < rate < 1e7:
            raise Refused("How much are they paid? It must be more than 0")
        least = self.rules(day)["MIN_WAGE"]["limit"]
        if (by_hour := rate if kind == "HOURLY" else rate / 2080) < least:
            raise Refused(f"That is {usd(by_hour)} an hour, and the lowest pay in Oregon is {usd(least)} on {day}")

    @staticmethod
    def says(kind, rate):
        return f"{usd(rate)} " + ("an hour" if kind == "HOURLY" else "a year")

    def news(self, who, what, day, dept, job, why, by):
        return dict(Employee_ID=who, What=what, From_Date=str(day), Dept_ID=dept, Position=job, Reason=why or None, By_Employee_ID=by)

    # ---- hiring
    def hire(self, first, last, dept, job, kind, rate, filing, allowances, boss, by, day):
        first, last, job = (typed(x.strip(), what) for x, what in ((first, "A first name"), (last, "A last name"), (job, "A job")))
        if not first or not last or not job:
            raise Refused("Write the first name, the last name and the job")
        if max(len(first), len(last)) > 30 or len(job) > 40:
            raise Refused("A name can be 30 letters long, and a job 40")
        code, where, manager = self.department(dept)
        self.dated(day)
        self.not_paid(day)
        self.good_pay(kind, rate, day)
        if (filing := filing or "SINGLE") not in FILINGS or not 0 <= allowances <= 20 or allowances != int(allowances):
            raise Refused("Say SINGLE or MARRIED, and how many allowances, 0 to 20")
        said_by = self.person(by, "Whoever hires them")
        boss = boss or manager
        over = self.person(boss, "Their boss") if boss else "nobody"
        if self.ask(f"SELECT Employee_ID FROM CASCADE_Employees WHERE First_Name = '{first.replace(chr(39), chr(39) * 2)}' AND Last_Name = '{last.replace(chr(39), chr(39) * 2)}' AND Status = 'ACTIVE'"):
            raise Refused(f"{first} {last} works here already")
        used = [int(c[1:]) for c, in self.ask("SELECT Employee_Code FROM CASCADE_Employees") if c[1:].isdigit()]
        if (no := max(used, default=100) + 1) > 999:
            raise Refused("There are no employee numbers left: they have three digits")
        extra = "EXEMPT" if kind == "SALARY" else "FACTORY" if code in FACTORY else "WEEKLY"
        row = dict(Employee_Code=f"E{no}", First_Name=first, Last_Name=last, Dept_ID=dept, Position=job, Hire_Date=str(day), Pay_Type=kind, Status="ACTIVE", Reports_To=boss,
                   **({"Hourly_Rate": rate} if kind == "HOURLY" else {"Annual_Salary": rate}))
        self.write(("Employees", "Employee_ID", row, "Employee_Code", lambda n: [
            *self.rows("Pay_Rates", [dict(Employee_ID=n, Pay_Type=kind, Pay_Rate=rate, Filing=filing, Allowances=int(allowances), Overtime_Rule=extra, From_Date=str(day), Reason="Hired")]),
            *self.rows("Job_History", [self.news(n, "HIRED", day, dept, job, "", by)])]))
        return [f"{first} {last}, E{no}, starts on {day} as {job} in {where}", f"Paid {self.says(kind, rate)}. Reports to {over}. Hired by {said_by}",
                {"EXEMPT": "No overtime, on a salary", "FACTORY": "Overtime over 40 hours in a week, or 10 in a day", "WEEKLY": "Overtime over 40 hours in a week"}[extra]]

    # ---- another job, or other pay
    def change(self, who, day, job="", dept=None, boss=None, rate=None, kind="", filing="", allowances=None, why="", by=None):
        name = self.person(who, "Whoever this is for")
        said_by = self.person(by, "Whoever approves it")
        if who == by:
            raise Refused("Nobody approves their own job or pay. Somebody else must")
        self.dated(day)
        self.not_paid(day)
        job, why = typed(job.strip(), "A job"), typed(why.strip(), "The reason")
        if len(job) > 40 or len(why) > 40:
            raise Refused("A job and a reason can be 40 letters long")
        old_dept, old_job, old_boss, hired = self.ask(f"SELECT Dept_ID, Position, Reports_To, Hire_Date FROM CASCADE_Employees WHERE Employee_ID = {who}")[0]
        old_dept, old_boss, every = whole(old_dept), whole(old_boss) or None, self.terms(who)[who]
        now = terms_on(every, day)
        if now is None or (hired and str(day) < hired):
            raise Refused(f"{name} is not paid yet on {day}")
        if later := [t["start"] for t in every if t["start"] > str(day)]:
            raise Refused(f"{name} has a change from {max(later)} on already. Use a later day than that")
        new = dict(now, type=kind or now["type"], rate=now["rate"] if rate is None else rate, filing=filing or now["filing"], allowances=now["allowances"] if allowances is None else allowances)
        if kind and kind != now["type"] and rate is None:
            raise Refused("Say how much too, when the way somebody is paid changes")
        if new["filing"] not in FILINGS or not 0 <= new["allowances"] <= 20 or new["allowances"] != int(new["allowances"]):
            raise Refused("Say SINGLE or MARRIED, and how many allowances, 0 to 20")
        self.good_pay(new["type"], new["rate"], day)
        code, where, _manager = self.department(dept or old_dept)
        new["extra"] = "EXEMPT" if new["type"] == "SALARY" else "FACTORY" if code in FACTORY else "WEEKLY"
        if boss is not None:
            over, up, seen = self.person(boss, "Their boss"), boss, set()
            bosses = {whole(e): whole(b) for e, b in self.ask("SELECT Employee_ID, Reports_To FROM CASCADE_Employees")}
            while up and up not in seen:
                if up == who:
                    raise Refused(f"{over} reports to {name}, so {name} cannot report to them")
                seen.add(up)
                up = bosses.get(up)
        sets, said = [], []
        if job and job != old_job:
            sets.append(f"Position = '{job.replace(chr(39), chr(39) * 2)}'")
            said.append(f"Now {job}, was {old_job}")
        if dept and dept != old_dept:
            sets.append(f"Dept_ID = {dept}")
            said.append(f"Now in {where}")
        if boss is not None and boss != old_boss:
            sets.append(f"Reports_To = {boss}")
            said.append(f"Now reports to {over}")
        paid = new != now
        if (new["type"], new["rate"]) != (now["type"], now["rate"]):
            sets += [f"Pay_Type = '{new['type']}'", f"Hourly_Rate = {new['rate'] if new['type'] == 'HOURLY' else 0!r}", f"Annual_Salary = {new['rate'] if new['type'] == 'SALARY' else 0!r}"]
            said.append(f"Now paid {self.says(new['type'], new['rate'])}, was {self.says(now['type'], now['rate'])}")
        if (new["filing"], new["allowances"]) != (now["filing"], now["allowances"]):
            said.append(f"Taxes now for {new['filing']} with {new['allowances']:g} allowances")
        if not sets and not paid:
            raise Refused(f"That is what {name} has already")
        todo = [(f"UPDATE CASCADE_Employees SET {', '.join(sets)} WHERE Employee_ID = {who}", 1)] if sets else []
        if paid:
            todo += self.rows("Pay_Rates", [dict(Employee_ID=who, Pay_Type=new["type"], Pay_Rate=new["rate"], Filing=new["filing"], Allowances=int(new["allowances"]), Overtime_Rule=new["extra"], From_Date=str(day), Reason=why or "Changed")])
        self.data.write([*todo, *self.rows("Job_History", [self.news(who, "CHANGED", day, dept or old_dept, job or old_job, why, by)])])
        return [f"{name}, from {day} on, approved by {said_by}:", *(f"  {x}" for x in said)]

    # ---- time off
    def days_off(self, who=None):
        """Every day off that was approved: [dict(id, who, kind, day, hours)]"""
        out = []
        for n, e, kind, first, last, hours in self.ask("SELECT Leave_ID, Employee_ID, Leave_Type, From_Date, To_Date, Hours FROM CASCADE_Leave_Requests WHERE Status = 'APPROVED'" + (f" AND Employee_ID = {who}" if who else "") + " ORDER BY Leave_ID"):
            days = weekdays(as_day(first), as_day(last))
            out += [dict(id=whole(n), who=whole(e), kind=kind, day=d, hours=num(hours) / len(days)) for d in days]
        return out

    def time_off(self, who, kind, first, last, hours, by, anyway=False):
        name, said_by = self.person(who, "Whoever is off"), self.person(by, "Whoever approves it")
        if who == by:
            raise Refused("Nobody approves their own time off. Somebody else must")
        last = last or first
        self.dated(first)
        rule = self.rules(first).get(kind)
        if kind not in ("SICK", "VACATION", "UNPAID") or not rule:
            raise Refused("Choose the kind of time off")
        days = weekdays(first, last) if last >= first else []
        if not days or len(days) > 130:
            raise Refused(f"There is no working day from {first} to {last}, or too many")
        terms = terms_on(self.terms(who)[who], first)
        if terms is None:
            raise Refused(f"{name} does not work here yet on {first}")
        if not 0 < hours <= 12:
            raise Refused("How many hours a day? More than 0, and at most 12")
        if terms["type"] == "SALARY" and hours != 8:
            raise Refused(f"{name} has a salary, so time off is by the whole day, 8 hours")
        mine, cards = self.days_off(who), {as_day(d) for d, in self.ask(f"SELECT Work_Date FROM CASCADE_Time_Cards WHERE Employee_ID = {who} AND Hours_Regular + Hours_OT > 0")}
        if twice := sorted({x["day"] for x in mine} & set(days)):
            raise Refused(f"{name} is off on {twice[0]} already")
        said = [f"{name}: {rule['name'].split(' in a year')[0].lower()}, {first}" + (f" to {last}" if last != first else "") + f", {hours * len(days):g} hours, approved by {said_by}"]
        if rule["limit"]:
            had = sum(x["hours"] for x in mine if x["kind"] == kind and x["day"].year == first.year)
            if (all_of := had + hours * len(days)) > rule["limit"] + SMALL and not anyway:
                raise Refused(f"That would be {all_of:g} hours in {first.year}, and the limit is {rule['limit']:g}. Tick \"Give it anyway\" if that is right")
            said.append(f"{max(0.0, rule['limit'] - all_of):g} of {rule['limit']:g} hours are left this year")
        if worked := sorted(cards & set(days)):
            said.append("Look at this: there is a time card on " + ", ".join(map(str, worked)) + " too")
        if planned := [d for d, in self.ask(f"SELECT DISTINCT Shift_Date FROM CASCADE_People_Shifts WHERE Employee_ID = {who} AND Shift_Date >= '{first}' AND Shift_Date <= '{last}' ORDER BY Shift_Date")]:
            said.append("Look at this: there is a shift on " + ", ".join(planned) + ". No job counts on it now, so schedule the jobs again")
        if str(first) <= self.paid_until():
            said.append("Some of it is in a period that is paid. It goes on the next payday")
        self.data.write(self.rows("Leave_Requests", [dict(Employee_ID=who, Leave_Type=kind, From_Date=str(first), To_Date=str(last), Hours=round(hours * len(days), 6), Status="APPROVED", By_Employee_ID=by)]))
        return said

    # ---- hours
    def hours(self, who, day, hours, card=None):
        """Hours that are not on a work order, or the right number of hours for a card that is not approved."""
        if not 0 <= hours <= 24 or (card is None and hours == 0):
            raise Refused("How many hours? More than 0, and at most 24. A card that is wrong altogether can get 0")
        self.dated(day)
        if card is not None:
            found = self.ask(f"SELECT Employee_ID, Work_Date, Hours_Regular, Hours_OT, WO_ID, Center_ID, Approved FROM CASCADE_Time_Cards WHERE TimeCard_ID = {card}")
            if not found:
                raise Refused("There is no such time card")
            mine, on, normal, extra, order, center, done = found[0]
            if whole(mine) != who or on != str(day):
                raise Refused(f"That card is of somebody else or of another day: it is of {on}")
            if num(done):
                raise Refused("That card is approved already")
            was = num(normal) + num(extra)
            todo = [(f"UPDATE CASCADE_Time_Cards SET Hours_Regular = {hours!r}, Hours_OT = 0 WHERE TimeCard_ID = {card}", 1)]
            if whole(order):                # the job has the same hours
                step = self.ask(f"SELECT WO_Op_ID, Actual_Hours FROM CASCADE_WO_Operations WHERE WO_ID = {whole(order)} AND Center_ID = {whole(center)}")
                if len(step) != 1 or num(step[0][1]) + hours - was < -SMALL:
                    raise Refused("It is not clear which step of the work order those hours are on. Put it right in the lists of Production")
                todo.append((f"UPDATE CASCADE_WO_Operations SET Actual_Hours = {round(num(step[0][1]) + hours - was, 6)!r} WHERE WO_Op_ID = {whole(step[0][0])}", 1))
        name = self.person(who, "Whoever worked")
        others = sum(num(r) + num(o) for n, r, o in self.ask(f"SELECT TimeCard_ID, Hours_Regular, Hours_OT FROM CASCADE_Time_Cards WHERE Employee_ID = {who} AND Work_Date = '{day}'") if whole(n) != card)
        if others + hours > 24 + SMALL:
            raise Refused(f"{name} has {others:g} hours on {day} already")
        if card is not None:
            self.data.write(todo)
            return [f"{name}, {day}: the card has {hours:g} hours now, and had {was:g}", *(["The step of its work order has the same change"] if whole(order) else []), "It still has to be approved"]
        place = self.ask(f"SELECT d.Cost_Center FROM CASCADE_Employees e JOIN CASCADE_Departments d ON d.Dept_ID = e.Dept_ID WHERE e.Employee_ID = {who}")
        self.data.write(self.rows("Time_Cards", [dict(Employee_ID=who, Work_Date=str(day), Hours_Regular=hours, Hours_OT=0, Cost_Center=(place[0][0] or None) if place else None, Approved=0)]))
        return [f"{name} worked {hours:g} hours on {day}", "The time card still has to be approved"]

    def approve_time(self, by, until, who=None):
        name = self.person(by, "Whoever approves it")
        self.dated(until)
        cards = [dict(id=whole(n), who=whole(e), day=as_day(d), hours=num(r) + num(o), done=num(a)) for n, e, d, r, o, a in self.ask(
            f"SELECT TimeCard_ID, Employee_ID, Work_Date, Hours_Regular, Hours_OT, Approved FROM CASCADE_Time_Cards WHERE Work_Date <= '{until}' ORDER BY TimeCard_ID")]
        open_ones = [c for c in cards if not c["done"] and who in (None, c["who"])]
        mine, others = [c for c in open_ones if c["who"] == by], {c["who"] for c in open_ones if c["who"] != by}
        mays = {e for e in others if self.may_approve(by, e, until)}
        todo = [c for c in open_ones if c["who"] in mays]
        if others and not mays:
            raise Refused(f"{name} is not the boss of anybody whose cards wait, and does not look after people")
        if not todo:
            raise Refused(f"{name} cannot approve their own hours. Somebody else must" if mine else f"Every card until {until} is approved already")
        names = {whole(e): f"{a} {b}" for e, a, b in self.ask("SELECT Employee_ID, First_Name, Last_Name FROM CASCADE_Employees")}
        rules, terms = self.rules(until), self.terms()
        total, by_day, by_week = defaultdict(float), defaultdict(float), defaultdict(float)
        for c in cards:
            by_day[c["who"], c["day"]] += c["hours"]
            by_week[c["who"], week_of(c["day"])] += c["hours"]
        long = []
        for c in todo:
            total[c["who"]] += c["hours"]
            t = terms_on(terms[c["who"]], c["day"])
            if t and t["extra"] == "FACTORY":
                long += [f"  {names[c['who']]}: {h:g} hours {when}, and the most in a factory is {rules[code]['limit']:g}" for h, when, code in (
                    (by_day[c["who"], c["day"]], f"on {c['day']}", "MAX_DAY"), (by_week[c["who"], week_of(c["day"])], f"in the week of {week_of(c['day'])}", "MAX_WEEK")) if h > rules[code]["limit"] + SMALL]
        ids = [c["id"] for c in todo]
        self.data.write([(f"UPDATE CASCADE_Time_Cards SET Approved = 1 WHERE TimeCard_ID IN ({', '.join(map(str, ids[k:k + 50]))})", len(ids[k:k + 50])) for k in range(0, len(ids), 50)])
        return [f"{name} approved {len(ids)} time cards until {until}:", *(f"  {names[e]}: {h:g} hours" for e, h in sorted(total.items())),
                *([f"{len(mine)} cards are {name}'s own. Somebody else must approve them"] if mine else []), *(["Their own bosses still have to approve those of " + ", ".join(names[e] for e in sorted(others - mays))] if others - mays else []), *(["Look at this, before it happens again:", *dict.fromkeys(long)] if long else [])]

    # ---- leaving
    def leave(self, who, last, why="", boss=None, by=None):
        name, said_by = self.person(who, "Whoever leaves"), self.person(by, "Whoever says so")
        if who == by:
            raise Refused("Somebody else must write it down")
        self.dated(last)
        self.not_paid(last)
        why = typed(why.strip(), "The reason")
        if len(why) > 40:
            raise Refused("A reason can be 40 letters long")
        dept, job, hired = self.ask(f"SELECT Dept_ID, Position, Hire_Date FROM CASCADE_Employees WHERE Employee_ID = {who}")[0]
        if hired and str(last) < hired:
            raise Refused(f"{name} started on {hired}, after that day")
        if late := self.ask(f"SELECT MAX(Work_Date) FROM CASCADE_Time_Cards WHERE Employee_ID = {who} AND Hours_Regular + Hours_OT > 0 AND Work_Date > '{last}'")[0][0]:
            raise Refused(f"{name} has a time card of {late}, after that day")
        under = [f"{a} {b}" for a, b in self.ask(f"SELECT First_Name, Last_Name FROM CASCADE_Employees WHERE Reports_To = {who} AND Status = 'ACTIVE'")]
        runs = [d for d, in self.ask(f"SELECT Dept_Name FROM CASCADE_Departments WHERE Manager_ID = {who}")]
        if (under or runs) and boss is None:
            raise Refused(f"{', '.join([*under, *runs])} would have no boss. Say who it is from now on")
        todo = [(f"UPDATE CASCADE_Employees SET Status = 'LEFT' WHERE Employee_ID = {who}", 1)]
        if boss is not None:
            over = self.person(boss, "The new boss")
            if boss == who:
                raise Refused("The new boss must be somebody else")
            above = whole(self.ask(f"SELECT Reports_To FROM CASCADE_Employees WHERE Employee_ID = {who}")[0][0]) or 0
            todo += [(f"UPDATE CASCADE_Employees SET Reports_To = {boss} WHERE Reports_To = {who} AND Status = 'ACTIVE' AND Employee_ID <> {boss}", n)] if (n := len(
                self.ask(f"SELECT Employee_ID FROM CASCADE_Employees WHERE Reports_To = {who} AND Status = 'ACTIVE' AND Employee_ID <> {boss}"))) else []
            if self.ask(f"SELECT Employee_ID FROM CASCADE_Employees WHERE Employee_ID = {boss} AND Reports_To = {who}"):
                todo.append((f"UPDATE CASCADE_Employees SET Reports_To = {above} WHERE Employee_ID = {boss}", 1))       # the new boss takes the old one's place
            if runs:
                todo.append((f"UPDATE CASCADE_Departments SET Manager_ID = {boss} WHERE Manager_ID = {who}", len(runs)))
        if after := len(self.ask(f"SELECT Shift_ID FROM CASCADE_People_Shifts WHERE Employee_ID = {who} AND Shift_Date > '{last}'")):
            todo.append((f"DELETE FROM CASCADE_People_Shifts WHERE Employee_ID = {who} AND Shift_Date > '{last}'", after))
        self.data.write([*todo, *self.rows("Job_History", [self.news(who, "LEFT", last, whole(dept), job, why, by)])])
        return [f"{name}'s last day is {last}, says {said_by}", *([f"{', '.join([*under, *runs])}: {over} from now on"] if under or runs else []),
                *([f"{after} of their shifts after that day are taken off the calendar"] if after else []),
                "Their last hours still have to be approved. The next payday pays what is owed to them",
                "Vacation that was not taken is not paid out by itself, and a check before the next payday is not made here"]
