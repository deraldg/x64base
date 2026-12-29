#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: generator
# owns: generates the SYSCMD CSV and seed script from the @dottalk.usage contracts
# project: project.x64base.runtime
# lane: AIF-067
# owner: member.derald
# status: candidate
# entry: python tools/fullstack_docs/generate_syscmd.py --check
# invoked_by: tools/checks/pr/Check-CMDCATALOG-Windows.ps1, manual
"""
AIF-067 -- generate SYSCMD from @dottalk.usage contracts.

SYSCMD stops being typed. Source contracts are the authority; this emits the CSV
and the seeding .dts, exactly as generate_syssubcmd.py does for SYSSUBCMD.

WHY THIS MATTERS MORE THAN TIDINESS
    SYSCMD held 203 rows while 223 commands carried contracts. The 24 missing
    ones were not merely undocumented -- they were INVISIBLE. On 2026-07-27 an AI
    partner working in this repository concluded that composed/teamwork agency
    was unmodelled and began writing a design for it, when `USER` -- the command
    implementing the entire identity/RBAC model -- had been sitting in source
    with a full contract and a HELP topic the whole time.

    It was absent from SYSCMD. The catalog is the surface you consult to ask
    "does this exist", so an incomplete catalog does not merely under-report:
    ABSENCE READS AS NON-EXISTENCE, and the system misinforms its own readers.

    That is the argument for deriving this table rather than maintaining it.

WHAT IS DERIVED AND WHAT IS DECLARED (see ENTITY_LIFECYCLE_AND_THE_BRIDGE_V1
section 2c -- declare only what cannot be derived)
    DERIVED   CMD_ID, CAN_NAME, HANDLER, ACTIVE, and whether a command exists
    DECLARED  TYPE for the 13 control-flow keywords, because it is not
              recoverable from any contract field. `category:` does not carry it:
              IF/SCAN/WHILE are `script`, but CONTINUE is `navigation` and CASE
              is `education-reference`. The set is small, closed and reviewable,
              so it lives HERE -- one declared list -- rather than as a new field
              on a thousand files.

THE REGISTRY DECIDES WHICH ROWS EXIST (DQ-0096, owner card 2026-12-22 PT:
"Rebuild and add a check -- the engine writes the table")
    Until then a row needed a usage contract, so a registered command without one
    had no row, and 50 registered names were missing. Now every registered
    command gets a row and the contract only describes it. Names come from the
    running engine (--engine, which asks CMDHELP REGISTRY AS JSON) joined with the
    registration sites in source. The join matters: a smaller build leaves
    commands out, and a dynamic registration has no literal name in source.
    registry_exclusion() names the entries that are not commands of their own.

    A second spelling (EXIT for QUIT, SETORDER for SET ORDER) gets TYPE=alias,
    and only when a contract declares it: an `aliases:` line, or a @dottalk.subusage
    parent+sub joined. Two names sharing a handler are not proof of an alias
    (METACOLLECT_SYSCMD_CANDIDATE_CONTRACT_V1.md rule 5).

CONTRACTS NAMING NOTHING ARE STILL ERRORS
    A contract naming a command the registry cannot dispatch is an IDENTITY
    ERROR, not a catalog gap, and this tool refuses to emit a row for it. Ten
    such cases exist today (CATALOGCANARY names its handler rather than its
    command; POLLING is a SET subcommand; and others). Emitting them would
    "close" the finding while burying ten real defects underneath it.
"""

from __future__ import annotations

import argparse
import csv
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dbfread  # noqa: E402

SCAN_DIRS = ("src", "include", "bindings")
EXTS = {".cpp", ".hpp", ".h", ".c", ".inl", ".ipp"}

USAGE_MARK = re.compile(r"^\s*//\s*@dottalk\.usage v1\s*$")


