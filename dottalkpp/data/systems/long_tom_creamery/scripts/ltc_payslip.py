#!/usr/bin/env python3
"""Long Tom Creamery's people and pay, read from the year's tables. It only reads.

    python -I ltc_payslip.py slip P10 2025-07A --as P10     one pay slip, for someone who may see it
    python -I ltc_payslip.py crew 000001000100              who did each step of a vat
    python -I ltc_payslip.py page                           write PEOPLE.md
    python -I ltc_payslip.py check                          run the checks, and say if PEOPLE.md is out of date
    add --db <path>/s4style_erp.sqlite to read another year

--as says who is asking. It teaches the rule; it is not a lock. Everyone here is made up. The tax rates are the real ones for 2025, simplified. NOT TAX ADVICE.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ltc_company as co  # noqa: E402
import ltc_people as pp  # noqa: E402  (also puts the kit on the path)
from company_kit import checks, pay_checks  # noqa: E402
from company_kit.payslip import connect, crew, slip, slip_text  # noqa: E402

BUNDLE = Path(__file__).resolve().parents[1]
OUT, DB = BUNDLE / "PEOPLE.md", BUNDLE / "y2025" / "sqlite" / "s4style_erp.sqlite"
SEES_ALL_PAY = ("General manager", "Bookkeeper")        # by job, so the rule outlives the person
SHOWN = "P10"


def page(conn):
    def one(sql, *args):
        return conn.execute(sql, args).fetchone()[0] or 0
    year = one("SELECT value FROM s4style_meta WHERE key = 'year'")
    pay = one("SELECT SUM(AMOUNT) FROM PAYLINES WHERE HOURS IS NOT NULL")
    held = one("SELECT SUM(AMOUNT) FROM PAYLINES JOIN PAYRULES ON RULE = KIND WHERE PAID_BY = 'PERSON'")
    ontop = one("SELECT SUM(AMOUNT) FROM PAYLINES JOIN PAYRULES ON RULE = KIND WHERE PAID_BY = 'COMPANY'")
    out = [f"# {co.COMPANY}: people and pay, {year}", "",
           "Written by `scripts/ltc_payslip.py page`; do not edit by hand. The company and **everyone in it are made up**, and none is based on a real person.",
           "Rates of pay are guesses held against published wages for Eugene. The tax rates are the real ones for 2025, simplified. **This is not tax advice.**",
           "Not affiliated with or endorsed by SAP SE, or by any real creamery.", "",
           "## What the year says", "",
           f"- **{len(pp.PEOPLE)} people work here, and cost ${pay + ontop:,.0f}.** ${pay:,.0f} of it is their pay. The rest is taxes and insurance the company pays on top.",
           f"- **They took home ${pay - held:,.0f}**, {100 * (pay - held) / pay:.0f} cents of each dollar of pay. The rest was held back for their own taxes.",
           f"- **Extra hours: {one('SELECT SUM(HOURS) FROM TIMECARDS WHERE KIND = ?', 'EXTRA'):,.0f}.** Sick days: {one('SELECT SUM(HOURS) / 8 FROM TIMECARDS WHERE KIND = ?', 'SICK'):,.0f}.", "",
           "## Who works here", "", "| | Name | Job | Reports to | Trained for |", "|---|---|---|---|---|"]
    out += [f"| {p} | {name} | {job} | {pp.PEOPLE[boss][1] if boss else '-'} | {', '.join(skills) or '-'} |"
            for p, (name, job, _team, _plant, _cc, boss, _first, _last, skills) in pp.PEOPLE.items()]
    out += ["", "The table shows no pay. That is on purpose: pay is in its own tables, `PAYRATES` and `PAYLINES`, and a slip is for the person it belongs to, the bookkeeper and the",
            "general manager. A boss does not see it. Nobody checks a vat they made.", "",
            "## From an hour to the books", "",
            "1. A step of a vat is done. `RUN_STEPS` has the minutes, and `RUN_CREW` says who did it.",
            "2. Each day has a time card (`TIMECARDS`): work, extra hours, holiday, vacation or sick time.",
            "3. Twice a month a pay run (`PAYRUNS`) turns cards and rates into pay slips (`PAYLINES`), and into one entry in the books.",
            "4. Taxes and insurance are owed until the 15th of the next month.", "",
            "## A pay slip", "", "Shown with the permission of a made-up person:", "", "```", slip_text(conn, SHOWN, f"{year}-07A"), "```", "",
            "Where each tax rate comes from: `PAYRULES.SOURCE`. The rates are the same as Oregon Rain Forest's, whose `PEOPLE.md` explains them.", "",
            "People, pages and wording: Claude (Anthropic).", ""]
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
    conn = connect(a.db, "generate_ltc.py")
    if a.what == "slip":
        print(slip(conn, a.person, a.payrun, a.asker, SEES_ALL_PAY))
    elif a.what == "crew":
        print(crew(conn, a.run))
    elif a.what == "page":
        OUT.write_text(page(conn), encoding="utf-8", newline="\n")
        print(f"wrote {OUT.name}")
    else:
        bad = checks.report(pay_checks.checks(conn, pp))
        stale = a.db == DB and (not OUT.exists() or OUT.read_text(encoding="utf-8") != page(conn))
        if stale:
            print("PEOPLE.md is out of date: run ltc_payslip.py page")
        return 1 if bad or stale else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
