#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bindings
# layer: docs
# owns: ODBC capability matrix generator (user manual page USER-ODBC-02)
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# invoked_by: manual run; full-stack doc pipeline (stage 1 source)
"""Generate the x64base ODBC capability matrix from evidence, never by hand.

Inputs (all under tools/odbc_inspect/capabilities/, all tracked):
  installed_<flavor>.json   what the INSTALLED driver answers to SQLGetFunctions
                            and SQLGetInfo (written by Get-OdbcCapabilities.ps1)
  regression_<flavor>.json  probe verdicts of an ODBC_DRIVER regression run
                            (written by this script's `snapshot` command from
                            build-odbc-regression/reports/<flavor>/*.json)
  capability_rows.json      which functions / info ids / probes decide each row,
                            and any known limit with checkable evidence
  odbc_clients.csv          clients, each with a file in the tree that proves it

Output: docs/manuals/user/odbc-capability-matrix.md

Commands:
  snapshot [--report-dir DIR] [--nolmdb FILE] [--lmdb FILE]
  write      render the page
  check      exit 1 if the page is stale or any cited evidence stopped being true
Python 3 standard library only.
"""
from __future__ import annotations

import argparse
import csv
import fnmatch
import glob
import json
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CAP = ROOT / "tools" / "odbc_inspect" / "capabilities"
OUT = ROOT / "docs" / "manuals" / "user" / "odbc-capability-matrix.md"
DEF = ROOT / "bindings" / "odbc" / "src" / "driver.def"
FLAVORS = ("nolmdb", "lmdb")

# ODBC 3.8 function ids (sql.h / sqlext.h), as SQLGetFunctions numbers them.
FUNCTIONS = {
    "SQLAllocConnect": 1, "SQLAllocEnv": 2, "SQLAllocStmt": 3, "SQLBindCol": 4, "SQLCancel": 5,
    "SQLColAttribute": 6, "SQLConnect": 7, "SQLDescribeCol": 8, "SQLDisconnect": 9, "SQLError": 10,
    "SQLExecDirect": 11, "SQLExecute": 12, "SQLFetch": 13, "SQLFreeConnect": 14, "SQLFreeEnv": 15,
    "SQLFreeStmt": 16, "SQLGetCursorName": 17, "SQLNumResultCols": 18, "SQLPrepare": 19,
    "SQLRowCount": 20, "SQLSetCursorName": 21, "SQLSetParam": 22, "SQLTransact": 23,
    "SQLBulkOperations": 24, "SQLColumns": 40, "SQLDriverConnect": 41, "SQLGetConnectOption": 42,
    "SQLGetData": 43, "SQLGetFunctions": 44, "SQLGetInfo": 45, "SQLGetStmtOption": 46,
    "SQLGetTypeInfo": 47, "SQLParamData": 48, "SQLPutData": 49, "SQLSetConnectOption": 50,
    "SQLSetStmtOption": 51, "SQLSpecialColumns": 52, "SQLStatistics": 53, "SQLTables": 54,
    "SQLBrowseConnect": 55, "SQLColumnPrivileges": 56, "SQLDataSources": 57, "SQLDescribeParam": 58,
    "SQLExtendedFetch": 59, "SQLForeignKeys": 60, "SQLMoreResults": 61, "SQLNativeSql": 62,
    "SQLNumParams": 63, "SQLParamOptions": 64, "SQLPrimaryKeys": 65, "SQLProcedureColumns": 66,
    "SQLProcedures": 67, "SQLSetPos": 68, "SQLSetScrollOptions": 69, "SQLTablePrivileges": 70,
    "SQLDrivers": 71, "SQLBindParameter": 72, "SQLAllocHandle": 1001, "SQLBindParam": 1002,
    "SQLCloseCursor": 1003, "SQLCopyDesc": 1004, "SQLEndTran": 1005, "SQLFreeHandle": 1006,
    "SQLGetConnectAttr": 1007, "SQLGetDescField": 1008, "SQLGetDescRec": 1009,
    "SQLGetDiagField": 1010, "SQLGetDiagRec": 1011, "SQLGetEnvAttr": 1012, "SQLGetStmtAttr": 1014,
    "SQLSetConnectAttr": 1016, "SQLSetDescField": 1017, "SQLSetDescRec": 1018, "SQLSetEnvAttr": 1019,
    "SQLSetStmtAttr": 1020, "SQLFetchScroll": 1021, "SQLCancelHandle": 1550,
    "SQLCompleteAsync": 2000,
}

