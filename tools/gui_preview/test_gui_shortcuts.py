#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the GUI preview's command shortcuts match the engine's ShortcutResolver
# project: project.x64base.runtime
# lane: AIF-222
# owner: member.derald
# status: candidate
"""Check that the GUI preview uses exactly the engine's command shortcuts.

    python3 tools/gui_preview/test_gui_shortcuts.py
"""

from __future__ import annotations

import pathlib
import re
import sys
import tempfile

import dottalk_gui_async as gui

ROOT = pathlib.Path(__file__).resolve().parents[2]
ENGINE = ROOT / "src" / "cli" / "shortcut_resolver.hpp"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def engine_shortcuts(path: pathlib.Path) -> dict[str, str]:
    """Independent line-based reading of the engine table."""
    result: dict[str, str] = {}
    inside = False
    finished = False
    for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not inside:
            if re.search(r"unordered_map<std::string, std::string>\s+map\s*=\s*\{", line):
                inside = True
            continue
        if line == "};":
            finished = True
            break
        if not line or line.startswith("//"):
            continue
        match = re.fullmatch(r'\{\s*"([^"\\]+)"\s*,\s*"([^"\\]+)"\s*\}\s*,?\s*(?://.*)?', line)
        require(match is not None, f"{path}:{number}: cannot read engine entry: {line}")
        assert match is not None
        key, value = match.groups()
        require(key not in result, f"{path}:{number}: duplicate engine shortcut {key}")
        result[key] = value
    require(finished and bool(result), f"{path}: engine shortcut table not found or empty")
    return result


def differences(engine: dict[str, str], preview: dict[str, str]) -> list[str]:
    result = []
    for key in sorted(set(engine) | set(preview)):
        if key not in preview:
            result.append(f"{key}: missing from preview (engine: {engine[key]})")
        elif key not in engine:
            result.append(f"{key}: only in preview (preview: {preview[key]})")
        elif engine[key] != preview[key]:
            result.append(f"{key}: preview {preview[key]}, engine {engine[key]}")
    return result


def main() -> int:
    engine = engine_shortcuts(ENGINE)
    drift = differences(engine, gui.SHELL_SHORTCUTS)
    require(not drift, "GUI preview shortcuts differ from the engine:\n" + "\n".join(drift))

    for key, value in engine.items():
        require(gui._resolve_shell_shortcut(key) == value, f"{key}: wrong expansion")
        require(gui._resolve_shell_shortcut(key.lower()) == value, f"{key}: lowercase expansion failed")
        got = gui._resolve_shell_shortcut(f"{key}  Some Argument")
        require(got == f"{value} Some Argument", f"{key}: arguments were not preserved: {got}")
    require("LP" not in gui.SHELL_SHORTCUTS, "LP must remain absent from the shortcut table")
    require(gui._resolve_shell_shortcut("unknown  tail") == "unknown  tail", "unknown command changed")

    # Check the preview's dispatch recognition too: a shortcut must not expand
    # into a command that the GUI then calls unknown.
    for key in ("LS", "SM", "SMART", "SB", "WS", "REL", "RELTALK", "TUPTALK", "TT", "SWITCH"):
        target = gui._resolve_shell_shortcut(key).split(maxsplit=1)[0].lower()
        require(target in gui._known_command_verbs(), f"{key}: GUI does not recognize {target}")

    # The comparison itself must detect each kind of drift.
    changed = dict(engine)
    changed["WS"] = "SIMPLEBROWSE"
    extra = dict(engine)
    extra["LP"] = "LOOP"
    missing = dict(engine)
    missing.pop("LS")
    for name, candidate in (("changed", changed), ("extra", extra), ("missing", missing)):
        require(len(differences(engine, candidate)) == 1, f"comparison missed a {name} entry")

    source = ENGINE.read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory(prefix="gui-shortcuts-") as tmp:
        copy = pathlib.Path(tmp) / "shortcut_resolver.hpp"

        def write(text: str) -> None:
            copy.write_text(text, encoding="utf-8")

        anchor = "return map;"
        require(anchor in source, "engine file has no return map")
        insert_at = source.index("};", source.index("ShortcutResolver::get_map()"))
        inserted = source[:insert_at] + ',\n { "NEWKEY", "NEW TARGET" }\n ' + source[insert_at:]
        write(inserted)
        loaded = gui._load_shell_shortcuts(copy)
        require(loaded == {**engine, "NEWKEY": "NEW TARGET"}, "preview did not follow an engine change")

        commented = source[:insert_at] + '\n /* { "BLOCK", "IGNORED" } */\n ' + source[insert_at:]
        write(commented.replace('{ "H"', '// { "LINE", "IGNORED" }\n { "H"', 1))
        require(gui._load_shell_shortcuts(copy) == engine, "commented-out entries were read")

        for name, bad in (
            ("duplicate", source[:insert_at] + ', { "H", "HELP" }\n ' + source[insert_at:]),
            ("unsupported entry", source[:insert_at] + ', { "X", SOME_CONSTANT }\n ' + source[insert_at:]),
            ("missing table", "int main() { return 0; }\n"),
            ("truncated table", source[:insert_at]),
        ):
            write(bad)
            try:
                gui._load_shell_shortcuts(copy)
            except ValueError:
                pass
            else:
                raise AssertionError(f"loader accepted {name}")

    print(f"PASS: GUI preview matches all {len(engine)} engine shortcuts")
    return 0


if __name__ == "__main__":
    sys.exit(main())
