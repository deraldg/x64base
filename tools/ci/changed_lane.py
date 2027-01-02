# @dottalk.file v1
# subsystem: ci
# layer: gate
# owns: the choice between a full build and "papers only" for the GitHub workflows
# project: project.x64base.runtime
# lane: AIF-191
# owner: member.derald
# status: candidate
# entry: python3 tools/ci/changed_lane.py  (reads the GitHub Actions environment)
# invoked_by: .github/workflows/ci.yml and build-windows.yml (changes job)
"""Decide whether a commit needs the builds (owner "do it", 2026-12-22 PT).

Papers only: every changed file is on the short safe list below, so the three
builds are skipped. Anything else, and anything this script is unsure of, gets
the full set: an unknown file type, an odd file name, a failed git or GitHub
call, any branch but development.

What a change is compared with:

* A pull request into development: with development (the merge commit's first
  parent), so the whole pull request counts, not only its last push.
* A push to development: with the newest commit whose run of the SAME workflow
  was green. Not with the previous push: a newer push cancels the running build,
  so comparing with the previous push would let a page merged after an engine
  change hide that change.

Once a day: a push to development gets the full build when none was green in the
last 24 hours, so a file wrongly on the safe list shows up. This is not a cron
job, because GitHub runs scheduled workflows from the default branch only, which
is main here, and main is an unrelated history.

To add to the safe list: delete such files from a scratch clone, then configure,
build and run ctest there. Every result must match a normal clone.
"""
from __future__ import annotations

import json
import os
import re
import subprocess
import sys
from datetime import datetime, timedelta, timezone

FULL_BUILD_EVERY = timedelta(hours=24)

SAFE = [
    # Documents and pictures. dottalkpp/ is left out on purpose: its .md files ship
    # in the package (one folder of it is at the end of this list). docs/ .txt is left out too: xwp_vectors_test reads one.
    re.compile(r"(docs|coordination|labtalk|selfdoc)/.+\.(md|mmd|png|jpg|jpeg|gif|svg)"),
    re.compile(r"[^/]+\.md"),
    # Queue rows and lane-number claims.
    re.compile(r"coordination/DEV_QUEUE\.csv"),
    re.compile(r"coordination/aif/AIF-\d+\.claim"),
    # Project lists, website and manual tables, proof transcripts. No build and no test
    # of the full set reads them; their own Python tests run on no GitHub job.
    re.compile(r"labtalk/registries/.+\.yaml"),
    re.compile(r"tools/fullstack_docs/website_[^/]+\.(csv|yaml)"),
    re.compile(r"tools/manualgen/manual_assembly_manifest\.yaml"),
    re.compile(r"docs/.+\.csv"),
    re.compile(r"labtalk/proofs/runs/.+\.txt"),
    # The boat company, Oregon Rain Forest (owner "yes", 2026-12-25 PT): scripts, documents,
    # pictures and reports that no build and no test reads. Its files do ship in the
    # DEVELOPMENT package, but no job this rule can skip publishes that package: ci.yml
    # uploads LEAN, and release.yml never asks this script. The folder names left out are the
    # ones build_product_inventory.py refuses to package, which the package_manifest tests catch.
    re.compile(r"dottalkpp/data/systems/oregon_rain_forest/"
               r"(?!(?:.*/)?(?i:lmdb|og|scratch|tmp|[^/]*\.cdx\.d)/)"
               r".+\.(css|html|jpg|json|md|png|ps1|py|svg|txt|woff2|yaml)"),
    # The yogurt creamery, Long Tom Creamery: the same kind of folder as the boat company's, for the same reasons.
    re.compile(r"dottalkpp/data/systems/long_tom_creamery/"
               r"(?!(?:.*/)?(?i:lmdb|og|scratch|tmp|[^/]*\.cdx\.d)/)"
               r".+\.(css|html|jpg|json|md|png|ps1|py|svg|txt|yaml)"),
    # The code sample companies share, taken out of the boat company's folder. Same reasons, same names left out. Its scripts are not
    # on the list: Cascade V2's tests run them (src/CMakeLists.txt).
    re.compile(r"dottalkpp/data/systems/company_kit/"
               r"(?!(?:.*/)?(?i:lmdb|og|scratch|tmp|[^/]*\.cdx\.d)/)"
               r".+\.md"),
]
# A name Windows cannot check out (a colon, a trailing dot, ...) must meet the Windows build.
PLAIN_NAME = re.compile(r"[A-Za-z0-9._ /-]+")
PLAIN_MODES = {"000000", "100644"}  # absent, or an ordinary file: no symlink, no submodule


