#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: messaging
# layer: generator
# owns: the message inventory and the message-store drift check
# project: project.x64base.runtime
# lane: AIF-060
# owner: member.derald
# status: candidate
# entry: python tools/fullstack_docs/message_inventory.py drift --source-root .
# invoked_by: tools/reports/build_contract_inventory_report.py, tools/reports/build_contract_change_audit.py
"""message_inventory.py -- runtime messages, inventoried and checked for drift.

WHY THIS FILE EXISTS
    Measured 2026-12-09: the messaging lane went dormant on 2026-06-25 and
    nothing checked it afterwards. The compiled registry kept growing (1,332
    MessageIds) while the active DBF catalog the engine loads stayed at 1,006
    messages, last written 2026-09-23. 326 messages never reached the store,
    and no gate, report or audit said so. This is that check.

    It is built the way tools/fullstack_docs/contract_inventory.py is built,
    on purpose, so the two read alike and feed the same reports:
      - the census is `git ls-files`, never a filesystem walk;
      - the window is `git log --since`, never file mtime;
      - the output is deterministic JSON (sorted keys, one provenance block).

SOURCE OF TRUTH
    The compiled registry is the master:
        src/help/helpdata_messages.hpp   enum class MessageId
        src/help/helpdata_messages.cpp   all_messages() and all_message_texts()
    The store is derived from it:
        dottalkpp/data/messaging/SYSTEM_MESSAGES.dbf
        dottalkpp/data/messaging/SYSTEM_MESSAGE_TEXT.dbf  (TXTHASH = sha256 of text)
    Drift is anything the store has that the registry does not, or the reverse,
    or a text whose hash no longer matches.

MODES
  inventory   Per tracked source file: MessageIds used and hard-coded output
              literals (the "not yet marked" text). With --since, only files
              committed in the window. Read-only.

  drift       Registry against store, per locale: missing messages, missing
              texts, stale text hashes, store rows with no registry entry,
              registry ids nothing references, and placeholder mismatches
              between a locale and en-US. Exit 2 on drift unless --report-only.

  drafts      Draft translations (PASS.MSG.SERVICE, owner ruling P-h
              2026-12-10: a draft ships marked draft and the engine shows
              English until the owner accepts it). Reads only the registry
              and docs/messaging/drafts/message_text_drafts.csv, so it runs
              without the message store. Exit 2 if a draft row is invalid:
              unknown id, locale not in the registry, already translated in
              the registry, duplicate, placeholders that differ from en-US,
              or an en-US text that changed since the draft was written.

EXEMPT SURFACES (owner rulings, not oversights)
    bindings/odbc/  ODBC driver diagnostics stay English, keyed by SQLSTATE.
                    Ruled by Derald 2026-12-09 (PT). Reported, never counted.

THE LITERAL COUNT IS A HEURISTIC
    "Hard-coded output literal" means a string literal of 4+ characters
    streamed to cout/cerr/out()/os/err or passed to a `throw X("...")`.
    It misses text built without those shapes and counts some internal
    strings. It is a ratchet signal (did this file get worse?), not a census.

Read-only. Runs read-only git (ls-files, log); takes no lock; writes only the
files named by --out-*.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import dbfread  # noqa: E402  the one shared x64/DBF reader

REGISTRY_HPP = "src/help/helpdata_messages.hpp"
REGISTRY_CPP = "src/help/helpdata_messages.cpp"
STORE_DIR = "dottalkpp/data/messaging"
DRAFTS_CSV = "docs/messaging/drafts/message_text_drafts.csv"
DRAFT_STATUSES = {"draft"}
SOURCE_EXT = {".cpp", ".hpp", ".c", ".h", ".cc", ".hh"}
# Not user-facing: test drivers and dev tools print to a log or a developer.
NOT_USER_FACING = ("src/tests/", "tests/", "tools/")
SYMBOL_LIT_RE = re.compile(r'"([A-Z][A-Z0-9_]{5,})"')
EXEMPT = {
    "bindings/odbc/": "ODBC diagnostics stay English, keyed by SQLSTATE "
                      "(owner ruling 2026-12-09)",
}
PLACEHOLDER_RE = re.compile(r"\{([A-Za-z_][A-Za-z0-9_]*)\}")
LITERAL_OUT_RE = re.compile(
    r'(?:std::cout|std::cerr|\bout\(\)|\bout\b|\bos\b|\berr\b)\s*<<\s*"((?:[^"\\\n]|\\.){4,})"')
LITERAL_THROW_RE = re.compile(
    r'throw\s+[\w:]+\s*\(\s*(?:std::string\s*\(\s*)?"((?:[^"\\\n]|\\.){4,})"')
MESSAGEID_RE = re.compile(r"MessageId::(\w+)")


# --------------------------------------------------------------------------- #
# git
# --------------------------------------------------------------------------- #
def git(root: Path, *args: str) -> str:
    r = subprocess.run(["git", "--no-optional-locks", "-C", str(root), *args],
                       capture_output=True, text=True, errors="replace")
    if r.returncode != 0:
        raise SystemExit(f"git {' '.join(args)} failed:\n{r.stderr.strip()}")
    return r.stdout


def tracked_sources(root: Path) -> list[str]:
    return sorted(f for f in git(root, "ls-files").splitlines()
                  if Path(f).suffix.lower() in SOURCE_EXT)


def changed_since(root: Path, since: str) -> dict[str, dict]:
    raw = git(root, "log", f"--since={since}", "--date=short",
              "--pretty=format:%x01%ad%x02%s", "--name-only")
    out: dict[str, dict] = {}
    cur = None
    for line in raw.splitlines():
        if line.startswith("\x01"):
            cur = tuple(line[1:].split("\x02", 1))
            continue
        p = line.strip()
        if p and cur:
            e = out.setdefault(p, {"commits": 0, "last_date": cur[0],
                                   "last_subject": cur[1]})
            e["commits"] += 1
    return out


def head_commit(root: Path) -> dict:
    h, date, subject = git(root, "log", "-1", "--date=iso-strict",
                           "--pretty=format:%H%x02%ad%x02%s").strip().split("\x02", 2)
    return {"sha": h, "date": date, "subject": subject}


# --------------------------------------------------------------------------- #
# C++ initializer reader
# --------------------------------------------------------------------------- #
_ESC = {"n": "\n", "t": "\t", "r": "\r", "\\": "\\", '"': '"', "'": "'",
        "0": "\0", "a": "\a", "b": "\b", "f": "\f", "v": "\v", "?": "?"}


def _decode(body: str) -> str:
    out, i = [], 0
    while i < len(body):
        c = body[i]
        if c != "\\":
            out.append(c)
            i += 1
            continue
        n = body[i + 1]
        if n == "x":
            m = re.match(r"[0-9A-Fa-f]+", body[i + 2:])
            out.append(chr(int(m.group(0), 16)))
            i += 2 + len(m.group(0))
        else:
            out.append(_ESC.get(n, n))
            i += 2
    return "".join(out)


def _entries(seg: str):
    """Yield (fields, conditional) for each `{ MessageId::X, ... }` entry.

    A field is either a bare token (identifier) or one string made by joining
    adjacent literals, as the compiler does. Lines starting with '#' inside an
    entry are preprocessor conditionals: every branch is kept and the entry is
    flagged, because the text the binary carries depends on the build.
    """
    for m in re.finditer(r"\{\s*MessageId::", seg):
        i, depth = m.start() + 1, 1
        fields, cur_str, cur_tok, cond = [], None, "", False
        while i < len(seg) and depth:
            c = seg[i]
            if c == '"':
                j = i + 1
                while seg[j] != '"':
                    j += 2 if seg[j] == "\\" else 1
                cur_str = (cur_str or "") + _decode(seg[i + 1:j])
                i = j + 1
                continue
            if c == "'":
                j = i + 1
                while seg[j] != "'":
                    j += 2 if seg[j] == "\\" else 1
                i = j + 1
                continue
            if seg.startswith("//", i):
                i = seg.index("\n", i)
                continue
            if seg.startswith("/*", i):
                i = seg.index("*/", i) + 2
                continue
            if c == "#" and seg.rfind("\n", 0, i) >= seg.rfind("\n", 0, i) and \
                    seg[seg.rfind("\n", 0, i) + 1:i].strip() == "":
                cond = True
                i = seg.index("\n", i)
                continue
            if c in "{(":
                depth += 1
            elif c in "})":
                depth -= 1
            if c == "," and depth == 1 or depth == 0:
                if cur_str is not None:
                    fields.append(("str", cur_str))
                elif cur_tok.strip():
                    fields.append(("tok", cur_tok.strip()))
                cur_str, cur_tok = None, ""
            elif cur_str is None and not c.isspace() or cur_tok:
                cur_tok += c
            i += 1
        yield fields, cond


def read_registry(root: Path) -> dict:
    hpp = (root / REGISTRY_HPP).read_text(encoding="utf-8", errors="replace")
    cpp = (root / REGISTRY_CPP).read_text(encoding="utf-8", errors="replace")
    # The standalone SQL engine also consumes these canonical English definitions.
    sqlsel_include = '#include "sqlsel_message_defs.inc"'
    if sqlsel_include in cpp:
        defaults = (root / REGISTRY_CPP).with_name("sqlsel_message_defs.inc")
        cpp = cpp.replace(sqlsel_include, defaults.read_text(encoding="utf-8"))
    body = re.search(r"enum class MessageId\s*\{(.*?)\};", hpp, re.S).group(1)
    body = re.sub(r"//[^\n]*|/\*.*?\*/", "", body, flags=re.S)
    enum_ids = [x.strip() for x in body.split(",") if x.strip()]

    a = cpp.index("all_messages()")
    b = cpp.index("all_message_texts()", a)
    # The initializer closes with "};" at four-space indent. A bare "};" search
    # is wrong: message text such as "{limit}; it" contains it.
    end = cpp.index("\n    };", cpp.index("texts = {", b))
    defs: dict[str, dict] = {}
    for fields, cond in _entries(cpp[a:b]):
        eid = fields[0][1].split("::")[-1]
        strs = [v for k, v in fields[1:] if k == "str"]
        if len(strs) < 5:
            continue
        defs[eid] = {"symbol": strs[0], "facility": strs[1], "category": strs[2],
                     "severity": strs[3], "text": strs[4], "conditional": cond}
    texts: dict[tuple[str, str], dict] = {}
    for fields, cond in _entries(cpp[b:end]):
        eid = fields[0][1].split("::")[-1]
        strs = [v for k, v in fields[1:] if k == "str"]
        if len(strs) < 2:
            continue
        texts[(eid, strs[0])] = {"text": strs[1], "conditional": cond}
    return {"enum": enum_ids, "defs": defs, "texts": texts}


# --------------------------------------------------------------------------- #
# store
# --------------------------------------------------------------------------- #
class StoreMissing(FileNotFoundError):
    """The message store is not in this tree, nor in the main checkout."""


def find_store(root: Path) -> Path | None:
    """The message store folder this tree should be measured against.

    The store's .dbf files are local, untracked state: a fresh lane worktree
    has none (measured 2026-12-10, a pre-commit traceback in a new worktree).
    So: this tree's store if present; else the store of the main checkout that
    owns this worktree (git --git-common-dir); else None. Never a guess.
    """
    own = root / STORE_DIR
    if (own / "SYSTEM_MESSAGES.dbf").is_file():
        return own
    try:
        r = subprocess.run(["git", "--no-optional-locks", "-C", str(root), "rev-parse",
                            "--path-format=absolute", "--git-common-dir"],
                           capture_output=True, text=True, timeout=30)
        main = Path(r.stdout.strip()).parent if r.returncode == 0 and r.stdout.strip() else None
    except (OSError, subprocess.SubprocessError):
        main = None
    if main and (main / STORE_DIR / "SYSTEM_MESSAGES.dbf").is_file():
        return main / STORE_DIR
    return None


def read_store(root: Path) -> dict:
    d = find_store(root)
    if d is None:
        raise StoreMissing(f"no message store at {root / STORE_DIR} or in the main checkout")
    msgs = dbfread.read(d / "SYSTEM_MESSAGES.dbf").rows
    texts = dbfread.read(d / "SYSTEM_MESSAGE_TEXT.dbf").rows
    return {"messages": {r["ENUMNAME"]: r for r in msgs},
            "texts": {(r["ENUMNAME"], r["LOCALE"]): r for r in texts}}


def sha(s: str) -> str:
    return hashlib.sha256(s.encode("utf-8")).hexdigest()


# --------------------------------------------------------------------------- #
# source scan
# --------------------------------------------------------------------------- #
def scan_file(text: str) -> dict:
    t = re.sub(r"//[^\n]*", "", text)
    lit = LITERAL_OUT_RE.findall(t) + LITERAL_THROW_RE.findall(t)
    ids = MESSAGEID_RE.findall(t)
    return {"literals": len(lit), "message_ids": sorted(set(ids)),
            "message_refs": len(ids)}


def exempt_reason(path: str) -> str | None:
    for prefix, why in EXEMPT.items():
        if path.startswith(prefix):
            return why
    return None


def inventory(root: Path, since: str | None) -> dict:
    census = tracked_sources(root)
    window = changed_since(root, since) if since else None
    files = [f for f in census if window is None or f in window]
    rows, used = [], set()
    for f in census:
        if not f.startswith("src/help/helpdata_messages"):
            p = root / f
            if p.exists():
                txt = p.read_text(encoding="utf-8", errors="replace")
                used |= set(MESSAGEID_RE.findall(txt))
                # Some callers look a message up by its SYMBOL string
                # (SET MESSAGE EMIT, MSGMGR seeds), not by enum.
                used |= {"sym:" + x for x in SYMBOL_LIT_RE.findall(txt)}
    for f in files:
        if f.startswith(NOT_USER_FACING):
            continue
        p = root / f
        if not p.exists():
            continue
        s = scan_file(p.read_text(encoding="utf-8", errors="replace"))
        if not s["literals"] and not s["message_refs"]:
            continue
        row = {"path": f, **s, "exempt": exempt_reason(f)}
        if window:
            row.update(window[f])
        rows.append(row)
    counted = [r for r in rows if not r["exempt"]]
    return {
        "since": since,
        "files": rows,
        "totals": {
            "files": len(counted),
            "literals": sum(r["literals"] for r in counted),
            "message_refs": sum(r["message_refs"] for r in counted),
            "files_literals_no_catalog": sum(
                1 for r in counted if r["literals"] and not r["message_refs"]),
            "exempt_files": len(rows) - len(counted),
        },
        "_used_ids": used,
    }


# --------------------------------------------------------------------------- #
# drift
# --------------------------------------------------------------------------- #
def drift(root: Path, used: set[str]) -> dict:
    reg, store = read_registry(root), read_store(root)
    store_dir = find_store(root)
    enum = reg["enum"]
    locales = sorted({loc for _e, loc in reg["texts"]} |
                     {loc for _e, loc in store["texts"]})
    missing_msg = sorted(e for e in enum if e not in store["messages"])
    extra_msg = sorted(e for e in store["messages"] if e not in set(enum))
    per_locale, stale, ph, unhashed = {}, [], [], []
    drafted = check_drafts(reg, read_drafts(root))["per_locale"]
    for loc in locales:
        reg_ids = {e for (e, l) in reg["texts"] if l == loc}
        st_ids = {e for (e, l) in store["texts"] if l == loc}
        per_locale[loc] = {
            "registry": len(reg_ids), "store": len(st_ids),
            "missing_in_store": sorted(reg_ids - st_ids),
            "store_only": sorted(st_ids - reg_ids),
            "untranslated": len(enum) - len(reg_ids) if loc != "en-US" else 0,
            "drafted": drafted.get(loc, 0),
        }
    for (e, loc), t in sorted(reg["texts"].items()):
        row = store["texts"].get((e, loc))
        if row and not row.get("TXTHASH"):
            unhashed.append({"id": e, "locale": loc})
        if row and row.get("TXTHASH") and not t["conditional"] \
                and row["TXTHASH"].lower() != sha(t["text"]):
            stale.append({"id": e, "locale": loc})
        if loc != "en-US":
            base = reg["texts"].get((e, "en-US"))
            if base and set(PLACEHOLDER_RE.findall(base["text"])) != \
                    set(PLACEHOLDER_RE.findall(t["text"])):
                ph.append({"id": e, "locale": loc})
    sym = {e: reg["defs"].get(e, {}).get("symbol", "") for e in enum}
    unreferenced = sorted(e for e in enum
                          if e not in used and "sym:" + sym[e] not in used)
    return {
        "store_source": "this tree" if store_dir == root / STORE_DIR else "main checkout",
        "registry_messages": len(enum),
        "store_messages": len(store["messages"]),
        "missing_in_store": missing_msg,
        "store_only": extra_msg,
        "locales": per_locale,
        "stale_text_hash": stale,
        "placeholder_mismatch": ph,
        "unhashed_store_texts": unhashed,
        "unreferenced_ids": unreferenced,
        "exempt_surfaces": EXEMPT,
    }


# --------------------------------------------------------------------------- #
# draft translations (PASS.MSG.SERVICE; ruling P-h)
# --------------------------------------------------------------------------- #
def _unescape_draft(t: str) -> str:
    """The CSV keeps one row per line: a newline is written as \\n and a
    backslash as \\\\."""
    out, i = [], 0
    while i < len(t):
        if t[i] == "\\" and i + 1 < len(t):
            out.append("\n" if t[i + 1] == "n" else t[i + 1])
            i += 2
        else:
            out.append(t[i])
            i += 1
    return "".join(out)


def read_drafts(root: Path) -> list[dict]:
    """Rows of the draft file; [] when there is none. Never served at runtime."""
    import csv
    p = root / DRAFTS_CSV
    if not p.is_file():
        return []
    with p.open(encoding="utf-8", newline="") as f:
        return [{**r, "TEXT": _unescape_draft(r["TEXT"])} for r in csv.DictReader(f)]


def check_drafts(reg: dict, drafts: list[dict]) -> dict:
    """Validate draft rows against the registry; count them per locale."""
    enum = set(reg["enum"])
    reg_locales = {loc for _e, loc in reg["texts"]}
    problems: list[dict] = []
    seen: set[tuple[str, str]] = set()
    per_locale: dict[str, int] = {}

    def bad(r: dict, why: str) -> None:
        problems.append({"id": r.get("ENUMNAME", ""), "locale": r.get("LOCALE", ""),
                         "problem": why})

    for r in drafts:
        eid, loc = r.get("ENUMNAME", ""), r.get("LOCALE", "")
        key = (eid, loc)
        if eid not in enum:
            bad(r, "unknown MessageId")
            continue
        if loc == "en-US" or loc not in reg_locales:
            bad(r, "locale is not a registry translation locale")
            continue
        if r.get("STATUS", "") not in DRAFT_STATUSES:
            bad(r, f"status {r.get('STATUS', '')!r} is not one of {sorted(DRAFT_STATUSES)}")
        if key in seen:
            bad(r, "duplicate draft row")
            continue
        seen.add(key)
        if key in reg["texts"]:
            bad(r, "already translated in the registry; drop the draft row")
            continue
        base = reg["texts"].get((eid, "en-US"))
        if base is None:
            bad(r, "no en-US text to translate from")
            continue
        if r.get("EN_SHA256", "").lower() != sha(base["text"]):
            bad(r, "en-US text changed since this draft was written")
        if set(PLACEHOLDER_RE.findall(base["text"])) != \
                set(PLACEHOLDER_RE.findall(r["TEXT"])):
            bad(r, "placeholders differ from en-US")
        per_locale[loc] = per_locale.get(loc, 0) + 1
    return {"file": DRAFTS_CSV, "rows": len(drafts), "per_locale": per_locale,
            "problems": problems}


def drift_count(d: dict) -> int:
    return (len(d["missing_in_store"]) + len(d["store_only"]) +
            sum(len(v["missing_in_store"]) + len(v["store_only"])
                for v in d["locales"].values()) +
            len(d["stale_text_hash"]) + len(d["placeholder_mismatch"]))


def payload(root: Path, since: str | None, with_drift: bool) -> dict:
    inv = inventory(root, since)
    used = inv.pop("_used_ids")
    out = {"provenance": {"head": head_commit(root),
                          "tool": "tools/fullstack_docs/message_inventory.py"},
           "inventory": inv}
    if with_drift:
        out["drift"] = drift(root, used)
        out["drift"]["count"] = drift_count(out["drift"])
    return out


def write_json(path: str | None, data: dict) -> None:
    if path:
        Path(path).write_text(json.dumps(data, indent=1, sort_keys=True) + "\n",
                              encoding="utf-8")


def print_drift(d: dict, limit: int) -> None:
    print(f"MESSAGE DRIFT: {d['count']} item(s)" if d["count"] else
          "MESSAGE DRIFT: none")
    if d.get("store_source") == "main checkout":
        print("  (this tree has no message store; measured against the main checkout's store)")
    print(f"registry messages {d['registry_messages']}  store messages "
          f"{d['store_messages']}  drift items {d['count']}")
    print(f"  missing in store: {len(d['missing_in_store'])}  "
          f"store only: {len(d['store_only'])}")
    for loc, v in d["locales"].items():
        print(f"  {loc:6s} registry {v['registry']:5d}  store {v['store']:5d}  "
              f"missing in store {len(v['missing_in_store']):4d}  "
              f"store only {len(v['store_only']):3d}  untranslated {v['untranslated']}"
              f"  drafted {v.get('drafted', 0)}")
    print(f"  stale text hash: {len(d['stale_text_hash'])}  placeholder mismatch: "
          f"{len(d['placeholder_mismatch'])}  unhashed store texts: "
          f"{len(d['unhashed_store_texts'])}  unreferenced ids: "
          f"{len(d['unreferenced_ids'])}")
    for name in ("missing_in_store", "store_only", "unreferenced_ids"):
        if d[name]:
            print(f"  {name}: " + ", ".join(d[name][:limit]) +
                  (" ..." if len(d[name]) > limit else ""))
    for prefix, why in d["exempt_surfaces"].items():
        print(f"  exempt {prefix}: {why}")


def mode_inventory(a) -> int:
    p = payload(Path(a.source_root).resolve(), a.since, False)
    write_json(a.out_json, p)
    t = p["inventory"]["totals"]
    print(f"files {t['files']}  literals {t['literals']}  catalog refs "
          f"{t['message_refs']}  files with literals and no catalog use "
          f"{t['files_literals_no_catalog']}  exempt {t['exempt_files']}")
    return 0


def mode_drift(a) -> int:
    try:
        p = payload(Path(a.source_root).resolve(), a.since, True)
    except StoreMissing as e:
        print(f"MESSAGE DRIFT: NOT MEASURED -- {e}. Not a pass and not a fail; "
              "run from a checkout that has dottalkpp/data/messaging/*.dbf.")
        return 0
    write_json(a.out_json, p)
    print_drift(p["drift"], a.limit)
    return 2 if p["drift"]["count"] and not a.report_only else 0


def mode_drafts(a) -> int:
    root = Path(a.source_root).resolve()
    reg = read_registry(root)
    r = check_drafts(reg, read_drafts(root))
    write_json(a.out_json, {"provenance": {"head": head_commit(root),
                                           "tool": "tools/fullstack_docs/message_inventory.py"},
                            "drafts": r})
    locales = sorted(loc for _e, loc in reg["texts"] if loc != "en-US")
    print(f"MESSAGE DRAFTS: {r['rows']} row(s) in {r['file']}, "
          f"{len(r['problems'])} problem(s)")
    for loc in sorted(set(locales)):
        have = sum(1 for (_e, l) in reg["texts"] if l == loc)
        print(f"  {loc:6s} translated {have:5d}  drafted {r['per_locale'].get(loc, 0):5d}  "
              f"untranslated {len(reg['enum']) - have}")
    for p in r["problems"][:a.limit]:
        print(f"  PROBLEM {p['id']} [{p['locale']}]: {p['problem']}")
    return 2 if r["problems"] else 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="mode", required=True)
    for name, fn in (("inventory", mode_inventory), ("drift", mode_drift),
                     ("drafts", mode_drafts)):
        s = sub.add_parser(name)
        s.add_argument("--source-root", default=".")
        s.add_argument("--since", default=None,
                       help="git log --since expression, e.g. '7 days ago'")
        s.add_argument("--out-json")
        if name == "drift":
            s.add_argument("--report-only", action="store_true")
        if name in ("drift", "drafts"):
            s.add_argument("--limit", type=int, default=20)
        s.set_defaults(fn=fn)
    a = ap.parse_args(argv)
    return a.fn(a)


if __name__ == "__main__":
    raise SystemExit(main())
