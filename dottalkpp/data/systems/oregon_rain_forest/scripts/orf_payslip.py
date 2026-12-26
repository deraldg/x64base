#!/usr/bin/env python3
"""Oregon Rain Forest's people and pay, read from the year's tables. It only reads.

    python -I orf_payslip.py slip P09 2025-07A --as P09     one pay slip, for someone who may see it
    python -I orf_payslip.py crew 000001000100              who did each step of a run
    python -I orf_payslip.py page                           write PEOPLE.md
    python -I orf_payslip.py check                          run the checks, and say if PEOPLE.md is out of date
    add --db <path>/s4style_erp.sqlite to read another year

--as says who is asking. It teaches the rule; it is not a lock. Anyone who can open the file can read the tables.
Everyone here is made up. The tax rates are the real ones for 2025, simplified for teaching. NOT TAX ADVICE.
"""
from __future__ import annotations

import argparse
import datetime as dt
import sqlite3
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402
import orf_people as pp  # noqa: E402  (also puts the kit on the path)
from company_kit.pay_checks import DID, checks  # noqa: E402

BUNDLE = Path(__file__).resolve().parents[1]
OUT = BUNDLE / "PEOPLE.md"
DB = BUNDLE / "y2025" / "sqlite" / "s4style_erp.sqlite"
SEES_ALL_PAY = ("General manager", "Controller")        # by job, so the rule outlives the person
SMALL = 3                                               # a total over fewer people than this gives someone's pay away
TIME = {"WORK": "Hours worked", "EXTRA": "Extra hours, at time and a half", "HOLIDAY": "Holiday", "VACATION": "Vacation",
        "SICK": "Sick time"}
WAGES = ("620000", "621000", "622000", "623000")


def connect(path):
    if not Path(path).exists():
        raise SystemExit(f"STOP: no {path}. Run generate_orf.py first (run_orf.ps1 does).")
    return sqlite3.connect(Path(path).resolve().as_uri() + "?mode=ro", uri=True)


def usd(x):
    return f"{x:,.2f}"


# ---------------------------------------------------------------- who may see what
def may_see_pay(conn, asker, person):
    """Your own pay, or anyone's when running the payroll or the company is your job. A boss does not see it."""
    job = conn.execute("SELECT JOB FROM PEOPLE WHERE PERSON = ?", [asker]).fetchone()
    return bool(job) and (asker == person or job[0] in SEES_ALL_PAY)


def slip(conn, person, payrun, asker):
    if not may_see_pay(conn, asker, person):
        raise SystemExit("STOP: a pay slip is for the person it belongs to, the controller and the general manager.")
    return slip_text(conn, person, payrun)


def slip_text(conn, person, payrun):
    name, job = conn.execute("SELECT NAME, JOB FROM PEOPLE WHERE PERSON = ?", [person]).fetchone()
    first, last, day = conn.execute("SELECT FIRST_DAY, LAST_DAY, PAY_DAY FROM PAYRUNS WHERE PAYRUN = ?", [payrun]).fetchone()
    rows = conn.execute("SELECT l.KIND, l.HOURS, l.AMOUNT, r.NAME, r.PAID_BY FROM PAYLINES l LEFT JOIN PAYRULES r ON r.RULE = l.KIND "
                        "WHERE l.PERSON = ? AND l.PAYRUN = ? ORDER BY l.LINE", [person, payrun]).fetchall()
    if not rows:
        raise SystemExit(f"STOP: {name} was not paid in {payrun}")
    out = [f"{name}, {job}", f"{first} to {last}, paid {day}", ""]
    earned = [(TIME[k], h, a) for k, h, a, n, _p in rows if n is None]
    held = [(n, a) for _k, _h, a, n, p in rows if p == "PERSON"]
    ontop = [(n, a) for _k, _h, a, n, p in rows if p == "COMPANY"]
    pay, less, more = (sum(x[-1] for x in part) for part in (earned, held, ontop))
    out += [f"  {n:<42}{h:>7.2f} h {usd(a):>11}" for n, h, a in earned] + [f"  {'Pay before taxes':<51} {usd(pay):>11}", ""]
    out += [f"  {n:<51} {usd(-a):>11}" for n, a in held] + [f"  {'Money to the bank':<51} {usd(pay - less):>11}", ""]
    out += ["  What the company pays on top:"] + [f"  {n:<51} {usd(a):>11}" for n, a in ontop]
    return "\n".join(out + [f"  {'What this person costs in all':<51} {usd(pay + more):>11}"])


