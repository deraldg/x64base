#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: datasets
# layer: tool
# owns: one download zip per generated schema family the engine release does not carry
# project: project.x64base.runtime
# lane: AIF-033 (DQ-0042)
# owner: member.derald
# status: review-needed
"""pack_datasets.py -- zip the generated schema bundles for a dataset release (DQ-0042).

The engine release zip carries every TRACKED file under dottalkpp/data (pro-md
-> config/package/development.manifest). The generated bundles (pseudo-SAP,
TPC-H/DS/C-derived) are untracked, so they ship as separate downloads. What
goes in each zip is declared once, in labtalk/registries/test_schemas.yaml, as
a `download:` block on the schema's row (root, include and exclude globs
relative to the bundle root, the regenerate command). The schema's own
licence and credit text from that row go into the zip's DATASET_NOTICE.txt,
so the terms travel with every copy. LMDB environments are left out on
purpose: they are most of the bytes and BUILDLMDB rebuilds them.

    python tools/datasets/pack_datasets.py --data-root dottalkpp/data --list
    python tools/datasets/pack_datasets.py --data-root dottalkpp/data --out <dir> [--only <id>...]

--list prints, per family, the file count and raw bytes that would be packed
(nothing written). Without it, writes <out>/x64base-dataset-<slug>-<stamp>.zip
and a .sha256 beside it, and prints each zip's size. Nothing is uploaded.
"""
from __future__ import annotations

import argparse
import datetime as dt
import fnmatch
import hashlib
import sys
import zipfile
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[2]
REGISTRY = ROOT / "labtalk" / "registries" / "test_schemas.yaml"
ALWAYS_EXCLUDE = ("**/__pycache__/**", "**/*.pyc", "**/.lock", "**/*.lock")
NOTICE = "DATASET_NOTICE.txt"


def pacific_stamp() -> str:
    """House dates are Pacific (the owner's), never UTC."""
    try:
        from zoneinfo import ZoneInfo
        return dt.datetime.now(ZoneInfo("America/Los_Angeles")).strftime("%Y%m%d")
    except Exception:  # no tz database (bare Windows python): fall back to local time
        return dt.date.today().strftime("%Y%m%d")


def slug(sid: str) -> str:
    return sid.split(".", 1)[-1].replace("_", "-")


def _match(rel: str, pats) -> bool:
    # fnmatch's * already crosses '/', so "dir/**" covers every depth; a bare
    # "**/x" must also match "x" at the root.
    for p in pats:
        if fnmatch.fnmatchcase(rel, p) or (p.startswith("**/") and fnmatch.fnmatchcase(rel, p[3:])):
            return True
    return False


def select(root: Path, include, exclude) -> list[Path]:
    """Files under ROOT whose root-relative path matches an include and no exclude."""
    out = []
    for p in sorted(root.rglob("*")):
        if not p.is_file():
            continue
        rel = p.relative_to(root).as_posix()
        if _match(rel, include) and not _match(rel, list(exclude) + list(ALWAYS_EXCLUDE)):
            out.append(p)
    return out


def families(only=None) -> list[dict]:
    reg = yaml.safe_load(REGISTRY.read_text(encoding="utf-8"))
    fams = [s for s in reg["schemas"] if s.get("download")]
    if only:
        unknown = set(only) - {s["id"] for s in fams}
        if unknown:
            raise SystemExit(f"pack-datasets: no download block for {sorted(unknown)}")
        fams = [s for s in fams if s["id"] in only]
    for s in fams:
        d = s["download"]
        for key in ("root", "include", "regenerate"):
            if not d.get(key):
                raise SystemExit(f"pack-datasets: {s['id']} download block has no {key}")
        if not s.get("licence"):
            raise SystemExit(f"pack-datasets: {s['id']} has no licence text; refusing to pack it")
    return fams


def notice(s: dict, files: list[Path], root: Path, stamp: str) -> str:
    d = s["download"]
    lines = [
        f"{s['name']} -- x64base dataset download ({s['id']})",
        "",
        f"Purpose: {s.get('purpose', '')}",
        f"Licence: {s['licence']}",
    ]
    if s.get("credit"):
        lines.append(f"Credit and terms: {s['credit']}")
    lines += [
        "",
        f"Unzip into dottalkpp/data/{d['root']} of an x64base install (the paths inside are relative to it).",
        "LMDB index environments are not included: run BUILDLMDB, or the regenerate command, to rebuild them.",
        f"Regenerate from scratch: {d['regenerate']}",
        "",
        f"Packed {stamp} by tools/datasets/pack_datasets.py from dottalkpp/data/{d['root']}: "
        f"{len(files)} files, {sum(p.stat().st_size for p in files):,} bytes before compression.",
        "Not affiliated with or endorsed by any trademark holder named above.",
        "",
    ]
    return "\n".join(lines)


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def pack(s: dict, data: Path, out: Path, stamp: str) -> tuple[Path, int, int]:
    d = s["download"]
    root = data / d["root"]
    files = select(root, d["include"], d.get("exclude") or [])
    if not files:
        raise SystemExit(f"pack-datasets: {s['id']}: nothing to pack under {root}")
    out.mkdir(parents=True, exist_ok=True)
    zpath = out / f"x64base-dataset-{slug(s['id'])}-{stamp}.zip"
    tmp = zpath.with_suffix(".zip.partial")
    with zipfile.ZipFile(tmp, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        z.writestr(NOTICE, notice(s, files, root, stamp))
        for p in files:
            z.write(p, p.relative_to(root).as_posix())
    tmp.replace(zpath)
    (out / (zpath.name + ".sha256")).write_text(f"{sha256(zpath)}  {zpath.name}\n", encoding="ascii")
    return zpath, len(files), sum(p.stat().st_size for p in files)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--data-root", required=True, type=Path, help="dottalkpp/data of a checkout that has the bundles")
    ap.add_argument("--out", type=Path, help="folder for the zips (required unless --list)")
    ap.add_argument("--only", nargs="*", help="schema ids to pack (default: every one with a download block)")
    ap.add_argument("--list", action="store_true", help="print what would be packed; write nothing")
    ap.add_argument("--stamp", default=pacific_stamp(), help="date stamp in the zip names (default: today, Pacific)")
    a = ap.parse_args(argv)
    if not a.list and not a.out:
        ap.error("--out is required unless --list")
    for s in families(a.only):
        root = a.data_root / s["download"]["root"]
        if not root.is_dir():
            print(f"  {s['id']:24} MISSING {root}")
            continue
        if a.list:
            files = select(root, s["download"]["include"], s["download"].get("exclude") or [])
            print(f"  {s['id']:24} {len(files):5} files {sum(p.stat().st_size for p in files):>14,} bytes")
            continue
        z, n, raw = pack(s, a.data_root, a.out, a.stamp)
        print(f"  {s['id']:24} {n:5} files {raw:>14,} bytes -> {z.name} {z.stat().st_size:>14,} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
