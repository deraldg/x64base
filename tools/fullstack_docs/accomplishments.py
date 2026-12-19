#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: tool
# owns: the accomplishments ledger -- seeds the SYSACCOMP / SYSACCANCH x64 tables,
#       checks every anchor resolves, exports the derived JSON the site reads
# project: project.x64base.runtime
# lane: full_stack_documentation
# owner: member.derald
# status: review-needed
# entry: python tools/fullstack_docs/accomplishments.py --help
# invoked_by: manual, draft_news_milestones.py --approve, full-stack documentation run
"""accomplishments.py -- one ledger of what the project has shipped, kept in x64base.

WHY (owner rulings, 2026-12-10). The site's News surfaces (working log, write-ups,
press releases) and the roadmap rows were each hand-kept, and none of them said
how a reader could check a claim: of 27 working-log items, none named a commit,
tag or test. The rulings: one ledger, every entry carries at least one checkable
anchor or is marked "unanchored, historical" with a note (never a guessed
anchor), and the pages are views of the ledger. "Dogfooding": the ledger is
x64base tables, read through the engine.

THE LEDGER (dottalkpp/data/metadata, seeded by scripts/metadata/SYSACCOMP_SEED_v1.dts):
  SYSACCOMP   ACC_ID, ACC_DATE (D), KIND, STATE, TITLE, HREF, WRITEUP, NOTE, VIEWS, SUMMARY (M)
  SYSACCANCH  ACC_ID, AKIND, REPO, REF, SHOWN (L), NOTE
The two import CSVs beside the seed script are the reviewable source. STATE uses
the proof-state vocabulary of labtalk/registries/proofs.yaml. VIEWS is a comma
list naming the site surfaces that show the entry (ruling 5, 2026-12-11): log
(the /news working log), roadmap-current and roadmap-beta (the roadmap's two
"built" tables), pinocchio (the benchmark page's proof record) and maturity
(that page's "Is it a real database yet?" growth chart, OI-079). An entry
with no view is a long-form post, listed from its own page.

MODES
  seed     run the seed script through the engine (rebuilds both tables).
  check    read both tables WITH SQLSEL and fail (exit 1) on: a table that
           disagrees with its CSV; an unknown STATE, KIND, AKIND or REPO; an entry
           with no anchor that is not historical_review_needed-with-a-note; an
           anchor that does not resolve (commit not on a published branch of the
           named repo, tag absent, regression spec not registered, proof id absent);
           a lane number, source path or DRAFT marker in a title or summary; an
           HREF or WRITEUP that is not a page of the site (with --site-root).
  export   write labtalk/registries/accomplishments_v1.json from the tables, the
           file the site's derive script copies. --check compares instead (exit 1
           on drift).
Exit 2 means the engine run could not be read.
"""
from __future__ import annotations

import argparse
import csv
import importlib.util
import io
import json
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DATA_REL = Path("dottalkpp") / "data"
SCRIPTS_REL = DATA_REL / "scripts" / "metadata"
SEED = "SYSACCOMP_SEED_v1.dts"
ACC_CSV = "SYSACCOMP_IMPORT_v1.csv"
ANCH_CSV = "SYSACCANCH_IMPORT_v1.csv"
EXPORT_REL = Path("labtalk") / "registries" / "accomplishments_v1.json"
PROOFS_REL = Path("labtalk") / "registries" / "proofs.yaml"
REGRESSION_REL = Path("src") / "cli" / "cmd_regression.cpp"
WORK_REL = DATA_REL / "tmp" / "accomplishments"

ACC_COLS = ["ACC_ID", "ACC_DATE", "KIND", "STATE", "TITLE", "HREF", "WRITEUP", "NOTE", "VIEWS", "SUMMARY"]
ANCH_COLS = ["ACC_ID", "AKIND", "REPO", "REF", "SHOWN", "NOTE"]
KINDS = {"engine", "driver", "documentation", "publication", "testing", "tooling", "build",
         "quality", "process", "ai", "campus", "release", "writeup", "press"}
AKINDS = {"commit", "tag", "spec", "proof"}
VIEWS = {"log", "roadmap-current", "roadmap-beta", "pinocchio", "maturity"}
SHOWABLE = {"commit", "tag", "spec"}          # ruling 3: the page shows these only
REPOS = {"ccode", "site"}
HISTORICAL = "historical_review_needed"
# Refs a commit anchor must be reachable from: a commit on a scratch branch is not evidence.
PUBLISHED = {
    "ccode": ["HEAD", "refs/heads/development", "refs/remotes/origin/development",
              "refs/remotes/origin/main"],
    "site": ["HEAD", "refs/heads/main", "refs/remotes/origin/main"],
}
ID_RE = re.compile(r"acc\.(\d{8})\.[a-z0-9][a-z0-9-]*")
SEP = " | "

