#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Manual drift gate -- MANUAL-ASSEMBLY lane, M4.

Fails the build when a *generated* region of the committed assembled manual no
longer matches what its generator produces from current source. This is the
manual-side twin of the AIF-025 catalog checks and the AIF-032 diagram check.

How it works:
  1. Re-assemble the manual fresh into a temp dir (from CURRENT source).
  2. Slice both the committed manual and the fresh manual into per-part MAN
     regions (by part id).
  3. Normalise volatile tokens (build timestamps) and compare each region.
  4. Classify each mismatch by the part's class/mode:
        generated / bind   -> FAIL  (stale generated content; blocks the build)
        derived  (candidate)
        maintained (authored)
        reported (append)  -> REVIEW (regenerate-or-review signal; non-blocking)
        static             -> SKIP

Exit code is nonzero only if a FAIL-severity region drifted, so the gate can sit
on the fullstack push (2 = could not run: no committed manual, or the fresh
assembly failed).

The fresh build goes in a scratch directory on the SAME VOLUME as the
repository (default: <repo>/tmp/, gitignored). The assembler rebases chapter
links relative to its output directory, and os.path.relpath cannot cross
Windows drives: a C: temp dir against a D: repo failed every run (MR5 blocker
recorded 2026-10-15). Acceptance stays gated elsewhere; this only detects
staleness. Target Python 3.12; runs on 3.10.
"""

import os
import re
import sys
import json
import argparse
import shutil
import tempfile
import subprocess

import yaml

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
MANIFEST = os.path.join(HERE, "manual_assembly_manifest.yaml")
ASSEMBLER = os.path.join(HERE, "assemble_manual.py")
COMMITTED_MD = os.path.join(
    ROOT, "docs/manuals/developer/manualgen/generated/assembled/developer_manual_assembled_v1.md"
)
DRIFT_REPORT = os.path.join(
    ROOT, "docs/manuals/developer/manualgen/generated/assembled/drift_report_v1.json"
)

TS = re.compile(r"\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z")


def rd(path):
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        return f.read()


def slice_region(text, pid):
    """Return the inner body of the MAN region for `pid` (anchors excluded)."""
    pat = (
        r"^<!-- MAN:(?:BEGIN|APPEND) id=%s [^\n]*-->\n(.*?)\n<!-- MAN:END id=%s -->"
        % (re.escape(pid), re.escape(pid))
    )
    m = re.search(pat, text, re.S | re.M)
    return m.group(1) if m else None


LINK = re.compile(r"\]\(([^)\n]+)\)")


def _repo_link(target, base_dir):
    """Rewrite a relative link target as a repo-relative path.

    The assembler rebases maintained-chapter links against its own output
    directory, so the committed manual and the fresh scratch build spell the
    same target differently. Comparing raw text made every chapter with a
    relative link report drift between two builds of identical source.
    """
    if target.startswith(("#", "/")) or re.match(r"^[A-Za-z][A-Za-z0-9+.-]*:", target):
        return target
    path, marker, fragment = target.partition("#")
    resolved = os.path.normpath(os.path.join(base_dir, path))
    try:
        label = os.path.relpath(resolved, ROOT).replace("\\", "/")
    except ValueError:
        label = resolved.replace("\\", "/")
    return "<repo>/" + label + (marker + fragment if marker else "")


def norm(s, base_dir=None):
    if s is None:
        return None
    s = TS.sub("<TS>", s)
    if base_dir is not None:
        s = LINK.sub(lambda m: "](" + _repo_link(m.group(1), base_dir) + ")", s)
    return s.strip()


def severity_for(part):
    if part["region_mode"] == "bind" or part["class"] == "generated":
        return "FAIL"
    if part["class"] == "static":
        return "SKIP"
    return "REVIEW"


def parse_args(argv=None):
    ap = argparse.ArgumentParser(
        description="Manual drift gate (MANUAL-ASSEMBLY M4): re-assemble the manual "
        "from current source and compare each MAN region with the committed "
        "assembled manual. Exit 0 PASS, 1 FAIL drift or missing region, 2 could not run.")
    ap.add_argument("--manual", default=COMMITTED_MD,
                    help="assembled manual to check (default: %(default)s)")
    ap.add_argument("--report", default=DRIFT_REPORT,
                    help="where to write the drift report JSON (default: %(default)s)")
    ap.add_argument("--scratch-root", default=os.path.join(ROOT, "tmp"),
                    help="parent of the fresh-build scratch dir; must be on the repository's "
                         "volume (default: %(default)s)")
    return ap.parse_args(argv)


def path_label(path):
    """Repo-relative when possible; absolute only across volumes."""
    try:
        return os.path.relpath(path, ROOT).replace("\\", "/")
    except ValueError:
        return os.path.abspath(path).replace("\\", "/")


def same_volume(a, b):
    drive_a = os.path.splitdrive(os.path.abspath(a))[0].lower()
    drive_b = os.path.splitdrive(os.path.abspath(b))[0].lower()
    return drive_a == drive_b


def main(argv=None):
    args = parse_args(argv)
    committed_path = os.path.abspath(args.manual)
    if not os.path.exists(committed_path):
        print("ERROR: no committed manual at %s — run assemble_manual.py first." % committed_path,
              file=sys.stderr)
        return 2
    if not same_volume(args.scratch_root, ROOT):
        print("ERROR: --scratch-root %s is not on the repository's volume (%s)."
              % (args.scratch_root, ROOT), file=sys.stderr)
        return 2

    manifest = yaml.safe_load(rd(MANIFEST))
    parts = sorted(manifest["parts"], key=lambda p: p["order"])

    # 1. fresh build into a temp dir -- built the same way as the manual under
    # test: a --public build is redacted, so comparing it with a default build
    # would report every redacted line as drift.
    public = False
    report_path = os.path.join(os.path.dirname(committed_path), "assembly_report_v1.json")
    if os.path.exists(report_path):
        try:
            public = bool(json.loads(rd(report_path)).get("public"))
        except ValueError:
            public = False
    os.makedirs(args.scratch_root, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="manual_drift_", dir=args.scratch_root)
    try:
        r = subprocess.run(
            [sys.executable, ASSEMBLER, "--out-dir", tmp] + (["--public"] if public else []),
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if r.returncode != 0:
            print("ERROR: fresh assembly failed:\n" + r.stdout.decode(), file=sys.stderr)
            return 2
        fresh_md = rd(os.path.join(tmp, "developer_manual_assembled_v1.md"))
        committed_md = rd(committed_path)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    results = []
    fails, reviews, missing = 0, 0, 0
    for p in parts:
        pid = p["id"]
        sev = severity_for(p)
        if sev == "SKIP":
            results.append({"id": pid, "status": "skip", "severity": "SKIP"})
            continue
        # Only source_file parts have their links rebased by the assembler;
        # every other region is emitted verbatim and is compared verbatim.
        rebased = bool(p.get("source_file"))
        a = norm(slice_region(committed_md, pid), os.path.dirname(committed_path) if rebased else None)
        b = norm(slice_region(fresh_md, pid), tmp if rebased else None)
        if a is None or b is None:
            missing += 1
            results.append(
                {"id": pid, "status": "region-missing", "severity": "ERROR",
                 "committed_found": a is not None, "fresh_found": b is not None}
            )
            continue
        if a == b:
            results.append({"id": pid, "status": "match", "severity": sev})
        else:
            if sev == "FAIL":
                fails += 1
            else:
                reviews += 1
            results.append({"id": pid, "status": "DRIFT", "severity": sev})

    report = {
        "schema": "dottalk.manual.drift_report.v1",
        "manual": path_label(committed_path),
        "public_build": public,
        "parts_checked": sum(1 for r in results if r["status"] != "skip"),
        "fail_drift": fails,
        "review_drift": reviews,
        "region_missing": missing,
        "gate": "PASS" if (fails == 0 and missing == 0) else "FAIL",
        "results": results,
    }
    os.makedirs(os.path.dirname(os.path.abspath(args.report)), exist_ok=True)
    with open(args.report, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)

    # console summary
    print("MANUAL DRIFT GATE")
    for r in results:
        if r["status"] in ("DRIFT", "region-missing"):
            print("  [%s] %-28s %s" % (r["severity"], r["id"], r["status"]))
    print(
        "gate=%s  fail=%d  review=%d  missing=%d  (checked %d)"
        % (report["gate"], fails, reviews, missing, report["parts_checked"])
    )
    if reviews and fails == 0 and missing == 0:
        print("  (review-level drift is non-blocking: regenerate-or-review)")
    return 0 if (fails == 0 and missing == 0) else 1


if __name__ == "__main__":
    sys.exit(main())
