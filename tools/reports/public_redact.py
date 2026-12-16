#!/usr/bin/env python3
"""Redact local drive paths from a PUBLIC report render (owner card 2026-12-14 UTC).

The /AI/ public build was refused by stage_public.py's leak guard: three Windows
paths sat in report TEXT (a lane entry and two board.worklog posts). The owner's
ruling was "Redact paths in the public render": the public build rewrites local
drive paths, the same way `assemble_manual.py --public` does for the manual, and
the sources -- BBS posts and lane rows -- stay exactly as written.

This module reuses the manual's rule table (tools/manualgen/assemble_manual.py
PUBLIC_RULES) so the two public renders cannot drift apart. The output is HTML,
so a placeholder such as <repo> is written escaped (&lt;repo&gt;) and shows as
text. Internal renders are returned unchanged.
"""

from __future__ import annotations

import importlib.util
import re
from pathlib import Path

_ASSEMBLER = Path(__file__).resolve().parents[1] / "manualgen" / "assemble_manual.py"
_RULES = None


def rules():
    """The manual's PUBLIC_RULES, loaded once from assemble_manual.py."""
    global _RULES
    if _RULES is None:
        spec = importlib.util.spec_from_file_location("_assemble_manual_rules", _ASSEMBLER)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        _RULES = mod.PUBLIC_RULES
    return _RULES


# Report-only follow-on rules, applied AFTER the manual's table. The site's own
# public-content guard (x64base-site scripts/check-public-content.mjs, rule
# "temporary local artifact path") also refuses AppData and Local\Temp, so a
# profile path the manual's rules reduced to <USERPROFILE>\AppData\... still
# fails there. Measured 2026-12-14: one board.worklog post named a temp report.
_PROFILE = r"&lt;USERPROFILE&gt;[\\/]AppData[\\/]"
REPORT_RULES = (
    ("profile-temp", re.compile(_PROFILE + r"Local[\\/]Temp(?![A-Za-z0-9_.-])", re.I), "&lt;temp&gt;"),
    ("profile-localappdata", re.compile(_PROFILE + r"Local(?![A-Za-z0-9_.-])", re.I), "%LOCALAPPDATA%"),
    ("profile-appdata", re.compile(_PROFILE + r"Roaming(?![A-Za-z0-9_.-])", re.I), "%APPDATA%"),
)


def redact_html(text: str) -> tuple[str, list[str]]:
    """Apply every public rule to HTML text. Returns (text, [rule name per rewrite]).

    One path can take two rewrites: a profile path first becomes <USERPROFILE>,
    then a report rule reduces <USERPROFILE>/AppData/Local/Temp to <temp>.
    """
    hits: list[str] = []
    for name, pattern, make in rules():
        def sub(m, name=name, make=make):
            hits.append(name)
            return make(m).replace("<", "&lt;").replace(">", "&gt;")
        text = pattern.sub(sub, text)
    for name, pattern, repl in REPORT_RULES:
        text, n = pattern.subn(repl, text)
        hits += [name] * n
    return text, hits


def public_text(text: str, public: bool) -> tuple[str, list[str]]:
    """Redact in a public render; leave an internal render byte-for-byte unchanged."""
    if not public:
        return text, []
    return redact_html(text)
