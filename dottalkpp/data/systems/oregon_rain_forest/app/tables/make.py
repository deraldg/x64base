#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: the rows the boat company's app starts with: the generated year, without what people are paid
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: python -I make.py
"""Make app/feed, the rows orf_app_tables.dts loads. The launcher runs this before it builds the app's tables.

It runs the company's own generator into a temporary folder, writes the feeds, and checks them against the recorded
year (recorded/s4style_contract.json). PAYRATES and PAYLINES stay out: what a person is paid is nobody else's business.
About 5 seconds, and nothing at all when feed/ already holds the recorded year. git ignores feed/.
"""
from __future__ import annotations

import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ORF = Path(__file__).resolve().parents[2]
FEED = ORF / "app" / "feed"
PRIVATE = ("PAYRATES", "PAYLINES")


def digest(folder: Path) -> str:
    return json.loads((folder / "s4style_contract.json").read_text(encoding="utf-8"))["feeds_sha256"]


def main() -> int:
    want, mark = digest(ORF / "recorded"), FEED / "digest.txt"
    if mark.is_file() and mark.read_text(encoding="utf-8").strip() == want:
        print("The year is already in " + str(FEED))
        return 0
    with tempfile.TemporaryDirectory() as folder:
        year = Path(folder) / "year"
        for script, args in (("generate_orf.py", ["--out", str(year)]), ("orf_feeds.py", ["--root", str(year), "--rel", "year"])):
            run = subprocess.run([sys.executable, "-I", str(ORF / "scripts" / script), *args], capture_output=True, text=True, encoding="utf-8", errors="replace")
            if run.returncode:
                print(f"STOP: {script} failed\n{run.stdout}{run.stderr}")
                return 1
        made = digest(year)
        if made != want:
            print("STOP: the rows differ from the recorded year. If the generator changed on purpose, record the year (run_orf.ps1 -Record).")
            return 1
        FEED.mkdir(exist_ok=True)
        for old in FEED.glob("*.psv"):
            old.unlink()
        for feed in sorted((year / "feed").glob("*.psv")):
            if feed.stem not in PRIVATE:
                shutil.copyfile(feed, FEED / feed.name)
        mark.write_text(made + "\n", encoding="utf-8")
    print(f"{len(list(FEED.glob('*.psv')))} tables of rows in {FEED}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
