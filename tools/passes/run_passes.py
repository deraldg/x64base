#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: passes
# layer: tool
# owns: the scheduled maintenance pass runner: catalog seed, due list, check runs, run log, findings
# project: project.x64base.runtime
# lane: AIF-193
# owner: member.derald
# status: candidate
# entry: python tools/passes/run_passes.py due
# invoked_by: the x64base Pass Runner scheduled task (tools/passes/register_pass_runner.ps1)
"""run_passes.py -- scheduled maintenance passes: seed, due, run, record, status.

Like checking your oil every week and changing it every three months. A CHECK
pass is the dipstick (a script, read-only, frequent, a verdict); a SERVICE pass
is the oil change (an AI or the owner, rare, ends in a pull request). Concept,
tables and the owner's rulings P-a..P-j (all as recommended, 2026-12-10):
docs/maintenance/AIF193_SCHEDULED_MAINTENANCE_PASSES_CONCEPT_V1.md

  seed            rebuild SYSPASS from tools/passes/passes.csv (the reviewable source)
  due             list every active pass with its last run and next due date
  run [IDS...]    run the CHECK passes named, or with --due every active CHECK that is due;
                  append one SYSPASSRUN row each, update SYSPASSFIND, notify on a new FAIL
  record ID ...   append a run row for a job that ran elsewhere (an existing scheduled job,
                  or an agent that did a SERVICE pass)
  status          last verdict per pass and the open findings
  service-due     the SERVICE calendar: which service pass is due, from the git ledger
                  (a merged commit carrying a "Pass: <ID>" line) and service_calendar.csv.
                  Needs no engine, so the weekly Claude service run can use it in the cloud.

The three tables are x64 tables in dottalkpp/data/passes/ (ruling P-a), which
is gitignored: a run must never dirty a tracked file. SYSPASS is rebuilt from
the CSV by every invocation, so it cannot drift from its source. SYSPASSRUN is
append-only. SYSPASSFIND holds one row per finding key (ruling P-d) and is
rebuilt in a staging folder and swapped in whole.

Next due is DERIVED from the last good run plus the cadence, never stored: a
stored date would either dirty a tracked table or drift from the run log.

Engine facts this relies on (measured 2026-12-10, Windows host, MSVC Release):
  - IMPORT of a T field takes YYYYMMDDhhmmss only; ISO 8601 refuses the whole file.
  - IMPORT appends to a table that already has rows; a refused IMPORT adds nothing.
  - IMPORT silently truncates a value wider than its C field (SYSACCOMP finding),
    so every value is width-checked here before it reaches the engine.
  - SQLSEL prints a memo's newlines raw, which breaks row parsing, so memo text
    is flattened to one line on the way in.

Exit codes: 0 all OK, 3 a REVIEW, 4 a FAIL, 2 the runner itself failed.
"""

from __future__ import annotations

import argparse
import calendar
import csv
import datetime as dt
import glob
import importlib.util
import io
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DATA_REL = Path("dottalkpp") / "data"
PASSES_DIR = "passes"                      # under the data root; gitignored
CATALOG_CSV = HERE / "passes.csv"
WATCH_CSV = HERE / "watch.csv"
CALENDAR_CSV = HERE / "service_calendar.csv"
TRAILER_KEY = "Pass"                        # a service pass commit carries "Pass: PASS.<ID>"
LEDGER_START = dt.date(2026, 12, 17)        # no service pass ran on a schedule before this date
SEP = " | "

VERDICTS = ("OK", "REVIEW", "FAIL", "SKIPPED", "MISSED")
RANK = {"OK": 0, "SKIPPED": 0, "REVIEW": 1, "MISSED": 2, "FAIL": 2}
EXIT = {0: 0, 1: 3, 2: 4}

# (field, type, width) -- C widths are enforced before IMPORT (silent truncation).
SYSPASS = [("PASS_ID", "C", 40), ("TIER", "C", 10), ("TITLE", "C", 100), ("CADENCE", "C", 12),
           ("RUNNER", "C", 40), ("ENTRY", "C", 120), ("READS", "C", 120), ("LANDS", "C", 60),
           ("TRIGGERS", "C", 40), ("OWNER_LANE", "C", 12), ("STATUS", "C", 12)]
SYSPASSRUN = [("RUN_ID", "C", 60), ("PASS_ID", "C", 40), ("STARTED", "T", 0), ("ENDED", "T", 0),
              ("HOST", "C", 20), ("RUN_BY", "C", 40), ("VERDICT", "C", 8), ("N_FIND", "N", 6),
              ("METRIC", "N", 12), ("DETAIL", "C", 160), ("COMMIT", "C", 12), ("SUMMARY", "M", 0)]
SYSPASSFIND = [("FIND_KEY", "C", 100), ("PASS_ID", "C", 40), ("SEVERITY", "C", 8),
               ("FIRST_SEEN", "T", 0), ("LAST_SEEN", "T", 0), ("SEEN_RUNS", "N", 6),
               ("STATE", "C", 10), ("LINK", "C", 120), ("TEXT", "M", 0)]
DDL = {"C": "C({w})", "N": "N({w})", "T": "T", "M": "M"}
NUMERIC_DDL = {"METRIC": "N(12,2)"}

OI_AFTER_RUNS = 2          # ruling P-e: a REVIEW seen on two runs in a row becomes an OI row


# --------------------------------------------------------------------------
# small helpers
# --------------------------------------------------------------------------
def utcnow() -> dt.datetime:
    return dt.datetime.now(dt.timezone.utc).replace(microsecond=0)


def tstamp(t: dt.datetime) -> str:
    """UTC datetime -> the only form IMPORT takes for a T field."""
    return t.astimezone(dt.timezone.utc).strftime("%Y%m%d%H%M%S")


def parse_tstamp(s: str) -> dt.datetime | None:
    s = s.strip()
    if not re.fullmatch(r"\d{14}", s):
        return None
    return dt.datetime.strptime(s, "%Y%m%d%H%M%S").replace(tzinfo=dt.timezone.utc)


def one_line(s: str) -> str:
    return re.sub(r"\s+", " ", s or "").strip().replace(SEP, " / ")


def ascii_only(s: str) -> str:
    return s.encode("ascii", "replace").decode("ascii")


def fields(spec) -> list[str]:
    return [f for f, _, _ in spec]


def check_widths(table: str, spec, rows: list[dict]) -> None:
    for i, r in enumerate(rows, 1):
        for f, t, w in spec:
            v = str(r.get(f, ""))
            if t == "C" and len(v) > w:
                raise ValueError(f"{table} row {i} {f}: {len(v)} chars, field is C({w}): {v[:60]}...")


def csv_text(spec, rows: list[dict]) -> str:
    buf = io.StringIO()
    w = csv.DictWriter(buf, fieldnames=fields(spec), lineterminator="\n", extrasaction="ignore")
    w.writeheader()
    for r in rows:
        w.writerow({f: ascii_only(one_line(str(r.get(f, "")))) for f in fields(spec)})
    return buf.getvalue()


def create_ddl(table: str, spec) -> str:
    cols = ", ".join(f"{f} {NUMERIC_DDL.get(f) or DDL[t].format(w=w)}" for f, t, w in spec)
    return f"CREATE X64 {table} ( {cols} )"


def git_head(root: Path) -> str:
    r = subprocess.run(["git", "--no-optional-locks", "-C", str(root), "rev-parse", "--short=9", "HEAD"],
                       capture_output=True, text=True)
    return r.stdout.strip()[:12] if r.returncode == 0 else ""


def host_name() -> str:
    return platform.node().lower()[:20] or "unknown"


# --------------------------------------------------------------------------
# cadence
# --------------------------------------------------------------------------
def add_months(d: dt.date, n: int) -> dt.date:
    m = d.month - 1 + n
    y, m = d.year + m // 12, m % 12 + 1
    return dt.date(y, m, min(d.day, calendar.monthrange(y, m)[1]))


