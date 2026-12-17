#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: passes
# layer: tool
# owns: the portal checks PASS.TIER0 (Tier 0 snapshot age and the seed byte budgets)
# project: project.x64base.runtime
# lane: AIF-193
# owner: member.derald
# status: candidate
# entry: python tools/passes/portal_audit.py tier0 [--root PATH]
# invoked_by: tools/passes/run_passes.py (PASS.TIER0)
"""portal_audit.py -- PASS.TIER0: the always-read portal surfaces stay fresh and bounded.

WHY (AIF-193 catalog, phase P4)
    Every session starts from labtalk/ai_portal/TIER0_STATE.md and the budgeted
    seeds (AI_TIER1_SEED_V1.md and the .claude/skills SKILL.md files). A stale
    Tier 0 sends a cold session to the wrong HEAD and lane list; a seed that has
    crept to its ceiling makes the next author cut under pressure. The pre-commit
    hook refreshes Tier 0 and the gate blocks a seed over budget, but only on a
    commit in that clone. This check looks on a calendar.

PRIOR ART REUSED, NOT COPIED
    labtalk/ai_portal/generate_tier0_state.py   render() and normalized_for_check():
                                                the same comparison as its --check
    tools/staging/check_seed_budget.py          DEFAULT_TARGETS, declared_budget(),
                                                TIGHT_FRACTION (the gate's own TIGHT notice)

PASS.TIER0 (weekly)
    TIER0_STATE.md missing                                 -> REVIEW
    it no longer matches the tree AND was generated
      age_review or more days ago                          -> REVIEW (refresh-tier0.ps1)
    it is bigger than the generator's SIZE_TARGET          -> REVIEW
    a budgeted seed is over its own declared ceiling       -> FAIL
    ... has less than TIGHT_FRACTION headroom              -> REVIEW
    A Tier 0 that differs from the tree but is younger than age_review is quiet:
    any commit elsewhere makes it differ, and the next local commit's hook fixes it.
    Metric: the Tier 0 snapshot's age in days. Report only; it writes nothing.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import importlib.util
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]

DEFAULTS = {"PASS.TIER0": {"age_review": 7}}
WORD = re.compile(r"\b([a-z_]+)=(\d+(?:\.\d+)?)\b")


def _load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules.setdefault(name, mod)
    spec.loader.exec_module(mod)
    return mod


def limits(pass_id: str, catalog_csv: Path) -> dict:
    """DEFAULTS for the pass, overridden by name=N words in its passes.csv ENTRY
    (the same rule as upkeep_audit.limits)."""
    out = dict(DEFAULTS[pass_id])
    if catalog_csv.is_file():
        with catalog_csv.open(encoding="utf-8", newline="") as fh:
            for row in csv.DictReader(fh):
                if row.get("PASS_ID") == pass_id:
                    for k, v in WORD.findall(row.get("ENTRY", "")):
                        if k in out:
                            out[k] = float(v)
    return out


def generated_at(text: str, prefix: str) -> dt.datetime | None:
    for line in text.replace("\r\n", "\n").splitlines():
        if line.startswith(prefix):
            try:
                return dt.datetime.strptime(line[len(prefix):].strip(), "%Y-%m-%dT%H:%M:%SZ").replace(
                    tzinfo=dt.timezone.utc)
            except ValueError:
                return None
    return None


def tier0_findings(persisted: str | None, rendered: str, now: dt.datetime, lim: dict, t0) -> tuple[list[dict], float]:
    """t0: the generate_tier0_state module (OUTPUT_RELATIVE, SIZE_TARGET, GENERATED_UTC_PREFIX,
    normalized_for_check). -> (findings, age in days; -1 when unknown)."""
    rel = t0.OUTPUT_RELATIVE.as_posix()
    if persisted is None:
        return [{"key": "PASS.TIER0:missing", "severity": "REVIEW",
                 "text": f"{rel} is missing; regenerate it: tools/staging/refresh-tier0.ps1"}], -1.0
    finds = []
    when = generated_at(persisted, t0.GENERATED_UTC_PREFIX)
    age = (now - when).total_seconds() / 86400 if when else -1.0
    stale = t0.normalized_for_check(persisted) != t0.normalized_for_check(rendered)
    if stale and (age < 0 or age >= lim["age_review"]):
        how_old = f"generated {age:.0f} days ago" if age >= 0 else "generation stamp unreadable"
        finds.append({"key": "PASS.TIER0:stale", "severity": "REVIEW",
                      "text": f"{rel} no longer matches the tree ({how_old}); refresh it: "
                              f"tools/staging/refresh-tier0.ps1, or let the next commit's hook do it"})
    size = len(persisted.replace("\r\n", "\n").encode("utf-8"))
    if size > t0.SIZE_TARGET:
        finds.append({"key": "PASS.TIER0:size", "severity": "REVIEW",
                      "text": f"{rel} is {size} B, over the generator's {t0.SIZE_TARGET} B target"})
    return finds, age


def budget_findings(sb, root: Path) -> list[dict]:
    """sb: the check_seed_budget module. One finding per seed over or near its own ceiling."""
    finds = []
    for rel in sb.DEFAULT_TARGETS:
        p = root / rel
        if not p.is_file():
            continue
        raw = p.read_bytes()
        budget = sb.declared_budget(raw.decode("utf-8", errors="replace"))
        if budget is None:
            continue
        head = budget - len(raw)
        if head < 0:
            finds.append({"key": f"PASS.TIER0:budget:{rel}", "severity": "FAIL",
                          "text": f"{rel} is {len(raw)} B, OVER its declared {budget} B ceiling by {-head} B; "
                                  f"demote (move) content to a tier-2 document"})
        elif head < budget * sb.TIGHT_FRACTION:
            finds.append({"key": f"PASS.TIER0:budget:{rel}", "severity": "REVIEW",
                          "text": f"{rel} is {len(raw)} B of {budget} B ({head} B headroom, under "
                                  f"{round(100 * sb.TIGHT_FRACTION)}%); demote before the next addition"})
    return finds


def check_tier0(root: Path, now: dt.datetime | None = None) -> tuple[str, float, str, list[dict]]:
    """The PASS.TIER0 entry point for run_passes.py."""
    now = now or dt.datetime.now(dt.timezone.utc)
    lim = limits("PASS.TIER0", root / "tools" / "passes" / "passes.csv")
    t0 = _load("generate_tier0_state", root / "labtalk" / "ai_portal" / "generate_tier0_state.py")
    sb = _load("check_seed_budget", root / "tools" / "staging" / "check_seed_budget.py")
    target = root / t0.OUTPUT_RELATIVE
    persisted = target.read_text(encoding="utf-8", errors="replace") if target.is_file() else None
    finds, age = tier0_findings(persisted, t0.render(root), now, lim, t0)
    finds += budget_findings(sb, root)
    sev = "FAIL" if any(f["severity"] == "FAIL" for f in finds) else ("REVIEW" if finds else "OK")
    n_budget = sum(":budget:" in f["key"] for f in finds)
    summary = (f"Tier 0 {'age ' + format(age, '.1f') + ' days' if age >= 0 else 'age unknown'}; "
               f"{len(sb.DEFAULT_TARGETS)} budgeted seed(s), {n_budget} over or tight")
    return sev, max(age, 0.0), summary, finds


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("check", choices=["tier0"])
    ap.add_argument("--root", type=Path, default=ROOT)
    a = ap.parse_args(argv)
    sev, metric, summary, finds = check_tier0(a.root.resolve())
    print(f"{sev}  {summary}")
    for f in finds:
        print(f"  {f['severity']:6} {f['text']}")
    return {"OK": 0, "REVIEW": 3, "FAIL": 4}[sev]


if __name__ == "__main__":
    raise SystemExit(main())
