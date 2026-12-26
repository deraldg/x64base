#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: benchmarks
# layer: tool
# owns: the benchmark recipe book runner: recipe catalog, one cook per recipe, results ledger, compare
# project: project.x64base.runtime
# lane: AIF-207
# owner: member.derald
# status: candidate
# entry: python tools/recipes/run_recipe.py list
"""run_recipe.py -- the benchmark recipe book (AIF-207): list, show, run, compare, status, seed, import, cards.

A RECIPE is one row of tools/recipes/recipes.csv: which data set and scale, which engine path,
flavor and parallel setting, which oracle, how many repeats, which tier. Cooking a recipe runs
the steps the family's bundle already owns (one adapter per family: tpch, tpcds, tpcc, tpce,
chinook, psap, cascade, sqld; for TPC-H that is tpch_bundle.py gen and oracle, or tpch_sf_per_query.py
at scale factor 1) and writes the result to two x64 tables you can read
with SQLSEL. Plan, prior art and the owner's rulings R-a..R-l (all as proposed, 2026-12-16 PT):
docs/maintenance/lanes/benchmark_recipes/BENCHMARK_RECIPE_BOOK_PLAN_V1.md

  list [--tier T]        the catalog (read from the CSV, the reviewable source)
  show ID                one recipe card and the exact commands a cook runs
  run ID... | --tier T   cook; --milestone is required for milestone recipes; --dry-run plans only
  compare A B            item by item; A and B are run ids, or 'last' / 'prev' with --recipe
  status                 last cook per recipe
  seed                   rebuild SYSRECIPE from the CSV (every run does this too)
  cards [--write|--check]  the recipe cards of the user manual (docs/manuals/user/benchmark-recipes.md)
  import ID --from DIR --exe-sha SHA   older evidence (one repeat's files) into the ledger as a run

Tables (x64, in dottalkpp/data/bench/, gitignored, ruling R-i): SYSRECIPE (rebuilt from the CSV),
SYSBENCHRUN (one row per cook, append-only), SYSBENCHITEM (one row per query per repeat).
Raw reports stay in dottalkpp/data/bench/runs/<run id>/. They are written through the engine with
the Store of tools/passes/run_passes.py (shared code, ruling R-c).

Rules this runner enforces, each one a trap already paid for:
  - the engine is always a staged copy (dottalkpp/bench_engine/) with its SHA-256 recorded, never
    datarun (2026-12-10: the datarun path ran 4-7x slower through an AppCompat shim) and never a
    bin exe another process holds (2026-12-16: a stale exe ran a check);
  - milestone recipes refuse to cook without --milestone (owner rule 2026-12-15: small scale
    factors day to day, large ones only at milestones);
  - one cook at a time (2026-12-12: two checks on one data root collided);
  - an EXTERNAL kit (EGen) must live outside every git work tree (TPC EULA);
  - a wrong answer is FAIL; slower than the band is REVIEW with the four questions, never FAIL.

Exit codes: 0 all OK, 3 a REVIEW, 4 a FAIL, 2 the runner itself failed.
These are TPC-derived numbers, never TPC results.
"""

from __future__ import annotations

import argparse
import csv
import datetime as dt
import glob
import hashlib
import json
import os
import platform
import re
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DATA = ROOT / "dottalkpp" / "data"
BENCH = DATA / "bench"
STAGE = ROOT / "dottalkpp" / "bench_engine"     # one level under dottalkpp/: the engine finds data/
CATALOG_CSV = HERE / "recipes.csv"
TPCH = DATA / "systems" / "tpch_derived"

sys.path.insert(0, str(ROOT / "tools" / "passes"))
import run_passes as rp  # noqa: E402  (Store, widths, CSV, T stamps: shared code, ruling R-c)

TIERS = ("daily", "weekly", "milestone", "manual")
PATHS = {"tpch": ("sqlsel", "sqlsel-per-query"), "tpcds": ("sqlsel",), "tpcc": ("engine-pipe", "odbc"),
         "tpce": ("sqlsel",), "chinook": ("sqlsel",), "northwind": ("sqlsel",), "psap": ("sqlsel",), "cascade": ("sqlsel",),
         "sqld": ("js-client",)}
ORACLES = ("duckdb", "sqlite", "none")
EXIT = {"OK": 0, "REVIEW": 3, "FAIL": 4}
NOISE_FLOOR_MS = 20.0      # items faster than this on both sides are never flagged (timer noise)
SMOKE_TOTAL_MS = 1000.0    # a run whose compared total is under this on both sides is never REVIEW


def review_call(c: dict, ora: dict, band: float) -> tuple[bool, str]:
    """Is a compare a REVIEW? (R4, after Grimwood 2026-12-16 3:09 PM PT: a back-to-back run with the
    same engine came back 15-60% slower on 7 of 8 recipes while the oracles slowed as well.)
    - Smoke-size runs (compared total under SMOKE_TOTAL_MS on both sides) are never REVIEW: at
      that size the machine's own jitter is bigger than the band.
    - The oracle ran on the same machine at the same time, so it is the load meter: when it slowed
      too, its slowdown is taken off the engine's before the band is applied."""
    eng = c["total_change"]
    if max(c["total_old"], c["total_new"]) < SMOKE_TOTAL_MS:
        return False, (f"engine {eng:+.1f}%, but under {SMOKE_TOTAL_MS / 1000:g} s in all: smoke size, not judged"
                       if eng > band else "")
    o = ora["total_change"] if ora.get("total_old") else 0.0
    adj = eng - max(0.0, o)
    if adj > band:
        return True, (f"slower by {eng:+.1f}%" + (f" (oracle {o:+.1f}% on the same machine, so {adj:+.1f}% is the engine's)"
                                                  if o > 0 else "") + f", band {band:g}%")
    if eng > band:
        return False, f"engine {eng:+.1f}% but the oracle {o:+.1f}%: the machine was slower, not judged"
    return False, ""

# (field, type, width). An N width may carry decimals ("12,3"): run_passes formats it as N(12,3).
SYSRECIPE = [("RECIPE_ID", "C", 40), ("VERSION", "N", "4"), ("FAMILY", "C", 12), ("TITLE", "C", 80),
             ("SCALE", "C", 60), ("SEED", "C", 12), ("PATH", "C", 20), ("FLAVOR", "C", 10),
             ("PARALLEL", "C", 6), ("ORACLE", "C", 10), ("ORA_THRDS", "C", 20), ("REPEATS", "N", "3"),
             ("TIMEOUT_S", "N", "6"), ("BAND_PCT", "N", "5,1"), ("TIER", "C", 10), ("EST_MIN", "N", "6"),
             ("EXTERNAL", "C", 120), ("STATUS", "C", 10), ("NOTES", "C", 160)]
SYSBENCHRUN = [("RUN_ID", "C", 60), ("RECIPE_ID", "C", 40), ("RECIPE_VER", "N", "4"), ("STARTED", "T", 0),
               ("ENDED", "T", 0), ("HOST", "C", 20), ("OS", "C", 20), ("CORES", "N", "4"),
               ("EXE_SHA", "C", 64), ("COMMIT", "C", 12), ("ENGINE_VER", "C", 60), ("FLAVOR", "C", 10),
               ("PARALLEL", "C", 6), ("ORACLE", "C", 10), ("ORACLE_VER", "C", 30), ("REPEATS", "N", "3"),
               ("N_ITEMS", "N", "5"), ("N_PASS", "N", "5"), ("N_FAIL", "N", "5"), ("N_GAP", "N", "5"),
               ("N_ERROR", "N", "5"), ("ENGINE_S", "N", "12,3"), ("ORACLE_S", "N", "12,3"),
               ("VERDICT", "C", 8), ("BASE_RUN", "C", 60), ("RUN_DIR", "C", 120), ("NOTE", "M", 0)]
SYSBENCHITEM = [("RUN_ID", "C", 60), ("ITEM", "C", 40), ("REPEAT", "N", "3"), ("VERDICT", "C", 10),
                ("ROWS", "N", "9"), ("ENGINE_MS", "N", "12,1"), ("ORACLE_MS", "N", "12,1"),
                ("PEAK_MB", "N", "10,1"), ("WHY", "C", 120)]
CSV_TO_TABLE = {"ORACLE_THREADS": "ORA_THRDS"}


class RecipeError(Exception):
    """A refusal the cook explains (exit 2)."""


# --------------------------------------------------------------------------
# catalog
# --------------------------------------------------------------------------
def load_catalog(path: Path = CATALOG_CSV) -> list[dict]:
    with path.open(newline="", encoding="utf-8") as f:
        rows = list(csv.DictReader(f))
    seen = set()
    for r in rows:
        rid = r["RECIPE_ID"]
        problems = []
        if not re.fullmatch(r"RCP\.[A-Z0-9_.]+", rid):
            problems.append("RECIPE_ID must look like RCP.FAMILY.SCALE.PATH")
        if rid in seen:
            problems.append("duplicate RECIPE_ID")
        seen.add(rid)
        if r["TIER"] not in TIERS:
            problems.append(f"TIER must be one of {', '.join(TIERS)}")
        if r["ORACLE"] not in ORACLES:
            problems.append(f"ORACLE must be one of {', '.join(ORACLES)}")
        if r["FAMILY"] in PATHS and r["PATH"] not in PATHS[r["FAMILY"]]:
            problems.append(f"PATH for {r['FAMILY']} must be one of {', '.join(PATHS[r['FAMILY']])}")
        for k in ("VERSION", "REPEATS", "TIMEOUT_S", "EST_MIN"):
            if not r[k].isdigit() or int(r[k]) < 1:
                problems.append(f"{k} must be a whole number >= 1")
        for name, _t, width in SYSRECIPE:
            col = next((k for k, v in CSV_TO_TABLE.items() if v == name), name)
            if _t == "C" and len(r.get(col, "")) > int(width):
                problems.append(f"{col} is {len(r[col])} characters; SYSRECIPE holds {width}")
        try:
            float(r["BAND_PCT"])
        except ValueError:
            problems.append("BAND_PCT must be a number")
        if problems:
            raise RecipeError(f"{path.name} row {rid}: " + "; ".join(problems))
    return rows


def scale_of(recipe: dict) -> dict:
    """'sf=0.01' -> {'sf': '0.01'}; 'customers=1000;days=10' -> two keys; 'mini' -> {'mini': ''}."""
    out = {}
    for part in filter(None, (p.strip() for p in recipe["SCALE"].split(";"))):
        k, _, v = part.partition("=")
        out[k.strip().lower()] = v.strip()
    return out


def table_rows(catalog: list[dict]) -> list[dict]:
    return [{CSV_TO_TABLE.get(k, k): v for k, v in r.items()} for r in catalog]


# --------------------------------------------------------------------------
# ledger
# --------------------------------------------------------------------------
class BenchStore(rp.Store):
    """The passes Store pointed at dottalkpp/data/bench/."""

    # Ledger layout version. 2 (R2, 2026-12-16): SYSBENCHITEM.ITEM C(12) -> C(40), because TPC-E
    # load-check ids (PK.trade_history, FK.fk_...) collided when cut to 12 characters.
    LAYOUT = 2

    def __init__(self, root: Path, exe: Path):
        super().__init__(root, exe)
        self.dir = self.data / "bench"
        self.work = self.dir / "_work"

    def upgrade(self) -> None:
        """Bring an older ledger to this layout: SYSBENCHITEM is read with its own field names and
        rebuilt at the new widths (it has no memo field, so nothing is lost). Runs are kept."""
        marker = self.dir / "_layout.txt"
        have = int(marker.read_text().strip() or 1) if marker.is_file() else 1
        if have >= self.LAYOUT:
            return
        if (self.dir / "SYSBENCHITEM.dbf").is_file():
            rows = self.read("SYSBENCHITEM", SYSBENCHITEM)
            self.rebuild("SYSBENCHITEM", SYSBENCHITEM, rows)
            print(f"NOTE: ledger upgraded to layout {self.LAYOUT} (SYSBENCHITEM.ITEM C(40)); {len(rows)} item row(s) kept")
        self.dir.mkdir(parents=True, exist_ok=True)
        marker.write_text(f"{self.LAYOUT}\n", encoding="ascii")


def stamp(t: dt.datetime) -> str:
    return rp.tstamp(t)


