#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: reports
# layer: library
# owns: which generated reports may be written by a public build
# project: project.x64base.runtime
# lane: AIF-213
# owner: member.derald
# status: candidate
# entry: imported
# invoked_by: tools/reports/build_reports.py, tools/reports/stage_public.py
"""Which reports a --public build may write, read from labtalk/registries/portal.yaml.

The marks are the `sensitivity:` values of the `portal.reports` items. The rule fails
closed (S-01 in docs/maintenance/AI_SYSTEMS_INTEGRATION_REQUIREMENTS_V1.md): only a
report marked `public` or `internal` is written. `restricted`, a misspelled
mark, the retired word `private`, no mark, no entry, or a registry that cannot be read all keep the report out.

An item is matched by the file name it is published under: `output:` when the item
names one (a page with no static copy in docs/reports), else the name in `path:`.
Two items for one file name: the file is written only if both allow it.
"""
from __future__ import annotations

import sys
from pathlib import Path, PurePosixPath

PUBLISHABLE = frozenset({"public", "internal"})
REGISTRY = Path("labtalk") / "registries" / "portal.yaml"


def marks_from(data) -> dict[str, set[str]]:
    """file name -> the marks its portal.reports items carry ('' = no usable mark)."""
    marks: dict[str, set[str]] = {}
    sections = data.get("sections") if isinstance(data, dict) else None
    for section in sections if isinstance(sections, list) else []:
        if not isinstance(section, dict) or section.get("id") != "portal.reports":
            continue
        items = section.get("items")
        for item in items if isinstance(items, list) else []:
            if not isinstance(item, dict):
                continue
            target = item.get("output") or item.get("path")
            if not isinstance(target, str):
                continue
            mark = item.get("sensitivity")
            mark = mark.strip().lower() if isinstance(mark, str) else ""
            marks.setdefault(PurePosixPath(target.replace("\\", "/")).name, set()).add(mark)
    return marks


def load_marks(root: Path) -> dict[str, set[str]]:
    """The marks in root's portal.yaml; empty (nothing may be published) if unreadable."""
    try:
        import yaml
        return marks_from(yaml.safe_load((Path(root) / REGISTRY).read_text(encoding="utf-8")))
    except Exception as ex:  # any failure means "no marks", which withholds everything
        print(f"portal.yaml could not be read ({type(ex).__name__}): no report may be published",
              file=sys.stderr)
        return {}


def is_publishable(marks: dict[str, set[str]], fname: str) -> bool:
    found = marks.get(fname)
    return bool(found) and found <= PUBLISHABLE


def why_withheld(marks: dict[str, set[str]], fname: str) -> str:
    """Short reason for the build log; '' when the file may be published."""
    if is_publishable(marks, fname):
        return ""
    if fname not in marks:
        return "no entry in portal.yaml"
    bad = sorted(marks[fname] - PUBLISHABLE)
    return ", ".join(m or "no mark" for m in bad) + " per portal.yaml"
