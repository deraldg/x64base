#!/usr/bin/env python3
"""glossary_audit.py -- PASS.GLOSSARY.CHECK: is the house vocabulary current, homed, credited and published.

Owner 2026-12-13: "add a glossary pass to our pass list", then "a glossary pass is now a step in
the fullstack document push, after the manual before the website". So this runs two ways:

  weekly    run_passes.py run PASS.GLOSSARY.CHECK (Monday). Everything is REVIEW except a
            glossary the tools cannot read (FAIL).
  push      glossary_audit.py --push, between the manual build (Gate 6) and the website
            (Phase 8). Exit 4 on FAIL, and a drifted public vocabulary index is a FAIL here,
            because the next step publishes it.

The surfaces it reads (measured 2026-12-13; see AIF-193 concept, section 16):

  labtalk/ai_portal/AI_GLOSSARY_V1.md     the coined house vocabulary, a pointer index
                                          (one line per term and a home)
  docs/glossary/glossary_master_v0.csv    the product glossary (controlled terms); policy
                                          docs/governance/03_glossary_policy.md
  <site>/content/docs/dev/coined-vocabulary-index.mdx
                                          the public index DERIVED from both by
                                          tools/fullstack_docs/glossary_sync.py

The checks:

  G1 parse     every glossary bullet is read by glossary_sync.parse (else FAIL: the
               published index would silently drop terms, and glossary_sync refuses to emit)
  G2 home      every term reaches a home: its own Home:, its section's Home:, or a cited path
  G3 paths     every path a term cites still exists (a dead home is a stale entry)
  G4 credit    every term says who or when: a date, a member, "owner" or "coined", in the
               entry or its section heading (the owner's "credit everything" rule)
  G5 product   the product CSV: ids unique, one canonical term per concept (policy: "one
               concept gets one canonical term"), no canonical term used as another's alias,
               required cells filled
  G6 site      the public index matches what glossary_sync would emit now
  G7 new       docs changed in the last 30 days that mark a term as coined or a house term
               which the glossary does not contain (candidates; the SERVICE pass decides)
  G8 coverage  every identifier family, recall trigger, recurring coined phrase and curated
               house abbreviation the house surfaces use has a glossary entry
               (tools/passes/glossary_coverage.py; register labtalk/registries/glossary_coverage.csv).
               REVIEW only: a coverage backlog never stops the doc push (owner-approved)

Usage:
  python tools/passes/glossary_audit.py            weekly report, exit 0 OK / 3 REVIEW / 4 FAIL
  python tools/passes/glossary_audit.py --push     the push step
  python tools/passes/glossary_audit.py --json
  --site PATH   the x64base-site tree (default: env X64BASE_SITE, else D:/dev/x64base-site)
"""
from __future__ import annotations

import argparse
import csv
import importlib.util
import json
import os
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
GLOSSARY = Path("labtalk/ai_portal/AI_GLOSSARY_V1.md")
PRODUCT = Path("docs/glossary/glossary_master_v0.csv")
SITE_PAGE = Path("content/docs/dev/coined-vocabulary-index.mdx")
DEFAULT_SITE = Path("D:/dev/x64base-site")
NEW_TERM_DAYS = 30

PATH_RE = re.compile(r"`([A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)+\.(?:md|mdx|py|cpp|hpp|h|yaml|yml|csv|ps1|json|dts|txt))`")
HOME_RE = re.compile(r"\bHome:", re.I)
# a pointer that reaches a home: a backticked path or file name, or a register number the
# intake queue / ruling register / open-items register resolves (AIF-082, R131, OI-024)
POINTER_RE = re.compile(r"`[^`\s]*(?:/|\.[A-Za-z]{1,5})[^`\s]*`|\b(?:AIF-\d{3}|R\d{2,3}|OI-\d{3})\b")
CREDIT_RE = re.compile(r"(20\d\d-\d\d-\d\d|\bmember\.[a-z]|\bowner\b|\bcoined\b|\bnamed by\b|\bcredit)", re.I)
TERM_RE = re.compile(r"^- \*\*(?P<term>[^*]+?)\.?\*\*")
COINED_AFTER = re.compile(r"\*\*([A-Za-z][A-Za-z0-9 _.-]{2,40}?)\*\*[^.\n]{0,60}?\b(coined|house term|house word)\b", re.I)
COINED_BEFORE = re.compile(r"\b(coined|house term|house word)\b[^.\n]{0,40}?[\"*`]{1,2}([A-Za-z][A-Za-z0-9 _.-]{2,40}?)[\"*`]{1,2}", re.I)


