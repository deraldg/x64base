#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: registries
# layer: tool
# owns: the prior-art tables SYSPASRC / SYSPAIDEA / SYSPALINK -- lints their CSVs, rebuilds the x64 tables, reads them back
# project: project.labtalk.campus
# lane: registries
# owner: member.derald
# status: candidate
# entry: python tools/registries/prior_art.py --help
# invoked_by: manual, labtalk/registries/tests/test_prior_art.py
"""prior_art.py -- outside sources and lesson ideas, kept in x64base.

The source is three CSVs in dottalkpp/data/scripts/metadata (SYSPA*_IMPORT_v1.csv),
edited by pull request. The tables are built from them by SYSPA_SEED_v1.dts.
Field descriptions: docs/datadict/PRIOR_ART_TABLES_V1.md.

MODES
  lint     no engine. Fails (exit 1) on: a value wider than its field, not ASCII,
           or holding '|'; an unknown code; a repeated id; a source with no use
           here; a source marked unread that reports a finding; a link to an idea,
           source or proof that does not exist; an idea whose lesson is not
           registered; a registered lesson that does not cite the idea's proof.
  rebuild  lint, then run the seed; the imported counts must equal the CSV rows.
  check    lint, then read the tables back through SQLSEL and compare them with
           the CSVs.
Exit 2 means the engine run could not be read.

The ledger code is the house queue's (tools/git/queue_core.py). Here the CSVs
are tracked and the tables are not, so the two live in different folders.
"""
from __future__ import annotations

import argparse
import importlib.util
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def _load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod          # dataclasses look their module up here
    spec.loader.exec_module(mod)
    return mod


qc = _load("queue_core", HERE.parent / "git" / "queue_core.py")

SCRIPTS_REL = qc.DATA_REL / "scripts" / "metadata"
SEED_REL = SCRIPTS_REL / "SYSPA_SEED_v1.dts"
SRC, IDEA, LINK = "SYSPASRC", "SYSPAIDEA", "SYSPALINK"

KINDS = {"study", "review", "tool", "method", "practice", "policy", "essay"}
READ = {"full", "most", "part", "abstract", "summary", "none"}
AUDIENCES = {"student", "career"}
STATES = {"idea", "fold", "registered"}
REF_KINDS = {"source", "proof"}
ROLES = {"shows", "method", "teaching", "context", "contrary"}


def layout(seed: Path) -> dict[str, list[tuple[str, str, int]]]:
    """{table: [(field, type, width)]} from the seed's CREATE lines."""
    out = {}
    for table, body in re.findall(r"^CREATE X64 (\w+) \( (.*) \)\s*$", seed.read_text(encoding="ascii"), re.M):
        out[table] = [(n, t, int(w or 0)) for n, t, w in re.findall(r"(\w+) ([A-Z])(?:\((\d+)(?:,\d+)?\))?", body)]
    return out


class PriorArtLedger(qc.Ledger):
    """CSVs in scripts/metadata (tracked); tables in metadata/reports (not tracked)."""

    def ensure_csvs(self, root: Path) -> None:
        for _, name, _ in self.tables:
            if not (root / self.log_rel / name).is_file():
                raise FileNotFoundError(f"{(self.log_rel / name).as_posix()} is missing; it is tracked in git")
        (root / qc.REPORTS_REL).mkdir(parents=True, exist_ok=True)

    def lock(self, root: Path, wait: float = 120.0):
        return qc.FileLock(root / qc.REPORTS_REL / ".prior_art.lock", wait)

    def dts_read(self) -> str:
        here, tables = self.log_rel.relative_to(qc.DATA_REL), qc.REPORTS_REL.relative_to(qc.DATA_REL)
        return super().dts_read().replace(f"SETPATH DBF {here.as_posix()}", f"SETPATH DBF {tables.as_posix()}")


def ledger(root: Path) -> PriorArtLedger:
    lay = layout(root / SEED_REL)
    pick = lambda typ: {f for fields in lay.values() for f, t, _ in fields if t == typ}
    return PriorArtLedger(
        name="prior_art", seed_rel=SEED_REL, import_tag="SYSPA", log_rel=SCRIPTS_REL,
        tables=tuple((t, f"{t}_IMPORT_v1.csv", [f for f, _, _ in lay[t]]) for t in (SRC, IDEA, LINK)),
        numeric=pick("N"), dates=pick("D"))


def registries(root: Path) -> tuple[set[str], dict[str, set[str]]]:
    """(proof ids, {lesson id: the proof ids it cites})."""
    import yaml
    reg = root / "labtalk" / "registries"
    recs = lambda d: [yaml.safe_load(p.read_text(encoding="utf-8"))
                      for p in sorted((reg / d).glob("*.yaml")) if p.name != "_header.yaml"]
    return {p["id"] for p in recs("proofs.d")}, {x["id"]: set(x.get("proofs") or []) for x in recs("lessons.d")}


