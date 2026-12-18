"""powershell_launcher items pass their `arguments:` list to the script.

Added 2026-12-17 PT so one root script can sit in the menu as several entries
(start_dtbbsd.ps1 status / start / stop / restart) without a wrapper per verb.
"""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock


PORTAL_ROOT = Path(__file__).resolve().parents[1]
if str(PORTAL_ROOT) not in sys.path:
    sys.path.insert(0, str(PORTAL_ROOT))

import labtalk_portal  # noqa: E402
from labtalk_portal import PortalItem, item_arguments, load_portal_items, run_item  # noqa: E402


def make_item(data: dict) -> PortalItem:
    return PortalItem("portal.launchers.test", "Test", "launcher.test", "Test", "powershell_launcher", data)


class LauncherArgumentsTests(unittest.TestCase):
    def test_arguments_follow_the_script_in_order(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            script = Path(tmp) / "fake.ps1"
            script.write_text("# fake\n", encoding="utf-8")
            item = make_item({"path": str(script), "arguments": ["-Action", "Start", "-Target", "wsl"]})
            with mock.patch.object(labtalk_portal.subprocess, "Popen") as popen, mock.patch.object(
                labtalk_portal, "write_transcript", return_value=Path(tmp) / "t.md"
            ):
                code, _ = run_item(item, {})
            self.assertEqual(code, 0)
            argv = popen.call_args.args[0]
            self.assertEqual(argv[-5:], [str(script), "-Action", "Start", "-Target", "wsl"])
            self.assertIn("-NoExit", argv)

    def test_no_arguments_means_bare_script(self) -> None:
        self.assertEqual(item_arguments(make_item({"path": "x.ps1"})), [])

    def test_non_scalar_arguments_are_refused(self) -> None:
        for bad in ("status", [["nested"]], [True], [{"a": 1}]):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    item_arguments(make_item({"path": "x.ps1", "arguments": bad}))

    def test_every_registered_argument_list_is_valid(self) -> None:
        _sections, items = load_portal_items()
        for item in items:
            if "arguments" in item.data:
                with self.subTest(item=item.item_id):
                    item_arguments(item)

class PowershellChoiceTests(unittest.TestCase):
    """Launchers run under pwsh when it is on PATH (2026-12-18 PT: the house
    Ollama script failed to parse under Windows PowerShell 5.1)."""

    def test_configured_value_wins(self) -> None:
        cfg = {"tools": {"powershell": r"C:\\x\\pwsh.exe"}}
        with mock.patch.object(labtalk_portal.shutil, "which", return_value="/usr/bin/pwsh"):
            self.assertEqual(labtalk_portal.powershell_path(cfg), r"C:\\x\\pwsh.exe")

    def test_pwsh_preferred_when_on_path(self) -> None:
        with mock.patch.object(labtalk_portal.shutil, "which", return_value="/usr/bin/pwsh"):
            self.assertEqual(labtalk_portal.powershell_path({}), "/usr/bin/pwsh")

    def test_falls_back_to_windows_powershell(self) -> None:
        with mock.patch.object(labtalk_portal.shutil, "which", return_value=None):
            self.assertEqual(labtalk_portal.powershell_path({}), "powershell.exe")


if __name__ == "__main__":
    unittest.main()
