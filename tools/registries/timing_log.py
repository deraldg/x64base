#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: registries
# layer: tool
# owns: the timing log SYSTIMING -- lints its CSV, rebuilds the x64 table, reads it back
# project: project.x64base.runtime
# lane: AIF-207
# owner: member.derald
# status: candidate
# entry: python tools/registries/timing_log.py --help
# invoked_by: manual, tools/registries/tests/test_timing_log.py
"""timing_log.py -- what changed our speeds: before, after, where, and what we did.

The source is dottalkpp/data/scripts/metadata/SYSTIMING_IMPORT_v1.csv, edited by
pull request. SYSTIMING_SEED_v1.dts builds the table from it. Fields and rules:
docs/datadict/TIMING_LOG_V1.md.

MODES
  lint     no engine. Fails (exit 1) on a value wider than its field, a bad date,
           number, id, machine or pull request, and a row without an after that
           does not say why.
  rebuild  lint, then run the seed; the imported count must equal the CSV rows.
  check    lint, then read the table back through SQLSEL and compare it.
Exit 2 means the engine run could not be read.

The ledger code is the prior-art tables' (prior_art.py), itself the house queue's.
"""
from __future__ import annotations

import argparse
import datetime as dt
import importlib.util
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("prior_art", HERE / "prior_art.py")
pa = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(pa)
qc, ROOT = pa.qc, pa.ROOT

TABLE = "SYSTIMING"
CSV_NAME = f"{TABLE}_IMPORT_v1.csv"
SEED_REL = pa.SCRIPTS_REL / f"{TABLE}_SEED_v1.dts"
MACHINES = {"grimwood", "cloud-linux", "github"}
MS = ("BEFORE_MS", "AFTER_MS")


def layout(seed: Path) -> list[tuple[str, str, int]]:
    body = re.search(rf"^CREATE X64 {TABLE} \( (.*) \)\s*$", seed.read_text(encoding="ascii"), re.M).group(1)
    return [(n, t, int(w or 0)) for n, t, w in re.findall(r"(\w+) ([CDN])(?:\((\d+)(?:,\d+)?\))?(?:,|$)", body)]


class TimingLedger(pa.PriorArtLedger):
    def norm(self, rows, cols):
        """The milliseconds have decimals; the queue's norm compares whole numbers."""
        ms = lambda v: "" if v.strip() in ("", "NULL", ".NULL.") else f"{float(v):.2f}"
        return super().norm([{**r, **{c: ms(r[c] or "") for c in MS}} for r in rows], cols)


def ledger(root: Path) -> TimingLedger:
    return TimingLedger(name="timing_log", seed_rel=SEED_REL, import_tag=TABLE, log_rel=pa.SCRIPTS_REL,
                        tables=((TABLE, CSV_NAME, [f for f, _, _ in layout(root / SEED_REL)]),), dates={"ON_DATE"})


def lint(rows: list[dict], fields: list[tuple[str, str, int]]) -> list[str]:
    bad, seen = [], set()
    for n, r in enumerate(rows, 2):
        at = f"line {n} {r['TIM_ID']}"
        for f, typ, width in fields:
            v = r[f] or ""
            if typ != "D" and len(v) > width:
                bad.append(f"{at}: {f} has {len(v)} characters, the field holds {width}")
            if "|" in v or "\n" in v or not v.isascii():
                bad.append(f"{at}: {f} must be one line of ASCII without '|'")
        try:
            dt.datetime.strptime(r["ON_DATE"], "%Y%m%d")
        except ValueError:
            bad.append(f"{at}: ON_DATE {r['ON_DATE']!r} is not YYYYMMDD")
        if not re.fullmatch(rf"tim\.{r['ON_DATE']}\.[a-z0-9_]+", r["TIM_ID"]):
            bad.append(f"{at}: TIM_ID must be tim.<ON_DATE>.<lower_case_name>")
        if r["TIM_ID"] in seen:
            bad.append(f"{at}: repeated")
        seen.add(r["TIM_ID"])
        for f in MS:
            if not (re.fullmatch(r"\d+\.\d\d", r[f]) and float(r[f]) > 0) and (f, r[f]) != ("AFTER_MS", ""):
                bad.append(f"{at}: {f} {r[f]!r} is not milliseconds with two decimals")
        if not r["AFTER_MS"] and "after" not in r["NOTE"].lower():
            bad.append(f"{at}: no AFTER_MS, and NOTE does not say when it comes")
        if r["MACHINE"] not in MACHINES:
            bad.append(f"{at}: MACHINE {r['MACHINE']!r} is not one of {sorted(MACHINES)}")
        if not re.fullmatch(r"\d+([ -]\d+)*", r["PR"]):
            bad.append(f"{at}: PR {r['PR']!r} is not a pull request number")
        bad.extend(f"{at}: {f} is blank" for f in ("WHAT", "CHANGE") if not r[f])
    return bad


def summary(rows: list[dict]) -> str:
    timed = [r for r in rows if r["AFTER_MS"]]
    slower = [r["TIM_ID"] for r in timed if float(r["AFTER_MS"]) > float(r["BEFORE_MS"])]
    return (f"{len(rows)} rows, {len(timed) - len(slower)} faster, slower: {', '.join(slower) or 'none'}, "
            f"after not measured yet: {len(rows) - len(timed)}")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=["lint", "rebuild", "check"])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--exe", help=f"the engine (default {qc.DEFAULT_EXE})")
    a = ap.parse_args(argv)
    root = a.root.resolve()
    led = ledger(root)
    rows = led.read(root, CSV_NAME)
    bad = lint(rows, layout(root / SEED_REL))
    for line in bad or [summary(rows)]:
        print(f"timing_log: {line}")
    if bad:
        print(f"timing_log: FAIL, {len(bad)} problem(s)")
        return 1
    if a.mode == "lint":
        return 0
    exe = qc.resolve_exe(root, a.exe)
    if a.mode == "rebuild":
        rc, msg = led.rebuild(root, exe)
        print(f"timing_log: {msg}")
        return rc
    if not exe.is_file():
        print(f"timing_log: no engine at {exe}")
        return 2
    rc, errs = led.check(root, exe)
    for e in errs or ["the table matches the CSV"]:
        print(f"timing_log: {e}")
    return rc


if __name__ == "__main__":
    sys.exit(main())
