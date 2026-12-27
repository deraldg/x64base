#!/usr/bin/env python3
"""Long Tom Creamery's screens, live: what is done in the app shows on the page a few seconds later.

    python -I ltc_live.py               starts the page and opens it: http://127.0.0.1:3040
    add --engine <dottalkpp> to name the program that reads the tables; without it, the one datarun.ps1 put in dottalkpp/bin
    add --port <number> for another address, --no-browser to open nothing, --data <folder> for another data copy

It reads the app's own copy of the x64base tables (app/data), so start the app once first. The app may be open or closed. Nothing is written.
Only this computer can open the page. How it works: company_kit/live.py. The saved page of the year 2025 is ltc_screens.py's.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ltc_screens import BUNDLE, SCREENS, T, kit, year_data  # noqa: E402  (also puts the kit on the path)
from company_kit import live  # noqa: E402


def read(source):
    return kit.script("LTC", year_data(source), "the x64base tables of the app", "ltc_live.py", lines=False)


if __name__ == "__main__":
    sys.exit(live.main(__doc__, BUNDLE / "app", T, SCREENS, read, 3040, r".\house_app.run.ps1 creamery"))