# --------------------------------------------------------------------------
# engine: always a staged copy, never datarun
# --------------------------------------------------------------------------
def exe_name() -> str:
    return "dottalkpp.exe" if os.name == "nt" else "dottalkpp"


def find_built_engine(root: Path = ROOT) -> Path | None:
    """Newest built engine under the clone (build*/src/Release on MSVC, build*/src on Linux)."""
    pats = [f"build*/src/Release/{exe_name()}", f"build*/src/{exe_name()}", f"out/build/*/src/{exe_name()}"]
    found = [Path(p) for pat in pats for p in glob.glob(str(root / pat))]
    found = [p for p in found if p.is_file()]
    return max(found, key=lambda p: p.stat().st_mtime) if found else None


def sha256(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def stage_engine(src: Path, stage: Path = STAGE) -> Path:
    """Copy the engine (and the DLLs beside it on Windows) into the bench stage. A copy another
    process holds is renamed aside (Windows allows renaming a running image), never reused."""
    if not src.is_file():
        raise RecipeError(f"engine not found: {src}")
    stage.mkdir(parents=True, exist_ok=True)
    dst = stage / exe_name()
    if dst.exists() and sha256(dst) == sha256(src):
        return dst
    stamp_s = dt.datetime.now().strftime("%Y%m%d%H%M%S")
    try:
        if dst.exists():
            dst.unlink()
    except OSError:
        aside = stage / f"{dst.name}.held_{stamp_s}"
        os.replace(dst, aside)
        print(f"NOTE: the staged engine was held by a running process; moved aside to {aside.name}")
    shutil.copy2(src, dst)
    for dll in src.parent.glob("*.dll"):
        target = stage / dll.name
        try:
            shutil.copy2(dll, target)
        except OSError:
            pass   # a held DLL of the same build is the same bytes; the exe SHA is what we record
    if sha256(dst) != sha256(src):
        raise RecipeError(f"staged engine differs from {src} after the copy")
    return dst


def engine_version(exe: Path) -> str:
    """The engine's own VERSION line (e.g. 'beta 1.e, e3cb13a6')."""
    BENCH.mkdir(parents=True, exist_ok=True)
    script = BENCH / "_work" / "version.dts"
    script.parent.mkdir(parents=True, exist_ok=True)
    script.write_text("SET TALK OFF\nVERSION\nQUIT\n", encoding="ascii")
    try:
        r = subprocess.run([str(exe), "--script", str(script)], cwd=DATA, capture_output=True,
                           stdin=subprocess.DEVNULL, timeout=60)
    except (OSError, subprocess.TimeoutExpired) as ex:
        return f"unknown ({type(ex).__name__})"
    text = (r.stdout + r.stderr).decode("utf-8", "replace")
    for line in text.splitlines():
        line = line.strip().lstrip(". ").strip()
        if re.search(r"\bbeta\b|\bversion\b|\bv\d", line, re.I):
            return line[:60]
    return "unknown"


def duckdb_path(given: str | None) -> str:
    if given:
        return given
    if os.environ.get("X64BASE_DUCKDB"):
        return os.environ["X64BASE_DUCKDB"]
    on_path = shutil.which("duckdb")
    if on_path:
        return on_path
    local = os.environ.get("LOCALAPPDATA")
    if local:
        found = sorted(glob.glob(os.path.join(local, "duckdb", "cli", "*", "duckdb.exe")))
        if found:
            return found[-1]
    raise RecipeError("DuckDB CLI not found: pass --duckdb, set X64BASE_DUCKDB, or put duckdb on PATH")


def duckdb_version(exe: str) -> str:
    try:
        r = subprocess.run([exe, "--version"], capture_output=True, text=True, timeout=60)
        return (r.stdout.strip().splitlines() or ["unknown"])[0][:30]
    except (OSError, subprocess.TimeoutExpired):
        return "unknown"


# --------------------------------------------------------------------------
# guards
# --------------------------------------------------------------------------
def pid_alive(pid: int) -> bool:
    if pid <= 0:
        return False
    if os.name == "nt":
        import ctypes
        h = ctypes.windll.kernel32.OpenProcess(0x1000, False, pid)   # PROCESS_QUERY_LIMITED_INFORMATION
        if not h:
            return False
        code = ctypes.c_ulong()
        ok = ctypes.windll.kernel32.GetExitCodeProcess(h, ctypes.byref(code))
        ctypes.windll.kernel32.CloseHandle(h)
        return bool(ok) and code.value == 259                          # STILL_ACTIVE
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return True


class CookLock:
    """One cook at a time on this data root. A lock whose process is gone is reclaimed, loudly."""

    def __init__(self, path: Path):
        self.path = path

    def __enter__(self):
        self.path.parent.mkdir(parents=True, exist_ok=True)
        for _ in range(2):
            try:
                fd = os.open(self.path, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
                os.write(fd, f"{os.getpid()} {dt.datetime.now().isoformat(timespec='seconds')}\n".encode())
                os.close(fd)
                return self
            except FileExistsError:
                text = self.path.read_text(encoding="utf-8", errors="replace").split()
                pid = int(text[0]) if text and text[0].isdigit() else -1
                if pid_alive(pid):
                    raise RecipeError(f"another cook is running (pid {pid}, lock {self.path}); "
                                      "two cooks on one data root collide (2026-12-12)")
                print(f"NOTE: reclaimed a cook lock left by pid {pid}, which is no longer running")
                self.path.unlink()
        raise RecipeError(f"could not take the cook lock {self.path}")

    def __exit__(self, *exc):
        try:
            self.path.unlink()
        except OSError:
            pass


def inside_git_tree(path: Path) -> bool:
    r = subprocess.run(["git", "--no-optional-locks", "-C", str(path), "rev-parse", "--is-inside-work-tree"],
                       capture_output=True, text=True)
    return r.returncode == 0 and r.stdout.strip() == "true"


def check_external(recipe: dict) -> None:
    ext = recipe.get("EXTERNAL", "").strip()
    if not ext:
        return
    _kind, _, path = ext.partition(":")
    path = path.strip()
    if path.startswith("$"):
        # A kit named by an environment variable: the path differs per machine (gap G1).
        var = path[1:]
        if not os.environ.get(var):
            raise RecipeError(f"{recipe['RECIPE_ID']}: needs its external kit; set {var} to its folder")
        path = os.environ[var]
    p = Path(path)
    if not p.exists():
        raise RecipeError(f"{recipe['RECIPE_ID']}: external kit not found at {p}")
    if inside_git_tree(p):
        raise RecipeError(f"{recipe['RECIPE_ID']}: external kit {p} is inside a git work tree; "
                          "kits under a licence such as the TPC EULA stay outside every repository")


def check_tier(recipe: dict, milestone: bool) -> None:
    if recipe["STATUS"] != "active":
        raise RecipeError(f"{recipe['RECIPE_ID']} is {recipe['STATUS']}, not active")
    if recipe["TIER"] == "milestone" and not milestone:
        raise RecipeError(f"{recipe['RECIPE_ID']} is a milestone recipe (about {recipe['EST_MIN']} min); "
                          "large scale factors run only at milestones. Add --milestone to cook it.")


# --------------------------------------------------------------------------
# reading what the bundles wrote
# --------------------------------------------------------------------------
ITEM_RE = re.compile(r"^(PASS \(empty\)|PASS|FAIL|GAP|ERROR)\s+(\S+)\s")
TOTAL_RE = re.compile(r"^TOTAL (\d+) pass, (\d+) fail, (\d+) gap of (\d+)(?:.*?; (\d+) harness error)?")


def parse_oracle_report(text: str) -> dict:
    """tpch_bundle.py oracle_report.txt -> items + totals. Times are the in-session ones (query
    only, one process per side): the fair comparison (owner question 2026-12-10)."""
    items = []
    totals = {}
    for line in text.splitlines():
        m = ITEM_RE.match(line)
        if m:
            label, qid = m.group(1), m.group(2)
            verdict = {"PASS (empty)": "PASS-EMPTY"}.get(label, label)
            rows = re.search(r": (\d+) row\(s\)", line)
            eng = re.search(r"in-session engine (\d+) ms", line)
            ora = re.search(r"in-session (?:engine \d+ ms, )?duckdb (\d+) ms", line)
            why = ""
            if verdict in ("FAIL", "GAP", "ERROR"):
                why = line.split(":", 1)[1].strip() if ":" in line else ""
            items.append({"ITEM": qid, "VERDICT": verdict, "ROWS": int(rows.group(1)) if rows else 0,
                          "ENGINE_MS": float(eng.group(1)) if eng else None,
                          "ORACLE_MS": float(ora.group(1)) if ora else None, "PEAK_MB": None,
                          "WHY": why[:120]})
            continue
        m = TOTAL_RE.match(line)
        if m:
            totals = {"N_PASS": int(m.group(1)), "N_FAIL": int(m.group(2)), "N_GAP": int(m.group(3)),
                      "N_ITEMS": int(m.group(4)), "N_ERROR": int(m.group(5) or 0)}
    if not totals:
        raise ValueError("the oracle report has no TOTAL line (the run did not finish)")
    return {"items": items, **totals}


def parse_per_query_detail(doc: dict) -> dict:
    """tpch_sf_per_query.py per_query_detail.json -> items + totals (TIMEOUT counts as ERROR)."""
    items, counts = [], {"PASS": 0, "FAIL": 0, "GAP": 0, "ERROR": 0}
    for q in doc["queries"]:
        v = q["verdict"]
        v = "ERROR" if v == "TIMEOUT" else v
        if v == "PASS" and not q.get("duckdb_rows"):
            v = "PASS-EMPTY"
        counts["PASS" if v.startswith("PASS") else v] += 1
        items.append({"ITEM": q["qid"], "VERDICT": v, "ROWS": int(q.get("rows") or q.get("duckdb_rows") or 0),
                      "ENGINE_MS": q.get("sqlsel_ms"), "ORACLE_MS": q.get("duckdb_ms"),
                      "PEAK_MB": q.get("peak_mb"), "WHY": str(q.get("why", ""))[:120]})
    return {"items": items, "N_ITEMS": len(items), "N_PASS": counts["PASS"], "N_FAIL": counts["FAIL"],
            "N_GAP": counts["GAP"], "N_ERROR": counts["ERROR"]}


def answered_seconds(items: list[dict], key: str) -> float:
    """Sum of a time column over the items the engine answered (PASS), in seconds."""
    return sum(i[key] or 0.0 for i in items if i["VERDICT"].startswith("PASS")) / 1000.0


# --------------------------------------------------------------------------
# adapters: each bundle owns every step; an adapter only calls it and reads what it wrote.
# Every adapter offers: plan(run_dir), prepare(log), build(log), cook_once(work, log) -> result,
# results_csv(), oracle_version(); needs_duckdb says whether the DuckDB CLI must be found.
# A result is {"items": [...], "N_ITEMS", "N_PASS", "N_FAIL", "N_GAP", "N_ERROR"} plus an
# optional "METRIC" line (the family's own headline number, e.g. new orders per minute).
# --------------------------------------------------------------------------
def run_logged(cmd: list[str], out_path: Path, timeout: float | None = None, cwd: Path | None = None) -> int:
    """Run a bundle command with its output in a file (never on the console: check scripts log)."""
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("w", encoding="utf-8") as out:
        r = subprocess.run([str(c) for c in cmd], stdout=out, stderr=subprocess.STDOUT, timeout=timeout,
                           cwd=cwd, stdin=subprocess.DEVNULL)
    return r.returncode


def fresh(path: Path, since: float) -> bool:
    """A bundle writes its report in place; one left by an EARLIER run must never be graded as this
    run's (cloud test 2026-12-16: an oracle that crashed left the old report behind)."""
    return path.is_file() and path.stat().st_mtime >= since - 1


def tail(path: Path, n: int = 400) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="replace").strip()[-n:]
    except OSError:
        return "(no output)"


class KeepTracked:
    """Bundles rewrite their tracked proof files on every run (chinook/proofs, s4style sf0_01/proofs).
    A daily cook must not leave the tree dirty, so the original bytes are put back afterwards; the
    fresh copies are kept in the run folder. No git command is involved."""

    def __init__(self, paths):
        self.saved = {p: p.read_bytes() for p in paths if p.is_file()}

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        for p, b in self.saved.items():
            try:
                if not p.is_file() or p.read_bytes() != b:
                    p.write_bytes(b)
            except OSError:
                pass


def engine_build(engine: Path, dts: Path, contract: Path, transcript: Path, log, label: str) -> None:
    """Run a bundle's build.dts with the staged engine (cwd dottalkpp/data) and check it against the
    bundle's contract: every table's imported row count, and one finished BUILDLMDB per BUILDLMDB line."""
    log(f"build: {dts.relative_to(DATA).as_posix()} with the staged engine")
    transcript.parent.mkdir(parents=True, exist_ok=True)
    t0 = time.perf_counter()
    r = subprocess.run([str(engine), "--script", str(dts)], cwd=DATA, capture_output=True, stdin=subprocess.DEVNULL)
    text = (r.stdout + r.stderr).decode("utf-8", "replace")
    transcript.write_text(text, encoding="utf-8")
    doc = json.loads(contract.read_text(encoding="utf-8"))
    want = [int(v["rows"]) for v in doc["tables"].values()]
    got = [int(x) for x in re.findall(r"Rows imported: (\d+)", text)]
    if got != want:
        raise RecipeError(f"{label} build: rows imported {got[:8]}... vs contract {want[:8]}... "
                          f"({len(got)} vs {len(want)} tables); read {transcript}")
    n_want = sum(1 for ln in dts.read_text(encoding="utf-8").splitlines() if ln.startswith("BUILDLMDB"))
    n_lmdb = text.count("BUILDLMDB: done OK")
    if n_lmdb != n_want:
        raise RecipeError(f"{label} build: BUILDLMDB finished {n_lmdb} of {n_want}; read {transcript}")
    log(f"build: OK, {len(want)} tables, {sum(want):,} rows in {time.perf_counter() - t0:.1f} s")


def sqlite_version() -> str:
    import sqlite3
    return f"sqlite {sqlite3.sqlite_version}"


SQLITE_ITEM_RE = re.compile(r"^(PASS|FAIL)\s+([QN]\d+)\b")


def parse_sqlite_oracle_report(text: str) -> dict:
    """chinook_oracle.py / s4style_oracle.py report -> items + totals. These graders have no GAP:
    a refusal is a FAIL. Times: 'in-session engine N ms, sqlite M ms' (SET TIMER ON in the run)."""
    items = []
    for line in text.splitlines():
        m = SQLITE_ITEM_RE.match(line)
        if not m:
            continue
        verdict, qid = m.group(1), m.group(2)
        rows = re.search(r": (\d+) row\(s\)", line)
        eng = re.search(r"in-session engine (\d+) ms", line)
        ora = re.search(r"in-session engine \d+ ms, sqlite (\d+) ms", line)
        if verdict == "PASS" and rows and int(rows.group(1)) == 0:
            verdict = "PASS-EMPTY"
        items.append({"ITEM": qid, "VERDICT": verdict, "ROWS": int(rows.group(1)) if rows else 0,
                      "ENGINE_MS": float(eng.group(1)) if eng else None,
                      "ORACLE_MS": float(ora.group(1)) if ora else None, "PEAK_MB": None,
                      "WHY": (line.split(":", 1)[1].strip() if verdict == "FAIL" and ":" in line else "")[:120]})
    if not any(ln.startswith("TOTAL ") for ln in text.splitlines()):
        raise ValueError("the oracle report has no TOTAL line (the run did not finish)")
    n_fail = sum(1 for i in items if i["VERDICT"] == "FAIL")
    return {"items": items, "N_ITEMS": len(items), "N_PASS": len(items) - n_fail, "N_FAIL": n_fail,
            "N_GAP": 0, "N_ERROR": 0}


class Adapter:
    family = ""
    needs_duckdb = False
    bundle_dir: Path = DATA / "systems"

    def __init__(self, recipe: dict, py: str, duck: str | None, engine: Path):
        self.r, self.py, self.duck, self.engine = recipe, py, duck, engine
        self.scale = scale_of(recipe)

    def need(self, key: str) -> str:
        v = self.scale.get(key)
        if not v:
            raise RecipeError(f"{self.r['RECIPE_ID']}: SCALE needs {key}=<value>")
        return v

    def results_csv(self) -> Path:
        return self.bundle_dir / "results" / "RECIPE_MILESTONE_RUNS.csv"

    def oracle_version(self) -> str:
        return duckdb_version(self.duck) if self.r["ORACLE"] == "duckdb" and self.duck else sqlite_version()

    def measured(self) -> tuple[Path, str]:
        """The program this recipe times, and its version line."""
        return self.engine, engine_version(self.engine)

    def prepare(self, log) -> None:
        if self.built():
            log("build: tables present, not rebuilt (use --rebuild to rebuild)")
            return
        self.build(log)

    def built(self) -> bool:
        return True

    def build(self, log) -> None:
        pass

    def parse_saved(self, work: Path) -> dict:
        """Grade the files one repeat left in its folder (the same files cook_once copies there).
        `import` uses this on a folder of older evidence, so a baseline is read exactly like a cook."""
        report = work / "oracle_report.txt"
        if not report.is_file():
            raise RecipeError(f"{work} has no oracle_report.txt")
        return parse_oracle_report(report.read_text(encoding="utf-8"))


# ---------------------------------------------------------------- TPC-H and TPC-DS (DuckDB oracle)
class DuckBundleAdapter(Adapter):
    """A bundle with tpch_bundle.py's shape: gen (DuckDB writes feeds + build.dts), the engine
    builds, oracle grades every query against DuckDB in one session per side."""
    needs_duckdb = True
    script = ""
    contract_name = ""

    def __init__(self, recipe, py, duck, engine):
        super().__init__(recipe, py, duck, engine)
        self.sf = self.need("sf")
        self.sfdir = self.bundle_dir / ("sf" + self.sf.replace(".", "_"))
        self.bundle = self.bundle_dir / "scripts" / self.script

    def contract(self) -> Path:
        return self.sfdir / self.contract_name

    def plan(self, run_dir: Path) -> list[str]:
        steps = []
        if not self.contract().is_file():
            steps.append(f"{self.py} -I {self.bundle} gen --sf {self.sf} --duckdb {self.duck}")
        if not self.built():
            steps.append(f"{self.engine} --script {self.sfdir / 'scripts' / 'build.dts'}   (cwd {DATA})")
        for k in range(1, int(self.r["REPEATS"]) + 1):
            steps.append(" ".join(map(str, self.oracle_cmd(run_dir / f"r{k}"))))
        return steps

    def built(self) -> bool:
        if not self.contract().is_file():
            return False
        names = json.loads(self.contract().read_text(encoding="utf-8"))["tables"]
        return all((self.sfdir / "dbf" / f"{t}.dbf").is_file() for t in names)

    def oracle_cmd(self, work: Path) -> list:
        return [self.py, "-I", self.bundle, "oracle", "--sf", self.sf, "--duckdb", self.duck,
                "--engine", self.engine, "--engine-parallel", self.r["PARALLEL"],
                "--duckdb-threads", self.r["ORACLE_THREADS"] or "default"]

    def prepare(self, log) -> None:
        if not self.contract().is_file():
            log(f"generate: {self.script} gen --sf {self.sf}")
            out = BENCH / "_work" / f"{self.family}_gen.txt"
            if run_logged([self.py, "-I", self.bundle, "gen", "--sf", self.sf, "--duckdb", self.duck], out) != 0:
                raise RecipeError(f"generate failed: {tail(out)}")
        super().prepare(log)

    def build(self, log) -> None:
        for d in ("proofs", "dbf", "indexes", "lmdb"):
            (self.sfdir / d).mkdir(parents=True, exist_ok=True)
        engine_build(self.engine, self.sfdir / "scripts" / "build.dts", self.contract(),
                     self.sfdir / "proofs" / "build_transcript.txt", log, self.family)

    def cook_once(self, work: Path, log) -> dict:
        work.mkdir(parents=True, exist_ok=True)
        timeout = int(self.r["TIMEOUT_S"]) * 40   # a whole repeat
        t0 = time.time()
        rc = run_logged(self.oracle_cmd(work), work / "runner_output.txt", timeout=timeout)
        report = self.sfdir / "proofs" / "oracle_report.txt"
        if not fresh(report, t0):
            raise RecipeError(f"the oracle wrote no report (exit {rc}); read {work / 'runner_output.txt'}")
        for name in ("oracle_report.txt", "oracle_engine_transcript.txt", "oracle_run.dts"):
            src = self.sfdir / "proofs" / name
            if src.is_file():
                shutil.copy2(src, work / name)
        return self.parse_saved(work)


class TpchAdapter(DuckBundleAdapter):
    family = "tpch"
    bundle_dir = TPCH
    script = "tpch_bundle.py"
    contract_name = "tpch_contract.json"

    def __init__(self, recipe, py, duck, engine):
        super().__init__(recipe, py, duck, engine)
        self.per_query = TPCH / "scripts" / "tpch_sf_per_query.py"

    def oracle_cmd(self, work: Path) -> list:
        if self.r["PATH"] == "sqlsel-per-query":
            return [self.py, "-I", self.per_query, "--sf", self.sf, "--engine", self.engine,
                    "--duckdb", self.duck, "--timeout", self.r["TIMEOUT_S"], "--work", work]
        return super().oracle_cmd(work)

    def cook_once(self, work: Path, log) -> dict:
        if self.r["PATH"] != "sqlsel-per-query":
            return super().cook_once(work, log)
        work.mkdir(parents=True, exist_ok=True)
        rc = run_logged(self.oracle_cmd(work), work / "runner_output.txt", timeout=int(self.r["TIMEOUT_S"]) * 40)
        if not (work / "per_query_detail.json").is_file():
            raise RecipeError(f"the per-query runner wrote no per_query_detail.json (exit {rc}); "
                              f"read {work / 'runner_output.txt'}")
        return self.parse_saved(work)

    def parse_saved(self, work: Path) -> dict:
        if self.r["PATH"] != "sqlsel-per-query":
            return super().parse_saved(work)
        detail = work / "per_query_detail.json"
        if not detail.is_file():
            raise RecipeError(f"{work} has no per_query_detail.json")
        return parse_per_query_detail(json.loads(detail.read_text(encoding="utf-8")))


class TpcdsAdapter(DuckBundleAdapter):
    family = "tpcds"
    bundle_dir = DATA / "systems" / "tpcds_derived"
    script = "tpcds_bundle.py"
    contract_name = "tpcds_contract.json"


# ---------------------------------------------------------------- TPC-C (SQLite replay oracle)
class TpccAdapter(Adapter):
    """tpcc_bundle.py: gen, engine build, snapshot, sqlite load; then per repeat the same seeded
    transaction stream on SQLite and on the engine (pipe) or ODBC, and replay grades output by output.
    Items: the five transaction types (time = all transactions of that type), the replay, and the
    consistency conditions. METRIC: new orders per minute (TPC-C-derived), never tpmC."""
    family = "tpcc"
    bundle_dir = DATA / "systems" / "tpcc_derived"
    TYPES = ("new_order", "payment", "order_status", "delivery", "stock_level")

    def __init__(self, recipe, py, duck, engine):
        super().__init__(recipe, py, duck, engine)
        self.w = self.need("w")
        self.mini = "mini" in self.scale
        self.txns = self.scale.get("txns", "100")
        self.size = ["--w", self.w] + (["--mini"] if self.mini else [])
        self.wdir = self.bundle_dir / (f"w{self.w}" + ("_mini" if self.mini else ""))
        self.tb = self.bundle_dir / "scripts" / "tpcc_bundle.py"
        if self.r["PATH"] == "odbc" and os.name != "nt":
            raise RecipeError(f"{self.r['RECIPE_ID']}: the x64base ODBC driver is Windows-only")

    def backend(self) -> list:
        if self.r["PATH"] == "odbc":
            return ["--backend", "odbc"]
        return ["--backend", "engine", "--engine", self.engine, "--timeout", "120"]

    def plan(self, run_dir: Path) -> list[str]:
        b = f"{self.py} -I {self.tb}"
        sz = " ".join(self.size)
        steps = []
        if not self.built():
            steps += [f"{b} gen {sz}", f"{self.engine} --script {self.wdir / 'scripts' / 'build.dts'}   (cwd {DATA})",
                      f"{b} snapshot {sz}"]
        if not (self.wdir / "sqlite" / "pristine.sqlite3").is_file():
            steps.append(f"{b} sqlite {sz}")
        for _ in range(int(self.r["REPEATS"])):
            steps += [f"{b} run {sz} --backend sqlite --txns {self.txns}",
                      f"{b} run {sz} {' '.join(map(str, self.backend()))} --txns {self.txns}",
                      f"{b} replay <engine run> <sqlite run>"]
        return steps

    def built(self) -> bool:
        return (self.wdir / "pristine" / "dbf").is_dir() and (self.wdir / "feed").is_dir()

    def bundle(self, args: list, out: Path, timeout: float | None = None) -> int:
        return run_logged([self.py, "-I", self.tb] + args, out, timeout=timeout)

    def build(self, log) -> None:
        work = BENCH / "_work"
        with KeepTracked([self.wdir / "tpcc_contract.json"]):
            log(f"generate: tpcc_bundle.py gen {' '.join(self.size)}")
            if self.bundle(["gen"] + self.size, work / "tpcc_gen.txt") != 0:
                raise RecipeError(f"tpcc gen failed: {tail(work / 'tpcc_gen.txt')}")
            for d in ("dbf", "indexes", "lmdb", "sys", "pristine"):
                if (self.wdir / d).exists():
                    shutil.rmtree(self.wdir / d)
            engine_build(self.engine, self.wdir / "scripts" / "build.dts", self.wdir / "tpcc_contract.json",
                         self.wdir / "proofs" / "build_transcript.txt", log, "tpcc")
        if self.bundle(["snapshot"] + self.size, work / "tpcc_snapshot.txt") != 0:
            raise RecipeError(f"tpcc snapshot failed: {tail(work / 'tpcc_snapshot.txt')}")

    def prepare(self, log) -> None:
        super().prepare(log)
        if not (self.wdir / "sqlite" / "pristine.sqlite3").is_file():
            log("sqlite: loading the oracle copy")
            out = BENCH / "_work" / "tpcc_sqlite.txt"
            if self.bundle(["sqlite"] + self.size, out) != 0:
                raise RecipeError(f"tpcc sqlite load failed: {tail(out)}")

    def one_run(self, backend: list, out: Path) -> Path:
        timeout = int(self.r["TIMEOUT_S"]) * 40
        rc = self.bundle(["run"] + self.size + backend + ["--txns", self.txns], out, timeout=timeout)
        m = re.search(r"^RUN DIR (.+)$", out.read_text(encoding="utf-8", errors="replace"), re.M)
        if not m or not (Path(m.group(1).strip()) / "summary.json").is_file():
            raise RecipeError(f"tpcc run {backend[1]} wrote no summary (exit {rc}); read {out}")
        return Path(m.group(1).strip())

    def cook_once(self, work: Path, log) -> dict:
        work.mkdir(parents=True, exist_ok=True)
        rs = self.one_run(["--backend", "sqlite"], work / "run_sqlite.txt")
        time.sleep(1.1)   # run folders are named to the second
        re_ = self.one_run(self.backend(), work / f"run_{self.r['PATH']}.txt")
        rc = self.bundle(["replay", re_, rs], work / "replay.txt")
        if rc != 0:
            with (work / "replay.txt").open("a", encoding="utf-8") as f:
                f.write(f"\nREPLAY EXIT {rc}\n")
        for name, src in ((f"summary_{self.side()}.json", re_), ("summary_sqlite.json", rs)):
            shutil.copy2(src / "summary.json", work / name)
        res = self.parse_saved(work)
        log(f"  {res['METRIC']}")
        return res

    def side(self) -> str:
        return "odbc" if self.r["PATH"] == "odbc" else "engine"

    def parse_saved(self, work: Path) -> dict:
        """summary_<engine|odbc>.json + summary_sqlite.json + replay.txt (run_tpcc.ps1 proofs name the
        replay replay_<engine|odbc>.txt; both are read). The run must have this recipe's size."""
        def first(*names):
            p = next((work / n for n in names if (work / n).is_file()), None)
            if p is None:
                raise RecipeError(f"{work} has none of {', '.join(names)}")
            return p
        se = json.loads(first(f"summary_{self.side()}.json").read_text(encoding="utf-8"))
        ss = json.loads(first("summary_sqlite.json").read_text(encoding="utf-8"))
        replay_text = first("replay.txt", f"replay_{self.side()}.txt").read_text(encoding="utf-8", errors="replace")
        replay_ok = "VERDICT: PASS" in replay_text and "REPLAY EXIT" not in replay_text
        got = (str(se.get("w")), bool(se.get("mini")), str(se.get("txns")))
        if got != (self.w, self.mini, self.txns):
            raise RecipeError(f"{work}: the run is w={got[0]} mini={got[1]} txns={got[2]}, the recipe "
                              f"w={self.w} mini={self.mini} txns={self.txns}; not the same dish")
        items = []
        for t in self.TYPES:
            e, s = se["types"].get(t, {}), ss["types"].get(t, {})
            if not e.get("n"):
                continue
            items.append({"ITEM": f"T.{t.upper()}"[:40], "VERDICT": "PASS" if replay_ok else "FAIL",
                          "ROWS": e["n"], "ENGINE_MS": e["avg_ms"] * e["n"],
                          "ORACLE_MS": (s.get("avg_ms", 0) * s.get("n", 0)) or None, "PEAK_MB": None,
                          "WHY": f"n={e['n']} avg {e['avg_ms']:.1f} ms max {e['max_ms']:.0f} ms; "
                                 f"sqlite avg {s.get('avg_ms', 0):.2f} ms"})
        line = next((ln for ln in replay_text.splitlines() if ln.startswith("REPLAY")), "REPLAY: no summary line")
        items.append({"ITEM": "REPLAY", "VERDICT": "PASS" if replay_ok else "FAIL", "ROWS": int(self.txns),
                      "ENGINE_MS": None, "ORACLE_MS": None, "PEAK_MB": None, "WHY": line[:120]})
        for cid, good, detail in se["consistency"]:
            items.append({"ITEM": cid[:40], "VERDICT": "FAIL" if good is False else "PASS", "ROWS": 0,
                          "ENGINE_MS": None, "ORACLE_MS": None, "PEAK_MB": None, "WHY": str(detail)[:120]})
        n_fail = sum(1 for i in items if i["VERDICT"] == "FAIL")
        metric = (f"new orders per minute (TPC-C-derived): {self.r['PATH']} "
                  f"{se['new_orders_per_minute_tpcc_derived']}, sqlite {ss['new_orders_per_minute_tpcc_derived']}")
        return {"items": items, "N_ITEMS": len(items), "N_PASS": len(items) - n_fail, "N_FAIL": n_fail,
                "N_GAP": 0, "N_ERROR": 0, "METRIC": metric}


# ---------------------------------------------------------------- TPC-E (DuckDB oracle, data outside the tree)
def tpc_data_root() -> Path:
    """Where TPC-E run folders live: X64BASE_TPC_DATA, else ~/x64base-tpc. Never inside a work tree."""
    root = Path(os.environ.get("X64BASE_TPC_DATA") or (Path.home() / "x64base-tpc")).expanduser()
    root.mkdir(parents=True, exist_ok=True)
    if inside_git_tree(root):
        raise RecipeError(f"TPC data root {root} is inside a git work tree; EGen output stays outside "
                          "every repository (TPC EULA). Set X64BASE_TPC_DATA to a folder outside it.")
    return root


class TpceAdapter(Adapter):
    """tpce_bundle.py: flat files (EGenLoader from the kit, or the made-up stand-in), load into
    DuckDB, engine build, seeded inputs; per repeat the read-only oracle. METRIC: read-only
    transactions per minute (TPC-E-derived)."""
    family = "tpce"
    needs_duckdb = True
    bundle_dir = DATA / "systems" / "tpce_derived"

    def __init__(self, recipe, py, duck, engine):
        super().__init__(recipe, py, duck, engine)
        self.customers, self.days = self.need("customers"), self.need("days")
        self.count = self.scale.get("count", "100")
        self.standin = self.scale.get("source", "egen") == "standin"
        tag = ("standin_" if self.standin else "") + f"c{self.customers}_d{self.days}"
        self.run = tpc_data_root() / tag
        self.flat = self.run / "flat"
        self.tb = self.bundle_dir / "scripts" / "tpce_bundle.py"

    def base(self) -> list:
        return [self.py, "-I", self.tb]

    def common(self) -> list:
        return ["--flat", self.flat, "--run", self.run, "--engine", self.engine, "--duckdb", self.duck,
                "--count", self.count]

    def plan(self, run_dir: Path) -> list[str]:
        steps = []
        if not self.flat.is_dir():
            steps.append(("tpce_bundle.py standin" if self.standin else "EGenLoader (kit $X64BASE_EGEN_KIT)")
                         + f" -> {self.flat}")
        if not self.built():
            steps.append(f"tpce_bundle.py load, build, inputs --run {self.run}")
        for _ in range(int(self.r["REPEATS"])):
            steps.append(f"tpce_bundle.py oracle --run {self.run} --engine {self.engine} --duckdb {self.duck}")
        return steps

    def built(self) -> bool:
        return (self.run / "inputs.json").is_file() and (self.run / "dbf").is_dir()

    def egen_flat(self, log) -> None:
        kit = os.environ.get("X64BASE_EGEN_KIT", "")
        if not kit or not Path(kit).is_dir():
            raise RecipeError("TPC-E with EGen needs the kit: set X64BASE_EGEN_KIT to the folder where the "
                              "TPC-E tools from tpc.org (TPC EULA) were unpacked and EGenLoader was built")
        if inside_git_tree(Path(kit)):
            raise RecipeError(f"the EGen kit {kit} is inside a git work tree; it stays outside (TPC EULA)")
        loaders = sorted(Path(kit).rglob("EGenLoader.exe" if os.name == "nt" else "EGenLoader"))
        flat_in = sorted(p for p in Path(kit).rglob("flat_in") if p.is_dir())
        if not loaders or not flat_in:
            raise RecipeError(f"EGenLoader or its flat_in folder not found under {kit}")
        self.flat.mkdir(parents=True, exist_ok=True)
        args = [loaders[0], "-c", self.customers, "-t", self.customers, "-f", "500", "-w", self.days, "-l", "FLAT",
                "-i", str(flat_in[0]) + os.sep, "-o", str(self.flat) + os.sep]
        log(f"EGenLoader -c {self.customers} -w {self.days} -> {self.flat}")
        if run_logged(args, self.run / "egenloader_output.txt") != 0:
            raise RecipeError(f"EGenLoader failed; read {self.run / 'egenloader_output.txt'}")

    def prepare(self, log) -> None:
        if not self.flat.is_dir():
            if self.standin:
                log(f"stand-in flat files (made up, never a result) -> {self.flat}")
                if run_logged(self.base() + ["standin", "--flat", self.flat, "--customers", self.customers,
                                             "--days", self.days], self.run / "standin_output.txt") != 0:
                    raise RecipeError(f"tpce standin failed: {tail(self.run / 'standin_output.txt')}")
            else:
                self.egen_flat(log)
        super().prepare(log)

    def build(self, log) -> None:
        for mode in ("load", "build", "inputs"):
            log(f"tpce_bundle.py {mode}")
            out = self.run / f"{mode}_output.txt"
            if run_logged(self.base() + [mode] + self.common(), out) != 0:
                raise RecipeError(f"tpce {mode} failed: {tail(out)}")

    def cook_once(self, work: Path, log) -> dict:
        work.mkdir(parents=True, exist_ok=True)
        cmd = self.base() + ["oracle"] + self.common() + ["--engine-parallel", self.r["PARALLEL"],
                                                          "--duckdb-threads", self.r["ORACLE_THREADS"] or "default"]
        t0 = time.time()
        rc = run_logged(cmd, work / "runner_output.txt", timeout=int(self.r["TIMEOUT_S"]) * 40)
        report = self.run / "proofs" / "oracle_report.txt"
        if not fresh(report, t0):
            raise RecipeError(f"the TPC-E oracle wrote no report (exit {rc}); read {work / 'runner_output.txt'}")
        for name in ("oracle_report.txt", "tpce_report.txt", "oracle_engine_transcript.txt"):
            if (self.run / "proofs" / name).is_file():
                shutil.copy2(self.run / "proofs" / name, work / name)
        res = self.parse_saved(work)
        if res.get("METRIC"):
            log(f"  {res['METRIC']}")
        return res

    def parse_saved(self, work: Path) -> dict:
        res = super().parse_saved(work)
        rep = work / "tpce_report.txt"
        m = re.search(r"^READ-ONLY TRANSACTIONS PER MINUTE.*$", rep.read_text(encoding="utf-8") if rep.is_file() else "", re.M)
        if m:
            res["METRIC"] = m.group(0)[:200]
        return res


# ---------------------------------------------------------------- Chinook and pseudo-SAP (SQLite oracle)
class SqliteOracleAdapter(Adapter):
    """A bundle whose own oracle script runs SQLSEL in one engine session and SQLite in Python."""
    oracle_script: Path = Path()
    proofs: Path = Path()

    def oracle_cmd(self) -> list:
        return [self.py, "-I", self.oracle_script, "--engine", self.engine]

    def plan(self, run_dir: Path) -> list[str]:
        steps = [] if self.built() else [f"build {self.bundle_dir.name}"]
        return steps + [" ".join(map(str, self.oracle_cmd()))] * int(self.r["REPEATS"])

    def tracked(self) -> list[Path]:
        return []

    def cook_once(self, work: Path, log) -> dict:
        work.mkdir(parents=True, exist_ok=True)
        t0 = time.time()
        with KeepTracked(self.tracked()):
            rc = run_logged(self.oracle_cmd(), work / "runner_output.txt", timeout=int(self.r["TIMEOUT_S"]) * 40)
            for name in ("oracle_report.txt", "oracle_engine_transcript.txt"):
                if fresh(self.proofs / name, t0):
                    shutil.copy2(self.proofs / name, work / name)
        if not (work / "oracle_report.txt").is_file():
            raise RecipeError(f"the oracle wrote no report (exit {rc}); read {work / 'runner_output.txt'}")
        return self.parse_saved(work)

    def parse_saved(self, work: Path) -> dict:
        report = work / "oracle_report.txt"
        if not report.is_file():
            raise RecipeError(f"{work} has no oracle_report.txt")
        return parse_sqlite_oracle_report(report.read_text(encoding="utf-8"))


class ChinookAdapter(SqliteOracleAdapter):
    family = "chinook"
    bundle_dir = DATA / "systems" / "chinook"
    oracle_script = bundle_dir / "scripts" / "chinook_oracle.py"
    proofs = bundle_dir / "proofs"

    def tracked(self) -> list[Path]:
        return [self.proofs / n for n in ("oracle_report.txt", "oracle_engine_transcript.txt", "chinook_oracle_run.dts")]

    def built(self) -> bool:
        return (self.bundle_dir / "dbf" / "Track.dbf").is_file() and (self.bundle_dir / "sqlite" / "Chinook.db").is_file()

    def build(self, log) -> None:
        raise RecipeError("the Chinook tables ship in the tree (systems/chinook/dbf); restore them from git, or "
                          "rebuild with systems/chinook/scripts/chinook_build.dts")


class NorthwindAdapter(SqliteOracleAdapter):
    """Northwind (MIT, Microsoft): judged against the saved SQL Server answers, SQLite beside it.
    Correctness only: the runner takes no timing, so the times in the ledger stay empty."""
    family = "northwind"
    bundle_dir = DATA / "systems" / "northwind"

    def oracle_cmd(self) -> list:
        return [self.py, "-I", self.bundle_dir / "conformance" / "northwind_conformance.py",
                "--engines", "sqlite,x64base", "--engine", self.engine]

    def cook_once(self, work: Path, log) -> dict:
        work.mkdir(parents=True, exist_ok=True)
        rc = run_logged(self.oracle_cmd() + ["--items", work / "oracle_report.txt"], work / "runner_output.txt",
                        timeout=int(self.r["TIMEOUT_S"]) * 40)
        if not (work / "oracle_report.txt").is_file():
            raise RecipeError(f"the runner wrote no report (exit {rc}); read {work / 'runner_output.txt'}")
        return self.parse_saved(work)

    def built(self) -> bool:
        return (self.bundle_dir / "lmdb" / "EmployeeTerritories.cdx.d").is_dir()

    def build(self, log) -> None:
        log("build Northwind's search files (the tables ship in the tree)")
        out = self.bundle_dir / "lmdb_build.txt"
        run_logged([self.engine, "--script", self.bundle_dir / "scripts" / "northwind_lmdb.dts"], out, timeout=600, cwd=DATA)
        if not self.built():
            raise RecipeError(f"the search files were not built; read {out}")
        out.unlink()


class PsapAdapter(SqliteOracleAdapter):
    """Pseudo-SAP (S/4-style, not affiliated with SAP): own seeded generator, SQLite oracle."""
    family = "psap"
    bundle_dir = DATA / "systems" / "s4style_erp"

    def __init__(self, recipe, py, duck, engine):
        super().__init__(recipe, py, duck, engine)
        self.sf = self.need("sf")
        self.seed = recipe.get("SEED") or "3250"
        self.tag = "sf" + self.sf.replace(".", "_")
        self.sfdir = self.bundle_dir / self.tag
        self.proofs = self.sfdir / "proofs"
        self.scripts = self.bundle_dir / "scripts"
        self.oracle_script = self.scripts / "s4style_oracle.py"

    def oracle_cmd(self) -> list:
        return [self.py, "-I", self.oracle_script, "--sf", self.tag, "--engine", self.engine]

    def tracked(self) -> list[Path]:
        return [self.proofs / n for n in ("oracle_report.txt", "oracle_engine_transcript.txt", "build_transcript.txt")]

    def built(self) -> bool:
        c = self.sfdir / "s4style_contract.json"
        if not c.is_file() or not (self.sfdir / "sqlite" / "s4style_erp.sqlite").is_file():
            return False
        names = json.loads(c.read_text(encoding="utf-8"))["tables"]
        return all((self.sfdir / "dbf" / f"{t}.dbf").is_file() for t in names)

    def build(self, log) -> None:
        work = BENCH / "_work"
        steps = [("generate", [self.scripts / "generate_s4style.py", "--sf", self.sf, "--seed", self.seed,
                               "--out", self.sfdir]),
                 ("sqlite checks", [self.scripts / "s4style_checks.py", self.sfdir / "sqlite" / "s4style_erp.sqlite"]),
                 ("feeds", [self.scripts / "s4style_feeds.py", "--root", self.sfdir,
                            "--rel", f"systems/s4style_erp/{self.tag}"])]
        with KeepTracked(self.tracked() + [self.sfdir / "s4style_contract.json"]):
            for name, args in steps:
                log(f"psap {name}")
                out = work / f"psap_{name.replace(' ', '_')}.txt"
                if run_logged([self.py, "-I"] + args, out) != 0:
                    raise RecipeError(f"psap {name} failed: {tail(out)}")
            engine_build(self.engine, self.sfdir / "scripts" / "build.dts", self.sfdir / "s4style_contract.json",
                         work / "psap_build_transcript.txt", log, "psap")


# ---------------------------------------------------------------- Cascade ERP (the SQLSEL_CASCADE battery)
CASCADE_SPEC = DATA / "scripts" / "sqlsel_cascade_oracle_regression.dts"
CASCADE_MARK = re.compile(r"^CASOR-(\w+)-(BEGIN|END)$")


class CascadeAdapter(Adapter):
    """The SQLSEL_CASCADE regression battery (AIF-169): 18 SQLSEL statements and their SQLite twins,
    both run inside ONE engine session over the real Cascade ERP data (the SQLite carrier the x64
    tables were imported from). The spec script runs as written, with SET TIMER ON in front; grading
    is tools/cascade_erp/aif169/cmp.py's (multisets). Engine time = the SQLSEL statement, oracle time
    = the engine's SQLITE SELECT of the twin, both in the session."""
    family = "cascade"
    bundle_dir = DATA / "systems" / "cascade_erp"

    def plan(self, run_dir: Path) -> list[str]:
        return [f"{self.engine} --script <SET TIMER ON + {CASCADE_SPEC.relative_to(DATA).as_posix()}>   "
                f"(cwd {DATA}); graded by tools/cascade_erp/aif169/cmp.py"] * int(self.r["REPEATS"])

    def built(self) -> bool:
        return (self.bundle_dir / "dbf").is_dir() and (self.bundle_dir / "sqlite" /
                                                       "cascade_precision_mfg_erp.sqlite").is_file()

    def build(self, log) -> None:
        raise RecipeError("the Cascade ERP tables ship in the tree (systems/cascade_erp/dbf); restore them from git")

    def oracle_version(self) -> str:
        return "engine SQLITE (" + sqlite_version() + " in Python)"

    def cook_once(self, work: Path, log) -> dict:
        work.mkdir(parents=True, exist_ok=True)
        dts = work / "cascade_run.dts"
        dts.write_text("SET TIMER ON\n" + CASCADE_SPEC.read_text(encoding="utf-8"), encoding="utf-8")
        r = subprocess.run([str(self.engine), "--script", str(dts)], cwd=DATA, capture_output=True,
                           stdin=subprocess.DEVNULL, timeout=int(self.r["TIMEOUT_S"]) * 10)
        raw = (r.stdout + r.stderr).decode("utf-8", "replace").splitlines()
        (work / "oracle_engine_transcript.txt").write_text("\n".join(raw) + "\n", encoding="utf-8")
        return self.parse_saved(work)

    def parse_saved(self, work: Path) -> dict:
        """Grade oracle_engine_transcript.txt (the engine's whole output) and write oracle_report.txt."""
        sys.path.insert(0, str(ROOT / "tools" / "cascade_erp" / "aif169"))
        sys.path.insert(0, str(TPCH / "scripts"))
        import cmp as casor        # noqa: E402  (the battery's own grader)
        import tpch_bundle as tb   # noqa: E402  (strip_timer)
        tr = work / "oracle_engine_transcript.txt"
        if not tr.is_file():
            raise RecipeError(f"{work} has no oracle_engine_transcript.txt")
        raw = tr.read_text(encoding="utf-8", errors="replace").splitlines()
        lines = [re.sub(r"^(\. )+", "", ln) for ln in raw]
        clean, timings = tb.strip_timer(lines, begin_end=CASCADE_MARK)
        items, report = [], []
        for qid, verdict, rows, detail in casor.grade(clean):
            n = qid[1:]
            v = {"PASS": "PASS", "MISMATCH": "FAIL", "ERROR": "FAIL"}[verdict]
            if v == "PASS" and rows == 0:
                v = "PASS-EMPTY"
            eng, ora = timings.get("S" + n), timings.get("O" + n)
            items.append({"ITEM": qid, "VERDICT": v, "ROWS": rows,
                          "ENGINE_MS": eng * 1000 if eng is not None else None,
                          "ORACLE_MS": ora * 1000 if ora is not None else None, "PEAK_MB": None,
                          "WHY": (detail[0] if detail else "")[:120]})
            report.append(f"{verdict} {qid}: {rows} row(s)"
                          + (f"; in-session engine {eng * 1000:.0f} ms, sqlite {ora * 1000:.0f} ms"
                             if eng is not None and ora is not None else "") + "".join("\n" + d for d in detail))
        n_fail = sum(1 for i in items if i["VERDICT"] == "FAIL")
        report.append(f"TOTAL {len(items) - n_fail}/{len(items)} pass")
        (work / "oracle_report.txt").write_text("\n".join(report) + "\n", encoding="utf-8")
        if not items:
            raise RecipeError(f"the Cascade battery produced nothing to grade; read {tr}")
        return {"items": items, "N_ITEMS": len(items), "N_PASS": len(items) - n_fail, "N_FAIL": n_fail,
                "N_GAP": 0, "N_ERROR": 0}


# ---------------------------------------------------------------- the SQL server, timed from a client
class SqldAdapter(Adapter):
    """x64base_sqld over Cascade ERP, asked by the JavaScript client (sqld_timing.mjs, read-only).
    The server is a scratch one: sqld_test_host starts it with its own logins and a free port, so the
    house server is not touched. An item is one job; its time is the median of 50 rounds."""
    family = "sqld"
    bundle_dir = DATA / "systems" / "cascade_erp"

    def programs(self) -> tuple[Path, Path]:
        """(x64base_sqld, sqld_test_host): the newest folder under build*/ that holds both."""
        exe = ".exe" if os.name == "nt" else ""
        given = os.environ.get("X64BASE_SQLD_DIR")
        folders = [Path(given)] if given else [Path(p).parent for pat in ("build*/Release", "build*", "out/build/*")
                                               for p in glob.glob(str(ROOT / pat / f"x64base_sqld{exe}"))]
        pairs = [(d / f"x64base_sqld{exe}", d / f"sqld_test_host{exe}") for d in folders]
        pairs = [p for p in pairs if p[0].is_file() and p[1].is_file()]
        if not pairs:
            raise RecipeError("no x64base_sqld with sqld_test_host beside it: build them (Windows: .\\build.ps1 "
                              "-WithTests) or name their folder in X64BASE_SQLD_DIR")
        return max(pairs, key=lambda p: p[0].stat().st_mtime)

    def measured(self) -> tuple[Path, str]:
        sqld = self.programs()[0]
        r = subprocess.run([str(sqld), "--version"], capture_output=True, text=True, timeout=60)
        return sqld, one_line(r.stdout)[:60] or "unknown"

    def oracle_version(self) -> str:
        return "none"

    def plan(self, run_dir: Path) -> list[str]:
        return [f"sqld_test_host x64base_sqld <scratch folder> cascade={self.bundle_dir / 'dbf'}",
                f"node {HERE / 'sqld_timing.mjs'} 127.0.0.1:<port>/cascade member.ai.sqldtest <token file> "
                f"{self.need('rounds')} --json   (x {self.r['REPEATS']})"]

    def cook_once(self, work: Path, log) -> dict:
        import tempfile
        sqld, host = self.programs()
        node = shutil.which("node")
        if not node:
            raise RecipeError("Node.js is not on PATH; the JavaScript client needs 20.9 or later")
        work.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="sqld_recipe_", ignore_cleanup_errors=True) as tmp:
            scratch = Path(tmp) / "server"
            with (work / "host.log").open("w", encoding="utf-8") as out:
                p = subprocess.Popen([str(host), str(sqld), str(scratch), f"cascade={self.bundle_dir / 'dbf'}"],
                                     stdin=subprocess.PIPE, stdout=out, stderr=subprocess.STDOUT)
                try:
                    for _ in range(300):
                        if (scratch / "port").exists() or p.poll() is not None:
                            break
                        time.sleep(0.1)
                    if not (scratch / "port").exists():
                        raise RecipeError(f"the scratch server did not start: {tail(work / 'host.log')}")
                    r = subprocess.run([node, str(HERE / "sqld_timing.mjs"),
                                        f"127.0.0.1:{(scratch / 'port').read_text().strip()}/cascade", "member.ai.sqldtest",
                                        str(scratch / "token"), self.need("rounds"), "--json"],
                                       capture_output=True, stdin=subprocess.DEVNULL, timeout=int(self.r["TIMEOUT_S"]))
                finally:
                    p.stdin.close()          # the host stops its server when its input ends
                    try:
                        p.wait(30)
                    except subprocess.TimeoutExpired:
                        p.kill()
        if r.returncode != 0:
            raise RecipeError(f"sqld_timing.mjs failed: {r.stderr.decode('utf-8', 'replace').strip()[-400:]}")
        (work / "timing.json").write_bytes(r.stdout)
        return self.parse_saved(work)

    def parse_saved(self, work: Path) -> dict:
        path = work / "timing.json"
        if not path.is_file():
            raise RecipeError(f"{work} has no timing.json")
        doc = json.loads(path.read_text(encoding="utf-8"))
        items = [{"ITEM": i["name"], "VERDICT": "PASS" if i["rows"] > 0 else "FAIL", "ROWS": i["rows"],
                  "ENGINE_MS": i["median"], "ORACLE_MS": None, "PEAK_MB": None,
                  "WHY": f"median of {doc['rounds']}; min {i['min']:.1f}, p90 {i['p90']:.1f}, max {i['max']:.1f}"
                         + ("" if i["rows"] > 0 else "; no rows came back")} for i in doc["items"]]
        n_fail = sum(1 for i in items if i["VERDICT"] == "FAIL")
        return {"items": items, "N_ITEMS": len(items), "N_PASS": len(items) - n_fail, "N_FAIL": n_fail,
                "N_GAP": 0, "N_ERROR": 0, "METRIC": f"login {doc['login']:.0f} ms; node {doc['node']}"}


