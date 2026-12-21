# @dottalk.file v1
# subsystem: portal
# layer: test
# owns: unit tests for that every Portal launcher entry points at a file git tracks
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python -m unittest labtalk/portal/tests/test_launcher_paths_tracked.py
# invoked_by: manual
"""Every launcher entry (portal.launchers and portal.launchers.*) must point at a file git tracks.

Added 2026-12-14. Four Launchers-tab entries pointed at scripts that existed
only in one working tree (erprun.ps1, biblerun.ps1, arctictalk.datarun.ps1,
artic.datarun.ps1), so the menu broke on any fresh clone while looking fine on
the machine that had them. An existence check cannot catch that; only the
git index can.
"""

from __future__ import annotations

import subprocess
import sys
import unittest
from pathlib import Path


PORTAL_ROOT = Path(__file__).resolve().parents[1]
if str(PORTAL_ROOT) not in sys.path:
    sys.path.insert(0, str(PORTAL_ROOT))

from labtalk_portal import LABTALK_ROOT, REPO_ROOT, load_portal_items  # noqa: E402


def tracked_files() -> set[str]:
    result = subprocess.run(
        ["git", "-C", str(REPO_ROOT), "ls-files", "-z"],
        check=True,
        capture_output=True,
    )
    return {name for name in result.stdout.decode("utf-8").split("\0") if name}


class LauncherPathsTrackedTests(unittest.TestCase):
    def test_every_launcher_path_is_tracked_in_git(self) -> None:
        _sections, items = load_portal_items()
        launchers = [
            item
            for item in items
            if item.section_id == "portal.launchers"
            or item.section_id.startswith("portal.launchers.")
        ]
        self.assertTrue(launchers, "portal.launchers has no items")

        tracked = tracked_files()
        untracked: list[str] = []
        for item in launchers:
            for key in ("path", "script"):
                value = item.data.get(key)
                if not value:
                    continue
                resolved = (LABTALK_ROOT / str(value)).resolve()
                try:
                    relative = resolved.relative_to(REPO_ROOT.resolve()).as_posix()
                except ValueError:
                    untracked.append(f"{item.item_id}: {key} {value} is outside the repository")
                    continue
                if relative not in tracked:
                    untracked.append(f"{item.item_id}: {key} {value} -> {relative} is not tracked")

        self.assertEqual(untracked, [], "\n".join(untracked))


if __name__ == "__main__":
    unittest.main()
