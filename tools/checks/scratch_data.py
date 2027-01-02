#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: checks
# layer: tool
# owns: scratch data folders for tests and timings: a real copy, never a link to live data
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/checks/scratch_data.py make --name <task> [--with <folder>]... | remove <folder>
# invoked_by: agents and check scripts that need a data folder of their own
"""scratch_data.py -- make and remove a scratch data folder for a test.

  make --name lockproto                 an empty data folder (enough for most tests)
  make --name lockproto --with dbf      also COPIES dottalkpp/data/dbf into it
  remove <folder>                       deletes a folder that `make` made

Why: tests used to link their scratch folder in %TEMP% to the live dottalkpp/data. On
2026-12-27 a cleaner emptied %TEMP%, went through such a link and deleted the live data.

So the folder is <clone>.scratch/<name>-<stamp>/ beside the clone, where cleaners do not
go, and everything in it is a copy. `make` prints the data folder on its last line; start
the engine there, or give it to --data. Links in the source are skipped. The login tables
and the BBS store (metadata/identity, metadata/audit, metadata/bbs) are not copied unless they are named.

`remove` refuses a folder that `make` did not make, and one with a link anywhere inside.

Exit codes: 0 done, 2 refused.
"""
from __future__ import annotations

import argparse
import datetime as dt
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE.parent / "passes"))
import live_links  # noqa: E402

MARKER = ".x64base-scratch"
PRIVATE = ("metadata/identity", "metadata/audit", "metadata/bbs")
SKIP = {"lmdb", "tmp"}                          # rebuildable, and scratch itself


class Refused(Exception):
    pass


def scratch_home(root: Path) -> Path:
    return root.parent / f"{root.name}.scratch"


def is_link(p: Path) -> bool:
    return p.is_symlink() or bool(getattr(p, "is_junction", lambda: False)())


def copy_real(src: Path, dst: Path, rel: str, named: set[str]) -> int:
    """Copy a tree file by file. -> files copied. Links are skipped, never followed."""
    n = 0
    dst.mkdir(parents=True, exist_ok=True)
    for p in sorted(src.iterdir()):
        r = f"{rel}/{p.name}" if rel else p.name
        if is_link(p):
            print(f"scratch: skipped a link: {r}")
        elif p.is_dir():
            if p.name.lower() in SKIP or p.name.lower().endswith(".cdx.d") or (r in PRIVATE and r not in named):
                continue
            n += copy_real(p, dst / p.name, r, named)
        elif p.suffix.lower() != ".lock":
            shutil.copy2(p, dst / p.name)
            n += 1
    return n


def make(root: Path, name: str, folders: list[str]) -> Path:
    if not re.fullmatch(r"[A-Za-z0-9_-]{1,40}", name):
        raise Refused("--name takes letters, digits, - and _ (40 at most)")
    live = root / "dottalkpp" / "data"
    named = [f.replace("\\", "/").strip("/") for f in folders]
    for f in named:
        src = live / f
        if not f or ".." in Path(f).parts or not src.is_dir() or is_link(src):
            raise Refused(f"no such folder under {live}: {f!r}")
    home = scratch_home(root) / f"{name}-{dt.datetime.now():%Y%m%d-%H%M%S}"
    data = home / "data"
    data.mkdir(parents=True)
    (home / MARKER).write_text(f"made by tools/checks/scratch_data.py for {name}\n", encoding="ascii")
    count = sum(copy_real(live / f, data / f, f, set(named)) for f in named)
    print(f"scratch: {count} file(s) copied. Remove it with: scratch_data.py remove \"{home}\"")
    return data


def remove(root: Path, folder: Path) -> None:
    folder = folder.absolute()
    if folder.name == "data" and (folder.parent / MARKER).is_file():
        folder = folder.parent
    if is_link(folder) or folder.resolve().parent != scratch_home(root).resolve():
        raise Refused(f"not directly in {scratch_home(root)}: {folder}")
    if not (folder / MARKER).is_file():
        raise Refused(f"scratch_data.py did not make this folder: {folder}")
    links, unread, _ = live_links.scan([folder])
    if links or unread:
        raise Refused(f"a link, or a folder that cannot be read, is inside; look at it first: {(links or unread)[0]}")
    size = sum(p.stat().st_size for p in folder.rglob("*") if p.is_file())
    shutil.rmtree(folder)
    print(f"scratch: removed {folder} ({size / 1048576:.1f} MB)")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Make or remove a scratch data folder (a copy, never a link).")
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("make")
    m.add_argument("--name", required=True)
    m.add_argument("--with", dest="folders", action="append", default=[], metavar="FOLDER",
                   help="a folder under dottalkpp/data to copy; may be repeated")
    r = sub.add_parser("remove")
    r.add_argument("folder", type=Path)
    a = ap.parse_args(argv)
    try:
        if a.cmd == "make":
            print(make(ROOT, a.name, a.folders))
        else:
            remove(ROOT, a.folder)
    except Refused as e:
        print(f"scratch: REFUSED -- {e}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
