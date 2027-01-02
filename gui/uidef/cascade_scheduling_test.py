#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that Cascade V2's one scheduling engine keeps the rules for people and for jobs, and that its forms write whole steps or nothing
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
"""Cascade V2's scheduling (systems/cascade_erp/scripts/cascade_schedule_rules.py and cascade_scheduling.py), without a window.

    python cascade_scheduling_test.py                the engine, against small cases worked out by hand (1 second)
    python cascade_scheduling_test.py <dottalkpp>    also every input form of it, through the app's own work.py, on a copy in a temporary folder
Nothing is written in the tree.
"""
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
import cascade_schedule_rules as cal  # noqa: E402
from cascade_scheduling import Scheduler  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from cascade_rights import Keyholder  # noqa: E402
from cascade_signed_in import EVERYBODY, by_hand, signed_in  # noqa: E402

failures = 0


def check(ok, what, wrong=""):
    global failures
    print(("PASS " if ok else "FAIL ") + what + ("" if ok or not wrong else f"\n     {wrong}"))
    failures += 0 if ok else 1


# ---- the engine, without a table. Times are hours of April 6, 2026, a Monday
rules = pay.rules_on(pay.first_rules(), "2026-04-06")
monday = dt.date(2026, 4, 6)
t = lambda hour, day=0: cal.at(monday + dt.timedelta(day), round(hour * 60))  # noqa: E731
span = lambda *pairs: [(t(a), t(b)) for a, b in pairs]  # noqa: E731
works = lambda *some: [(b, *cal.shift(b, h)) for b, h in some]  # noqa: E731
says = lambda *some: [x for _d, x in cal.law(works(*some), rules)]  # noqa: E731
check([cal.minute(x) for x in ("8", "08:30", "0830", "24:00", "8:60", "noon", "")] == [480, 510, 510, None, None, None, None], "times are read, and what is not one is refused")
check(cal.shift(t(7), 8) == (t(15.5), span((7, 11), (11.5, 15.5))) and cal.shift(t(7), 5.5) == (t(12.5), span((7, 12.5))) and cal.shift(t(6), 12)[1][0] == (t(6), t(10.5)), "a meal from 6 hours on, and over within 5 hours")
check(cal.by_day([(t(22), t(30))]) == [(t(22), t(24)), (t(24), t(30))] and cal.clock(t(24), True) == "24:00" and cal.clock(t(24)) == "00:00", "a night shift is cut at midnight")
check(says((t(6), 13)) == [] and says((t(6), 13.5)) == ["13.5 hours of work in 24, and the most is 13"], "13 hours in a day, and no more")
check(says((t(17), 7), (t(34), 7)) == ["13.5 hours of work in 24, and the most is 13"], "24 hours can begin at any time: an evening and the next day count together", says((t(17), 7), (t(34), 7)))
check(says((t(14), 8), (t(32), 4)) == ["9.5 hours of rest after 8 hours of work, and it takes 10"] and says((t(14), 8), (t(32.5), 4)) == [] and says((t(14), 7), (t(30), 4)) == [], "10 hours of rest after 8 hours of work", says((t(14), 8), (t(32), 4)))
check(says((t(8), 4), (t(12.5), 4), (t(26), 4)) == ["9.5 hours of rest after 8 hours of work, and it takes 10"], "two halves with a short break are one shift")
check([bool(cal.week_wrong(monday, h, rules, yes)) for h, yes in ((55, 0), (56, 0), (56, 1), (60, 1), (61, 1))] == [False, True, False, False, True], "55 hours in a week, 60 when agreed in writing, and never more")
check(cal.week_price({1: 12, 2: 12, 3: 12}, 29.0, rules, True) == (36 * 29 + 87, 87, 0, 6), "three days of 12 hours cost $87 extra, as Payroll pays it")

