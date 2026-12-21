# @dottalk.file v1
# subsystem: portal
# layer: test
# owns: unit tests for that every root launcher script is in a Portal launcher tab or excluded on purpose
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python -m unittest labtalk/portal/tests/test_root_launchers_registered.py
# invoked_by: manual
"""Every root launcher script is in a portal launcher tab or excluded on purpose.

Added 2026-12-17 PT (owner ask: "add the new scripts ... and keep it up to
date"). New root scripts (Sync-Development, PR-Queue, start_sqld, x64de...)
kept landing without a portal entry, so the menu fell behind the tree. This
test closes that gap from the script side: it reads the @dottalk.file banner
every root script already carries (through tools/x64de/check_x64de.py, the same
reader `x64de.ps1 scripts` uses) and requires each tracked, non-retired script
whose banner says `layer: launcher` to be either

  * the path of an item in portal.launchers or a portal.launchers.* section, or
  * listed under launcher_exclusions in labtalk/registries/portal.yaml with a
    reason.

It also refuses the two ways the lists can rot: an exclusion that names a
script that is gone, retired or already in a tab, and a tab entry whose script
banner says `status: retired`.
"""

from __future__ import annotations

import importlib.util
import sys
import unittest
from pathlib import Path


PORTAL_ROOT = Path(__file__).resolve().parents[1]
if str(PORTAL_ROOT) not in sys.path:
    sys.path.insert(0, str(PORTAL_ROOT))

from labtalk_portal import LABTALK_ROOT, PORTAL_REGISTRY, REPO_ROOT, load_portal_items, load_yaml  # noqa: E402


def _x64de_check():
    path = REPO_ROOT / "tools" / "x64de" / "check_x64de.py"
    spec = importlib.util.spec_from_file_location("check_x64de", path)
    module = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(module)
    return module


X64DE = _x64de_check()


def is_launcher_section(section_id: str) -> bool:
    return section_id == "portal.launchers" or section_id.startswith("portal.launchers.")


def listed_paths() -> set[str]:
    _sections, items = load_portal_items()
    out: set[str] = set()
    for item in items:
        if not is_launcher_section(item.section_id):
            continue
        for key in ("path", "script"):
            value = item.data.get(key)
            if not value:
                continue
            resolved = (LABTALK_ROOT / str(value)).resolve()
            try:
                out.add(resolved.relative_to(REPO_ROOT.resolve()).as_posix())
            except ValueError:
                continue
    return out


def exclusions() -> dict[str, str]:
    data = load_yaml(PORTAL_REGISTRY)
    rows = data.get("launcher_exclusions") or []
    return {str(row.get("path", "")): str(row.get("reason", "")) for row in rows}


class RootLaunchersRegisteredTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tracked = X64DE.tracked(REPO_ROOT)
        self.root_scripts = sorted(p for p in self.tracked if "/" not in p and p.endswith(".ps1"))
        self.banners = {p: X64DE.banner(REPO_ROOT / p) or {} for p in self.root_scripts}
        self.listed = listed_paths()
        self.excluded = exclusions()

    def test_every_root_launcher_is_listed_or_excluded(self) -> None:
        missing = [
            name
            for name, fields in self.banners.items()
            if fields.get("layer") == "launcher"
            and fields.get("status") != "retired"
            and name not in self.listed
            and name not in self.excluded
        ]
        self.assertEqual(
            missing,
            [],
            "root launcher scripts with no portal entry; add each to a portal.launchers* "
            "section or to launcher_exclusions with a reason:\n" + "\n".join(missing),
        )

    def test_exclusions_are_current(self) -> None:
        stale: list[str] = []
        for name, reason in self.excluded.items():
            if not reason.strip():
                stale.append(f"{name}: no reason given")
            if name not in self.tracked:
                stale.append(f"{name}: not a tracked file")
            elif self.banners.get(name, {}).get("status") == "retired":
                stale.append(f"{name}: retired; drop it from launcher_exclusions")
            if name in self.listed:
                stale.append(f"{name}: also listed in a launcher tab")
        self.assertEqual(stale, [], "\n".join(stale))

    def test_no_tab_entry_runs_a_retired_script(self) -> None:
        retired = [
            name
            for name in sorted(self.listed)
            if (X64DE.banner(REPO_ROOT / name) or {}).get("status") == "retired"
        ]
        self.assertEqual(retired, [], "launcher tabs list retired scripts:\n" + "\n".join(retired))


if __name__ == "__main__":
    unittest.main()