def next_due(cadence: str, last: dt.date | None) -> dt.date | None:
    """Next local date a pass is due, from its last good run. None = never by the clock."""
    if last is None:
        return dt.date.min if cadence != "on-trigger" else None
    c = cadence.strip().lower()
    if c == "daily":
        return last + dt.timedelta(days=1)
    if c.startswith("weekly"):
        day = c.split(":", 1)[1] if ":" in c else ""
        names = ["mon", "tue", "wed", "thu", "fri", "sat", "sun"]
        if day in names:
            ahead = (names.index(day) - last.weekday()) % 7 or 7
            return last + dt.timedelta(days=ahead)
        return last + dt.timedelta(days=7)
    if c == "monthly":
        return add_months(last, 1)
    if c == "quarterly":
        return add_months(last, 3)
    if c == "on-trigger":
        return None
    raise ValueError(f"unknown cadence {cadence!r}")


# --------------------------------------------------------------------------
# engine
# --------------------------------------------------------------------------
class Store:
    """The three x64 tables, read and written through the engine."""

    def __init__(self, root: Path, exe: Path):
        self.root, self.exe = root, exe
        self.data = root / DATA_REL
        self.dir = self.data / PASSES_DIR
        self.work = self.dir / "_work"

    def engine(self, body: str, name: str) -> str:
        self.work.mkdir(parents=True, exist_ok=True)
        script = self.work / f"{name}.dts"
        script.write_text("SET TALK OFF\n" + body + "\nQUIT\n", encoding="ascii", newline="\r\n")
        if not self.exe.is_file():
            raise OSError(f"engine not found: {self.exe}")
        r = subprocess.run([str(self.exe), "--script", str(script.resolve())], cwd=self.data,
                           capture_output=True, timeout=300)
        text = (r.stdout + r.stderr).decode("utf-8", "replace")
        (self.work / f"{name}.log").write_text(text, encoding="utf-8")
        if r.returncode != 0:      # never act on the output of a failed engine (Copilot review, PR 27)
            raise OSError(f"engine exited {r.returncode} (log: {self.work / (name + '.log')})")
        if "IMPORT: refused" in text:
            raise ValueError(f"engine refused an IMPORT (log: {self.work / (name + '.log')}): "
                             + text.split("IMPORT: refused", 1)[1].splitlines()[0][:160])
        return text

    def _files(self, folder: Path, table: str) -> list[Path]:
        return [p for p in folder.glob(f"{table}.*") if p.is_file()]

    def rebuild(self, table: str, spec, rows: list[dict]) -> None:
        """Build the whole table in a staging folder, then swap its files in."""
        check_widths(table, spec, rows)
        stage = self.dir / "_stage"
        if stage.exists():
            shutil.rmtree(stage)
        stage.mkdir(parents=True)
        (stage / f"{table}.csv").write_text(csv_text(spec, rows), encoding="ascii", newline="\n")
        # Absolute paths, always: the engine takes its data root from a data folder
        # beside its exe (dottalkpp/bin/../data, cmd_init.cpp find_data_root_guess)
        # before the working directory, so a relative SETPATH made the EngineRoundTrip
        # test recreate the REAL SYSPASSRUN on Grimwood (2026-12-16).
        rel = stage.resolve().as_posix()
        body = (f"SETPATH DBF {rel}\nWORKSPACE CLOSE\nSELECT 0\n{create_ddl(table, spec)}\n"
                + (f"IMPORT {rel}/{table}.csv\n" if rows else "")
                + f"? RECCOUNT()\nUSE\nWORKSPACE CLOSE")
        text = self.engine(body, f"rebuild_{table}")
        if rows and f"Imported {len(rows)} records" not in text:
            raise ValueError(f"{table}: expected 'Imported {len(rows)} records' (log: {self.work})")
        for p in self._files(self.dir, table):
            p.unlink()
        for p in self._files(stage, table):
            if p.suffix.lower() != ".csv":
                os.replace(p, self.dir / p.name)
        shutil.rmtree(stage)

    def append(self, table: str, spec, rows: list[dict]) -> None:
        check_widths(table, spec, rows)
        self.dir.mkdir(parents=True, exist_ok=True)
        exists = (self.dir / f"{table}.dbf").is_file()
        inbox = self.work / f"{table}_append.csv"
        self.work.mkdir(parents=True, exist_ok=True)
        inbox.write_text(csv_text(spec, rows), encoding="ascii", newline="\n")
        body = (f"SETPATH DBF {self.dir.resolve().as_posix()}\nWORKSPACE CLOSE\nSELECT 0\n"
                + (f"USE {table}\n" if exists else f"{create_ddl(table, spec)}\n")
                + f"IMPORT {inbox.resolve().as_posix()}\nUSE\nWORKSPACE CLOSE")
        text = self.engine(body, f"append_{table}")
        if f"Imported {len(rows)} records" not in text:
            raise ValueError(f"{table}: append not confirmed (log: {self.work / ('append_' + table + '.log')})")

    def read(self, table: str, spec) -> list[dict]:
        if not (self.dir / f"{table}.dbf").is_file():
            return []
        cols = fields(spec)
        body = (f"SETPATH DBF {self.dir.resolve().as_posix()}\nWORKSPACE CLOSE\nSELECT 0\nUSE {table}\n"
                f"SQLSEL SELECT {', '.join(cols)} FROM {table}\nUSE\nWORKSPACE CLOSE")
        return parse_select(self.engine(body, f"read_{table}"), cols)


def parse_select(text: str, cols: list[str]) -> list[dict]:
    """One SQLSEL result: an 'A | B' header, rows, then 'N row(s) selected.'"""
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
                    raise ValueError(f"SQLSEL said {m.group(1)} rows, parsed {len(rows)}")
                return rows
            body = body.rstrip("\r\n")
            if body.endswith(" |"):
                body += " "
            parts = body.split(SEP, len(cols) - 1)
            if len(parts) != len(cols):
                raise ValueError(f"unparsable SQLSEL row ({len(parts)} of {len(cols)}): {body[:120]}")
            rows.append({c: p.strip() for c, p in zip(cols, parts)})
        raise ValueError("SQLSEL result has no row count")
    raise ValueError(f"no SQLSEL result headed '{header}'")


# --------------------------------------------------------------------------
# catalog
# --------------------------------------------------------------------------
def read_catalog(path: Path = CATALOG_CSV) -> list[dict]:
    with path.open(encoding="utf-8", newline="") as fh:
        r = csv.DictReader(fh)
        if r.fieldnames != fields(SYSPASS):
            raise ValueError(f"{path.name}: header {r.fieldnames} != {fields(SYSPASS)}")
        rows = [dict(x) for x in r]
    ids = [x["PASS_ID"] for x in rows]
    dup = {i for i in ids if ids.count(i) > 1}
    if dup:
        raise ValueError(f"{path.name}: duplicate PASS_ID {sorted(dup)}")
    for x in rows:
        if x["TIER"] not in ("CHECK", "SERVICE"):
            raise ValueError(f"{x['PASS_ID']}: TIER {x['TIER']!r}")
        if x["STATUS"] not in ("proposed", "active", "paused", "retired"):
            raise ValueError(f"{x['PASS_ID']}: STATUS {x['STATUS']!r}")
        next_due(x["CADENCE"], dt.date.today())          # raises on an unknown cadence
    check_widths("SYSPASS", SYSPASS, rows)
    return rows


