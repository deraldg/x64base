#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: passes
# layer: tool
# owns: the schema audit: every dogfood table found in the tree is registered, seeded and documented
# project: project.x64base.runtime
# lane: AIF-193
# owner: member.derald
# status: candidate
# entry: python tools/passes/schema_audit.py [--suggest] [--json]
# invoked_by: tools/passes/run_passes.py (PASS.SCHEMA.CHECK)
"""schema_audit.py -- collect and document the tables x64base makes by dogfooding.

WHY (owner, 2026-12-10)
    "add audit schemas, to the passes program we need to collect and document new
    databases we create by dogfooding along the way". Every lane that dogfoods
    leaves a table behind (SYSACCOMP, SYSBUILDOPT, SYSPASSRUN, SYSCONTRACTCHG,
    the identity and BBS tables ...). Nothing listed them all, so a table could
    ship with no schema document and nobody would notice.

WHAT IS A DOGFOOD TABLE
    A house table: name starts SYS (short x64 names) or SYSTEM_ (the long legacy
    names). FOUND two ways, and the union is the set:
      1. ON DISK -- a .dbf under the data root (this tree's, and the main
         checkout's when this is a worktree, because much of the data is local
         and untracked), skipping tmp/, backups and verify copies.
      2. DECLARED -- a `CREATE [X64] SYS...` in a tracked script or source file,
         so a table that exists only on the machine that ran its seed is still
         found from a clean clone.

WHAT EACH ONE NEEDS (the register: labtalk/registries/dogfood_tables.csv)
    registered  a row in the register (table, group, lane, seed, schema doc, and
                DATA_DIR: the folder under dottalkpp/data it lives in, required for a
                house table whose name does not start SYS, optional otherwise)
    seed        the SEED path exists: the script or source that creates it
    doc         the SCHEMA_DOC path exists and names the table
    fields      every field the table has ON DISK is named in that doc

    A gap is a REVIEW, never a FAIL: missing documentation is debt, not breakage.
    PASS.SCHEMA.SERVICE is the pass that pays it down.

    python tools/passes/schema_audit.py             the findings
    python tools/passes/schema_audit.py --suggest   plus, per undocumented table,
                                                    docs that already name it and all its fields
"""
from __future__ import annotations

import argparse
import csv
import json
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "tools" / "fullstack_docs"))
import dbfread  # noqa: E402  the one shared x64/DBF reader

REGISTER_REL = Path("labtalk") / "registries" / "dogfood_tables.csv"
REGISTER_COLS = ["TABLE", "GROUP", "LANE", "SEED", "SCHEMA_DOC", "NOTE", "DATA_DIR"]
DATA_REL = Path("dottalkpp") / "data"
NAME = re.compile(r"^SYS[A-Z0-9_]*$")
CREATE = re.compile(r"\bCREATE(?:\s+DBF)?(?:\s+X64)?\s+(SYS[A-Z0-9_]+)\b")
SKIP_PARTS = {"tmp", "identity_verify", "datadict_backups", "_stage", "_work"}
DOC_GLOBS = ("docs/**/*.md", "labtalk/**/*.md", "*.md", "tools/**/*.md", "dottalkpp/data/**/*.md")


def main_checkout(root: Path) -> Path | None:
    r = subprocess.run(["git", "--no-optional-locks", "-C", str(root), "rev-parse",
                        "--path-format=absolute", "--git-common-dir"],
                       capture_output=True, text=True)
    if r.returncode != 0 or not r.stdout.strip():
        return None
    main = Path(r.stdout.strip()).parent
    return None if main.resolve() == root.resolve() else main


def skipped(rel: Path) -> bool:
    low = [p.lower() for p in rel.parts]
    return any(p in SKIP_PARTS or "backup" in p or p.startswith("_pre_") for p in low)


def on_disk(roots: list[Path], pinned: dict[str, str] | None = None) -> dict[str, Path]:
    """TABLE -> one .dbf path. This tree before the main checkout; within a root the
    shallowest path wins, so a stray nested copy (dottalkpp/data/data/... was measured
    on Grimwood 2026-12-10) never stands in for the real table.

    PINNED (TABLE -> DATA_DIR from the register, a folder under dottalkpp/data) narrows
    a table to that one folder. It is how a house table whose name does not start SYS
    (the DD* data dictionary, sys/WORKSPACES, GROUPS, GROUPMEM) is found at all: such a
    name is generic, so it is looked for ONLY in its pinned folder, never anywhere a
    sample table of the same name might sit (DQ-0041, 2026-12-16)."""
    pinned = {k.upper(): v.strip().strip("/").lower() for k, v in (pinned or {}).items() if v and v.strip()}
    found: dict[str, Path] = {}
    for root in roots:
        data = root / DATA_REL
        if not data.is_dir():
            continue
        for p in sorted(data.rglob("*.[dD][bB][fF]"), key=lambda q: (len(q.parts), q.as_posix())):
            if p.suffix.lower() != ".dbf" or not p.is_file():
                continue
            name = p.stem.upper()
            rel = p.relative_to(data)
            if name in pinned:
                if rel.parent.as_posix().lower() != pinned[name]:
                    continue
            elif not NAME.match(name):
                continue
            if "__FLD" in name or skipped(rel):
                continue
            found.setdefault(name, p)
    return found


