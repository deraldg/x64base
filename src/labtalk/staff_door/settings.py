"""The real door's settings and badge list: outside the repository, never in git.

Windows: %LOCALAPPDATA%\\x64base\\staff_door      Linux: ~/.x64base/staff_door
Override with X64BASE_STAFF_DOOR_HOME. There is no password or secret in here: the
door is a public client with PKCE. The IDs still say which directory is yours, so
they stay out of the repository and out of screenshots.
"""

from __future__ import annotations

import json
import os
import uuid
from pathlib import Path

ENTRA = "https://login.microsoftonline.com/"


def home() -> Path:
    env = os.environ.get("X64BASE_STAFF_DOOR_HOME")
    if env:
        return Path(env)
    if os.name == "nt" and os.environ.get("LOCALAPPDATA"):
        return Path(os.environ["LOCALAPPDATA"]) / "x64base" / "staff_door"
    return Path.home() / ".x64base" / "staff_door"


def an_id(text: str, what: str) -> str:
    """Entra's IDs are GUIDs. "common" is refused here: it would let in every Microsoft account."""
    try:
        return str(uuid.UUID(text))
    except ValueError:
        raise SystemExit(f"STOP: {what} must be an ID like 00000000-0000-0000-0000-000000000000") from None


def load() -> dict:
    path = home() / "door.json"
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}


def save(cfg: dict) -> Path:
    path = home() / "door.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(cfg, indent=2) + "\n", encoding="utf-8")
    return path