def due_table(catalog: list[dict], runs: list[dict], today: dt.date) -> list[dict]:
    """One row per active pass: last run, last good run, next due, due?"""
    out = []
    for p in catalog:
        if p["STATUS"] != "active":
            continue
        mine = [r for r in runs if r["PASS_ID"] == p["PASS_ID"]]
        mine.sort(key=lambda r: r["STARTED"])
        last = mine[-1] if mine else None
        good = [r for r in mine if r["VERDICT"] in ("OK", "REVIEW", "FAIL")]   # it ran and looked
        last_good = parse_tstamp(good[-1]["STARTED"]) if good else None
        nd = next_due(p["CADENCE"], last_good.astimezone().date() if last_good else None)
        out.append({"PASS_ID": p["PASS_ID"], "TIER": p["TIER"], "CADENCE": p["CADENCE"],
                    "LAST": last, "NEXT_DUE": nd, "DUE": nd is not None and nd <= today})
    return out


# --------------------------------------------------------------------------
# the checks (each returns verdict, metric, summary, findings)
# A finding: {key, severity (REVIEW/FAIL), text}
# --------------------------------------------------------------------------
TASK_PS = r"""
$ErrorActionPreference = 'Stop'
$names = ConvertFrom-Json $env:PASS_WATCH_TASKS
$out = foreach ($n in $names) {
  $t = Get-ScheduledTask -TaskName $n -ErrorAction SilentlyContinue
  if (-not $t) { [pscustomobject]@{ Name = $n; Found = $false } ; continue }
  $i = $t | Get-ScheduledTaskInfo
  $lr = ''
  if ($i.LastRunTime) { $lr = $i.LastRunTime.ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ') }
  [pscustomobject]@{ Name = $n; Found = $true; State = "$($t.State)"; LastRun = $lr;
                     LastResult = [int64]$i.LastTaskResult }
}
@($out) | ConvertTo-Json -Compress -Depth 3
"""

SCHED_RUNNING = 0x41301        # 267009: the task is running now
SCHED_NEVER_RAN = 0x41303      # 267011: the task has not run yet


def query_tasks(names: list[str]) -> list[dict]:
    env = dict(os.environ, PASS_WATCH_TASKS=json.dumps(names))
    r = subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", TASK_PS],
                       capture_output=True, text=True, env=env, timeout=120)
    if r.returncode != 0:
        raise OSError(f"Task Scheduler query failed: {r.stderr.strip()[:200]}")
    data = json.loads(r.stdout or "[]")
    return data if isinstance(data, list) else [data]


def read_watch(path: Path = WATCH_CSV) -> list[dict]:
    with path.open(encoding="utf-8", newline="") as fh:
        return [dict(x) for x in csv.DictReader(fh)]


def newest_log_status(pattern: str, regex: str) -> tuple[str | None, str | None, list[str]]:
    """-> (status, log path, error lines) from the newest log matching pattern."""
    logs = sorted(glob.glob(pattern), key=os.path.getmtime)
    if not logs:
        return None, None, []
    text = Path(logs[-1]).read_text(encoding="utf-8", errors="replace")
    m = None
    for m in re.finditer(regex, text):
        pass
    errs = [ln.strip() for ln in text.splitlines() if re.search(r"FAILED|\berror\b", ln, re.I)]
    return (m.group(1) if m else None), logs[-1], errs


def still_writing(path: str, now: dt.datetime, minutes: int = 45) -> bool:
    """A log touched this recently belongs to a run that is still going."""
    try:
        return now.timestamp() - os.path.getmtime(path) < minutes * 60
    except OSError:
        return False


WATCH_SEEN: dict = {}       # what the last PASS.WATCH queried; mirror_task_runs() records it


