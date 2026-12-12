#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: messaging
# layer: gate
# owns: the hard-coded output text ratchet and the message-store drift ratchet
# project: project.x64base.runtime
# lane: AIF-060
# owner: member.derald
# status: candidate
# entry: python tools/staging/check_message_literals.py
# invoked_by: tools/staging/prepush_gate.py
"""check_message_literals.py -- does user-facing text still reach the catalog?

WHY (measured 2026-12-09)
    The messaging lane went quiet on 2026-06-25 and nothing guarded it. Six
    months later 178 of the 492 source files added since then printed text
    without the message catalog, and the catalog store had fallen 326 messages
    behind the compiled registry. Nobody decided that; nothing was looking.

WHAT IT CHECKS, TWO RATCHETS, ONE BASELINE
    1. Hard-coded output text, per file: the count of output literals that
       tools/fullstack_docs/message_inventory.py scan_file() finds
       (cout/cerr/out()/os/err << "..." and throw X("...")). A file whose
       count went UP is NEW. A file whose count went DOWN is FIXED.
    2. Message-store drift: the drift count from message_inventory.py drift.
       Up is NEW, down is FIXED.

    The baseline is tools/staging/message_literals_baseline.txt, one line per
    file, `<count>\t<path>`, plus one `<count>\tDRIFT` line. Lower the baseline
    when something is fixed (`--write-baseline`); a baseline that only ever
    grows stops being a measurement.

ADVISORY ON PURPOSE, LIKE check_field_write_callers.py
    The backlog is real (about 3,000 literal sites). A gate that blocks every
    commit on day one gets switched off, and a switched-off gate measures
    nothing. Exit 0 = unchanged or better, 1 = something moved up.

EXEMPT
    Test drivers and dev tools (src/tests/, tests/, tools/) are not
    user-facing. bindings/odbc/ is exempt by owner ruling (2026-12-09): ODBC
    diagnostics stay English, keyed by SQLSTATE. Both lists live in
    message_inventory.py so the report and the gate cannot disagree.

THE COUNT IS A PATTERN MATCH
    It misses text built other ways and counts some strings that are not
    user-facing. Moving a string to the catalog lowers it; that is the only
    property a ratchet needs.

    python tools/staging/check_message_literals.py
    python tools/staging/check_message_literals.py --write-baseline
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "tools" / "fullstack_docs"))
import message_inventory as mi  # noqa: E402

BASELINE = HERE / "message_literals_baseline.txt"
DRIFT_KEY = "DRIFT"


def measure(root: Path) -> dict[str, int]:
    """One pass over the census: per-file literal counts, then drift."""
    inv = mi.inventory(root, None)
    counts = {r["path"]: r["literals"] for r in inv["files"]
              if r["literals"] and not r["exempt"]}
    try:
        d = mi.drift(root, inv["_used_ids"])
    except mi.StoreMissing as e:
        # A fresh lane worktree has no store (its .dbf files are local state).
        # Say so and leave DRIFT out: a missing measurement is not a zero.
        print(f"message literals: store drift NOT MEASURED -- {e}")
        return counts
    if d.get("store_source") == "main checkout":
        print("message literals: no store in this tree; drift measured against the main checkout's store")
    counts[DRIFT_KEY] = mi.drift_count(d)
    return counts


def read_baseline(path: Path) -> dict[str, int]:
    out: dict[str, int] = {}
    if not path.exists():
        return out
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        n, key = line.split("\t", 1)
        out[key] = int(n)
    return out


def write_baseline(path: Path, counts: dict[str, int]) -> None:
    head = ("# check_message_literals.py baseline. One line per file: count, TAB,\n"
            "# path. The message-store drift is the line whose path is DRIFT.\n"
            "# Regenerate: python tools/staging/check_message_literals.py --write-baseline\n")
    body = "".join(f"{n}\t{k}\n" for k, n in sorted(counts.items()))
    path.write_text(head + body, encoding="utf-8")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=str(ROOT))
    ap.add_argument("--baseline", default=str(BASELINE))
    ap.add_argument("--write-baseline", action="store_true")
    a = ap.parse_args(argv)
    root, base_path = Path(a.root).resolve(), Path(a.baseline)

    now = measure(root)
    if a.write_baseline:
        if DRIFT_KEY not in now:
            print("message literals: refusing to write a baseline without a drift measurement")
            return 2
        write_baseline(base_path, now)
        lit = sum(n for k, n in now.items() if k != DRIFT_KEY)
        print(f"message literals baseline written: {len(now) - 1} file(s), "
              f"{lit} literal(s), drift {now[DRIFT_KEY]}")
        return 0

    base = read_baseline(base_path)
    if not base:
        print(f"message literals: no baseline at {base_path}; run with "
              "--write-baseline once. NOT blocking.")
        return 0
    worse = sorted((k, base.get(k, 0), n) for k, n in now.items() if n > base.get(k, 0))
    better = sorted((k, b, now.get(k, 0)) for k, b in base.items()
                    if now.get(k, 0) < b and not (k == DRIFT_KEY and k not in now))
    lit_now = sum(n for k, n in now.items() if k != DRIFT_KEY)
    print(f"message literals: {lit_now} hard-coded output literal(s) in "
          f"{len(now) - (DRIFT_KEY in now)} file(s); message-store drift "
          f"{now[DRIFT_KEY] if DRIFT_KEY in now else 'not measured'}")
    for k, b, n in worse:
        print(f"  NEW    {k}: {b} -> {n}")
    for k, b, n in better:
        print(f"  FIXED  {k}: {b} -> {n}  (lower the baseline: --write-baseline)")
    return 1 if worse else 0


if __name__ == "__main__":
    raise SystemExit(main())