cover = {1: cal.union(cal.shift(t(7), 8)[1] + cal.shift(t(7, 1), 8)[1]), 2: span((7, 15))}
check(cal.fill(cover[1], [], t(0), 300, 960) == span((7, 11), (11.5, 12.5)), "a job waits over the meal")
check(cal.fill(cover[1], [], t(13), 300, 960) == [(t(13), t(15.5)), (t(7, 1), t(9.5, 1))], "and over the night")
check(cal.fill(cover[1], span((9, 10)), t(0), 180, 960) == [(t(10), t(11)), (t(11.5), t(13.5))], "no other job comes between its parts", cal.fill(cover[1], span((9, 10)), t(0), 180, 960))
check(cal.fill(cover[1], [], t(0), 300, 240) == [(t(7), t(11)), (t(7, 1), t(8, 1))], "a work center has no more hours in a day than it has")
check(cal.fill(cover[1], [], t(0), 961, 960) is None and cal.fill([], [], t(0), 1, 960) is None, "without a trained person there is no job")
step = lambda n, c, hours, pin=None: dict(id=n, center=c, need=round(hours * 60), pin=pin)  # noqa: E731
job = lambda n, due, *steps, ready=t(0), rank=5: dict(id=n, due=due, priority=rank, ready=ready, steps=list(steps))  # noqa: E731
most = {1: 960, 2: 960}
a, b = job(1, "2026-04-10", step(11, 1, 2), step(12, 2, 1)), job(2, "2026-04-08", step(21, 1, 1), step(22, 2, 1))
placed, done, out, lost = cal.plan([a, b], cover, most, t(0))
check(placed == {21: span((7, 8)), 22: span((8, 9)), 11: span((8, 10)), 12: span((10, 11))} and done == {1: t(11), 2: t(9)} and not out + lost, "the job that is due first goes first, and a step waits for the one before", placed)
a["steps"][0]["pin"] = t(7)
placed, done, out, lost = cal.plan([a, b], cover, most, t(0))
check(placed[11] == span((7, 9)) and placed[21] == span((9, 10)) and not lost, "what somebody put at a time stays, and the others go around it", placed)
a["steps"][1]["pin"] = t(8)
check(cal.plan([a, b], cover, most, t(0))[3] == [12], "a step cannot stay before the one it waits for")
a["steps"][1]["pin"], big = None, job(3, "2026-04-01", step(31, 1, 1), step(32, 2, 9))
placed, done, out, lost = cal.plan([big, b], cover, most, t(0))
check(out == [(3, 32, "PEOPLE")] and placed[21] == span((7, 8)) and 31 not in placed, "a job that cannot be finished takes no time from the others", (placed, out))
check(cal.plan([job(4, "2026-04-01", step(41, 1, 1), ready=None)], cover, most, t(0))[2] == [(4, None, "PARTS")], "a job without its parts has no time")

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

        watched = [f"SELECT * FROM CASCADE_{t} ORDER BY {t_key}" for t, t_key in (("Shop_Schedule", "Schedule_ID"), ("People_Shifts", "Shift_ID"), ("Training_Records", "Training_ID"))]

        def refuses(why, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, **fields)
            check(first == "NO" and says in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: refused, {why}", first + " " + rest)

        def tries(what, name, says, **fields):
            before = ask(*watched)
            first, rest = form(name, 1, **fields)
            check(first == "OK" and says in rest and "Only tried" in rest and ask(*watched) == before, f"{g.FORMS[name][0]}: tried, {what}", first + " " + rest)
            return rest

        rows = lambda sql: ask(sql)[0]  # noqa: E731
        days_view, jobs_view, people_view = (g.VIEWS[v][2] for v in ("v_Calendar_Days", "v_Shop_Schedule", "v_People_Shifts"))

        # ---- people
        week = dict(WHO=7, CENTER=2, FROM="2026-04-20", TO="2026-04-24", START="07:00")
        refuses("no time", "SHIFTS", "is not a time", **{**week, "START": "noon"})
        refuses("too long for a day", "SHIFTS", "13.5 hours of work in 24, and the most is 13", **{**week, "HOURS": 13.5})
        refuses("too long for a week", "SHIFTS", "60 hours in the week of 2026-04-19. More than 55 only when they agreed in writing", **{**week, "HOURS": 12})
        refuses("two places at once", "SHIFTS", "is at Final Assembly on 2026-04-06 already, from 07:00 to 15:30", WHO=7, CENTER=5, FROM="2026-04-06", START="15:00", HOURS=2)
        refuses("not enough rest", "SHIFTS", "9.5 hours of rest after 8 hours of work, and it takes 10", WHO=6, CENTER=1, FROM="2026-04-18", START="00:00", HOURS=4)
        refuses("only a weekend", "SHIFTS", "plan a day at a time", **{**week, "FROM": "2026-04-25", "TO": "2026-04-26"})
        refuses("somebody who does not work here", "SHIFTS", "works here now", **{**week, "WHO": 99})
        rest = tries("60 hours that she agreed to", "SHIFTS", "60 hours, $2,030.00 before taxes", **{**week, "HOURS": 12, "AGREED": 1})
        check("20 hours are overtime, and cost $290.00 extra" in rest and "5 days from 2026-04-20 to 2026-04-24" in rest, "it says what the overtime costs", rest)
        does("a plain week", "SHIFTS", "40 hours, $1,160.00 before taxes, $1,160.00 more than now", **week)
        check([[a, b, float(h)] for a, b, h in rows("SELECT Start_Time, End_Time, Planned_Hours FROM CASCADE_People_Shifts WHERE Shift_Date >= '2026-04-20'")] == [["07:00", "15:30", 8.0]] * 5, "five shifts, with their meals")
        does("vacation", "TIMEOFF", "8 hours", WHO=7, KIND="VACATION", FROM="2026-04-28", BY=3)
        does("who is off is left out", "COPYWEEK", "Left out: Tessa Kim on 2026-04-28, who is off", DAY="2026-04-22", TO="2026-04-29")
        check(rows("SELECT COUNT(*) FROM CASCADE_People_Shifts WHERE Shift_Date >= '2026-04-26'") == [["4"]], "four of five days are copied")
        refuses("twice", "COPYWEEK", "already", DAY="2026-04-22", TO="2026-04-29")
        refuses("the same week", "COPYWEEK", "the same week", DAY="2026-04-22", TO="2026-04-20")
        refuses("there is none", "COPYWEEK", "no shift in the week", DAY="2026-07-01", TO="2026-07-08")
        does("somebody who learns", "SHIFTS", "They can be there to learn, but no job counts on it", WHO=7, CENTER=1, FROM="2026-04-18", START="8", HOURS=4)
        does("a shift is taken off", "OFFSHIFT", "1 shifts are taken off, 4 hours", WHO=7, FROM="2026-04-18")
        refuses("it is gone", "OFFSHIFT", "has no shift then", WHO=7, FROM="2026-04-18")
        does("time off says that there is a shift", "TIMEOFF", "there is a shift on 2026-04-17", WHO=8, KIND="SICK", FROM="2026-04-17", BY=3)

        # ---- jobs
        refuses("nothing is planned yet", "MOVEJOB", "Schedule the jobs first", STEP=5, DAY="2026-04-06", START="07:00")
        rest = tries("the open work orders", "JOBS", "5 work orders are on the calendar from 2026-04-01", DAY="2026-04-01")
        does("the open work orders", "JOBS", "5 work orders are on the calendar from 2026-04-01", DAY="2026-04-01")
        got = rows(jobs_view)
        at = lambda r: (r[3], r[4], r[5])  # noqa: E731
        check(len(got) >= 6 and all(r[4] < r[5] for r in got) and not any(a[2] == b[2] and a[3] == b[3] and a[4] < b[5] and b[4] < a[5] for n, a in enumerate(got) for b in got[:n]), "no work center has two jobs at once", got)
        # WO-260001 is due first: 2 of 2 drive units are to be assembled, 1.5 hours each, and the setup was done. Motors came in, so it begins at once
        check(at(next(r for r in got if r[7] == "WO-260001")) == ("2026-04-01", "07:00", "10:00"), "the order that is due first is first, with the hours by hand", got)
        # WO-260003: 0.3 + 3 x 0.7 = 2.4 hours of machining, from 06:00 on, when Evan comes
        check(at(next(r for r in got if r[7] == "WO-260003")) == ("2026-04-01", "06:00", "08:24"), "the machine waits for its trained person", got)
        check(rows("SELECT COUNT(*) FROM CASCADE_WO_Operations WHERE Status = 'COMPLETED'") == [["6"]], "the work orders are as they were")
        days = rows(days_view)
        check(days and all(float(r[3]) <= float(r[4]) + .01 and not r[7].strip() for r in days if r[1] >= "2026-04-01"), "every job hour has a trained person, in the list too", days)
        does("once more", "JOBS", "5 work orders", DAY="2026-04-01")
        check([r[3:] for r in rows(jobs_view)] == [r[3:] for r in got], "planning again gives the same plan, once")
        refuses("before the plan", "MOVEJOB", "planned from 2026-04-01 on", STEP=5, DAY="2026-03-30", START="07:00")
        refuses("nobody is there", "MOVEJOB", "The next time is 2026-04-07 06:00", STEP=5, DAY="2026-04-06", START="20:00")
        refuses("no time", "MOVEJOB", "what time", STEP=5, DAY="2026-04-06")
        refuses("the step before is not done", "MOVEJOB", "the step before are not ready", STEP=6, DAY="2026-04-01", START="07:00")
        rest = tries("machining two days later than it is due", "MOVEJOB", "and later than 2026-04-01", STEP=5, DAY="2026-04-03", START="08:00")
        check("SO-260003 of" in rest and "2 days late" in rest and "Late or without a time: 4, and 3 before" in rest, "it names the customer's order that is late then", rest)
        page = next((Path(x[5:]) for x in rest.splitlines() if x.startswith("OPEN ")), None)
        check(page and "marked" in page.read_text(encoding="utf-8").partition("</style>")[2], "what is only tried is drawn")
        does("that step", "MOVEJOB", "stays there", STEP=5, DAY="2026-04-03", START="08:00")
        does("all jobs again", "JOBS", "5 work orders", DAY="2026-04-01")
        check([at(r) for r in rows(jobs_view) if r[7] == "WO-260003"][0] == ("2026-04-03", "08:00", "10:00") and {r[13][:1] for r in rows(jobs_view) if r[7] == "WO-260003"} == {"1", "0"}, "it stays when the jobs are scheduled again, over the meal", rows(jobs_view))
        does("it may go again", "MOVEJOB", "where the rules put it", STEP=5, BACK=1)
        refuses("nobody put it there", "MOVEJOB", "Nobody has put", STEP=5, BACK=1)
        check([r[3:] for r in rows(jobs_view)] == [r[3:] for r in got], "and all is as it was")

        # ---- where the two meet
        rest = tries("without the only one who runs the machine", "OFFSHIFT", "WO-260003", WHO=6, FROM="2026-04-01", TO="2026-04-17")
        check("has no time any more" in rest, "it says which job that hurts", rest)
        does("only on the first day", "OFFSHIFT", "ready 2026-04-02", WHO=6, FROM="2026-04-01")
        check([r[7] for r in rows(days_view) if r[0] == "1" and r[1] == "2026-04-01"] == ["More jobs than people"], "the calendar says that nobody is there for a job", rows(days_view)[:6])
        does("somebody else is trained", "TRAINED", "2 people are trained", WHO=16, COURSE="CNC setup and operation", CENTER=1, DAY="2026-03-30")
        refuses("it ends before it begins", "TRAINED", "cannot end", WHO=16, COURSE="CNC", CENTER=1, DAY="2026-03-30", UNTIL="2026-03-01")
        refuses("a name that cannot be stored", "TRAINED", "can have letters", WHO=16, COURSE="CNC $", CENTER=1, DAY="2026-03-30")
        does("and can take the job", "SHIFTS", "and sooner than 2026-04-02", WHO=16, CENTER=1, FROM="2026-04-01", START="15:30", HOURS=3)
        does("a run of 40 valves", "RUN", "40 of PV-300", ITEM=16, QTY=40, DAY="2026-04-02", READY="2026-04-10")
        first, rest = form("JOBS", DAY="2026-04-01")
        check(first == "OK" and "WO-260007, 40 of PV-300: ready 2026-04-16 11:54, 6 days late" in rest, "a run that is too large for the shifts is late, and says so", first + " " + rest)
        first, rest = form("CALENDAR", DAY="2026-04-01")
        page = next((Path(x[5:]) for x in rest.splitlines() if x.startswith("OPEN ")), None)
        text = page.read_text(encoding="utf-8") if page else ""
        check(first == "OK" and "CNC Machining" in text and "Hank Miller" in text and "WO-260003" in text and "People's week" in text, "the calendar has the jobs and the people", first + " " + rest)
        if keep := os.environ.get("CASCADE_KEEP_PAGE"):
            Path(keep).write_text(text, encoding="utf-8")
        does("who leaves has no shifts after that", "LEFT", "of their shifts after that day are taken off the calendar", WHO=16, DAY="2026-04-10", BY=3)

        names = sorted({b[3] for f in dict(g.MENUS)["Schedul&ing"] for b in g.FORMS[f][5] if b[3]})
        boxes = dict(zip(names, ask(*(g.CHOICES[n] for n in names))))
        check(all(boxes.values()), "every box offers something", boxes)
        views = ("v_Calendar_Days", "v_Shop_Schedule", "v_People_Shifts", "v_Training_Records")
        check(all(len(r) == len(g.VIEWS[v][1]) for v, found in zip(views, ask(*(g.VIEWS[v][2] for v in views))) for r in found), "every list has its columns")

print("FAILED" if failures else "ALL PASS")
sys.exit(1 if failures else 0)
