#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: gate
# owns: cross-authority normalization of the command surface
# project: project.x64base.runtime
# lane: AIF-118
# owner: member.derald
# status: candidate
# entry: python tools/fullstack_docs/normcheck_v1.py
# invoked_by: gate
"""
normcheck_v1 -- cross-authority normalization gate for the COMMAND surface.

THE PROBLEM (member.derald: "working with multiple AI programs is like herding cats")
    One command surface is described in FOUR places, each authored by a different
    hand at a different time, none forced to agree:
        REGISTRY    -- the live dispatch map (registry().add)          [does it run]
        CATALOG     -- SYSCMD.dbf                                       [is it catalogued]
        HELP        -- the dotref/foxref/edref `*ref` catalogs          [is it documented]
        REFLECTION  -- command_catalog.cpp (dottalk::doc CommandDoc)    [CMDHELPCHK view]
    They drift because nothing checks that a command has exactly ONE row in each.
    This gate turns "trust the AIs to stay in sync" into "the build sees the drift".

    Companion: refcheck_v1 asks "is every `*ref` entry a real thing?". normcheck
    asks the dual: "is every real command described once, consistently, everywhere?".

RATCHET SEVERITY (member.derald, 2026-07-27: warn now, hard-fail per lane at parity)
    Each check is a LANE with a severity in LANE_SEVERITY below. Flip a lane to
    'fail' when that surface reaches parity; leave 'warn' while normalization is in
    flight. Exit is nonzero ONLY if a 'fail' lane has findings -- so the gate
    ratchets tighter instead of blocking work in progress.

EXIT: 0 clean (no 'fail'-lane findings); 1 a 'fail' lane has findings; 2 setup error.
Read-only. No mutation.
"""
from __future__ import annotations
import re, sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import generate_syscmd as g
import dbfread
import refcheck_v1 as rc   # reuse authority harvesters

# --- RATCHET CONFIG: flip a lane to 'fail' when its surface reaches parity ---------
LANE_SEVERITY = {
    "IDENTITY":   "fail",   # SYSCMD names a command the registry cannot dispatch (already at parity)
    "COVERAGE":   "fail",   # a registered command has no SYSCMD row (at parity since DQ-0096, 2026-12-22)
    "HANDLER":    "warn",   # SYSCMD.HANDLER disagrees with the registry handler
    "HELP":       "warn",   # a registered command has no *ref help entry
    "REFLECTION": "warn",   # a command_catalog doc names a command the registry lacks
    # --- function surface (parallel to the command surface) ---
    "FN_IDENTITY": "fail",  # SYSFUNC names a function the engine does not implement
    "FN_COVERAGE": "warn",  # an implemented function is missing from SYSFUNC
}

SYSFUNC = "dottalkpp/data/metadata/SYSFUNC.dbf"
FN_SPEC_RE = re.compile(r'\{\s*"([A-Z_][A-Z0-9_]*)"\s*,\s*\d+\s*,\s*\d+\s*,\s*&')


FUNCDOC_RE = re.compile(r'FunctionDoc\s*\{[^"]*?"([A-Z_][A-Z0-9_]*)"', re.DOTALL)


def implemented_functions(root: Path) -> set[str]:
    """Functions that actually evaluate: runtime BuiltinFnSpec arrays PLUS the
    FunctionDoc entries defined directly in function_catalog.cpp (e.g. ATC, LIKE)."""
    out: set[str] = set()
    exprdir = root / "src/cli/expr"
    if exprdir.exists():
        for p in exprdir.glob("*.cpp"):
            text = p.read_text(errors="replace")
            out |= {m.group(1).upper() for m in FN_SPEC_RE.finditer(text)}
            if p.name == "function_catalog.cpp":
                out |= {m.group(1).upper() for m in FUNCDOC_RE.finditer(text)}
    return out


