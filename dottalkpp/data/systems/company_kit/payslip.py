"""Pay slips, who may see them, and who did each step of a run. It only reads.

Saying who is asking teaches the rule; it is not a lock. Anyone who can open the file can read the tables. NOT TAX ADVICE.
"""
from __future__ import annotations

import sqlite3
from pathlib import Path

from .pay_checks import DID

TIME = {"WORK": "Hours worked", "EXTRA": "Extra hours, at time and a half", "HOLIDAY": "Holiday", "VACATION": "Vacation",
        "SICK": "Sick time"}


def connect(path, generate):
    """generate: the script that makes the file, for who has none yet."""
    if not Path(path).exists():
        raise SystemExit(f"STOP: no {path}. Run {generate} first.")
    return sqlite3.connect(Path(path).resolve().as_uri() + "?mode=ro", uri=True)


def usd(x):
    return f"{x:,.2f}"


def may_see_pay(conn, asker, person, sees_all):
    """Your own pay, or anyone's when running the payroll or the company is your job. A boss does not see it. sees_all: those jobs."""
    job = conn.execute("SELECT JOB FROM PEOPLE WHERE PERSON = ?", [asker]).fetchone()
    return bool(job) and (asker == person or job[0] in sees_all)


def slip(conn, person, payrun, asker, sees_all):
    if not may_see_pay(conn, asker, person, sees_all):
        jobs = " and ".join(f"the {job[0].lower()}{job[1:]}" for job in sorted(sees_all))
        raise SystemExit(f"STOP: a pay slip is for the person it belongs to, {jobs}.")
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
