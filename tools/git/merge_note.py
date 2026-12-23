#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: the "Safe to merge" note at the top of a pull request body: which project it is from, whether it adds a regression spec, what merges first
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python tools/git/merge_note.py --project x64base
# invoked_by: tools/git/New-LanePR.ps1, or by hand in a lane worktree
"""
Print the note that opens every pull request body (owner "yes" 2026-12-22 PT,
after PR 753 came from another project and nobody could say at a glance whether
it was safe to merge; docs/maintenance/AI_LANE_BRANCH_PR_WORKFLOW_V1.md, "The
merge note").

    **Safe to merge:** yes, once the checks are green
    - Project: ArcticTalk
    - Adds a regression spec: no
    - Depends-on: nothing

The spec line is measured, not claimed: kRegressionSpecs at HEAD against the
commit the lane was cut from, read with tools/reports/regression_index.py. It
shows the hand-maintained count, because two PRs that each add a spec raise it
to the same number, merge without a conflict, and then break the build.

"Depends-on: #N" is the line tools/git/pr_queue.py already reads, so the note
is the only place a dependency is written.

  python tools/git/merge_note.py --project x64base
  python tools/git/merge_note.py --project LabTalk --depends-on 728 744
  python tools/git/merge_note.py --project x64base --not-yet "waiting for a Windows run"

It changes nothing: no git write, no network. Exit code 0, or 2 when git or the
spec table could not be read (it never guesses "no").
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "reports"))
import regression_index as ri  # noqa: E402

COUNT = re.compile(r"std::array<RegressionSpec,\s*(\d+)>\s*kRegressionSpecs")


def git(root: Path, *args: str) -> str:
    out = subprocess.run(["git", "-C", str(root), *args], capture_output=True,
                         text=True, encoding="utf-8", errors="replace")
    if out.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed: {out.stderr.strip()}")
    return out.stdout


def specs_at(root: Path, ref: str) -> tuple[list[str], int]:
    """(spec names, declared count) at a commit; ([], 0) when the tree has no
    spec table at all, as on the site branch."""
    path = Path(ri.REG_CPP).as_posix()
    if not git(root, "ls-tree", "--name-only", ref, "--", path).strip():
        return [], 0
    text = git(root, "show", f"{ref}:{path}")
    count = COUNT.search(text)
    if not count:
        raise RuntimeError(f"no kRegressionSpecs count in {path} at {ref}")
    with tempfile.TemporaryDirectory() as tmp:
        copy = Path(tmp) / path
        copy.parent.mkdir(parents=True)
        copy.write_text(text, encoding="utf-8")
        return [s["name"] for s in ri.parse_specs(Path(tmp))], int(count.group(1))


def spec_line(before: tuple[list[str], int], after: tuple[list[str], int]) -> str:
    added = [n for n in after[0] if n not in before[0]]
    if not added:
        return "no"
    return (f"yes, {', '.join(added)} (count {before[1]} -> {after[1]}; if another PR that "
            "adds one merges first, update this one before merging)")


def render(project: str, specs: str, depends: list[int], not_yet: str = "") -> str:
    nums = ", ".join(f"#{n}" for n in sorted(set(depends)))
    if not_yet:
        verdict = f"not yet: {not_yet}"
    elif nums:
        verdict = f"yes, after {nums}, once the checks are green"
    else:
        verdict = "yes, once the checks are green"
    return "\n".join([
        f"**Safe to merge:** {verdict}",
        f"- Project: {project}",
        f"- Adds a regression spec: {specs}",
        f"- Depends-on: {nums or 'nothing'}",
    ])


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="The merge note for the top of a pull request body.")
    ap.add_argument("--project", required=True,
                    help="the project the work is from (CONNECTED_PROJECTS_PLAYBOOK_V1.md section 6)")
    ap.add_argument("--base", default="origin/development",
                    help="ref the lane was cut from (default origin/development)")
    ap.add_argument("--depends-on", nargs="*", default=[], metavar="N",
                    help="open PRs that must merge first")
    ap.add_argument("--not-yet", default="", metavar="WHY", help="why it should not merge yet")
    a = ap.parse_args(argv)
    try:
        depends = [int(n.lstrip("#")) for arg in a.depends_on for n in re.split(r"[,\s]+", arg) if n]
    except ValueError:
        ap.error("--depends-on takes PR numbers")
    try:
        root = Path(git(Path.cwd(), "rev-parse", "--show-toplevel").strip())
        cut = git(root, "merge-base", a.base, "HEAD").strip()
        specs = spec_line(specs_at(root, cut), specs_at(root, "HEAD"))
    except RuntimeError as e:
        print(f"STOP: {e}", file=sys.stderr)
        return 2
    print(render(a.project, specs, depends, a.not_yet))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