def sysfunc_state(root: Path) -> tuple[str, set[str]]:
    """Return (state, names). state is 'absent' | 'empty' | 'populated'.

    THE THREE STATES ARE REPORTED SEPARATELY, AND THAT IS THE WHOLE POINT
    (AIF-118). Until 2026-08-25 this returned set() for a missing SYSFUNC.dbf,
    and FN_IDENTITY -- a FAIL-severity lane computed as fn_cat - fn_impl --
    came out EMPTY, which is the identical output to a catalogue in perfect
    agreement. Measured, by calling the function rather than reading it:

        authority PRESENT, perfect agreement  FN_IDENTITY(fail)=0 FN_COVERAGE(warn)=0
        authority ABSENT (file missing)       FN_IDENTITY(fail)=0 FN_COVERAGE(warn)=75

    FN_COVERAGE does move, but it is warn-severity, so the gate's exit status
    does not. This checker runs inside tools/staging/prepush_gate.py.

    Absent is not a theoretical state: dottalkpp/data/metadata/ is UNTRACKED and
    not gitignored -- 16 files, 580,299 bytes, 0 in git -- so absent is the
    state of every fresh clone.

    THE PARAGRAPH ABOVE IS NOW STALE AND IS LEFT STANDING BECAUSE IT WAS TRUE
    WHEN IT WAS WRITTEN. Re-measured 2026-09-05: `git ls-files
    dottalkpp/data/metadata/` returns SIXTEEN TRACKED FILES and SYSFUNC.dbf is
    one of them (20 files on disk, 16 in git). So "absent is the state of every
    fresh clone" is FALSE today -- a fresh clone gets the catalogue.

    THE GUARD IS STILL RIGHT AND ITS REASON IS UNCHANGED: an authority that is
    not there cannot agree with anything, and reporting zero findings for a
    missing file is indistinguishable from perfect agreement (AIF-118). What
    changed is only how one reaches the absent state -- no longer "every clone",
    now a deleted or moved file. The lane severity and the three-state return
    are untouched.

    WHAT THE STALENESS COST, because it is the transferable part: this docstring
    was the reason given for treating a SYSFUNC gap as structural rather than as
    a backlog item. A tracked catalogue can simply be REGENERATED, and an
    untracked one cannot usefully be. The motivation went out of date without
    the conclusion doing so, which is the harder half of this shape to notice.

    A corrupt or unreadable file RAISES rather than returning empty. Forty lines
    below, catalog_rows() has always read SYSCMD with no guard at all and raised
    FileNotFoundError, which is the correct behaviour; the two authorities in
    this one file disagreed only because they were written at different times.
    """
    p = root / SYSFUNC
    if not p.exists():
        return "absent", set()
    t = dbfread.read(p)          # a corrupt catalogue must RAISE, not read empty
    names = {r["CAN_NAME"].strip().upper() for r in t.rows if r["CAN_NAME"].strip()}
    return ("populated" if names else "empty"), names


def sysfunc_names(root: Path) -> set[str]:
    """Names only. Kept for callers that do not care about state."""
    return sysfunc_state(root)[1]

SYSCMD = "dottalkpp/data/metadata/SYSCMD.dbf"
CATALOG_CPP = "src/cli/command_catalog.cpp"
DOC_RE = re.compile(r'static const CommandDoc \w+\s*=\s*\{\s*"([^"]+)"')


def catalog_rows(root: Path) -> dict[str, str]:
    t = dbfread.read(root / SYSCMD)
    return {r["CAN_NAME"].strip().upper(): r["HANDLER"].strip() for r in t.rows
            if r["CAN_NAME"].strip()}


def reflection_names(root: Path) -> set[str]:
    p = root / CATALOG_CPP
    if not p.exists():
        return set()
    return {m.group(1).strip().upper() for m in DOC_RE.finditer(p.read_text(errors="replace"))}


def help_names(root: Path) -> set[str]:
    out = set()
    for ns in ("dotref", "foxref", "edref"):
        out |= set(rc.catalog_names(root, ns))
    return out


