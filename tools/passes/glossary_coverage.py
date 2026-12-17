#!/usr/bin/env python3
"""glossary_coverage.py -- does the glossary hold every term the house actually uses.

Owner 2026-12-13: "the glossary should contain all of the terms we use in ai friendly,
ai portal, etc." and "OI open item, what is an r number, etc."; plan approved ("go").

Part of PASS.GLOSSARY.CHECK (tools/passes/glossary_audit.py calls coverage()). Four kinds
of vocabulary, harvested from the house surfaces (SCOPE below), each with its own detector
because each has a different noise profile (measured 2026-12-13, 726 docs):

  id       identifier families: PREFIX-NNN / PREFIX-x (OI-082, R131 is the R family,
           AIF-193, DEV-33, WM-11, P-a) and dotted names (member., board., trigger.).
           A family used in MIN_DOCS or more documents needs a glossary entry.
           High precision; outside standards (SHA-1, UTF-8, ISO-8601) are decided once
           as not-ours in the register.
  trigger  recall triggers, read exactly from labtalk/registries/portal_recall_graph.yaml.
  phrase   bold or quoted phrases used in MIN_DOCS or more documents. Noisy by nature
           (roughly half were real terms on the first run), so every candidate is decided
           once in the register and only undecided ones are reported again.
  abbrev   house abbreviations and short words (Tier 0, conch, gate). NOT harvested: a
           blind all-caps scan found 682 recurring words, mostly emphasis and engine
           verbs. They are listed by hand in the register instead.

The register is labtalk/registries/glossary_coverage.csv:

  KIND,TERM,DECISION,NOTE,DECIDED_BY,DATE
  DECISION: term (belongs in the glossary) | alias:<glossary term> | not-ours | not-a-term

A term is COVERED when the glossary names it in a term line (the bold head of a
"- **term** -- ..." bullet), or when its decision is alias:X and X is so named. An id
family is covered when its prefix (OI, AIF, R...) appears as a word in a term head.

Coverage is REVIEW, never FAIL: owner-approved, so a backlog never blocks the doc push.

Usage:
  python tools/passes/glossary_coverage.py              report
  python tools/passes/glossary_coverage.py --candidates print every harvested candidate
                                                        with its document count
"""
from __future__ import annotations

import argparse
import csv
import re
import subprocess
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
GLOSSARY = Path("labtalk/ai_portal/AI_GLOSSARY_V1.md")
REGISTER = Path("labtalk/registries/glossary_coverage.csv")
RECALL = Path("labtalk/registries/portal_recall_graph.yaml")
MIN_DOCS = 3
FIELDS = ["KIND", "TERM", "DECISION", "NOTE", "DECIDED_BY", "DATE"]
KINDS = ("id", "trigger", "phrase", "abbrev")

# the house surfaces: where the vocabulary is used, not where it is generated
SCOPE_DIRS = ["docs/ai-friendly", "labtalk/ai_portal", "labtalk/registries", "coordination",
              "docs/maintenance", "docs/agents", ".claude/skills"]
SCOPE_FILES = ["CLAUDE.md", "AGENTS.md", "AI_PORTAL.md", "AI_README.md"]
SKIP = ("manualgen/published", "TIER0_STATE.md", "/tmp/", "AI_GLOSSARY_V1.md", "assembled")
MAX_LIST = 12          # a REVIEW line names this many, then counts the rest (--candidates lists all)

ID_NUM = re.compile(r"\b([A-Z][A-Z0-9]{0,7})-(?:\d{2,8}|[a-z])\b")
ID_R = re.compile(r"\bR\d{2,3}\b")                     # ruling numbers are written R131, no dash
ID_NS = re.compile(r"(?<![\w./])(member|board|trigger|doc|proof|project|host|app)\.[a-z]")
BOLD = re.compile(r"\*\*([A-Za-z][A-Za-z0-9 '/_-]{2,30}?)\*\*")
QUOTED = re.compile(r'(?<![A-Za-z])"([a-z][a-z-]{2,20}(?: [a-z-]{2,20}){0,2})"')
TRIGGER = re.compile(r"\btrigger\.([a-z_]+)")
HEAD = re.compile(r"^- \*\*([^*]+)\*\*", re.M)


