#!/usr/bin/env python3
"""Emit the COMMAND PROVENANCE INDEX: topic -> declaring source file and line.

A SEARCH LIMITER, not an authority. Given a topic key it answers "which source
file declares this surface, at which line" so nobody greps the tree to find it.

WHY, MEASURED (2026-09-25, repeated 2026-11-14 -- the greps still time out):
    grep -rln 'COPY USAGE' --include=*.cpp --include=*.h .   TIMED OUT, 120,000 ms
    the same grep scoped to src/ by GUESSING                      4,612 ms,
                                                   2 files, 1 a false positive
    a lookup in this index                                   sub-millisecond,
                                                   1 file, exact line, no noise

PORTAL_SEARCH_MAP_V1.md line 8 has recorded the timeout since 2026-08-08;
tools/search/verified_search.py (2026-09-24) stops a timeout being reported as an
absence. This removes the scan rather than making it honest.

IT READS THE SOURCE TREE, AND THAT IS A CORRECTION
--------------------------------------------------
The first version of this tool read the PROVENANCE lines of the gated CONTRACT_*
family out of a dated help.bak-* store. That was wrong twice, and both were
measured on 2026-11-14, fifty days after it was written:

  THE SOURCE WAS EVAPORATING. Only two stores ever carried the family --
  help.bak-20260825 (9,514 rows) and help.bak-20260901 (9,990). The three
  AIF-171 backups taken in October carry ZERO, because the family was gated at
  helpdata_source_miner.cpp:1770 on 2026-09-13. Ten backup directories were
  pruned between those two September dates. So the index's only source was two
  aging directories in a tree with a demonstrated pruning habit.

  AND IT WAS ALREADY STALE BOTH WAYS. Against the live tree: 21 topics existed
  in source that the backup never had, and 5 topics in the backup are gone from
  source (DOT|CANARY, DOT|ELSE, DOT|ERP, EDU|IDX genuinely removed). A pointer
  set derived from a snapshot rots in both directions and nothing said so.

The source tree is what the provenance line was a RECORDING of. Reading it
directly removes the backup dependency, is current by construction, and makes the
freshness check unnecessary -- regenerating IS the check.

WHAT IT INDEXES, AND THE VOLUNTARY BLOCKS ARE LABELLED NOT HIDDEN
-----------------------------------------------------------------
Marker census over src/, 2026-11-14:

    @dottalk.usage            252      @dottalk.usage.voluntary    16
    @dottalk.subusage          50      @dottalk.end                22

`@dottalk.usage.voluntary` blocks say of themselves "NOT UNDER CONTRACT --
voluntary description, offered not promised. Nothing verifies this block and
nothing may fail because of it." They are INCLUDED, because a limiter is
navigation and a voluntary description still tells you where to look, and they
carry their marker in MARKER so a caller can never mistake one for a contract.
Hiding them would make the index quietly incomplete; including them unlabelled
would make it quietly wrong.

MULTIWORD OWNERS ARE REAL. `// owner: DOT|SET PATH` exists
(src/cli/cmd_setpath_command.cpp). The first draft of this file captured the
owner with `(\\S+)` and silently truncated it to `DOT|SET`, which is the trap the
lane already records as "multiword registry keys are dead on arrival" -- in the
tool written to route around traps. Owners are captured to end of line.

HAS_END IS EMITTED BECAUSE IT IS FREE AND IT IS A FINDING. 318 usage-family
blocks, 22 `@dottalk.end` markers. The owner's rule is that every @dottalk block
should end with an @dottalk marker; a block with no end is what lets the source
miner absorb post-contract design commentary (cmd_rel.cpp: 3 notes became 32).
This tool does not fix that and must not pretend to -- it counts it.

NOT AN AUTHORITY. The tree already carries four answers to "what commands exist"
-- REGISTRY, SYSCMD, HELP(*ref), command_catalog -- printed by normcheck on every
commit. This adds none, retires none, ranks none. It is a pointer set keyed on
topics that already exist, and its coverage is partial by construction: a miss
costs one ordinary search, which is what the caller would have done anyway.
"""
from __future__ import annotations

import argparse
import csv
import os
import re
import sys