def main() -> int:
    root = Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
    reg = g.registry_map(root)                       # name -> handler
    aliases = rc.shortcut_aliases(root) | rc.routed_aliases(root)
    reg_names = set(reg) | aliases
    cat = catalog_rows(root)                          # SYSCMD name -> handler
    helpn = help_names(root)
    refl = reflection_names(root)
    if not reg or not cat:
        print("normcheck: could not load registry or SYSCMD", file=sys.stderr)
        return 2

    # commands = single-token registered names (subcommand-forms handled elsewhere)
    cmds = sorted(n for n in reg if " " not in n)

    findings: dict[str, list[str]] = {k: [] for k in LANE_SEVERITY}

    # IDENTITY: a SYSCMD row that the registry cannot dispatch
    for name in sorted(cat):
        if " " in name:
            continue
        if name not in reg_names:
            findings["IDENTITY"].append(f"{name} (SYSCMD row, handler={cat[name]}) not registered")

    # COVERAGE: a registered command with no SYSCMD row. Until DQ-0096 this was a
    # printed count that nothing failed, and 50 names went missing behind it.
    for name in g.catalog_names(reg):
        if name not in cat:
            findings["COVERAGE"].append(
                f"{name} is registered but has no SYSCMD row -- rebuild: "
                "python tools/fullstack_docs/generate_syscmd.py --write, then run SYSCMD_SEED_v1.dts")

    # HANDLER: SYSCMD.HANDLER vs registry handler
    for name in sorted(set(cat) & set(reg)):
        rh, ch = (reg.get(name) or "").upper(), cat[name].upper()
        if rh and ch and rh != ch:
            findings["HANDLER"].append(f"{name}: SYSCMD={cat[name]} vs registry={reg[name]}")

    # HELP: registered command with no *ref help entry
    for name in cmds:
        if name not in helpn and name not in aliases:
            findings["HELP"].append(name)

    # REFLECTION: registered command with no command_catalog doc
    #   (command_catalog is a CURATED subset by design; report as coverage, warn only)
    # command_catalog is a CURATED SUBSET by design, so "a command missing from it"
    # is NOT drift (reported as coverage below). The drift signal is the dual: a
    # curated doc whose command does not dispatch.
    for name in sorted(refl):
        if " " in name:
            continue
        if name not in reg_names:
            findings["REFLECTION"].append(f"{name} (command_catalog doc) not registered")

    # --- FUNCTION SURFACE: implemented specs vs SYSFUNC catalog ---
    fn_impl = implemented_functions(root)
    fn_state, fn_cat = sysfunc_state(root)
    if fn_state == "absent":
        # An authority that is not there cannot agree with anything. Say so on
        # the FAIL lane instead of reporting zero findings, which is what an
        # authority in perfect agreement also reports.
        findings["FN_IDENTITY"].append(
            f"SYSFUNC AUTHORITY ABSENT: {SYSFUNC} does not exist -- "
            "this lane cannot be evaluated, and zero findings here would be "
            "indistinguishable from full agreement"
        )
    elif fn_state == "empty":
        findings["FN_IDENTITY"].append(
            f"SYSFUNC AUTHORITY EMPTY: {SYSFUNC} exists but holds no CAN_NAME rows"
        )
    for name in sorted(fn_cat - fn_impl):
        findings["FN_IDENTITY"].append(f"{name} (SYSFUNC row) not implemented in any fn spec")
    for name in sorted(fn_impl - fn_cat):
        findings["FN_COVERAGE"].append(name)

    print("cross-authority normalization gate")
    print(f"  commands : REGISTRY {len(reg)}  CATALOG(SYSCMD) {len(cat)}  HELP(*ref) {len(helpn)}"
          f"  REFLECTION(command_catalog) {len(refl)}")
    print(f"  functions: IMPLEMENTED(fn specs) {len(fn_impl)}  CATALOG(SYSFUNC) {len(fn_cat)}"
          f" [{fn_state}]\n")
    print(f"{'lane':<12} {'sev':<5} {'findings':>8}")
    fail = 0
    for lane, sev in LANE_SEVERITY.items():
        n = len(findings[lane])
        print(f"{lane:<12} {sev:<5} {n:>8}")
        if sev == "fail":
            fail += n
    refl_cmds = len([n for n in refl if n in reg_names])
    no_row = sorted(n for n in reg if g.registry_exclusion(n))
    print(f"\n(informational) registry names that need no SYSCMD row: {len(no_row)}"
          f"  -- {', '.join(f'{n} ({g.registry_exclusion(n)})' for n in no_row)}")
    print(f"(informational) command_catalog curated-doc coverage: {refl_cmds}/{len(cmds)}"
          f" registered commands ({100*refl_cmds/max(len(cmds),1):.0f}%) -- curated subset by design")

    for lane, items in findings.items():
        if items:
            print(f"\n[{LANE_SEVERITY[lane].upper()}] {lane} ({len(items)}):")
            for x in items[:30]:
                print(f"    {x}")
            if len(items) > 30:
                print(f"    ... +{len(items)-30} more")

    print()
    if fail:
        print(f"FAIL: {fail} finding(s) in a 'fail'-severity lane.")
        return 1
    print("PASS: no findings in any 'fail'-severity lane (warn lanes may still have items).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