# Readable names for the SQLGetInfo answers the matrix shows.
DECODE_ENUM = {
    "SQL_TXN_CAPABLE": {0: "SQL_TC_NONE", 1: "SQL_TC_DML", 2: "SQL_TC_ALL", 3: "SQL_TC_DDL_COMMIT", 4: "SQL_TC_DDL_IGNORE"},
    "SQL_CURSOR_COMMIT_BEHAVIOR": {0: "SQL_CB_DELETE", 1: "SQL_CB_CLOSE", 2: "SQL_CB_PRESERVE"},
    "SQL_ODBC_INTERFACE_CONFORMANCE": {1: "SQL_OIC_CORE", 2: "SQL_OIC_LEVEL1", 3: "SQL_OIC_LEVEL2"},
    "SQL_CORRELATION_NAME": {0: "SQL_CN_NONE", 1: "SQL_CN_DIFFERENT", 2: "SQL_CN_ANY"},
    "SQL_ASYNC_MODE": {0: "SQL_AM_NONE", 1: "SQL_AM_CONNECTION", 2: "SQL_AM_STATEMENT"},
    "SQL_NULL_COLLATION": {0: "SQL_NC_HIGH", 1: "SQL_NC_LOW", 2: "SQL_NC_START", 4: "SQL_NC_END"},
    "SQL_GROUP_BY": {0: "SQL_GB_NOT_SUPPORTED", 1: "SQL_GB_GROUP_BY_EQUALS_SELECT", 2: "SQL_GB_GROUP_BY_CONTAINS_SELECT", 3: "SQL_GB_NO_RELATION", 4: "SQL_GB_COLLATE"},
    "SQL_NON_NULLABLE_COLUMNS": {0: "SQL_NNC_NULL", 1: "SQL_NNC_NON_NULL"},
}
DECODE_BITS = {
    "SQL_TXN_ISOLATION_OPTION": {1: "READ_UNCOMMITTED", 2: "READ_COMMITTED", 4: "REPEATABLE_READ", 8: "SERIALIZABLE"},
    "SQL_DEFAULT_TXN_ISOLATION": {1: "READ_UNCOMMITTED", 2: "READ_COMMITTED", 4: "REPEATABLE_READ", 8: "SERIALIZABLE"},
    "SQL_SCROLL_OPTIONS": {1: "FORWARD_ONLY", 2: "KEYSET_DRIVEN", 4: "DYNAMIC", 8: "MIXED", 16: "STATIC"},
    "SQL_SQL_CONFORMANCE": {1: "SQL92_ENTRY", 2: "FIPS127_2_TRANSITIONAL", 4: "SQL92_INTERMEDIATE", 8: "SQL92_FULL"},
    "SQL_INSERT_STATEMENT": {1: "INSERT_LITERALS", 2: "INSERT_SEARCHED", 4: "SELECT_INTO"},
    "SQL_GETDATA_EXTENSIONS": {1: "ANY_COLUMN", 2: "ANY_ORDER", 4: "BLOCK", 8: "BOUND", 16: "OUTPUT_PARAMS"},
    "SQL_SUBQUERIES": {1: "COMPARISON", 2: "EXISTS", 4: "IN", 8: "QUANTIFIED", 16: "CORRELATED"},
    "SQL_AGGREGATE_FUNCTIONS": {1: "AVG", 2: "COUNT", 4: "MAX", 8: "MIN", 16: "SUM", 32: "DISTINCT", 64: "ALL"},
    "SQL_CREATE_TABLE": {1: "CREATE_TABLE", 2: "COMMIT_PRESERVE", 4: "COMMIT_DELETE", 8: "GLOBAL_TEMPORARY", 16: "LOCAL_TEMPORARY", 32: "CONSTRAINT_INITIALLY_DEFERRED", 64: "CONSTRAINT_INITIALLY_IMMEDIATE", 128: "CONSTRAINT_DEFERRABLE", 256: "CONSTRAINT_NON_DEFERRABLE", 512: "COLUMN_CONSTRAINT", 1024: "COLUMN_DEFAULT", 2048: "COLUMN_COLLATION", 4096: "TABLE_CONSTRAINT", 8192: "CONSTRAINT_NAME_DEFINITION"},
    "SQL_ALTER_TABLE": {1: "ADD_COLUMN", 2: "DROP_COLUMN", 8: "ADD_CONSTRAINT"},
    "SQL_DROP_TABLE": {1: "DROP_TABLE", 2: "RESTRICT", 4: "CASCADE"},
}