def usage_blocks(text: str) -> list[str]:
    """
    Split a file into @dottalk.usage blocks.

    NOT a regex, deliberately. The obvious pattern --
        //\\s*@dottalk\\.usage v1\\n(?://[^\\n]*\\n)+
    -- is GREEDY over consecutive comment lines, so when one file declares
    several commands in a single contiguous comment run, block 1 swallows
    blocks 2 and 3 and only the FIRST `command:` is ever seen.

    src/tv/cmd_recordview.cpp declares RECORDVIEW, RECORD and BROWSETV back to
    back. The regex reported one command; RECORD then appeared as "in the live
    table but not generated", which reads as a stale catalog rather than a blind
    harvester. Any multi-contract file was under-reported the same way.

    Same failure as the SetUsageText contamination earlier in this run: a match
    that does not stop at the boundary it is supposed to respect. A block ends at
    the next marker or at the first non-comment line, whichever comes first.
    """
    out, cur = [], None
    for line in text.splitlines():
        if USAGE_MARK.match(line):
            if cur is not None:
                out.append("\n".join(cur))
            cur = [line]
            continue
        if cur is None:
            continue
        if line.lstrip().startswith("//"):
            cur.append(line)
        else:
            out.append("\n".join(cur))
            cur = None
    if cur is not None:
        out.append("\n".join(cur))
    return out
CMD_RE = re.compile(r"(?m)^\s*(?://)?\s*command:\s*(.+?)\s*$")
# BOTH registration spellings. `registry().add(...)` is the core path; extensions
# use the free function `dli::register_extension_command(...)`. Matching only the
# first reported STUDENTECHO and STUDENTHELLO as "in the live table but not
# generated", which would have looked like the catalog was stale when in fact the
# harvester was blind to a registration path the system documents.
ADD_RE = re.compile(
    r'(?:registry\(\)\.add(?:_extension)?|register_extension_command)\('
    r'\s*"([^"]+)"\s*,?\s*(?:&\s*)?([A-Za-z_][A-Za-z0-9_]*)?')

HANDLER_RE = re.compile(r"\b((?:cmd|edu|fn|app)_[A-Za-z0-9_]+)\s*\(")

COLUMNS = ["CMD_ID", "CAN_NAME", "TYPE", "VIS", "HANDLER", "ACTIVE"]

CREATE = ("CREATE X64 SYSCMD ( CMD_ID C(32), CAN_NAME C(80), TYPE C(20), "
          "VIS C(20), HANDLER C(96), ACTIVE L )")

# DECLARED, because it is not derivable. DotScript control-flow keywords: these
# are parsed as syntax rather than invoked as ordinary commands.
#
# CASE is deliberately NOT in this set. The live table classifies it as
# syntax-command, but its handler is edu_CASESTUDY and its category is
# education-reference -- it is the education case-study command, not a
# switch/case keyword. The existing row looks like a name collision that was
# never questioned. Flagged by --report rather than silently preserved.
CONTROL_FLOW = {
    "IF", "ELSE", "ENDIF",
    "SCAN", "ENDSCAN",
    "LOOP", "ENDLOOP",
    "UNTIL", "ENDUNTIL",
    "WHILE", "ENDWHILE",
    "CONTINUE",
}


def tracked(root: Path) -> list[str]:
    out = subprocess.check_output(
        ["git", "--no-optional-locks", "-C", str(root), "ls-files", *SCAN_DIRS],
        text=True)
    return [p for p in out.split("\n") if p and Path(p).suffix.lower() in EXTS]


