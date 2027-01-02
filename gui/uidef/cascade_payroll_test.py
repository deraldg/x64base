#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's payroll and HR keep their rules, that pay agrees with the time cards and the books, and that forms write whole steps or nothing
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's payroll and HR (systems/cascade_erp/scripts/cascade_people.py, cascade_payroll.py and cascade_pay_rules.py), without a window.

    python cascade_payroll_test.py                the rules of one slip, against examples that Oregon and hand work give (1 second)
    python cascade_payroll_test.py <dottalkpp>    also every input form of HR and payroll, through the app's own work.py, on a copy in a temporary folder
Nothing is written in the tree.
"""
import csv
import datetime as dt
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "dottalkpp/data"
ERP = DATA / "systems/cascade_erp"
sys.path[:0] = [str(ROOT / "tools/cascade_erp"), str(ERP / "scripts")]
import generate_modules as g  # noqa: E402
import cascade_pay_rules as pay  # noqa: E402
from cascade_payroll import Paymaster  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from cascade_rights import Keyholder  # noqa: E402
from cascade_signed_in import EVERYBODY, by_hand, signed_in  # noqa: E402

failures = 0


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


# ---- one slip, without a table
at = lambda d: dt.date.fromisoformat(f"2026-{d}")  # noqa: E731
rules = pay.rules_on(pay.first_rules(), "2026-03-18")
check(round(pay.oregon_tax(25000, 1000, "SINGLE", 0, 2026)) == 1789, "Oregon's own example: $25,000 a year, $1,000 of federal tax, $1,789 for Oregon")
check(pay.overtime({1: 11, 2: 11, 3: 11, 4: 8}, rules, True) == (1, 2), "Oregon's own example: 41 hours with 3 over 10 a day are 3 hours of overtime, and 1 of them is federal")
check(pay.overtime({1: 11, 2: 11, 3: 11, 4: 8}, rules, False) == (1, 0) and pay.overtime({1: 9, 2: 9}, rules, True) == (0, 0), "outside a factory only the week counts, and 9 hours in a day are no overtime")
# Evan: 2,920 x 24 = 70,080, less 12,900 is 57,180: 2,480 + 12% of 13,080 = 4,049.60 a year
check(pay.cents(pay.federal_tax(2920 * 24, "MARRIED", 2026) / 24) == 168.73, "federal tax is as by hand")
check(pay.oregon_tax(142000, 13579.92, "MARRIED", 2, 2026) > pay.oregon_tax(99000, 7520, "MARRIED", 0, 2026), "the bands for high pay work")
# 2027
check(round(pay.oregon_tax(25000, 1000, "SINGLE", 0, 2027)) == 1780, "Oregon's own example for 2027: $25,000 a year, $1,000 of federal tax, $1,780 for Oregon")
# Evan: 57,180 again: 2,560 + 12% of 11,280 = 3,913.60 a year. A single one with 78,000: 69,400 is 5,987 + 22% of 9,375 = 8,049.50
check([pay.cents(pay.federal_tax(*who, 2027) / 24) for who in ((2920 * 24, "MARRIED"), (78000, "SINGLE"))] == [163.07, 335.40], "federal tax of 2027 is as by hand")
meets = lambda bands: all(abs(pay.band(bands[:n], bands[n][0]) - bands[n][1]) < 1.01 for n in range(1, len(bands)))  # noqa: E731
check(all(meets(b) for y in pay.TAX_YEARS for b in [f[1] for f in pay.FEDERAL[y].values()] + [o[k] for o in pay.OREGON[y].values() for k in (1, 2)]), "in every year each band begins with the tax that the one below ends with")
both = [pay.rules_on(pay.first_rules(), d) for d in ("2026-12-31", "2027-01-01")]
check([(r["SOCSEC"]["limit"], r["LEAVE"]["limit"], r["INJURY"]["rate"], r["ORJOB"]["rate"], r["ORJOB"]["limit"]) for r in both] == [(184500, 184500, .009, 2.4, 56700), (192300, 192300, .012, 2.1, 58600)], "the last payday of 2026 has the rates of 2026, and the first of 2027 those of 2027")
check(not pay.not_of(both[0], 2026) and not pay.not_of(both[1], 2027) and len(pay.not_of(both[0], 2027)) == 13, "rules from before 2027 was added are noticed: all 13 taxes", pay.not_of(both[0], 2027))
hourly = [dict(id=1, type="HOURLY", rate=29.0, filing="SINGLE", allowances=1, extra="FACTORY", start="2026-03-01")]
days = lambda *some: [dict(id=n, day=at(d), hours=h, job=None) for n, (d, h) in enumerate(some, 1)]  # noqa: E731
extra = lambda lines: [(x["rule"]["code"], x["hours"], x["amount"]) for x in lines if x["kind"] == "PREMIUM"]  # noqa: E731
check(extra(pay.slip(at("03-16"), at("03-31"), rules, hourly, days(("03-23", 12), ("03-24", 12), ("03-25", 12)))) == [("OT_DAY", 6, 87)], "three days of 12 hours: $87 by Oregon's law alone, and nothing federal")
week = days(("03-30", 12), ("03-31", 12), ("04-01", 12), ("04-02", 8))
first, second = pay.slip(at("03-16"), at("03-31"), rules, hourly, week[:2]), pay.slip(at("04-01"), at("04-15"), rules, hourly, week[2:], week[:2])
check(extra(first) == [] and extra(second) == [("OT_WEEK", 4, 58), ("OT_DAY", 2, 29)], "a week over two periods is settled when it ends", (extra(first), extra(second)))
late = pay.slip(at("04-16"), at("04-30"), rules, hourly, [dict(id=9, day=at("04-03"), hours=8, job=None)], week, {("2026-03-29", "OT_WEEK"): 4, ("2026-03-29", "OT_DAY"): 2})
check(extra(late) == [("OT_WEEK", 8, 116), ("OT_DAY", -2, -29)], "a late card changes its week: 52 hours are 12 federal ones, and none for Oregon alone", extra(late))
raised = [*hourly, dict(hourly[0], id=2, rate=33.0, start="2026-03-25")]
mixed = pay.slip(at("03-16"), at("03-31"), rules, raised, days(("03-23", 10), ("03-24", 10), ("03-25", 10), ("03-26", 10), ("03-27", 4)))
check(extra(mixed) == [("OT_WEEK", 4, round(4 * (20 * 29 + 24 * 33) / 44 / 2, 2))], "a raise inside a week: overtime is on the average of its hours", extra(mixed))
salary = [dict(id=1, type="SALARY", rate=78000.0, filing="SINGLE", allowances=0, extra="EXEMPT", start="2026-03-23")]
part = pay.slip(at("03-16"), at("03-31"), rules, salary, [], left=at("03-27"))
check(pay.added(part, *pay.PAY) == round(78000 / 24 * 5 / 12, 2), "a salary that starts and ends inside a period is paid by its weekdays", pay.added(part, *pay.PAY))
capped = {x["rule"]["code"]: x["amount"] for x in pay.slip(at("03-16"), at("03-31"), rules, hourly, days(("03-16", 10), ("03-17", 10)), before=6900.0) if x["rule"]}
check(capped["FEDJOB"] == .6 and capped["ORJOB"] == 13.92, "a tax stops at its limit for the year", capped)
check([pay.due_on(at(d), w).isoformat() for d, w in (("03-18", "NEXT"), ("03-18", "QUARTER"), ("12-18", "NEXT"), ("12-18", "QUARTER"))] == ["2026-04-15", "2026-04-30", "2027-01-15", "2027-01-31"], "taxes are due on the right days, over the year's end too")
every = all(abs(pay.totals(x)["Gross_Pay"] - sum(pay.totals(x)[f] for f in ("Tax_Federal", "Tax_State", "Tax_FICA", "Deductions", "Net_Pay"))) < .005 for x in g.SLIPS.values())
check(every and sum(x["hours"] for e, lines in g.SLIPS.items() if e not in (1, 2, 3, 4, 5, 12, 13, 16) for x in lines if x["kind"] == "WORK") == 648, "the first payday: every slip adds up, and V1's 8 people have cards for the 648 hours V1 paid")

if len(sys.argv) < 2:
    print("The forms are not tested: name the dottalkpp program for that")
else:
    program = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        home = Path(tmp)
        dbf = home / "data/dbf"
        for d in (dbf, home / "data/schemas"):
            d.mkdir(parents=True)
        (home / "build.dts").write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES", "TMP")] + [
            f"SET PATH LMDB {(home / 'data').as_posix()}", "DOTSCRIPT systems/cascade_erp/v2/tables/cascade_v2_tables.dts"]) + "\n", encoding="utf-8")
        subprocess.run([str(program), "--script", str(home / "build.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, timeout=180)
        os.environ["UIDEF_ENGINE"] = str(program)

        def ask(*questions, change=()):
            data = AppEngine(Keyholder.T, DATA, program, dbf.as_posix(), (home / "data").as_posix(), False, change and by_hand(home))
            try:
                if change:
                    data.write(list(change))
                return [data.ask(q) for q in questions]
            finally:
                data.close()

        ask(change=EVERYBODY)

        def form(name, only_try=0, **fields):
            known = {b[0]: "" for b in g.FORMS[name][5]}
            fields = signed_in(home, name, fields)
            assert set(fields) <= set(known), (name, fields)
            request, answer = home / "request.txt", home / "answer.txt"
            request.write_text("".join(f"{k}={v}\n" for k, v in {"form": name, "try": only_try, "dbf": dbf.as_posix(), "lmdb": (home / "data").as_posix(), **known, **fields}.items()), encoding="utf-8")
            answer.unlink(missing_ok=True)
            subprocess.run([sys.executable, "-I", str(g.V2 / "work/work.py"), str(request), str(answer)], capture_output=True, timeout=120)
            first, _nl, rest = answer.read_text(encoding="utf-8").partition("\n") if answer.is_file() else ("no answer", "", "")
            return first, rest

        def does(what, name, says="", **fields):
            first, rest = form(name, **fields)
            check(first == "OK" and says in rest, f"{g.FORMS[name][0]}: {what}", first + " " + rest)

        watched = [f"SELECT COUNT(*) FROM CASCADE_{t}" for t in ("Employees", "Time_Cards", "Payroll_Runs", "Pay_Lines", "Pay_Rates", "Payroll_Taxes", "Leave_Requests", "Job_History", "GL_Journal", "GL_Entries")] + [
            "SELECT SUM(Hours_Regular), SUM(Hours_OT), SUM(Approved) FROM CASCADE_Time_Cards", "SELECT SUM(Gross_Pay), SUM(Net_Pay) FROM CASCADE_Payroll_Runs", "SELECT SUM(Debit) FROM CASCADE_GL_Journal",
            "SELECT Status, COUNT(*) AS N FROM CASCADE_Pay_Periods GROUP BY Status ORDER BY Status", "SELECT Employee_ID, Status, Reports_To, Position, Hourly_Rate FROM CASCADE_Employees ORDER BY Employee_ID",
            "SELECT COUNT(*) FROM CASCADE_Payroll_Taxes WHERE Paid_Date > ''"]

        def refuses(why, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, **fields)
            check(first == "NO" and says in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: refused, {why}", first + " " + rest)

        flat = lambda rows: [[float(x) if re.fullmatch(r"-?\d+\.\d+", x or "") else x for x in r] for r in rows]  # noqa: E731
        entry = lambda ref: flat(ask(f"SELECT Account_ID, Debit, Credit, Entry_Date, Period, Source_Module FROM CASCADE_GL_Journal WHERE Source_Ref = '{ref}' ORDER BY Journal_ID")[0])  # noqa: E731

        lines = lambda ref: [[r[0], round(r[1] - r[2], 2)] for r in entry(ref)]  # noqa: E731

        def agrees(when):
            """The books, and what the papers add up to, of every account."""
            got = [r for r in flat(ask(g.VIEWS["v_Books_Match"][2])[0]) if abs(r[5]) > .004]
            check(not got and len(ask(g.VIEWS["v_Books_Match"][2])[0]) == 13, f"books and papers agree {when}", got)

        slip = lambda who, start="2026-03-16": ask(f"SELECT Payroll_ID, Hours_Regular, Hours_OT, Gross_Pay, Net_Pay FROM CASCADE_Payroll_Runs WHERE Employee_ID = {who} AND Period_Start = '{start}'")[0]  # noqa: E731
        agrees("at the start")

        # ---- HR
        hire = dict(FIRST="Christopher", LAST="O'Brien", DEPT=3, JOB="Assembler", KIND="HOURLY", RATE=26, FILING="SINGLE", ALLOW=1, BY=3, DAY="2026-03-23")
        refuses("less than Oregon's lowest pay", "HIRE", "lowest pay in Oregon is $15.05", **{**hire, "RATE": 12})
        refuses("in a period that is paid", "HIRE", "is paid already", **{**hire, "DAY": "2026-03-10"})
        refuses("nobody said who they are", "HIRE", "does not know who you are", **{**hire, "BY": ""})
        does("a new assembler", "HIRE", "E502, starts on 2026-03-23 as Assembler in Operations", **hire)
        refuses("they work here already", "HIRE", "works here already", **hire)
        [[new, state, boss]], rates, past = ask("SELECT Employee_ID, Status, Reports_To FROM CASCADE_Employees WHERE Employee_Code = 'E502'", "SELECT Employee_ID, Pay_Rate, Overtime_Rule, From_Date FROM CASCADE_Pay_Rates WHERE Pay_Rate_ID > 16",
                                                "SELECT Employee_ID, What FROM CASCADE_Job_History WHERE Job_History_ID > 16")
        check([state, boss] == ["ACTIVE", "3"] and flat(rates) == [[new, 26, "FACTORY", "2026-03-23"]] and past == [[new, "HIRED"]], "they have a boss, a rate and a history", (state, boss, rates, past))
        refuses("their own pay", "CHANGE", "Nobody approves their own", WHO=6, DAY="2026-03-23", RATE=60, BY=6)
        refuses("nothing new", "CHANGE", "has already", WHO=6, DAY="2026-03-23", RATE=36.5, BY=3)
        refuses("in a circle", "CHANGE", "reports to Iris Lopez", WHO=3, DAY="2026-03-23", BOSS=6, BY=1)
        refuses("a salary without how much", "CHANGE", "Say how much too", WHO=6, DAY="2026-03-23", KIND="SALARY", BY=3)
        does("a raise for Evan", "CHANGE", "Now paid $38.00 an hour, was $36.50", WHO=6, DAY="2026-03-22", RATE=38, JOB="CNC Supervisor", WHY="Runs the shop's new machine", BY=3)
        refuses("before a change that is there", "CHANGE", "Use a later day", WHO=6, DAY="2026-03-20", RATE=40, BY=3)
        refuses("their own time off", "TIMEOFF", "Nobody approves their own", WHO=7, KIND="VACATION", FROM="2026-03-27", BY=7)
        refuses("on a weekend", "TIMEOFF", "no working day", WHO=7, KIND="VACATION", FROM="2026-03-28", BY=3)
        refuses("more than a year has", "TIMEOFF", "the limit is 80", WHO=7, KIND="VACATION", FROM="2026-06-01", TO="2026-06-15", BY=3)
        refuses("half a day on a salary", "TIMEOFF", "by the whole day", WHO=4, KIND="VACATION", FROM="2026-03-27", HOURS=4, BY=1)
        does("vacation for Tessa", "TIMEOFF", "72 of 80 hours are left", WHO=7, KIND="VACATION", FROM="2026-03-27", BY=3)
        refuses("twice", "TIMEOFF", "is off on 2026-03-27 already", WHO=7, KIND="SICK", FROM="2026-03-27", BY=3)
        does("two days without pay, on a salary", "TIMEOFF", "16 hours", WHO=13, KIND="UNPAID", FROM="2026-03-19", TO="2026-03-20", BY=4)

        # ---- hours
        refuses("more than a day has", "HOURS", "has 8 hours on", WHO=14, DAY="2026-03-27", HOURS=17)
        does("Christopher's first week", "HOURS", "still has to be approved", WHO=new, DAY="2026-03-23", HOURS=14)
        for day in (24, 25, 26):
            form("HOURS", WHO=new, DAY=f"2026-03-{day}", HOURS=15)
        card = ask(f"SELECT TimeCard_ID FROM CASCADE_Time_Cards WHERE Employee_ID = {new} AND Work_Date = '2026-03-23'")[0][0][0]
        refuses("somebody else's card", "HOURS", "of somebody else", WHO=6, DAY="2026-03-23", HOURS=8, CARD=card)
        does("a card that was wrong", "HOURS", "has 8 hours now, and had 14", WHO=new, DAY="2026-03-23", HOURS=8, CARD=card)
        refuses("cards are not approved", "PAYWORK", "are not approved", PERIOD=2)
        first, rest = form("TIMEOK", BY=3, UNTIL="2026-03-31")
        check(first == "OK" and "Christopher O'Brien: 53 hours" in rest and "15 hours on 2026-03-24, and the most in a factory is 13" in rest and "55" not in rest, "Approve time cards: it warns of days that are too long", first + " " + rest)
        refuses("they are approved", "TIMEOK", "approved already", BY=3, UNTIL="2026-03-31")
        refuses("that card is approved", "HOURS", "approved already", WHO=new, DAY="2026-03-23", HOURS=9, CARD=card)
        does("Nina's own hours", "HOURS", "4 hours", WHO=5, DAY="2026-03-30", HOURS=4)
        refuses("their own hours", "TIMEOK", "cannot approve their own", BY=5, UNTIL="2026-03-31")
        does("by her boss", "TIMEOK", "1 time cards", BY=3, UNTIL="2026-03-31")

        # ---- leaving
        refuses("who leads the others then", "LEFT", "would have no boss", WHO=2, DAY="2026-03-27", BY=1)
        does("the controller", "LEFT", "Pavel Stone, Rosa Mendez, Finance: Pavel Stone from now on", WHO=2, DAY="2026-03-27", WHY="Moved away", BOSS=14, BY=1)
        check(ask("SELECT Employee_ID, Reports_To FROM CASCADE_Employees WHERE Employee_ID IN (2, 14, 15) ORDER BY Employee_ID", "SELECT Manager_ID FROM CASCADE_Departments WHERE Dept_ID = 2") == [[["2", "1"], ["14", "1"], ["15", "14"]], [["14"]]], "his people and his department have a new boss")
        refuses("they do not work here any more", "TIMEOFF", "works here now", WHO=2, KIND="SICK", FROM="2026-03-30", BY=1)

        # ---- Cascade does the payroll alone
        refuses("the one before is not paid", "PAYWORK", "comes first", PERIOD=3)
        refuses("nothing is worked out", "PAYDAY", "not worked out yet", PERIOD=2, BY=1)
        before = ask(*watched)
        first, rest = form("PAYWORK", 1, PERIOD=2)
        check(first == "OK" and "17 people" in rest and ask(*watched) == before, "the pay can be tried, and nothing is written", first + " " + rest)
        does("the second half of March", "PAYWORK", "17 people", PERIOD=2)
        # Evan: 8 x 4 + 9 = 41 hours at 36.50 and 1 x 18.25; then 7 days of 8 at 38.00
        check(flat(slip(6))[0][1:4] == [96, 1, 41 * 36.5 + 18.25 + 56 * 38], "a raise counts from its day", slip(6))
        # Tessa: 40 + 36 + 16 hours and 8 of vacation at 29.00, and 6 x 14.50 by Oregon's law
        check(flat(slip(7))[0][1:4] == [94, 6, 100 * 29 + 87], "long days and vacation are as by hand", slip(7))
        check(flat(slip(13))[0][3] == round(3000 - 2 * 276.92, 2) and flat(slip(2))[0][3] == round(4125 * 10 / 12, 2), "days without pay, and a salary until the last day", (slip(13), slip(2)))
        # Christopher: 53 hours are 13 federal hours; 15 over 10 a day are 2 more. 26.00 x 53 + 13 x 15 ... and two days of no card
        check(flat(slip(new))[0][2:4] == [15, 53 * 26 + 15 * 13], "the larger of the two overtimes is owed", slip(new))
        does("once more", "PAYWORK", "17 people", PERIOD=2)
        check(ask("SELECT COUNT(*) FROM CASCADE_Payroll_Runs")[0] == [["33"]], "working it out again replaces it")
        agrees("before it is paid")
        does("an hour that was forgotten", "HOURS", "1 hours", WHO=16, DAY="2026-03-31", HOURS=1)
        does("and approved", "TIMEOK", "Hank Miller: 1 hours", BY=3, UNTIL="2026-03-31")
        refuses("the cards are not what it was worked out from", "PAYDAY", "Something has changed since the pay was worked out, for Hank Miller", PERIOD=2, BY=1)
        does("with that hour", "PAYWORK", "17 people", PERIOD=2)
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'CLOSED' WHERE Period = '2026-04'", 1)])
        refuses("the month is closed", "PAYDAY", "books of 2026-04 are closed", PERIOD=2, BY=1)
        ask(change=[("UPDATE CASCADE_GL_Periods SET Status = 'OPEN' WHERE Period = '2026-04'", 1)])
        before = ask(*watched)
        first, rest = form("PAYDAY", 1, PERIOD=2, BY=1)
        check(first == "OK" and "debit  5100 Payroll Expense" in rest and ask(*watched) == before, "paying can be tried: it shows the entry, and nothing is written", first + " " + rest)
        does("the payday", "PAYDAY", "Still to be paid, in Payroll taxes", PERIOD=2, BY=1)
        jobs, [[gross, net]], taxes = ask("SELECT SUM((t.Hours_Regular + t.Hours_OT) * p.Pay_Rate) FROM CASCADE_Time_Cards t JOIN CASCADE_Pay_Rates p ON p.Employee_ID = t.Employee_ID WHERE t.WO_ID > 0 AND t.Work_Date > '2026-03-15' AND p.Pay_Rate_ID < 17",
                                         "SELECT SUM(Gross_Pay), SUM(Net_Pay) FROM CASCADE_Payroll_Runs WHERE Period_Start = '2026-03-16'", "SELECT SUM(Amount) FROM CASCADE_Payroll_Taxes WHERE Pay_Period_ID = 2")
        got = dict(lines("PY-260001"))
        check(got["12"] == float(jobs[0][0]) and round(got["12"] + got["10"], 2) == float(gross) and got["1"] == -float(net) and got["15"] == -float(taxes[0][0]) and abs(sum(got.values())) < .005, "the entry is the slips, and hours on work orders go where Production credits them", (got, jobs, gross, net, taxes))
        agrees("after the payday")
        refuses("twice", "PAYDAY", "paid already", PERIOD=2, BY=1)
        refuses("work out what is paid", "PAYWORK", "paid already", PERIOD=2)
        refuses("before the payday", "PAYTAX", "from the payday on", TAX=10, DAY="2026-04-01")
        does("a tax of the first payday", "PAYTAX", "$11,921.81 paid on 2026-04-15", TAX=1)
        refuses("twice", "PAYTAX", "was paid on", TAX=1)
        does("late", "PAYTAX", "That is late", TAX=2, DAY="2026-04-20")
        check(lines("TX-260001") == [["15", 11921.81], ["1", -11921.81]], "it is in the books", lines("TX-260001"))
        agrees("after two taxes")
        law = {r[0]: r[1:] for r in flat(ask(g.VIEWS["v_Overtime_By_Law"][2])[0])}
        check(law["Tessa Kim"] == [0, 0, 6, 87] and law["Amina Grant"] == [4, 58, 2, 29], "overtime is apart by law, for the W-2", law)
        first, rest = form("SLIP", SLIP=slip(7)[0][0])
        page = next((Path(x[5:]) for x in rest.splitlines() if x.startswith("OPEN ")), None)
        check(first == "OK" and "Days over 10 hours, week of 2026-03-22: 6.00 hours at 14.50, $87.00" in rest and page and "Tessa Kim" in page.read_text(encoding="utf-8"), "a slip says why, and can be printed", first + " " + rest)

        # ---- with a payroll service. April 1 to 15: eight people have hours, Victor none
        for who in (6, 7, 8, 9, 14):
            for day in (1, 2, 3, 6, 7, 8, 9, 10, 13, 14, 15):
                ask(change=[(f"INSERT INTO CASCADE_Time_Cards (Employee_ID, Work_Date, Hours_Regular, Hours_OT, Cost_Center, Approved) VALUES ({who}, '2026-04-{day:02d}', {9 if who == 7 else 8}, 0, '300', 1)", 1)])
        does("sick time", "TIMEOFF", "8 hours", WHO=8, KIND="SICK", FROM="2026-04-16", BY=3)
        does("vacation", "TIMEOFF", "16 hours", WHO=10, KIND="VACATION", FROM="2026-04-13", TO="2026-04-14", BY=5)
        refuses("the pay is not worked out", "HOURSOUT", "not worked out yet", PERIOD=3, SERVICE=1)
        does("April's first payday", "PAYWORK", "12 people", PERIOD=3)
        refuses("no company code", "HOURSOUT", "needs our company code", PERIOD=3, SERVICE=1)
        ask(change=[("UPDATE CASCADE_Payroll_Services SET Company_Code = 'XYZ' WHERE Service_ID = 1", 1)])
        does("to ADP", "HOURSOUT", "Nothing was sent from here", PERIOD=3, SERVICE=1)
        out = home / "data/payroll/2026-04A-hours.csv"
        with open(out, encoding="utf-8", newline="") as f:
            sent = {r["File #"]: r for r in csv.DictReader(f)}
        # Tessa, 99 hours: 45 in the week of April 5 are 5 over. The week of March 29 has 16 + 27 = 43, so 3 more
        check(len(sent) == 6 and [sent["000202"][c] for c in ("Co Code", "Batch ID", "Reg Hours", "O/T Hours")] == ["XYZ", "260415", "91.00", "8.00"] and [sent["000205"][c] for c in ("Reg Hours", "Hours 4 Code", "Hours 4 Amount")] == ["", "VAC", "16.00"],
              "the file has normal and overtime hours, and time off by its code", sent)
        refuses("nothing came back yet", "PAYDAY", "not back yet", PERIOD=3, BY=1)
        refuses("no file", "RESULTS", "There is no file", PERIOD=3)
        mine = ask("SELECT r.Payroll_ID, e.Employee_Code, r.Gross_Pay, r.Tax_Federal, r.Tax_State, r.Deductions, r.Net_Pay, r.Employee_ID FROM CASCADE_Payroll_Runs r JOIN CASCADE_Employees e ON e.Employee_ID = r.Employee_ID WHERE r.Period_Start = '2026-04-01' ORDER BY r.Payroll_ID")[0]
        parts = {(r[0], r[1]): float(r[2]) for r in ask("SELECT l.Payroll_ID, u.Rule_Code, l.Amount FROM CASCADE_Pay_Lines l JOIN CASCADE_Pay_Rules u ON u.Pay_Rule_ID = l.Pay_Rule_ID WHERE l.Line_Type = 'HELD'")[0]}

        def comes_back(more=0.0, drop=0, wrong=0.0):
            rows = [[c, f"${float(a):,.2f}", float(f) + (more if who == "7" else 0), s, parts[n, "SOCSEC"], parts[n, "MEDICARE"], d, round(float(net) - (more if who == "7" else 0) + wrong, 2)] for n, c, a, f, s, d, net, who in mine][drop:]
            with open(home / "data/payroll/2026-04A-results.csv", "w", encoding="utf-8", newline="") as f:
                csv.writer(f).writerows([["File #", "Gross Pay", "Federal Tax", "State Tax", "Social Security", "Medicare", "Other Deductions", "Net Pay"], *rows])
        comes_back(drop=1)
        refuses("somebody is missing", "RESULTS", "has nothing for", PERIOD=3)
        comes_back(wrong=5)
        refuses("a row does not add up", "RESULTS", "net pay is not the gross pay", PERIOD=3)
        comes_back(more=25)
        does("one tax is not ours", "RESULTS", "Federal tax: the service has", PERIOD=3)
        refuses("nobody looked at it", "PAYDAY", "Tessa Kim ($25.00)", PERIOD=3, BY=1)
        does("all over again", "PAYWORK", "Send them again", PERIOD=3)
        does("to ADP again", "HOURSOUT", "6 people", PERIOD=3, SERVICE=1)
        does("the same file", "RESULTS", "Tessa Kim", PERIOD=3)
        does("the service is right", "PAYDAY", "ADP Workforce Now pays people, and the taxes too", PERIOD=3, BY=1, ANYWAY=1)
        got = dict(lines("PY-260002"))
        check(set(got) == {"10", "16", "1"} and ask("SELECT COUNT(*) FROM CASCADE_Payroll_Taxes WHERE Pay_Period_ID = 3")[0] == [["0"]] and float(slip(7, "2026-04-01")[0][4]) == round(float(next(r[6] for r in mine if r[7] == "7")) - 25, 2),
              "all of it leaves the bank, no tax is left to pay, and the slip is what the service paid", got)
        agrees("after a payday by a service")
        (home / "check.dts").write_text("\n".join([f"SET PATH {s} {dbf.as_posix()}" for s in ("DBF", "INDEXES")] + [
            f"SET PATH LMDB {(home / 'data').as_posix()}", "DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "? GLOPEN()", "? GLCHECK()"]) + "\n", encoding="utf-8")
        said = subprocess.run([str(program), "--script", str(home / "check.dts")], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120).stdout
        check("OK: 18 entries" in said, "the ledger's own check finds nothing wrong", said[-400:])

        # ---- over the year's end: December's second half is paid on January 1, 2027
        ask(change=[("UPDATE CASCADE_Pay_Periods SET Status = 'PAID' WHERE Pay_Period_ID < 20", 19)])
        refuses("nobody looked up the rates of 2028", "PAYWORK", "are of 2026 and 2027, and this payday is in 2028", PERIOD=44)
        ask(change=[("UPDATE CASCADE_Pay_Rules SET From_Date = '2029-01-01' WHERE Pay_Rule_ID = 27", 1)])
        refuses("a copy without a rate of 2027", "PAYWORK", "no rate of 2027 for Social Security.", PERIOD=20)
        ask(change=[("UPDATE CASCADE_Pay_Rules SET From_Date = '2027-01-01' WHERE Pay_Rule_ID = 27", 1)])
        does("the first payday of 2027", "PAYWORK", "", PERIOD=20)
        # Simon's (13) salary is 72,000, so 3,000 a payday: more than 7,000 in 2026 already, and nothing yet in 2027
        ours = {r[0]: [float(r[1]), int(r[2])] for r in ask(f"SELECT u.Rule_Code, l.Amount, l.Pay_Rule_ID FROM CASCADE_Pay_Lines l JOIN CASCADE_Pay_Rules u ON u.Pay_Rule_ID = l.Pay_Rule_ID WHERE l.Payroll_ID = {slip(13, '2026-12-16')[0][0]}")[0]}
        check(all(n in range(25, 38) for _a, n in ours.values()) and {c: ours[c][0] for c in ("SOCSEC", "LEAVE", "FEDJOB", "ORJOB", "LANE")} == {"SOCSEC": 186, "LEAVE": 18, "FEDJOB": 18, "ORJOB": 63, "LANE": 24}, "every tax is by a row of 2027, and the limits of the year begin again", ours)
        does("it is paid", "PAYDAY", "", PERIOD=20, BY=1)
        agrees("after the first payday of 2027")

        ask(change=[("UPDATE CASCADE_Pay_Lines SET Amount = Amount + 1 WHERE Pay_Line_ID = 1", 1)])
        names = sorted({b[3] for f in (*dict(g.MENUS)["H&uman resources"], *dict(g.MENUS)["Pa&yroll"]) for b in g.FORMS[f][5] if b[3]})
        boxes = dict(zip(names, ask(*(g.CHOICES[n] for n in names))))
        check([n for n in names if not boxes[n]] == ["C_Cards", "C_Worked"] and [r[0] for r in boxes["C_Off"]] == ["SICK", "VACATION", "UNPAID"], "every box offers something, when there is something", boxes)

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