ADAPTERS = {"tpch": TpchAdapter, "tpcds": TpcdsAdapter, "tpcc": TpccAdapter, "tpce": TpceAdapter,
            "chinook": ChinookAdapter, "northwind": NorthwindAdapter, "psap": PsapAdapter, "cascade": CascadeAdapter,
            "sqld": SqldAdapter}


# --------------------------------------------------------------------------
# compare
# --------------------------------------------------------------------------
def median_by_item(items: list[dict], key: str) -> dict:
    vals: dict[str, list[float]] = {}
    for i in items:
        if i.get(key) is not None and str(i.get(key)).strip() != "":
            vals.setdefault(i["ITEM"], []).append(float(i[key]))
    return {k: statistics.median(v) for k, v in vals.items()}


def compare_items(old: list[dict], new: list[dict], band_pct: float, key: str = "ENGINE_MS") -> dict:
    """Per-item median ms (engine by default), old vs new. Flags only changes outside the band and
    above the noise floor. Returns rows plus the slower and faster lists."""
    a, b = median_by_item(old, key), median_by_item(new, key)
    rows, slower, faster = [], [], []
    for item in sorted(set(a) | set(b)):
        x, y = a.get(item), b.get(item)
        flag = ""
        if x is not None and y is not None and max(x, y) >= NOISE_FLOOR_MS and x > 0:
            change = (y - x) / x * 100.0
            if change > band_pct:
                flag = "SLOWER"
                slower.append(item)
            elif change < -band_pct:
                flag = "FASTER"
                faster.append(item)
        rows.append((item, x, y, flag))
    # The total covers only items timed on BOTH sides, so a query that starts (or stops) being
    # answered does not read as a speed change; such items are counted apart (R2).
    both = [k for k in a if k in b]
    tx, ty = sum(a[k] for k in both), sum(b[k] for k in both)
    total_change = (ty - tx) / tx * 100.0 if tx > 0 else 0.0
    return {"rows": rows, "slower": slower, "faster": faster, "total_old": tx, "total_new": ty,
            "total_change": total_change, "one_side": len(set(a) ^ set(b))}


