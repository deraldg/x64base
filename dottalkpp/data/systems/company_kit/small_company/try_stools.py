#!/usr/bin/env python3
"""Does the kit work for a company that is not the boat company? Runs a year of the stool company, and every check the kit has.

    python -I try_stools.py                        five random years, in a temporary folder
    python -I try_stools.py --engine <dottalkpp>   one year of each in x64base too, in y2025 and batches2025 beside this file; Windows: --engine datarun

Then the same shop with a glue, an oil and a seat that spoil, so that the kit has to keep batches (KEEPS). In that year it plants
one mistake at a time, to see that each check on batches finds the one it is there for.

It also compares three lists of facts: the ones the kit asks for, the ones its README names, and the ones the stool company has.
"""
from __future__ import annotations

import argparse
import contextlib
import io
import re
import sqlite3
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
KIT, ROOT = HERE.parent, HERE.parents[4]
sys.path.insert(0, str(HERE))
import stool_company as co  # noqa: E402  (also puts the kit on the path)
import stool_people as people  # noqa: E402
from company_kit import batch_checks, books, checks, tables  # noqa: E402  (tables.py puts the bicycle scripts on the path)
from company_kit.generate import make_year  # noqa: E402

DB = Path("sqlite") / "s4style_erp.sqlite"
SEEDS = (1959, 1, 2, 3, 4)
PLAIN = {}, tables.for_company({}), books.Lines({})      # what spoils, the tables, the lines of the statements
SPOILS = {"RM-GLUE": 45, "RM-OIL": 30, co.SEAT: 40}, tables.with_batches(PLAIN[1]), books.Lines({}, batches=True)

# a mistake to plant in a year with batches, and the start of the check that must find it
A_USED = "(SELECT MIN(MOVE) FROM MOVES WHERE KIND = 'USED' AND BATCH IS NOT NULL)"
MISTAKES = [
    ("UPDATE MOVES SET BATCH = NULL WHERE KIND = 'USED' AND PART = 'RM-GLUE' AND MOVE = " + A_USED, "a move names its batch"),
    ("UPDATE MOVES SET BATCH = '0000000001' WHERE PART = 'RM-FOOT' AND KIND = 'USED'", "a move names its batch"),
    ("UPDATE BATCHES SET MADE = DATE(MADE, '+1 day'), USE_BY = DATE(USE_BY, '+1 day') WHERE BATCH = '0000000002'", "each batch came in once"),
    ("UPDATE BATCHES SET USE_BY = DATE(USE_BY, '+1 day') WHERE BATCH = '0000000001'", "each batch is good for"),
    ("UPDATE MOVES SET KIND = 'USED' WHERE KIND = 'THROWN'", "nothing is used, sent or trucked after"),
    ("UPDATE MOVES SET QTY = QTY * 1000 WHERE KIND = 'USED' AND MOVE = " + A_USED, "no batch gives more"),
    ("UPDATE MOVES SET BATCH = (SELECT MAX(b.BATCH) FROM BATCHES b WHERE b.PART = MOVES.PART AND b.MADE < MOVES.DAY) WHERE KIND = 'USED' AND BATCH IS NOT NULL", "the oldest batch"),
    ("DELETE FROM MOVES WHERE KIND = 'THROWN'", "no shelf keeps a batch past"),
    ("DELETE FROM MOVES WHERE KIND = 'THROWN'", "what was thrown out is a cost"),
]


def facts():
    """[(what must hold, how many names break it)]"""
    code = "\n".join(p.read_text(encoding="utf-8") for p in KIT.glob("*.py"))
    readme = (KIT / "README.md").read_text(encoding="utf-8").split("## What a company brings")[1]
    in_readme = set(re.findall(r"`(\w+)(?:\(\))?`", readme))
    out = []
    for word, facts_file in (("co", co), ("people", people)):
        asked = set(re.findall(rf"\b{word}\.([A-Za-z_]\w*)", code))
        for what, missing in ((f"the README names every fact the kit reads from {word}", asked - in_readme),
                              (f"the stool company has every fact the kit reads from {word}", {n for n in asked if not hasattr(facts_file, n)})):
            out.append((f"{what} {sorted(missing) or ''}".rstrip(), len(missing)))
    return out


def year(folder, seed, shop):
    """Make a year and ask it everything. shop: PLAIN or SPOILS. Returns (the answers, its rows)."""
    co.KEEPS, T, LINES = shop
    with contextlib.redirect_stdout(io.StringIO()):     # it prints how many rows each table has
        make_year(co, people, T, Path(__file__).name, ["--out", str(folder), "--seed", str(seed)])
    conn = sqlite3.connect(folder / DB)
    with contextlib.closing(books.Books(folder / DB, LINES)) as b:
        answers = checks.run(conn, co, people, T, LINES) + books.checks(b, co.LABOR_RATE)
    rows = {t: conn.execute(f'SELECT * FROM "{t}"').fetchall() for t in T}
    conn.close()
    return answers, rows


