"""Checks on who did the work, the time cards and the pay of a generated year, worked out again from the tables."""
from __future__ import annotations

import datetime as dt
from collections import defaultdict

from .taxes_2025 import oregon_tax

DONE = "s.DONE_DAY IS NOT NULL"
# who did what: the step's Erg comes from the run's BOM, the minutes from the run
DID = ("SELECT c.PERSON, c.RUN, c.STEP, s.DONE_DAY, s.MINUTES, e.ERG, e.KIND, e.PLANT FROM RUN_CREW c "
       "JOIN RUN_STEPS s ON s.RUN = c.RUN AND s.STEP = c.STEP JOIN RUNS r ON r.RUN = c.RUN "
       "JOIN BOM_STEPS b ON b.BOM = r.BOM AND b.STEP = c.STEP JOIN ERGS e ON e.ERG = b.ERG")


def does_not_fit(conn, year):
    """Work that does not fit in the hours on the time cards. For every stretch of days, the steps that began and
    ended inside it may not need more hours than the person's cards hold for it."""
    cards = defaultdict(lambda: defaultdict(float))
    for p, day, h in conn.execute("SELECT PERSON, DAY, HOURS FROM TIMECARDS WHERE KIND IN ('WORK', 'EXTRA')"):
        cards[p][day] += h
    jobs = defaultdict(list)
    began = dict(conn.execute("SELECT RUN, MIN(DAY) FROM MOVES WHERE KIND = 'USED' GROUP BY RUN"))
    after = {(run, day): dt.date.fromisoformat(before) + dt.timedelta(1) for run, day, before in conn.execute(
        "SELECT a.RUN, a.DONE_DAY, MAX(b.DONE_DAY) FROM RUN_STEPS a JOIN RUN_STEPS b ON b.RUN = a.RUN AND b.DONE_DAY < a.DONE_DAY GROUP BY 1, 2")}
    for p, run, _s, done, minutes, *_x in conn.execute(f"{DID} WHERE {DONE} AND s.DONE_DAY <= '{year}-12-31'"):
        jobs[p].append((str(after.get((run, done), began[run])), done, minutes / 60))
    bad = 0
    for p, work in jobs.items():
        for a in {w[0] for w in work}:
            inside = sorted((z, h) for b, z, h in work if b >= a)
            days = sorted((d, h) for d, h in cards[p].items() if d >= a)
            need = have = 0.0
            i = 0
            for z, h in inside:
                need += h
                while i < len(days) and days[i][0] <= z:
                    have, i = have + days[i][1], i + 1
                bad += need > have + 0.001
    return bad


def wrong_slips(conn, people):
    """Percent lines worked out again for the whole year: pay up to the ceiling times the rate, within a cent a slip."""
    pay = dict(conn.execute("SELECT PERSON, SUM(AMOUNT) FROM PAYLINES WHERE KIND NOT IN (SELECT RULE FROM PAYRULES) GROUP BY 1"))
    slips = dict(conn.execute("SELECT PERSON, COUNT(DISTINCT PAYRUN) FROM PAYLINES GROUP BY 1"))
    got = {(p, k): a for p, k, a in conn.execute("SELECT PERSON, KIND, SUM(AMOUNT) FROM PAYLINES GROUP BY 1, 2")}
    bad = 0
    for rule, rate, ceiling, who in conn.execute("SELECT RULE, RATE, CEILING, APPLIES_TO FROM PAYRULES WHERE PER = 'PAY'").fetchall():
        for p, team, plant in conn.execute("SELECT PERSON, TEAM, PLANT FROM PEOPLE"):
            covered = who == "ALL" or who == team or plant in people.PLANT_GROUPS.get(who, [])
            want = min(pay[p], ceiling or pay[p]) * rate / 100 if covered else 0
            bad += abs(got.get((p, rule), 0) - want) > 0.0051 * slips[p]
    return bad


def wrong_entries(conn, year):
    """Pay runs whose journal entry is not the sum of their slips, by account; and the taxes still owed at year end."""
    slips = defaultdict(float)
    for run, account, payer, amount in conn.execute(
            "SELECT l.PAYRUN, COALESCE(r.ACCOUNT, CASE WHEN l.KIND IN ('WORK', 'EXTRA') THEN '620000' ELSE '623000' END), "
            "r.PAID_BY, SUM(l.AMOUNT) FROM PAYLINES l LEFT JOIN PAYRULES r ON r.RULE = l.KIND GROUP BY 1, 2, 3"):
        if payer is None:
            slips[run, account] += amount
            slips[run, "110000"] -= amount
        elif payer == "PERSON":
            slips[run, "110000"] += amount
            slips[run, "221000"] -= amount
        else:
            slips[run, account] += amount
            slips[run, "221000"] -= amount
    books = {(run, account): amount for run, account, amount in conn.execute(
        "SELECT e.SOURCE, l.ACCOUNT, SUM(l.AMOUNT) FROM ENTRIES e JOIN ENTRY_LINES l USING (ENTRY) WHERE e.KIND = 'PAYRUN' GROUP BY 1, 2")}
    bad = sum(abs(slips.get(k, 0) - books.get(k, 0)) > 0.004 for k in set(slips) | set(books))
    owed = sum(a for (run, account), a in slips.items() if account == "221000" and run.startswith(f"{year}-12"))
    left = conn.execute("SELECT SUM(l.AMOUNT) FROM ENTRY_LINES l JOIN ENTRIES e USING (ENTRY) WHERE l.ACCOUNT = '221000' AND e.DAY LIKE ?", [f"{year}-%"]).fetchone()[0]
    return bad + (abs(owed - left) > 0.004)