def tracked(root: Path) -> list[str] | None:
    """The census is `git ls-files`, never a filesystem walk (the message_inventory.py rule).
    None when root is not a git work tree (the unit tests' temporary trees)."""
    r = subprocess.run(["git", "--no-optional-locks", "-C", str(root), "ls-files", "-z", "--", *SCOPE_DIRS,
                        *SCOPE_FILES], capture_output=True)
    if r.returncode != 0:
        return None
    return [x for x in r.stdout.decode("utf-8", "replace").split("\0") if x]


def scope_files(root: Path) -> list[Path]:
    """Tracked house documents only. Found 2026-12-17: walking the disk on Grimwood harvested
    untracked generated copies of the assembled developer manual (old doc-flush runs and
    review folders), and their command-page anchors ("cmd-loop", "cmd-tuple", ...) came out
    as 150+ "recurring coined phrases"."""
    rels = tracked(root)
    if rels is None:
        rels = []
        for d in SCOPE_DIRS:
            base = root / d
            if base.is_dir():
                rels += [p.relative_to(root).as_posix() for p in base.rglob("*.md") if p.is_file()]
        rels += [f for f in SCOPE_FILES if (root / f).is_file()]
    keep = {r for r in rels if r.endswith(".md") and not any(s in "/" + r for s in SKIP)}
    return sorted(root / r for r in keep if (root / r).is_file())


def harvest(root: Path) -> dict[str, dict[str, set[str]]]:
    """kind -> candidate -> set of documents (relative paths)."""
    got: dict[str, dict[str, set[str]]] = {k: defaultdict(set) for k in ("id", "phrase")}
    for p in scope_files(root):
        rel = p.relative_to(root).as_posix()
        t = p.read_text(encoding="utf-8", errors="replace")
        for m in ID_NUM.finditer(t):
            got["id"][m.group(1) + "-"].add(rel)
        if ID_R.search(t):
            got["id"]["R"].add(rel)
        for m in ID_NS.finditer(t):
            got["id"][m.group(1) + "."].add(rel)
        for m in BOLD.finditer(t):
            k = m.group(1).strip().lower()
            if len(k.split()) <= 4 and not k[0].isdigit() and not m.group(1).isupper():
                got["phrase"][k].add(rel)
        for m in QUOTED.finditer(t):
            got["phrase"][m.group(1)].add(rel)
    return got


def triggers(root: Path) -> list[str]:
    p = root / RECALL
    return sorted(set(TRIGGER.findall(p.read_text(encoding="utf-8", errors="replace")))) if p.is_file() else []


def read_register(root: Path) -> dict[tuple[str, str], dict]:
    p = root / REGISTER
    if not p.is_file():
        return {}
    with open(p, newline="", encoding="utf-8") as fh:
        return {(r["KIND"].strip(), r["TERM"].strip().lower()): r for r in csv.DictReader(fh)}


def heads(md: str) -> list[str]:
    return [h.strip().lower() for h in HEAD.findall(md)]


def named(term: str, hs: list[str], kind: str) -> bool:
    t = term.lower()
    if kind == "id":
        word = t.rstrip("-.")
        rx = re.compile(r"(?<![a-z0-9])" + re.escape(word) + r"(?![a-z0-9])")
        return any(rx.search(h) for h in hs)
    if kind == "trigger":
        return any(t in h or t.replace("_", " ") in h or ("trigger." + t) in h for h in hs)
    rx = re.compile(r"(?<![a-z0-9])" + re.escape(t) + r"(?![a-z0-9])")
    return any(rx.search(h) for h in hs)


