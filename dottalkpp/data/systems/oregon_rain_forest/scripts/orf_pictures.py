#!/usr/bin/env python3
"""Draw the sales catalog's pictures into catalog/images. Each one is a model in catalog/draw, not a photo.

    python orf_pictures.py                      draw all of them (needs numpy and Pillow)
    python orf_pictures.py --only fish-box      draw one or more, while working on them; draw all of them before committing
    python -I orf_pictures.py --check           say if a picture is missing, changed by hand, or older than its model

--check needs nothing but Python. It compares hashes, not pixels: another processor or another numpy may round a
few pixels differently. catalog/images/pictures.provenance.json holds the hashes and the versions used.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit.picture_files import Pictures  # noqa: E402

CATALOG = Path(__file__).resolve().parents[1] / "catalog"
PICTURES = Pictures(CATALOG, "orf.catalog.pictures", "scripts/orf_pictures.py", "illustration; sizes other than length are estimates")

if __name__ == "__main__":
    sys.exit(PICTURES.main(__doc__))