DTS_READ = """SET TALK OFF
SETPATH DBF metadata
WORKSPACE CLOSE
SELECT 0
USE SYSACCOMP
SQLSEL SELECT {acc} FROM SYSACCOMP
WORKSPACE CLOSE
SELECT 0
USE SYSACCANCH
SQLSEL SELECT {anch} FROM SYSACCANCH
WORKSPACE CLOSE
QUIT
""".format(acc=", ".join(ACC_COLS), anch=", ".join(ANCH_COLS))


def _drafter():
    spec = importlib.util.spec_from_file_location("draft_news_milestones", HERE / "draft_news_milestones.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


# --------------------------------------------------------------------------
# CSV source
# --------------------------------------------------------------------------
def read_csv(path: Path, cols: list[str]) -> list[dict]:
    with path.open(encoding="utf-8", newline="") as fh:
        r = csv.DictReader(fh)
        if r.fieldnames != cols:
            raise ValueError(f"{path.name}: header {r.fieldnames} != {cols}")
        return [dict(row) for row in r]


def write_csv(path: Path, cols: list[str], rows: list[dict]) -> None:
    buf = io.StringIO()
    w = csv.DictWriter(buf, fieldnames=cols, lineterminator="\n")
    w.writeheader()
    w.writerows(rows)
    path.write_text(buf.getvalue(), encoding="utf-8", newline="\n")


def sort_entries(rows: list[dict]) -> list[dict]:
    return sorted(rows, key=lambda r: (r["ACC_DATE"], r["ACC_ID"]))


def sort_anchors(rows: list[dict], entry_order: list[str]) -> list[dict]:
    pos = {a: i for i, a in enumerate(entry_order)}
    return sorted(rows, key=lambda r: pos.get(r["ACC_ID"], len(pos)))  # stable within an entry


# --------------------------------------------------------------------------
# Engine
# --------------------------------------------------------------------------
def run_engine(root: Path, exe: Path, script_text: str, name: str) -> str:
    work = root / WORK_REL
    work.mkdir(parents=True, exist_ok=True)
    script = work / f"{name}.dts"
    script.write_text(script_text, encoding="ascii", newline="\r\n")
    r = subprocess.run([str(exe), "--script", str(script.resolve())], cwd=root / DATA_REL,
                       capture_output=True, timeout=600)
    text = (r.stdout + r.stderr).decode("utf-8", "replace")
    (work / f"{name}.log").write_text(text, encoding="utf-8")
    return text


def seed(root: Path, exe: Path) -> tuple[int, str]:
    seed_path = (root / SCRIPTS_REL / SEED).resolve().as_posix()
    text = run_engine(root, exe, f"DOTSCRIPT {seed_path}\nQUIT\n", "seed")
    counts = [int(n) for n in re.findall(r"Imported (\d+) records from scripts/metadata/SYSACC", text)]
    if len(counts) != 2:
        return 2, f"seed: expected two IMPORT lines, saw {len(counts)} (log: {WORK_REL / 'seed.log'})"
    want = (len(read_csv(root / SCRIPTS_REL / ACC_CSV, ACC_COLS)),
            len(read_csv(root / SCRIPTS_REL / ANCH_CSV, ANCH_COLS)))
    if tuple(counts) != want:
        return 2, f"seed: imported {counts}, the CSVs hold {list(want)}"
    return 0, f"seed: SYSACCOMP {counts[0]} records, SYSACCANCH {counts[1]} records"


def parse_select(text: str, cols: list[str]) -> list[dict]:
    """One SQLSEL result: a 'A | B' header, rows, then 'N row(s) selected.'"""
    header = SEP.join(cols)
    lines = text.splitlines()
    for i, raw in enumerate(lines):
        line = raw.strip()
        if line.startswith(". "):
            line = line[2:].strip()
        if line != header:
            continue
        rows = []
        for body in lines[i + 1:]:
            m = re.fullmatch(r"\s*(\d+) row\(s\) selected\.\s*", body)
            if m:
                if int(m.group(1)) != len(rows):
                    raise ValueError(f"SQLSEL said {m.group(1)} rows for {cols[0]}..., parsed {len(rows)}")
                return rows
            body = body.rstrip("\r\n")
            if body.endswith(" |"):        # an empty last column, its trailing blank trimmed
                body += " "
            parts = body.split(SEP, len(cols) - 1)
            if len(parts) != len(cols):
                raise ValueError(f"unparsable SQLSEL row ({len(parts)} of {len(cols)} columns): {body[:120]}")
            rows.append({c: p.strip() for c, p in zip(cols, parts)})
        raise ValueError(f"SQLSEL result for {cols[0]}... has no row count")
    raise ValueError(f"no SQLSEL result headed '{header}'")


def read_tables(root: Path, exe: Path, from_log: Path | None = None) -> tuple[list[dict], list[dict]]:
    text = from_log.read_text(encoding="utf-8") if from_log else run_engine(root, exe, DTS_READ, "read")
    return parse_select(text, ACC_COLS), parse_select(text, ANCH_COLS)


# --------------------------------------------------------------------------
# Check
# --------------------------------------------------------------------------
def proof_vocab(root: Path) -> tuple[set[str], set[str]]:
    import yaml
    doc = yaml.safe_load((root / PROOFS_REL).read_text(encoding="utf-8"))
    states = {s["id"] for s in doc.get("proof_states", [])}
    ids = {p["id"] for p in doc.get("proofs", []) if isinstance(p, dict) and "id" in p}
    return states, ids


def registered_specs(root: Path) -> set[str]:
    text = (root / REGRESSION_REL).read_text(encoding="utf-8", errors="replace")
    return set(re.findall(r'"([A-Z0-9_]+)",\s*\n\s*"[^"]+\.dts"', text))


def _git_ok(repo: Path, *args: str) -> bool:
    return subprocess.run(["git", "--no-optional-locks", "-C", str(repo), *args],
                          capture_output=True).returncode == 0


def resolve_anchor(a: dict, repos: dict[str, Path | None], specs: set[str], proofs: set[str]) -> str | None:
    """None when the anchor resolves; otherwise why not."""
    kind, ref = a["AKIND"], a["REF"]
    if kind == "spec":
        return None if ref in specs else f"regression spec {ref} is not registered"
    if kind == "proof":
        return None if ref in proofs else f"proof {ref} is not in proofs.yaml"
    repo = repos.get(a["REPO"])
    if repo is None:
        return "skip"
    if kind == "tag":
        return None if _git_ok(repo, "rev-parse", "-q", "--verify", f"refs/tags/{ref}^{{}}") \
            else f"tag {ref} is not in {a['REPO']}"
    if not _git_ok(repo, "cat-file", "-e", f"{ref}^{{commit}}"):
        return f"commit {ref} is not in {a['REPO']}"
    for head in PUBLISHED[a["REPO"]]:
        if _git_ok(repo, "rev-parse", "-q", "--verify", head) and \
                _git_ok(repo, "merge-base", "--is-ancestor", ref, head):
            return None
    return f"commit {ref} is in {a['REPO']} but on no published branch of it"


def check(entries: list[dict], anchors: list[dict], *, csv_entries: list[dict], csv_anchors: list[dict],
          states: set[str], proofs: set[str], specs: set[str], repos: dict[str, Path | None],
          routes: set[str] | None) -> tuple[list[str], list[str]]:
    fails, notes = [], []
    # 1. the tables are the CSVs, loaded
    if sort_entries(entries) != sort_entries(csv_entries):
        t = {e["ACC_ID"]: e for e in entries}
        c = {e["ACC_ID"]: e for e in csv_entries}
        for k in sorted(set(t) | set(c)):
            if t.get(k) != c.get(k):
                fails.append(f"{k}: SYSACCOMP disagrees with {ACC_CSV} (reseed)")
    key = lambda r: tuple(r[c] for c in ANCH_COLS)
    if sorted(map(key, anchors)) != sorted(map(key, csv_anchors)):
        fails.append(f"SYSACCANCH disagrees with {ANCH_CSV} (reseed)")
    # 2. entries
    by_id: dict[str, list[dict]] = {}
    for a in anchors:
        by_id.setdefault(a["ACC_ID"], []).append(a)
    seen = set()
    drafter = _drafter()
    for e in entries:
        k = e["ACC_ID"]
        if k in seen:
            fails.append(f"{k}: duplicate ACC_ID")
        seen.add(k)
        m = ID_RE.fullmatch(k)
        if not m or m.group(1) != e["ACC_DATE"]:
            fails.append(f"{k}: ACC_ID must be acc.<ACC_DATE>.<slug> (date {e['ACC_DATE']})")
        if e["STATE"] not in states:
            fails.append(f"{k}: STATE {e['STATE']!r} is not a proofs.yaml proof state")
        views = [v for v in e["VIEWS"].split(",") if v]
        for v in views:
            if v not in VIEWS:
                fails.append(f"{k}: VIEW {v!r} is not one of {sorted(VIEWS)}")
        if views and e["KIND"] in ("writeup", "press"):
            fails.append(f"{k}: a {e['KIND']} is listed from its own page; give it no VIEWS")
        if e["KIND"] not in KINDS:
            fails.append(f"{k}: KIND {e['KIND']!r} is not one of {sorted(KINDS)}")
        for fld in ("TITLE", "SUMMARY"):
            if not e[fld]:
                fails.append(f"{k}: empty {fld}")
        text = f"{e['TITLE']} {e['SUMMARY']}"
        if "DRAFT" in text:
            fails.append(f"{k}: DRAFT text")
        for hit in drafter.INTERNAL_ID.findall(text):
            fails.append(f"{k}: internal id {hit} in the text")
        for hit in drafter.SOURCE_PATH.findall(text):
            fails.append(f"{k}: source path {hit} in the text")
        if "\u2014" in text or SEP in text:
            fails.append(f"{k}: em-dash or ' | ' in the text")
        own = by_id.get(k, [])
        if not own:
            if e["STATE"] != HISTORICAL:
                fails.append(f"{k}: no anchor; an unanchored entry must be STATE {HISTORICAL}")
            elif not e["NOTE"]:
                fails.append(f"{k}: unanchored and historical, but no NOTE saying why")
        elif e["KIND"] not in ("writeup", "press") and not any(a["SHOWN"] == "T" for a in own):
            notes.append(f"{k}: anchored, but no anchor is shown on the page")
        if routes is not None:
            for fld in ("HREF", "WRITEUP"):
                if e[fld] and (e[fld].split("#", 1)[0].rstrip("/") or "/") not in routes:
                    fails.append(f"{k}: {fld} {e[fld]} is not a page on the site")
    # 3. anchors
    skipped = 0
    for a in anchors:
        k = a["ACC_ID"]
        if k not in seen:
            fails.append(f"anchor {a['REF']}: ACC_ID {k} is not in SYSACCOMP")
        if a["AKIND"] not in AKINDS:
            fails.append(f"{k}: AKIND {a['AKIND']!r} is not one of {sorted(AKINDS)}")
            continue
        if a["AKIND"] in ("commit", "tag") and a["REPO"] not in REPOS:
            fails.append(f"{k}: REPO {a['REPO']!r} is not one of {sorted(REPOS)}")
            continue
        if a["SHOWN"] not in ("T", "F"):
            fails.append(f"{k}: SHOWN must be T or F")
        if a["SHOWN"] == "T" and a["AKIND"] not in SHOWABLE:
            fails.append(f"{k}: a {a['AKIND']} anchor cannot be shown on the page")
        why = resolve_anchor(a, repos, specs, proofs)
        if why == "skip":
            skipped += 1
        elif why:
            fails.append(f"{k}: {why}")
    if skipped:
        notes.append(f"{skipped} anchor(s) in a repo not given (pass --site-root): not resolved")
    return fails, notes


# --------------------------------------------------------------------------
# Export
# --------------------------------------------------------------------------
def export_doc(entries: list[dict], anchors: list[dict]) -> dict:
    by_id: dict[str, list[dict]] = {}
    for a in anchors:
        by_id.setdefault(a["ACC_ID"], []).append(
            {"kind": a["AKIND"], "repo": a["REPO"], "ref": a["REF"], "shown": a["SHOWN"] == "T"})
    items = []
    for e in sorted(entries, key=lambda r: (r["ACC_DATE"], r["ACC_ID"]), reverse=True):
        d = e["ACC_DATE"]
        item = {"id": e["ACC_ID"], "date": f"{d[:4]}-{d[4:6]}-{d[6:]}", "kind": e["KIND"],
                "state": e["STATE"], "title": e["TITLE"], "summary": e["SUMMARY"]}
        for src, dst in (("HREF", "href"), ("WRITEUP", "writeup"), ("NOTE", "note")):
            if e[src]:
                item[dst] = e[src]
        item["views"] = [v for v in e["VIEWS"].split(",") if v]
        item["anchors"] = by_id.get(e["ACC_ID"], [])
        items.append(item)
    return {
        "$comment": "GENERATED by tools/fullstack_docs/accomplishments.py export from the "
                    "SYSACCOMP and SYSACCANCH x64 tables (read with SQLSEL). Do not hand-edit: "
                    "change dottalkpp/data/scripts/metadata/SYSACC*_IMPORT_v1.csv, reseed, re-export.",
        "schema": "x64base.accomplishments.v1",
        "count": len(items),
        "items": items,
    }


def render(doc: dict) -> str:
    return json.dumps(doc, indent=2, ensure_ascii=False) + "\n"


# --------------------------------------------------------------------------
# Append (the drafter's --approve path)
# --------------------------------------------------------------------------
def append(root: Path, new_entries: list[dict], new_anchors: list[dict]) -> None:
    acc_path, anch_path = root / SCRIPTS_REL / ACC_CSV, root / SCRIPTS_REL / ANCH_CSV
    entries = read_csv(acc_path, ACC_COLS)
    have = {e["ACC_ID"] for e in entries}
    dup = [e["ACC_ID"] for e in new_entries if e["ACC_ID"] in have]
    if dup:
        raise ValueError(f"already in the ledger: {', '.join(dup)}")
    entries = sort_entries(entries + [{c: e.get(c, "") for c in ACC_COLS} for e in new_entries])
    anchors = read_csv(anch_path, ANCH_COLS) + [{c: a.get(c, "") for c in ANCH_COLS} for a in new_anchors]
    write_csv(acc_path, ACC_COLS, entries)
    write_csv(anch_path, ANCH_COLS, sort_anchors(anchors, [e["ACC_ID"] for e in entries]))


def newest_date(root: Path) -> str:
    """Newest ledger date, YYYY-MM-DD. Read from the CSV: `check` holds it equal to the table."""
    rows = read_csv(root / SCRIPTS_REL / ACC_CSV, ACC_COLS)
    d = max(r["ACC_DATE"] for r in rows)
    return f"{d[:4]}-{d[4:6]}-{d[6:]}"


# --------------------------------------------------------------------------
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=["seed", "check", "export"])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--exe", default="dottalkpp/bin/dottalkpp.exe", help="relative to --root, or absolute")
    ap.add_argument("--site-root", type=Path, help="site checkout: resolves site anchors and page links")
    ap.add_argument("--from-log", type=Path, help="parse a saved engine log instead of running the engine")
    ap.add_argument("--out", type=Path, help=f"export target (default {EXPORT_REL.as_posix()})")
    ap.add_argument("--check", dest="compare", action="store_true", help="export: compare, write nothing")
    a = ap.parse_args(argv)
    root = a.root.resolve()
    exe = Path(a.exe) if Path(a.exe).is_absolute() else root / a.exe
    if not a.from_log and not exe.is_file():
        # A fresh clone or worktree has no dottalkpp/bin/dottalkpp.exe (*.exe is
        # gitignored), and subprocess used to report it as a bare "[WinError 2]"
        # (full-stack run 4). Name the path and the step that creates it.
        print(f"accomplishments: ERROR -- engine not found at {exe}; stage the runtime first "
              "(./datarun.ps1 copies the newest build into dottalkpp/bin, or pass --exe)")
        return 2
    try:
        if a.mode == "seed":
            rc, msg = seed(root, exe)
            print(f"accomplishments: {msg}")
            return rc
        entries, anchors = read_tables(root, exe, a.from_log)
        if a.mode == "export":
            out = a.out or root / EXPORT_REL
            want = render(export_doc(entries, anchors))
            if a.compare:
                have = out.read_text(encoding="utf-8") if out.exists() else ""
                if have != want:
                    print(f"accomplishments: DRIFT -- {out} is not the export of the tables; re-export")
                    return 1
                print(f"accomplishments: export current ({len(entries)} entries)")
                return 0
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_text(want, encoding="utf-8", newline="\n")
            print(f"accomplishments: wrote {len(entries)} entries, {len(anchors)} anchors -> {out}")
            return 0
        states, proofs = proof_vocab(root)
        site = a.site_root.resolve() if a.site_root else None
        fails, notes = check(
            entries, anchors,
            csv_entries=read_csv(root / SCRIPTS_REL / ACC_CSV, ACC_COLS),
            csv_anchors=read_csv(root / SCRIPTS_REL / ANCH_CSV, ANCH_COLS),
            states=states, proofs=proofs, specs=registered_specs(root),
            repos={"ccode": root, "site": site},
            routes=_drafter().site_routes(site) if site else None)
        unanch = sum(1 for e in entries if e["STATE"] == HISTORICAL)
        for n in notes:
            print(f"  note: {n}")
        if fails:
            print(f"accomplishments: FAIL -- {len(fails)} problem(s)")
            for f in fails:
                print(f"  - {f}")
            return 1
        print(f"accomplishments: PASS -- {len(entries)} entries ({unanch} unanchored historical), "
              f"{len(anchors)} anchors resolve")
        return 0
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        print(f"accomplishments: ERROR -- {exc}")
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