STATUS_MARK = {
    "Supported": "Supported",
    "Partial": "Partial",
    "Not supported": "Not supported",
    "Untested": "Untested",
    "Failing": "**FAILING**",
}


class EvidenceError(Exception):
    pass


def load_json(p: Path):
    with open(p, encoding="utf-8-sig") as f:
        return json.load(f)


def decode_info(key: str, item: dict) -> str:
    if item is None:
        return "(not asked)"
    if item.get("rc") not in (0, 1):
        return f"(rc {item.get('rc')} {item.get('diag', '')})".strip()
    v = item.get("value")
    if key in DECODE_ENUM and isinstance(v, int):
        return DECODE_ENUM[key].get(v, str(v))
    if key in DECODE_BITS and isinstance(v, int):
        if v == 0:
            return "none"
        names = [n for b, n in DECODE_BITS[key].items() if v & b]
        return "|".join(names) if names else hex(v)
    if isinstance(v, str):
        return f'"{v}"'
    return str(v)


def exports() -> set[str]:
    names = set()
    for line in DEF.read_text(encoding="utf-8").splitlines():
        s = line.strip()
        if s.startswith("SQL"):
            names.add(s[:-1] if s.endswith("W") else s)
    return names


def check_evidence(ev: dict, installed: dict[str, dict], flavor: str | None = None,
                   regression: dict[str, dict] | None = None) -> None:
    """Raise EvidenceError when cited evidence is no longer true.

    `flavor` names the flavor being derived: "info" evidence checks only that
    flavor's installed snapshot and "probes_pass" only that flavor's regression
    snapshot. Without a flavor (a client record) every flavor is checked.
    """
    flavors = [flavor] if flavor else list(FLAVORS)
    if "file" in ev:
        p = ROOT / ev["file"]
        if not p.exists():
            raise EvidenceError(f"evidence file missing: {ev['file']}")
        text = p.read_text(encoding="utf-8", errors="replace")
        if "contains" in ev and ev["contains"] not in text:
            raise EvidenceError(f"{ev['file']} no longer contains {ev['contains']!r}")
        if "lacks" in ev and ev["lacks"] in text:
            raise EvidenceError(f"{ev['file']} now contains {ev['lacks']!r}: the limit may be fixed")
    elif "info" in ev:
        for fl in flavors:
            item = installed[fl]["info"].get(ev["info"])
            got = item.get("value") if item else None
            if got != ev["equals"]:
                raise EvidenceError(f"[{fl}] {ev['info']} = {got!r}, row expects {ev['equals']!r}: the limit may have changed")
    elif "probes_pass" in ev:
        if regression is None:
            raise EvidenceError(f"probes_pass evidence needs the regression snapshots: {ev}")
        for fl in flavors:
            verdicts = regression[fl]["verdicts"]
            bad = [f"{p} {verdicts.get(p, 'ABSENT')}" for p in ev["probes_pass"] if verdicts.get(p) != "PASS"]
            if bad:
                raise EvidenceError(f"[{fl}] probes not passing: {', '.join(bad)}")
    else:
        raise EvidenceError(f"limit evidence has no file, info or probes_pass: {ev}")


def match_probes(patterns: list[str], verdicts: dict[str, str]) -> dict[str, str]:
    hit = {}
    for pid, v in verdicts.items():
        if any(fnmatch.fnmatchcase(pid, pat) for pat in patterns):
            hit[pid] = v
    return hit