# The usage FAMILY. `@dottalk.file` (618) is a per-file tracking marker and not a
# surface declaration, so it is deliberately not here. Ordered longest-first so
# `.voluntary` is matched before the bare `.usage` prefix it starts with.
MARKERS = ("@dottalk.usage.voluntary", "@dottalk.subusage", "@dottalk.usage")
MARKER_RE = re.compile(
    r'^\s*//\s*(' + '|'.join(re.escape(m) for m in MARKERS) + r')(?![A-Za-z])'
)
# Owner captured to END OF LINE and stripped: `DOT|SET PATH` is a real key and
# `(\S+)` loses it. See the module docstring.
OWNER_RE = re.compile(r'^\s*//\s*owner:\s*(.+?)\s*$')
# A @dottalk.subusage block does NOT carry `owner:`. It carries `parent:` and
# `sub:`, and the house key is their join -- SYSSUBCMD.QUAL_NAME reads
# "SET ALTERNATE" for parent SET + sub ALTERNATE, with SUB_ID "SUB_SET_ALTERNATE".
# Measured 2026-11-14: 34 subusage block headers at line start in src/, every one
# of them keyed this way, and the first version of this tool indexed ZERO of them
# because it required `owner:`. The other 50-34=16 occurrences of the marker are
# PROSE references to a subusage contract inside comment text, which the
# line-start anchor correctly skips.
PARENT_RE = re.compile(r'^\s*//\s*parent:\s*(.+?)\s*$')
SUB_RE = re.compile(r'^\s*//\s*sub:\s*(.+?)\s*$')
END_RE = re.compile(r'^\s*//\s*@dottalk\.(end|contract\.end)\b')
# How far below a marker the owner may sit. Measured: every owner line in src/
# is within 6 lines of its marker; 20 is slack, not a guess.
OWNER_WINDOW = 20
SRC_EXT = (".cpp", ".h", ".hpp")
FIELDS = ("TOPICKEY", "CATALOG", "TOPIC", "SRC_FILE", "SRC_LINE", "MARKER", "HAS_END")


def walk_sources(root: str):
    for base, dirs, names in os.walk(root):
        dirs[:] = [d for d in dirs if d not in (".git", "build", "__pycache__")]
        for n in sorted(names):
            if n.endswith(SRC_EXT):
                yield os.path.join(base, n)


def scan(path: str):
    """Yield (owner, line_no, marker, has_end) for each usage-family block."""
    try:
        lines = open(path, encoding="utf-8", errors="replace").read().splitlines()
    except OSError:
        return
    for i, line in enumerate(lines):
        m = MARKER_RE.match(line)
        if not m:
            continue
        owner = parent = sub = None
        for j in range(i + 1, min(i + 1 + OWNER_WINDOW, len(lines))):
            # A second marker ends the search: two blocks back to back must not
            # let the first borrow the second's identity. Checked FIRST, because
            # cmd_set.cpp stacks subusage blocks 20-30 lines apart.
            if MARKER_RE.match(lines[j]):
                break
            om = OWNER_RE.match(lines[j])
            if om:
                owner = om.group(1)
                break
            pm = PARENT_RE.match(lines[j])
            if pm and parent is None:
                parent = pm.group(1)
            sm = SUB_RE.match(lines[j])
            if sm and sub is None:
                sub = sm.group(1)
            if parent and sub:
                break
        if not owner and parent and sub:
            # The house join, matching SYSSUBCMD.QUAL_NAME rather than inventing
            # a second spelling for the same key.
            owner = f"{parent} {sub}"
        if not owner:
            continue
        # An end marker anywhere after the block start, before the next marker.
        has_end = False
        for j in range(i + 1, len(lines)):
            if MARKER_RE.match(lines[j]):
                break
            if END_RE.match(lines[j]):
                has_end = True
                break
        yield owner, i + 1, m.group(1), has_end


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--src-root", default="src",
                    help="source tree to walk. Default: src")
    ap.add_argument("--out", required=True, help="candidate CSV to write")
    a = ap.parse_args(argv)

    if not os.path.isdir(a.src_root):
        print(f"command-provenance-index: FAIL -- no such tree: {a.src_root}")
        return 2

    rows, files, noend = set(), 0, 0
    for path in walk_sources(a.src_root):
        files += 1
        rel = path.replace("\\", "/")
        for owner, lineno, marker, has_end in scan(path):
            # A subusage key has no CATALOG prefix ("SET ALTERNATE", not
            # "DOT|SET ALTERNATE"), so partition leaves catalog empty and the
            # whole string is the topic. That asymmetry is REAL -- SYSSUBCMD
            # keys on QUAL_NAME and SYSCMD on CMD_ID -- and flattening it here
            # would invent a key the store does not use.
            catalog, sep, topic = owner.partition("|")
            if not sep:
                catalog, topic = "", owner
            rows.add((owner, catalog, topic, rel, lineno, marker,
                      "Y" if has_end else "N"))
            if not has_end:
                noend += 1

    if not rows:
        # An empty result is not a measurement.
        print(f"command-provenance-index: FAIL -- no usage-family blocks under "
              f"{a.src_root}. {files} file(s) walked. Wrong tree?")
        return 2

    out = sorted(rows)
    os.makedirs(os.path.dirname(a.out) or ".", exist_ok=True)
    with open(a.out, "w", encoding="utf-8", newline="") as fh:
        w = csv.writer(fh, lineterminator="\n")
        w.writerow(FIELDS)
        w.writerows(out)

    topics = len({r[0] for r in out})
    srcs = len({r[3] for r in out})
    multi = sorted({r[0] for r in out if " " in r[0]})
    print(f"command-provenance-index written: {a.out}")
    print(f"  source files walked {files}   rows {len(out)}   topics {topics}   "
          f"distinct files {srcs}")
    for mk in MARKERS:
        n = sum(1 for r in out if r[5] == mk)
        print(f"  {mk:28} {n}")
    print(f"  blocks with NO @dottalk.end: {noend} of {len(out)}  "
          f"-- the owner's end-marker rule, measured, not fixed here")
    if multi:
        print(f"  multiword owners carried intact: {len(multi)}  {multi}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