def coverage(root: Path, min_docs: int = MIN_DOCS) -> dict:
    """-> {kind: {"need": [...], "covered": [...], "missing": [...], "undecided": [...]}}"""
    gl = root / GLOSSARY
    md = gl.read_text(encoding="utf-8", errors="replace").lower() if gl.is_file() else ""
    hs = heads(md)
    reg = read_register(root)
    got = harvest(root)
    cand = {
        "id": {k: len(v) for k, v in got["id"].items() if len(v) >= min_docs},
        "phrase": {k: len(v) for k, v in got["phrase"].items() if len(v) >= min_docs},
        "trigger": {t: 0 for t in triggers(root)},
        "abbrev": {r["TERM"].strip(): 0 for (kind, _), r in reg.items() if kind == "abbrev"},
    }
    out = {}
    for kind in KINDS:
        need, covered, missing, undecided, groups = [], [], [], [], {}
        for term in sorted(cand[kind], key=lambda k: (-cand[kind][k], k)):
            r = reg.get((kind, term.lower()))
            dec = (r["DECISION"].strip().lower() if r else "")
            if dec in ("not-ours", "not-a-term"):
                continue
            if dec.startswith("alias:"):
                target = dec.split(":", 1)[1].strip()
                ok = named(target, hs, "phrase") or named(term, hs, kind)
                label = target          # families sharing one convention are one gap
            elif kind == "trigger":
                # the glossary is a pointer index; naming trigger.<name> anywhere in it covers it
                ok = ("trigger." + term.lower()) in md or named(term, hs, kind)
                label = term
            else:
                ok = named(term, hs, kind)
                label = term
            if dec.startswith("alias:"):
                groups.setdefault(label, []).append(term)
                if label in need:
                    continue
                term = label
            need.append(term)
            if ok:
                covered.append(term)
            elif kind == "phrase" and not dec:
                undecided.append(term)     # a phrase is a candidate until someone decides it
            else:
                missing.append(term)       # ids, triggers, abbrevs, and phrases decided "term"
        show = lambda x: f"{x} ({', '.join(groups[x])})" if x in groups else x
        out[kind] = {"need": need, "covered": covered, "missing": [show(x) for x in missing],
                     "undecided": undecided, "docs": cand[kind]}
    return out


def capped(items: list[str], n: int = MAX_LIST) -> str:
    head = "; ".join(items[:n])
    return head if len(items) <= n else \
        f"{head}; ... and {len(items) - n} more (all: glossary_coverage.py --candidates)"


def findings(cov: dict) -> list[dict]:
    label = {"id": "identifier families", "trigger": "recall triggers", "phrase": "coined phrases",
             "abbrev": "house abbreviations"}
    out = []
    for kind in KINDS:
        c = cov[kind]
        if c["missing"]:
            out.append({"key": f"PASS.GLOSSARY:coverage:{kind}", "severity": "REVIEW",
                        "text": f"{len(c['missing'])} of {len(c['need'])} {label[kind]} used by the house have no "
                                f"glossary entry: " + capped(c["missing"])})
        if c["undecided"]:
            out.append({"key": f"PASS.GLOSSARY:coverage:{kind}:undecided", "severity": "REVIEW",
                        "text": f"{len(c['undecided'])} recurring {label[kind]} not yet decided in "
                                f"{REGISTER.as_posix()} (term / alias:X / not-a-term): " + capped(c["undecided"])})
    return out


def summary(cov: dict) -> str:
    parts = []
    for kind in KINDS:
        c = cov[kind]
        parts.append(f"{kind} {len(c['covered'])}/{len(c['need'])}")
    return "coverage " + ", ".join(parts)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--candidates", action="store_true")
    ap.add_argument("--min-docs", type=int, default=MIN_DOCS)
    a = ap.parse_args(argv)
    root = a.root.resolve()
    cov = coverage(root, a.min_docs)
    if a.candidates:
        reg = read_register(root)
        for kind in KINDS:
            for term, n in sorted(cov[kind]["docs"].items(), key=lambda x: (-x[1], x[0])):
                r = reg.get((kind, term.lower()))
                print(f"{kind}\t{n}\t{term}\t{r['DECISION'] if r else ''}")
        return 0
    f = findings(cov)
    print(f"glossary-coverage: {'REVIEW' if f else 'OK'} -- {summary(cov)}")
    for x in f:
        print(f"    [{x['severity']}] {x['text']}")
    return 3 if f else 0


if __name__ == "__main__":
    raise SystemExit(main())