def print_compare(c: dict, a_id: str, b_id: str, band: float) -> None:
    print(f"compare {a_id} -> {b_id} (band {band:g}%, items under {NOISE_FLOOR_MS:g} ms never flagged)")
    print(f"{'item':<10} {'old ms':>10} {'new ms':>10} {'change':>8}")
    for item, x, y, flag in c["rows"]:
        ch = f"{(y - x) / x * 100:+.0f}%" if x and y is not None else "-"
        print(f"{item:<10} {'-' if x is None else f'{x:.0f}':>10} {'-' if y is None else f'{y:.0f}':>10} "
              f"{ch:>8} {flag}")
    print(f"TOTAL engine ms {c['total_old']:.0f} -> {c['total_new']:.0f} ({c['total_change']:+.1f}%); "
          f"slower {len(c['slower'])}, faster {len(c['faster'])}"
          + (f"; {c['one_side']} item(s) timed on one side only, left out of the total" if c.get("one_side") else ""))


# --------------------------------------------------------------------------
# commands
# --------------------------------------------------------------------------
def card(r: dict) -> str:
    return "\n".join([
        f"{r['RECIPE_ID']} v{r['VERSION']} -- {r['TITLE']}",
        f"  ingredients: {r['FAMILY']} {r['SCALE']}" + (f" seed {r['SEED']}" if r['SEED'] else ""),
        f"  equipment:   engine path {r['PATH']}, flavor {r['FLAVOR']}, SET PARALLEL {r['PARALLEL']}; "
        f"oracle {r['ORACLE']} (threads {r['ORACLE_THREADS'] or 'default'})",
        f"  serving:     {r['REPEATS']} repeat(s), median per item; band {r['BAND_PCT']}%; "
        f"timeout {r['TIMEOUT_S']} s",
        f"  tier:        {r['TIER']} (about {r['EST_MIN']} min)" + (f"; external {r['EXTERNAL']}" if r['EXTERNAL'] else ""),
        f"  status:      {r['STATUS']}" + (f"; {r['NOTES']}" if r['NOTES'] else ""),
    ])


