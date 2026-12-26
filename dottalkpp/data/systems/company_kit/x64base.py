"""A year in x64base: build its tables there, then ask x64base and SQLite the same questions. The answers must match.

It uses the bicycle company's feed and question programs (s4style_feeds.py, s4style_oracle.py), so there is one way to do this.
"""
from __future__ import annotations

import subprocess
import sys
from pathlib import Path

from . import tables  # noqa: F401  (puts the bicycle scripts on the path)
import s4style_feeds
import s4style_oracle

ROOT = Path(__file__).resolve().parents[4]
DATA = ROOT / "dottalkpp" / "data"
DATARUN = "datarun"      # the word for datarun.ps1, which stages the newest build on Windows


def run(engine, script, said):
    """Run one script of ours in x64base, keep what it printed in the file said, and return its lines."""
    how = ["pwsh", "-NoProfile", "-File", str(ROOT / "datarun.ps1"), "-CommandLines", f"DOTSCRIPT {script.relative_to(DATA).as_posix()}"] \
        if engine == DATARUN else [engine, "--script", str(script)]
    with said.open("wb") as out:
        subprocess.run(how, cwd=ROOT if engine == DATARUN else DATA, stdin=subprocess.DEVNULL, check=True, stdout=out, stderr=subprocess.STDOUT)
    return said.read_text(encoding="utf-8", errors="replace").splitlines()


def build(engine, year, T):
    """Load a year's SQLite rows into x64base tables in the same folder. engine: a dottalkpp program, or DATARUN."""
    rel = year.relative_to(DATA).as_posix()
    s4style_feeds.T, s4style_feeds.ORDER = T, list(T)
    sys.argv = ["feeds", "--root", str(year), "--rel", rel]
    s4style_feeds.main()
    (year / "proofs").mkdir(exist_ok=True)
    run(engine, year / "scripts" / "build.dts", year / "proofs" / "build_transcript.txt")


def every_table(T):
    """How many rows each table has, and the sum of each of its numbers."""
    out = []
    for i, (name, t) in enumerate(T.items(), 1):
        numbers = [c[0] for c in t["cols"] if c[1][0] in "NI"]
        out.append((f"T{i:02d} {name}", f"SELECT {', '.join(['COUNT(*)', *(f'SUM({c})' for c in numbers)])} FROM {name}"))
    return out


def every_line(LINES):
    """Every line of the statements."""
    return [(f"B{i:02d} {name}", "SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE " + " OR ".join(f"ACCOUNT = '{a}'" for a in accounts))
            for i, (name, (accounts, _sign)) in enumerate(LINES.ALL.items(), 1)]


def ask(engine, year, questions):
    """Ask both [(name, SQL)]. 0 when every answer matches. The report is proofs/oracle_report.txt in the year's folder."""
    s4style_oracle.BUNDLE, s4style_oracle.PAIRS = year.parent, questions
    sys.argv = ["oracle", "--sf", year.name] + ([] if engine == DATARUN else ["--engine", engine])
    return s4style_oracle.main()