def _sync_module(root: Path):
    spec = importlib.util.spec_from_file_location("glossary_sync", root / "tools/fullstack_docs/glossary_sync.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


_COV = None


def _coverage_module():
    global _COV
    if _COV is None:
        spec = importlib.util.spec_from_file_location("glossary_coverage", HERE / "glossary_coverage.py")
        _COV = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(_COV)
    return _COV


def entries(md: str) -> list[dict]:
    """[{term, section, section_head, text}] in document order. section_head is the section's
    heading line plus every section-level '- Home:' line in it, wherever it sits: a term
    inherits its section's home and its section's credit (the house layout puts the shared
    Home: after the terms)."""
    out, heads, section = [], {"(unsectioned)": ""}, "(unsectioned)"
    lines = md.splitlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        if line.startswith("## "):
            section = line[3:].strip()
            heads[section] = line
            i += 1
            continue
        home = re.match(r"^- Home:", line)
        m = TERM_RE.match(line)
        if not (home or m):
            i += 1
            continue
        body = [line]
        i += 1
        while i < len(lines) and lines[i].startswith("  ") and not lines[i].lstrip().startswith("- "):
            body.append(lines[i].strip())
            i += 1
        if home:
            heads[section] += " | " + " ".join(body)
        else:
            out.append({"term": m.group("term").strip(), "section": section, "text": " ".join(body)})
    for e in out:
        e["section_head"] = heads[e["section"]]
    return out


def changed_docs(root: Path, days: int) -> list[Path]:
    r = subprocess.run(["git", "--no-optional-locks", "-C", str(root), "log", f"--since={days}.days",
                        "--name-only", "--format=", "--", "*.md"], capture_output=True, text=True)
    names = sorted(set(r.stdout.split())) if r.returncode == 0 else []
    return [root / n for n in names
            if "manualgen/published" not in n and not n.startswith("tmp/") and n != GLOSSARY.as_posix()]


def new_terms(root: Path, glossary_lower: str, days: int = NEW_TERM_DAYS) -> dict[str, str]:
    found: dict[str, str] = {}
    for p in changed_docs(root, days):
        if not p.is_file():
            continue
        t = p.read_text(encoding="utf-8", errors="replace")
        for m in COINED_AFTER.finditer(t):
            found.setdefault(m.group(1).strip(), p.relative_to(root).as_posix())
        for m in COINED_BEFORE.finditer(t):
            found.setdefault(m.group(2).strip(), p.relative_to(root).as_posix())
    decided = {t for (kind, t), r in _coverage_module().read_register(root).items()
               if r["DECISION"].strip().lower() in ("not-ours", "not-a-term")}
    return {k: v for k, v in sorted(found.items()) if k.lower() not in glossary_lower and k.lower() not in decided}


def product_findings(root: Path) -> list[dict]:
    p = root / PRODUCT
    if not p.is_file():
        return [{"key": "PASS.GLOSSARY:product:missing", "severity": "REVIEW",
                 "text": f"product glossary {PRODUCT.as_posix()} is missing"}]
    with open(p, newline="", encoding="utf-8", errors="replace") as fh:
        rows = [r for r in csv.DictReader(fh) if any((v or "").strip() for v in r.values())]
    out, ids, canon = [], {}, {}
    for n, r in enumerate(rows, 2):
        tid, term = (r.get("term_id") or "").strip(), (r.get("canonical_term") or "").strip()
        empty = [k for k in ("term_id", "canonical_term", "short_definition", "review_status") if not (r.get(k) or "").strip()]
        if empty:
            out.append({"key": f"PASS.GLOSSARY:product:empty:{tid or n}", "severity": "REVIEW",
                        "text": f"product glossary row {n} ({tid or 'no id'}): empty {', '.join(empty)}"})
        if tid in ids:
            out.append({"key": f"PASS.GLOSSARY:product:dup-id:{tid}", "severity": "REVIEW",
                        "text": f"product glossary: term_id {tid} on rows {ids[tid]} and {n}"})
        ids.setdefault(tid, n)
        if term.lower() in canon:
            out.append({"key": f"PASS.GLOSSARY:product:dup-term:{term.lower()}", "severity": "REVIEW",
                        "text": f"product glossary: canonical term '{term}' twice (rows {canon[term.lower()]} and {n});"
                                f" policy is one concept, one canonical term"})
        canon.setdefault(term.lower(), n)
    for n, r in enumerate(rows, 2):
        for alias in re.split(r"[;|]", (r.get("aliases") or "") + ";" + (r.get("legacy_terms") or "")):
            a = alias.strip().lower()
            if a and a in canon and canon[a] != n:
                out.append({"key": f"PASS.GLOSSARY:product:alias-is-canonical:{a}", "severity": "REVIEW",
                            "text": f"product glossary row {n}: alias '{alias.strip()}' is the canonical term of row {canon[a]}"})
    return out


def site_finding(root: Path, site: Path | None, push: bool) -> tuple[dict | None, str]:
    if site is None or not (site / SITE_PAGE).is_file():
        return None, "public index not checked (site tree not found)"
    r = subprocess.run([sys.executable, str(root / "tools/fullstack_docs/glossary_sync.py"), "check",
                        "--source-root", str(root), "--page", str(site / SITE_PAGE)],
                       capture_output=True, text=True, timeout=300)
    if r.returncode == 0:
        return None, "public index in sync"
    return ({"key": "PASS.GLOSSARY:site-drift", "severity": "FAIL" if push else "REVIEW",
             "text": f"public vocabulary index {SITE_PAGE.as_posix()} has drifted from the glossary; "
                     f"regenerate with tools/fullstack_docs/glossary_sync.py emit before the website step"},
            "public index DRIFTED")


def audit(root: Path, site: Path | None = None, push: bool = False, new_days: int = NEW_TERM_DAYS) -> dict:
    gpath = root / GLOSSARY
    if not gpath.is_file():
        f = {"key": "PASS.GLOSSARY:missing", "severity": "FAIL", "text": f"{GLOSSARY.as_posix()} is missing"}
        return {"terms": 0, "findings": [f], "notes": []}
    md = gpath.read_text(encoding="utf-8", errors="replace")
    ents = entries(md)
    finds, notes = [], []

    # G1: glossary_sync reads every bullet
    bullets = [l for l in md.splitlines() if l.startswith("- **")]
    parsed = _sync_module(root).parse(md)
    if len(parsed) != len(bullets):
        finds.append({"key": "PASS.GLOSSARY:parse", "severity": "FAIL",
                      "text": f"glossary_sync reads {len(parsed)} of {len(bullets)} glossary bullets; "
                              f"the public index cannot be emitted until every term parses"})

    # G2 + G3 + G4, per term
    homeless, uncredited = [], []
    for e in ents:
        paths = PATH_RE.findall(e["text"])
        if not (HOME_RE.search(e["text"]) or HOME_RE.search(e["section_head"]) or POINTER_RE.search(e["text"])):
            homeless.append(e["term"])
        for p in paths:
            if not (root / p).exists():
                finds.append({"key": f"PASS.GLOSSARY:dead-path:{p}", "severity": "REVIEW",
                              "text": f"term '{e['term']}' cites {p}, which no longer exists"})
        if not (CREDIT_RE.search(e["text"]) or CREDIT_RE.search(e["section_head"].split(" | ")[0])):
            uncredited.append(e["term"])
    if homeless:
        finds.append({"key": "PASS.GLOSSARY:homeless", "severity": "REVIEW",
                      "text": f"{len(homeless)} term(s) reach no home (no Home:, no section Home:, no file or AIF/R/OI pointer): "
                              + "; ".join(homeless)})
    if uncredited:
        finds.append({"key": "PASS.GLOSSARY:uncredited", "severity": "REVIEW",
                      "text": f"{len(uncredited)} term(s) carry no credit line (no date, member, owner or 'coined' "
                              f"in the entry or its section heading): " + "; ".join(uncredited)})

    # G5
    finds += product_findings(root)

    # G6
    f, note = site_finding(root, site, push)
    notes.append(note)
    if f:
        finds.append(f)

    # G8: coverage -- every term the house uses (owner 2026-12-13); REVIEW only, never a stop
    cov = _coverage_module().coverage(root)
    finds += _coverage_module().findings(cov)
    notes.append(_coverage_module().summary(cov))

    # G7
    for term, where in new_terms(root, md.lower(), new_days).items():
        finds.append({"key": f"PASS.GLOSSARY:new:{term.lower()}", "severity": "REVIEW",
                      "text": f"'{term}' is marked as a coined or house term in {where} and is not in the glossary"})

    return {"terms": len(ents), "homeless": len(homeless), "uncredited": len(uncredited),
            "findings": finds, "notes": notes}


def worst(findings) -> str:
    sev = {f["severity"] for f in findings}
    return "FAIL" if "FAIL" in sev else "REVIEW" if sev else "OK"


def default_site() -> Path | None:
    s = os.environ.get("X64BASE_SITE")
    p = Path(s) if s else DEFAULT_SITE
    return p if p.is_dir() else None


def check(root: Path) -> tuple[str, float, str, list[dict]]:
    """The PASS.GLOSSARY.CHECK entry point for run_passes.py."""
    a = audit(root, default_site())
    summary = (f"{a['terms']} term(s); {a.get('homeless', 0)} without a home, "
               f"{a.get('uncredited', 0)} without a credit line; " + "; ".join(a["notes"]))
    return worst(a["findings"]), float(len(a["findings"])), summary, a["findings"]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--site", type=Path, default=None)
    ap.add_argument("--push", action="store_true", help="full-stack push step: site drift is a FAIL")
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args(argv)
    root = a.root.resolve()
    site = a.site if a.site else default_site()
    res = audit(root, site, push=a.push)
    v = worst(res["findings"])
    if a.json:
        print(json.dumps(dict(res, verdict=v), indent=2))
    else:
        print(f"glossary-audit: {v} -- {res['terms']} term(s); {res.get('homeless', 0)} without a home, "
              f"{res.get('uncredited', 0)} without a credit line; " + "; ".join(res["notes"]))
        for f in res["findings"]:
            print(f"    [{f['severity']}] {f['text']}")
    return {"OK": 0, "REVIEW": 3, "FAIL": 4}[v] if not a.push else (4 if v == "FAIL" else 0)


if __name__ == "__main__":
    raise SystemExit(main())