def registry_map(root: Path) -> dict[str, str]:
    """name -> handler, from every registry().add site in the tree."""
    out: dict[str, str] = {}
    for rel in tracked(root):
        if not rel.endswith(".cpp"):
            continue
        try:
            text = (root / rel).read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        # Cheap pre-filter -- but it must name EVERY registration spelling, or it
        # silently excludes files the regex below would have matched. It listed
        # only "registry().add" at first, so the student extension commands were
        # skipped before the widened pattern ever saw them, and the widening
        # appeared to have no effect. A fast path that filters on a narrower
        # condition than the slow path is a filter that hides the slow path.
        if ("registry().add" not in text
                and "register_extension_command" not in text):
            continue
        lines = text.splitlines()
        for i, line in enumerate(lines):
            m = ADD_RE.search(line)
            if not m:
                continue
            name = m.group(1).upper()
            # the lambda body usually names the real handler
            h = HANDLER_RE.search(line)
            handler = h.group(1) if h else (m.group(2) or "")
            if not handler:
                # A registration whose lambda body is on the following lines
                # (USE, CLOSE, SELECT, BBS): read on to the next registration.
                rest = ADD_RE.split("\n".join(lines[i + 1:i + 40]), maxsplit=1)[0]
                h = HANDLER_RE.search(re.sub(r"//[^\n]*", "", rest))
                handler = h.group(1) if h else ""
            out.setdefault(name, handler)
    return out


def harvest(root: Path) -> tuple[dict[str, str], list[str]]:
    """command name -> declaring file."""
    names: dict[str, str] = {}
    dups: list[str] = []
    for rel in tracked(root):
        try:
            text = (root / rel).read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        if "@dottalk.usage" not in text:
            continue
        for blk in usage_blocks(text):
            m = CMD_RE.search(blk)
            if not m:
                continue
            nm = re.sub(r"\s+", " ", m.group(1)).strip().upper()
            if not nm or nm == "NONE" or "/" in nm:
                continue
            if nm in names and names[nm] != rel:
                dups.append(f"{nm} ({names[nm]}, {rel})")
            names.setdefault(nm, rel)
    return names, dups


def registry_exclusion(name: str) -> str:
    """Why a registry name gets no SYSCMD row; '' when it does get one.

    Same policy, by the same words, as exclusion() in src/cli/cmdhelp_registry.cpp.
    The engine also knows 'function' and 'session' entries, which source text
    does not show; catalog_names() takes the engine's word for those.
    """
    if " " in name:
        return "subcommand"      # AIF-131: the shell dispatches on one token
    if not name[:1].isalpha():
        return "punctuation"     # an entry variant, e.g. ! for BANG
    return ""


def catalog_names(registered) -> list[str]:
    """The registered names that must each have exactly one SYSCMD row."""
    return sorted(n for n in registered if not registry_exclusion(n))


def engine_registry(exe: Path, data: Path) -> list[dict]:
    """The live registry, from the running engine."""
    with tempfile.TemporaryDirectory() as tmp:
        script = Path(tmp) / "registry.dts"
        script.write_text("CMDHELP REGISTRY AS JSON\n", encoding="ascii")
        r = subprocess.run([str(exe), "--script", str(script)], cwd=str(data),
                           capture_output=True, text=True, encoding="utf-8",
                           errors="replace", timeout=120)
    at = r.stdout.find('{\n "registry": "command_registry_v1"')
    if at < 0:
        raise SystemExit(f"{exe} did not answer CMDHELP REGISTRY AS JSON "
                         f"(exit {r.returncode}); is it built from this tree?")
    return json.JSONDecoder().raw_decode(r.stdout[at:])[0]["entries"]


