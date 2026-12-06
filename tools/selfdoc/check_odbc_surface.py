#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: selfdoc
# layer: gate
# owns: the ODBC driver's public-surface check -- driver.def exports against definitions, SQLGetFunctions, the contract and the probe harness
# project: project.x64base.odbc
# lane: AIF-181
# owner: member.derald
# status: candidate
# entry: python tools/selfdoc/check_odbc_surface.py [--json OUT] [--strict]
# invoked_by: manual
"""Does the ODBC driver export what its contract says, and nothing else?

WHY (AIF-181, 2026-12-05)
  A CLI command has a public surface the tree already checks: its
  `@dottalk.usage` block must exist and the command must be registered in
  include/dotref.hpp (tools/selfdoc/audit_contracts.py). The ODBC driver's
  public surface is different -- it is the list of functions the Driver
  Manager can call -- and until now nothing compared that list with anything.
  This is the driver's equivalent of the dotref rule.

FIVE SOURCES, ALL READ AS TEXT, NOTHING BUILT OR RUN
  exported    bindings/odbc/src/driver.def, the EXPORTS section
  defined     bindings/odbc/src/driver.cpp, `X64_ODBC_API SQLxxx(` definitions
  advertised  driver.cpp `supported()`, the SQL_API_* ids SQLGetFunctions
              answers TRUE for (the Driver Manager calls only what is advertised)
  contract    docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md, any mention
  probed      tools/odbc_inspect/OdbcProbe.cs, the [DllImport] entry points the
              inspection harness calls directly through the Driver Manager

  Names compare without the Unicode suffix: SQLColAttributeW is SQLColAttribute,
  and its SQL_API id is SQL_API_SQLCOLATTRIBUTE.

VERDICTS, per exported function, worst wins
  FAIL    exported but not defined (the link would fail, or a stale .def);
          advertised by SQLGetFunctions but not exported (the Driver Manager
          will call an entry point that is not there)
  REVIEW  exported but not advertised (the Driver Manager never calls it);
          exported but never named in the contract; defined with X64_ODBC_API
          but not exported
  NOTE    exported but not called directly by the probe harness (it may still
          be reached through the .NET, Access or LibreOffice client tests)
  OK      exported, defined, advertised, named in the contract, probed

REPORT-ONLY. Exit codes, portal convention:
  0  clean (OK and NOTE only)
  3  advisory findings (FAIL or REVIEW present); --strict makes FAIL exit 2
  1  a source could not be read
Python 3 stdlib only.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

DEF = "bindings/odbc/src/driver.def"
DRIVER = "bindings/odbc/src/driver.cpp"
CONTRACT = "docs/contracts/X64BASE_ODBC_SPIKE_CONTRACT_V1.md"
PROBE = "tools/odbc_inspect/OdbcProbe.cs"

DEFINED_RE = re.compile(r"^\s*X64_ODBC_API\s+(SQL[A-Za-z]+)\s*\(", re.M)
SUPPORTED_FN_RE = re.compile(r"bool\s+supported\s*\([^)]*\)\s*\{(.*?)\n\}", re.S)
API_ID_RE = re.compile(r"\bSQL_API_(SQL[A-Z]+)\b")
DLLIMPORT_RE = re.compile(r"\[DllImport\([^\]]*\)\]\s*static\s+extern\s+\w+\s+(SQL[A-Za-z]+)\s*\(")

ORDER = {"FAIL": 0, "REVIEW": 1, "NOTE": 2, "OK": 3}


def base(name: str) -> str:
    """SQLColAttributeW -> SQLColAttribute. Only a trailing W after a lowercase
    letter is the Unicode suffix (no ODBC function name ends in a real W)."""
    return name[:-1] if len(name) > 4 and name.endswith("W") and name[-2].islower() else name


def api_id(name: str) -> str:
    return base(name).upper()


def read(root: Path, rel: str) -> str:
    return (root / rel).read_text(encoding="utf-8", errors="replace")


def exports(def_text: str) -> list[str]:
    out, in_exports = [], False
    for raw in def_text.splitlines():
        line = raw.split(";", 1)[0].strip()
        if not line:
            continue
        if line.upper() == "EXPORTS":
            in_exports = True
            continue
        if in_exports:
            if line.split()[0].isupper() and not line.startswith("SQL"):
                break                    # next section (LIBRARY, SECTIONS, ...)
            out.append(line.split()[0].split("=", 1)[0])
    return out


def measure(root: Path) -> dict:
    def_text, drv, contract, probe = (read(root, p) for p in (DEF, DRIVER, CONTRACT, PROBE))
    exported = exports(def_text)
    defined = sorted(set(DEFINED_RE.findall(drv)))
    m = SUPPORTED_FN_RE.search(drv)
    advertised = sorted(set(API_ID_RE.findall(m.group(1)))) if m else []
    probed = {base(n) for n in DLLIMPORT_RE.findall(probe)}
    mentioned = {base(n) for n in re.findall(r"\bSQL[A-Z][A-Za-z]+\b", contract)}

    exp_ids = {api_id(n) for n in exported}
    rows = []
    for name in exported:
        findings = []
        if name not in defined:
            findings.append(("FAIL", "exported but not defined in " + DRIVER))
        if api_id(name) not in advertised:
            findings.append(("REVIEW", "exported but SQLGetFunctions does not advertise SQL_API_" + api_id(name)))
        if base(name) not in mentioned:
            findings.append(("REVIEW", "exported but never named in " + CONTRACT))
        if base(name) not in probed:
            findings.append(("NOTE", "not called directly by " + PROBE))
        verdict = min((f[0] for f in findings), key=ORDER.get, default="OK")
        rows.append({
            "function": name, "verdict": verdict,
            "defined": name in defined, "advertised": api_id(name) in advertised,
            "in_contract": base(name) in mentioned, "probed": base(name) in probed,
            "findings": [f[1] for f in findings],
        })

    extra = []
    for ident in advertised:
        if ident not in exp_ids:
            extra.append(("FAIL", "SQL_API_%s advertised by SQLGetFunctions but not exported" % ident))
    for name in defined:
        if name not in exported:
            extra.append(("REVIEW", "%s defined with X64_ODBC_API but not exported in %s" % (name, DEF)))
    if not m:
        extra.append(("FAIL", "supported() not found in %s; SQLGetFunctions could not be read" % DRIVER))

    counts = {k: 0 for k in ORDER}
    for r in rows:
        counts[r["verdict"]] += 1
    for sev, _ in extra:
        counts[sev] += 1
    return {
        "schema": "x64base.odbc_surface_check/v1",
        "sources": {"exported": DEF, "defined": DRIVER, "advertised": DRIVER + " supported()",
                    "contract": CONTRACT, "probed": PROBE},
        "exported": len(exported), "defined": len(defined), "advertised": len(advertised),
        "counts": counts, "functions": rows,
        "surface_findings": [{"verdict": s, "finding": t} for s, t in extra],
    }


def render(res: dict) -> str:
    c = res["counts"]
    out = ["=== ODBC driver surface check (AIF-181) ===",
           "  exported %d   defined %d   advertised by SQLGetFunctions %d"
           % (res["exported"], res["defined"], res["advertised"]),
           "  FAIL %d   REVIEW %d   NOTE %d   OK %d" % (c["FAIL"], c["REVIEW"], c["NOTE"], c["OK"]), ""]
    out.append("  %-22s %-7s %s" % ("function", "verdict", "def adv contract probed"))
    yn = lambda b: "y" if b else "-"
    for r in sorted(res["functions"], key=lambda r: (ORDER[r["verdict"]], r["function"])):
        out.append("  %-22s %-7s  %s   %s     %s       %s" % (
            r["function"], r["verdict"], yn(r["defined"]), yn(r["advertised"]),
            yn(r["in_contract"]), yn(r["probed"])))
    detail = [(r["function"], f) for r in res["functions"] for f in r["findings"]
              if r["verdict"] in ("FAIL", "REVIEW") and not f.startswith("not called")]
    if detail or res["surface_findings"]:
        out += ["", "  findings:"]
        out += ["    %-20s %s" % d for d in detail]
        out += ["    %-6s %s" % (s["verdict"], s["finding"]) for s in res["surface_findings"]]
    return "\n".join(out)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    ap.add_argument("--root", default=str(Path(__file__).resolve().parents[2]))
    ap.add_argument("--json", metavar="OUT", help="also write the result as JSON")
    ap.add_argument("--strict", action="store_true", help="exit 2 when any FAIL is present")
    args = ap.parse_args(argv)
    try:
        res = measure(Path(args.root))
    except OSError as exc:
        print("odbc-surface: could not read a source: %s" % exc, file=sys.stderr)
        return 1
    print(render(res))
    if args.json:
        Path(args.json).write_text(json.dumps(res, indent=2) + "\n", encoding="utf-8")
    c = res["counts"]
    if args.strict and c["FAIL"]:
        return 2
    return 3 if (c["FAIL"] or c["REVIEW"]) else 0


if __name__ == "__main__":
    sys.exit(main())
