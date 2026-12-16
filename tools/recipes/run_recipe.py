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
"""run_recipe.py -- the benchmark recipe book (AIF-207): list, show, run, compare, status, seed.

A RECIPE is one row of tools/recipes/recipes.csv: which data set and scale, which engine path,
flavor and parallel setting, which oracle, how many repeats, which tier. Cooking a recipe runs
the steps the family's bundle already owns (for TPC-H: tpch_bundle.py gen and oracle, or
tpch_sf_per_query.py at scale factor 1) and writes the result to two x64 tables you can read
with SQLSEL. Plan, prior art and the owner's rulings R-a..R-l (all as proposed, 2026-12-16 PT):
docs/maintenance/lanes/benchmark_recipes/BENCHMARK_RECIPE_BOOK_PLAN_V1.md

  list [--tier T]        the catalog (read from the CSV, the reviewable source)
  show ID                one recipe card and the exact commands a cook runs
  run ID... | --tier T   cook; --milestone is required for milestone recipes; --dry-run plans only
  compare A B            item by item; A and B are run ids, or 'last' / 'prev' with --recipe
  status                 last cook per recipe
  seed                   rebuild SYSRECIPE from the CSV (every run does this too)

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
PATHS = {"tpch": ("sqlsel", "sqlsel-per-query")}
ORACLES = ("duckdb", "sqlite", "none")
EXIT = {"OK": 0, "REVIEW": 3, "FAIL": 4}
NOISE_FLOOR_MS = 20.0      # items faster than this on both sides are never flagged (timer noise)

# (field, type, width). An N width may carry decimals ("12,3"): run_passes formats it as N(12,3).
SYSRECIPE = [("RECIPE_ID", "C", 40), ("VERSION", "N", "4"), ("FAMILY", "C", 12), ("TITLE", "C", 80),
             ("SCALE", "C", 40), ("SEED", "C", 12), ("PATH", "C", 20), ("FLAVOR", "C", 10),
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
SYSBENCHITEM = [("RUN_ID", "C", 60), ("ITEM", "C", 12), ("REPEAT", "N", "3"), ("VERDICT", "C", 10),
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

    def __init__(self, root: Path, exe: Path):
        super().__init__(root, exe)
        self.dir = self.data / "bench"
        self.work = self.dir / "_work"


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
    p = Path(path.strip())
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
# the TPC-H adapter: the bundle owns every step; this only calls it
# --------------------------------------------------------------------------
class TpchAdapter:
    family = "tpch"

    def __init__(self, recipe: dict, py: str, duck: str, engine: Path):
        self.r, self.py, self.duck, self.engine = recipe, py, duck, engine
        self.sf = scale_of(recipe).get("sf")
        if not self.sf:
            raise RecipeError(f"{recipe['RECIPE_ID']}: SCALE needs sf=<scale factor>")
        self.sfdir = TPCH / ("sf" + self.sf.replace(".", "_"))
        self.bundle = TPCH / "scripts" / "tpch_bundle.py"
        self.per_query = TPCH / "scripts" / "tpch_sf_per_query.py"

    def plan(self, run_dir: Path) -> list[str]:
        steps = []
        if not (self.sfdir / "tpch_contract.json").is_file():
            steps.append(f"{self.py} -I {self.bundle} gen --sf {self.sf} --duckdb {self.duck}")
        if not self.built():
            steps.append(f"{self.engine} --script {self.sfdir / 'scripts' / 'build.dts'}   (cwd {DATA})")
        for k in range(1, int(self.r["REPEATS"]) + 1):
            steps.append(" ".join(self.oracle_cmd(run_dir / f"r{k}")))
        return steps

    def results_csv(self) -> Path:
        return TPCH / "results" / "RECIPE_MILESTONE_RUNS.csv"

    def built(self) -> bool:
        return all((self.sfdir / "dbf" / f"{t}.dbf").is_file()
                   for t in ("region", "nation", "part", "supplier", "partsupp", "customer", "orders", "lineitem"))

    def oracle_cmd(self, work: Path) -> list[str]:
        if self.r["PATH"] == "sqlsel-per-query":
            return [self.py, "-I", str(self.per_query), "--sf", self.sf, "--engine", str(self.engine),
                    "--duckdb", self.duck, "--timeout", self.r["TIMEOUT_S"], "--work", str(work)]
        return [self.py, "-I", str(self.bundle), "oracle", "--sf", self.sf, "--duckdb", self.duck,
                "--engine", str(self.engine), "--engine-parallel", self.r["PARALLEL"],
                "--duckdb-threads", self.r["ORACLE_THREADS"] or "default"]

    def prepare(self, log) -> None:
        if not (self.sfdir / "tpch_contract.json").is_file():
            log(f"generate: tpch_bundle.py gen --sf {self.sf}")
            r = subprocess.run([self.py, "-I", str(self.bundle), "gen", "--sf", self.sf, "--duckdb", self.duck],
                               capture_output=True, text=True, encoding="utf-8", errors="replace")
            if r.returncode != 0:
                raise RecipeError(f"generate failed: {(r.stderr or r.stdout).strip()[-400:]}")
        if self.built():
            log("build: tables present, not rebuilt (use --rebuild to rebuild)")
            return
        self.build(log)

    def build(self, log) -> None:
        for d in ("proofs", "dbf", "indexes", "lmdb"):
            (self.sfdir / d).mkdir(parents=True, exist_ok=True)
        dts = self.sfdir / "scripts" / "build.dts"
        log(f"build: {dts.relative_to(DATA).as_posix()} with the staged engine")
        t0 = time.perf_counter()
        r = subprocess.run([str(self.engine), "--script", str(dts)], cwd=DATA, capture_output=True,
                           stdin=subprocess.DEVNULL)
        text = (r.stdout + r.stderr).decode("utf-8", "replace")
        (self.sfdir / "proofs" / "build_transcript.txt").write_text(text, encoding="utf-8")
        contract = json.loads((self.sfdir / "tpch_contract.json").read_text(encoding="utf-8"))
        want = [int(v["rows"]) for v in contract["tables"].values()]
        got = [int(x) for x in re.findall(r"Rows imported: (\d+)", text)]
        if got != want:
            raise RecipeError(f"build: rows imported {got} vs contract {want}; "
                              f"read {self.sfdir / 'proofs' / 'build_transcript.txt'}")
        n_lmdb = text.count("BUILDLMDB: done OK")
        if n_lmdb != len(want):
            raise RecipeError(f"build: BUILDLMDB finished {n_lmdb} of {len(want)}")
        log(f"build: OK, {sum(want):,} rows in {time.perf_counter() - t0:.1f} s")

    def cook_once(self, work: Path, log) -> dict:
        work.mkdir(parents=True, exist_ok=True)
        cmd = self.oracle_cmd(work)
        timeout = int(self.r["TIMEOUT_S"]) * 40   # a whole repeat; the per-query runner kills single queries
        with (work / "runner_output.txt").open("w", encoding="utf-8") as out:
            r = subprocess.run(cmd, stdout=out, stderr=subprocess.STDOUT, timeout=timeout)
        if self.r["PATH"] == "sqlsel-per-query":
            detail = work / "per_query_detail.json"
            if not detail.is_file():
                raise RecipeError(f"the per-query runner wrote no {detail.name} (exit {r.returncode}); "
                                  f"read {work / 'runner_output.txt'}")
            return parse_per_query_detail(json.loads(detail.read_text(encoding="utf-8")))
        report = self.sfdir / "proofs" / "oracle_report.txt"
        if not report.is_file():
            raise RecipeError(f"the oracle wrote no report (exit {r.returncode}); read {work / 'runner_output.txt'}")
        for name in ("oracle_report.txt", "oracle_engine_transcript.txt", "oracle_run.dts"):
            src = self.sfdir / "proofs" / name
            if src.is_file():
                shutil.copy2(src, work / name)
        return parse_oracle_report(report.read_text(encoding="utf-8"))


ADAPTERS = {"tpch": TpchAdapter}


# --------------------------------------------------------------------------
# compare
# --------------------------------------------------------------------------
def median_by_item(items: list[dict], key: str) -> dict:
    vals: dict[str, list[float]] = {}
    for i in items:
        if i.get(key) is not None and str(i.get(key)).strip() != "":
            vals.setdefault(i["ITEM"], []).append(float(i[key]))
    return {k: statistics.median(v) for k, v in vals.items()}


def compare_items(old: list[dict], new: list[dict], band_pct: float) -> dict:
    """Per-item median engine ms, old vs new. Flags only changes outside the band and above the
    noise floor. Returns rows plus the slower and faster lists."""
    a, b = median_by_item(old, "ENGINE_MS"), median_by_item(new, "ENGINE_MS")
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
    tx, ty = sum(a.values()), sum(b.values())
    total_change = (ty - tx) / tx * 100.0 if tx > 0 else 0.0
    return {"rows": rows, "slower": slower, "faster": faster, "total_old": tx, "total_new": ty,
            "total_change": total_change}


def print_compare(c: dict, a_id: str, b_id: str, band: float) -> None:
    print(f"compare {a_id} -> {b_id} (band {band:g}%, items under {NOISE_FLOOR_MS:g} ms never flagged)")
    print(f"{'item':<10} {'old ms':>10} {'new ms':>10} {'change':>8}")
    for item, x, y, flag in c["rows"]:
        ch = f"{(y - x) / x * 100:+.0f}%" if x and y is not None else "-"
        print(f"{item:<10} {'-' if x is None else f'{x:.0f}':>10} {'-' if y is None else f'{y:.0f}':>10} "
              f"{ch:>8} {flag}")
    print(f"TOTAL engine ms {c['total_old']:.0f} -> {c['total_new']:.0f} ({c['total_change']:+.1f}%); "
          f"slower {len(c['slower'])}, faster {len(c['faster'])}")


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


def cook(a, recipe: dict, store: BenchStore, engine: Path, log) -> str:
    check_tier(recipe, a.milestone)
    check_external(recipe)
    adapter_cls = ADAPTERS.get(recipe["FAMILY"])
    if adapter_cls is None:
        raise RecipeError(f"{recipe['RECIPE_ID']}: no adapter for family {recipe['FAMILY']} yet (R1 = TPC-H only)")
    duck = duckdb_path(a.duckdb)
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
        c = compare_items(items_of(store, base), all_items, float(recipe["BAND_PCT"]))
        print_compare(c, base, run_id, float(recipe["BAND_PCT"]))
        if c["total_change"] > float(recipe["BAND_PCT"]) and verdict == "OK":
            verdict = "REVIEW"
            notes.append(f"slower than {base} by {c['total_change']:.1f}% (band {recipe['BAND_PCT']}%): "
                         "answer the four questions (why slower, fixable, improvable, why others are better)")
    else:
        notes.append("first cook of this recipe version on this host: no comparison")
    ended = dt.datetime.now(dt.timezone.utc).replace(microsecond=0)
    row = {"RUN_ID": run_id, "RECIPE_ID": recipe["RECIPE_ID"], "RECIPE_VER": recipe["VERSION"],
           "STARTED": stamp(started), "ENDED": stamp(ended), "HOST": rp.host_name(),
           "OS": f"{platform.system()} {platform.release()}"[:20], "CORES": os.cpu_count() or 0,
           "EXE_SHA": sha256(engine), "COMMIT": rp.git_head(ROOT), "ENGINE_VER": engine_version(engine),
           "FLAVOR": recipe["FLAVOR"], "PARALLEL": recipe["PARALLEL"], "ORACLE": recipe["ORACLE"],
           "ORACLE_VER": duckdb_version(duck) if recipe["ORACLE"] == "duckdb" else "",
           "REPEATS": recipe["REPEATS"], "N_ITEMS": worst["N_ITEMS"], "N_PASS": worst["N_PASS"],
           "N_FAIL": worst["N_FAIL"], "N_GAP": worst["N_GAP"], "N_ERROR": worst["N_ERROR"],
           "ENGINE_S": f"{eng_s:.3f}", "ORACLE_S": f"{ora_s:.3f}", "VERDICT": verdict, "BASE_RUN": base,
           "RUN_DIR": run_dir.relative_to(ROOT).as_posix()[:120], "NOTE": "; ".join(notes)}
    item_rows = [{"RUN_ID": run_id, "ITEM": i["ITEM"][:12], "REPEAT": i["REPEAT"], "VERDICT": i["VERDICT"],
                  "ROWS": i["ROWS"],
                  "ENGINE_MS": "" if i["ENGINE_MS"] is None else f"{float(i['ENGINE_MS']):.1f}",
                  "ORACLE_MS": "" if i["ORACLE_MS"] is None else f"{float(i['ORACLE_MS']):.1f}",
                  "PEAK_MB": "" if i["PEAK_MB"] is None else f"{float(i['PEAK_MB']):.1f}",
                  "WHY": i["WHY"]} for i in all_items]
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
    for name in ("run", "compare", "status", "seed"):
        p = sub.add_parser(name)
        p.add_argument("--engine", help="the built dottalkpp to stage (default: newest under build*/)")
        if name == "run":
            p.add_argument("ids", nargs="*")
            p.add_argument("--tier", choices=TIERS)
            p.add_argument("--milestone", action="store_true", help="allow milestone recipes")
            p.add_argument("--rebuild", action="store_true", help="rebuild the tables before cooking")
            p.add_argument("--dry-run", action="store_true")
            p.add_argument("--duckdb", help="DuckDB CLI (default: X64BASE_DUCKDB, PATH, %%LOCALAPPDATA%%)")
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
        engine = resolve_engine(a)
        store = BenchStore(ROOT, engine)
        store.rebuild("SYSRECIPE", SYSRECIPE, table_rows(catalog))
        if a.cmd == "seed":
            print(f"SYSRECIPE rebuilt: {len(catalog)} recipe(s) in {store.dir}")
            return 0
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
            c = compare_items(items_of(store, ids[0]), items_of(store, ids[1]), band)
            print_compare(c, ids[0], ids[1], band)
            return 3 if c["total_change"] > band else 0
        # run
        recipes = pick(catalog, a.ids, a.tier)
        if not recipes:
            raise RecipeError("nothing to cook: name recipe ids or --tier")
        log(f"engine: {engine} (sha256 {sha256(engine)[:16]}...); {engine_version(engine)}")
        worst = "OK"
        with CookLock(BENCH / "_cook.lock"):
            for r in recipes:
                v = cook(a, r, store, engine, log)
                worst = max(worst, v, key=lambda x: EXIT[x])
        return EXIT[worst]
    except RecipeError as ex:
        print(f"REFUSED: {ex}", file=sys.stderr)
        return 2
    except (OSError, ValueError, subprocess.SubprocessError) as ex:
        print(f"ERROR: {type(ex).__name__}: {ex}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