def one_line(s: str) -> str:
    return " ".join(s.split())


# --------------------------------------------------------------------------
# recipe cards for the user manual (R3): generated from the catalog, never typed
# --------------------------------------------------------------------------
CARDS_BEGIN = "<!-- recipe-cards:begin (generated by tools/recipes/run_recipe.py cards --write; do not edit) -->"
CARDS_END = "<!-- recipe-cards:end -->"
MANUAL_PAGE = ROOT / "docs" / "manuals" / "user" / "benchmark-recipes.md"
ORACLE_WORDS = {"duckdb": "DuckDB", "sqlite": "SQLite", "none": "none"}


def cards_markdown(catalog: list[dict]) -> str:
    out = [CARDS_BEGIN, ""]
    for tier in TIERS:
        rows = [r for r in catalog if r["TIER"] == tier]
        if not rows:
            continue
        out += [f"### {tier.capitalize()} recipes", ""]
        for r in rows:
            oracle = ORACLE_WORDS.get(r["ORACLE"], r["ORACLE"])
            if r["ORACLE_THREADS"]:
                oracle += f" (threads {r['ORACLE_THREADS'].replace(',', ' and ')})"
            out += [f"#### `{r['RECIPE_ID']}` (version {r['VERSION']})", "",
                    f"{r['TITLE']}.", "",
                    "| Part | Value |", "| --- | --- |",
                    f"| Ingredients | family `{r['FAMILY']}`, scale `{r['SCALE']}`"
                    + (f", seed `{r['SEED']}`" if r["SEED"] else "") + " |",
                    f"| Equipment | path `{r['PATH']}`, flavor `{r['FLAVOR']}`, SET PARALLEL {r['PARALLEL']}; oracle {oracle} |",
                    f"| Serving | {r['REPEATS']} repeat(s), median per item; compare band {r['BAND_PCT']}%; "
                    f"timeout {r['TIMEOUT_S']} s per statement |",
                    f"| Time | about {r['EST_MIN']} min |"]
            if r["EXTERNAL"]:
                out.append(f"| Needs | `{r['EXTERNAL']}` (kept outside every repository) |")
            out.append(f"| Status | {r['STATUS']} |")
            if r["NOTES"]:
                out.append(f"| Notes | {r['NOTES'].replace('|', '/')} |")
            cmd = f"run {r['RECIPE_ID']}" + (" --milestone" if tier == "milestone" else "")
            out += ["", f"Cook it: `run_recipe.py {cmd}`", ""]
    out.append(CARDS_END)
    return "\n".join(out)


