"""Shared text size file (gui/shared/ui_text_settings.py), added 2026-12-18 PT.

Contract: docs/contracts/X64BASE_UI_TEXT_SETTINGS_V1.md.
"""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

GUI_SHARED = Path(__file__).resolve().parents[3] / "gui" / "shared"
if str(GUI_SHARED) not in sys.path:
    sys.path.insert(0, str(GUI_SHARED))

import ui_text_settings as uts  # noqa: E402


class TextSettingsTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.path = Path(self.tmp.name) / "x64base" / "ui" / uts.FILE_NAME

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_path_windows_and_xdg(self) -> None:
        self.assertEqual(uts.settings_path({"LOCALAPPDATA": "C:/L"}), Path("C:/L/x64base/ui/text_size.json"))
        self.assertEqual(uts.settings_path({"XDG_CONFIG_HOME": "/c"}), Path("/c/x64base/ui/text_size.json"))

    def test_missing_or_bad_file_is_system_default(self) -> None:
        self.assertEqual(uts.load(self.path), uts.TextSettings())
        self.path.parent.mkdir(parents=True)
        self.path.write_text("{not json", encoding="utf-8")
        self.assertEqual(uts.load(self.path), uts.TextSettings())

    def test_clamp_and_zero(self) -> None:
        self.assertEqual(uts.clamp_size(3), uts.MIN_SIZE)
        self.assertEqual(uts.clamp_size(99), uts.MAX_SIZE)
        self.assertIsNone(uts.clamp_size(0))
        self.assertIsNone(uts.clamp_size("x"))
        self.assertEqual(uts.clamp_size("14"), 14)

    def test_round_trip_keeps_unknown_keys(self) -> None:
        self.path.parent.mkdir(parents=True)
        self.path.write_text(json.dumps({"font_size": 12, "cascade_extra": True}), encoding="utf-8")
        uts.save(uts.TextSettings(font_size=16, font_family="Verdana"), self.path)
        raw = json.loads(self.path.read_text(encoding="utf-8"))
        self.assertEqual(raw["font_size"], 16)
        self.assertEqual(raw["font_family"], "Verdana")
        self.assertEqual(raw["version"], uts.VERSION)
        self.assertTrue(raw["cascade_extra"])
        self.assertEqual(uts.load(self.path), uts.TextSettings(16, "Verdana", ""))

    def test_reset_removes_size(self) -> None:
        uts.save(uts.TextSettings(font_size=20), self.path)
        uts.save(uts.TextSettings(), self.path)
        raw = json.loads(self.path.read_text(encoding="utf-8"))
        self.assertNotIn("font_size", raw)
        self.assertEqual(list(self.path.parent.glob(".text_size.*")), [])


if __name__ == "__main__":
    unittest.main()
