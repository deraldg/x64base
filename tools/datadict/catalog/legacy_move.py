#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: datadict
# layer: tool
# owns: the move of the older DD* dictionary rows into the official long-name
#       DATA_DICTIONARY_* tables, its row-by-row check, and the frozen checksums
#       that keep the DD* files a read-only record (DQ-0097)
# project: project.x64base.runtime
# lane: AIF-201
# owner: member.derald
# status: supported
# entry: python tools/datadict/catalog/legacy_move.py build|check|frozen --help
"""Move the DD* rows into DATA_DICTIONARY_*, check them, keep DD* as a record.

Owner ruling 2026-12-22 PT (DQ-0097, card "Long names official"): the long-name set
is the dictionary; the older rows move across; the older set stays as a read-only
record.

    build   --engine <dottalkpp> --exporter <ddict_export> --out <new folder>
            Writes the eleven official tables, their CDX containers and the evidence
            file into a NEW folder. Nothing in the live datadict folder is written.
    check   --exporter <ddict_export> [--catalog <folder>]
            Every DD* row and every row that was in the long-name set before the
            move is compared, field by field and memo text included, with the
            official tables. Exit 1 names each difference.
    frozen  Compares the DD* files with the checksums recorded at the move. Needs
            no engine, so the gate tests run it on every clone.

DOGFOOD. No DBF is written here. Rows are read with ddict_export (the engine's own
view, memo text resolved) and loaded with DDL CREATE DBF X64 ... SEED CSV; the CDX
containers come from CDX CREATE / CDX ADDTAG. Field names come from the reader's
binding table in src/datadict/ddict_catalog_view.cpp, so the move and the reader
cannot disagree about which field is which.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
DATA = ROOT / "dottalkpp" / "data"
CATALOG = DATA / "datadict"
SCHEMAS = DATA / "schemas" / "datadict"
EVIDENCE = ROOT / "docs" / "datadict" / "baselines" / "DDICT_LONGNAME_MOVE_20261222.json"
VIEW_CPP = ROOT / "src" / "datadict" / "ddict_catalog_view.cpp"

# CDX tags of the tables the move creates (the other six keep their containers).
NEW_TAGS = {
    "DATA_DICTIONARY_BASELINES": ("BASELINE_RECORD_ID", "RUN_RECORD_ID"),
    "DATA_DICTIONARY_SOURCE_ARTIFACTS": ("SOURCE_ARTIFACT_ID", "SOURCE_SHA256"),
    "DATA_DICTIONARY_REVIEW_RECORDS": ("REVIEW_RECORD_ID", "RUN_RECORD_ID"),
    "DATA_DICTIONARY_RUN_ARTIFACTS": ("RUN_ARTIFACT_ID", "RUN_RECORD_ID"),
    "DATA_DICTIONARY_PROFILES": ("PROFILE_RECORD_ID",),
}


def bindings() -> list[dict]:
    """[{old, new, id, fields: [(old field, new field)]}] from the C++ reader."""
    src = VIEW_CPP.read_text(encoding="utf-8")
    src = src[src.index("const std::vector<Binding> bindings"):]
    src = src[:src.index("\n};")]
    out = []
    for chunk in re.split(r'(?=\{"DD[A-Z]+", ")', src)[1:]:
        old, new, key = re.match(r'\{"(DD[A-Z]+)", "([A-Z_]+)", "([A-Z]+)"', chunk).groups()
        out.append({"old": old, "new": new, "id": key,
                    "fields": re.findall(r'\{"([A-Z0-9]+)","([A-Z0-9_]+)"\}', chunk)})
    if len(out) != 11:
        raise ValueError(f"{VIEW_CPP.name}: expected 11 bindings, read {len(out)}")
    return out


def export(exporter: Path, scope: str, catalog: Path) -> dict:
    r = subprocess.run([str(exporter), scope, str(catalog)], capture_output=True)
    if r.returncode not in (0, 2):
        raise ValueError(f"ddict_export {scope} {catalog}: exit {r.returncode}: "
                         + r.stderr.decode("utf-8", "replace"))
    return json.loads(r.stdout.decode("utf-8"))



def schema_of(name: str) -> dict:
    return json.loads((SCHEMAS / f"{name}.schema.json").read_text(encoding="utf-8"))


def value(row: dict, field: str) -> str:
    """A cell as text; a memo that could not be read is an error, never a value."""
    state = row.get("_DD_MEMO_STATE:" + field)
    if state in ("UNAVAILABLE", "INVALID"):
        raise ValueError(f"{row['_DD_TABLE']} {row['_DD_ID']}: memo {field} is {state}; nothing was moved")
    return row.get(field, "")


def expected_rows(catalog: Path, exporter: Path) -> dict[str, list[dict]]:
    """Official table -> its rows after the move: the rows it had, then the DD* rows."""
    both = export(exporter, "--both", catalog)
    out = {}
    for b in bindings():
        names = [f["name"] for f in schema_of(b["new"])["fields"]]
        back = {n: o for o, n in b["fields"]}
        if set(names) != set(back):
            raise ValueError(f"{b['new']}: schema fields and reader binding differ: {set(names) ^ set(back)}")
        rows, seen = [], set()
        ordered = sorted(both["tables"][b["old"]], key=lambda r: r["_DD_FAMILY"] != "X64")
        for r in ordered:
            new = r["_DD_FAMILY"] == "X64"
            row = {n: value(r, n if new else back[n]) for n in names}
            key = row[dict(b["fields"])[b["id"]]]
            if key in seen:
                continue        # already moved: a rebuild adds nothing twice
            seen.add(key)
            rows.append(row)
        out[b["new"]] = rows
    return out


def row_sha(row: dict) -> str:
    return hashlib.sha256(json.dumps(row, sort_keys=True, ensure_ascii=True).encode("ascii")).hexdigest()


def older_files(catalog: Path) -> list[Path]:
    names = {b["old"] for b in bindings()}
    return sorted((p for p in catalog.iterdir()
                   if p.is_file() and p.stem.upper() in names and p.suffix.lower() in (".dbf", ".dbt", ".dtx")),
                  key=lambda p: p.name.upper())


def build(engine: Path, exporter: Path, out: Path) -> int:
    if out.exists():
        raise ValueError(f"{out} already exists; name a new folder")
    rows = expected_rows(CATALOG, exporter)
    out = out.resolve()
    (out / "indexes").mkdir(parents=True)
    (out / "lmdb").mkdir()
    with tempfile.TemporaryDirectory() as tmp:
        lines = [f"SETPATH DBF {out.as_posix()}", f"SETPATH INDEXES {(out / 'indexes').as_posix()}",
                 f"SETPATH LMDB {(out / 'lmdb').as_posix()}"]
        for name, table_rows in rows.items():
            widths = {f["name"]: f.get("length") for f in schema_of(name)["fields"] if f["type"] == "C"}
            for r in table_rows:
                for f, w in widths.items():
                    if len(r[f]) > w:
                        raise ValueError(f"{name}.{f}: a value of {len(r[f])} does not fit C({w})")
            seed = Path(tmp) / f"{name}.csv"
            with seed.open("w", encoding="utf-8", newline="") as fh:
                w = csv.DictWriter(fh, fieldnames=[f["name"] for f in schema_of(name)["fields"]],
                                   lineterminator="\n")
                w.writeheader()
                w.writerows(table_rows)
            lines.append(f"DDL CREATE DBF X64 {(out / (name + '.dbf')).as_posix()} FROM "
                         f"{(SCHEMAS / (name + '.schema.json')).as_posix()}"
                         # A header-only CSV imports nothing, and DDL refuses that seed.
                         + (f" SEED CSV {seed.as_posix()}" if table_rows else ""))
        for name, tags in NEW_TAGS.items():
            lines += [f"USE {name}", "CDX CREATE"] + [f"CDX ADDTAG {t}" for t in tags] + ["USE"]
        script = Path(tmp) / "legacy_move.dts"
        script.write_text("\n".join(lines) + "\n", encoding="ascii")
        r = subprocess.run([str(engine), "--script", str(script)], cwd=str(DATA), capture_output=True,
                           text=True, encoding="utf-8", errors="replace", timeout=300)
    (out / "engine.log").write_text(r.stdout + r.stderr, encoding="utf-8")
    ok = r.stdout.count("DDL CREATE DBF: OK")
    if ok != len(rows):
        raise ValueError(f"{ok} of {len(rows)} tables created; see {out / 'engine.log'}")
    missing = [n for n in NEW_TAGS if not (out / "indexes" / f"{n}.cdx").exists()]
    if missing:
        raise ValueError(f"no CDX container for {', '.join(missing)}; see {out / 'engine.log'}")
    evidence = {
        "schema": "dottalk.ddict.longname_move.v1",
        "ruling": "DQ-0097, owner card 2026-12-22 PT: Long names official",
        "older_files": [{"name": p.name, "bytes": p.stat().st_size,
                         "sha256": hashlib.sha256(p.read_bytes()).hexdigest()} for p in older_files(CATALOG)],
        "tables": {n: {"rows": len(rs), "row_sha256": {r[id_field(n)]: row_sha(r) for r in rs}}
                   for n, rs in rows.items()},
    }
    (out / EVIDENCE.name).write_text(json.dumps(evidence, indent=1) + "\n", encoding="utf-8", newline="\n")
    print("built " + ", ".join(f"{n}={len(rs)}" for n, rs in rows.items()) + f" in {out}")
    return report(compare(out, exporter, evidence))


def id_field(new: str) -> str:
    b = next(b for b in bindings() if b["new"] == new)
    return dict(b["fields"])[b["id"]]


def compare(catalog: Path, exporter: Path, evidence: dict) -> list[str]:
    """Every row recorded at the move, against the official tables in catalog.
    Then, where the DD* files are present too, every DD* cell once more, straight
    from the older table: that arm does not trust what build recorded."""
    problems = []
    official = export(exporter, "--both", catalog)
    cells = 0
    for b in bindings():
        names = [f["name"] for f in schema_of(b["new"])["fields"]]
        got = {r["_DD_ID"]: r for r in official["tables"][b["old"]] if r["_DD_FAMILY"] == "X64"}
        want = evidence["tables"][b["new"]]["row_sha256"]
        if len(got) != len(want):
            problems.append(f"{b['new']}: {len(got)} rows, {len(want)} recorded at the move")
        for key, sha in want.items():
            if key not in got:
                problems.append(f"{b['new']}: row {key} is missing")
            elif row_sha({n: value(got[key], n) for n in names}) != sha:
                problems.append(f"{b['new']}: row {key} differs from the row recorded at the move")
        for r in export_older(exporter)["tables"][b["old"]]:
            new = got.get(r["_DD_ID"])
            for o, n in b["fields"]:
                cells += 1
                if new is None or value(r, o) != value(new, n):
                    problems.append(f"{b['old']} {r['_DD_ID']}: {o} is not the same in {b['new']}.{n}")
    print(f"compared {sum(len(t['row_sha256']) for t in evidence['tables'].values())} recorded rows "
          f"and {cells} cells of the older tables")
    return problems


_older: dict = {}


def export_older(exporter: Path) -> dict:
    if not _older:
        _older.update(export(exporter, "--legacy", CATALOG))
    return _older


def frozen(catalog: Path = CATALOG, evidence: dict | None = None) -> list[str]:
    evidence = evidence or json.loads(EVIDENCE.read_text(encoding="utf-8"))
    want = {e["name"].upper(): e for e in evidence["older_files"]}
    have = {p.name.upper(): p for p in older_files(catalog)}
    out = [f"{want[n]['name']}: gone; the older set is a read-only record" for n in sorted(set(want) - set(have))]
    out += [f"{have[n].name}: not part of the recorded older set" for n in sorted(set(have) - set(want))]
    for n in sorted(set(want) & set(have)):
        if hashlib.sha256(have[n].read_bytes()).hexdigest() != want[n]["sha256"]:
            out.append(f"{have[n].name}: changed; the older set is a read-only record "
                       "(write to the DATA_DICTIONARY_* tables)")
    return out


def report(problems: list[str]) -> int:
    for p in problems:
        print("DIFFERENT " + p)
    print("FAIL " + str(len(problems)) if problems else "PASS")
    return 1 if problems else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build")
    b.add_argument("--engine", type=Path, required=True)
    b.add_argument("--exporter", type=Path, required=True)
    b.add_argument("--out", type=Path, required=True)
    c = sub.add_parser("check")
    c.add_argument("--exporter", type=Path, required=True)
    c.add_argument("--catalog", type=Path, default=CATALOG)
    sub.add_parser("frozen")
    a = ap.parse_args()
    try:
        if a.cmd == "build":
            return build(a.engine.resolve(), a.exporter.resolve(), a.out)
        if a.cmd == "check":
            return report(compare(a.catalog, a.exporter.resolve(),
                                  json.loads(EVIDENCE.read_text(encoding="utf-8"))) + frozen())
        return report(frozen())
    except (OSError, ValueError) as e:
        print(f"STOP: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
