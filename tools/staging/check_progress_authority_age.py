#!/usr/bin/env python3
"""Advisory: is the website's progress authority older than the newest closed run?

WHAT IT CATCHES, AND WHY NOTHING ELSE DOES
------------------------------------------
`public/artifacts/documentation-progress-v1.json` is the authority for ELEVEN of
the site's sixteen freshness contracts. Every one of those contracts compares a
PAGE to the AUTHORITY. None compares the authority to the engine. So the pages can
agree with the authority, the authority can agree with itself, and the whole
cluster can sit weeks behind the tree with every contract green -- which is the
defect the authority's own generator header was written about:

    "the pages agreed with the authority and the authority agreed with itself,
    and nothing compared either to the engine."

Measured 2026-11-15: the authority read `as_of_date 2026-09-25` and
`run_id DOCFLUSH-20260924-001` while two further runs had closed or opened, and
four measurable fields had drifted (help_lines +257, help_arguments +283,
help_reachable_topics +4, canonical_harvest_rows +846). Fifty-one days.

`check_site_artifacts.py` reports exactly this kind of drift -- for the two
authorities whose generators are `.mjs` files in the site tree, which is what its
`scripts/derive-*-authority.mjs` glob finds. The progress authority's generator is
`tools/fullstack_docs/derive_documentation_progress.py`, Python, in THIS tree, so
it is never asked. Two artifacts watched on every commit; the one feeding eleven
contracts watched only by preflight step 9, which runs during a flush -- the one
time somebody is already looking.

WHAT IT DELIBERATELY DOES NOT DO
--------------------------------
It does NOT re-derive, and it does not compare field values. That needs the
generator, the engine tree and -- for two fields -- a website build, which is the
circular Phase 8 order the lane's field notes record. Comparing a DATE to a RUN ID
needs none of that, costs milliseconds, and catches the case above.

This is the narrow instrument, not the right one. The right one is to widen
`check_site_artifacts.py` so it asks EVERY generator for `--artifact-path`
regardless of language instead of globbing one extension in one tree. That is a
gate redesign and an owner call; this fires in the meantime.

ADVISORY, NEVER BLOCKING. A stale authority is a thing to re-derive, not a reason
to refuse a commit, and a gate that blocked on it would teach people to stop
closing runs. Exit 3 is the house signal for "advisory fired" --
`check_session_log_row.py` uses the same.

    exit 0   current, or not measurable (no site, no authority, no closed runs)
    exit 3   the authority predates the newest CLOSED run
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys

LABEL = "progress-authority-age"
ARTIFACT_REL = os.path.join("public", "artifacts", "documentation-progress-v1.json")
RUNS_REL = os.path.join("docs", "maintenance", "lanes", "full_stack_documentation", "runs")
CLOSEOUT = "GATE7_CLOSEOUT_V1.md"
RUN_RE = re.compile(r"^DOCFLUSH-(\d{8})-(\d{3})$")


def repo_root() -> str:
    here = os.path.dirname(os.path.abspath(__file__))
    cur = here
    while True:
        if os.path.exists(os.path.join(cur, ".git")) and \
           os.path.exists(os.path.join(cur, "AI_README.md")):
            return cur
        parent = os.path.dirname(cur)
        if parent == cur:
            return os.path.abspath(os.path.join(here, "..", ".."))
        cur = parent


def closed_runs(root: str):
    """Every DOCFLUSH run directory that carries a Gate 7 closeout, newest first.

    A run with no closeout is NOT counted. An open run proves work started, not
    that anything was accepted, and this check must not nag about a flush that is
    still in progress -- that is what preflight step 9 is for.
    """
    base = os.path.join(root, RUNS_REL)
    if not os.path.isdir(base):
        return []
    out = []
    for name in os.listdir(base):
        m = RUN_RE.match(name)
        if not m:
            continue
        if os.path.isfile(os.path.join(base, name, CLOSEOUT)):
            out.append((m.group(1), m.group(2), name))
    return sorted(out, reverse=True)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--site-root", default=os.environ.get("X64BASE_SITE_ROOT"),
                    help="website tree. Defaults to X64BASE_SITE_ROOT. There is "
                         "deliberately no hardcoded path: a clone path is "
                         "machine-specific, which is the rule the site's own "
                         "derivers state.")
    a = ap.parse_args(argv)

    root = repo_root()
    runs = closed_runs(root)
    if not runs:
        print(f"{LABEL}: skipped -- no closed DOCFLUSH run to compare against")
        return 0

    newest_date, newest_seq, newest_name = runs[0]

    if not a.site_root:
        # NOT a failure and NOT silence. A clone without the site cannot answer,
        # and saying which is the difference between this check and the family of
        # checks that report an absence as a pass.
        print(f"{LABEL}: NOT MEASURED -- no --site-root and no X64BASE_SITE_ROOT. "
              f"Newest closed run is {newest_name}; the authority was not read.")
        return 0

    path = os.path.join(a.site_root, ARTIFACT_REL)
    if not os.path.isfile(path):
        print(f"{LABEL}: NOT MEASURED -- no authority at {path}")
        return 0

    try:
        with open(path, encoding="utf-8") as fh:
            auth = json.load(fh)
    except (OSError, ValueError) as exc:
        print(f"{LABEL}: NOT MEASURED -- authority unreadable: {exc}")
        return 0

    if not isinstance(auth, dict):
        print(f"{LABEL}: NOT MEASURED -- authority is not a JSON object")
        return 0
    as_of = str(auth.get("as_of_date") or "")
    vertical = auth.get("current_vertical") or {}
    if not isinstance(vertical, dict):
        print(f"{LABEL}: NOT MEASURED -- authority current_vertical is not an object")
        return 0
    run_id = str(vertical.get("run_id") or "")
    m = RUN_RE.match(run_id)
    if not m:
        print(f"{LABEL}: NOT MEASURED -- authority run_id {run_id!r} is not a "
              f"DOCFLUSH id")
        return 0

    auth_key = (m.group(1), m.group(2))
    newest_key = (newest_date, newest_seq)

    if auth_key >= newest_key:
        print(f"{LABEL}: PASS -- authority names {run_id} (as_of {as_of}); "
              f"newest closed run is {newest_name}")
        return 0

    behind = [n for d, s, n in runs if (d, s) > auth_key]
    print(f"{LABEL}: STALE -- the authority names {run_id} (as_of {as_of}) and "
          f"{len(behind)} closed run(s) are newer: {', '.join(behind)}")
    print(f"  ELEVEN freshness contracts resolve against this artifact and all of "
          f"them compare a PAGE to it, never it to the engine, so they stay green "
          f"while it ages.")
    print(f"  Re-derive per the Phase 8 order in the lane field notes: build "
          f"first for the page counts, then --static-pages/--indexed-pages, then "
          f"read check-site-freshness's `missing:` lines. Do NOT re-derive blind "
          f"-- on 2026-09-25 that would have published "
          f"publication_authorized=true for an unpublished run.")
    return 3


if __name__ == "__main__":
    raise SystemExit(main())
