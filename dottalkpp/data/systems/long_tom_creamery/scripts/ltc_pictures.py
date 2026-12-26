#!/usr/bin/env python3
"""Draw the sales catalog's pictures into catalog/images. Each one is a model in catalog/draw, not a photo.

    python ltc_pictures.py                      draw all of them (needs numpy and Pillow)
    python ltc_pictures.py --only plain         draw one or more, while working on them; draw all of them before committing
    python -I ltc_pictures.py --check           say if a picture is missing, changed by hand, or older than its model

--check needs nothing but Python. The renderer and the check are the company kit's (picture_files.py).
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit.picture_files import Pictures  # noqa: E402

CATALOG = Path(__file__).resolve().parents[1] / "catalog"
PICTURES = Pictures(CATALOG, "ltc.catalog.pictures", "scripts/ltc_pictures.py", "illustration; the packages, their labels and their sizes are made up",
                    also=sorted((CATALOG / "fonts").glob("*.ttf")))

if __name__ == "__main__":
    sys.exit(PICTURES.main(__doc__))
