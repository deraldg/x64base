#!/usr/bin/env python3
"""Oregon Rain Forest year -> x64base feeds, schemas, contract and build/open scripts.

    python -I orf_feeds.py --root <data root>/systems/oregon_rain_forest/y2025 --rel systems/oregon_rain_forest/y2025

Runs the bicycle version's feed script (s4style_feeds.py) on this company's table set.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from orf_schema import ORDER, T  # noqa: E402  (also puts the bicycle scripts on the path)
import s4style_feeds  # noqa: E402

if __name__ == "__main__":
    s4style_feeds.T, s4style_feeds.ORDER = T, ORDER
    raise SystemExit(s4style_feeds.main())