def long_weeks(conn):
    """Weeks over Oregon's limit for a factory: 55 hours without written consent."""
    weeks = defaultdict(float)
    for p, day, h in conn.execute("SELECT PERSON, DAY, HOURS FROM TIMECARDS WHERE KIND IN ('WORK', 'EXTRA')"):
        weeks[(p, *dt.date.fromisoformat(day).isocalendar()[:2])] += h
    return sum(h > 55 for h in weeks.values()), max(weeks.values())


def questions(people):
    checked = ", ".join(map(repr, people.MAY_NOT_CHECK))
    return [
        ("every step done in the year has one person, from that plant, trained for that kind of Erg by then",
         f"SELECT (SELECT COUNT(*) FROM RUN_STEPS s WHERE {DONE} AND s.DONE_DAY <= '{{year}}-12-31' AND NOT EXISTS "
         "(SELECT 1 FROM RUN_CREW c WHERE c.RUN = s.RUN AND c.STEP = s.STEP)) + (SELECT COUNT(*) FROM ({did}) d JOIN PEOPLE p USING (PERSON) "
         "LEFT JOIN SKILLS k ON k.PERSON = d.PERSON AND k.KIND = d.KIND WHERE d.DONE_DAY IS NULL OR p.PLANT <> d.PLANT "
         "OR k.PERSON IS NULL OR k.SIGNED_OFF > d.DONE_DAY)"),
        ("nobody checks what they built themselves",
         f"SELECT COUNT(*) FROM ({{did}}) a JOIN ({{did}}) z ON z.RUN = a.RUN AND z.PERSON = a.PERSON WHERE a.KIND = 'CHECK' AND z.KIND IN ({checked})"),
        ("one normal day of eight hours at most, and only while someone works here",
         "SELECT (SELECT COUNT(*) FROM (SELECT 1 FROM TIMECARDS WHERE KIND <> 'EXTRA' GROUP BY PERSON, DAY HAVING SUM(HOURS) <> 8)) + "
         "(SELECT COUNT(*) FROM TIMECARDS t JOIN PEOPLE p USING (PERSON) WHERE t.DAY < p.FIRST_DAY OR t.DAY > p.LAST_DAY)"),
        ("every pay slip's hours are the hours on the time cards",
         "SELECT COUNT(*) FROM (SELECT t.PERSON, t.KIND, r.PAYRUN, SUM(t.HOURS) H FROM TIMECARDS t JOIN PAYRUNS r "
         "ON t.DAY BETWEEN r.FIRST_DAY AND r.LAST_DAY GROUP BY 1, 2, 3) c FULL JOIN (SELECT PERSON, KIND, PAYRUN, HOURS H FROM PAYLINES "
         "WHERE HOURS IS NOT NULL) l ON l.PERSON = c.PERSON AND l.KIND = c.KIND AND l.PAYRUN = c.PAYRUN WHERE l.H IS NOT c.H"),
        ("hourly pay = hours x the rate of that day, extra hours at time and a half",
         f"SELECT COUNT(*) FROM PAYLINES l JOIN PAYRUNS u USING (PAYRUN) JOIN PAYRATES r ON r.PERSON = l.PERSON AND r.FROM_DAY = "
         f"(SELECT MAX(FROM_DAY) FROM PAYRATES x WHERE x.PERSON = l.PERSON AND x.FROM_DAY <= u.LAST_DAY) WHERE l.HOURS IS NOT NULL "
         f"AND r.PER = 'HOUR' AND ABS(l.AMOUNT - l.HOURS * r.RATE * CASE l.KIND WHEN 'EXTRA' THEN {people.EXTRA_PAY} ELSE 1 END) > 0.0051"),
        ("yearly pay = a twenty-fourth of the salary each time",
         "SELECT COUNT(*) FROM (SELECT ABS(SUM(l.AMOUNT) - MAX(r.RATE) / 24.0) E FROM PAYLINES l JOIN PAYRATES r USING (PERSON) "
         "WHERE l.HOURS IS NOT NULL AND r.PER = 'YEAR' GROUP BY l.PERSON, l.PAYRUN) WHERE E > 0.0051"),
        ("everyone who stays all year gets two weeks of vacation, and at most five sick days",
         f"SELECT COUNT(*) FROM PEOPLE p WHERE p.LAST_DAY IS NULL AND ((SELECT COALESCE(SUM(HOURS), 0) FROM TIMECARDS t WHERE t.PERSON = p.PERSON "
         f"AND KIND = 'VACATION') < {people.VACATION_WEEKS} * 40 - 16 OR (SELECT COALESCE(SUM(HOURS), 0) FROM TIMECARDS t "
         f"WHERE t.PERSON = p.PERSON AND KIND = 'SICK') > 40)"),
    ]


def checks(conn, people):
    year = conn.execute("SELECT value FROM s4style_meta WHERE key = 'year'").fetchone()[0]
    out = [(name, conn.execute(sql.replace("{year}", year).replace("{did}", DID)).fetchone()[0]) for name, sql in questions(people)]
    return out + [
        ("each person's work fits in the hours on their time cards", does_not_fit(conn, year)),
        ("nobody works more than 55 hours in a week", long_weeks(conn)[0]),
        ("percent taxes and insurance, worked out again for the year", wrong_slips(conn, people)),
        ("each pay run's journal entry = its slips; December's taxes are still owed", wrong_entries(conn, year)),
        ("Oregon's own example: $25,000 a year, single, $1,000 federal tax, $1,798 held back",
         int(round(oregon_tax(25_000, 1_000, "SINGLE", 0)) != 1_798))]