def check_watch(now: dt.datetime, tasks: list[dict] | None = None, watch: list[dict] | None = None,
                log_reader=newest_log_status) -> tuple[str, float, str, list[dict]]:
    watch = watch if watch is not None else read_watch()
    tasks = tasks if tasks is not None else query_tasks([w["TASK"] for w in watch])
    WATCH_SEEN.update(watch=watch, tasks=tasks, log_reader=log_reader)
    by = {t["Name"]: t for t in tasks}
    finds: list[dict] = []
    ok = 0
    for w in watch:
        name, req = w["TASK"], w.get("REQUIRED", "yes") == "yes"
        t = by.get(name) or {"Found": False}
        slug = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
        miss_sev = "FAIL" if req else "REVIEW"

        def add(kind: str, sev: str, text: str):
            finds.append({"key": f"PASS.WATCH:{slug}:{kind}", "severity": sev, "text": f"{name}: {text}"})

        if not t.get("Found"):
            if req:
                add("missing", "FAIL", "scheduled task is not registered")
            continue
        if w["KIND"] == "service":
            if t.get("State") != "Running":
                add("down", "FAIL", f"service task state is {t.get('State')}, not Running")
            else:
                ok += 1
            continue
        res = int(t.get("LastResult") or 0)
        last = None
        if t.get("LastRun"):
            last = dt.datetime.strptime(t["LastRun"], "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=dt.timezone.utc)
        if res == SCHED_NEVER_RAN or last is None or last.year < 2001:
            add("never-ran", "REVIEW", "registered but has not run yet")
            continue
        bad = False
        age_h = (now - last).total_seconds() / 3600
        if w.get("MAX_AGE_H") and age_h > float(w["MAX_AGE_H"]):
            add("missed", miss_sev, f"last ran {last:%Y-%m-%d %H:%M}Z, {age_h:.0f} h ago "
                                    f"(expected within {w['MAX_AGE_H']} h)")
            bad = True
        codes = {int(c) for c in w.get("OK_CODES", "0").split(";") if c.strip()}
        if res != SCHED_RUNNING and res not in codes:
            add("exit", miss_sev, f"last run at {last:%Y-%m-%d %H:%M}Z exited {res} "
                                  f"(good: {sorted(codes)})")
            bad = True
        if w.get("LOG_GLOB"):
            status, path, errs = log_reader(w["LOG_GLOB"], w["LOG_REGEX"])
            if status is None and path and still_writing(path, now):
                pass                             # tonight's run, or its catch-up, is at work
            elif status is None and path:        # started and never reached its last line
                add("log", miss_sev, f"newest log {Path(path).name} has no status line: that run was cut off")
                bad = True
            elif status is None:
                add("log", "REVIEW", f"no log matches {w['LOG_GLOB']}")
                bad = True
            elif status != w["LOG_OK"]:
                detail = "; ".join(errs[-2:]) if errs else ""
                add("log", miss_sev, f"newest log {Path(path).name} says status={status}"
                                     + (f" -- {detail}" if detail else ""))
                bad = True
        ok += 0 if bad else 1
    verdict = worst(f["severity"] for f in finds)
    summary = (f"{ok} of {len(watch)} watched jobs OK"
               + (f"; {len(finds)} finding(s): " + "; ".join(f["text"] for f in finds) if finds else ""))
    return verdict, float(len(finds)), summary, finds


def _open_items_module(root: Path):
    spec = importlib.util.spec_from_file_location(
        "check_open_items", root / "tools" / "coordination" / "check_open_items.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def check_open_items(root: Path, today: dt.date) -> tuple[str, float, str, list[dict]]:
    mod = _open_items_module(root)
    path = root / mod.REGISTER
    if not path.is_file():
        return "OK", 0.0, "no open-items register; nothing parked", []
    rows, malformed = mod.parse(path)
    finds = []
    for oid, raised, nxt, where, text in rows:
        try:
            if dt.date.fromisoformat(nxt) <= today:
                finds.append({"key": f"PASS.OPENITEMS:{oid}", "severity": "REVIEW",
                              "text": f"{oid} [{where}] next look {nxt}, raised {raised}: {one_line(text)[:200]}"})
        except ValueError:
            malformed.append((oid, f"{oid}: unparseable date"))
    for n, raw in malformed:
        where = f"line {n}" if isinstance(n, int) else n          # an OI id is the stable key when there is one
        finds.append({"key": f"PASS.OPENITEMS:malformed:{n}", "severity": "REVIEW",
                      "text": f"malformed register row ({where}): {raw}"})
    due = sum(1 for f in finds if ":malformed:" not in f["key"])
    summary = f"{len(rows)} item(s) parked, {due} due as of {today}" + \
              (f", {len(malformed)} malformed" if malformed else "")
    return worst(f["severity"] for f in finds), float(due), summary, finds


def worst(sevs) -> str:
    w = "OK"
    for s in sevs:
        if RANK.get(s, 0) > RANK[w]:
            w = s if s != "MISSED" else "FAIL"
    return w


def check_glossary(root: Path) -> tuple[str, float, str, list[dict]]:
    spec = importlib.util.spec_from_file_location("glossary_audit", HERE / "glossary_audit.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.check(root)


def check_schemas(root: Path) -> tuple[str, float, str, list[dict]]:
    spec = importlib.util.spec_from_file_location("schema_audit", HERE / "schema_audit.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.check(root)


def check_recipes(root: Path, tier: str, dry_run: bool = False) -> tuple[str, float, str, list[dict]]:
    """PASS.RECIPES.<TIER> (AIF-207 R4): the benchmark recipe book cooks one tier.
    dry_run: the book prints its plan and cooks nothing (no run folder, no ledger row)."""
    spec = importlib.util.spec_from_file_location("run_recipe", root / "tools" / "recipes" / "run_recipe.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.pass_check(root, tier, dry_run=dry_run)


def check_messages(root: Path) -> tuple[str, float, str, list[dict]]:
    """PASS.MSG.CHECK: registry vs message store per locale (message_inventory.py drift).

    One finding per drift category, keyed by category, so a backlog that stays the same
    size is one row seen every week, not hundreds (ruling P-d). Drift is REVIEW, never
    FAIL: it is a known backlog that PASS.MSG.SERVICE works down."""
    path = root / "tools" / "fullstack_docs" / "message_inventory.py"
    spec = importlib.util.spec_from_file_location("message_inventory", path)
    mod = importlib.util.module_from_spec(spec)
    sys.path.insert(0, str(path.parent))
    spec.loader.exec_module(mod)
    try:
        d = mod.payload(root, None, True)["drift"]
    except mod.StoreMissing as e:
        return "REVIEW", 0.0, f"not measured: {e}", [
            {"key": "PASS.MSG.CHECK:not-measured", "severity": "REVIEW", "text": f"message store not found: {e}"}]
    cats = {"missing_in_store": len(d["missing_in_store"]), "store_only": len(d["store_only"]),
            "stale_text_hash": len(d["stale_text_hash"]),
            "placeholder_mismatch": len(d["placeholder_mismatch"])}
    for loc, v in d["locales"].items():
        cats[f"{loc}:missing_in_store"] = len(v["missing_in_store"])
        cats[f"{loc}:store_only"] = len(v["store_only"])
    finds = [{"key": f"PASS.MSG.CHECK:{k}", "severity": "REVIEW", "text": f"message drift {k}: {n}"}
             for k, n in sorted(cats.items()) if n]
    untr = ", ".join(f"{loc} {v['untranslated']}" for loc, v in d["locales"].items() if v["untranslated"])
    summary = (f"registry {d['registry_messages']} messages, store {d['store_messages']}, "
               f"drift items {d['count']}" + (f"; untranslated {untr}" if untr else ""))
    return ("REVIEW" if d["count"] else "OK"), float(d["count"]), summary, finds


# PASS.TEMP (AIF-204 A5 step 2): the CLEANUP agent's dry run, once a week, reported only.
# The pass never moves a file: it runs AGENT CLEANUP TEMP without APPLY and AGENT CLEANUP
# TRASH, and grades what they print. Moving stays a person's step (AGENT CLEANUP TEMP APPLY
# at the dot prompt, or the y/N dialog), as the owner's CHANGE-agent rule says.
TEMP_PASS = "PASS.TEMP"
TEMP_DEFAULTS = {"days": 14, "files_review": 200, "mb_review": 100, "trash_review": 5}
TEMP_CAND = re.compile(r"candidates \(older than (\d+) day\(s\)\): (\d+) file\(s\), (\d+) bytes")
TEMP_TRASH = re.compile(r"AGENT CLEANUP TRASH: (\d+) run\(s\)")
TEMP_ROOT = re.compile(r"AGENT CLEANUP TEMP: TMP is (.+)")
ENGINE: "Store | None" = None      # set by cmd_run; the checks get (root, now) only


def temp_limits(catalog: list[dict] | None = None) -> dict:
    out = dict(TEMP_DEFAULTS)
    for row in catalog if catalog is not None else read_catalog():
        if row.get("PASS_ID") == TEMP_PASS:
            out.update({k: int(v) for k, v in re.findall(r"\b([a-z_]+)=(\d+)\b", row.get("ENTRY", ""))
                        if k in out})
    return out


def temp_body(days: int) -> str:
    body = f"AGENT CLEANUP TEMP DAYS {int(days)}\nAGENT CLEANUP TRASH"
    assert "APPLY" not in body.upper()     # a report-only pass, whatever the limits say
    return body


def grade_temp(text: str, lim: dict) -> tuple[str, float, str, list[dict]]:
    """Grade the engine's output. A missing line means the agent refused or the
    output changed: that is a FAIL of the check, never a silent OK."""
    m, t = TEMP_CAND.search(text), TEMP_TRASH.search(text)
    if not m or not t:
        raise ValueError("AGENT CLEANUP did not print its candidates and trash lines; "
                         "first lines: " + " | ".join(text.strip().splitlines()[-4:])[:300])
    days, files, size = int(m.group(1)), int(m.group(2)), int(m.group(3))
    runs = int(t.group(1))
    tmp = TEMP_ROOT.search(text)
    where = tmp.group(1).strip() if tmp else "TMP"
    mb = size / (1024 * 1024)
    finds = []
    if files >= lim["files_review"] or mb >= lim["mb_review"]:
        finds.append({"key": f"{TEMP_PASS}:candidates", "severity": "REVIEW",
                      "text": f"{files} temp file(s), {mb:.1f} MB, older than {days} day(s) in {where}; "
                              f"to move them to the trash: AGENT CLEANUP TEMP DAYS {days} APPLY"})
    if runs >= lim["trash_review"]:
        finds.append({"key": f"{TEMP_PASS}:trash", "severity": "REVIEW",
                      "text": f"{runs} trash run(s) kept in TMP/.trash; old ones go with "
                              f"AGENT CLEANUP EMPTY DAYS 30 APPLY (the only path that deletes)"})
    summary = (f"dry run, nothing moved: {files} file(s), {mb:.1f} MB older than {days} day(s); "
               f"{runs} trash run(s)")
    return worst(f["severity"] for f in finds), float(files), summary, finds


def check_temp(root: Path, now: dt.datetime) -> tuple[str, float, str, list[dict]]:
    if ENGINE is None:
        raise OSError("PASS.TEMP needs the engine; run it through 'run_passes.py run'")
    lim = temp_limits()
    return grade_temp(ENGINE.engine(temp_body(lim["days"]), "pass_temp"), lim)


def _handoffs():
    spec = importlib.util.spec_from_file_location("handoffs_audit", HERE / "handoffs_audit.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def check_handoffs(root: Path, now: dt.datetime) -> tuple[str, float, str, list[dict]]:
    if ENGINE is None:
        raise OSError("PASS.HANDOFFS needs the engine; run it through 'run_passes.py run'")
    return _handoffs().check_handoffs(root, now, ENGINE.exe)


def _claims():
    spec = importlib.util.spec_from_file_location("claims_audit", HERE / "claims_audit.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _live_links():
    spec = importlib.util.spec_from_file_location("live_links", HERE / "live_links.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _restore():
    spec = importlib.util.spec_from_file_location("restore_backup", ROOT / "tools" / "backup_tools" / "restore_backup.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _bloat():
    spec = importlib.util.spec_from_file_location("bloat_audit", HERE / "bloat_audit.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _portal():
    spec = importlib.util.spec_from_file_location("portal_audit", HERE / "portal_audit.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _upkeep():
    spec = importlib.util.spec_from_file_location("upkeep_audit", HERE / "upkeep_audit.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


# Set by cmd_run from --dry-run. A dry run must write nothing anywhere: not SYSPASSRUN,
# and not the ledgers a check keeps for itself (the SYSQ* queue log, the recipe book's
# runs). Found 2026-12-17: the owner's first dry run recorded prq./dvq. rows.
DRY_RUN = False

CHECKS = {
    "PASS.WATCH": lambda root, now: check_watch(now),
    "PASS.PRQUEUE": lambda root, now: _upkeep().check_prqueue(root, now, record=not DRY_RUN),
    "PASS.DEVQUEUE": lambda root, now: _upkeep().check_devqueue(root, now, record=not DRY_RUN),
    "PASS.WORKTREE": lambda root, now: _upkeep().check_worktree(root, now),
    "PASS.SCHEMA.CHECK": lambda root, now: check_schemas(root),
    "PASS.GLOSSARY.CHECK": lambda root, now: check_glossary(root),
    "PASS.OPENITEMS": lambda root, now: check_open_items(root, now.astimezone().date()),
    "PASS.RECIPES.DAILY": lambda root, now: check_recipes(root, "daily", DRY_RUN),
    "PASS.RECIPES.WEEKLY": lambda root, now: check_recipes(root, "weekly", DRY_RUN),
    "PASS.MSG.CHECK": lambda root, now: check_messages(root),
    "PASS.TIER0": lambda root, now: _portal().check_tier0(root, now),
    "PASS.DOCS.LINKS": lambda root, now: _portal().check_links(root, now),
    "PASS.CLAIMS": lambda root, now: _claims().check_claims(root, now),
    "PASS.BLOAT": lambda root, now: _bloat().check_bloat(root, now),
    "PASS.TEMP": lambda root, now: check_temp(root, now),
    "PASS.LIVELINKS": lambda root, now: _live_links().check(root),
    "PASS.BACKUP.RESTORE": lambda root, now: _restore().check(exe=ENGINE and ENGINE.exe),
    "PASS.HANDOFFS": lambda root, now: check_handoffs(root, now),
}


# --------------------------------------------------------------------------
# jobs that run elsewhere: recorded, not run (concept phase P2)
# --------------------------------------------------------------------------
def task_runner(p: dict) -> str | None:
    """'task:<Task Scheduler name>' in RUNNER: the job has its own task (ruling P-c);
    the runner records what it saw and never runs it a second time."""
    r = p.get("RUNNER", "")
    return r[5:] if r.startswith("task:") else None


METRIC_MAX = 999_999_999.99  # SYSPASSRUN.METRIC is N(12,2)


def task_metric(res: int) -> str:
    """A task exit code as METRIC, or -1.00 when it does not fit the column.

    Task Scheduler reports a refused start as 0x800710E0 (2147946720). On 2026-12-26 that
    one value made the engine refuse the whole IMPORT, so none of that day's runs were
    recorded. SUMMARY always carries the full code."""
    return f"{res:.2f}" if abs(res) <= METRIC_MAX else "-1.00"


def mirror_task_runs(seen: dict, runs: list[dict], catalog: list[dict]) -> list[dict]:
    """One SYSPASSRUN row per watched job run not yet recorded, from what PASS.WATCH queried.

    RUN_ID is the pass id + the task's own last-run time, so the same run is never
    recorded twice however often the runner looks."""
    have = {r["RUN_ID"] for r in runs}
    ids = {p["PASS_ID"] for p in catalog if p["STATUS"] == "active"}
    by = {t["Name"]: t for t in seen.get("tasks") or []}
    out = []
    for w in seen.get("watch") or []:
        pid = w.get("PASS_ID", "")
        t = by.get(w["TASK"])
        if pid not in ids or not t or not t.get("Found") or not t.get("LastRun"):
            continue
        res = int(t.get("LastResult") or 0)
        last = dt.datetime.strptime(t["LastRun"], "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=dt.timezone.utc)
        if res in (SCHED_RUNNING, SCHED_NEVER_RAN) or last.year < 2001:
            continue
        run_id = f"{pid}-{tstamp(last)}"
        if run_id in have:
            continue
        codes = {int(c) for c in w.get("OK_CODES", "0").split(";") if c.strip()}
        verdict = "OK" if res == 0 else ("REVIEW" if res in codes else "FAIL")
        summary = f"recorded from Task Scheduler: {w['TASK']} exited {res}"
        if task_metric(res) == "-1.00":
            summary += f" (0x{res & 0xFFFFFFFF:08X})"
        if w.get("LOG_GLOB") and verdict != "FAIL":
            status, path, _ = (seen.get("log_reader") or newest_log_status)(w["LOG_GLOB"], w["LOG_REGEX"])
            if status != w.get("LOG_OK"):
                verdict = "FAIL"
            summary += f"; newest log {Path(path).name if path else '(none)'} status={status}"
        out.append({"RUN_ID": run_id, "PASS_ID": pid, "STARTED": tstamp(last), "ENDED": tstamp(last),
                    "HOST": host_name(), "RUN_BY": f"task:{w['TASK']}"[:40], "VERDICT": verdict,
                    "N_FIND": "0", "METRIC": task_metric(res), "DETAIL": "", "COMMIT": "", "SUMMARY": summary})
    return out


# --------------------------------------------------------------------------
# service calendar: git is the ledger for SERVICE passes
# --------------------------------------------------------------------------
class LedgerTooShallow(ValueError):
    pass


def read_calendar(path: Path = CALENDAR_CSV) -> dict[str, dt.date]:
    with path.open(encoding="utf-8", newline="") as fh:
        return {r["PASS_ID"]: dt.date.fromisoformat(r["FIRST_DUE"]) for r in csv.DictReader(fh)}


def git_ledger(root: Path, ref: str = "HEAD") -> dict[str, list[dict]]:
    """Every commit reachable from ref with a 'Pass: PASS.<ID>' line -> {pass id: [commits]}.

    A service pass ends in a PR that the owner merges (merge commits, ruleset: merge
    only), so the pass's own commit is on development once it lands. A shallow clone
    that does not reach LEDGER_START would make every pass look never-run, so it is
    refused with the fetch that fixes it."""
    def git(*a):
        r = subprocess.run(["git", "--no-optional-locks", "-C", str(root), *a], capture_output=True, text=True)
        if r.returncode != 0:
            raise ValueError(f"git {' '.join(a)} failed: {r.stderr.strip()[:200]}")
        return r.stdout
    if git("rev-parse", "--is-shallow-repository").strip() == "true":
        oldest = git("log", "--format=%cs", "--max-parents=0", ref).split() or \
            git("log", "--format=%cs", ref).split()[-1:]
        if not oldest or dt.date.fromisoformat(min(oldest)) > LEDGER_START:
            raise LedgerTooShallow(
                f"shallow clone does not reach {LEDGER_START}; run "
                f"git fetch --shallow-since={LEDGER_START - dt.timedelta(days=7)} origin development")
    out: dict[str, list[dict]] = {}
    fmt = "%H%x1f%cI%x1f%s%x1f%(trailers:key=" + TRAILER_KEY + ",valueonly,separator=%x2c)%x1e"
    text = git("log", ref, "-E", f"--grep=^{TRAILER_KEY}: PASS\\.", f"--format={fmt}")
    for rec in text.split("\x1e"):
        parts = rec.strip("\n").split("\x1f")
        if len(parts) != 4:
            continue
        sha, when, subj, ids = parts
        for pid in {i.strip() for i in ids.split(",") if i.strip()}:
            out.setdefault(pid, []).append({"sha": sha, "when": dt.datetime.fromisoformat(when), "subject": subj})
    return out


def service_due(catalog: list[dict], ledger: dict[str, list[dict]], cal: dict[str, dt.date],
                today: dt.date) -> list[dict]:
    """One row per active SERVICE pass, soonest due first. Never run: its calendar slot.
    Run: last landed + its cadence. A pass with no calendar slot is refused, not 'due now':
    the slot is what keeps six passes from all coming due on the same Monday."""
    rows = []
    order = list(cal)
    for p in catalog:
        if p["TIER"] != "SERVICE" or p["STATUS"] != "active":
            continue
        pid = p["PASS_ID"]
        if pid not in cal:
            raise ValueError(f"{pid} is an active SERVICE pass with no row in {CALENDAR_CSV.name}")
        done = sorted(ledger.get(pid, []), key=lambda c: c["when"])
        last = done[-1]["when"].astimezone().date() if done else None
        nd = next_due(p["CADENCE"], last) if last else cal[pid]
        rows.append({"PASS_ID": pid, "CADENCE": p["CADENCE"], "LAST": last,
                     "LAST_SHA": done[-1]["sha"][:9] if done else "", "NEXT_DUE": nd,
                     "DUE": nd is not None and nd <= today})
    rows.sort(key=lambda r: (r["NEXT_DUE"] or dt.date.max, order.index(r["PASS_ID"])))
    return rows


def pick_service(rows: list[dict], skip: set[str]) -> dict | None:
    """The weekly Claude service run does at most one pass: the most overdue one not
    already in an open PR."""
    return next((r for r in rows if r["DUE"] and r["PASS_ID"] not in skip), None)


def ledger_runs(ledger: dict[str, list[dict]], runs: list[dict], catalog: list[dict]) -> list[dict]:
    """SYSPASSRUN rows for landed service passes not yet recorded, so the run log on
    Grimwood holds the service passes too, not only the checks."""
    have = {r["RUN_ID"] for r in runs}
    ids = {p["PASS_ID"] for p in catalog if p["TIER"] == "SERVICE"}
    out = []
    for pid, commits in sorted(ledger.items()):
        if pid not in ids:
            continue
        for c in commits:
            run_id = f"{pid}-{tstamp(c['when'])}"
            if run_id in have:
                continue
            have.add(run_id)
            out.append({"RUN_ID": run_id, "PASS_ID": pid, "STARTED": tstamp(c["when"]),
                        "ENDED": tstamp(c["when"]), "HOST": host_name(), "RUN_BY": "pr",
                        "VERDICT": "OK", "N_FIND": "0", "METRIC": "0.00", "DETAIL": "",
                        "COMMIT": c["sha"][:9], "SUMMARY": c["subject"]})
    return out


def cmd_service_due(root: Path, catalog: list[dict], args, today: dt.date) -> int:
    try:
        ledger = git_ledger(root, args.ref)
    except LedgerTooShallow as e:
        print(f"passes: ERROR -- {e}")
        return 2
    rows = service_due(catalog, ledger, read_calendar(), today)
    if args.pick:
        r = pick_service(rows, set(args.skip or []))
        print(r["PASS_ID"] if r else "none")
        return 0
    if args.json:
        print(json.dumps([{**r, "LAST": str(r["LAST"] or ""), "NEXT_DUE": str(r["NEXT_DUE"] or "")}
                          for r in rows], indent=1))
        return 0
    print(f"passes: {len(rows)} scheduled service pass(es) as of {today} (ledger: {args.ref})")
    for r in rows:
        lv = f"{r['LAST']} {r['LAST_SHA']}" if r["LAST"] else "never run"
        print(f"  {'DUE ' if r['DUE'] else '    '}{r['PASS_ID']:<24} {r['CADENCE']:<10} "
              f"last {lv:<22} next {r['NEXT_DUE']}")
    return 0


# --------------------------------------------------------------------------
# findings (ruling P-d) and the OI promotion rule (ruling P-e)
# --------------------------------------------------------------------------
def merge_findings(old: list[dict], pass_id: str, new: list[dict], now: dt.datetime,
                   complete: bool = True) -> tuple[list[dict], list[dict]]:
    """-> (all rows, the findings to notify about: new ones, and old ones that just became FAIL).

    A finding not seen again is closed -- but only when the check COMPLETED. A check that
    raised proved nothing about its earlier findings, so they are kept as they were."""
    ts = tstamp(now)
    keep = [r for r in old if r["PASS_ID"] != pass_id]
    mine = {r["FIND_KEY"]: r for r in old if r["PASS_ID"] == pass_id}
    fresh = []
    for f in new:
        r = mine.pop(f["key"], None)
        if r and r["STATE"] != "closed":
            became_fail = r.get("SEVERITY") != "FAIL" and f["severity"] == "FAIL"
            r.update(SEVERITY=f["severity"], LAST_SEEN=ts, SEEN_RUNS=str(int(float(r["SEEN_RUNS"] or 0)) + 1),
                     TEXT=f["text"])
            if r["STATE"] == "open" and f["severity"] == "REVIEW" and int(r["SEEN_RUNS"]) >= OI_AFTER_RUNS:
                r["STATE"] = "oi-due"
            if became_fail:
                r["LINK"] = ""
                fresh.append(r)
        else:
            r = {"FIND_KEY": f["key"], "PASS_ID": pass_id, "SEVERITY": f["severity"], "FIRST_SEEN": ts,
                 "LAST_SEEN": ts, "SEEN_RUNS": "1", "STATE": "open", "LINK": "", "TEXT": f["text"]}
            fresh.append(r)
        keep.append(r)
    for r in mine.values():          # not seen this run: it cleared (if the check completed)
        if complete and r["STATE"] != "closed":
            r.update(STATE="closed", LAST_SEEN=ts)
        keep.append(r)
    # closed findings are kept 30 days for the record, then dropped
    cutoff = now - dt.timedelta(days=30)
    keep = [r for r in keep if not (r["STATE"] == "closed" and (parse_tstamp(r["LAST_SEEN"]) or now) < cutoff)]
    return keep, fresh


# --------------------------------------------------------------------------
# notify (FAIL only, and only when the finding is new)
# --------------------------------------------------------------------------
DELIVERED = ("bbs: posted", "email: sent", "bbs: DRY RUN", "email: DRY RUN")


def notify(root: Path, pass_id: str, fresh_fails: list[dict], args, lands: str = "") -> list[str]:
    """Send, and stamp each finding's LINK with the outcome. A FAIL nobody was told about
    stays 'notify-pending' and is sent again next run (Copilot review, PR 27)."""
    # A catalog row that lands on the BBS and does not name email is not e-mailed.
    email = args.notify_email and not ("bbs" in lands and "email" not in lands)
    if not fresh_fails or not (args.notify_bbs or email):
        return []
    sys.path.insert(0, str(root / "tools" / "reports"))
    import report_notify as rn
    head = f"{pass_id} FAIL: " + "; ".join(f["TEXT"] for f in fresh_fails)
    out = []
    if args.notify_bbs:
        out.append(rn.post_bbs(args.bbs_member, args.bbs_board, f"PASS FAIL {pass_id}",
                               ascii_only(one_line(head)), dry_run=args.dry_run))
    if email:
        body = (head + "\n\nSeen by tools/passes/run_passes.py on " + host_name()
                + ". Open findings: python tools/passes/run_passes.py status")
        out.append(rn.send_email(root, "[x64base alert] " + ascii_only(one_line(f"{pass_id} FAIL: {fresh_fails[0]['TEXT']}"))[:120],
                                 ascii_only(body), dry_run=args.dry_run))
    ok = any(line.startswith(DELIVERED) for line in out)
    for f in fresh_fails:
        f["LINK"] = "notified" if ok else "notify-pending"
    return out


# --------------------------------------------------------------------------
# lock: one runner at a time
# --------------------------------------------------------------------------
class RunLock:
    STALE_S = 2 * 3600

    def __init__(self, folder: Path):
        self.path = folder / ".runner.lock"

    def __enter__(self):
        self.path.parent.mkdir(parents=True, exist_ok=True)
        for _ in range(2):
            try:
                fd = os.open(self.path, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
                os.write(fd, f"{os.getpid()} {utcnow().isoformat()}\n".encode())
                os.close(fd)
                return self
            except FileExistsError:
                if time.time() - self.path.stat().st_mtime > self.STALE_S:
                    self.path.unlink(missing_ok=True)
                    continue
                raise OSError(f"another runner holds {self.path}")
        raise OSError(f"cannot take {self.path}")

    def __exit__(self, *exc):
        self.path.unlink(missing_ok=True)


# --------------------------------------------------------------------------
# commands
# --------------------------------------------------------------------------
def cmd_seed(store: Store, catalog: list[dict]) -> int:
    store.rebuild("SYSPASS", SYSPASS, catalog)
    back = store.read("SYSPASS", SYSPASS)
    if [r["PASS_ID"] for r in back] != [r["PASS_ID"] for r in catalog]:
        print("passes: FAIL -- SYSPASS does not read back equal to passes.csv")
        return 2
    print(f"passes: SYSPASS seeded, {len(back)} passes "
          f"({sum(1 for r in back if r['STATUS'] == 'active')} active)")
    return 0


def cmd_due(store: Store, catalog: list[dict], today: dt.date) -> int:
    runs = store.read("SYSPASSRUN", SYSPASSRUN)
    rows = due_table(catalog, runs, today)
    print(f"passes: {len(rows)} active pass(es) as of {today}")
    for r in rows:
        last = r["LAST"]
        lv = f"{last['VERDICT']} {last['STARTED']}" if last else "never run"
        nd = "now" if r["NEXT_DUE"] == dt.date.min else (r["NEXT_DUE"] or "on trigger")
        if r["TIER"] == "SERVICE":
            continue                     # listed below, from the git ledger
        print(f"  {'DUE ' if r['DUE'] else '    '}{r['PASS_ID']:<24} {r['TIER']:<8} {r['CADENCE']:<12} "
              f"last {lv:<26} next {nd}")
    try:
        srows = service_due(catalog, git_ledger(store.root), read_calendar(), today)
        print(f"passes: {len(srows)} scheduled service pass(es) (weekly Claude service run picks one)")
        for r in srows:
            lv = f"{r['LAST']} {r['LAST_SHA']}" if r["LAST"] else "never run"
            print(f"  {'DUE ' if r['DUE'] else '    '}{r['PASS_ID']:<24} SERVICE  {r['CADENCE']:<12} "
                  f"last {lv:<26} next {r['NEXT_DUE']}")
    except ValueError as e:
        print(f"passes: service calendar not read -- {e}")
    return 0


LAST_EXIT = "last_exit.txt"


def self_watch(store: Store, now: dt.datetime) -> list[dict]:
    """The runner watching itself, from a PERSISTED record of its previous completion.

    Task Scheduler cannot do it: while this runs, its own task is Running, and a
    running task is not a bad exit (Copilot review, PR 27). So main() writes
    last_exit.txt when it finishes, and this reads the previous one."""
    p = store.dir / LAST_EXIT
    if not p.is_file():
        return []
    try:
        code, when = p.read_text(encoding="ascii").split()[:2]
        ended = dt.datetime.fromisoformat(when)
    except (OSError, ValueError):
        return [{"key": "PASS.WATCH:pass-runner:record", "severity": "REVIEW",
                 "text": f"pass runner: unreadable {LAST_EXIT}"}]
    out = []
    if code == "2":
        out.append({"key": "PASS.WATCH:pass-runner:exit", "severity": "FAIL",
                    "text": f"pass runner: the previous run ended with a runner error at {ended:%Y-%m-%d %H:%M}Z "
                            f"(see {PASSES_DIR}/logs)"})
    age_h = (now - ended).total_seconds() / 3600
    if age_h > 50:
        out.append({"key": "PASS.WATCH:pass-runner:missed", "severity": "REVIEW",
                    "text": f"pass runner: previous run finished {age_h:.0f} h ago; a daily run was missed"})
    return out


def proposed_watch(root: Path, catalog: list[dict], now: dt.datetime) -> list[dict]:
    """The catalog watching itself (R155, 213.5): a pass proposed long ago and never built.
    A failure here is a finding of its own, so it cannot hide what PASS.WATCH found."""
    try:
        return _handoffs().check_proposed(root, catalog, now.astimezone().date())
    except (OSError, ValueError, subprocess.SubprocessError) as e:
        return [{"key": "PASS.WATCH:proposed:not-measured", "severity": "REVIEW",
                 "text": f"age of proposed passes not measured: {e}"}]


def cmd_run(store: Store, catalog: list[dict], args) -> int:
    global DRY_RUN, ENGINE
    DRY_RUN = bool(args.dry_run)
    ENGINE = store
    root = store.root
    now = utcnow()
    by_id = {p["PASS_ID"]: p for p in catalog}
    if args.due:
        runs = store.read("SYSPASSRUN", SYSPASSRUN)
        ids = [r["PASS_ID"] for r in due_table(catalog, runs, now.astimezone().date())
               if r["DUE"] and r["TIER"] == "CHECK" and not task_runner(by_id[r["PASS_ID"]])]
    else:
        ids = args.ids
    if not ids:
        print("passes: nothing due")
        return 0
    task_ids = [i for i in ids if i in by_id and task_runner(by_id[i])]
    if task_ids:
        print(f"passes: {task_ids} run as their own scheduled task; PASS.WATCH records them")
        ids = [i for i in ids if i not in task_ids]
    unknown = [i for i in ids if i not in by_id]
    if unknown:
        print(f"passes: unknown pass(es) {unknown}")
        return 2
    findings = store.read("SYSPASSFIND", SYSPASSFIND)
    run_rows, rank = [], 0
    head = git_head(root)
    for pid in ids:
        started = utcnow()
        if pid not in CHECKS:
            verdict, metric, summary, finds = "SKIPPED", 0.0, \
                f"{by_id[pid]['TIER']} pass has no script check; it is claimed and recorded by its runner", []
        else:
            complete = True
            try:
                verdict, metric, summary, finds = CHECKS[pid](root, started)
            except Exception as e:      # a broken check is a FAIL of that check, not of the runner
                complete = False
                verdict, metric, summary = "FAIL", 0.0, f"check raised {type(e).__name__}: {e}"
                finds = [{"key": f"{pid}:runner-error", "severity": "FAIL", "text": summary}]
            if pid == "PASS.WATCH" and complete:
                finds += self_watch(store, started) + proposed_watch(root, catalog, started)
                verdict = worst([verdict] + [f["severity"] for f in finds])
        if pid not in CHECKS:
            complete = True
        findings, fresh = merge_findings(findings, pid, finds, started, complete=complete)
        if not complete:                 # the runner-error row is the only one this run can speak for
            fresh = [r for r in fresh if r["FIND_KEY"] == f"{pid}:runner-error"]
        pending = [r for r in findings if r["PASS_ID"] == pid and r["STATE"] != "closed"
                   and r["SEVERITY"] == "FAIL" and r.get("LINK") == "notify-pending" and r not in fresh]
        fresh += pending
        rank = max(rank, RANK[verdict])
        run_rows.append({"RUN_ID": f"{pid}-{tstamp(started)}", "PASS_ID": pid, "STARTED": tstamp(started),
                         "ENDED": tstamp(utcnow()), "HOST": host_name(), "RUN_BY": "script",
                         "VERDICT": verdict, "N_FIND": str(len(finds)), "METRIC": f"{metric:.2f}",
                         "DETAIL": f"{DATA_REL.as_posix()}/{PASSES_DIR}/SYSPASSFIND", "COMMIT": head,
                         "SUMMARY": summary[:4000]})
        print(f"passes: {pid} {verdict} -- {summary}")
        for f in finds:
            print(f"    [{f['severity']}] {f['text']}")
        for line in notify(root, pid, [r for r in fresh if r["SEVERITY"] == "FAIL"], args,
                           by_id[pid]["LANDS"]):
            print(f"    {line}")
    if args.due or "PASS.WATCH" in ids:
        known = runs if args.due else store.read("SYSPASSRUN", SYSPASSRUN)
        extra = mirror_task_runs(WATCH_SEEN, known + run_rows, catalog) if "PASS.WATCH" in ids else []
        try:
            extra += ledger_runs(git_ledger(root), known + run_rows + extra, catalog)
        except ValueError as e:          # the service ledger is a record, not a check
            print(f"passes: service ledger not read -- {e}")
        for r in extra:
            print(f"passes: recorded {r['RUN_ID']} {r['VERDICT']} -- {r['SUMMARY'][:120]}")
        run_rows += extra
    if args.dry_run:
        print("passes: DRY RUN -- nothing written")
        return EXIT[rank]
    store.append("SYSPASSRUN", SYSPASSRUN, run_rows)
    store.rebuild("SYSPASSFIND", SYSPASSFIND, findings)
    oi = [r for r in findings if r["STATE"] == "oi-due"]
    if oi:
        print(f"passes: {len(oi)} REVIEW finding(s) seen {OI_AFTER_RUNS}+ runs in a row are ready to become "
              f"OI rows (ruling P-e; a person or agent adds them on a branch):")
        for r in oi:
            print(f"    {r['FIND_KEY']}: {r['TEXT'][:160]}")
    return EXIT[rank]


def cmd_record(store: Store, catalog: list[dict], args) -> int:
    if args.pass_id not in {p["PASS_ID"] for p in catalog}:
        print(f"passes: unknown pass {args.pass_id}")
        return 2
    now = utcnow()
    row = {"RUN_ID": f"{args.pass_id}-{tstamp(now)}", "PASS_ID": args.pass_id,
           "STARTED": tstamp(now - dt.timedelta(seconds=args.seconds)), "ENDED": tstamp(now),
           "HOST": host_name(), "RUN_BY": args.run_by, "VERDICT": args.verdict,
           "N_FIND": str(args.findings), "METRIC": f"{args.metric:.2f}", "DETAIL": args.detail,
           "COMMIT": git_head(store.root), "SUMMARY": args.summary}
    store.append("SYSPASSRUN", SYSPASSRUN, [row])
    print(f"passes: recorded {row['RUN_ID']} {args.verdict}")
    return 0


def cmd_status(store: Store, catalog: list[dict], today: dt.date) -> int:
    cmd_due(store, catalog, today)
    finds = [f for f in store.read("SYSPASSFIND", SYSPASSFIND) if f["STATE"] != "closed"]
    print(f"passes: {len(finds)} open finding(s)")
    for f in sorted(finds, key=lambda f: (-RANK.get(f["SEVERITY"], 0), f["FIND_KEY"])):
        print(f"  [{f['SEVERITY']}] {f['STATE']:<7} first {f['FIRST_SEEN']} x{f['SEEN_RUNS']}  {f['TEXT'][:150]}")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--exe", default="dottalkpp/bin/dottalkpp.exe", help="relative to --root, or absolute")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("seed")
    sub.add_parser("due")
    sub.add_parser("status")
    r = sub.add_parser("run")
    r.add_argument("ids", nargs="*")
    r.add_argument("--due", action="store_true", help="every active CHECK that is due")
    r.add_argument("--notify-bbs", action="store_true")
    r.add_argument("--notify-email", action="store_true")
    r.add_argument("--bbs-member", default="member.svc.passes")
    r.add_argument("--bbs-board", default="board.notice")
    r.add_argument("--dry-run", action="store_true", help="run the checks; append no run row, keep findings as they were, send nothing")
    sd = sub.add_parser("service-due", help="the SERVICE calendar from the git ledger (no engine needed)")
    sd.add_argument("--ref", default="HEAD", help="where to read the ledger, e.g. origin/development")
    sd.add_argument("--pick", action="store_true", help="print only the one pass to do now, or 'none'")
    sd.add_argument("--skip", nargs="*", help="pass ids already in an open PR")
    sd.add_argument("--json", action="store_true")
    rec = sub.add_parser("record")
    rec.add_argument("pass_id")
    rec.add_argument("--verdict", required=True, choices=VERDICTS)
    rec.add_argument("--summary", required=True)
    rec.add_argument("--run-by", default="script")
    rec.add_argument("--metric", type=float, default=0.0)
    rec.add_argument("--findings", type=int, default=0)
    rec.add_argument("--detail", default="")
    rec.add_argument("--seconds", type=int, default=0, help="how long the run took")
    a = ap.parse_args(argv)
    root = a.root.resolve()
    if a.cmd == "service-due":          # read-only, no engine, no lock: runs in a cloud clone
        try:
            return cmd_service_due(root, read_catalog(), a, dt.date.today())
        except (OSError, ValueError) as exc:
            print(f"passes: ERROR -- {exc}")
            return 2
    exe = Path(a.exe) if Path(a.exe).is_absolute() else root / a.exe
    store = Store(root, exe)
    if a.cmd in ("run", "record") and not getattr(a, "dry_run", False):
        # A scheduled run has no console (pythonw). Keep what it printed, notification
        # outcomes included, beside the tables (Copilot review, PR 27). 60 days kept.
        logs = store.dir / "logs"
        logs.mkdir(parents=True, exist_ok=True)
        for old in sorted(logs.glob("run_*.log"))[:-60]:
            old.unlink(missing_ok=True)
        sys.stdout = Tee(sys.stdout, logs / f"run_{dt.date.today():%Y%m%d}.log")
    rc = 2
    try:
        rc = _main(a, store)
        return rc
    finally:
        if a.cmd == "run" and not getattr(a, "dry_run", False):
            try:
                (store.dir / LAST_EXIT).write_text(f"{rc} {utcnow().isoformat()}\n", encoding="ascii")
            except OSError:
                pass


class Tee:
    def __init__(self, stream, path: Path):
        self.stream, self.fh = stream, path.open("a", encoding="utf-8")
        self.fh.write(f"\n== {utcnow().isoformat()} {' '.join(sys.argv[1:])}\n")

    def write(self, s):
        if self.stream is not None:
            try:
                self.stream.write(s)
            except (OSError, ValueError, AttributeError):
                pass
        self.fh.write(s)
        self.fh.flush()

    def flush(self):
        if self.stream is not None:
            try:
                self.stream.flush()
            except (OSError, ValueError, AttributeError):
                pass


def _main(a, store: Store) -> int:
    try:
        catalog = read_catalog()
        with RunLock(store.dir):
            if a.cmd != "seed":
                store.rebuild("SYSPASS", SYSPASS, catalog)      # the table always equals its CSV
            today = dt.date.today()
            if a.cmd == "seed":
                return cmd_seed(store, catalog)
            if a.cmd == "due":
                return cmd_due(store, catalog, today)
            if a.cmd == "status":
                return cmd_status(store, catalog, today)
            if a.cmd == "run":
                return cmd_run(store, catalog, a)
            return cmd_record(store, catalog, a)
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        print(f"passes: ERROR -- {exc}")
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
