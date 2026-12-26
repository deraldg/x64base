#!/usr/bin/env python3
"""Draw the sales catalog's pictures into catalog/images. Each one is a model in catalog/draw, not a photo.

    python orf_pictures.py                      draw all of them (needs numpy and Pillow)
    python orf_pictures.py --only fish-box      draw one or more, while working on them; draw all of them before committing
    python -I orf_pictures.py --check           say if a picture is missing, changed by hand, or older than its model

--check needs nothing but Python. It compares hashes, not pixels: another processor or another numpy may round a
few pixels differently. catalog/images/pictures.provenance.json holds the hashes and the versions used.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import hashlib
import json
import sys
from pathlib import Path

CATALOG = Path(__file__).resolve().parents[1] / "catalog"
IMAGES = CATALOG / "images"
KIT = CATALOG.parents[1] / "company_kit" / "pictures"
RECORD = IMAGES / "pictures.provenance.json"


def source_hash():
    """One hash of everything in catalog/draw and the kit's renderer, the same whichever line endings the clone uses."""
    h = hashlib.sha256()
    for folder in (CATALOG / "draw", KIT):
        for p in sorted(folder.glob("*.py")):
            h.update(p.name.encode() + b"\0" + p.read_bytes().replace(b"\r\n", b"\n") + b"\0")
    return h.hexdigest()


def file_hash(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def draw_one(name):
    sys.path.insert(0, str(CATALOG))
    from draw.pictures import draw
    draw(name).save(IMAGES / f"{name}.jpg", quality=88, subsampling=0, optimize=True)
    return name


def check():
    if not RECORD.exists():
        return ["no pictures yet: run orf_pictures.py"]
    record = json.loads(RECORD.read_text(encoding="utf-8"))
    wrong = [] if record["source_sha256"] == source_hash() else ["catalog/draw or company_kit/pictures changed after the pictures were drawn"]
    for name, sha in record["pictures"].items():
        p = IMAGES / name
        if not p.exists():
            wrong.append(f"{name} is missing")
        elif file_hash(p) != sha:
            wrong.append(f"{name} is not the file that was drawn")
    wrong += [f"{p.name} was not drawn by this script" for p in IMAGES.glob("*.jpg") if p.name not in record["pictures"]]
    return wrong


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--only", nargs="+", metavar="NAME", default=[])
    ap.add_argument("--jobs", type=int, default=4, help="pictures drawn at once; each takes about 700 MB")
    a = ap.parse_args()
    if a.check:
        wrong = check()
        print("\n".join(wrong) or "catalog pictures: up to date")
        return 1 if wrong else 0
    try:
        import numpy
        import PIL
    except ImportError:
        print("Drawing needs numpy and Pillow: .venv312\\Scripts\\python.exe -m pip install numpy pillow")
        return 2
    sys.path.insert(0, str(CATALOG))
    from draw.pictures import PICTURES
    unknown = set(a.only) - set(PICTURES)
    if unknown:
        print("No such picture:", ", ".join(sorted(unknown)), "\nThere are:", ", ".join(PICTURES))
        return 2
    IMAGES.mkdir(exist_ok=True)
    with concurrent.futures.ProcessPoolExecutor(a.jobs) as pool:
        for name in pool.map(draw_one, a.only or PICTURES):
            print("drew", name, flush=True)
    # Drawing a few does not prove the rest still match their models, so only a full run records the new source.
    drawn_from = source_hash() if not a.only else json.loads(RECORD.read_text(encoding="utf-8"))["source_sha256"] if RECORD.exists() else ""
    RECORD.write_text(json.dumps({
        "schema_version": 1, "id": "orf.catalog.pictures", "derived_from": "catalog/draw/*.py and ../company_kit/pictures/*.py",
        "generator": "scripts/orf_pictures.py", "drawn_by": "Claude Opus 5.6 wrote the models and the renderer",
        "made_with": {"python": sys.version.split()[0], "numpy": numpy.__version__, "pillow": PIL.__version__},
        "source_sha256": drawn_from, "truth_status": "illustration; sizes other than length are estimates",
        "review_status": "review-needed",
        "pictures": {f"{n}.jpg": file_hash(IMAGES / f"{n}.jpg") for n in PICTURES if (IMAGES / f"{n}.jpg").exists()},
    }, indent=2) + "\n", encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
