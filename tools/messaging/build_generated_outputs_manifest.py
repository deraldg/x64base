#!/usr/bin/env python3
"""Map every GENERATED file under docs/messaging to the script that produces it.

Owner ruling 2026-12-04: docs/messaging is split -- the authored part is
committed, the generated part is ignored -- "BUT the processes that PRODUCE
generated parts need to be documented". This tool is that documentation in a
form that can be re-derived rather than trusted: it walks the ignored
subtrees and, for each file, searches the tracked producer scripts for the
string that names it.

Match methods, strongest first:
  path      the script names `docs/messaging/<relative path>` exactly
  basename  the script names the file's basename
  folder    the script names the file's run folder (first two path parts),
            with any trailing UTC timestamp stripped (backups are stamped
            at run time, so the literal folder name never appears in source)
  none      no producer found -- listed for a human, never assumed

Output: docs/messaging/GENERATED_OUTPUTS_MANIFEST.csv
  path,bytes,sha256,method,producer

Usage (from the clone root):
  python tools/messaging/build_generated_outputs_manifest.py
  python tools/messaging/build_generated_outputs_manifest.py --no-hash
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import re
import sys
from pathlib import Path

GENERATED_DIRS = ("active", "apply", "backups", "candidates", "reports", "runlog", "sandbox")
PRODUCER_GLOBS = (
    "tools/messaging/**/*.py",
    "tools/messaging/**/*.ps1",
    "tools/locale/**/*.py",
    "tools/locale/**/*.ps1",
    "docs/messaging/scripts/*.dts",
)
STAMP = re.compile(r"_?\d{8}T?\d{4,6}Z?$")


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def load_producers(root: Path) -> list[tuple[str, str]]:
    out = []
    for pattern in PRODUCER_GLOBS:
        for p in sorted(root.glob(pattern)):
            try:
                text = p.read_text(encoding="utf-8", errors="replace")
            except OSError:
                continue
            out.append((p.relative_to(root).as_posix(), text.replace("\\", "/")))
    return out


def find(needle: str, producers: list[tuple[str, str]]) -> list[str]:
    return [name for name, text in producers if needle in text]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=".", help="clone root (default: cwd)")
    ap.add_argument("--no-hash", action="store_true", help="skip sha256 (fast)")
    args = ap.parse_args()

    root = Path(args.root).resolve()
    msg = root / "docs" / "messaging"
    if not msg.is_dir():
        print(f"not found: {msg}", file=sys.stderr)
        return 2

    producers = load_producers(root)
    folder_cache: dict[str, list[str]] = {}
    rows = []
    counts = {"path": 0, "basename": 0, "folder": 0, "none": 0}

    for top in GENERATED_DIRS:
        base = msg / top
        if not base.is_dir():
            continue
        for f in sorted(p for p in base.rglob("*") if p.is_file()):
            rel = f.relative_to(msg).as_posix()
            method, hits = "path", find(f"docs/messaging/{rel}", producers)
            if not hits:
                method, hits = "basename", find(f.name, producers)
            if not hits:
                parts = rel.split("/")
                folder = parts[1] if len(parts) > 2 else ""
                key = STAMP.sub("", folder)
                if key:
                    if key not in folder_cache:
                        folder_cache[key] = find(key, producers)
                    hits = folder_cache[key]
                method = "folder" if hits else "none"
            counts[method] += 1
            rows.append([
                rel,
                f.stat().st_size,
                "" if args.no_hash else sha256(f),
                method,
                ";".join(hits[:3]) + (f";+{len(hits) - 3} more" if len(hits) > 3 else ""),
            ])

    out = msg / "GENERATED_OUTPUTS_MANIFEST.csv"
    with out.open("w", encoding="utf-8", newline="") as fh:
        w = csv.writer(fh, lineterminator="\n")
        w.writerow(["path", "bytes", "sha256", "method", "producer"])
        w.writerows(rows)

    print(f"generated-outputs: {len(rows)} file(s) over {len(producers)} producer script(s)")
    for k, v in counts.items():
        print(f"  {k:9s}: {v}")
    print(f"wrote {out.relative_to(root).as_posix()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
