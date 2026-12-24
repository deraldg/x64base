#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: the shared queue method (dependency order, append-only ledger CSVs rebuilt into x64 tables, text/Markdown output) used by every house queue
# project: project.coordination
# lane: AIF-208
# owner: member.derald
# status: candidate
# entry: imported by tools/git/pr_queue.py and tools/git/dev_queue.py
# invoked_by: tools/git/pr_queue.py, tools/git/dev_queue.py, tools/passes/upkeep_audit.py
"""
The one queue method for every queue, all in x64base (OI-095, owner ask
2026-12-16 PT: "we should also use the methodolgy for other queues too like
a features queue, dev queue etc" and "all in x64base").

Split out of tools/git/pr_queue.py (the PR merge-order queue, AIF-082) with
no change in behaviour, so a second queue (the dev queue, OI-095 Q1) reuses
the same code instead of a copy. Rulings DQ-a..DQ-h, approved 2026-12-16 PT.

What is shared
  topo_order    dependency order: an item waits for every item it depends on
                that is still in the queue; among the free ones the sort key
                decides (the PR queue: oldest first); a cycle is reported, not
                hidden.
  Ledger        the dated history of a queue: append-only log CSVs in
                dottalkpp/data/metadata/reports (gitignored, machine-local),
                rebuilt into x64 tables by a DOTSCRIPT seed, and `check`
                reads the tables back through SQLSEL and compares them with
                the CSVs. Same shape as SYSCONTRACTCHG
                (tools/reports/contract_change_log.py).
  SYSQ          the one ledger every house queue records into: SYSQRUN,
                SYSQITEM, SYSQDONE keyed by QUEUE (dev, pr), one lock.
  render_text / render_markdown
                the queue as a fixed-width table or a Markdown table.

What stays in each queue's own script: where its items come from (GitHub
for PRs), its states and reasons, and its row layout.

Stdlib only.
"""
from __future__ import annotations

import csv
import importlib.util
import os
import re
import subprocess
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable, Hashable, Iterable

HERE = Path(__file__).resolve().parent
DEFAULT_ROOT = HERE.parents[1]
DATA_REL = Path("dottalkpp") / "data"
REPORTS_REL = DATA_REL / "metadata" / "reports"
DEFAULT_EXE = "dottalkpp/bin/dottalkpp.exe"


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


# ------------------------------------------------------------------ ordering

def topo_order(keys: Iterable[Hashable], deps_of: Callable[[Hashable], Iterable[Hashable]],
               sort_key: Callable[[Hashable], tuple]) -> tuple[list, list]:
    """Order keys so each comes after the keys it depends on.

    deps_of(k): what k depends on; a dependency that is not in keys is ignored
    here (the caller decides what a missing or finished dependency means).
    sort_key(k): the tie-break among the keys that are free to go next.
    Returns (ordered, cyclic): `ordered` holds every key that could be placed;
    `cyclic` the rest (a dependency cycle, or waiting on one), in sort-key
    order. The caller places them after `ordered`, usually as BLOCKED.
    """
    remaining = set(keys)
    deps = {k: list(deps_of(k)) for k in remaining}
    ordered: list = []
    while remaining:
        free = [k for k in remaining if not any(d in remaining for d in deps[k])]
        if not free:
            return ordered, sorted(remaining, key=sort_key)
        nxt = min(free, key=sort_key)
        ordered.append(nxt)
        remaining.discard(nxt)
    return ordered, []


# -------------------------------------------------------------------- ledger