def splice_cards(page: str, block: str) -> str:
    if CARDS_BEGIN not in page or CARDS_END not in page:
        raise RecipeError("the manual page has no recipe-cards markers")
    head, rest = page.split(CARDS_BEGIN, 1)
    _old, tail = rest.split(CARDS_END, 1)
    return head + block + tail


def pass_check(root: Path, tier: str, timeout_s: int = 3 * 3600,
               dry_run: bool = False) -> tuple[str, float, str, list[dict]]:
    """PASS.RECIPES.<TIER> (R4): cook one tier in a child process and turn each recipe's verdict
    into a pass finding. FAIL and ERROR are FAIL (alerted by the pass runner); REVIEW (slower than
    the band) is a REVIEW finding, never an alert. OK recipes leave no finding, so an earlier one
    closes. Returns the pass runner's check tuple: (verdict, metric, summary, findings)."""
    cmd = [sys.executable, str(root / "tools" / "recipes" / "run_recipe.py"), "run", "--tier", tier, "--keep-going"]
    if dry_run:      # the pass runner's --dry-run: print the plan, cook nothing, write nothing
        r = subprocess.run(cmd + ["--dry-run"], cwd=root, capture_output=True, timeout=300, stdin=subprocess.DEVNULL)
        n = len(re.findall(r"^  would run:", (r.stdout + r.stderr).decode("utf-8", "replace"), re.M))
        if r.returncode != 0:
            text = one_line((r.stdout + r.stderr).decode("utf-8", "replace")[-300:])
            return "REVIEW", 0.0, f"{tier} tier: dry run, plan refused (exit {r.returncode}): {text}", [
                {"key": f"PASS.RECIPES.{tier.upper()}:refused", "severity": "REVIEW",
                 "text": f"the {tier} plan was refused: {text}"}]
        return "OK", 0.0, f"{tier} tier: dry run, {n} recipe(s) planned, nothing cooked", []
    t0 = time.perf_counter()
    try:
        r = subprocess.run(cmd, cwd=root, capture_output=True, timeout=timeout_s, stdin=subprocess.DEVNULL)
    except subprocess.TimeoutExpired:
        f = {"key": f"PASS.RECIPES.{tier.upper()}:timeout", "severity": "FAIL",
             "text": f"the {tier} cook did not finish in {timeout_s // 60} min"}
        return "FAIL", 0.0, f["text"], [f]
    text = (r.stdout + r.stderr).decode("utf-8", "replace")
    (BENCH / "_work").mkdir(parents=True, exist_ok=True)
    (BENCH / "_work" / f"pass_{tier}.txt").write_text(text, encoding="utf-8")
    verdict, ok, n, parts, finds = pass_findings(text, r.returncode, tier)
    summary = (f"{tier} tier: {n} recipe(s), {ok} OK in {time.perf_counter() - t0:.0f} s"
               + (": " + "; ".join(parts) if parts else "") + f"; output in {(BENCH / '_work').relative_to(root).as_posix()}/pass_{tier}.txt")
    return verdict, float(ok), summary, finds


