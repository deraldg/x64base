"""The rows an app starts with: app/feed, which <company>_app_tables.dts loads. The launcher runs a company's app/tables/make.py for it, before it
builds the app's tables.

It runs the company's own generator into a temporary folder, writes the feeds, and checks them against the recorded year
(recorded/s4style_contract.json). PAYRATES and PAYLINES stay out: what a person is paid is nobody else's business. It takes seconds, and nothing at all
when the files in feed/ are already the recorded year. Each file is read to know that: a note that said so once outlived the files.
git ignores feed/.
"""
from __future__ import annotations

import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PRIVATE = ("PAYRATES", "PAYLINES")


def contract(folder: Path) -> dict:
    return json.loads((folder / "s4style_contract.json").read_text(encoding="utf-8"))


def not_the_year(feed: Path, recorded: dict) -> list[str]:
    """The tables whose rows in feed/ are not those of the recorded year: gone, changed, or not meant to be there."""
    want = {name: t["feed_sha256"] for name, t in recorded["tables"].items() if name not in PRIVATE}
    have = {f.stem: hashlib.sha256(f.read_bytes()).hexdigest() for f in feed.glob("*.psv")}
    return sorted(name for name in want.keys() | have.keys() if want.get(name) != have.get(name))


def main(company, generator, feeds) -> int:
    """company: its folder. generator and feeds: the names of its two scripts, in scripts/."""
    FEED = company / "app" / "feed"
    recorded = contract(company / "recorded")
    if not not_the_year(FEED, recorded):
        print("The year is already in " + str(FEED))
        return 0
    with tempfile.TemporaryDirectory() as folder:
        year = Path(folder) / "year"
        for script, args in ((generator, ["--out", str(year)]), (feeds, ["--root", str(year), "--rel", "year"])):
            run = subprocess.run([sys.executable, "-I", str(company / "scripts" / script), *args], capture_output=True, text=True, encoding="utf-8", errors="replace")
            if run.returncode:
                print(f"STOP: {script} failed\n{run.stdout}{run.stderr}")
                return 1
        if contract(year)["feeds_sha256"] != recorded["feeds_sha256"]:
            print("STOP: the rows differ from the recorded year. If the generator changed on purpose, record the year.")
            return 1
        FEED.mkdir(exist_ok=True)
        for old in FEED.glob("*.psv"):
            old.unlink()
        for feed in sorted((year / "feed").glob("*.psv")):
            if feed.stem not in PRIVATE:
                shutil.copyfile(feed, FEED / feed.name)
        (FEED / "digest.txt").unlink(missing_ok=True)  # the old note
    if wrong := not_the_year(FEED, recorded):
        print(f"STOP: {FEED} does not hold the year just made. Wrong: {', '.join(wrong)}")
        return 1
    print(f"{len(list(FEED.glob('*.psv')))} tables of rows in {FEED}")
    return 0
