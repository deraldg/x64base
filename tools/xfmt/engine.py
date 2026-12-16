# @dottalk.file v1
# subsystem: tools
# layer: tool
# owns: running engine commands for the outside format converters (tools/xfmt)
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: library
# invoked_by: tools/xfmt/csvfmt.py
"""Run DotTalk++ commands from the format converters (AIF-206, ruling F-b).

The converters do no table I/O of their own: every table is created, loaded
and read by the engine's own commands (DDL CREATE, IMPORTSQL, IMPORT, EXPORT
... MEMO TEXT). This module writes those commands to a .dts script, runs the
engine once with --script over the data root, and returns the transcript.

Which engine: the environment variable XFMT_DOTTALKPP, else the staged
runtime copy dottalkpp/bin/dottalkpp.exe (Windows; .\\datarun.ps1 stages it).
"""
from __future__ import annotations

import os
import subprocess
import tempfile
from dataclasses import dataclass
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DATA_ROOT = REPO_ROOT / "dottalkpp" / "data"


class EngineError(RuntimeError):
    """The engine refused or failed a step; the message names the step."""


def engine_exe() -> Path:
    env = os.environ.get("XFMT_DOTTALKPP", "").strip()
    if env:
        exe = Path(env)
    else:
        name = "dottalkpp.exe" if os.name == "nt" else "dottalkpp"
        exe = REPO_ROOT / "dottalkpp" / "bin" / name
    if not exe.is_file():
        raise EngineError(
            f"engine not found: {exe}. Run .\\datarun.ps1 once to stage it, "
            "or set XFMT_DOTTALKPP to a dottalkpp executable.")
    return exe


def engine_path(p: Path) -> str:
    """A path as an engine command argument. The engine splits arguments on
    spaces, so a path holding one is refused here, before anything runs."""
    s = str(p.resolve())
    if " " in s:
        raise EngineError(f"path holds a space, which engine commands cannot take: {s}")
    return s


@dataclass
class Transcript:
    text: str
    script: Path

    def require(self, needle: str, step: str) -> None:
        if needle not in self.text:
            raise EngineError(f"{step}: the engine did not report '{needle}'. "
                              f"Script: {self.script}\n{self.tail()}")

    def tail(self, lines: int = 25) -> str:
        return "\n".join(self.text.splitlines()[-lines:])


def run(lines: list[str], work_dir: Path, name: str = "xfmt") -> Transcript:
    """Run one engine session over the data root and return its transcript.
    The script is kept in work_dir so a failed run can be read afterwards."""
    exe = engine_exe()
    work_dir.mkdir(parents=True, exist_ok=True)
    script = work_dir / f"{name}.dts"
    body = ["SET ECHO OFF", "STOP_ON_ERROR OFF", *lines, "CLOSE ALL"]
    script.write_text("\n".join(body) + "\n", encoding="utf-8", newline="\n")
    proc = subprocess.run(
        [str(exe), "--script", str(script)],
        cwd=str(DATA_ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=None,
    )
    text = (proc.stdout or "") + (proc.stderr or "")
    (work_dir / f"{name}.log").write_text(text, encoding="utf-8", newline="\n")
    return Transcript(text=text, script=script)


def scratch_dir(prefix: str = "xfmt-") -> Path:
    return Path(tempfile.mkdtemp(prefix=prefix))
