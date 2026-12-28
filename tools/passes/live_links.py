#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: passes
# layer: tool
# owns: PASS.LIVELINKS: links in scratch folders that lead to live data
# project: project.x64base.runtime
# lane: AIF-193
# owner: member.derald
# status: candidate
# entry: python tools/passes/live_links.py [--json]
# invoked_by: tools/passes/run_passes.py (PASS.LIVELINKS), tools/backup_tools/grimwood_backup.ps1
"""live_links.py -- find links in scratch folders that lead to live data.

On 2026-12-27 a cleaner emptied %TEMP%, went through a junction a test had left there
and deleted 23,780 files of dottalkpp/data. A cleaner, a housekeeping step or a plain
recursive delete can all do that, so a scratch folder must never hold such a link.

Looks in the folders cleaners and housekeeping empty (scratch_roots), never goes inside
a link, and reports each junction or symbolic link whose target is live data, holds live
data, or lies inside it (live_roots). A link to a node_modules folder is not reported:
that can be installed again.

Read-only. Removing a link is a person's step; the finding gives the command, which
removes the link and leaves what it points at.

Exit codes: 0 no such link, 4 at least one, 2 the check could not run.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PASS_ID = "PASS.LIVELINKS"


def scratch_roots(root: Path) -> list[Path]:
    out = [Path(tempfile.gettempdir()), root / "tmp", root / ".tmp", root / "dottalkpp" / "data" / "tmp",
           root.parent / f"{root.name}.worktrees", root.parent / f"{root.name}.scratch"]
    if os.environ.get("SystemRoot"):
        out.append(Path(os.environ["SystemRoot"]) / "Temp")
    return unique(out)


def live_roots(root: Path) -> list[Path]:
    out = [root, root.parent / "_bbsd_logs"]
    if os.name == "nt":
        out += [Path(r"D:\dev"), Path(r"C:\x64base"), Path(r"D:\backups")]
        out += [Path(os.environ[v]) / "x64base" for v in ("ProgramData", "LOCALAPPDATA") if os.environ.get(v)]
    return unique(out)


def key(p) -> str:
    """One spelling per path: absolute, no \\\\?\\ prefix, case folded on Windows."""
    s = str(p)
    for prefix in ("\\\\?\\", "\\??\\"):
        if s.startswith(prefix):
            s = s[len(prefix):]
    return os.path.normcase(os.path.normpath(os.path.abspath(s)))


def unique(paths: list[Path]) -> list[Path]:
    return list({key(p): p for p in paths}.values())


def within(child: str, parent: str) -> bool:
    return child == parent or child.startswith(parent.rstrip(os.sep) + os.sep)


def link_target(entry: os.DirEntry) -> str | None:
    """Where a junction or symbolic link points, else None. Cloud files are reparse
    points too, and have no target: readlink refuses them."""
    try:
        t = os.readlink(entry.path)
    except (OSError, ValueError):
        return None
    return t if os.path.isabs(t) or t.startswith("\\") else os.path.join(os.path.dirname(entry.path), t)


def scan(folders: list[Path]) -> tuple[list[tuple[str, str]], list[str], int]:
    """-> (links as (path, target), folders that could not be read, folders read)."""
    links, unread, seen = [], [], 0
    todo = [str(f) for f in folders if f.is_dir()]
    done = set()
    while todo:
        d = todo.pop()
        if key(d) in done:
            continue
        done.add(key(d))
        try:
            with os.scandir(d) as it:
                entries = list(it)
        except OSError:
            unread.append(d)
            continue
        seen += 1
        for e in entries:
            t = link_target(e)
            if t is not None:
                links.append((e.path, t))
                continue
            try:
                if e.is_dir(follow_symlinks=False):
                    todo.append(e.path)
            except OSError:
                unread.append(e.path)
    return links, unread, seen


def leads_to_live(link: str, target: str, live: list[Path], scratch: list[Path]) -> str | None:
    """The live folder a link leads to, or None."""
    if "node_modules" in Path(target).parts:
        return None
    ends = {key(target), key(os.path.realpath(target))}
    for end in ends:
        if any(within(end, key(s)) for s in scratch):
            continue                                   # from scratch to scratch
        for root in live:
            r = key(root)
            if within(end, r) or within(r, end):
                return str(root)
    return None


def check(root: Path, scratch: list[Path] | None = None, live: list[Path] | None = None):
    """-> verdict, metric, summary, findings (the shape run_passes.py wants)."""
    scratch = scratch if scratch is not None else scratch_roots(root)
    live = live if live is not None else live_roots(root)
    links, unread, seen = scan(scratch)
    finds = []
    for path, target in sorted(links):
        if not leads_to_live(path, target, live, scratch):
            continue
        slug = hashlib.sha256(key(path).encode("utf-8", "replace")).hexdigest()[:16]
        finds.append({"key": f"{PASS_ID}:{slug}", "severity": "FAIL",
                      "text": f"{path} is a link to live data ({target}). A cleaner that follows it deletes the "
                              f"real files. Remove the link only: cmd /c rmdir \"{path}\""})
    summary = f"{len(finds)} link(s) to live data among {len(links)} link(s) in {seen} scratch folder(s)"
    if unread:
        summary += f"; {len(unread)} folder(s) could not be read, first {unread[0]}"
    if not seen:
        raise OSError("no scratch folder could be read: " + ", ".join(map(str, scratch)))
    return ("FAIL" if finds else "OK"), float(len(finds)), summary, finds


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Links in scratch folders that lead to live data.")
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args(argv)
    try:
        verdict, metric, summary, finds = check(ROOT)
    except OSError as e:
        print(f"live links: ERROR -- {e}")
        return 2
    if a.json:
        print(json.dumps({"verdict": verdict, "summary": summary, "findings": finds}, indent=1))
    else:
        print(f"live links: {verdict} -- {summary}")
        for f in finds:
            print(f"  {f['text']}")
    return 4 if finds else 0


if __name__ == "__main__":
    sys.exit(main())