def derive(row: dict, flavor: str, installed: dict, regression: dict, errors: list[str]):
    snap = installed[flavor]
    fset = set(snap.get("functions", []))
    missing = [f for f in row.get("functions", []) if FUNCTIONS[f] not in fset]
    probes = match_probes(row.get("probes", []), regression[flavor]["verdicts"])
    for pat in row.get("probes", []):
        if not any(fnmatch.fnmatchcase(p, pat) for p in regression[flavor]["verdicts"]) and flavor == "lmdb":
            pass  # some probes are flavor-specific; an empty match is reported in the evidence cell
    counts = {}
    for v in probes.values():
        counts[v] = counts.get(v, 0) + 1

    if missing:
        base = "Not supported"
    elif probes:
        if counts.get("FAIL"):
            base = "Failing"
        elif counts.get("EXPECTED-RED") or counts.get("KNOWN-GAP"):
            base = "Partial"
        else:
            base = "Supported"
    else:
        base = "Untested"

    limit = (row.get("flavor_limit") or {}).get(flavor) or row.get("limit")
    note = ""
    if limit:
        try:
            check_evidence(limit["evidence"], installed, flavor, regression)
        except EvidenceError as e:
            errors.append(f"{row['capability']} [{flavor}]: {e}")
        note = limit["text"]
        if base not in ("Failing", "Not supported"):
            base = limit["status"]
    elif not row.get("functions") and not row.get("probes"):
        base = "Untested"
    return base, missing, probes, counts, note


