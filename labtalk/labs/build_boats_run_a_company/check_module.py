#!/usr/bin/env python3
"""Runs every command on the module's page and says where the page no longer tells the truth.

    python labtalk/labs/build_boats_run_a_company/check_module.py
    python labtalk/labs/build_boats_run_a_company/check_module.py --engine PATH     also the DotTalk++ part (a dottalkpp program)

The page is the test. In it, a ```sh block is a command ("```sh fails": one that must refuse), and a ```text block right after it
holds lines the command must print, in that order; "..." skips lines. A ```x64base block is typed into DotTalk++.
Links in the page must lead to a file, and a #sheet link to a sheet that is there.

It works on a copy of the company in a temporary folder, so it never touches a student's year or a built table.
"""
from __future__ import annotations

import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PAGE = ROOT / "labtalk" / "lessons" / "student" / "build_boats_run_a_company_v0.md"
DATA = ROOT / "dottalkpp" / "data"
COMPANY = "systems/oregon_rain_forest"
FENCE = re.compile(r"^```(sh fails|sh|text|x64base)\n(.*?)^```$", re.M | re.S)
LINK = re.compile(r"\]\(([^)\s]+)\)")


def steps(page: str) -> list[dict]:
    """The page's commands, each with the lines it must print."""
    found: list[dict] = []
    for kind, body in FENCE.findall(page):
        lines = body.rstrip("\n").split("\n")
        if kind != "text":
            found.append({"kind": kind, "lines": lines, "expect": []})
        elif not found or found[-1]["expect"]:
            raise SystemExit(f"STOP: a text block with no command before it: {lines[0]}")
        else:
            found[-1]["expect"] = lines
    return found


def missing(expect: list[str], printed: str) -> list[str]:
    """The expected lines that were not printed in this order. Spaces at the end do not count."""
    have, at, gone = [ln.rstrip() for ln in printed.splitlines()], 0, []
    for want in (ln.rstrip() for ln in expect):
        if want == "...":
            continue
        try:
            at = have.index(want, at) + 1
        except ValueError:
            gone.append(want)
    return gone


def bad_links(page: str, folder: Path) -> list[str]:
    bad = []
    for link in LINK.findall(page):
        if link.startswith(("http:", "https:", "#")):
            continue
        name, _, anchor = link.partition("#")
        target = folder / name
        if not target.exists() or (anchor and f'id="{anchor}"' not in target.read_text(encoding="utf-8")):
            bad.append(link)
    return bad


def copy_company(data: Path) -> None:
    skip = shutil.ignore_patterns("y2025", "live", "catalog", "diagrams", "__pycache__")
    shutil.copytree(DATA / COMPANY, data / COMPANY, ignore=skip)
    shutil.copytree(DATA / "systems/company_kit", data / "systems/company_kit", ignore=skip)
    shutil.copytree(DATA / "systems/s4style_erp/scripts", data / "systems/s4style_erp/scripts", ignore=skip)
    shutil.copytree(DATA / "schemas", data / "schemas", ignore=shutil.ignore_patterns("moodle"))
    (data / "tmp").mkdir()


def shell(command: str, cwd: Path) -> tuple[int, str]:
    if not command.startswith("python "):
        raise SystemExit(f"STOP: not a python command: {command}")
    args = re.findall(r'"[^"]*"|\S+', command)[1:]
    out = subprocess.run([sys.executable, *(a.strip('"') for a in args)], cwd=cwd, capture_output=True, text=True,
                         encoding="utf-8", errors="replace")
    return out.returncode, out.stdout + out.stderr


def dottalk(engine: str, data: Path, lines: list[str]) -> str:
    script = data / "tmp" / "module.dts"
    script.write_text("\n".join(lines) + "\n", encoding="utf-8")
    out = subprocess.run([engine, "--script", str(script)], cwd=data, stdin=subprocess.DEVNULL, capture_output=True,
                         text=True, encoding="utf-8", errors="replace")
    return "\n".join(ln.removeprefix(". ") for ln in (out.stdout + out.stderr).splitlines())     # the prompt is a dot


def build_tables(engine: str, data: Path) -> None:
    """The x64base tables of the year, as run_orf.ps1 makes them."""
    code, said = shell(f"python -I scripts/orf_feeds.py --root {(data / COMPANY / 'y2025').as_posix()} --rel {COMPANY}/y2025", data / COMPANY)
    if code:
        raise SystemExit(f"STOP: the feeds were not written: {said[-300:]}")
    dottalk(engine, data, (data / COMPANY / "y2025/scripts/build.dts").read_text(encoding="utf-8").splitlines())


def check(engine: str | None, show: bool = False) -> tuple[int, list[str]]:
    page = PAGE.read_text(encoding="utf-8")
    wrong = [f"link leads nowhere: {link}" for link in bad_links(page, PAGE.parent)]
    ran = 0
    with tempfile.TemporaryDirectory() as tmp:
        data = Path(tmp) / "dottalkpp" / "data"
        copy_company(data)
        for step in steps(page):
            name = step["lines"][0]
            if step["kind"] == "x64base":
                if not engine:
                    print("NOT CHECKED, no --engine: the DotTalk++ part")
                    continue
                build_tables(engine, data)
                code, printed, name = 0, dottalk(engine, data, step["lines"]), "the DotTalk++ part"
            else:
                code, printed = shell(name, data / COMPANY)
            ran += 1
            if show:
                print(f"\n> {name}\n{printed.rstrip()}")
            if (code != 0) != (step["kind"] == "sh fails"):
                wrong.append(f"{name}\n    ended with {code}: {printed.strip()[-200:]}")
            wrong += [f"{name}\n    did not print: {line}" for line in missing(step["expect"], printed)]
    return ran, wrong


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engine", help="a dottalkpp program, for the DotTalk++ part")
    ap.add_argument("--show", action="store_true", help="also print what each command said")
    a = ap.parse_args()
    ran, wrong = check(str(Path(a.engine).resolve()) if a.engine else None, a.show)
    for item in wrong:
        print("WRONG", item)
    print(f"{ran} commands run, {len(wrong)} thing(s) on the page are wrong")
    return 1 if wrong or not ran else 0


if __name__ == "__main__":
    raise SystemExit(main())
