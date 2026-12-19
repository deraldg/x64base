"""Shared per-user text size and font setting for x64base desktop apps.

THE ONE PYTHON READER of docs/contracts/X64BASE_UI_TEXT_SETTINGS_V1.md. Every
Python GUI imports this module; the C++ twin is gui/uidef/ui_text_settings.hpp
(shared UIDEF wx runtime). Owner rule 2026-12-18 PT: typeface and size are
"central, one source of truth for all our apps".

Added 2026-12-18 PT (owner: "its hard for me to see the tiny words in the
portal launcher" and "add it to our erp browser too"). One small JSON file,
read by every desktop app at startup and rewritten by whichever app the user
changes it in, so the LabTalk Portal and the Cascade ERP browser follow one
choice:

    Windows   %LOCALAPPDATA%\\x64base\\ui\\text_size.json
    elsewhere $XDG_CONFIG_HOME/x64base/ui/text_size.json  (~/.config if unset)

    {"version": 1, "font_size": 14, "font_family": "", "fixed_family": ""}

font_size is in points, clamped to MIN_SIZE..MAX_SIZE; 0 or a missing key
means the system size (reset removes the key), and an empty family means the
system font. Larger/smaller steps are 1 point in every app. A missing or unreadable file means system defaults, never
an error. A rewrite keeps keys this module does not know (another app's) and
replaces the file atomically. The file lives outside the repository: it is the
user's preference, not project state.
"""

from __future__ import annotations

import json
import os
import tempfile
from dataclasses import dataclass
from pathlib import Path
from typing import Any

VERSION = 1
MIN_SIZE = 8
MAX_SIZE = 32
FILE_NAME = "text_size.json"


@dataclass
class TextSettings:
    font_size: int | None = None  # None = keep the system default size
    font_family: str = ""
    fixed_family: str = ""


def settings_path(env: dict[str, str] | None = None) -> Path:
    env = os.environ if env is None else env
    local = env.get("LOCALAPPDATA")
    if local:
        return Path(local) / "x64base" / "ui" / FILE_NAME
    base = env.get("XDG_CONFIG_HOME") or str(Path.home() / ".config")
    return Path(base) / "x64base" / "ui" / FILE_NAME


def clamp_size(value: Any) -> int | None:
    try:
        size = int(value)
    except (TypeError, ValueError):
        return None
    if size <= 0:  # 0 or missing = system default (agreed with the Cascade app)
        return None
    return max(MIN_SIZE, min(MAX_SIZE, size))


def _read_raw(path: Path) -> dict[str, Any]:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}
    return data if isinstance(data, dict) else {}


def load(path: Path | None = None) -> TextSettings:
    raw = _read_raw(path or settings_path())
    family = raw.get("font_family", "")
    fixed = raw.get("fixed_family", "")
    return TextSettings(
        font_size=clamp_size(raw.get("font_size")),
        font_family=family if isinstance(family, str) else "",
        fixed_family=fixed if isinstance(fixed, str) else "",
    )


def save(settings: TextSettings, path: Path | None = None) -> Path:
    target = path or settings_path()
    raw = _read_raw(target)
    raw["version"] = VERSION
    if settings.font_size is None:
        raw.pop("font_size", None)
    else:
        raw["font_size"] = clamp_size(settings.font_size)
    raw["font_family"] = settings.font_family
    raw["fixed_family"] = settings.fixed_family
    target.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp = tempfile.mkstemp(prefix=".text_size.", suffix=".tmp", dir=str(target.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as handle:
            json.dump(raw, handle, indent=2, sort_keys=True)
            handle.write("\n")
        os.replace(tmp, target)
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise
    return target