def pass_findings(text: str, returncode: int, tier: str):
    """A tier cook's output -> (verdict, n OK, n recipes, short parts, findings)."""
    verdicts = re.findall(r"^VERDICT (\w+) (\S+?): (.*)$", text, re.M)
    finds, ok, parts = [], 0, []
    for v, rid, rest in verdicts:
        m = re.search(r"engine ([\d.]+) s vs (\w+) ([\d.]+) s", rest)
        parts.append(f"{rid} {v}" + (f" {m.group(1)}/{m.group(3)} s" if m else ""))
        if v == "OK":
            ok += 1
            continue
        sev = "REVIEW" if v == "REVIEW" else "FAIL"
        finds.append({"key": f"PASS.RECIPES:{rid}", "severity": sev, "text": f"{rid} {v}: {one_line(rest)[:300]}"})
    refused = re.search(r"^REFUSED: (.*)$", text, re.M)
    if refused or (returncode == 2 and not verdicts):
        why = refused.group(1) if refused else f"exit 2: {one_line(text[-300:])}"
        sev = "REVIEW" if "another cook is running" in why else "FAIL"
        finds.append({"key": f"PASS.RECIPES.{tier.upper()}:refused", "severity": sev,
                      "text": f"the {tier} cook was refused: {one_line(why)[:300]}"})
    verdict = "OK"
    for f in finds:
        if f["severity"] == "FAIL":
            verdict = "FAIL"
        elif verdict == "OK":
            verdict = "REVIEW"
    return verdict, ok, len(verdicts), parts, finds


def pick(catalog: list[dict], ids: list[str], tier: str | None) -> list[dict]:
    if tier:
        return [r for r in catalog if r["TIER"] == tier and r["STATUS"] == "active"]
    by = {r["RECIPE_ID"]: r for r in catalog}
    missing = [i for i in ids if i not in by]
    if missing:
        raise RecipeError(f"no such recipe: {', '.join(missing)} (see: run_recipe.py list)")
    return [by[i] for i in ids]


def resolve_engine(a) -> Path:
    src = Path(a.engine) if a.engine else find_built_engine()
    if src is None:
        raise RecipeError("no built engine found under build*/; pass --engine <path of dottalkpp>")
    return stage_engine(src.resolve())


def last_runs(store: BenchStore, recipe_id: str | None = None) -> list[dict]:
    runs = store.read("SYSBENCHRUN", [f for f in SYSBENCHRUN if f[1] != "M"])
    if recipe_id:
        runs = [r for r in runs if r["RECIPE_ID"] == recipe_id]
    return sorted(runs, key=lambda r: r["STARTED"])


def items_of(store: BenchStore, run_id: str) -> list[dict]:
    rows = [r for r in store.read("SYSBENCHITEM", SYSBENCHITEM) if r["RUN_ID"] == run_id]
    for r in rows:
        r["ENGINE_MS"] = float(r["ENGINE_MS"]) if r["ENGINE_MS"].strip() else None
    return rows


def ledger_items(run_id: str, items: list[dict]) -> list[dict]:
    def ms(v):
        return "" if v is None else f"{float(v):.1f}"
    return [{"RUN_ID": run_id, "ITEM": i["ITEM"][:40], "REPEAT": i.get("REPEAT", 1), "VERDICT": i["VERDICT"],
             "ROWS": i["ROWS"], "ENGINE_MS": ms(i["ENGINE_MS"]), "ORACLE_MS": ms(i["ORACLE_MS"]),
             "PEAK_MB": ms(i["PEAK_MB"]), "WHY": i["WHY"]} for i in items]


def import_run(a, recipe: dict, store: BenchStore, engine: Path, log) -> str:
    """Put older evidence in the ledger as a run of this recipe (R2: the 2026-12-15 comparison series).
    The folder must hold what one repeat of a cook leaves (the adapter's parse_saved reads it), so an
    imported run is graded by the same code as a cooked one. Nothing is re-run. Importing the same
    folder twice (same STARTED) is refused as already present, so the step can be repeated safely."""
    src = Path(a.source).resolve()
    if not src.is_dir():
        raise RecipeError(f"--from {src}: no such folder")
    if not re.fullmatch(r"[0-9A-Fa-f]{64}", a.exe_sha or ""):
        raise RecipeError("--exe-sha needs the engine's 64-hex SHA-256 (the exe the evidence was made with)")
    adapter_cls = ADAPTERS.get(recipe["FAMILY"])
    if adapter_cls is None:
        raise RecipeError(f"{recipe['RECIPE_ID']}: no adapter for family {recipe['FAMILY']}")
    adapter = adapter_cls(recipe, sys.executable, None, engine)
    res = adapter.parse_saved(src)
    if a.started:
        started = dt.datetime.fromisoformat(a.started.replace("Z", "+00:00"))
        if started.tzinfo is None:
            raise RecipeError("--started needs a time zone (e.g. 2026-12-15T18:05:00-08:00)")
    else:
        newest = max(p.stat().st_mtime for p in src.iterdir() if p.is_file())
        started = dt.datetime.fromtimestamp(newest, dt.timezone.utc)
    started = started.astimezone(dt.timezone.utc).replace(microsecond=0)
    run_id = f"{started:%Y%m%dT%H%M%SZ}.{recipe['RECIPE_ID']}"[:60]
    if any(r["RUN_ID"] == run_id for r in last_runs(store, recipe["RECIPE_ID"])):
        log(f"already in the ledger: {run_id} (not imported again)")
        return "OK"
    run_dir = BENCH / "runs" / run_id
    (run_dir / "r1").mkdir(parents=True, exist_ok=True)
    for p in src.iterdir():
        if p.is_file():
            shutil.copy2(p, run_dir / "r1" / p.name)
    for i in res["items"]:
        i["REPEAT"] = 1
    eng_s = answered_seconds(res["items"], "ENGINE_MS")
    ora_s = answered_seconds(res["items"], "ORACLE_MS")
    verdict = "FAIL" if res["N_FAIL"] or res["N_ERROR"] else "OK"
    note = f"IMPORTED {a.label} from {src.as_posix()}"[:200]
    if res.get("METRIC"):
        note += "; " + res["METRIC"]
    row = {"RUN_ID": run_id, "RECIPE_ID": recipe["RECIPE_ID"], "RECIPE_VER": recipe["VERSION"],
           "STARTED": stamp(started), "ENDED": stamp(started), "HOST": a.host or rp.host_name(),
           "OS": (a.os or f"{platform.system()} {platform.release()}")[:20], "CORES": a.cores or os.cpu_count() or 0,
           "EXE_SHA": a.exe_sha.lower(), "COMMIT": (a.commit or "")[:12], "ENGINE_VER": (a.engine_ver or "imported")[:60],
           "FLAVOR": recipe["FLAVOR"], "PARALLEL": recipe["PARALLEL"], "ORACLE": recipe["ORACLE"],
           "ORACLE_VER": (a.oracle_ver or "")[:30], "REPEATS": 1, "N_ITEMS": res["N_ITEMS"],
           "N_PASS": res["N_PASS"], "N_FAIL": res["N_FAIL"], "N_GAP": res["N_GAP"], "N_ERROR": res["N_ERROR"],
           "ENGINE_S": f"{eng_s:.3f}", "ORACLE_S": f"{ora_s:.3f}", "VERDICT": verdict, "BASE_RUN": "",
           "RUN_DIR": run_dir.relative_to(ROOT).as_posix()[:120], "NOTE": note}
    item_rows = ledger_items(run_id, res["items"])
    (run_dir / "run.json").write_text(json.dumps({"run": row, "items": item_rows}, indent=1) + "\n",
                                      encoding="utf-8")
    store.append("SYSBENCHRUN", SYSBENCHRUN, [row])
    store.append("SYSBENCHITEM", SYSBENCHITEM, item_rows)
    log(f"IMPORTED {recipe['RECIPE_ID']} as {run_id}: {res['N_PASS']}/{res['N_FAIL']}/{res['N_GAP']} "
        f"pass/fail/gap; engine {eng_s:.2f} s vs {recipe['ORACLE']} {ora_s:.2f} s"
        + (f"; {res['METRIC']}" if res.get("METRIC") else ""))
    return verdict


