#!/usr/bin/env python3
"""Long Tom Creamery's year -> x64base feeds, schemas and contract. The app's app/tables/make.py runs it.

    python -I ltc_feeds.py --root <folder with the year> --rel <its name for the engine>

Runs the bicycle version's feed script (s4style_feeds.py) on this company's table set.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ltc_schema import T  # noqa: E402  (also puts the kit and the bicycle scripts on the path)
import s4style_feeds  # noqa: E402

if __name__ == "__main__":
    s4style_feeds.T, s4style_feeds.ORDER = T, list(T)
    raise SystemExit(s4style_feeds.main())