def crew(conn, run):
    rows = conn.execute(f"SELECT d.STEP, d.ERG, p.NAME, d.MINUTES / 60.0, d.DONE_DAY FROM ({DID}) d JOIN PEOPLE p USING (PERSON) "
                        "WHERE d.RUN = ? ORDER BY 1", [run]).fetchall()
    return "\n".join(f"{step}  {erg:<10} {name:<22} {hours:6.1f} h  {day}" for step, erg, name, hours, day in rows) or "no step done yet"


# ---------------------------------------------------------------- PEOPLE.md
def page(conn):
    def one(sql, *args):
        return conn.execute(sql, args).fetchone()[0] or 0
    year = one("SELECT value FROM s4style_meta WHERE key = 'year'")
    acct = {a: one("SELECT SUM(l.AMOUNT) FROM ENTRY_LINES l JOIN ENTRIES e USING (ENTRY) WHERE l.ACCOUNT = ? AND e.DAY LIKE ?", a, f"{year}-%") for a in (*WAGES, "221000")}
    total = sum(acct[a] for a in WAGES)
    held = one("SELECT SUM(AMOUNT) FROM PAYLINES JOIN PAYRULES ON RULE = KIND WHERE PAID_BY = 'PERSON'")
    pay = acct["620000"] + acct["623000"]
    builders = [p for p, v in pp.PEOPLE.items() if v[2] == "FLOOR" and v[4] > 5]
    marks = ", ".join("?" * len(builders))
    shop = one(f"SELECT SUM(AMOUNT) FROM PAYLINES LEFT JOIN PAYRULES ON RULE = KIND WHERE (RULE IS NULL OR PAID_BY = 'COMPANY') AND PERSON IN ({marks})", *builders)
    here = one(f"SELECT SUM(HOURS) FROM TIMECARDS WHERE KIND IN ('WORK', 'EXTRA') AND PERSON IN ({marks})", *builders)
    away = one(f"SELECT SUM(HOURS) FROM TIMECARDS WHERE KIND NOT IN ('WORK', 'EXTRA') AND PERSON IN ({marks})", *builders)
    built = one(f"SELECT SUM(MINUTES) / 60.0 FROM ({DID}) WHERE PERSON IN ({marks})", *builders)
    extra = one("SELECT SUM(HOURS) FROM TIMECARDS WHERE KIND = 'EXTRA'")
    rate = one(f"SELECT SUM(l.AMOUNT) / SUM(l.HOURS) FROM PAYLINES l WHERE KIND IN ('WORK', 'HOLIDAY', 'VACATION', 'SICK') AND PERSON IN ({marks})", *builders)
    busiest = conn.execute("SELECT SUBSTR(DAY, 1, 7), SUM(HOURS) FROM TIMECARDS WHERE KIND = 'EXTRA' GROUP BY 1 ORDER BY 2 DESC LIMIT 1").fetchone()
    holiday_makers = one(f"SELECT COUNT(DISTINCT PERSON) FROM TIMECARDS WHERE KIND = 'VACATION' AND SUBSTR(DAY, 1, 7) = ? AND PERSON IN ({marks})", busiest[0], *builders)
    in_medford = one("SELECT SUM(HOURS) FROM TIMECARDS JOIN PEOPLE USING (PERSON) WHERE KIND = 'EXTRA' AND PLANT = ?", co.MEDFORD)
    month = dt.date.fromisoformat(busiest[0] + "-01").strftime("%B")
    n, stay = len(pp.PEOPLE), sum(v[7] is None for v in pp.PEOPLE.values())
    lead = {i: c[0] for i, c in enumerate(co.COST_CENTERS)}
    out = [f"# Oregon Rain Forest LLC: people and pay, {year}", "",
           "Written by `scripts/orf_payslip.py page`; do not edit by hand. Status: review-needed.", "",
           "The company and **everyone in it are made up**, and every rate of pay is an estimate. The tax rates are the real ones",
           "for 2025, simplified for teaching. **This is not tax advice.** Not affiliated with or endorsed by SAP SE.", "",
           "## What the year says", "",
           f"- **{n} people work here**, {stay} all year and {n - stay} for the busy season.",
           f"- **People cost ${total:,.0f}.** ${pay:,.0f} of it is their pay. The rest is taxes and insurance the company pays on top.",
           f"- **Of their pay, people took home ${pay - held:,.0f}**, {100 * (pay - held) / pay:.0f} cents of each dollar. The rest was held back for their own taxes.",
           f"- **An hour of building really costs ${shop / built:.2f}, not $35.** The builders spent {built:,.0f} hours on runs. They were here for {here:,.0f}",
           f"  and had {away:,.0f} paid hours off. Cleaning, waiting and learning are paid too, but no boat is charged for them.",
           f"- **Extra hours: {extra:,.0f}**, {in_medford:,.0f} of them in Medford. The most were in {month}: {busiest[1]:,.0f} hours, when {holiday_makers} of the builders had vacation.", "",
           "## Who works here", "", "| | Name | Job | Where | Reports to | Trained for |", "|---|---|---|---|---|---|"]
    for p, (name, job, _team, plant, _cc, boss, first, last, skills) in pp.PEOPLE.items():
        where = {co.MEDFORD: "Medford", co.PORTLAND: "Portland", None: "Bend"}[plant]
        when = f" ({first[5:]} to {last[5:]})" if last else ""
        out.append(f"| {p} | {name} | {job}{when} | {where} | {pp.PEOPLE[boss][1] if boss else '-'} | {', '.join(skills) or '-'} |")
    out += ["", "The table shows no pay. That is on purpose: see the privacy section.", "",
            "**Rules the shop keeps.** A person needs a signed-off skill for each kind of Erg. Nobody checks a boat they",
            "welded, fitted or built of wood. A builder's vacation is granted when the others can cover the work. That is why several people have more than one skill.", "",
            "**What the first try taught.** With each person trained for only one or two Ergs, the year could not be built: one week of",
            "vacation left nobody to weld or to check. Training people for more than one Erg fixed it.", "",
            "## From an hour to the books", "",
            "1. A step of a run is done. `RUN_STEPS` has the minutes, as before, and `RUN_CREW` says who did it.",
            "2. Each day has a time card (`TIMECARDS`): work, extra hours, holiday, vacation or sick time.",
            "3. Twice a month a pay run (`PAYRUNS`) turns cards and rates into pay slips (`PAYLINES`).",
            "4. Each pay run is one journal entry. A builder's pay goes to the Ergs where they finished steps in those two weeks.",
            "5. Taxes and insurance are owed until the 15th of the next month. December's are still owed on the last day of the year.", "",
            "| Account | What | The year |", "|---|---|---:|",
            f"| 620000 | Pay for hours worked | {usd(acct['620000'])} |", f"| 623000 | Paid days off | {usd(acct['623000'])} |",
            f"| 621000 | Payroll taxes and required insurance | {usd(acct['621000'])} |", f"| 622000 | Health insurance | {usd(acct['622000'])} |",
            f"| | **All that people cost** | **{usd(total)}** |", f"| 221000 | Still owed on December 31 | {usd(-acct['221000'])} |", "",
            "**The $35.** Derald decided that $35 is the full cost of an hour, not the pay. Boats are still charged $35 for each hour, so their",
            f"cost did not move. The builders' normal pay averages ${rate:.2f} an hour, near the $25.69 the books plan worked out.", "",
            "## A pay slip", "", "Shown with the permission of a made-up person:", "", "```", slip_text(conn, "P09", f"{year}-07A"), "```", "",
            "## Who may see what", "", "| | You, about yourself | Your boss | Controller, general manager | Everyone here |", "|---|---|---|---|---|",
            "| Name, job, plant, skills | yes | yes | yes | yes |", "| Who built a boat | yes | yes | yes | yes |",
            "| Your time card | yes | yes | yes | no |", "| Your rate, tax choices and pay slip | yes | **no** | yes | no |", "",
            "That is why pay sits in its own tables, `PAYRATES` and `PAYLINES`, apart from `PEOPLE`. Three things to talk about in class:", "",
            f"- **A total can give someone away.** A total over fewer than {SMALL} people is close to a pay slip. The books charge pay to cost centers, and",
            f"  \"{lead[0]}\" has one person in it. So anyone who can read that line in the journal can read the general manager's pay.",
            "  Who should be allowed to open the books by cost center?",
            "- **Privacy is not a gag.** In Oregon an employer [may not punish people for asking about or sharing pay](https://oregon.public.law/statutes/ors_659A.355).",
            "  The exception is for people who see others' pay through their job. The controller may not pass it on.",
            "- **A rule is not a lock.** The viewer asks who you are and refuses others, but anyone who can open the file can read the table.", "",
            "There are no Social Security numbers, bank numbers, birth dates or addresses. Data you do not keep cannot leak.", "",
            "## The rates", "", "| Rule | Who pays | Rate | Stops at, a year | For | Source |", "|---|---|---|---:|---|---|"]
    unit = {"PAY": "{:g}% of pay", "HOUR": "${:g} an hour", "MONTH": "${:g} a month", "TABLE": "by formula"}
    cover = {"ALL": "Everyone", "ALLYEAR": "People who stay all year", "FLOOR": "Shop floor", "OFFICE": "Office", "PORTLAND": "Portland"}
    for name, payer, by, r, ceiling, who, _account, source in pp.RULES.values():
        out.append(f"| {name} | {'The person' if payer == 'PERSON' else 'The company'} | {unit[by].format(r)} | "
                   f"{f'{ceiling:,}' if ceiling else '-'} | {cover[who]} | {source} |")
    out += ["", "- The company is treated as a new employer for Oregon unemployment tax. Its real rate would follow its own record.",
            "- With fewer than 25 people, it does [not owe the employer's part of Paid Leave Oregon](https://paidleave.oregon.gov/employers/small-employers.html), 0.4% of pay. What would the 25th person cost?",
            "- Extra hours stop at 54 a week. Oregon's limit in a factory is [55 without written consent](https://www.oregon.gov/boli/employers/Pages/overtime-manufacturing-and-canneries.aspx).",
            "- Sick time follows [Oregon's 40 hours a year](https://www.oregon.gov/boli/workers/pages/sick-time.aspx).", "",
            "## Simplified, or left out", "",
            "- Every extra hour pays time and a half. The law counts by the week and the day; this is a little more generous.",
            "- All taxes are paid over once a month. In real life each has its own calendar and form.",
            "- No W-2 or quarterly reports, retirement plan, pay for unused vacation, or employee share of health insurance.",
            "- Everyone lives in Oregon. Local income taxes in Portland are left out.",
            "- Each step has one person. A real crew often shares a weld or a fitting.",
            "- Steps are reported on a run's last day, so pay lands on an Erg in the pay run when the step was reported.",
            "- Not here yet: hiring, reviews, injuries, and the four people who come with the jet sled and the wooden boats.", "",
            "## Who made this", "",
            "- **Derald** asked for it, and decided that $35 is the full cost of an hour. The Erg is Derald's idea.",
            "- **Claude, an AI model made by Anthropic** (`member.ai.claude`), looked up the rates and rules, invented the people, chose the",
            "  estimates, and wrote the scripts and this page. SAP's names for these tables come from Claude's general knowledge, unchecked.",
            "- **Claude, in the thread that built the books,** worked out the $25.69 and proposed the account numbers.",
            "- **The official sources** are named beside each rate. Claude read them through a web tool in which an AI model summarizes each page,",
            "  so a person should compare the rates with the originals. The federal table was read from",
            "  [a copy of Publication 15-T](https://trs.ky.gov/wp-content/uploads/2020/03/2025-Publication-15-T.pdf) on a Kentucky state site, not at irs.gov.",
            "- No other AI's information was used on this page.", "",
            "## Read it yourself", "", "    python -I scripts/orf_payslip.py slip P09 2025-07A --as P09",
            "    python -I scripts/orf_payslip.py slip P09 2025-07A --as P07      (their boss: refused)",
            "    python -I scripts/orf_payslip.py crew 000001000100", "",
            "What each table is called in SAP: `SAP_NAMES.md`.", ""]
    return "\n".join(out)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--db", type=Path, default=DB)
    sub = ap.add_subparsers(dest="what", required=True)
    one = sub.add_parser("slip")
    one.add_argument("person")
    one.add_argument("payrun")
    one.add_argument("--as", dest="asker", required=True)
    sub.add_parser("crew").add_argument("run")
    sub.add_parser("page")
    sub.add_parser("check")
    a = ap.parse_args()
    conn = connect(a.db)
    if a.what == "slip":
        print(slip(conn, a.person, a.payrun, a.asker))
    elif a.what == "crew":
        print(crew(conn, a.run))
    elif a.what == "page":
        OUT.write_text(page(conn), encoding="utf-8", newline="\n")
        print(f"wrote {OUT.name}")
    else:
        results = checks(conn, pp)
        for name, off in results:
            print(f"{'FAIL' if off else 'PASS'}  {name}  ({off})")
        bad = sum(off != 0 for _n, off in results)
        print(f"{len(results) - bad}/{len(results)} checks pass")
        stale = a.db == DB and (not OUT.exists() or OUT.read_text(encoding="utf-8") != page(conn))
        if stale:
            print("PEOPLE.md is out of date: run orf_payslip.py page")
        return 1 if bad or stale else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