def cook(a, recipe: dict, store: BenchStore, engine: Path, log) -> str:
    check_tier(recipe, a.milestone)
    check_external(recipe)
    adapter_cls = ADAPTERS.get(recipe["FAMILY"])
    if adapter_cls is None:
        raise RecipeError(f"{recipe['RECIPE_ID']}: no adapter for family {recipe['FAMILY']}")
    duck = duckdb_path(a.duckdb) if adapter_cls.needs_duckdb else None
    adapter = adapter_cls(recipe, sys.executable, duck, engine)
    started = dt.datetime.now(dt.timezone.utc).replace(microsecond=0)
    run_id = f"{started:%Y%m%dT%H%M%SZ}.{recipe['RECIPE_ID']}"[:60]
    run_dir = BENCH / "runs" / run_id
    if a.dry_run:
        print(card(recipe))
        print("  would run:")
        for s in adapter.plan(run_dir):
            print(f"    {s}")
        return "OK"
    run_dir.mkdir(parents=True, exist_ok=True)
    log(f"cook {recipe['RECIPE_ID']} v{recipe['VERSION']} -> {run_dir.relative_to(ROOT).as_posix()}")
    if a.rebuild:
        adapter.build(log)
    else:
        adapter.prepare(log)
    repeats, all_items = [], []
    for k in range(1, int(recipe["REPEATS"]) + 1):
        t0 = time.perf_counter()
        res = adapter.cook_once(run_dir / f"r{k}", log)
        for i in res["items"]:
            i["REPEAT"] = k
        repeats.append(res)
        all_items += res["items"]
        log(f"repeat {k}: {res['N_PASS']} pass, {res['N_FAIL']} fail, {res['N_GAP']} gap, {res['N_ERROR']} error "
            f"of {res['N_ITEMS']}; engine (answered) {answered_seconds(res['items'], 'ENGINE_MS'):.2f} s; "
            f"{time.perf_counter() - t0:.0f} s wall")
    worst = max(repeats, key=lambda r: (r["N_FAIL"], r["N_ERROR"]))
    metrics = [r["METRIC"] for r in repeats if r.get("METRIC")]
    eng_s = statistics.median(answered_seconds(r["items"], "ENGINE_MS") for r in repeats)
    ora_s = statistics.median(answered_seconds(r["items"], "ORACLE_MS") for r in repeats)
    verdict, notes = "OK", []
    if worst["N_FAIL"] or worst["N_ERROR"]:
        verdict = "FAIL"
        notes.append(f"{worst['N_FAIL']} wrong answer(s), {worst['N_ERROR']} harness error(s)")
    # Compare with the last OK cook of the same recipe version on this host (ruling R-h).
    base = ""
    prior = [r for r in last_runs(store, recipe["RECIPE_ID"])
             if r["RECIPE_VER"].strip() == recipe["VERSION"] and r["HOST"] == rp.host_name()
             and r["VERDICT"] in ("OK", "REVIEW")]
    if prior:
        base = prior[-1]["RUN_ID"]
        band = float(recipe["BAND_PCT"])
        old_items = items_of(store, base)
        c = compare_items(old_items, all_items, band)
        ora = compare_items(old_items, all_items, band, key="ORACLE_MS")
        print_compare(c, base, run_id, band)
        is_review, why = review_call(c, ora, band)
        if ora.get("total_old"):
            log(f"oracle total {ora['total_old']:.0f} -> {ora['total_new']:.0f} ms ({ora['total_change']:+.1f}%)")
        if is_review and verdict == "OK":
            verdict = "REVIEW"
            notes.append(f"vs {base}: {why}: answer the four questions "
                         "(why slower, fixable, improvable, why others are better)")
        elif why:
            notes.append(f"vs {base}: {why}")
    else:
        notes.append("first cook of this recipe version on this host: no comparison")
    if metrics:
        notes.append(metrics[len(metrics) // 2])
    ended = dt.datetime.now(dt.timezone.utc).replace(microsecond=0)
    measured_exe, measured_ver = adapter.measured()
    row = {"RUN_ID": run_id, "RECIPE_ID": recipe["RECIPE_ID"], "RECIPE_VER": recipe["VERSION"],
           "STARTED": stamp(started), "ENDED": stamp(ended), "HOST": rp.host_name(),
           "OS": f"{platform.system()} {platform.release()}"[:20], "CORES": os.cpu_count() or 0,
           "EXE_SHA": sha256(measured_exe), "COMMIT": rp.git_head(ROOT), "ENGINE_VER": measured_ver,
           "FLAVOR": recipe["FLAVOR"], "PARALLEL": recipe["PARALLEL"], "ORACLE": recipe["ORACLE"],
           "ORACLE_VER": adapter.oracle_version()[:30],
           "REPEATS": recipe["REPEATS"], "N_ITEMS": worst["N_ITEMS"], "N_PASS": worst["N_PASS"],
           "N_FAIL": worst["N_FAIL"], "N_GAP": worst["N_GAP"], "N_ERROR": worst["N_ERROR"],
           "ENGINE_S": f"{eng_s:.3f}", "ORACLE_S": f"{ora_s:.3f}", "VERDICT": verdict, "BASE_RUN": base,
           "RUN_DIR": run_dir.relative_to(ROOT).as_posix()[:120], "NOTE": "; ".join(notes)}
    item_rows = ledger_items(run_id, all_items)
    (run_dir / "run.json").write_text(json.dumps({"run": row, "items": item_rows}, indent=1) + "\n",
                                      encoding="utf-8")
    store.append("SYSBENCHRUN", SYSBENCHRUN, [row])
    store.append("SYSBENCHITEM", SYSBENCHITEM, item_rows)
    if recipe["TIER"] == "milestone":
        # Ruling R-i: a milestone run row also lands in a tracked CSV beside the bundle's results,
        # so the evidence reaches history by PR (the x64 tables are gitignored machine state).
        dest = adapter.results_csv()
        new_file = not dest.is_file()
        with dest.open("a", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=[k for k, _t, _w in SYSBENCHRUN], lineterminator="\n")
            if new_file:
                w.writeheader()
            w.writerow({k: rp.ascii_only(rp.one_line(str(v))) for k, v in row.items()})
        log(f"milestone row appended to {dest.relative_to(ROOT).as_posix()} (commit it by PR)")
    log(f"VERDICT {verdict} {recipe['RECIPE_ID']}: {worst['N_PASS']}/{worst['N_FAIL']}/{worst['N_GAP']} "
        f"pass/fail/gap; engine {eng_s:.2f} s vs {recipe['ORACLE']} {ora_s:.2f} s (answered, in-session, median); "
        f"run {run_id}" + (f"; {row['NOTE']}" if row["NOTE"] else ""))
    return verdict


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n", 1)[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("list")
    p.add_argument("--tier", choices=TIERS)
    p = sub.add_parser("show")
    p.add_argument("id")
    p = sub.add_parser("cards", help="recipe cards for the user manual, from the catalog")
    g = p.add_mutually_exclusive_group()
    g.add_argument("--write", action="store_true", help=f"rewrite the cards block in {MANUAL_PAGE.relative_to(ROOT).as_posix()}")
    g.add_argument("--check", action="store_true", help="exit 1 when the manual's cards differ from the catalog")
    for name in ("run", "compare", "status", "seed", "import"):
        p = sub.add_parser(name)
        p.add_argument("--engine", help="the built dottalkpp to stage (default: newest under build*/)")
        if name == "run":
            p.add_argument("ids", nargs="*")
            p.add_argument("--tier", choices=TIERS)
            p.add_argument("--milestone", action="store_true", help="allow milestone recipes")
            p.add_argument("--rebuild", action="store_true", help="rebuild the tables before cooking")
            p.add_argument("--dry-run", action="store_true")
            p.add_argument("--keep-going", action="store_true",
                           help="a recipe that cannot cook is reported (VERDICT ERROR) and the rest still cook")
            p.add_argument("--duckdb", help="DuckDB CLI (default: X64BASE_DUCKDB, PATH, %%LOCALAPPDATA%%)")
        if name == "import":
            p.add_argument("id")
            p.add_argument("--from", dest="source", required=True,
                           help="folder holding one repeat's files (oracle_report.txt, per_query_detail.json, summaries...)")
            p.add_argument("--exe-sha", required=True, help="SHA-256 of the engine that made the evidence")
            p.add_argument("--started", help="ISO time with zone (default: newest file time in the folder)")
            p.add_argument("--label", default="baseline")
            p.add_argument("--host")
            p.add_argument("--os")
            p.add_argument("--cores", type=int)
            p.add_argument("--commit")
            p.add_argument("--engine-ver")
            p.add_argument("--oracle-ver")
        if name == "compare":
            p.add_argument("a")
            p.add_argument("b")
            p.add_argument("--recipe", help="needed when A or B is 'last' or 'prev'")
            p.add_argument("--band", type=float, help="override the recipe's band, in percent")
    a = ap.parse_args(argv)

    def log(msg: str) -> None:
        print(msg, flush=True)

    try:
        catalog = load_catalog()
        if a.cmd == "list":
            rows = [r for r in catalog if not a.tier or r["TIER"] == a.tier]
            print(f"{'RECIPE_ID':<28} {'v':>2} {'tier':<9} {'min':>4} {'status':<8} title")
            for r in rows:
                print(f"{r['RECIPE_ID']:<28} {r['VERSION']:>2} {r['TIER']:<9} {r['EST_MIN']:>4} "
                      f"{r['STATUS']:<8} {r['TITLE']}")
            return 0
        if a.cmd == "show":
            r = pick(catalog, [a.id], None)[0]
            print(card(r))
            return 0
        if a.cmd == "cards":
            block = cards_markdown(catalog)
            if not (a.write or a.check):
                print(block)
                return 0
            page = MANUAL_PAGE.read_text(encoding="utf-8")
            new = splice_cards(page, block)
            if a.check:
                if new != page:
                    print(f"STALE: {MANUAL_PAGE.relative_to(ROOT).as_posix()} cards differ from recipes.csv; "
                          "run: run_recipe.py cards --write")
                    return 1
                print(f"cards: {MANUAL_PAGE.relative_to(ROOT).as_posix()} matches recipes.csv ({len(catalog)} recipes)")
                return 0
            MANUAL_PAGE.write_text(new, encoding="utf-8", newline="\n")
            print(f"cards: wrote {len(catalog)} recipe card(s) into {MANUAL_PAGE.relative_to(ROOT).as_posix()}")
            return 0
        engine = resolve_engine(a)
        store = BenchStore(ROOT, engine)
        store.upgrade()
        store.rebuild("SYSRECIPE", SYSRECIPE, table_rows(catalog))
        if a.cmd == "seed":
            print(f"SYSRECIPE rebuilt: {len(catalog)} recipe(s) in {store.dir}")
            return 0
        if a.cmd == "import":
            r = pick(catalog, [a.id], None)[0]
            with CookLock(BENCH / "_cook.lock"):
                return EXIT[import_run(a, r, store, engine, log)]
        if a.cmd == "status":
            runs = last_runs(store)
            latest = {}
            for r in runs:
                latest[r["RECIPE_ID"]] = r
            print(f"{'RECIPE_ID':<28} {'last run (UTC)':<16} {'verdict':<8} {'p/f/g':<9} {'engine s':>9} "
                  f"{'oracle s':>9} host")
            for rec in catalog:
                r = latest.get(rec["RECIPE_ID"])
                if r is None:
                    print(f"{rec['RECIPE_ID']:<28} {'never':<16}")
                    continue
                t = re.sub(r"\D", "", r["STARTED"])
                when = f"{t[0:4]}-{t[4:6]}-{t[6:8]} {t[8:10]}:{t[10:12]}" if len(t) >= 12 else r["STARTED"]
                print(f"{rec['RECIPE_ID']:<28} {when:<16} {r['VERDICT']:<8} "
                      f"{r['N_PASS'].strip()}/{r['N_FAIL'].strip()}/{r['N_GAP'].strip():<5} "
                      f"{float(r['ENGINE_S']):>9.2f} {float(r['ORACLE_S']):>9.2f} {r['HOST']}")
            return 0
        if a.cmd == "compare":
            ids = []
            for x in (a.a, a.b):
                if x in ("last", "prev"):
                    if not a.recipe:
                        raise RecipeError("'last' and 'prev' need --recipe")
                    runs = last_runs(store, a.recipe)
                    need = 1 if x == "last" else 2
                    if len(runs) < need:
                        raise RecipeError(f"{a.recipe} has {len(runs)} run(s)")
                    ids.append(runs[-need]["RUN_ID"])
                else:
                    ids.append(x)
            band = a.band
            if band is None:
                rid = a.recipe or next((r["RECIPE_ID"] for r in last_runs(store) if r["RUN_ID"] == ids[1]), "")
                band = float(next((r["BAND_PCT"] for r in catalog if r["RECIPE_ID"] == rid), 10))
            old_items, new_items = items_of(store, ids[0]), items_of(store, ids[1])
            c = compare_items(old_items, new_items, band)
            ora = compare_items(old_items, new_items, band, key="ORACLE_MS")
            print_compare(c, ids[0], ids[1], band)
            if ora.get("total_old"):
                print(f"oracle total {ora['total_old']:.0f} -> {ora['total_new']:.0f} ms ({ora['total_change']:+.1f}%)")
            is_review, why = review_call(c, ora, band)
            print(("REVIEW: " if is_review else "OK: ") + (why or "inside the band"))
            return 3 if is_review else 0
        # run
        recipes = pick(catalog, a.ids, a.tier)
        if not recipes:
            raise RecipeError("nothing to cook: name recipe ids or --tier")
        log(f"engine: {engine} (sha256 {sha256(engine)[:16]}...); {engine_version(engine)}")
        worst, errors = "OK", 0
        with CookLock(BENCH / "_cook.lock"):
            for r in recipes:
                try:
                    v = cook(a, r, store, engine, log)
                except (RecipeError, OSError, ValueError, subprocess.SubprocessError) as ex:
                    if not a.keep_going:
                        raise
                    # A scheduled cook (R4) goes on to the next recipe; this one is a harness error.
                    log(f"VERDICT ERROR {r['RECIPE_ID']}: {type(ex).__name__}: {one_line(str(ex))[:300]}")
                    errors += 1
                    continue
                worst = max(worst, v, key=lambda x: EXIT[x])
        return 2 if errors else EXIT[worst]
    except RecipeError as ex:
        print(f"REFUSED: {ex}", file=sys.stderr)
        return 2
    except (OSError, ValueError, subprocess.SubprocessError) as ex:
        print(f"ERROR: {type(ex).__name__}: {ex}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
