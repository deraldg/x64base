#!/usr/bin/env python3
"""Engine capability authority -- generated FROM kRegressionSpecs.

WHY THIS EXISTS. The site's freshness contracts compare EXACT VALUES: a page
says 245 keys, the authority says 245 keys, they agree or the build stops.
That discipline is sound and it is blind to the failure that actually happened
on 2026-09-05, when five pages said x64base had no JOIN and no NULL. Nothing
disagreed with a number. The pages disagreed with the ENGINE, and no contract
had the engine's capabilities to compare against.

So this emits them. The authority is `kRegressionSpecs` in cmd_regression.cpp
-- the same table `regression_index.py` parses, and the strongest capability
statement the tree makes, because a spec in the default suite is a claim the
engine re-proves on every REGRESSION CURATED SUITE.

WHAT IS HAND-MAINTAINED AND WHY THAT IS THE RISK. CAPABILITIES below is written
by a person: a spec name cannot know which English words a documentation page
would use to deny it. That map is the part that rots. Two guards:

  1. Every spec named here must exist in the registry. A rename in the engine
     fails this generator LOUDLY rather than silently emitting a capability
     with no evidence behind it.
  2. `state` is DERIVED, never declared. Nobody can hand-promote a capability
     to default-suite; only the registry's own flag does that.

The token lists are deliberately SHORT. The consumer flags a negation near a
token, so a broad token set produces noise, and an advisory nobody reads decays
-- coordination/OPEN_ITEMS.md measures 33% compliance for ungated obligations
against 83-94% for gated ones. Prefer missing a page to crying wolf on twenty.

Usage (from D:\\code\\ccode):
    python tools/reports/engine_capabilities.py --out <path-to-site>/scripts/engine-capabilities-v1.json
    python tools/reports/engine_capabilities.py --print
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from regression_index import parse_specs  # noqa: E402

SCHEMA_VERSION = 1

# NO NEGATION LIST LIVES HERE. It used to, and it was wrong twice over.
#
# First, the denial GRAMMAR is the consumer's business -- a flat word list
# cannot express "this word denies when it comes BEFORE the capability but not
# after", which is the rule that took the false-positive count from 34 to 2.
# Two lists that must agree are one list that will not.
#
# Second, and this is the owner's ruling of 2026-09-06: the website is alpha
# prose about alpha and beta components, and "planned", "almost done" and
# "in dev" are HONEST THINGS TO SAY. An early draft of this file listed
# "planned", "future", "someday" and "roadmap" as negations, which would have
# turned the project's own accurate maturity vocabulary into a standing
# advisory. The sweep polices assertions of ABSENCE, not statements of
# maturity. See check-capability-contradictions.mjs for the grammar.

# id -> (title, spec names, tokens a page would use)
# TOKENS ARE MATCHED CASE-INSENSITIVELY AS WHOLE PHRASES.
CAPABILITIES = [
    ("sql.join.inner", "SQL INNER JOIN",
     ["SQLSEL_INNER_JOIN", "SQLSEL_JOIN_EDGES"],
     # BARE "join" earns its place: the 2026-09-05 pages said "no `JOIN` or
     # `GROUP BY` yet", and a token list without it missed the exact sentence
     # this whole mechanism exists for. It is only safe because the denial has
     # to GOVERN the token -- affirmative prose like "both surfaces now join"
     # and "relations drive navigation and joins" carries no denial in window.
     ["join", "inner join", "sql join", "join support"]),
    ("sql.join.outer", "SQL outer joins (LEFT / RIGHT / FULL)",
     ["SQLSEL_LEFT_JOIN", "SQLSEL_JOIN_FAMILY"],
     ["left join", "right join", "full join", "outer join"]),
    ("sql.join.cross", "SQL CROSS JOIN",
     ["SQLSEL_JOIN_FAMILY"],
     ["cross join", "cartesian product"]),
    ("sql.join.advanced", "Self-joins, composite ON, multi-table chains",
     ["SQLSEL_ADVANCED_JOIN"],
     ["self-join", "self join", "three-table join", "composite on"]),
    ("sql.group_by", "GROUP BY / HAVING with aggregates",
     ["SQLSEL_AGGREGATES"],
     ["group by", "having clause", "aggregate function"]),
    ("sql.subquery", "Correlated and uncorrelated subqueries",
     ["SQLSEL_SUBQUERIES"],
     ["subquery", "subqueries", "correlated subquery"]),
    ("sql.set_ops", "SELECT DISTINCT and the set operations",
     ["SQLSEL_SET_OPS"],
     ["union all", "intersect", "except clause", "select distinct"]),
    ("sql.dml", "Typed INSERT / UPDATE / DELETE with WAL-backed transactions",
     ["SQLSEL_DML"],
     ["sql dml", "sql insert", "sql update", "sql delete"]),
    # NOTE the absence of a bare "sqlsel" token. It was there for one run and
    # produced four false positives in a row -- "without the `SQLSEL` prefix"
    # denies the BARE SELECT ALIAS, and "there is also no server -- SQLsel runs
    # in-process" denies a SERVER. A product name that appears in every
    # sentence about the product cannot carry a negation test.
    ("sql.select", "The SQLsel statement surface",
     ["SQLSEL_SELECT_V1", "SQLSEL_BUFFER_VIS", "EVALDIFF"],
     ["sql select", "set-oriented select", "relational select"]),
    ("store.null", "Stored NULL on VFP-flavor tables (_NullFlags)",
     ["NULLASSERT"],
     # BARE "null" for the same reason: the page said "x64base has no NULL".
     # SQL syntax (NOT NULL / IS NULL / NOT EXISTS) is masked by the consumer
     # before any denial is looked for, which is what makes this survivable.
     ["null", "stored null", "null value", "_nullflags", "isnull"]),
    ("workspace.multi", "Several workspaces resident at once, each owning its paths",
     ["WSMULTI", "WSENV", "RELSCOPE2", "WORKSPACE_SCOPE"],
     ["multiple workspaces", "simultaneous workspaces", "workspace scope"]),
    ("workspace.memo", "Workspaces and whole mini-databases carried in a memo",
     ["WORKSPACE_MEMO", "WORKSPACE_MINIDB", "WORKSPACE_WRITEBACK"],
     ["memo-resident", "workspace in a memo", "mini-database"]),
    ("index.cnx_on_x64", "CNX explicitly attached to an x64 table",
     ["INDEX_X64_CNX"],
     ["cross-generation index", "cnx on x64"]),
    ("ram.vdisk", "Whole tables and their indexes resident in RAM",
     ["MEM", "WORKSPACE_RAM"],
     ["ram disk", "in-memory table", "virtual disk"]),
    # A FIVE-ELEMENT ENTRY. The fifth member is the explicit-run OPS list and
    # it is OPTIONAL, so the fourteen entries above did not have to be edited
    # -- the same reasoning RegressionSpec records for its trailing default in
    # cmd_regression.cpp: an entry that says nothing says "no ops", which is
    # the safe answer, and fourteen hand-written empty lists would have been
    # fourteen chances to write the wrong one.
    ("sql.txn.cross_table",
     "Cross-table atomic commit (one decision, N journals)",
     ["SQLSEL_DML"],
     # NO BARE "atomic commit" TOKEN, and the omission is load-bearing.
     # "COMMIT ALL is not an atomic transaction across DBF, memo and index
     # storage" is TRUE, is stated on several pages, and must stay sayable; a
     # bare token would flag every page that states it correctly.
     # "cross-table write atomicity" is excluded for the same reason -- the
     # products page legitimately denies it OF THE STATEMENT READ FENCE, which
     # is a different mechanism from the group commit.
     ["cross-table atomic commit", "cross-table transaction",
      "multi-table transaction"],
     ["GRPFAIL", "GRPNATIVE"]),
]


# AN ARM DOES NOT HAVE TO BE A SCRIPT, and until 2026-09-12 this file assumed
# it did. GRPFAIL and GRPNATIVE are dispatched by hand in cmd_REGRESSION, ahead
# of find_regression_spec, because each plants a foreign record-lock sidecar in
# the window BETWEEN two scripts and a .dts cannot write one. They are real
# arms, they go red, and they were INVISIBLE here -- a capability could only
# name kRegressionSpecs rows, so cross-table atomic commit had no entry at all.
#
# THE COST WAS MEASURED. It shipped 2026-09-11 and six statements across three
# site pages denied it, while this sweep reported "0 flag, 0 review, over 14
# capabilities". The sweep was RIGHT: it was comparing pages against a list
# that had never heard of the capability. Explicit-run was a decision about
# SUITE MEMBERSHIP and it silently doubled as a decision about whether the
# capability could be publicly claimed at all.
#
# BOTH GUARDS SURVIVE. Guard 1 is why this reads the SOURCE rather than
# trusting the list: an op named in CAPABILITIES must actually appear in the
# dispatch, or this generator fails as loudly as it does for a renamed spec.
# Guard 2 is untouched -- OPS NEVER PROMOTE. `state` is still derived from the
# registry default flag alone, so naming an explicit-run op cannot move a
# capability to default-suite.
# Any `op == "NAME"` comparison counts, not only a one-op `if (...)`. AIF-174
# grouped the hand-dispatched arms into one `if (op == "A" || op == "B" ...)`,
# the narrower pattern found none of them, and this generator refused to run,
# leaving the site's capability file frozen at 83 specs.
DISPATCH_OP_RE = re.compile(r'\bop\s*==\s*"([A-Z0-9_]+)"')


def parse_dispatch_ops(root: Path) -> set[str]:
    src = (root / "src" / "cli" / "cmd_regression.cpp").read_text(
        encoding="utf-8", errors="replace")
    return set(DISPATCH_OP_RE.findall(src))


def build(root: Path) -> dict:
    specs = parse_specs(root)
    by_name = {s["name"]: s for s in specs}
    dispatch_ops = parse_dispatch_ops(root)

    unknown: list[str] = []
    out = []
    for entry in CAPABILITIES:
        cap_id, title, spec_names, tokens = entry[:4]
        op_names = list(entry[4]) if len(entry) > 4 else []
        missing = [n for n in spec_names if n not in by_name]
        missing += [f"{n} (explicit-run op)" for n in op_names
                    if n not in dispatch_ops]
        if missing:
            unknown.append(f"{cap_id}: {', '.join(missing)}")
            continue
        defaults = [n for n in spec_names if by_name[n]["default"]]
        state = "default-suite" if defaults else "explicit-run"
        out.append({
            "id": cap_id,
            "title": title,
            "state": state,
            # default-suite is re-proven every REGRESSION CURATED SUITE, so a page that
            # denies it is simply wrong; explicit-run is proven but unsoaked,
            # so a page denying it may be describing the soak honestly.
            "severity": "flag" if state == "default-suite" else "review",
            "specs": spec_names,
            "default_specs": defaults,
            "ops": op_names,
            "tokens": tokens,
        })

    if unknown:
        raise SystemExit(
            "engine_capabilities: arm(s) named in CAPABILITIES are not in the "
            "engine -- a spec name absent from kRegressionSpecs, or an op "
            "absent from the cmd_REGRESSION dispatch. The map has drifted and "
            "must be corrected before this authority can be trusted:\n  "
            + "\n  ".join(unknown)
        )

    return {
        "schema_version": SCHEMA_VERSION,
        "generated_by": "tools/reports/engine_capabilities.py",
        "generated_from": "src/cli/cmd_regression.cpp (kRegressionSpecs + explicit-run dispatch)",
        "spec_totals": {
            "registered": len(specs),
            "default_suite": sum(1 for s in specs if s["default"]),
        },
        "capabilities": out,
    }


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", type=Path, default=Path("."))
    ap.add_argument("--out", type=Path, default=None,
                    help="write the JSON here (usually the site's scripts/ dir)")
    ap.add_argument("--check", type=Path, default=None, metavar="FILE",
                    help="change nothing; exit 1 when FILE is not what this tree generates")
    ap.add_argument("--print", action="store_true", dest="do_print")
    args = ap.parse_args(argv)

    doc = build(args.root.resolve())
    text = json.dumps(doc, indent=2) + "\n"

    if args.check:
        have = args.check.read_text(encoding="utf-8") if args.check.is_file() else ""
        same = have == text
        print("engine_capabilities: " + ("current" if same else
              f"BEHIND -- {args.check} differs; this tree has "
              f"{doc['spec_totals']['registered']} specs"))
        return 0 if same else 1

    if args.out:
        args.out.write_text(text, encoding="utf-8")
        flagged = sum(1 for c in doc["capabilities"] if c["severity"] == "flag")
        print(f"engine_capabilities -> {args.out} "
              f"({len(doc['capabilities'])} capabilities, {flagged} flag / "
              f"{len(doc['capabilities']) - flagged} review; "
              f"{doc['spec_totals']['default_suite']} of "
              f"{doc['spec_totals']['registered']} specs in the default suite)")
    if args.do_print or not args.out:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