class FileLock:
    """O_EXCL lock file beside the CSVs: two runs (a scheduled pass and a hand
    run) may meet."""

    def __init__(self, path: Path, wait: float = 120.0):
        self.path = path
        self.wait = wait

    def __enter__(self):
        deadline = time.monotonic() + self.wait
        while True:
            try:
                fd = os.open(self.path, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
                os.write(fd, str(os.getpid()).encode("ascii"))
                os.close(fd)
                return self
            except FileExistsError:
                if time.monotonic() > deadline:
                    raise TimeoutError(f"{self.path} held for {self.wait:.0f}s; remove it if no run is active")
                time.sleep(0.5)

    def __exit__(self, *exc):
        try:
            self.path.unlink()
        except OSError:
            pass


def read_csv(path: Path, cols: list[str]) -> list[dict]:
    with path.open(encoding="ascii", newline="") as fh:
        r = csv.DictReader(fh)
        if r.fieldnames != cols:
            raise ValueError(f"{path.name}: header {r.fieldnames} != {cols}")
        return [dict(row) for row in r]


def upgrade_csv(path: Path, cols: list[str]) -> bool:
    """A log CSV whose header is an older column list (every old column still in
    `cols`) is rewritten with the new header, new columns blank. True if rewritten.
    Any other header is refused: the file is not this ledger's."""
    with path.open(encoding="ascii", newline="") as fh:
        r = csv.DictReader(fh)
        old = r.fieldnames or []
        if old == cols:
            return False
        if not set(old) <= set(cols):
            raise ValueError(f"{path.name}: header {old} is not an older form of {cols}")
        rows = [dict(row) for row in r]
    tmp = path.with_suffix(path.suffix + ".upgrade")
    with tmp.open("w", encoding="ascii", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=cols, lineterminator="\n", restval="")
        w.writeheader()
        w.writerows(rows)
    os.replace(tmp, path)
    return True


def run_stamp(prefix: str, stamp, taken: set[str], width: int = 24) -> tuple[str, object]:
    """A RUN_ID '<prefix>.YYYYMMDDTHHMMSS' not in `taken`: two runs in the same
    second move the later one on a second (DQ-0034). Returns (run_id, stamp)."""
    import datetime as _dt
    while True:
        rid = f"{prefix}.{stamp.strftime('%Y%m%dT%H%M%S')}"[:width]
        if rid not in taken:
            return rid, stamp
        stamp += _dt.timedelta(seconds=1)


def append_csv(path: Path, cols: list[str], rows: list[dict]) -> None:
    with path.open("a", encoding="ascii", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=cols, lineterminator="\n")
        for r in rows:
            w.writerow(r)


def resolve_exe(root: Path, exe: str | None) -> Path:
    p = Path(exe or DEFAULT_EXE)
    return p if p.is_absolute() else root / p


@dataclass
class Ledger:
    """One queue's history: (table, log CSV, columns) triples rebuilt by a seed.

    name        short name, used for the work folder and the lock
    tables      ((TABLE, CSV_NAME, [COLS]), ...) in seed order
    seed_rel    the DOTSCRIPT that creates the tables and IMPORTs the CSVs
    import_tag  the text every IMPORT line of the seed shares after
                "metadata/reports/" ("SYSQ"), used to count
                the imported rows
    width       C-field widths; IMPORT truncates a wider value WITHOUT a
                warning (SYSACCOMP finding, 2026-12-10), so clean() cuts first
    numeric     N columns (compared as integers by check)
    dates       D columns (YYYYMMDD, the only form IMPORT takes)
    """
    name: str
    tables: tuple
    seed_rel: Path
    import_tag: str
    width: dict = field(default_factory=dict)
    numeric: set = field(default_factory=set)
    dates: set = field(default_factory=set)
    log_rel: Path = REPORTS_REL
    lock_name: str = ""

    @property
    def work_rel(self) -> Path:
        return DATA_REL / "tmp" / self.name

    def lock(self, root: Path, wait: float = 120.0) -> FileLock:
        return FileLock(root / self.log_rel / (self.lock_name or f".{self.name}.lock"), wait)

    def clean(self, col: str, value) -> str:
        """ASCII, one line, no '|' (the SQLSEL column separator), cut to the width."""
        s = "" if value is None else str(value)
        s = s.encode("ascii", "replace").decode("ascii")
        s = re.sub(r"\s+", " ", s).replace("|", "/").strip()
        w = self.width.get(col)
        return s[:w].rstrip() if w else s

    def ensure_csvs(self, root: Path) -> None:
        """Create missing log CSVs; upgrade one written before columns were added."""
        d = root / self.log_rel
        d.mkdir(parents=True, exist_ok=True)
        for _, name, cols in self.tables:
            p = d / name
            if not p.exists():
                with p.open("w", encoding="ascii", newline="") as fh:
                    csv.writer(fh, lineterminator="\n").writerow(cols)
            else:
                upgrade_csv(p, cols)

    def read(self, root: Path, csv_name: str) -> list[dict]:
        cols = next(c for _, n, c in self.tables if n == csv_name)
        return read_csv(root / self.log_rel / csv_name, cols)

    def append(self, root: Path, csv_name: str, rows: list[dict]) -> None:
        cols = next(c for _, n, c in self.tables if n == csv_name)
        append_csv(root / self.log_rel / csv_name, cols, rows)

    def run_engine(self, root: Path, exe: Path, script_text: str, name: str) -> str:
        work = root / self.work_rel
        work.mkdir(parents=True, exist_ok=True)
        script = work / f"{name}.dts"
        script.write_text(script_text, encoding="ascii", newline="\r\n")
        r = subprocess.run([str(exe), "--script", str(script.resolve())], cwd=root / DATA_REL,
                           capture_output=True, timeout=600)
        text = (r.stdout + r.stderr).decode("utf-8", "replace")
        (work / f"{name}.log").write_text(text, encoding="utf-8")
        return text

    def rebuild(self, root: Path, exe: Path, run_engine=None) -> tuple[int, str]:
        """Rebuild the tables from the CSVs; the imported counts must equal the CSV rows."""
        if not exe.exists():
            return 2, f"rebuild: no engine at {exe}; the CSVs are current, the tables are not"
        run_engine = run_engine or self.run_engine
        self.ensure_csvs(root)
        n = len(self.tables)
        with self.lock(root):
            text = run_engine(root, exe, f"DOTSCRIPT {(root / self.seed_rel).resolve().as_posix()}\nQUIT\n",
                              "rebuild")
            want = [len(read_csv(root / self.log_rel / name, cols)) for _, name, cols in self.tables]
        rel = self.log_rel.relative_to(DATA_REL).as_posix()
        got = [int(m) for m in re.findall(rf"Imported (\d+) records from {re.escape(rel)}/"
                                          rf"{re.escape(self.import_tag)}", text)]
        log = (self.work_rel / "rebuild.log").as_posix()
        done = lambda counts: "rebuild: " + ", ".join(
            f"{t} {c} rows" for (t, _, _), c in zip(self.tables, counts))
        if len(got) != n:
            # an empty CSV may import nothing and say so differently
            if want == [0] * n or (len(got) < n and 0 in want):
                got_full = []
                it = iter(got)
                for w in want:
                    got_full.append(0 if w == 0 else next(it, -1))
                if got_full == want:
                    return 0, done(want)
            return 2, f"rebuild: expected {n} IMPORT lines, saw {len(got)} (log: {log})"
        if got != want:
            return 2, f"rebuild: imported {got}, the CSVs hold {want} (log: {log})"
        return 0, done(got)

    def dts_read(self) -> str:
        rel = self.log_rel.relative_to(DATA_REL).as_posix()
        out = ["SET TALK OFF", f"SETPATH DBF {rel}"]
        for table, _, cols in self.tables:
            out += ["WORKSPACE CLOSE", "SELECT 0", f"USE {table}",
                    f"SQLSEL SELECT {', '.join(cols)} FROM {table}"]
        out += ["WORKSPACE CLOSE", "QUIT", ""]
        return "\n".join(out)

    def norm(self, rows: list[dict], cols: list[str]) -> list[tuple]:
        out = []
        for r in rows:
            n = []
            for c in cols:
                v = (r.get(c) or "").strip()
                if c in self.dates:
                    v = v.replace("-", "").replace("/", "")
                if c in self.numeric and v:
                    v = str(int(float(v)))
                n.append(v)
            out.append(tuple(n))
        return sorted(out)

    def check(self, root: Path, exe: Path, from_log: Path | None = None,
              run_engine=None) -> tuple[int, list[str]]:
        """The tables, read back through SQLSEL, equal the CSVs."""
        acc = load_module("accomplishments", HERE.parent / "fullstack_docs" / "accomplishments.py")
        run_engine = run_engine or self.run_engine
        try:
            text = from_log.read_text(encoding="utf-8") if from_log else \
                run_engine(root, exe, self.dts_read(), "read")
        except (OSError, subprocess.SubprocessError) as exc:
            return 2, [f"tables unreadable: {exc}"]
        errs = []
        for table, name, cols in self.tables:
            want = read_csv(root / self.log_rel / name, cols)
            try:
                got = acc.parse_select(text, cols)
            except ValueError as exc:
                if not want:
                    continue
                return 2, [f"{table} unreadable: {exc}"]
            if self.norm(got, cols) != self.norm(want, cols):
                errs.append(f"{table} ({len(got)} rows) differs from {name} ({len(want)} rows); run rebuild")
        return (1 if errs else 0), errs


# ------------------------------------------------- the house queue ledger
# Every house queue records into ONE set of x64 tables keyed by QUEUE (ruling
# DQ-e): the dev queue ("dev", tools/git/dev_queue.py) and the PR merge-order
# queue ("pr", tools/git/pr_queue.py; moved off SYSPRQ* in step Q4). Columns that
# only one queue fills stay blank for the other. Seed: SYSQ_SEED_v1.dts.

SYSQ_RUN_CSV = "SYSQRUN_LOG_v1.csv"
SYSQ_ITEM_CSV = "SYSQITEM_LOG_v1.csv"
SYSQ_DONE_CSV = "SYSQDONE_LOG_v1.csv"
SYSQ_RUN_COLS = ["RUN_ID", "QUEUE", "RUN_DATE", "RUN_TS", "OPEN_N", "READY_N", "NEXT_ITEM", "DONE_N",
                 "REPO"]
SYSQ_ITEM_COLS = ["RUN_ID", "QUEUE", "POS", "ITEM", "KIND", "LANE", "PRIORITY", "SIZE", "STATE",
                  "OWNER", "DEPENDS", "RAISED", "WHY", "TITLE", "REF", "BASE", "CHECKS", "SHARED"]
SYSQ_DONE_COLS = ["QUEUE", "ITEM", "OUTCOME", "DONE_DATE", "LAST_POS", "LAST_STATE", "IN_ORDER",
                  "RUN_ID", "TITLE", "OWNER", "REF", "DONE_TS", "SHA", "AT_MERGE", "AT_WHY"]
# The widths in the seed script; IMPORT truncates a wider value without a warning.
SYSQ_WIDTH = {"RUN_ID": 24, "QUEUE": 8, "RUN_TS": 25, "NEXT_ITEM": 10, "ITEM": 10, "KIND": 10,
              "LANE": 10, "PRIORITY": 2, "SIZE": 1, "STATE": 8, "OWNER": 16, "DEPENDS": 60,
              "WHY": 200, "TITLE": 120, "OUTCOME": 8, "LAST_STATE": 8, "IN_ORDER": 3,
              "REPO": 40, "REF": 80, "BASE": 40, "CHECKS": 8, "SHARED": 40, "DONE_TS": 25, "SHA": 12,
              "AT_MERGE": 3, "AT_WHY": 120}
SYSQ = Ledger(name="sysq",
              tables=(("SYSQRUN", SYSQ_RUN_CSV, SYSQ_RUN_COLS), ("SYSQITEM", SYSQ_ITEM_CSV, SYSQ_ITEM_COLS),
                      ("SYSQDONE", SYSQ_DONE_CSV, SYSQ_DONE_COLS)),
              seed_rel=DATA_REL / "scripts" / "metadata" / "SYSQ_SEED_v1.dts",
              import_tag="SYSQ", width=SYSQ_WIDTH,
              numeric={"OPEN_N", "READY_N", "DONE_N", "POS", "LAST_POS"},
              dates={"RUN_DATE", "RAISED", "DONE_DATE"}, lock_name=".sysq.lock")


# -------------------------------------------------------------------- output

def render_text(head: list[str], rows: list[list[str]], width: int = 60) -> str:
    rows = [[c if len(c) <= width else c[: width - 3] + "..." for c in r] for r in rows]
    widths = [max(len(head[i]), *(len(r[i]) for r in rows)) if rows else len(head[i])
              for i in range(len(head))]
    line = lambda r: "  ".join(c.ljust(widths[i]) for i, c in enumerate(r)).rstrip()
    out = [line(head), line(["-" * w for w in widths])]
    out += [line(r) for r in rows]
    return "\n".join(out)


def render_markdown(head: list[str], rows: list[list[str]]) -> str:
    esc = lambda s: s.replace("|", "\\|")
    out = ["| " + " | ".join(head) + " |", "|" + "---|" * len(head)]
    for r in rows:
        out.append("| " + " | ".join(esc(c) for c in r) + " |")
    return "\n".join(out)
