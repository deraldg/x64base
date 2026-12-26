"""The pictures of a company's catalog: draw them, and tell if a picture is missing, changed by hand, or older than its model.

A company has catalog/draw/pictures.py with PICTURES (names) and draw(name), and catalog/images for the results. Checking needs nothing but Python.
It compares hashes, not pixels: another processor or another numpy may round a few pixels differently. images/pictures.provenance.json holds the hashes
and the versions used.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import hashlib
import json
import sys
from pathlib import Path

RENDERER = Path(__file__).resolve().parent / "pictures"


def file_hash(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def draw_one(catalog, name):
    sys.path[:0] = [str(catalog), str(RENDERER.parents[1])]
    from draw.pictures import draw
    draw(name).save(Path(catalog) / "images" / f"{name}.jpg", quality=88, subsampling=0, optimize=True)
    return name


class Pictures:
    def __init__(self, catalog, name, script, truth, also=()):
        """name: the record's id. script: what the reader runs. truth: what the pictures do and do not show. also: other files a picture is made from."""
        self.catalog, self.images = Path(catalog), Path(catalog) / "images"
        self.name, self.script, self.truth, self.also = name, script, truth, also
        self.record = self.images / "pictures.provenance.json"

    def source_hash(self):
        """One hash of everything in catalog/draw and the kit's renderer, the same whichever line endings the clone uses."""
        h = hashlib.sha256()
        for folder in (self.catalog / "draw", RENDERER):
            for p in sorted(folder.glob("*.py")):
                h.update(p.name.encode() + b"\0" + p.read_bytes().replace(b"\r\n", b"\n") + b"\0")
        for p in self.also:
            h.update(Path(p).name.encode() + b"\0" + Path(p).read_bytes() + b"\0")
        return h.hexdigest()

    def check(self):
        """What is wrong, in words. Nothing when all is well."""
        if not self.record.exists():
            return [f"no pictures yet: run {Path(self.script).name}"]
        record = json.loads(self.record.read_text(encoding="utf-8"))
        wrong = [] if record["source_sha256"] == self.source_hash() else ["catalog/draw or company_kit/pictures changed after the pictures were drawn"]
        for name, sha in record["pictures"].items():
            p = self.images / name
            if not p.exists():
                wrong.append(f"{name} is missing")
            elif file_hash(p) != sha:
                wrong.append(f"{name} is not the file that was drawn")
        return wrong + [f"{p.name} was not drawn by this script" for p in self.images.glob("*.jpg") if p.name not in record["pictures"]]

    def main(self, about):
        ap = argparse.ArgumentParser(description=about, formatter_class=argparse.RawDescriptionHelpFormatter)
        ap.add_argument("--check", action="store_true")
        ap.add_argument("--only", nargs="+", metavar="NAME", default=[])
        ap.add_argument("--jobs", type=int, default=4, help="pictures drawn at once; each takes about 700 MB")
        a = ap.parse_args()
        if a.check:
            wrong = self.check()
            print("\n".join(wrong) or "catalog pictures: up to date")
            return 1 if wrong else 0
        try:
            import numpy
            import PIL
        except ImportError:
            print("Drawing needs numpy and Pillow: .venv312\\Scripts\\python.exe -m pip install numpy pillow")
            return 2
        sys.path.insert(0, str(self.catalog))
        from draw.pictures import PICTURES
        unknown = set(a.only) - set(PICTURES)
        if unknown:
            print("No such picture:", ", ".join(sorted(unknown)), "\nThere are:", ", ".join(PICTURES))
            return 2
        self.images.mkdir(exist_ok=True)
        with concurrent.futures.ProcessPoolExecutor(a.jobs) as pool:
            for name in pool.map(draw_one, [str(self.catalog)] * len(a.only or PICTURES), a.only or PICTURES):
                print("drew", name, flush=True)
        # Drawing a few does not prove the rest still match their models, so only a full run records the new source.
        drawn_from = self.source_hash() if not a.only else json.loads(self.record.read_text(encoding="utf-8"))["source_sha256"] if self.record.exists() else ""
        self.record.write_text(json.dumps({
            "schema_version": 1, "id": self.name, "derived_from": "catalog/draw/*.py and ../company_kit/pictures/*.py",
            "generator": self.script, "drawn_by": "Claude Opus 5.6 wrote the models and the renderer",
            "made_with": {"python": sys.version.split()[0], "numpy": numpy.__version__, "pillow": PIL.__version__},
            "source_sha256": drawn_from, "truth_status": self.truth,
            "review_status": "review-needed",
            "pictures": {f"{n}.jpg": file_hash(self.images / f"{n}.jpg") for n in PICTURES if (self.images / f"{n}.jpg").exists()},
        }, indent=2) + "\n", encoding="utf-8", newline="\n")
        return 0