def declared(root: Path) -> dict[str, str]:
    """TABLE -> the first tracked file that CREATEs it."""
    r = subprocess.run(["git", "--no-optional-locks", "-C", str(root), "grep", "-n", "-E",
                        r"CREATE( DBF)?( X64)? +SYS[A-Z0-9_]+", "--",
                        "*.dts", "*.prg", "*.py", "*.cpp", "*.hpp", "*.ps1"],
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    out: dict[str, str] = {}
    for line in r.stdout.splitlines():
        path = line.split(":", 1)[0]
        if path.startswith(("tools/passes/tests/", "src/tests/", "tests/")) or "/tmp/" in path:
            continue
        for m in CREATE.finditer(line):
            out.setdefault(m.group(1).upper(), path)
    return out


def read_register(root: Path) -> list[dict]:
    path = root / REGISTER_REL
    if not path.is_file():
        return []
    with path.open(encoding="utf-8", newline="") as fh:
        r = csv.DictReader(fh)
        if r.fieldnames != REGISTER_COLS:
            raise ValueError(f"{REGISTER_REL}: header {r.fieldnames} != {REGISTER_COLS}")
        rows = [{k: (v or "") for k, v in x.items()} for x in r]
    names = [x["TABLE"].upper() for x in rows]
    dup = sorted({n for n in names if names.count(n) > 1})
    if dup:
        raise ValueError(f"{REGISTER_REL}: duplicate TABLE {dup}")
    return rows


def table_layout(path: Path) -> list[tuple[str, str, int, int]] | None:
    """(name, type, width, decimals) per field, from the header. None if unreadable."""
    try:
        return [(f.name, f.type, f.width, getattr(f, "decimals", 0) or 0) for f in dbfread.read(path).fields]
    except Exception:            # an unreadable header is reported as "fields not checked"
        return None


def table_fields(path: Path) -> list[str] | None:
    lay = table_layout(path)
    return [f[0] for f in lay] if lay is not None else None


def word_in(name: str, text: str) -> bool:
    return re.search(r"(?<![A-Za-z0-9_])" + re.escape(name) + r"(?![A-Za-z0-9_])", text, re.I) is not None


def audit(root: Path) -> dict:
    roots = [root] + [m for m in [main_checkout(root)] if m]
    reg = {r["TABLE"].upper(): r for r in read_register(root)}
    disk = on_disk(roots, {t: r.get("DATA_DIR", "") for t, r in reg.items()})
    decl = declared(root)
    names = sorted(set(disk) | set(decl) | set(reg))
    tables, finds = [], []

    def add(t: str, kind: str, text: str):
        finds.append({"key": f"PASS.SCHEMA.CHECK:{t}:{kind}", "severity": "REVIEW", "text": f"{t}: {text}"})

    for t in names:
        row = reg.get(t)
        fields = table_fields(disk[t]) if t in disk else None
        where = disk[t].as_posix() if t in disk else ""
        info = {"table": t, "on_disk": where, "declared_in": decl.get(t, ""),
                "registered": bool(row), "fields": fields, "gaps": [],
                "layout": table_layout(disk[t]) if t in disk else None, "row": row or {}}
        if not row:
            add(t, "unregistered", f"not in {REGISTER_REL.as_posix()} "
                                   f"(found {'on disk at ' + where if where else 'in ' + decl[t]})")
            info["gaps"].append("unregistered")
            tables.append(info)
            continue
        if not row["SEED"] or not (root / row["SEED"]).exists():
            add(t, "seed", f"seed {row['SEED'] or '(none)'} does not exist in this tree")
            info["gaps"].append("seed")
        doc = root / row["SCHEMA_DOC"] if row["SCHEMA_DOC"] and Path(row["SCHEMA_DOC"]) != CATALOG_REL else None
        if not doc or not doc.is_file():
            add(t, "doc", f"schema doc {row['SCHEMA_DOC'] or '(none)'} does not exist")
            info["gaps"].append("doc")
        else:
            text = doc.read_text(encoding="utf-8", errors="replace")
            if not word_in(t, text):
                add(t, "doc", f"schema doc {row['SCHEMA_DOC']} does not name the table")
                info["gaps"].append("doc")
            elif fields:
                missing = [f for f in fields if not word_in(f, text)]
                if missing:
                    add(t, "fields", f"{len(missing)} of {len(fields)} fields not in {row['SCHEMA_DOC']}: "
                                     + ", ".join(missing[:12]) + (" ..." if len(missing) > 12 else ""))
                    info["gaps"].append("fields")
        if t not in disk and t not in decl:
            info["gaps"].append("no-table")     # registered ahead of being built (proposed); not a finding
        tables.append(info)
    gaps = sum(1 for x in tables if [g for g in x["gaps"] if g != "no-table"])
    return {"tables": tables, "findings": finds, "with_gaps": gaps, "roots": [r.as_posix() for r in roots]}


def suggest(root: Path, info: dict) -> list[str]:
    """Docs that already name the table and every one of its fields."""
    if not info["fields"]:
        return []
    out = []
    for pattern in DOC_GLOBS:
        for p in root.glob(pattern):
            if not p.is_file() or "node_modules" in p.parts or p.relative_to(root) == CATALOG_REL:
                continue
            try:
                text = p.read_text(encoding="utf-8", errors="replace")
            except OSError:
                continue
            if word_in(info["table"], text) and all(word_in(f, text) for f in info["fields"]):
                out.append(p.relative_to(root).as_posix())
    return sorted(set(out))


CATALOG_REL = Path("docs") / "datadict" / "DOGFOOD_TABLES_V1.md"


def render_catalog(res: dict, root: Path) -> str:
    """The collected list, one section per group. GENERATED; it is an index, not a schema doc:
    the audit never accepts it as a table's SCHEMA_DOC, so it cannot make a gap look closed."""
    def rel(s: str) -> str:
        for r in res["roots"]:
            if s.startswith(r + "/"):
                return s[len(r) + 1:]
        return s
    out = ["# Dogfood tables -- the collected list (generated)", "",
           "GENERATED by `python tools/passes/schema_audit.py --write-catalog` from the register",
           f"`{REGISTER_REL.as_posix()}` and each table's own header. Do not edit by hand.",
           "Field layouts are read from the .dbf on the machine that generated this; a table",
           "with no layout was declared (a CREATE in a tracked file) but not found on disk.",
           "This page is an index. A table's schema document is the SCHEMA_DOC column, and the",
           "weekly schema audit (PASS.SCHEMA.CHECK, AIF-193) checks that it names every field.", "",
           f"{len(res['tables'])} tables; {res['with_gaps']} with documentation gaps.", ""]
    groups: dict[str, list[dict]] = {}
    for x in res["tables"]:
        groups.setdefault(x["row"].get("GROUP") or "(unregistered)", []).append(x)
    for g in sorted(groups):
        out += [f"## {g}", ""]
        for x in groups[g]:
            r = x["row"]
            gaps = ", ".join(v for v in x["gaps"] if v != "no-table") or "none"
            out += [f"### {x['table']}", "",
                    f"- Lane: {r.get('LANE') or '-'}; seed: `{r.get('SEED') or '-'}`",
                    f"- Schema doc: {('`' + r['SCHEMA_DOC'] + '`') if r.get('SCHEMA_DOC') else '(none)'}"
                    + (f"; data dir: `{r['DATA_DIR']}`" if r.get("DATA_DIR") else ""),
                    f"- Where: `{rel(x['on_disk']) or x['declared_in']}`; audit gaps: {gaps}"]
            if r.get("NOTE"):
                out.append(f"- Note: {r['NOTE']}")
            if x["layout"]:
                out += ["", "| Field | Type | Width | Dec |", "| --- | --- | --- | --- |"]
                out += [f"| {n} | {ty} | {w} | {d} |" for n, ty, w, d in x["layout"]]
            out.append("")
    return "\n".join(out)


def check(root: Path) -> tuple[str, float, str, list[dict]]:
    """The PASS.SCHEMA.CHECK entry point for run_passes.py."""
    a = audit(root)
    n = len(a["tables"])
    summary = (f"{n} dogfood table(s) found, {sum(1 for t in a['tables'] if t['registered'])} registered, "
               f"{a['with_gaps']} with gaps")
    return ("REVIEW" if a["findings"] else "OK"), float(a["with_gaps"]), summary, a["findings"]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--suggest", action="store_true")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--write-catalog", nargs="?", const=str(CATALOG_REL), metavar="PATH",
                    help=f"write the collected list (default {CATALOG_REL.as_posix()})")
    a = ap.parse_args(argv)
    root = a.root.resolve()
    try:
        res = audit(root)
    except (OSError, ValueError) as e:
        print(f"schema-audit: ERROR -- {e}")
        return 2
    if a.write_catalog:
        out = Path(a.write_catalog)
        out = out if out.is_absolute() else root / out
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(render_catalog(res, root) + "\n", encoding="utf-8", newline="\n")
        print(f"schema-audit: wrote {out} ({len(res['tables'])} tables)")
    if a.json:
        for x in res["tables"]:
            x.pop("row", None)
        print(json.dumps(res, indent=1, default=str))
        return 3 if res["findings"] else 0
    print(f"schema-audit: {len(res['tables'])} dogfood table(s), {res['with_gaps']} with gaps "
          f"(roots: {', '.join(res['roots'])})")
    for t in res["tables"]:
        gaps = ",".join(t["gaps"]) or "ok"
        nf = len(t["fields"]) if t["fields"] else "-"
        print(f"  {t['table']:<24} {gaps:<22} fields {nf!s:<4} {t['on_disk'] or t['declared_in']}")
        if a.suggest and ("doc" in t["gaps"] or "unregistered" in t["gaps"] or "fields" in t["gaps"]):
            for s in suggest(root, t):
                print(f"      candidate doc: {s}")
    return 3 if res["findings"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