def declared_aliases(root: Path) -> set[str]:
    """Single-token second spellings that a contract in source declares."""
    out: set[str] = set()
    for rel in tracked(root):
        try:
            text = (root / rel).read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        if "@dottalk." not in text:
            continue
        for blk in re.split(r"(?=@dottalk\.(?:sub)?usage v1)", text)[1:]:
            fields = {}
            for line in blk.splitlines()[1:]:
                m = re.match(r"^\s*//\s*(aliases|parent|sub|summary|usage):\s*(.*?)\s*$", line)
                if not line.lstrip().startswith("//") or (m and m.group(1) in ("summary", "usage")):
                    break
                if m:
                    fields.setdefault(m.group(1), m.group(2).upper())
            out |= {a.strip() for a in re.split(r"[;,]", fields.get("aliases", ""))}
            if fields.get("parent") and fields.get("sub"):
                out.add(fields["parent"] + fields["sub"])
    return {a for a in out if a and not registry_exclusion(a)}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=".")
    ap.add_argument("--out-csv",
                    default="dottalkpp/data/scripts/metadata/SYSCMD_IMPORT_v1.csv")
    ap.add_argument("--out-dts",
                    default="dottalkpp/data/scripts/metadata/SYSCMD_SEED_v1.dts")
    ap.add_argument("--engine", help="dottalkpp executable to ask for the live command list")
    ap.add_argument("--check", action="store_true",
                    help="exit 1 when the live table differs from the generated rows")
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--report", action="store_true")
    a = ap.parse_args()
    root = Path(a.root).resolve()

    contracts, dups = harvest(root)
    reg = registry_map(root)

    aliases = declared_aliases(root)

    names, excluded, engine_only, source_only = set(reg), {}, [], []
    if a.engine:
        live_reg = engine_registry(Path(a.engine).resolve(), root / "dottalkpp/data")
        excluded = {e["name"]: e["excluded"] for e in live_reg if e["excluded"]}
        running = {e["name"] for e in live_reg}
        engine_only = sorted(running - names - set(excluded))
        source_only = sorted(names - running)
        names |= running
        names -= {n for n, why in excluded.items() if why in ("function", "session")}
    excluded.update({n: registry_exclusion(n) for n in names if registry_exclusion(n)})

    rows = [{
        "CMD_ID": "CMD_" + re.sub(r"\W+", "_", nm),
        "CAN_NAME": nm,
        "TYPE": ("syntax-command" if nm in CONTROL_FLOW
                 else "alias" if nm in aliases and nm not in contracts
                 else "command"),
        "VIS": "public",
        "HANDLER": reg.get(nm, ""),
        "ACTIVE": "T",
    } for nm in catalog_names(names)]

    unregistered = [f"{n}  ({contracts[n]})" for n in sorted(contracts)
                    if " " not in n and n not in names]
    subcommands = [f"{n}  ({contracts[n]})" for n in sorted(contracts) if " " in n]
    uncontracted = sorted(r["CAN_NAME"] for r in rows
                          if r["TYPE"] == "command" and r["CAN_NAME"] not in contracts)
    no_handler = [r["CAN_NAME"] for r in rows if not r["HANDLER"]]

    live = dbfread.read(root / "dottalkpp/data/metadata/SYSCMD.dbf")
    live_names = {r["CAN_NAME"].upper() for r in live.rows}
    live_cols = [f.name for f in live.fields]

    print(f"contracts {len(contracts)}   registered {len(reg)}   emitting {len(rows)}")
    print(f"names from: {'the running engine and source' if a.engine else 'source only (no --engine)'}")
    print(f"no row by policy: {len(excluded)}  "
          + ", ".join(f"{n} ({why})" for n, why in sorted(excluded.items())))
    if engine_only:
        print(f"known to the engine only (dynamic registration): {', '.join(engine_only)}")
    if source_only:
        print(f"not in this engine build (rows kept): {', '.join(source_only)}")
    if no_handler:
        print(f"no handler found in source: {', '.join(no_handler)}")
    print(f"live SYSCMD {live.live} rows   ->  generated {len(rows)}")
    print(f"column order matches live header: {COLUMNS == live_cols}")
    if COLUMNS != live_cols:
        print(f"  live: {live_cols}\n  csv : {COLUMNS}")
        print("REFUSING to write: the CSV could not load into this table.")
        return 2

    new = sorted({r['CAN_NAME'] for r in rows} - live_names)
    gone = sorted(live_names - {r['CAN_NAME'] for r in rows})
    print(f"\nNEW rows (registered, absent from the live table): {len(new)}")
    for n in new:
        print(f"    + {n}")
    if gone:
        print(f"\nIN LIVE TABLE BUT NOT GENERATED: {len(gone)}")
        for n in gone:
            print(f"    - {n}")

    generated = {r["CAN_NAME"]: r for r in rows}
    changed = [f"{r['CAN_NAME']}.{c}: {r[c].strip()!r} -> {generated[r['CAN_NAME']][c]!r}"
               for r in live.rows if r["CAN_NAME"] in generated
               for c in COLUMNS if r[c].strip() != generated[r["CAN_NAME"]][c]]
    if changed:
        print(f"\nCHANGED VALUES: {len(changed)}")
        for c in changed:
            print(f"    ~ {c}")
    if a.check:
        differ = bool(new or gone or changed or live.live != len(rows))
        print("\nSYSCMD CHECK: " + ("FAIL -- rebuild the table" if differ else "PASS"))
        return 1 if differ else 0

    if a.report:
        print(f"\nSUBCOMMAND CONTRACTS IN THE @dottalk.usage DIALECT ({len(subcommands)}) "
              f"-- correct contracts, wrong table. Their home is SYSSUBCMD; several "
              f"currently sit in the live SYSCMD as if they were top-level commands:")
        for s in subcommands:
            print(f"    {s}")
        print(f"\nIDENTITY ERRORS -- contracted but NOT registered under that name "
              f"({len(unregistered)}). No row emitted; the contract names something "
              f"the dispatcher does not have:")
        for u in unregistered:
            print(f"    {u}")
        print(f"\nREGISTERED BUT UNCONTRACTED ({len(uncontracted)}) -- a command with "
              f"no usage contract and no contract declaring it an alias. It has a row, "
              f"but nothing in source describes it:")
        for u in uncontracted:
            print(f"    {u}")
        if dups:
            print(f"\nDUPLICATE DECLARATIONS ({len(dups)}):")
            for d in dups:
                print(f"    {d}")

    if not a.write:
        print("\ndry run -- pass --write to emit")
        return 0

    csv_path = root / a.out_csv
    with csv_path.open("w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=COLUMNS, quoting=csv.QUOTE_MINIMAL)
        w.writeheader()
        w.writerows(rows)
    print(f"\nwrote {csv_path}  ({len(rows)} rows)")

    dts = root / a.out_dts
    dts.write_text(f"""&& SYSCMD_SEED_v1.dts
&&
&& GENERATED by tools/fullstack_docs/generate_syscmd.py (AIF-067).
&& Do not hand-edit: fix the registration or its contract in source and re-run.
&&
&& Canonical order, proven across eight tables:
&&     ERASE -> CREATE -> USE -> CDX CREATE -> CDX ADDTAG -> IMPORT -> BUILDLMDB
&& Index LAST, over populated data.
&&
&& EXPECTED AFTER RUN: {len(rows)} records.
&&
&& Run:  ./datarun.ps1 -CommandLines 'DOTSCRIPT <abs path to this file>'

SET TALK OFF

; ===== SYSCMD SEED START =====

SETPATH DBF metadata
SETPATH INDEXES indexes/metadata
SETPATH LMDB lmdb/metadata

WORKSPACE CLOSE
SELECT 0

ERASE TABLE SYSCMD CONFIRM
{CREATE}

USE SYSCMD
STRUCT

CDX CREATE
CDX ADDTAG CMD_ID
CDX ADDTAG CAN_NAME
CDX ADDTAG TYPE
CDX ADDTAG VIS
CDX ADDTAG HANDLER

IMPORT scripts/metadata/{Path(a.out_csv).name}

BUILDLMDB CLEAN SMALL YES

; ===== READBACK =====
USE SYSCMD
COUNT
STRUCT
CMDHELP REGISTRY CHECK

; ===== SYSCMD SEED END =====
QUIT
""", encoding="utf-8")
    print(f"wrote {dts}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
