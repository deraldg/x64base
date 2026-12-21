#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: selfdoc
# layer: tool
# owns: the measurable "durable script" rule (AIF-181), and the list of durable scripts that still lack a contract banner
# project: project.x64base.runtime
# lane: AIF-181
# owner: member.derald
# status: candidate
# entry: python tools/selfdoc/durable_scripts.py [--missing] [--group G] [--json OUT]
# invoked_by: manual
"""Which scripts are durable, by a rule anyone can re-run, and which lack a banner.

WHY (AIF-181)
  The plan said the banner waves would be picked by a rule, not by taste.
  Wave 1 (f61c59dbb, 67 files) was picked by hand from the pre-commit chain
  and the scheduled tasks. This tool is the rule, so wave 2 onward is a list a
  reviewer can regenerate and argue with line by line.

A SCRIPT IS DURABLE WHEN ANY SIGNAL HOLDS (the plan's definition)
  gate     named by the pre-commit chain: tools/staging/prepush_gate.py,
           tools/gates/run_gates.py or tools/staging/repository_role_guard.py
  task     named by a script that registers a Windows scheduled task
           (any tracked .ps1/.py containing Register-ScheduledTask or schtasks)
  doc      named by an authority document: CLAUDE.md, AI_README.md, AGENTS.md,
           the Tier 1 seed, the portal search map, or any labtalk/registries/*.yaml
  cmake    named by a tracked CMakeLists.txt
  cited    named from 3 or more tracked text files outside its own folder

  "Named" means the repository path appears, or the file's base name appears
  and that base name is unique among tracked scripts (datarun.ps1 has copies,
  so a bare "datarun.ps1" cannot say which one is meant and is not counted).
  A file that names itself does not count.

REPORT-ONLY. Reads git and files; writes only --json. Exit 0 always, 1 when
git cannot be read. Python 3 stdlib only.
"""

from __future__ import annotations

import argparse
import collections
import json
import os
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import contract_surface as surface  # noqa: E402

GATE_FILES = (
    "tools/staging/prepush_gate.py",
    "tools/gates/run_gates.py",
    "tools/staging/repository_role_guard.py",
)
DOC_FILES = (
    "CLAUDE.md",
    "AI_README.md",
    "AGENTS.md",
    "labtalk/ai_portal/AI_TIER1_SEED_V1.md",
    "labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md",
)
DOC_GLOBS = ("labtalk/registries/",)
TASK_MARK = re.compile(r"Register-ScheduledTask|schtasks", re.I)
CITE_EXTS = (".md", ".py", ".ps1", ".psm1", ".sh", ".cmd", ".bat", ".yaml", ".yml",
             ".json", ".txt", ".csv", ".dts", ".cs", ".mjs", ".js")
CITE_SKIP = surface.SCRIPT_SURFACE_EXCLUDED_PREFIXES + (
    "docs/manuals/developer/manualgen/published/",
    "docs/reports/",
)
CITED_MIN = 3
MAX_BYTES = 2_000_000
TOKEN = re.compile(r"[A-Za-z0-9_./\\-]+\.(?:py|ps1|psm1|psd1|sh|cmd|bat|cs|mjs|def)\b"
                   r"|CMakeLists\.txt")
SIGNALS = ("gate", "task", "doc", "cmake", "cited")


def git_files(root: Path) -> list[str]:
    out = subprocess.run(["git", "-C", str(root), "ls-files", "-z"],
                         capture_output=True, check=True).stdout
    return [r.decode("utf-8", "surrogateescape") for r in out.split(b"\0") if r]


def read(root: Path, rel: str) -> str:
    p = root / rel
    try:
        if p.stat().st_size > MAX_BYTES:
            return ""
        return p.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""


def names_in(text: str) -> set[str]:
    return {t.replace("\\", "/").lstrip("./") for t in TOKEN.findall(text)}


