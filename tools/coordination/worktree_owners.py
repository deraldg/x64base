#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: tool
# owns: per-owner classification of uncommitted changes in a shared worktree; staged-set owner check
# project: project.x64base.runtime
# lane: AIF-050
# owner: member.derald
# status: candidate
# entry: python tools/coordination/worktree_owners.py --help
# invoked_by: manual, commit-block
"""
Worktree owners (AIF-050 coordination component, extension).

THE FAILURE IT REMOVES. Several sessions (Claude threads, Codex, outside AIs,
the owner) edit one working tree and share one git index. Git records no
authorship for uncommitted work, so a commit by one session can sweep in, or
revert, another session's changes (2026-12-07: c43cd6ce1 reverted Codex's
MW-0 commit through a stale shared index). Commit blocks guarded this with a
hand-written "abort on foreign staged paths" check. This tool makes the check
one command and gives the owner a per-owner list of what is uncommitted.

HOW AN OWNER IS DECIDED, first match wins, and every row says which rung won:
  0 confirmed  a rule marked CONFIRMED=Y (owner-confirmed) beats everything,
               including a stale check-in nobody checked out
  1 session    a live check-in in coordination/active_sessions/*.yaml
               (session_coordinator.py checkin --files a,b/dir) lists the path
               or a parent folder, heartbeat newer than --session-days
  2 rule       coordination/worktree_owner_rules.csv, first matching glob
  3 lane-tag   AIF-NNN cited in the ADDED lines of the diff, mapped to the
               member in coordination/aif/AIF-NNN.claim (only when exactly
               one lane is cited; several lanes -> MIXED)
  4 UNKNOWN    never guessed
File modified times are deliberately NOT evidence: one bulk rewrite gives
hundreds of files the same time.

READ-ONLY. Uses `git --no-optional-locks` so it never takes index.lock, and
never stages, restores or writes inside the tree except the report folder
(default dottalkpp/data/tmp/coordination, gitignored).

OUTPUTS (--report): worktree_owners_latest.csv/.md, plus x64 import CSVs and a
DOTSCRIPT that builds SYSWTOWN (one row per changed path), SYSWTRULE (the
rules) and SYSWTSESS (the check-ins) so the result can be queried with
SQLSEL or over ODBC. The plain-text files are the source; the x64 tables are
rebuilt from them each run.

CHECK (--check-staged --owner M): exit 2 if any staged path is not owned by M
(owner prefix match, so member.ai.codex matches member.ai.codex.local);
UNKNOWN and MIXED count as foreign unless --allow-unknown. Exit 0 otherwise.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import fnmatch
import io
import re
import subprocess
import sys
from pathlib import Path

AIF_RE = re.compile(r"\bAIF-?(\d{3})\b")
GIT = ["git", "--no-optional-locks", "-c", "core.quotepath=off"]


def git(root: Path, *args: str) -> str:
    r = subprocess.run(GIT + list(args), cwd=root, capture_output=True)
    if r.returncode != 0:
        sys.exit(f"worktree-owners: git {' '.join(args)} failed: "
                 f"{r.stderr.decode('utf-8', 'replace').strip()}")
    return r.stdout.decode("utf-8", "replace")


def changed_paths(root: Path, staged_only: bool, untracked: bool):
    """[(status, path)] from porcelain v1, NUL-separated (safe for odd names)."""
    if staged_only:
        out = git(root, "diff", "--cached", "--name-status", "-z")
        parts = [p for p in out.split("\0") if p]
        rows, i = [], 0
        while i < len(parts):
            st = parts[i]
            if st[:1] in "RC":
                rows.append((st[:1], parts[i + 2])); i += 3
            else:
                rows.append((st[:1], parts[i + 1])); i += 2
        return rows
    out = git(root, "status", "--porcelain", "-z",
              "-uall" if untracked else "-uno")
    parts = out.split("\0")
    rows, i = [], 0
    while i < len(parts):
        e = parts[i]
        if not e:
            i += 1; continue
        st, path = e[:2], e[3:]
        if st[0] in "RC":
            i += 1  # the next field is the source path
        rows.append((st.strip() or st, path))
        i += 1
    return rows


def added_lane_tags(root: Path, path: str, staged: bool) -> list[str]:
    args = ["diff", "--ignore-cr-at-eol", "-U0", "--no-ext-diff"]
    if staged:
        args.append("--cached")
    out = git(root, *args, "--", path)
    tags = set()
    for line in out.splitlines():
        if line.startswith("+") and not line.startswith("+++"):
            for m in AIF_RE.finditer(line):
                tags.add(f"AIF-{m.group(1)}")
    return sorted(tags)


def numstat(root: Path, staged: bool) -> dict[str, str]:
    args = ["diff", "--ignore-cr-at-eol", "--numstat", "-z"]
    if staged:
        args.append("--cached")
    out = git(root, *args)
    res = {}
    for rec in out.split("\0"):
        if rec.count("\t") >= 2:
            a, d, p = rec.split("\t", 2)
            res[p] = f"+{a}/-{d}" if a != "-" else "binary"
    return res


def load_claims(root: Path) -> dict[str, str]:
    claims = {}
    for f in (root / "coordination" / "aif").glob("AIF-*.claim"):
        member = ""
        for line in f.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("member:"):
                member = line.split(":", 1)[1].strip()
        claims[f.stem] = member
    return claims


def _yaml_list(v: str) -> list[str]:
    v = v.strip()
    if v.startswith("[") and v.endswith("]"):
        v = v[1:-1]
    return [x.strip().strip("'\"") for x in v.split(",") if x.strip()]


def load_sessions(root: Path, max_age_days: float):
    """Check-ins written by session_coordinator.py checkin (flat key: value)."""
    now = dt.datetime.now(dt.timezone.utc)
    sessions = []
    for f in sorted((root / "coordination" / "active_sessions").glob("*.yaml")):
        kv = {}
        for line in f.read_text(encoding="utf-8", errors="replace").splitlines():
            if ":" in line and not line.startswith("#"):
                k, v = line.split(":", 1)
                kv[k.strip()] = v.strip()
        hb = kv.get("heartbeat_utc", "")
        try:
            t = dt.datetime.fromisoformat(hb.replace("Z", "+00:00"))
            age = (now - t).total_seconds() / 86400
        except ValueError:
            age = 1e9
        sessions.append({
            "run_id": kv.get("run_id", f.stem), "member": kv.get("member", ""),
            "lanes": ";".join(_yaml_list(kv.get("lanes", ""))),
            "files": [p.replace("\\", "/").rstrip("/") for p in _yaml_list(kv.get("files", ""))],
            "heartbeat_utc": hb, "status": kv.get("status", ""),
            "live": kv.get("status", "") == "active" and age <= max_age_days,
        })
    return sessions


def load_rules(path: Path):
    if not path.exists():
        return []
    with path.open(encoding="utf-8", newline="") as fh:
        rows = [r for r in csv.DictReader(fh) if (r.get("PATTERN") or "").strip()
                and not r["PATTERN"].lstrip().startswith("#")]
    for i, r in enumerate(rows, 1):
        r["RULE_ID"] = r.get("RULE_ID") or f"R{i:03d}"
    return rows


def glob_match(path: str, pattern: str) -> bool:
    pattern = pattern.strip()
    if pattern.endswith("/**"):
        return path == pattern[:-3] or path.startswith(pattern[:-2])
    return fnmatch.fnmatchcase(path, pattern)


def _rule_hit(r):
    conf = r.get("CONFIRMED", "").strip().upper() == "Y"
    return (r.get("OWNER", "").strip() or "UNKNOWN", r.get("LANE", "").strip(),
            r.get("KIND", "").strip() or "owned", "rule" if not conf else "confirmed",
            f"{r['RULE_ID']} {r['PATTERN']}" + (f": {r['NOTE']}" if r.get("NOTE") else ""),
            r.get("REBUILD", "").strip())


def classify(path, tags, sessions, rules, claims):
    """-> (owner, lane, kind, rung, evidence, rebuild)"""
    for r in rules:
        if r.get("CONFIRMED", "").strip().upper() == "Y" and glob_match(path, r["PATTERN"]):
            return _rule_hit(r)
    hits = [s for s in sessions if s["live"] and any(
        path == f or path.startswith(f + "/") for f in s["files"])]
    members = sorted({s["member"] for s in hits}, key=len)
    if members and all(owner_ok(m, members[0]) for m in members):
        s = sorted(hits, key=lambda s: s["heartbeat_utc"])[-1]
        return (members[0], s["lanes"], "owned", "session",
                f"check-in {s['run_id']} ({s['heartbeat_utc']})", "")
    if len(hits) > 1:
        return ("MIXED", "", "owned", "session",
                "several live check-ins: " + ", ".join(s["run_id"] for s in hits), "")
    for r in rules:
        if glob_match(path, r["PATTERN"]):
            return _rule_hit(r)
    if len(tags) == 1:
        member = claims.get(tags[0], "")
        return (member or "UNKNOWN", tags[0], "owned", "lane-tag",
                f"added lines cite {tags[0]}" + ("" if member else " (no claim file)"), "")
    if len(tags) > 1:
        owners = {claims.get(t, "?") for t in tags}
        owner = owners.pop() if len(owners) == 1 and "?" not in owners else "MIXED"
        return (owner, ";".join(tags), "owned", "lane-tag",
                "added lines cite " + ", ".join(tags), "")
    return ("UNKNOWN", "", "unknown", "none", "no check-in, rule or lane tag", "")


def build_rows(root, args, staged):
    claims = load_claims(root)
    sessions = load_sessions(root, args.session_days)
    rules = load_rules(root / args.rules)
    stats = numstat(root, staged)
    rows = []
    for st, path in changed_paths(root, staged, args.untracked):
        tags = [] if st in ("??", "D") else added_lane_tags(root, path, staged)
        owner, lane, kind, rung, ev, rebuild = classify(path, tags, sessions, rules, claims)
        rows.append({"PATH": path, "STATUS": st, "CHANGE": stats.get(path, ""),
                     "OWNER": owner, "LANE": lane, "KIND": kind, "RUNG": rung,
                     "TAGS": ";".join(tags), "EVIDENCE": ev, "REBUILD": rebuild})
    return rows, sessions, rules


def owner_ok(owner: str, me: str) -> bool:
    return owner == me or owner.startswith(me + ".") or me.startswith(owner + ".")


def write_csv(path: Path, rows, cols):
    path.parent.mkdir(parents=True, exist_ok=True)
    buf = io.StringIO()
    w = csv.DictWriter(buf, fieldnames=cols, extrasaction="ignore", lineterminator="\r\n")
    w.writeheader()
    for r in rows:
        w.writerow({c: str(r.get(c, "")).replace("\r", " ").replace("\n", " ") for c in cols})
    path.write_text(buf.getvalue(), encoding="ascii", errors="replace", newline="")


OWN_COLS = ["PATH", "STATUS", "CHANGE", "OWNER", "LANE", "KIND", "RUNG", "TAGS", "EVIDENCE", "REBUILD"]
SESS_COLS = ["RUN_ID", "MEMBER", "LANES", "FILES", "HEARTBEAT", "STATUS", "LIVE"]
RULE_COLS = ["RULE_ID", "PATTERN", "OWNER", "LANE", "KIND", "CONFIRMED", "REBUILD", "NOTE"]

DTS = r"""&& SYSWT_BUILD.dts -- generated by tools/coordination/worktree_owners.py at {stamp}
&& Rebuilds SYSWTOWN / SYSWTRULE / SYSWTSESS in {rel} from the CSVs beside it.
&& The CSVs are the source; these tables exist so SQLSEL and ODBC can query them.
&& EXPECTED AFTER RUN: SYSWTOWN {n_own}, SYSWTRULE {n_rule}, SYSWTSESS {n_sess} records.
&& Run (from dottalkpp\data):  ..\bin\dottalkpp.exe --script <abs path to this file>
SET TALK OFF
SETPATH DBF {rel}
SETPATH INDEXES {rel}
WORKSPACE CLOSE
SELECT 0
CREATE X64 SYSWTOWN ( PATH C(180), STATUS C(2), CHANGE C(16), OWNER C(40), LANE C(40), KIND C(12), RUNG C(10), TAGS C(60), EVIDENCE C(200), REBUILD C(120) )
USE SYSWTOWN
IMPORT {rel}/SYSWTOWN_IMPORT.csv
WORKSPACE CLOSE
SELECT 0
CREATE X64 SYSWTRULE ( RULE_ID C(8), PATTERN C(120), OWNER C(40), LANE C(40), KIND C(12), CONFIRMED C(1), REBUILD C(120), NOTE C(200) )
USE SYSWTRULE
IMPORT {rel}/SYSWTRULE_IMPORT.csv
WORKSPACE CLOSE
SELECT 0
CREATE X64 SYSWTSESS ( RUN_ID C(60), MEMBER C(40), LANES C(60), FILES C(250), HEARTBEAT C(24), STATUS C(10), LIVE L )
USE SYSWTSESS
IMPORT {rel}/SYSWTSESS_IMPORT.csv
WORKSPACE CLOSE
SELECT 0
USE SYSWTOWN
COUNT
SQLSEL SELECT OWNER, COUNT(*) FROM SYSWTOWN GROUP BY OWNER
QUIT
"""


def report(root: Path, args):
    rows, sessions, rules = build_rows(root, args, staged=False)
    out = root / args.out
    stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    head = git(root, "rev-parse", "--short=9", "HEAD").strip()
    write_csv(out / "worktree_owners_latest.csv", rows, OWN_COLS)
    write_csv(out / "SYSWTOWN_IMPORT.csv", rows, OWN_COLS)
    write_csv(out / "SYSWTRULE_IMPORT.csv", rules, RULE_COLS)
    write_csv(out / "SYSWTSESS_IMPORT.csv", [
        {"RUN_ID": s["run_id"], "MEMBER": s["member"], "LANES": s["lanes"],
         "FILES": ";".join(s["files"]), "HEARTBEAT": s["heartbeat_utc"],
         "STATUS": s["status"], "LIVE": "T" if s["live"] else "F"} for s in sessions], SESS_COLS)
    data_root = root / "dottalkpp" / "data"
    try:
        rel = out.resolve().relative_to(data_root.resolve()).as_posix()
    except ValueError:
        rel = out.as_posix()
    (out / "SYSWT_BUILD.dts").write_text(DTS.format(
        stamp=stamp, rel=rel, n_own=len(rows), n_rule=len(rules), n_sess=len(sessions)),
        encoding="ascii", newline="\r\n")

    groups: dict[tuple, list] = {}
    for r in rows:
        groups.setdefault((r["OWNER"], r["LANE"], r["KIND"]), []).append(r)
    order = sorted(groups, key=lambda k: (k[0] in ("UNKNOWN", "MIXED"), k[0], k[1], k[2]))
    md = [f"# Worktree owners -- {stamp}", "",
          f"HEAD {head}. {len(rows)} changed path(s). Rung order: confirmed rule, session check-in, rule, lane tag, UNKNOWN.",
          f"Live check-ins: {sum(s['live'] for s in sessions)} of {len(sessions)}. Rules: {len(rules)}.", "",
          "| Owner | Lane | Kind | Paths |", "|---|---|---|---|"]
    for k in order:
        md.append(f"| {k[0]} | {k[1] or '-'} | {k[2]} | {len(groups[k])} |")
    for k in order:
        md += ["", f"## {k[0]} / {k[1] or '-'} / {k[2]} ({len(groups[k])})", ""]
        for r in sorted(groups[k], key=lambda r: r["PATH"]):
            extra = f" -- rebuild: `{r['REBUILD']}`" if r["REBUILD"] else ""
            md.append(f"- `{r['PATH']}` {r['STATUS']} {r['CHANGE']} [{r['RUNG']}: {r['EVIDENCE']}]{extra}")
    (out / "worktree_owners_latest.md").write_text("\n".join(md) + "\n", encoding="utf-8")
    print(f"worktree-owners: {len(rows)} path(s) -> {out / 'worktree_owners_latest.md'}")
    for k in order:
        print(f"  {len(groups[k]):5d}  {k[0]}  {k[1] or '-'}  {k[2]}")
    return 0


def check_staged(root: Path, args):
    rows, _, _ = build_rows(root, args, staged=True)
    if not rows:
        print("worktree-owners: nothing staged.")
        return 0
    def mine(r):
        if args.allow_unknown and r["OWNER"] in ("UNKNOWN", "MIXED"):
            return True
        if not owner_ok(r["OWNER"], args.owner):
            return False
        # Several sessions can share one member id (every Claude thread is
        # member.ai.claude.cowork), so --lane narrows the check to one lane.
        return not args.lane or args.lane in r["LANE"].split(";")
    foreign = [r for r in rows if not mine(r)]
    who = args.owner + (f" lane {args.lane}" if args.lane else "")
    print(f"worktree-owners: {len(rows)} staged path(s), {len(foreign)} not owned by {who}")
    for r in foreign:
        print(f"  FOREIGN  {r['STATUS']:2} {r['PATH']}  -> {r['OWNER']} {r['LANE'] or '-'} [{r['RUNG']}: {r['EVIDENCE']}]")
    if foreign:
        print("ABORT: unstage the foreign paths (git restore --staged <path>) or fix the owner record.")
        return 2
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", default=".")
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--report", action="store_true", help="classify every uncommitted change")
    mode.add_argument("--check-staged", action="store_true", help="exit 2 on staged paths not owned by --owner")
    ap.add_argument("--owner", help="member id for --check-staged, e.g. member.ai.claude.cowork")
    ap.add_argument("--lane", help="--check-staged: also require this lane, e.g. AIF-177")
    ap.add_argument("--allow-unknown", action="store_true")
    ap.add_argument("--untracked", action="store_true", help="--report: include untracked files")
    ap.add_argument("--rules", default="coordination/worktree_owner_rules.csv")
    ap.add_argument("--session-days", type=float, default=2.0, help="check-in heartbeat freshness")
    ap.add_argument("--out", default="dottalkpp/data/tmp/coordination")
    args = ap.parse_args(argv)
    root = Path(args.root).resolve()
    if args.check_staged:
        if not args.owner:
            ap.error("--check-staged needs --owner")
        return check_staged(root, args)
    return report(root, args)


if __name__ == "__main__":
    sys.exit(main())