def lint(rows: dict[str, list[dict]], lay: dict, proofs: set[str], lessons: dict[str, set[str]]) -> list[str]:
    bad: list[str] = []
    for table, fields in lay.items():
        for n, r in enumerate(rows[table], 2):
            for f, typ, width in fields:
                v, at = r[f] or "", f"{table} line {n} {f}"
                if typ in "CN" and len(v) > width:
                    bad.append(f"{at}: {len(v)} characters, the field holds {width}")
                if "|" in v or "\n" in v or not v.isascii():
                    bad.append(f"{at}: must be one line of ASCII without '|'")
                if typ == "D" and not re.fullmatch(r"\d{8}", v):
                    bad.append(f"{at}: {v!r} is not YYYYMMDD")
                if typ == "N" and not re.fullmatch(r"\d*", v):
                    bad.append(f"{at}: {v!r} is not a whole number")

    def code(table: str, key: str, col: str, allowed: set[str]) -> None:
        bad.extend(f"{r[key]}: {col} {r[col]!r} is not one of {sorted(allowed)}"
                   for r in rows[table] if r[col] not in allowed)

    code(SRC, "SRC_ID", "KIND", KINDS)
    code(SRC, "SRC_ID", "READ_LVL", READ)
    code(IDEA, "IDEA_ID", "AUDIENCE", AUDIENCES)
    code(IDEA, "IDEA_ID", "STATE", STATES)
    code(LINK, "IDEA_ID", "REF_KIND", REF_KINDS)
    code(LINK, "IDEA_ID", "ROLE", ROLES)

    def ids(table: str, key: str, prefix: str) -> set[str]:
        seen: set[str] = set()
        for r in rows[table]:
            if not re.fullmatch(prefix + r"\.[a-z0-9_]+", r[key]):
                bad.append(f"{r[key]!r}: {key} must look like {prefix}.lower_case_name")
            if r[key] in seen:
                bad.append(f"{r[key]}: repeated in {table}")
            seen.add(r[key])
        return seen

    sources, ideas = ids(SRC, "SRC_ID", "src"), ids(IDEA, "IDEA_ID", "idea")

    for r in rows[SRC]:
        for f in ("AUTHORS", "TITLE", "URL", "EVIDENCE", "USE_HERE"):
            if not r[f]:
                bad.append(f"{r['SRC_ID']}: {f} is blank")
        if (r["READ_LVL"] == "none") != (not r["FINDING"]):
            bad.append(f"{r['SRC_ID']}: a source that was read states a FINDING, and an unread one (none) states none")

    cites = {(r["IDEA_ID"], r["REF_ID"]) for r in rows[LINK]}
    if len(cites) != len(rows[LINK]):
        bad.append(f"{LINK}: the same idea and reference appear twice")
    for r in rows[LINK]:
        if r["IDEA_ID"] not in ideas:
            bad.append(f"{LINK}: {r['IDEA_ID']} is not in {IDEA}")
        known = {"source": sources, "proof": proofs}.get(r["REF_KIND"])
        if known is not None and r["REF_ID"] not in known:
            bad.append(f"{r['IDEA_ID']}: {r['REF_KIND']} {r['REF_ID']} does not exist")

    for r in rows[IDEA]:
        k, lesson = r["IDEA_ID"], r["LESSON_ID"]
        if (r["STATE"] == "idea") != (not lesson):
            bad.append(f"{k}: STATE {r['STATE']} and LESSON_ID {lesson!r} disagree")
        if lesson and lesson not in lessons:
            bad.append(f"{k}: lesson {lesson} is not registered")
        elif lesson and r["STATE"] == "registered":
            mine = {x["REF_ID"] for x in rows[LINK] if x["IDEA_ID"] == k and x["REF_KIND"] == "proof"}
            bad.extend(f"{k}: {p} is linked here but {lesson} does not cite it"
                       for p in sorted(mine - lessons[lesson]))
    return bad


def summary(rows: dict[str, list[dict]]) -> list[str]:
    linked = {r["REF_ID"] for r in rows[LINK]}
    proven = {r["IDEA_ID"] for r in rows[LINK] if r["REF_KIND"] == "proof"}
    unread = [r["SRC_ID"] for r in rows[SRC] if r["READ_LVL"] == "none"]
    unlinked = [r["SRC_ID"] for r in rows[SRC] if r["SRC_ID"] not in linked]
    bare = [r["IDEA_ID"] for r in rows[IDEA] if r["IDEA_ID"] not in proven]
    return [f"{len(rows[SRC])} sources, {len(rows[IDEA])} ideas, {len(rows[LINK])} links",
            f"not read: {', '.join(unread) or 'none'}",
            f"sources no idea uses yet: {len(unlinked)}",
            f"ideas with no house proof: {', '.join(bare) or 'none'}"]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=["lint", "rebuild", "check"])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--exe", help=f"the engine (default {qc.DEFAULT_EXE})")
    a = ap.parse_args(argv)
    root = a.root.resolve()
    led = ledger(root)
    rows = {t: led.read(root, name) for t, name, _ in led.tables}
    bad = lint(rows, layout(root / SEED_REL), *registries(root))
    for line in bad or summary(rows):
        print(f"prior_art: {line}")
    if bad:
        print(f"prior_art: FAIL, {len(bad)} problem(s)")
        return 1
    if a.mode == "lint":
        return 0
    exe = qc.resolve_exe(root, a.exe)
    if a.mode == "rebuild":
        rc, msg = led.rebuild(root, exe)
        print(f"prior_art: {msg}")
        return rc
    if not exe.is_file():
        print(f"prior_art: no engine at {exe}")
        return 2
    rc, errs = led.check(root, exe)
    for e in errs or ["tables match the CSVs"]:
        print(f"prior_art: {e}")
    return rc


if __name__ == "__main__":
    sys.exit(main())
