#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: the rules of Cascade V2's payroll: working out the pay, paying it, a payroll service's files, and the taxes that are owed
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; gui/uidef/cascade_payroll_test.py
"""Cascade V2's payroll. It works on the app's own copy, beside cascade_people.py. How one slip is worked out is in cascade_pay_rules.py. The rules:

  WORK OUT    one pay period, the oldest that is not paid. Approved time cards, salaries and time off become a slip for each person, and every line of it
              names its rule, its rate, and its time card. It can be done again as often as needed, until it is paid. Nothing is posted.
  PAY         somebody approves it. Everything is worked out once more first: when a card, a rate or a rule changed in between, it is refused. So what is
              paid always agrees with the time cards. Then it posts. It sends no money.
  WITH A PAYROLL SERVICE, such as ADP, two steps come in between:
    HOURS OUT   writes the hours in a file for the service. It pays, and Cascade still works out the pay, to compare.
    RESULTS     reads the file that comes back. What differs from Cascade's own figures becomes a line of its own on the slip, so the slip is what the
                service paid, and shows why it is not what we expected. Somebody must look at differences of more than a dollar for a person.
  TAXES       what was held back and what we owe on top has a row for each payday and each office it goes to, with the day it is due. Paying it posts.
              With a service there are none: it takes them from our bank with the pay.

  THE BOOKS   through GLPOST (cascade_erp_gl.dts), each in the same commit as its papers, dated on the payday:
                pay    Manufacturing Overhead for hours on work orders, Payroll Expense for all other pay, and Company Payroll Taxes
                       / Cash for what people get, and Payroll Taxes Owed for the rest. With a service, all of it is Cash.
                taxes  Payroll Taxes Owed / Cash
              Production credits Manufacturing Overhead with the work in what it makes, at standard. Payroll debits it with what those hours were paid.
              The accounts are rows of Posting_Rules, not in this file.
"""
from __future__ import annotations

import csv
import io
import re
from collections import Counter, defaultdict
from pathlib import Path

from cascade_books import Step
from cascade_pay_rules import PAY, TAX_YEARS, added, cents, not_of, owed, shares, slip, terms_on, totals
from cascade_people import People
from cascade_places import num, whole
from cascade_purchasing import usd
from cascade_supply import as_day
from company_kit.steps import Refused

LOOK = 1.00                                 # dollars a person's figures may differ from ours before somebody must look
# What a service's results file must have, and other names for the same column. Case, spaces and signs do not matter
COLUMNS = {"file": ("file", "filenumber", "employee", "employeecode"), "gross": ("grosspay", "gross"), "federal": ("federaltax", "federalincometax", "fit"), "state": ("statetax", "stateincometax", "sit"),
           "social": ("socialsecurity", "socialsecuritytax"), "medicare": ("medicare", "medicaretax"), "other": ("otherdeductions", "other"), "net": ("netpay", "net"), "company": ("companytaxes", "employertaxes")}
NEED = {"file": "File #", "gross": "Gross Pay", "federal": "Federal Tax", "state": "State Tax", "social": "Social Security", "medicare": "Medicare", "other": "Other Deductions", "net": "Net Pay"}


