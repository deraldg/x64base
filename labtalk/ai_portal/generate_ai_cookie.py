#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: ai_portal
# layer: tool
# owns: the AI context cookie: SYSAICOOKIE fact table, per-AI cookies, memory-off checklist
# project: project.x64base.runtime
# lane: AIF-057
# owner: member.derald
# status: candidate
# entry: python labtalk/ai_portal/generate_ai_cookie.py check
# invoked_by: manual
"""generate_ai_cookie.py -- owner-side context cookies for outside web AIs.

A context cookie is a short text the owner pastes (or attaches) at the start of
a chat with an outside web AI whose own memory is turned off. The AI learns
what is in the cookie, for that chat only; nothing about the owner is stored on
the vendor's side by design (Frontal_Mem: memory is human-side, the model is
stateless). Doc and rulings K-a..K-l: docs/maintenance/AI_CONTEXT_COOKIE_V1.md.

Sources (the reviewable truth, like tools/passes/passes.csv):
  labtalk/ai_portal/ai_cookie/facts.csv   public rows, committed
  <owner dir>/owner_facts.csv             owner rows, never committed (optional)
The x64 table SYSAICOOKIE is rebuilt from them through the engine (CREATE X64 +
IMPORT, the same Store as the pass runner) in the owner dir, and every cookie
is rendered from the table, read back with SQLSEL. Rendered cookies and their
manifest live in <owner dir>/cookies/.

Owner dir: --owner-dir, else X64BASE_AI_COOKIE_DIR, else
%LOCALAPPDATA%\\x64base\\ai_cookie (Windows) or ~/.local/share/x64base/ai_cookie.

    python labtalk/ai_portal/generate_ai_cookie.py lint
    python labtalk/ai_portal/generate_ai_cookie.py seed
    python labtalk/ai_portal/generate_ai_cookie.py render --member member.ai.copilot.microsoft --tier pocket
    python labtalk/ai_portal/generate_ai_cookie.py render --all --write
    python labtalk/ai_portal/generate_ai_cookie.py check      # exit 3 when the table or a cookie is stale
    python labtalk/ai_portal/generate_ai_cookie.py checklist --member member.ai.copilot.microsoft

Every row is refused if it carries an e-mail address, a secret word, a long
token, a user-profile path, a phone number or non-ASCII text, owner rows too:
owner rows still go to an AI when --include-owner is given.

Exit codes: 0 ok, 2 bad input or engine failure, 3 stale (check) or over budget.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import hashlib
import importlib.util
import json
import os
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
FACTS_CSV = HERE / "ai_cookie" / "facts.csv"
TABLE = "SYSAICOOKIE"


def _load(name: str, path: Path):
    """Reuse our own modules (dogfood): the pass runner's Store, the bootstrap's members."""
    if name in sys.modules:
        return sys.modules[name]
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


rp = _load("run_passes_store", ROOT / "tools" / "passes" / "run_passes.py")
hb = _load("hosted_bootstrap", HERE / "generate_hosted_bootstrap.py")

# (field, type, width): C widths are enforced before IMPORT (it truncates silently).
SPEC = [("FACT_ID", "C", 24), ("KIND", "C", 6), ("TOPIC", "C", 16), ("PRIORITY", "N", 3),
        ("SENSITIVITY", "C", 6), ("AUDIENCE", "C", 40), ("TIERS", "C", 16), ("TEXT", "C", 250),
        ("SOURCE", "C", 120), ("AS_OF", "C", 10)]
COLS = [f for f, _, _ in SPEC]

KINDS = {"fact", "howto"}               # howto rows are for the owner, never sent to an AI
SENSITIVITIES = {"public", "owner"}
TIER_BUDGET = {"pocket": 3500, "standard": 12000}   # characters (ruling K-e)
TOPIC_ORDER = ["identity", "truth", "role", "rules", "now"]
TOPIC_HEAD = {"identity": "What it is", "truth": "Where the truth is", "role": "Your part",
              "rules": "House rules", "now": "Working on now"}
MEMBERS = {key: who for key, who, _org in hb.HOSTED}
BOOTSTRAP_URL = hb.RAW + hb.OUT
QUEUE_ITEMS = {"pocket": 3, "standard": 6}
QUEUE_TITLE = {"pocket": 90, "standard": 160}

REFUSE = [
    ("an e-mail address", re.compile(r"[A-Za-z0-9._%+-]+@[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,}")),
    ("a secret word", re.compile(r"(?i)\b(password|passwd|secret|api[ _-]?key|bearer|token\s*[:=])")),
    ("a long token", re.compile(r"(?<![/\w.-])[A-Za-z0-9_+=-]{32,}")),
    ("a user-profile path", re.compile(r"(?i)([a-z]:\\users\\|/home/\w|/users/\w|%localappdata%|%userprofile%)")),
    ("a phone number", re.compile(r"(?<!\d)(\+?1[ .-]?)?\(?\d{3}\)?[ .-]\d{3}[ .-]\d{4}(?!\d)")),
]


# --------------------------------------------------------------------------- sources
def owner_dir(arg: str | None) -> Path:
    if arg:
        return Path(arg)
    env = os.environ.get("X64BASE_AI_COOKIE_DIR")
    if env:
        return Path(env)
    if os.name == "nt" and os.environ.get("LOCALAPPDATA"):
        return Path(os.environ["LOCALAPPDATA"]) / "x64base" / "ai_cookie"
    base = os.environ.get("XDG_DATA_HOME") or str(Path.home() / ".local" / "share")
    return Path(base) / "x64base" / "ai_cookie"


def read_csv(path: Path) -> list[dict]:
    with path.open(encoding="utf-8", newline="") as fh:
        r = csv.DictReader(fh)
        if r.fieldnames != COLS:
            raise ValueError(f"{path.name}: header {r.fieldnames} != {COLS}")
        return [{k: (v or "").strip() for k, v in row.items()} for row in r]


def refusal(text: str) -> str:
    """The reason a value may not go into a cookie, or ''."""
    try:
        text.encode("ascii")
    except UnicodeEncodeError:
        return "non-ASCII text"
    for why, rx in REFUSE:
        if rx.search(text):
            return why
    return ""


def lint(rows: list[dict], where: str, owner: bool) -> list[str]:
    errs, seen = [], set()
    for i, r in enumerate(rows, 2):
        tag = f"{where}:{i} {r.get('FACT_ID') or '?'}"
        fid = r["FACT_ID"]
        if not re.fullmatch(r"[A-Z][A-Z0-9-]{1,23}", fid):
            errs.append(f"{tag}: FACT_ID must be A-Z, 0-9 and dashes")
        if fid in seen:
            errs.append(f"{tag}: duplicate FACT_ID")
        seen.add(fid)
        if r["KIND"] not in KINDS:
            errs.append(f"{tag}: KIND {r['KIND']!r} not in {sorted(KINDS)}")
        if r["SENSITIVITY"] not in SENSITIVITIES:
            errs.append(f"{tag}: SENSITIVITY {r['SENSITIVITY']!r}")
        if owner and r["SENSITIVITY"] != "owner":
            errs.append(f"{tag}: rows in the owner file must be SENSITIVITY owner")
        if not owner and r["SENSITIVITY"] != "public":
            errs.append(f"{tag}: the committed facts.csv holds public rows only (ruling K-d)")
        if r["AUDIENCE"] != "all" and r["AUDIENCE"] not in MEMBERS:
            errs.append(f"{tag}: AUDIENCE {r['AUDIENCE']!r} is not 'all' or a hosted member key")
        if not re.fullmatch(r"\d{1,3}", r["PRIORITY"]):
            errs.append(f"{tag}: PRIORITY must be 1..999")
        tiers = [t for t in r["TIERS"].split(",") if t]
        if r["KIND"] == "fact" and (not tiers or any(t not in TIER_BUDGET for t in tiers)):
            errs.append(f"{tag}: TIERS must list pocket and/or standard")
        if r["KIND"] == "fact" and r["TOPIC"] not in TOPIC_ORDER:
            errs.append(f"{tag}: TOPIC {r['TOPIC']!r} not in {TOPIC_ORDER}")
        if not r["SOURCE"]:
            errs.append(f"{tag}: SOURCE is required (every fact needs a checkable anchor)")
        if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", r["AS_OF"]):
            errs.append(f"{tag}: AS_OF must be YYYY-MM-DD")
        if " | " in r["TEXT"]:
            errs.append(f"{tag}: TEXT may not contain ' | ' (SQLSEL column separator)")
        for f, t, w in SPEC:
            if t == "C" and len(r[f]) > w:
                errs.append(f"{tag}: {f} is {len(r[f])} chars, field is C({w})")
        for f in ("TEXT", "SOURCE"):
            why = refusal(r[f])
            if why:
                errs.append(f"{tag}: {f} carries {why}; refused (ruling K-c)")
    return errs


def load_sources(odir: Path) -> list[dict]:
    rows = read_csv(FACTS_CSV)
    errs = lint(rows, "facts.csv", owner=False)
    own = odir / "owner_facts.csv"
    if own.is_file():
        orows = read_csv(own)
        errs += lint(orows, "owner_facts.csv", owner=True)
        clash = {r["FACT_ID"] for r in rows} & {r["FACT_ID"] for r in orows}
        errs += [f"owner_facts.csv: FACT_ID {c} is also in facts.csv" for c in sorted(clash)]
        rows += orows
    if errs:
        raise ValueError("\n".join(errs))
    return rows


# --------------------------------------------------------------------------- engine
def store(odir: Path, exe: str) -> "rp.Store":
    e = Path(exe)
    s = rp.Store(ROOT, e if e.is_absolute() else ROOT / e)
    s.dir, s.work = odir, odir / "_work"          # owner side, outside the tree (ruling K-d)
    return s


def norm(rows: list[dict]) -> list[dict]:
    out = [{c: str(r.get(c, "")).strip() for c in COLS} for r in rows]
    for r in out:
        r["PRIORITY"] = str(int(float(r["PRIORITY"] or 0)))
    return out                      # record order = source order: facts.csv, then owner rows


def seed(odir: Path, exe: str) -> int:
    rows = load_sources(odir)
    s = store(odir, exe)
    s.rebuild(TABLE, SPEC, rows)
    back = norm(s.read(TABLE, SPEC))
    if back != norm(rows):
        print(f"cookie: FAIL -- {TABLE} does not read back equal to its sources")
        return 2
    n_owner = sum(r["SENSITIVITY"] == "owner" for r in rows)
    print(f"cookie: {TABLE} seeded, {len(rows)} rows ({n_owner} owner) in {odir}")
    return 0


def table_rows(odir: Path, exe: str) -> list[dict]:
    if not (odir / f"{TABLE}.dbf").is_file():
        raise FileNotFoundError(f"{TABLE} not built in {odir}; run: seed")
    return norm(store(odir, exe).read(TABLE, SPEC))


# --------------------------------------------------------------------------- render
def queue_facts(tier: str) -> list[dict]:
    """'Working on now' from the dev queue (coordination/DEV_QUEUE.csv, items DOING)."""
    path = ROOT / "coordination" / "DEV_QUEUE.csv"
    if not path.is_file():
        return []
    dq = _load("dev_queue_reader", ROOT / "tools" / "git" / "dev_queue.py")
    rank = {"P1": 1, "P2": 2, "P3": 3}
    doing = [i for i in dq.read_items(path) if i.status == "doing"]
    doing.sort(key=lambda i: (rank.get(i.priority, 9), i.item))
    out = []
    for n, i in enumerate(doing[:QUEUE_ITEMS[tier]]):
        title = re.sub(r"\s+", " ", i.title)
        if len(title) > QUEUE_TITLE[tier]:
            title = title[:QUEUE_TITLE[tier] - 3].rstrip() + "..."
        if refusal(title):
            continue
        out.append({"FACT_ID": f"Q-{i.item}", "KIND": "fact", "TOPIC": "now", "PRIORITY": str(50 + n),
                    "SENSITIVITY": "public", "AUDIENCE": "all", "TIERS": tier,
                    "TEXT": f"{i.item}: {title}", "SOURCE": "coordination/DEV_QUEUE.csv", "AS_OF": ""})
    return out


def pick(rows: list[dict], member: str, tier: str, include_owner: bool) -> list[dict]:
    return [r for r in rows if r["KIND"] == "fact"
            and r["AUDIENCE"] in ("all", member)
            and tier in r["TIERS"].split(",")
            and (r["SENSITIVITY"] == "public" or include_owner)]


def compose(facts: list[dict], member: str, tier: str) -> str:
    body = []
    for topic in TOPIC_ORDER:
        part = [f for f in facts if f["TOPIC"] == topic]        # source order within a topic
        if part:
            body.append(f"{TOPIC_HEAD[topic]}:")
            body += [f"- {f['TEXT']}" for f in part]
            body.append("")
    body.append(f"If you can fetch URLs, the full onboarding is {BOOTSTRAP_URL}")
    text = "\n".join(body) + "\n"
    sha = hashlib.sha256(f"{member}\n{tier}\n{text}".encode("ascii")).hexdigest()
    short = member.split(".")[2] if member.count(".") >= 2 else member
    cid = f"ck-{short}-{tier[0]}-{sha[:8]}"
    as_of = max((f["AS_OF"] for f in facts if f["AS_OF"]), default="")
    head = (f"x64base context cookie {cid}, for {member} ({MEMBERS[member]}), facts as of {as_of}.\n"
            "Use it for this chat only. Please do not save it to memory or to a profile.\n\n")
    return head + text, cid


def render(rows: list[dict], member: str, tier: str, include_owner: bool,
           with_queue: bool = True) -> tuple[str, str, list[str]]:
    """(text, cookie id, dropped fact ids). Drops the least important facts to fit the budget."""
    if member not in MEMBERS:
        raise ValueError(f"unknown member {member}; hosted members: {', '.join(MEMBERS)}")
    facts = pick(rows, member, tier, include_owner) + (queue_facts(tier) if with_queue else [])
    dropped = []
    while True:
        text, cid = compose(facts, member, tier)
        if len(text) <= TIER_BUDGET[tier]:
            return text, cid, dropped
        worst = max(facts, key=lambda f: (int(f["PRIORITY"]), f["FACT_ID"]), default=None)
        if worst is None or int(worst["PRIORITY"]) <= 1:
            raise OverflowError(f"{member} {tier}: priority-1 facts alone are {len(text)} chars, "
                                f"budget {TIER_BUDGET[tier]}")
        facts.remove(worst)
        dropped.append(worst["FACT_ID"])


def cookie_name(member: str, tier: str, include_owner: bool) -> str:
    return f"{member}.{tier}{'.owner' if include_owner else ''}.txt"


def write_all(odir: Path, rows: list[dict], members: list[str], tiers: list[str],
              include_owner: bool) -> int:
    out = odir / "cookies"
    out.mkdir(parents=True, exist_ok=True)
    mpath = out / "manifest.json"
    manifest = json.loads(mpath.read_text(encoding="utf-8")) if mpath.is_file() else {}
    for m in members:
        for t in tiers:
            text, cid, dropped = render(rows, m, t, include_owner)
            name = cookie_name(m, t, include_owner)
            (out / name).write_text(text, encoding="ascii", newline="\n")
            manifest[name] = {"member": m, "tier": t, "include_owner": include_owner, "id": cid,
                              "chars": len(text), "dropped": dropped,
                              "written": dt.datetime.now().isoformat(timespec="seconds")}
            note = f", dropped {', '.join(dropped)}" if dropped else ""
            print(f"wrote {name}: {cid}, {len(text)} of {TIER_BUDGET[t]} chars{note}")
    mpath.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return 0


def check(odir: Path, exe: str) -> int:
    stale = []
    src = norm(load_sources(odir))
    try:
        rows = table_rows(odir, exe)
    except FileNotFoundError as e:
        print(f"STALE: {e}")
        return 3
    if rows != src:
        stale.append(f"{TABLE} differs from facts.csv/owner_facts.csv (run: seed)")
    out = odir / "cookies"
    mpath = out / "manifest.json"
    manifest = json.loads(mpath.read_text(encoding="utf-8")) if mpath.is_file() else {}
    for name, m in sorted(manifest.items()):
        path = out / name
        text, _cid, _ = render(rows, m["member"], m["tier"], m["include_owner"])
        cur = path.read_text(encoding="ascii") if path.is_file() else ""
        if cur != text:
            stale.append(f"cookies/{name} (was {m['id']}; run: render --all --write)")
    for s in stale:
        print(f"STALE: {s}")
    if not stale:
        print(f"OK: {TABLE} matches its sources; {len(manifest)} cookie(s) current")
    return 3 if stale else 0


def checklist(rows: list[dict], member: str) -> int:
    how = sorted((r for r in rows if r["KIND"] == "howto" and r["AUDIENCE"] in ("all", member)),
                 key=lambda r: (int(r["PRIORITY"]), r["FACT_ID"]))
    print(f"Before you paste a cookie into {MEMBERS[member]}:")
    for r in how:
        print(f"- {r['TEXT']}\n  (source {r['SOURCE']}, checked {r['AS_OF']}; menus move, check the screen)")
    return 0


# --------------------------------------------------------------------------- main
def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--owner-dir", help="owner-side folder for SYSAICOOKIE, owner_facts.csv and cookies/")
    ap.add_argument("--exe", default="dottalkpp/bin/dottalkpp.exe" if os.name == "nt" else "dottalkpp/bin/dottalkpp",
                    help="engine, relative to the repo root or absolute")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("lint", help="check the sources only (no engine)")
    sub.add_parser("seed", help=f"rebuild {TABLE} from the sources")
    r = sub.add_parser("render", help="print or write cookies from the table")
    g = r.add_mutually_exclusive_group(required=True)
    g.add_argument("--member", choices=sorted(MEMBERS))
    g.add_argument("--all", action="store_true")
    r.add_argument("--tier", choices=["pocket", "standard", "both"], default="pocket")
    r.add_argument("--include-owner", action="store_true", help="add the owner rows (never committed)")
    r.add_argument("--write", action="store_true", help="write to <owner dir>/cookies/ (default: print)")
    sub.add_parser("check", help="exit 3 when the table or a written cookie is stale")
    c = sub.add_parser("checklist", help="how to turn off this AI's own memory")
    c.add_argument("--member", required=True, choices=sorted(MEMBERS))
    a = ap.parse_args(argv)
    odir = owner_dir(a.owner_dir)
    try:
        if a.cmd == "lint":
            n = len(load_sources(odir))
            print(f"OK: {n} rows pass lint")
            return 0
        if a.cmd == "seed":
            return seed(odir, a.exe)
        if a.cmd == "check":
            return check(odir, a.exe)
        rows = table_rows(odir, a.exe)
        if a.cmd == "checklist":
            return checklist(rows, a.member)
        members = sorted(MEMBERS) if a.all else [a.member]
        tiers = ["pocket", "standard"] if a.tier == "both" else [a.tier]
        if a.write or a.all:
            return write_all(odir, rows, members, tiers, a.include_owner)
        text, cid, dropped = render(rows, members[0], tiers[0], a.include_owner)
        sys.stdout.write(text)
        print(f"[{cid}: {len(text)} of {TIER_BUDGET[tiers[0]]} chars"
              + (f"; dropped {', '.join(dropped)}" if dropped else "") + "]", file=sys.stderr)
        return 0
    except OverflowError as e:
        print(f"OVER BUDGET: {e}", file=sys.stderr)
        return 3
    except (ValueError, OSError) as e:
        print(f"cookie: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