def is_paper(path: str) -> bool:
    return bool(PLAIN_NAME.fullmatch(path)) and any(p.fullmatch(path) for p in SAFE)


def parse_raw(raw: str) -> list[tuple[str, bool]]:
    """`git diff --raw --no-renames -z` as (path, plain file) pairs."""
    parts = raw.split("\0")
    out = []
    for meta, path in zip(parts[0::2], parts[1::2]):
        old_mode, new_mode = meta.lstrip(":").split()[:2]
        out.append((path, old_mode in PLAIN_MODES and new_mode in PLAIN_MODES))
    return out


def judge(changes: list[tuple[str, bool]]) -> tuple[bool, str]:
    """(build?, why) for a list of changed files."""
    if not changes:
        return True, "no changed files found"
    other = [path for path, plain in changes if not (plain and is_paper(path))]
    if other:
        more = f" and {len(other) - 1} more" if len(other) > 1 else ""
        return True, f"not on the safe list: {other[0]}{more}"
    return False, f"papers only: {len(changes)} file(s), all on the safe list"


def run(*cmd: str) -> str:
    return subprocess.run(cmd, check=True, capture_output=True, encoding="utf-8").stdout


def api(path: str) -> dict:
    return json.loads(run("gh", "api", path))


def changed(base: str) -> list[tuple[str, bool]]:
    return parse_raw(run("git", "diff", "--raw", "--no-renames", "-z", base, "HEAD"))


def built(repo: str, run_id: int) -> bool:
    """Did this run really build, or was it a papers-only run?"""
    jobs = api(f"repos/{repo}/actions/runs/{run_id}/jobs?per_page=100")["jobs"]
    return any(s["name"] == "Build" and s["conclusion"] == "success"
               for j in jobs for s in j.get("steps") or [])


def green_runs(repo: str, workflow: str) -> list[dict]:
    """Green runs on development itself, newest first. A fork's pull request can
    come from a branch that is also called development, so pull requests are out."""
    runs = api(f"repos/{repo}/actions/workflows/{workflow}/runs"
               "?branch=development&status=success&per_page=50")["workflow_runs"]
    return [r for r in runs if r["event"] in ("push", "workflow_dispatch")]


def decide(env: dict[str, str], now: datetime) -> tuple[bool, str]:
    event = env.get("GITHUB_EVENT_NAME", "")
    if event == "pull_request":
        if env.get("GITHUB_BASE_REF") != "development":
            return True, "a pull request into a branch other than development is always built"
        return judge(changed("HEAD^1"))
    if event != "push" or env.get("GITHUB_REF") != "refs/heads/development":
        return True, "only development and pull requests into it can skip the builds"

    repo = env["GITHUB_REPOSITORY"]
    workflow = env["GITHUB_WORKFLOW_REF"].split("@")[0].rsplit("/", 1)[1]
    runs = green_runs(repo, workflow)
    if not runs:
        return True, "no green run on development to compare with"
    recent = [r for r in runs
              if now - datetime.fromisoformat(r["created_at"].replace("Z", "+00:00")) < FULL_BUILD_EVERY]
    if not any(built(repo, r["id"]) for r in recent):
        return True, "no green full build of development in the last 24 hours"
    base = runs[0]["head_sha"]
    run("git", "fetch", "--quiet", "--depth=1", "origin", base)
    build, why = judge(changed(base))
    return build, f"{why} (since the green run at {base[:9]})"


def main() -> int:
    try:
        build, why = decide(dict(os.environ), datetime.now(timezone.utc))
    except Exception as exc:  # unsure means build
        detail = (getattr(exc, "stderr", None) or str(exc)).strip()
        build, why = True, f"could not tell what changed ({type(exc).__name__}: {detail})"
    line = " ".join(f"{'Full build' if build else 'Builds skipped'}: {why}".split())
    print(line)
    for name, text in (("GITHUB_OUTPUT", f"build={'true' if build else 'false'}"),
                       ("GITHUB_STEP_SUMMARY", line)):
        if os.environ.get(name):
            with open(os.environ[name], "a", encoding="utf-8") as f:
                f.write(text + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
