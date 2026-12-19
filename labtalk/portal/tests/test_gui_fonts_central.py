"""House GUIs take their typeface and size from the one shared setting.

Owner rule 2026-12-18 PT: typeface and size are "central, one source of truth
for all our apps" (docs/contracts/X64BASE_UI_TEXT_SETTINGS_V1.md). This test
fails when an ADOPTED Python GUI hard-codes a font family or size, or stops
importing gui/shared/ui_text_settings.py. NOT_YET_ADOPTED lists the Python GUIs
that still hard-code a font; moving one up is how the rest join. The C++ side
(gui/uidef/ui_text_settings.hpp) is checked by its own tests.
"""

from __future__ import annotations

import re
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[3]

ADOPTED = ("labtalk/portal/labtalk_portal.py",)
NOT_YET_ADOPTED = (
    "pycrud/ui/app.py",
    "tools/gui_preview/dottalk_gui_preview.py",
)

# font=("Family", 12 ...) or font=('', 11, "bold") or ("Segoe UI", 10) bound to a font name
LITERAL_FONT = re.compile(r"""font\s*=\s*\(\s*['"][^'"]*['"]\s*,\s*\d+|_font\s*=\s*\(\s*['"][^'"]*['"]\s*,\s*\d+""")


class GuiFontsCentralTests(unittest.TestCase):
    def test_adopted_guis_use_the_shared_setting(self) -> None:
        problems = []
        for rel in ADOPTED:
            text = (REPO_ROOT / rel).read_text(encoding="utf-8")
            if "import ui_text_settings" not in text:
                problems.append(f"{rel}: does not import gui/shared/ui_text_settings.py")
            for n, line in enumerate(text.splitlines(), 1):
                if LITERAL_FONT.search(line):
                    problems.append(f"{rel}:{n}: hard-coded font: {line.strip()}")
        self.assertEqual(problems, [], "\n".join(problems))

    def test_not_yet_adopted_list_is_current(self) -> None:
        stale = []
        for rel in NOT_YET_ADOPTED:
            path = REPO_ROOT / rel
            if not path.exists():
                stale.append(f"{rel}: gone; drop it from NOT_YET_ADOPTED")
                continue
            text = path.read_text(encoding="utf-8")
            if not LITERAL_FONT.search(text) and "import ui_text_settings" in text:
                stale.append(f"{rel}: has adopted the shared setting; move it to ADOPTED")
        self.assertEqual(stale, [], "\n".join(stale))


if __name__ == "__main__":
    unittest.main()