def render(installed: dict, regression: dict, rows: dict, clients: list[dict], errors: list[str]) -> str:
    ex = exports()
    L = []
    w = L.append
    w("# ODBC Capability Matrix")
    w("")
    w("```yaml")
    w("page_id: USER-ODBC-02")
    w("title: ODBC capability matrix")
    w("audience: evaluates or connects a database client to x64base over ODBC")
    w("status: GENERATED")
    w("generator: tools/odbc_inspect/odbc_capability_matrix.py")
    w("```")
    w("")
    w("> **Generated file. Do not edit by hand.** Every status below is derived from")
    w("> evidence: what the installed driver answers to `SQLGetFunctions` and")
    w("> `SQLGetInfo`, the verdicts of the `REGRESSION RUN ODBC_DRIVER` probe matrix,")
    w("> and client runs recorded in the tree. To change a row, change the driver or")
    w("> the evidence, then rerun the generator (see \"How this page is made\" below).")
    w("")
    w("## Where the evidence comes from")
    w("")
    w("| Flavor | Installed driver (asked directly) | Regression run (probe verdicts) |")
    w("| --- | --- | --- |")
    for fl in FLAVORS:
        s = installed[fl]
        r = regression[fl]
        dll = s.get("dll", {})
        dirty = r.get("dirty_count", 0)
        tree = f"`{r.get('git_head', '?')}`" + (f" + {dirty} uncommitted file(s)" if dirty else "")
        cnt = ", ".join(f"{k} {v}" for k, v in sorted(r.get("counts", {}).items()) if v)
        w(f"| {fl} | `{s.get('driver_name')}` {dll.get('file_version', '')}, sha256 `{(dll.get('sha256') or '')[:16]}`, asked {s.get('measured_at', '')} on {s.get('machine', '')}: "
          f"{len(s.get('functions', []))} functions, {s.get('catalog', {}).get('tables_rows', '?')} tables in the sample folder | "
          f"run {r.get('stamp')}, driver built from {tree}; gate {r.get('gate')} ({cnt}) |")
    w("")
    w("The two sources can describe different builds: the installed driver is the")
    w("released DLL in `C:\\ProgramData\\x64base\\odbc`, while the regression builds the")
    w("driver from the working tree it ran on.")
    w("")
    w("**Statuses.** *Supported*: advertised and every mapped probe passes. *Partial*:")
    w("works with a documented limit, or a mapped probe is a known red. *Not supported*:")
    w("the driver does not offer it, or refuses it on purpose. *Untested*: no evidence")
    w("either way. **FAILING**: advertised, but a mapped probe fails in the cited run.")
    w("")
    # ---- compliance summary (Copilot's suggestion, 2026-12-09): every number derived
    w("## Compliance summary")
    w("")
    results = {fl: [derive(r, fl, installed, regression, []) for r in rows["rows"]] for fl in FLAVORS}
    w("| | nolmdb | lmdb |")
    w("| --- | --- | --- |")
    w("| Driver version (`SQL_DRIVER_VER`) | " + " | ".join(decode_info("SQL_DRIVER_VER", installed[fl]["info"].get("SQL_DRIVER_VER")) for fl in FLAVORS) + " |")
    w("| Driver file date | " + " | ".join(installed[fl].get("dll", {}).get("file_date", "") or "?" for fl in FLAVORS) + " |")
    line_sup, line_test, line_fail = [], [], []
    for fl in FLAVORS:
        fset = set(installed[fl].get("functions", []))
        own = {n for n in ex if n in FUNCTIONS and FUNCTIONS[n] in fset}
        tested, failed = set(), set()
        for r, (st, _m, probes, counts, _n) in zip(rows["rows"], results[fl]):
            for f in r.get("functions", []):
                if f in own and probes:
                    tested.add(f)
                    if counts.get("FAIL"):
                        failed.add(f)
        line_sup.append(f"{len(own)} exported by the driver ({len(fset)} answered yes, Driver Manager included, of {len(FUNCTIONS)} ODBC 3.8 functions)")
        untested = sorted(own - tested)
        line_test.append(f"{len(tested)}/{len(own)} covered by a mapped probe" + (f" (not mapped: {', '.join(untested)})" if untested else ""))
        line_fail.append(f"{len(failed)}" + (f" ({', '.join(sorted(failed))})" if failed else ""))
    w("| Functions supported | " + " | ".join(line_sup) + " |")
    w("| Functions tested | " + " | ".join(line_test) + " |")
    w("| Functions with a failing probe | " + " | ".join(line_fail) + " |")
    line_np = []
    for fl in FLAVORS:
        verdicts = regression[fl]["verdicts"]
        groups = {}
        for pid, v in sorted(verdicts.items()):
            if v != "PASS":
                groups.setdefault(v, []).append(pid)
        if not groups:
            line_np.append("0")
            continue
        order = ["FAIL", "EXPECTED-RED"] + sorted(k for k in groups if k not in ("FAIL", "EXPECTED-RED"))
        parts = [f"{k} {len(groups[k])}: " + ", ".join(f"`{p}`" for p in groups[k]) for k in order if k in groups]
        line_np.append(f"{sum(len(v) for v in groups.values())} ({'; '.join(parts)})")
    w("| Probes not passing | " + " | ".join(line_np) + " |")
    for r, i in ((r, i) for i, r in enumerate(rows["rows"]) if r.get("summary")):
        w(f"| {r['summary']} | " + " | ".join(STATUS_MARK[results[fl][i][0]] for fl in FLAVORS) + " |")
    w("")
    w("## Capabilities")
    section = None
    for row in rows["rows"]:
        if row["section"] != section:
            section = row["section"]
            w("")
            w(f"### {section}")
            w("")
            w("| Capability | nolmdb | lmdb | Evidence | Notes |")
            w("| --- | --- | --- | --- | --- |")
        cells = {}
        ev_parts = []
        notes = []
        for fl in FLAVORS:
            st, missing, probes, counts, note = derive(row, fl, installed, regression, errors)
            cells[fl] = STATUS_MARK[st]
            if missing:
                ev_parts.append(f"{fl}: not offered ({', '.join(missing)})")
            if probes:
                passed = counts.get("PASS", 0)
                extra = ", ".join(f"{k.lower()} {v}" for k, v in counts.items() if k != "PASS")
                ev_parts.append(f"{fl}: {passed}/{len(probes)} probes pass" + (f" ({extra})" if extra else ""))
                bad = [p for p, v in probes.items() if v not in ("PASS",)]
                if bad:
                    ev_parts.append(f"{fl} not passing: " + ", ".join(f"`{p}` {probes[p]}" for p in sorted(bad)))
            if note and note not in notes:
                notes.append(note)
        if row.get("functions"):
            ev_parts.insert(0, "functions: " + ", ".join(f"`{f}`" for f in row["functions"]))
        if row.get("info"):
            vals = []
            for k in row["info"]:
                a = decode_info(k, installed["nolmdb"]["info"].get(k))
                b = decode_info(k, installed["lmdb"]["info"].get(k))
                vals.append(f"`{k}`={a}" if a == b else f"`{k}`={a} (nolmdb) / {b} (lmdb)")
            ev_parts.append("; ".join(vals))
        if row.get("probes"):
            ev_parts.append("probes: " + ", ".join(f"`{p}`" for p in row["probes"]))
        lim = row.get("limit") or next(iter((row.get("flavor_limit") or {}).values()), None)
        if lim:
            e = lim["evidence"]
            if "file" in e:
                ev_parts.append(f"limit cited from `{e['file']}`")
            elif "probes_pass" in e:
                ev_parts.append("limit held by passing probes " + ", ".join(f"`{p}`" for p in e["probes_pass"]))
        w(f"| {row['capability']} | {cells['nolmdb']} | {cells['lmdb']} | {'<br>'.join(ev_parts) or 'none'} | {' '.join(notes)} |")
    w("")
    w("## Clients")
    w("")
    w("A client counts as verified only when a file in the tree records the run; the")
    w("generator checks that the file exists and still says what the row cites.")
    w("")
    w("| Client | Edition | Connects with | Reads | Writes | Metadata | Status | Measured | Evidence | Notes |")
    w("| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |")
    for c in clients:
        status = c["status"]
        ev = c.get("evidence_file", "")
        if status != "Untested":
            try:
                if not ev:
                    raise EvidenceError("no evidence file")
                check_evidence({"file": ev, "contains": c.get("evidence_contains", "")}, installed)
            except EvidenceError as e:
                errors.append(f"client {c['client']}: {e}")
                status = "Untested"
        evcell = f"`{ev}`" if ev else ""
        w(f"| {c['client']} | {c['edition']} | {c['connects_with']} | {c['reads']} | {c['writes']} | {c['metadata']} | {status} | {c['measured']} | {evcell} | {c['notes']} |")
    w("")
    w("## Appendix A: SQLGetFunctions, as a client sees it")
    w("")
    w("Asked with `SQL_API_ODBC3_ALL_FUNCTIONS` through the Windows Driver Manager.")
    w("*Driver* means the driver DLL exports the function (`bindings/odbc/src/driver.def`);")
    w("*Driver Manager* means the Driver Manager answers it itself or maps it to an")
    w("ODBC 3 call.")
    w("")
    w("| Function | nolmdb | lmdb | Answered by |")
    w("| --- | --- | --- | --- |")
    for name, fid in sorted(FUNCTIONS.items(), key=lambda kv: kv[1]):
        a = "yes" if fid in installed["nolmdb"].get("functions", []) else "no"
        b = "yes" if fid in installed["lmdb"].get("functions", []) else "no"
        by = "Driver" if name in ex else ("Driver Manager" if "yes" in (a, b) else "")
        w(f"| `{name}` ({fid}) | {a} | {b} | {by} |")
    w("")
    w("## Appendix B: SQLGetInfo answers")
    w("")
    w("| Info type | id | nolmdb | lmdb |")
    w("| --- | --- | --- | --- |")
    for k, item in installed["nolmdb"]["info"].items():
        a = decode_info(k, item)
        b = decode_info(k, installed["lmdb"]["info"].get(k))
        w(f"| `{k}` | {item.get('id')} | {a} | {b} |")
    w("")
    w("## Appendix C: probes not passing in the cited runs")
    w("")
    any_bad = False
    for fl in FLAVORS:
        for pid, v in sorted(regression[fl]["verdicts"].items()):
            if v != "PASS":
                any_bad = True
                obs = regression[fl].get("observed", {}).get(pid, "")
                w(f"- {fl} `{pid}`: {v}" + (f". Observed: {obs}" if obs else ""))
    if not any_bad:
        w("- none")
    w("")
    w("## How this page is made")
    w("")
    w("Run on Windows, in 64-bit PowerShell 7 (`C:\\Program Files\\PowerShell\\7\\pwsh.exe`):")
    w("")
    w("```powershell")
    w("cd D:\\code\\ccode")
    w("& 'C:\\Program Files\\PowerShell\\7\\pwsh.exe' -NoProfile -File .\\tools\\odbc_inspect\\capabilities\\Get-OdbcCapabilities.ps1")
    w("& 'C:\\Program Files\\PowerShell\\7\\pwsh.exe' -NoProfile -File .\\tools\\odbc_inspect\\Invoke-OdbcRegression.ps1")
    w("python tools\\odbc_inspect\\odbc_capability_matrix.py snapshot")
    w("python tools\\odbc_inspect\\odbc_capability_matrix.py write")
    w("```")
    w("")
    w("`python tools\\odbc_inspect\\odbc_capability_matrix.py check` fails when this page")
    w("no longer matches its inputs, or when a cited limit or client record stopped")
    w("being true (for example, the driver gained `ConfigDSN`). The row map is")
    w("`tools/odbc_inspect/capabilities/capability_rows.json`; the client list is")
    w("`tools/odbc_inspect/capabilities/odbc_clients.csv`.")
    w("")
    return "\n".join(L)