def in_x64base(engine, folder, shop):
    """Build the year's tables in x64base, then ask both for every table's size and sums, and every line of the statements."""
    import s4style_feeds
    import s4style_oracle
    out, (_spoils, T, LINES) = HERE / folder, shop
    year(out, SEEDS[0], shop)
    (out / ".gitignore").write_text("*\n", encoding="utf-8")       # git leaves the whole folder alone
    rel = out.relative_to(ROOT / "dottalkpp" / "data").as_posix()
    s4style_feeds.T, s4style_feeds.ORDER = T, list(T)
    sys.argv = ["feeds", "--root", str(out), "--rel", rel]
    s4style_feeds.main()
    (out / "proofs").mkdir(exist_ok=True)
    build = out / "scripts" / "build.dts"
    run = ["pwsh", "-NoProfile", "-File", str(ROOT / "datarun.ps1"), "-CommandLines", f"DOTSCRIPT {rel}/scripts/build.dts"] \
        if engine == "datarun" else [engine, "--script", str(build)]
    subprocess.run(run, cwd=ROOT if engine == "datarun" else ROOT / "dottalkpp" / "data", stdin=subprocess.DEVNULL, check=True,
                   stdout=(out / "proofs" / "build_transcript.txt").open("wb"), stderr=subprocess.STDOUT)
    pairs = []
    for i, (name, t) in enumerate(T.items(), 1):
        numbers = [c[0] for c in t["cols"] if c[1][0] in "NI"]
        pairs.append((f"T{i:02d} {name}", f"SELECT {', '.join(['COUNT(*)', *(f'SUM({c})' for c in numbers)])} FROM {name}"))
    for i, (name, (accounts, _sign)) in enumerate(LINES.ALL.items(), 1):
        pairs.append((f"B{i:02d} {name}", "SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE " + " OR ".join(f"ACCOUNT = '{a}'" for a in accounts)))
    s4style_oracle.BUNDLE, s4style_oracle.PAIRS = HERE, pairs
    sys.argv = ["oracle", "--sf", folder] + ([] if engine == "datarun" else ["--engine", engine])
    return s4style_oracle.main()


def missed(db):
    """Plant each mistake in a year that is right, then take it out again. [(what must hold, 1 if the check did not find it)]"""
    conn, out = sqlite3.connect(db), []
    for mistake, check in MISTAKES:
        changed = conn.execute(mistake).rowcount
        found = [name for name, n in batch_checks.checks(conn, co) if n and name.startswith(check)]
        conn.rollback()
        out.append((f"a planted mistake is found by: {check} ...", int(not (changed and found))))
    conn.close()
    return out


def try_seeds(tmp, title, shop):
    """Five random years. The first one is shown check by check."""
    bad, LINES = 0, shop[2]
    for seed in SEEDS:
        folder = tmp / title / str(seed)
        answers, rows = year(folder, seed, shop)
        print(f"{title}, random year {seed}:")
        if seed != SEEDS[0]:
            bad += checks.report([(f"all {len(answers)} checks {[q for q, n in answers if n] or ''}".rstrip(), sum(n != 0 for _q, n in answers))])
            continue
        bad += checks.report(answers)
        again = year(tmp / title / "again", seed, shop)[1]
        bad += checks.report([("the same seed makes the same rows", int(again != rows))])
        with contextlib.closing(books.Books(folder / DB, LINES)) as b:      # or Windows can't delete the folder
            print(f"INFO  sales {books.dollars(b.total(LINES.INCOME))}, profit {books.dollars(b.profit)}, stools sold {b.one('SELECT COUNT(*) FROM INVOICES')}")
            if shop is SPOILS:
                print(f"INFO  {len(rows['BATCHES'])} batches, thrown out {books.dollars(b.on('550000'))}")
        if shop is SPOILS:
            bad += checks.report(missed(folder / DB))
    return bad


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--engine", help="a dottalkpp program, or the word datarun for datarun.ps1")
    a = ap.parse_args()
    bad = checks.report(facts())
    with tempfile.TemporaryDirectory() as tmp:
        bad += try_seeds(Path(tmp), "nothing spoils", PLAIN) + try_seeds(Path(tmp), "some of it spoils", SPOILS)
    if a.engine:
        bad += in_x64base(a.engine, "y2025", PLAIN) + in_x64base(a.engine, "batches2025", SPOILS)
    print(f"stool company: {bad} failure(s)")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