class Paymaster(People):
    """Payroll's steps, beside the others'."""
    T = [*People.T, *(f"CASCADE_{t}" for t in ("Pay_Deductions", "Payroll_Taxes", "Payroll_Services"))]
    folder = None                           # where files for a payroll service are; work.py says

    # ---- reading
    def period(self, n, *states):
        found = self.ask(f"SELECT Period_Name, Period_Start, Period_End, Pay_Date, Status, Service_ID FROM CASCADE_Pay_Periods WHERE Pay_Period_ID = {n}")
        if not found:
            raise Refused(f"There is no pay period {n}")
        name, first, last, payday, state, service = found[0]
        if state not in states:
            raise Refused(f"Period {name}: " + {"OPEN": "its pay is not worked out yet", "WORKED": "its hours were not sent to a payroll service", "SENT": "the payroll service's results are not back yet",
                                                "BACK": "the payroll service's results are back already", "PAID": "it is paid already"}[state])
        return dict(id=n, name=name, first=as_day(first), last=as_day(last), payday=as_day(payday), state=state, service=whole(service) or None)

    def names(self):
        return {whole(n): (code, f"{a} {b}") for n, code, a, b in self.ask("SELECT Employee_ID, Employee_Code, First_Name, Last_Name FROM CASCADE_Employees WHERE Status <> 'DRAFT'")}

    def figure(self, p, skip=False):
        """{person: the lines of their slip}, worked out from the cards and the rates of now."""
        if (year := p["payday"].year) not in TAX_YEARS:
            raise Refused(f"The tax rates here are of {' and '.join(map(str, TAX_YEARS))}, and this payday is in {year}. Add that year's first (cascade_pay_rules.py)")
        if waiting := self.ask(f"SELECT Period_Name FROM CASCADE_Pay_Periods WHERE Period_Start < '{p['first']}' AND Status <> 'PAID' ORDER BY Period_Start"):
            raise Refused(f"Period {waiting[0][0]} comes first, and is not paid yet")
        rules, terms, names = self.rules(p["payday"]), self.terms(), self.names()
        if missing := not_of(rules, year):
            raise Refused(f"The pay rules have no rate of {year} for {', '.join(missing)}. This copy is from before they were added: make its tables again, or add them to Pay rules")
        paid, new, old, loose = self.paid_cards(), defaultdict(list), defaultdict(list), []
        for n, e, day, normal, extra, order, done in self.ask(f"SELECT TimeCard_ID, Employee_ID, Work_Date, Hours_Regular, Hours_OT, WO_ID, Approved FROM CASCADE_Time_Cards WHERE Work_Date <= '{p['last']}' ORDER BY TimeCard_ID"):
            c = dict(id=whole(n), who=whole(e), day=as_day(day), hours=round(num(normal) + num(extra), 6), job=whole(order) or None)
            if c["id"] in paid:
                old[c["who"]].append(c)
            elif not c["hours"]:
                continue
            elif num(done):
                new[c["who"]].append(c)
            else:
                loose.append(c)
        if loose and not skip:
            some = ", ".join(dict.fromkeys(names[c["who"]][1] for c in loose))
            raise Refused(f"{len(loose)} time cards until {p['last']} are not approved, of {some}. Approve them, or tick \"Leave out what is not approved\": the next payday pays them")
        had = defaultdict(dict)
        for e, week, code, hours in self.ask(f"SELECT r.Employee_ID, l.Week_Start, u.Rule_Code, SUM(l.Hours) AS Q FROM {self.PAID} JOIN CASCADE_Pay_Rules u ON u.Pay_Rule_ID = l.Pay_Rule_ID "
                                             "WHERE p.Status = 'PAID' AND l.Line_Type = 'PREMIUM' GROUP BY r.Employee_ID, l.Week_Start, u.Rule_Code"):
            had[whole(e)][week, code] = num(hours)
        was_off = {whole(n): int(num(k)) for n, k in self.ask(f"SELECT l.Leave_ID, COUNT(*) AS Q FROM {self.PAID} WHERE p.Status = 'PAID' AND l.Leave_ID > 0 GROUP BY l.Leave_ID")}
        off = defaultdict(list)
        for x in self.days_off():
            if was_off.get(x["id"], 0) > 0:
                was_off[x["id"]] -= 1
            elif x["day"] <= p["last"]:
                off[x["who"]].append(dict(x, text=f"{dict(SICK='Sick time', VACATION='Vacation', UNPAID='Off without pay')[x['kind']]} {x['day']:%a} {x['day']}"))
        held = defaultdict(list)
        for e, kind, amount, start, end in self.ask("SELECT Employee_ID, Deduction_Type, Amount, From_Date, To_Date FROM CASCADE_Pay_Deductions ORDER BY Pay_Deduction_ID"):
            if (start or "") <= str(p["payday"]) and (not end or end >= str(p["payday"])):
                held[whole(e)].append(dict(kind=kind, amount=num(amount)))
        before = {whole(e): num(q) for e, q in self.ask(f"SELECT r.Employee_ID, SUM(r.Gross_Pay) AS Q FROM CASCADE_Payroll_Runs r JOIN CASCADE_Pay_Periods p ON p.Period_Start = r.Period_Start "
                                                          f"WHERE p.Status = 'PAID' AND r.Run_Date >= '{p['payday'].year}-01-01' GROUP BY r.Employee_ID")}
        gone = {whole(e): as_day(d) for e, d in self.ask("SELECT Employee_ID, From_Date FROM CASCADE_Job_History WHERE What = 'LEFT' ORDER BY Job_History_ID")}
        out = {}
        for e in sorted(names):
            last = gone.get(e)
            mine = [x for x in off[e] if last is None or x["day"] <= last]
            lines = slip(p["first"], p["last"], rules, terms[e], new[e], old[e], had[e], mine, held[e], before.get(e, 0.0), last)
            if not any(x["kind"] in PAY for x in lines):
                continue
            if totals(lines)["Net_Pay"] < 0:
                raise Refused(f"More is held back from {names[e][1]} than they are paid. Look at their deductions")
            out[e] = lines
        if not out:
            raise Refused("There is nothing to pay in this period")
        return out, loose

    def stored(self, p):
        """{person: (the key of their slip, its lines)}, as they are in the tables."""
        out = {}
        for n, e in self.ask(f"SELECT Payroll_ID, Employee_ID FROM CASCADE_Payroll_Runs WHERE Period_Start = '{p['first']}' ORDER BY Payroll_ID"):
            out[whole(e)] = (whole(n), self.lines_of(whole(n)))
        return out

    def lines_of(self, n):
        return [dict(kind=kind, text=text or "", hours=num(hours), rate=num(rate), amount=num(amount), card=whole(card) or None, leave=whole(off) or None, job=whole(order) or None, week=week or "",
                     rule=dict(code=code, name=rule, law=law) if whole(number) else None) for kind, text, hours, rate, amount, card, off, order, week, number, code, rule, law in self.ask(
            "SELECT l.Line_Type, l.Description, l.Hours, l.Rate, l.Amount, l.TimeCard_ID, l.Leave_ID, l.WO_ID, l.Week_Start, l.Pay_Rule_ID, COALESCE(u.Rule_Code, '') AS Code, COALESCE(u.Rule_Name, '') AS Name, "
            f"COALESCE(u.Law, '') AS Law FROM CASCADE_Pay_Lines l LEFT JOIN CASCADE_Pay_Rules u ON u.Pay_Rule_ID = l.Pay_Rule_ID WHERE l.Payroll_ID = {n} ORDER BY l.Line_Number")]

    @staticmethod
    def same(a, b):
        key = lambda x: (x["kind"], x["text"], round(x["hours"], 6), round(x["amount"], 2), x.get("card"), x.get("leave"), x.get("job") or None, x["rule"]["code"] if x["rule"] else "")  # noqa: E731
        return Counter(map(key, a)) == Counter(map(key, b))

    def line_rows(self, n, lines, start=1):
        return self.rows("Pay_Lines", [dict(Payroll_ID=n, Line_Number=k, Line_Type=x["kind"], Description=x["text"], Hours=x["hours"], Rate=x["rate"], Amount=x["amount"], Pay_Rule_ID=x["rule"] and x["rule"]["id"], TimeCard_ID=x.get("card"),
                                            Leave_ID=x.get("leave"), WO_ID=x.get("job"), Week_Start=x.get("week") or None) for k, x in enumerate(lines, start)])

    # ---- working it out
    def work_out(self, n, skip=False):
        p = self.period(n, "OPEN", "WORKED", "SENT", "BACK")
        self.dated(p["payday"])
        self.note(p["name"])
        slips, loose = self.figure(p, skip)
        names = self.names()
        # what was worked out before goes away, in the same commit as the new slips. Until the period says WORKED, nothing counts them
        gone, away = self.ask(f"SELECT Payroll_ID FROM CASCADE_Payroll_Runs WHERE Period_Start = '{p['first']}'"), []
        if gone:
            ids = ", ".join(str(whole(x)) for x, in gone)
            had = int(num(self.ask(f"SELECT COUNT(*) FROM CASCADE_Pay_Lines WHERE Payroll_ID IN ({ids})")[0][0]))
            away = [*([(f"DELETE FROM CASCADE_Pay_Lines WHERE Payroll_ID IN ({ids})", had)] if had else []), (f"DELETE FROM CASCADE_Payroll_Runs WHERE Payroll_ID IN ({ids})", len(gone))]
        away.append((f"UPDATE CASCADE_Pay_Periods SET Status = 'OPEN', Service_ID = 0 WHERE Pay_Period_ID = {n}", 1))
        start = f"PR-{p['payday']:%y%m}-"
        used = [int(c[len(start):]) for c, d in self.ask("SELECT Check_Number, Period_Start FROM CASCADE_Payroll_Runs") if (c or "").startswith(start) and c[len(start):].isdigit() and d != str(p["first"])]
        sums = {e: totals(lines) for e, lines in slips.items()}
        heads = [dict(Employee_ID=e, Period_Start=str(p["first"]), Period_End=str(p["last"]), **sums[e], Run_Date=str(p["payday"]), Check_Number=f"{start}{max(used, default=0) + k:03d}") for k, e in enumerate(slips, 1)]
        ready = [(f"UPDATE CASCADE_Pay_Periods SET Status = 'WORKED' WHERE Pay_Period_ID = {n}", 1)]
        make = [*away, *self.rows("Payroll_Runs", heads)]
        self.data._transaction([*make, *(q for lines in slips.values() for q in self.line_rows(1, lines)), *ready], "ROLLBACK")
        if not self.data.only_try:
            self.data.write(make)
            keys = {whole(e): whole(k) for k, e in self.ask(f"SELECT Payroll_ID, Employee_ID FROM CASCADE_Payroll_Runs WHERE Period_Start = '{p['first']}'")}
            self.data.write([*(q for e, lines in slips.items() for q in self.line_rows(keys[e], lines)), *ready])
        jobs, other, top, _held = shares(slips.values())
        gross, net = cents(jobs + other), cents(sum(s["Net_Pay"] for s in sums.values()))
        law = defaultdict(float)
        for x in (x for lines in slips.values() for x in lines if x["kind"] == "PREMIUM"):
            law[x["rule"]["law"]] += x["amount"]
        return [f"Period {p['name']}, {p['first']} to {p['last']}, payday {p['payday']}: {len(slips)} people", *(f"  {names[e][1]}: {usd(s['Gross_Pay'])}, and {usd(s['Net_Pay'])} to take home" + (
                    f", with {s['Hours_OT']:g} hours of overtime" if s["Hours_OT"] else "") for e, s in sums.items()),
                f"Together {usd(gross)}. People take home {usd(net)}. Taxes on top: {usd(top)}", f"Pay for hours on work orders: {usd(jobs)}",
                *([f"The extra half for overtime: {usd(law['FEDERAL'])} by federal law, and {usd(law['OREGON'])} by Oregon's alone"] if law else []),
                *([f"{len(loose)} time cards are not approved and left out. The next payday pays them"] if loose else []),
                *(["The payroll service has the hours of before. Send them again"] if p["state"] in ("SENT", "BACK") else []), "Nothing is paid or posted yet"]

    # ---- paying it
    def pay_people(self, n, by, anyway=False):
        p = self.period(n, "WORKED", "BACK")
        name = self.person(by, "Whoever approves it")
        self.dated(p["payday"])
        have, names = self.stored(p), self.names()
        now, _loose = self.figure(p, True)
        ours = {e: [x for x in lines if not x["kind"].startswith("SVC ")] for e, (_k, lines) in have.items()}
        if wrong := [names[e][1] for e in sorted({*now, *ours}) if not self.same(now.get(e, []), ours.get(e, []))]:
            raise Refused(f"Something has changed since the pay was worked out, for {', '.join(wrong)}. Work it out again")
        heads = {whole(k): (num(g), num(t)) for k, g, t in self.ask(f"SELECT Payroll_ID, Gross_Pay, Net_Pay FROM CASCADE_Payroll_Runs WHERE Period_Start = '{p['first']}'")}
        if wrong := [names[e][1] for e, (k, lines) in have.items() if max(abs(a - b) for a, b in zip(heads[k], (totals(lines)["Gross_Pay"], totals(lines)["Net_Pay"]))) > .004]:
            raise Refused(f"The slip of {', '.join(wrong)} does not add up to its lines. Work it out again")
        slips, service = [lines for _k, lines in have.values()], p["state"] == "BACK"
        far = {names[e][1]: d for e, (_k, lines) in have.items() if (d := sum(abs(x["amount"]) for x in lines if x["kind"].startswith("SVC "))) > LOOK}
        if far and not anyway:
            raise Refused("The payroll service's figures are not ours for " + ", ".join(f"{who} ({usd(d)})" for who, d in far.items()) + ". Look at their slips, and tick \"Pay it anyway\" if the service is right")
        jobs, other, top, held = shares(slips)
        self.two_people(["PAYWORK", "RESULTS"], p["name"], "worked out this pay", "PAYDAY", p["payday"])
        self.allowed("PAYDAY", p["payday"], [("", cents(jobs + other), self.firm()["money"])], p["name"])
        net, step = cents(jobs + other - held), Step()
        step.change("Pay_Periods", "Pay_Period_ID", n, Status=(p["state"], "PAID"), Employee_ID=(0, by))
        due = [] if service else owed(slips, p["payday"])
        for what, amount, day in due:
            step.add("Payroll_Taxes", Pay_Period_ID=n, Tax_Name=what, Amount=amount, Due_Date=str(day))
        out = cents(net + (held + top if service else 0))
        books = self.post_all(step, p["payday"], "PAYROLL", "PY", f"Pay {p['name']}", [("WORK", jobs), ("PAYROLL", other), ("PAYTAX", top), ("TAX_OWED", -(0.0 if service else cents(held + top))), ("CASH", -out)])
        return [f"Period {p['name']}, approved by {name}: {len(slips)} people get {usd(net)} on {p['payday']}", *books,
                *([f"{self.service(p['service'])['name']} pays people, and the taxes too"] if service else ["Still to be paid, in Payroll taxes:", *(f"  {what}: {usd(a)}, by {d}" for what, a, d in due)]),
                "Cascade sends no money"]

    def pay_tax(self, n, day=None):
        found = self.ask(f"SELECT t.Tax_Name, t.Amount, t.Due_Date, t.Paid_Date, p.Period_Name, p.Pay_Date FROM CASCADE_Payroll_Taxes t JOIN CASCADE_Pay_Periods p ON p.Pay_Period_ID = t.Pay_Period_ID WHERE t.Payroll_Tax_ID = {n}")
        if not found:
            raise Refused("There is no such tax")
        what, amount, due, done, name, payday = found[0]
        if done:
            raise Refused(f"{what} for {name} was paid on {done}")
        day = self.dated(day or as_day(due))
        if str(day) < payday:
            raise Refused(f"It is owed from the payday on, {payday}")
        self.allowed("PAY", day, [("", num(amount), self.firm()["money"])], name)
        step = Step()
        step.change("Payroll_Taxes", "Payroll_Tax_ID", n, Paid_Date=("", str(day)))
        books = self.post(step, day, "PAYROLL", "TX", f"Taxes of {name}", num(amount), "TAX_OWED", "CASH")
        return [f"{what} for {name}: {usd(num(amount))} paid on {day}", *([f"That is late. It was due on {due}"] if str(day) > due else []), *books, "Cascade sends no money and files no return"]

    # ---- with a payroll service
    def service(self, n):
        found = self.ask(f"SELECT Service_Name, Company_Code, File_Layout, Sick_Code, Vacation_Code, Active FROM CASCADE_Payroll_Services WHERE Service_ID = {n or 0}")
        if not found or not num(found[0][5]):
            raise Refused("Choose a payroll service")
        return dict(zip(("name", "code", "layout", "sick", "vacation"), (x or "" for x in found[0])))

    def file(self, p, what):
        if self.folder is None:
            raise Refused("This program has no folder for the payroll service's files")
        return Path(self.folder) / f"{p['name']}-{what}.csv"

    @staticmethod
    def file_no(code):
        """An employee number as a service has it: E201 is 000201."""
        return re.sub(r"\D", "", code).zfill(6)

    def hours_out(self, n, service):
        p, s = self.period(n, "WORKED", "SENT", "BACK"), self.service(service)
        self.dated(p["payday"])
        names, have, rows, by_year = self.names(), self.stored(p), [], []
        for e, (_k, lines) in have.items():
            lines = [x for x in lines if not x["kind"].startswith("SVC ")]
            if any(x["kind"] == "SALARY" for x in lines) and not any(x["kind"] == "WORK" and x["rate"] for x in lines):
                by_year.append(names[e][1])
                continue
            extra = sum(x["hours"] for x in lines if x["kind"] == "PREMIUM")
            hours = sum(x["hours"] for x in lines if x["kind"] == "WORK" and x["rate"])
            away = {k: sum(x["hours"] for x in lines if x["kind"] == "OFF" and x["text"].startswith(k)) for k in ("Sick", "Vacation")}
            if extra > hours or extra < 0:
                raise Refused(f"{names[e][1]} has overtime of an earlier week and too few hours now. Tell the service that one by hand")
            rows.append((names[e], round(hours - extra, 2), round(extra, 2), round(away["Sick"], 2), round(away["Vacation"], 2)))
        show = lambda h: f"{h:.2f}" if h else ""  # noqa: E731
        if s["layout"] == "ADP":            # the columns of an ADP Workforce Now hours file
            if not re.fullmatch(r"[A-Z0-9]{3}", s["code"]):
                raise Refused(f"{s['name']} needs our company code, three letters or digits. Write it in Payroll services")
            table = [["Co Code", "Batch ID", "File #", "Temp Dept", "Temp Rate", "Reg Hours", "O/T Hours", "Hours 3 Code", "Hours 3 Amount", "Hours 4 Code", "Hours 4 Amount"]]
            table += [[s["code"], f"{p['last']:%y%m%d}", self.file_no(who[0]), "", "", show(a), show(b), s["sick"] if c else "", show(c), s["vacation"] if d else "", show(d)] for who, a, b, c, d in rows]
        else:
            table = [["File #", "Name", "Period Start", "Period End", "Regular Hours", "Overtime Hours", "Sick Hours", "Vacation Hours"]]
            table += [[self.file_no(who[0]), who[1], p["first"], p["last"], f"{a:.2f}", f"{b:.2f}", f"{c:.2f}", f"{d:.2f}"] for who, a, b, c, d in rows]
        text, path = io.StringIO(), self.file(p, "hours")
        csv.writer(text, lineterminator="\r\n").writerows(table)
        # a result that came back for the hours of before no longer counts
        todo, old = [], [(k, [x for x in lines if not x["kind"].startswith("SVC ")]) for k, lines in have.values() if any(x["kind"].startswith("SVC ") for x in lines)]
        for k, lines in old:
            todo += self.put_back(k, lines, have)
        todo.append((f"UPDATE CASCADE_Pay_Periods SET Status = 'SENT', Service_ID = {service} WHERE Pay_Period_ID = {n}", 1))
        if not self.data.only_try:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text.getvalue(), encoding="utf-8", newline="")
        self.data.write(todo)
        return [f"{'Would write' if self.data.only_try else 'The hours are in'} {path}", f"{len(rows)} people paid by the hour, {sum(a + b for _w, a, b, _c, _d in rows):g} hours, {sum(r[2] for r in rows):g} of them overtime, for {s['name']}",
                *([f"On a salary, so not in the file: {', '.join(by_year)}"] if by_year else []), "Give the file to the service. Nothing was sent from here",
                f"What comes back goes in {self.file(p, 'results').name}, in the same folder, or wherever you say", "It needs the columns " + ", ".join(NEED.values()) + ". Company Taxes can be there too"]

    def put_back(self, k, lines, have):
        """A slip without what a service said: its row, and its lines."""
        gone = sum(x["kind"].startswith("SVC ") for key, every in have.values() if key == k for x in every)
        return [*([(f"DELETE FROM CASCADE_Pay_Lines WHERE Payroll_ID = {k} AND Line_Type LIKE 'SVC %'", gone)] if gone else []), self.head_row(k, lines)]

    @staticmethod
    def head_row(k, lines):
        return f"UPDATE CASCADE_Payroll_Runs SET {', '.join(f'{f} = {v!r}' for f, v in totals(lines).items())} WHERE Payroll_ID = {k}", 1

    def read_results(self, path):
        if not path.is_file():
            raise Refused(f"There is no file {path}")
        if path.stat().st_size > 5_000_000:
            raise Refused("That file is too large to be the results of one payday")
        try:
            table = [r for r in csv.reader(io.StringIO(path.read_text(encoding="utf-8-sig"), newline="")) if any(x.strip() for x in r)]
        except (UnicodeDecodeError, csv.Error):
            raise Refused("That file is not a list with commas (CSV)") from None
        at, heads = {}, [re.sub(r"[^a-z]", "", h.lower()) for h in (table[0] if table else [])]
        for what, known in COLUMNS.items():
            found = [k for k, h in enumerate(heads) if h in known]
            if len(found) > 1:
                raise Refused(f"The file has two columns for {NEED.get(what, 'Company Taxes')}")
            if found:
                at[what] = found[0]
        if lacks := [NEED[w] for w in NEED if w not in at]:
            raise Refused(f"The file has no column {', '.join(lacks)}")
        out = {}
        for k, r in enumerate(table[1:], 2):
            try:
                row = {w: cents(float(re.sub(r"[$,\s]", "", r[i]) or 0)) for w, i in at.items() if w != "file"}
                if not all(0 <= v < 1e7 for v in row.values()):
                    raise ValueError
            except (ValueError, IndexError, OverflowError):
                raise Refused(f"Line {k} of the file has something that is not an amount") from None
            no = self.file_no(r[at["file"]])
            if no in out:
                raise Refused(f"{r[at['file']]} is in the file twice")
            if abs(row["gross"] - row["federal"] - row["state"] - row["social"] - row["medicare"] - row["other"] - row["net"]) > .004:
                raise Refused(f"Line {k} of the file, {r[at['file']]}: the net pay is not the gross pay less what was held back")
            out[no] = row
        return out

    def results(self, n, file=""):
        p = self.period(n, "SENT")
        s, names, have = self.service(p["service"]), self.names(), self.stored(p)
        self.dated(p["payday"])
        path = Path(file.strip()) if file.strip() else self.file(p, "results")
        theirs, mine = self.read_results(path), {self.file_no(names[e][0]): e for e in have}
        if lost := [names[e][1] for no, e in mine.items() if no not in theirs]:
            raise Refused(f"The file has nothing for {', '.join(lost)}")
        if odd := [no for no in theirs if no not in mine]:
            raise Refused(f"The file pays {', '.join(odd)}, who has no slip in this period")
        rules = self.rules(p["payday"])
        todo, said, every = [], [], 0.0
        for no, e in mine.items():
            (k, lines), row = have[e], theirs[no]
            of = lambda *codes, lines=lines: cents(sum(x["amount"] for x in lines if x["rule"] and x["rule"]["code"] in codes and x["kind"] == "HELD"))  # noqa: E731
            ours = dict(gross=added(lines, *PAY), federal=of("FEDTAX"), state=of("ORTAX"), social=of("SOCSEC"), medicare=of("MEDICARE"), company=added(lines, "COMPANY"))
            ours["other"] = cents(added(lines, "HELD") - ours["federal"] - ours["state"] - ours["social"] - ours["medicare"])
            more = [dict(kind=kind, text=f"{what}: the service has {row[w]:,.2f}, we have {ours[w]:,.2f}", hours=0.0, rate=0.0, amount=d, rule=rules[code] if code else None) for w, kind, code, what in (
                ("gross", "SVC WORK", "", "Pay"), ("federal", "SVC HELD", "FEDTAX", "Federal tax"), ("state", "SVC HELD", "ORTAX", "State tax"), ("social", "SVC HELD", "SOCSEC", "Social Security"),
                ("medicare", "SVC HELD", "MEDICARE", "Medicare"), ("other", "SVC HELD", "", "Other deductions"), ("company", "SVC COMPANY", "", "Company taxes")) if w in row and (d := cents(row[w] - ours[w]))]
            if more:
                todo += [*self.line_rows(k, more, len(lines) + 1), self.head_row(k, [*lines, *more])]
                every += sum(abs(x["amount"]) for x in more)
                said += [f"  {names[e][1]}", *(f"    {x['text']}" for x in more)]
        self.data.write([*todo, (f"UPDATE CASCADE_Pay_Periods SET Status = 'BACK' WHERE Pay_Period_ID = {n}", 1)])
        return [f"{s['name']} paid {len(mine)} people {usd(sum(r['gross'] for r in theirs.values()))}, {usd(sum(r['net'] for r in theirs.values()))} to take home",
                *(["What is not as Cascade worked it out:", *said] if said else ["Every figure is the same as Cascade's own"]), *([] if all("company" in r for r in theirs.values()) else ["The file has no Company Taxes, so ours are used"]),
                "Nothing is posted yet. Somebody approves it with \"Approve and pay\""]

    # ---- a slip to read
    def slip_of(self, n):
        found = self.ask("SELECT r.Payroll_ID, r.Check_Number, r.Period_Start, r.Period_End, r.Run_Date, e.First_Name, e.Last_Name, e.Position, p.Status, r.Gross_Pay, r.Net_Pay, r.Employee_ID FROM CASCADE_Payroll_Runs r JOIN CASCADE_Employees e ON e.Employee_ID = r.Employee_ID "
                         f"JOIN CASCADE_Pay_Periods p ON p.Period_Start = r.Period_Start WHERE r.Payroll_ID = {n}")
        if not found:
            raise Refused("There is no such slip")
        head = dict(zip(("id", "no", "first", "last", "payday", "given", "family", "job", "state", "gross", "net", "who"), found[0]))
        orders = {whole(k): no for k, no in self.ask("SELECT WO_ID, WO_Number FROM CASCADE_Work_Orders")}
        lines = self.lines_of(n)
        for x in lines:
            x["for"] = orders.get(x["job"], "") if x["job"] else ""
        filing = terms_on(self.terms(whole(head["who"]))[whole(head["who"])], as_day(head["last"]))
        return head, lines, filing