def load_inputs():
    installed = {fl: load_json(CAP / f"installed_{fl}.json") for fl in FLAVORS}
    regression = {fl: load_json(CAP / f"regression_{fl}.json") for fl in FLAVORS}
    rows = load_json(CAP / "capability_rows.json")
    for r in rows["rows"]:
        for f in r.get("functions", []):
            if f not in FUNCTIONS:
                raise SystemExit(f"capability_rows.json: unknown function {f}")
    with open(CAP / "odbc_clients.csv", encoding="utf-8", newline="") as f:
        clients = list(csv.DictReader(f))
    return installed, regression, rows, clients


def cmd_snapshot(a) -> int:
    for fl in FLAVORS:
        src = getattr(a, fl)
        if not src:
            cands = sorted(glob.glob(str(Path(a.report_dir) / fl / "ODBC_INSPECTION_*.json")))
            if not cands:
                print(f"no report for {fl} under {a.report_dir}", file=sys.stderr)
                return 2
            src = cands[-1]
        d = load_json(Path(src))
        verdicts = {p["Id"]: p["Verdict"] for p in d["Probes"]}
        observed = {p["Id"]: p.get("Observed", "")[:240] for p in d["Probes"] if p["Verdict"] != "PASS"}
        git = d.get("Git") or {}
        snap = {
            "schema": "x64base.odbc.regression_snapshot.v1",
            "flavor": fl,
            "source_report": os.path.basename(src),
            "stamp": d.get("Stamp"),
            "gate": d.get("Gate"),
            "counts": d.get("Counts"),
            "git_head": git.get("Head"),
            "git_branch": git.get("Branch"),
            "dirty_count": len(git.get("Dirty") or []),
            "dll_sha": (d.get("Dll") or {}).get("Sha"),
            "verdicts": verdicts,
            "observed": observed,
        }
        out = CAP / f"regression_{fl}.json"
        out.write_text(json.dumps(snap, indent=1, sort_keys=False) + "\n", encoding="utf-8", newline="\n")
        print(f"{fl}: {snap['source_report']} gate {snap['gate']} -> {out.relative_to(ROOT)}")
    return 0


def cmd_render(write: bool) -> int:
    installed, regression, rows, clients = load_inputs()
    errors: list[str] = []
    text = render(installed, regression, rows, clients, errors)
    for e in errors:
        print(f"EVIDENCE: {e}", file=sys.stderr)
    if write:
        OUT.write_text(text, encoding="utf-8", newline="\n")
        print(f"wrote {OUT.relative_to(ROOT)} ({len(text.splitlines())} lines)")
        return 1 if errors else 0
    cur = OUT.read_text(encoding="utf-8") if OUT.exists() else ""
    if cur != text:
        print(f"STALE: {OUT.relative_to(ROOT)} does not match its inputs; run `write`", file=sys.stderr)
        return 1
    if errors:
        return 1
    print("ODBC capability matrix: CURRENT")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("snapshot")
    s.add_argument("--report-dir", default=str(ROOT / "build-odbc-regression" / "reports"))
    s.add_argument("--nolmdb", default="")
    s.add_argument("--lmdb", default="")
    sub.add_parser("write")
    sub.add_parser("check")
    a = ap.parse_args()
    if a.cmd == "snapshot":
        return cmd_snapshot(a)
    return cmd_render(a.cmd == "write")


if __name__ == "__main__":
    sys.exit(main())
