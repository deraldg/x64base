#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: demos
# layer: tool
# owns: replaying narrated demos and comparing them with their golden transcripts
# project: project.x64base.runtime
# lane: AIF-173
# owner: member.derald
# status: candidate
# entry: python tools/demos/run_demo.py [--list [--format md]] [--bless] [--exe PATH] [NAME ...]
# invoked_by: manual, ctest (dottalkpp_demo_<name>)
"""Replay x64base demos and say whether each still shows what it showed.

A demo is a narrated .dts under dottalkpp/data/scripts/demos/ that begins with
an '; @dottalk.demo v1' header. Beside it sits <name>.golden.txt, the blessed
transcript. This tool runs the shell on the demo, normalizes lines that change
from run to run (build banner, timings, run ids), and compares.

Verdicts (exit codes):
  CURRENT      0  the transcript matches the golden copy
  DRIFTED      1  it differs; a unified diff follows
  NO GOLDEN    2  no golden copy yet; run with --bless after reading the transcript
  RUN ERROR    3  the shell could not be started or timed out

CURRENT is not PASS. A demo asserts nothing; the specs in its paired_specs
header are the evidence. CURRENT only means the tour still looks as blessed.

Per-demo normalization: a header line
  ; normalize: <python regex> => <replacement>
adds a rule for that demo only. A replacement of exactly "<DROP>" removes
every line the regex matches (re.search) instead of substituting.

The runner does not run the demo file as written. It runs a temporary copy
with blank lines and ';' / '*' comment lines removed (in --script mode a
top-level ';' line runs as a command), bracketed by two ECHO sentinels, and
keeps only the transcript between them. So the startup preamble (machine
paths, .ini lines, the banner, the random BibleTalk quote) never reaches the
golden. It needs the STAGED runtime exe dottalkpp/bin/dottalkpp.exe, beside
its .ini: a bare build exe has no .ini and resolves the data root as
data/data. Stage it with datarun.ps1 or build.ps1.

Machine roots: before any regex rule runs, normalize() replaces the data
root (dottalkpp/data) with "<DATA>" and then the repository root with
"<REPO>", case-insensitively and in both backslash and forward-slash
spellings, so a golden blessed on one clone stays CURRENT on another (the
removable-card clone, any drive letter). Every demo gets this; no per-demo
rule is needed. Every path that starts at <DATA> or <REPO> is then rewritten
with forward slashes, so one golden matches both a Windows and a WSL/Linux
build.
"""
from __future__ import annotations

import argparse
import difflib
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DATA = REPO / "dottalkpp" / "data"
DEMOS = DATA / "scripts" / "demos"
EXE_CANDIDATES = [
    REPO / "dottalkpp" / "bin" / "dottalkpp.exe",
    REPO / "dottalkpp" / "bin" / "dottalkpp",  # staged by datarun.sh (Linux, Termux)
    REPO / "build" / "src" / "Release" / "dottalkpp.exe",
    REPO / "build-wsl" / "src" / "dottalkpp",
]

BEGIN = "@@DOTTALK-DEMO-BEGIN@@"
END = "@@DOTTALK-DEMO-END@@"
ANSI = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")
DROP = "<DROP>"

# Lines that legitimately change between runs. Keep this list short: every
# rule here is a place drift can hide.
BASE_RULES = [
    (re.compile(r"dottalk\+\+ [^\n]*?\b[0-9a-f]{7,9}\b[^\n]*"), "<BUILD BANNER>"),
    (re.compile(r"\b\d+(\.\d+)? ?ms\b"), "<N> ms"),
    (re.compile(r"\b\d+\.\d+ ?(s|sec|seconds)\b"), "<N> s"),
    (re.compile(r"\b\d{2}:\d{2}:\d{2}\b"), "<HH:MM:SS>"),
    (re.compile(r"wscat_run_\d+"), "wscat_run_<N>"),
    (re.compile(r"\bpid[ =:]+\d+", re.I), "pid <N>"),
    (re.compile(r"dottalk-[0-9a-f]{32}"), "dottalk-<GUID>"),
]


def read_header(path: Path) -> dict:
    head: dict = {"normalize": []}
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    if not lines or not lines[0].strip().startswith("; @dottalk.demo"):
        raise SystemExit(f"{path.name}: first line must be '; @dottalk.demo v1'")
    for line in lines[1:]:
        s = line.strip()
        if not s.startswith(";"):
            break
        m = re.match(r";\s*([a-z_]+):\s*(.*)$", s)
        if not m:
            if s.startswith("; ===="):
                break
            continue
        key, val = m.group(1), m.group(2).strip()
        if key == "normalize":
            pat, _, rep = val.partition("=>")
            head["normalize"].append((re.compile(pat.strip()), rep.strip()))
        else:
            head[key] = val
    head.setdefault("name", path.stem)
    return head


def all_demos() -> list[Path]:
    return sorted(p for p in DEMOS.glob("*.dts"))


def find_exe(explicit: str | None) -> Path:
    if explicit:
        p = Path(explicit)
        if not p.exists():
            raise SystemExit(f"--exe not found: {p}")
        return p
    for p in EXE_CANDIDATES:
        if p.exists():
            return p
    raise SystemExit("no dottalkpp executable found; pass --exe")


def _root_rx(root: Path) -> re.Pattern:
    # Both spellings of the root, case-insensitive: D:\code\ccode\x and D:/code/ccode/x.
    back = str(root).replace("/", "\\")
    fwd = back.replace("\\", "/")
    return re.compile("|".join(re.escape(s) for s in dict.fromkeys([back, fwd])), re.I)