def measure(root: Path) -> dict:
    tracked = git_files(root)
    scripts = [r for r in tracked if surface.is_script_surface(r)]
    by_base = collections.defaultdict(list)
    for s in scripts:
        by_base[s.rsplit("/", 1)[-1]].append(s)
    path_set = set(scripts)

    def resolve(token: str):
        """The scripts a token names: a path, or a unique base name."""
        hits = {s for s in path_set if s == token or s.endswith("/" + token)}
        if hits:
            return hits if len(hits) == 1 or "/" in token else set()
        return set()

    signal = collections.defaultdict(set)
    cited_by = collections.defaultdict(set)

    def mark(source: str, kind: str, text: str):
        for tok in names_in(text):
            for s in resolve(tok):
                if s == source:
                    continue
                if kind == "cited":
                    if s.rsplit("/", 1)[0] != source.rsplit("/", 1)[0]:
                        cited_by[s].add(source)
                else:
                    signal[s].add(kind)

    for rel in tracked:
        if rel.startswith(CITE_SKIP) or not (rel.lower().endswith(CITE_EXTS)
                                             or rel.endswith("CMakeLists.txt")):
            continue
        text = read(root, rel)
        if not text:
            continue
        if rel in GATE_FILES:
            mark(rel, "gate", text)
        if rel in DOC_FILES or (rel.startswith(DOC_GLOBS) and rel.endswith((".yaml", ".yml"))):
            mark(rel, "doc", text)
        if rel.endswith("CMakeLists.txt"):
            mark(rel, "cmake", text)
        if rel.endswith((".ps1", ".py")) and TASK_MARK.search(text):
            mark(rel, "task", text)
        mark(rel, "cited", text)

    for s, srcs in cited_by.items():
        if len(srcs) >= CITED_MIN:
            signal[s].add("cited")

    rows = []
    for rec in (surface.script_record(s, surface.read_head(root / s))
                for s in scripts if (root / s).exists()):
        sig = sorted(signal.get(rec["path"], ()), key=SIGNALS.index)
        rows.append({
            "path": rec["path"], "group": rec["group"], "has_banner": rec["has_banner"],
            "durable": bool(sig), "signals": sig, "cited_by": len(cited_by.get(rec["path"], ())),
        })
    return {"schema": "x64base.durable_scripts/v1", "cited_min": CITED_MIN, "rows": rows}


def render(res: dict, missing_only: bool, group: str | None) -> str:
    rows = [r for r in res["rows"] if r["durable"]]
    if group:
        rows = [r for r in rows if r["group"] == group or r["path"].startswith(group.rstrip("/") + "/")]
    total = collections.Counter(r["group"] for r in rows)
    done = collections.Counter(r["group"] for r in rows if r["has_banner"])
    out = ["=== durable scripts (AIF-181 rule, report-only) ===",
           "  durable %d   bannered %d   missing %d   (of %d scripts on the surface)" % (
               len(rows), sum(r["has_banner"] for r in rows),
               sum(not r["has_banner"] for r in rows), len(res["rows"])), "",
           "  %-34s %s" % ("group", "bannered/durable")]
    for g, n in sorted(total.items(), key=lambda kv: (-(kv[1] - done[kv[0]]), kv[0])):
        out.append("  %-34s %3d/%-3d" % (g, done[g], n))
    show = [r for r in rows if not r["has_banner"]] if missing_only else rows
    if missing_only or group:
        out += ["", "  %-62s %-6s %s" % ("path", "cited", "signals")]
        for r in sorted(show, key=lambda r: (r["group"], r["path"])):
            out.append("  %-62s %-6d %s%s" % (r["path"], r["cited_by"], ",".join(r["signals"]),
                                              "" if not r["has_banner"] else "  [bannered]"))
    return "\n".join(out)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    ap.add_argument("--root", default=str(Path(__file__).resolve().parents[2]))
    ap.add_argument("--missing", action="store_true", help="list durable scripts without a banner")
    ap.add_argument("--group", help="one reporting group or folder prefix, e.g. labtalk/ai_portal")
    ap.add_argument("--json", metavar="OUT")
    args = ap.parse_args(argv)
    try:
        res = measure(Path(args.root))
    except (OSError, subprocess.CalledProcessError) as exc:
        print("durable-scripts: git could not be read: %s" % exc, file=sys.stderr)
        return 1
    print(render(res, args.missing, args.group))
    if args.json:
        Path(args.json).write_text(json.dumps(res, indent=2) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