# DATA first: it sits inside REPO, so the longer root must win.
ROOT_RULES = [(_root_rx(DATA), "<DATA>"), (_root_rx(REPO), "<REPO>")]
# A path that starts at a root is then spelled with forward slashes.
ROOTED_PATH = re.compile(r"""(<DATA>|<REPO>)[^\s'"]*""")


def normalize(text: str, extra) -> str:
    out = []
    rules = list(BASE_RULES) + list(extra)
    for line in text.replace("\r\n", "\n").replace("\r", "\n").split("\n"):
        for rx, rep in ROOT_RULES:
            line = rx.sub(lambda _m, r=rep: r, line)
        line = ROOTED_PATH.sub(lambda m: m.group(0).replace("\\", "/"), line)
        dropped = False
        for rx, rep in rules:
            if rep == DROP:
                if rx.search(line):
                    dropped = True
                    break
                continue
            line = rx.sub(rep, line)
        if not dropped:
            out.append(line.rstrip())
    while out and out[-1] == "":
        out.pop()
    return "\n".join(out) + "\n"


def run_one(path: Path, exe: Path, bless: bool, timeout: int) -> int:
    head = read_header(path)
    golden = path.with_suffix(".golden.txt")
    body = [ln for ln in path.read_text(encoding="utf-8", errors="replace").splitlines()
            if ln.strip() and not ln.strip().startswith((";", "*"))]
    tmpdir = tempfile.mkdtemp(prefix="dottalk_demo_")
    try:
        script = Path(tmpdir) / f"{path.stem}.dts"
        script.write_text("\n".join([f"ECHO {BEGIN}", *body, f"ECHO {END}"]) + "\n",
                          encoding="utf-8", newline="\n")
        try:
            proc = subprocess.run(
                [str(exe), "--script", str(script)],
                cwd=str(DATA),
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                stdin=subprocess.DEVNULL,
                timeout=timeout,
            )
        except (OSError, subprocess.TimeoutExpired) as exc:
            print(f"DEMO {head['name']}: RUN ERROR -- {exc}")
            return 3
    finally:
        shutil.rmtree(tmpdir, ignore_errors=True)
    raw = ANSI.sub("", proc.stdout.decode("utf-8", errors="replace"))
    lines = raw.replace("\r\n", "\n").replace("\r", "\n").split("\n")
    b = next((i for i, ln in enumerate(lines) if BEGIN in ln), None)
    e = next((i for i, ln in enumerate(lines) if END in ln), None)
    if b is None or e is None or e < b:
        sys.stdout.write(raw)
        print(f"DEMO {head['name']}: RUN ERROR -- the begin/end sentinels did not both print"
              f" (exe {exe}; is it the staged runtime exe with its .ini?)")
        return 3
    got = normalize("\n".join(lines[b + 1:e]), head["normalize"])
    if bless:
        golden.write_text(got, encoding="utf-8", newline="\n")
        print(f"DEMO {head['name']}: BLESSED -- {golden.relative_to(REPO)} ({got.count(chr(10))} lines)")
        return 0
    if not golden.exists():
        sys.stdout.write(got)
        print(f"DEMO {head['name']}: NO GOLDEN -- read the transcript above, then run with --bless")
        return 2
    want = golden.read_text(encoding="utf-8")
    if got == want:
        print(f"DEMO {head['name']}: CURRENT -- matches {golden.name}"
              f" (not a test; evidence: {head.get('paired_specs', 'none named')})")
        return 0
    diff = difflib.unified_diff(want.splitlines(), got.splitlines(),
                                fromfile=f"{golden.name} (blessed)", tofile="this run", lineterm="")
    print("\n".join(diff))
    print(f"DEMO {head['name']}: DRIFTED -- the tour no longer shows what was blessed."
          " Fix the engine, fix the demo, or re-bless after reading the diff.")
    return 1


def list_demos(fmt: str) -> int:
    rows = [read_header(p) | {"file": p.relative_to(REPO).as_posix(),
                              "golden": p.with_suffix(".golden.txt").exists()} for p in all_demos()]
    if fmt == "md":
        print("| Demo | Title | Minutes | Audience | Evidence (paired specs) | External parts | Golden |")
        print("| --- | --- | --- | --- | --- | --- | --- |")
        for r in rows:
            print(f"| `{r['name']}` | {r.get('title', '')} | {r.get('minutes', '')} | {r.get('audience', '')}"
                  f" | {r.get('paired_specs', '')} | {r.get('external', 'none')} | {'yes' if r['golden'] else 'NO'} |")
    else:
        for r in rows:
            print(f"{r['name']:<24} {'golden' if r['golden'] else 'NO GOLDEN':<10} {r.get('title', '')}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*", help="demo names (file stems); default: all")
    ap.add_argument("--list", action="store_true", help="list demos from their headers")
    ap.add_argument("--format", choices=["text", "md"], default="text")
    ap.add_argument("--bless", action="store_true", help="write the golden transcript from this run")
    ap.add_argument("--exe", help="path to dottalkpp executable")
    ap.add_argument("--timeout", type=int, default=300)
    a = ap.parse_args()
    if a.list:
        return list_demos(a.format)
    paths = [DEMOS / f"{n}.dts" for n in a.names] if a.names else all_demos()
    for p in paths:
        if not p.exists():
            raise SystemExit(f"no such demo: {p}")
    if a.bless and not a.names:
        raise SystemExit("--bless needs explicit demo names")
    exe = find_exe(a.exe)
    print(f"demo runner: exe {exe}")
    worst = 0
    for p in paths:
        worst = max(worst, run_one(p, exe, a.bless, a.timeout))
    return worst


if __name__ == "__main__":
    sys.exit(main())
