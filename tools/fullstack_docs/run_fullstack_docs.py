#!/usr/bin/env python3
"""Full-stack documentation run driver (DRAFT; full-stack run 2, 2026-12-13; run 3, 2026-12-17).

Every stage wraps the exact command lines recorded in a run's
stage_commands.md. Nothing here commits, pushes or edits tracked files except
what the wrapped tool itself writes (CMDHELP rewrites dottalkpp/data/help; the
build stage redraws the command-reference figure when its counts are off).

  run_fullstack_docs.py --worktree D:\\code\\_wt --base <sha> [--stages a,b] [--run-id ID]

Each stage writes tmp/fullstack_run/<run-id>/<stage>/{report.md,result.json}
with status PASS, FAIL or NOT_RECORDED. The run stops at the first stage that
is not PASS. NOT_RECORDED means no repeatable command has been recorded for
that stage yet: it is a stop, not a skip, so a run never claims a stage it did
not do.

Stage order: audit, helpstore, metacollect, marks, harvest, promote, verify,
specs, mdo, build, glossary, catalogs, ddict, site, milestones, demo, matrix.
Run 4 (2026-12-19) added metacollect (Phase 5's program, built ON in the run's own
build dir and checked newer than its sources), promote (export -> promotion plan
-> apply, PASS at E5 14/14; the apply needs --promote-authorization, else the
stage stops AWAITING_OWNER), catalogs (command and function catalog pages synced
into the site worktree), ddict (native DDICT feed rebuilt and the pointer moved)
and matrix (website_matrix_check.py, last; any hard FAIL fails the run). Every
cmake waits for other builds on the host first. result.json carries the recipe
book version, which tracks the push (owner 2026-09-24; v7 = run 4).
"specs" creates the fixture folders the spec scripts
assume (OI-089), then runs each spec in its own datarun (--specs to choose).
"site" also regenerates the /eco/ ecoschema page (ecoschema_map.py) into the site
worktree, re-derives EVERY site authority against this engine tree, and fails on
drift from the engine (run 3), not only when check:freshness fails.

Interpreter: run under the repo .venv312 (Python 3.12 with PyYAML). The
worktree's own .venv312 is used when present, else --python.
Platform: Windows host (MSVC, datarun.ps1). Name the platform in any report.
"""
from __future__ import annotations

import argparse
import csv
import datetime as _dt
import json
import os
import re
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

STAGES = ["audit", "helpstore", "metacollect", "marks", "harvest", "promote", "verify",
          "specs", "mdo", "build", "glossary", "catalogs", "ddict", "site", "milestones",
          "demo", "matrix"]

# A stage that stopped because an OWNER act is due (run 4): the promotion
# apply needs the owner's hash-bound authorization envelope. It stops the run
# like FAIL, but nothing is broken; the result names what to write.
AWAITING_OWNER = "AWAITING_OWNER"

RECIPE_BOOK = "docs/maintenance/lanes/full_stack_documentation/FULL_STACK_DOC_PUSH_RECIPE_BOOK_V1.md"
_BOOK_VERSION_RE = re.compile(r"^\s*Version\s*:\s*\*\*(v\d+)\b", re.M)

# Processes that mean somebody else is compiling on this host (run 4: an owner
# check script and a lane check built at the same time and one hit LNK1104).
BUILD_PROCESSES = ("MSBuild.exe", "cl.exe", "link.exe", "lib.exe", "cmake.exe", "ninja.exe")

# Source folders CMDHELP BUILD harvests (relative roots resolve from the source
# tree root). Keep in step with the committed HELP store's last rebuild.
HELP_ROOTS = ["src", "include", "bindings"]


class Ctx:
    def __init__(self, a: argparse.Namespace) -> None:
        self.wt = Path(a.worktree).resolve()
        self.base = a.base
        self.branch = a.branch
        self.run_id = a.run_id
        self.out = self.wt / "tmp" / "fullstack_run" / self.run_id
        self.py = a.python or str(self.wt / ".venv312" / "Scripts" / "python.exe")
        if not Path(self.py).exists():
            self.py = sys.executable
        self.harvest = self.out / "harvest" / "tables"
        self.help_store = self.wt / "dottalkpp" / "data" / "help"
        self.build_out = a.build_out
        self.site_manifest = a.site_manifest
        self.demo_source = a.demo_source
        self.site_root = a.site_root
        self.demo_out = a.demo_out
        self.specs = [s.strip() for s in (a.specs or ",".join(DEFAULT_SPECS)).split(",") if s.strip()]
        self.promote_authorization = getattr(a, "promote_authorization", "") or ""
        self.wait_builds = int(getattr(a, "wait_builds_seconds", 600) or 0)
        self.vcpkg_installed = getattr(a, "vcpkg_installed", "") or ""


def _inside(path: Path, parent: Path) -> bool:
    """True when path is parent or below it. A string prefix test is wrong: it
    refused D:\\code\\_fullstack_run3_out as inside D:\\code\\_fullstack_run3 (run 3)."""
    p, q = path.resolve(), parent.resolve()
    try:
        p.relative_to(q)
        return True
    except ValueError:
        return os.path.normcase(str(p)) == os.path.normcase(str(q))


def run(cmd: list[str], cwd: Path, log: list[str], stdout_to: Path | None = None,
        env: dict | None = None) -> int:
    log.append("$ " + " ".join(cmd))
    p = subprocess.run(cmd, cwd=str(cwd), capture_output=True, text=True,
                       encoding="utf-8", errors="replace",
                       env={**os.environ, **(env or {})})
    out = (p.stdout or "") + (p.stderr or "")
    if stdout_to:
        stdout_to.parent.mkdir(parents=True, exist_ok=True)
        stdout_to.write_text(out, encoding="utf-8")
        log.append(f"  -> {stdout_to.name} (exit {p.returncode})")
    else:
        tail = out.strip().splitlines()[-6:]
        log.extend("  " + t for t in tail)
        log.append(f"  exit {p.returncode}")
    return p.returncode


def pwsh(script: str, ctx: Ctx, log: list[str], stdout_to: Path | None = None) -> int:
    return run(["pwsh", "-NoProfile", "-Command", script], ctx.wt, log, stdout_to)


def assert_git_ready(ctx: Ctx, log: list[str]) -> int:
    # ALWAYS pass -Repo: Assert-GitReady defaults to D:\code\ccode.
    b = f" -Branch '{ctx.branch}'" if ctx.branch else ""
    return pwsh(f". '{ctx.wt}\\tools\\git\\Assert-GitReady.ps1'; "
                f"Assert-GitReady -Repo '{ctx.wt}'{b}", ctx, log)


def recipe_book_version(wt: Path) -> str:
    """The recipe book's version, read from its header ("Version : **v7, ...").

    The book's version tracks the PUSH (owner 2026-09-24), and the owner asked on
    2026-12-19 that it be bumped every full-stack run; stamping it into every
    result.json makes a run that forgot the bump visible. "unknown" when the
    header cannot be read, never a guess.
    """
    try:
        m = _BOOK_VERSION_RE.search((wt / RECIPE_BOOK).read_text(encoding="utf-8", errors="replace"))
    except OSError:
        return "unknown"
    return m.group(1) if m else "unknown"


def other_builds() -> list[str]:
    """Names and pids of compiler/build processes running on this host now."""
    if os.name != "nt":
        return []
    flt = " OR ".join(f"Name='{n}'" for n in BUILD_PROCESSES)
    p = subprocess.run(["pwsh", "-NoProfile", "-Command",
                        f"Get-CimInstance Win32_Process -Filter \"{flt}\" | "
                        "ForEach-Object { \"$($_.Name) $($_.ProcessId)\" }"],
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    return [x.strip() for x in (p.stdout or "").splitlines() if x.strip()]


def wait_for_other_builds(log: list[str], timeout: int, probe=other_builds,
                          sleep=None, poll: int = 10) -> list[str]:
    """Wait up to `timeout` seconds while another build runs; return what was seen.

    Mirrors Get-OtherBuilds in the owner's Check-*-Windows.ps1 scripts. It never
    kills anything: the other build is somebody else's.
    """
    import time
    sleep = sleep or time.sleep
    seen = probe()
    if not seen:
        return []
    log.append(f"  waiting up to {timeout}s for other builds: {', '.join(seen)}")
    waited = 0
    while probe() and waited < timeout:
        sleep(poll)
        waited += poll
    log.append(f"  waited {waited}s" + (" (still running; going ahead)" if probe() else ""))
    return seen


def _vcpkg_env() -> str:
    return "if (-not $env:VCPKG_ROOT) { $env:VCPKG_ROOT = 'C:\\Users\\deral\\vcpkg' }; "


def cmake_configure(ctx: Ctx, d: Path, log: list[str], extra: list[str] | None = None) -> int:
    """Configure the run's OWN build dir (<worktree>/build) with the house preset.

    --vcpkg-installed reuses another tree's vcpkg_installed (the 12-11 recipe)
    instead of reinstalling every port into a fresh worktree.
    """
    args = ["cmake", "--preset", "pro-md"] + list(extra or [])
    if ctx.vcpkg_installed:
        args += [f"-DVCPKG_INSTALLED_DIR={ctx.vcpkg_installed}", "-DVCPKG_MANIFEST_INSTALL=OFF"]
    wait_for_other_builds(log, ctx.wait_builds)
    return pwsh(_vcpkg_env() + " ".join(f'"{x}"' if " " in x else x for x in args), ctx, log,
                d / "configure.txt")


def cmake_build(ctx: Ctx, d: Path, log: list[str], target: str, retries: int = 2) -> int:
    """Build one target in Release, waiting for other builds first; retry LNK1104 at most twice."""
    rc = 1
    for attempt in range(retries + 1):
        wait_for_other_builds(log, ctx.wait_builds)
        out = d / f"build_{target}{'' if attempt == 0 else f'_retry{attempt}'}.txt"
        # /nodeReuse:false: MSBuild's default leaves idle worker nodes running
        # for minutes after a build, and the NEXT wait then waits on our own
        # idle nodes (run 4: metacollect waited on four nodes the dottalkpp
        # build had left behind).
        rc = pwsh(_vcpkg_env() + f"cmake --build build --target {target} --config Release -- "
                  "/m /v:minimal /nodeReuse:false", ctx, log, out)
        if rc == 0 or "LNK1104" not in out.read_text(encoding="utf-8", errors="replace"):
            break
        log.append(f"  LNK1104 on {target}; retry {attempt + 1} of {retries}")
    return rc


def stage_runtime(ctx: Ctx, d: Path, log: list[str]) -> int:
    """Copy the newest Release build into <worktree>/dottalkpp/bin, as datarun does.

    A fresh worktree has no dottalkpp/bin/dottalkpp.exe (*.exe is gitignored), and
    the tools that run the engine directly (accomplishments.py under the matrix
    check) then failed with a bare WinError 2 (run 4). Uses launch-common.ps1's
    own Update-DotTalkRuntimeExe so there is one staging rule, not two.
    """
    wt = str(ctx.wt).replace("'", "''")
    return pwsh(f". '{wt}\\launch-common.ps1'; "
                f"$l = Get-DotTalkLayout -EntryScriptPath '{wt}\\datarun.ps1'; "
                "Update-DotTalkRuntimeExe -Layout $l -Config Release", ctx, log,
                d / "stage_runtime.txt")


def cmake_cache_has(ctx: Ctx, key: str, value: str) -> bool:
    cache = ctx.wt / "build" / "CMakeCache.txt"
    if not cache.exists():
        return False
    pat = re.compile(rf"^{re.escape(key)}:[A-Z]+={re.escape(value)}$", re.M | re.I)
    return bool(pat.search(cache.read_text(encoding="utf-8", errors="replace")))


# ------------------------------------------------------------------ stages
def st_audit(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    py = ctx.py
    rc = run([py, "tools/reports/build_contract_change_audit.py", "--root", ".",
              "--ref", "HEAD", "--days", "3",
              "--out-md", str(d / "contract_audit.md"),
              "--out-json", str(d / "contract_audit.json")], ctx.wt, log)
    run([py, "tools/selfdoc/audit_contracts.py"], ctx.wt, log, d / "audit_contracts.txt")
    run([py, "tools/selfdoc/audit_contracts.py", "--scripts"], ctx.wt, log,
        d / "audit_contracts_scripts.txt")
    run([py, "tools/fullstack_docs/docpush_preflight.py", "--root", ".", "--no-git"],
        ctx.wt, log, d / "docpush_preflight.txt")
    counts: dict = {}
    try:
        j = json.loads((d / "contract_audit.json").read_text(encoding="utf-8"))
        counts = j.get("counts") or j.get("summary") or {}
    except Exception as e:  # noqa: BLE001
        log.append(f"  could not read audit json: {e}")
    fails = int(counts.get("FAIL", 0) or 0)
    # exit 3 = advisory findings (REVIEW), not a failure
    ok = rc in (0, 3) and fails == 0
    return ("PASS" if ok else "FAIL"), {"audit_exit": rc, "counts": counts}


def st_helpstore(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    if assert_git_ready(ctx, log) != 0:
        return "FAIL", {"why": "Assert-GitReady refused"}
    if not (ctx.wt / "build" / "CMakeCache.txt").exists():
        if cmake_configure(ctx, d, log) != 0:
            return "FAIL", {"why": "cmake configure"}
    if cmake_build(ctx, d, log, "dottalkpp") != 0:
        return "FAIL", {"why": "engine build"}
    # baseline: the committed store, binary-safe
    before = d / "help_before"
    before.mkdir(parents=True, exist_ok=True)
    files = subprocess.run(["git", "-C", str(ctx.wt), "ls-files", "dottalkpp/data/help"],
                           capture_output=True, text=True).stdout.split()
    # Keep each file's path under the store (run 3 fix). Flattening to the bare
    # name let V32_help/help_topic.dbf overwrite HELP_TOPIC.dbf on a
    # case-insensitive file system, so the baseline compared against a
    # 482-topic legacy copy and reported 200+ topics LOST and GAINED.
    for f in files:
        blob = subprocess.run(["git", "-C", str(ctx.wt), "show", f"HEAD:{f}"],
                              capture_output=True).stdout
        dest = before / Path(f).relative_to("dottalkpp/data/help")
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(blob)
    # TWO SEPARATE RUNS -- never one -CommandLines array (stdin trap).
    # Both runs harvest every source folder the committed store was built from
    # (HELP_ROOTS; PR 331/333 rebuilt it from src include bindings). Run 2 passed
    # src alone, which would silently drop rows from the other folders (run 3 fix).
    # Pass each root RELATIVE to datarun's working folder (dottalkpp/data), as
    # ../../src. The store records the root as spelled, in 2,700+ source-location
    # rows. A bare "src" is resolved to an absolute path, and every rebuild from
    # 2026-12-17 to 12-19 embedded its own build folder (D:/code/ccode/,
    # D:/code/_fullstack_run3/, a lane worktree): a path leak, and a store that
    # differs in every such row from one folder to the next.
    roots = " ".join("../../" + r for r in HELP_ROOTS)
    if pwsh(f"./datarun.ps1 -CommandLines 'CMDHELP BUILD LEGACY . {roots}'", ctx, log,
            d / "run1_legacy.txt") != 0:
        return "FAIL", {"why": "CMDHELP BUILD LEGACY"}
    if pwsh(f"./datarun.ps1 -CommandLines 'CMDHELP BUILD . {roots}'", ctx, log,
            d / "run2_source.txt") != 0:
        return "FAIL", {"why": "CMDHELP BUILD source"}
    # Only the current build prints its folder lines (LEGACY reports row counts only).
    txt = (d / "run2_source.txt").read_text(encoding="utf-8", errors="replace")
    if f"Source folders harvested: {len(HELP_ROOTS)}" not in txt:
        log.append(f"  run2_source.txt: expected {len(HELP_ROOTS)} source folders harvested")
        return "FAIL", {"why": f"CMDHELP BUILD did not harvest all of {HELP_ROOTS}"}
    run([ctx.py, "tools/fullstack_docs/contract_inventory.py", "drift", "--source-root", ".",
         "--store", "dottalkpp/data/help", "--limit", "500"], ctx.wt, log, d / "drift.txt")
    rc_chk = run([ctx.py, "tools/coordination/help_store_check.py", "--store",
                  "dottalkpp/data/help", "--against", str(before)], ctx.wt, log,
                 d / "help_store_check.txt")
    drift = (d / "drift.txt").read_text(encoding="utf-8", errors="replace")
    clean = "CONTRACT DRIFT: CLEAN" in drift
    # Record what this store was built from (2026-12-19), so a later relink that
    # changes no source does not read as a stale store. Commit the record with
    # the store; help_build_order_check.py compares content when it is present.
    rc_fp = run([ctx.py, "tools/coordination/help_producer_fingerprint.py", "stamp"],
                ctx.wt, log, d / "producer_fingerprint.txt")
    ok = clean and rc_chk == 0 and rc_fp == 0
    return ("PASS" if ok else "FAIL"), {
        "drift_clean": clean, "help_store_check_exit": rc_chk,
        "fingerprint_stamp_exit": rc_fp,
        "next": "commit dottalkpp/data/help by hand with X64BASE_ALLOW_DATA=1 (not done here)"}


def _contracts_module(ctx: Ctx):
    sys.path.insert(0, str(ctx.wt / "tools" / "fullstack_docs"))
    import contract_inventory as ci  # noqa: E402
    return ci


def _git(ctx: Ctx, *a: str) -> str:
    return subprocess.run(["git", "-C", str(ctx.wt), *a], capture_output=True, text=True,
                          encoding="utf-8", errors="replace").stdout


def st_marks(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    ci = _contracts_module(ctx)
    changed = _git(ctx, "diff", "--name-only", "--diff-filter=AM", ctx.base, "HEAD").splitlines()
    cmd_files = sorted(p for p in changed if re.match(r"src/cli/cmd_.*\.cpp$", p))
    rows, missing = [], []
    for p in cmd_files:
        txt = (ctx.wt / p).read_text(encoding="utf-8", errors="replace")
        has_usage = bool(ci.contracts_in_text(p, txt))
        voluntary = "@dottalk.usage.voluntary" in txt
        has_file = "@dottalk.file" in txt
        # `layer: helper` in the FILE block is exempt from the usage check, the
        # same rule as tools/selfdoc/audit_contracts.py (run 3: the PALETTE link
        # stub was ruled a helper on 12-16, and this stage still failed it).
        head = txt.split("@dottalk.file", 1)[1][:800] if has_file else ""
        helper = bool(re.search(r"^\s*//\s*layer:\s*helper\s*$", head, re.M | re.I))
        rows.append((p, has_usage, voluntary, has_file, helper))
        if not has_file or not (has_usage or voluntary or helper):
            missing.append(p)
    with open(d / "marks.tsv", "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f, delimiter="\t")
        w.writerow(["path", "has_usage", "voluntary_only", "has_file_mark", "helper"])
        w.writerows(rows)
    log.append(f"  {len(cmd_files)} changed cmd_*.cpp since {ctx.base}; {len(missing)} missing a mark")
    log.extend(f"  MISSING {p}" for p in missing)
    return ("PASS" if not missing else "FAIL"), {"files": len(cmd_files), "missing": missing}


def st_harvest(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    run([ctx.py, "tools/reports/regression_index.py", "--root", ".", "--md"], ctx.wt, log,
        d / "regression_index.md")
    rc = run([ctx.py, "tools/fullstack_docs/export_help_meta_harvest.py", "--repo-root", ".",
              "--out", str(ctx.harvest)], ctx.wt, log)
    n = len(list(ctx.harvest.glob("*.csv"))) if ctx.harvest.exists() else 0
    return ("PASS" if rc == 0 and n >= 14 else "FAIL"), {"export_exit": rc, "tables": n}


def _joined_sections(contracts, kind: dict) -> dict:
    """{topic key: {store kind: lines}} with every block of a file joined in file order.

    One file may hold several usage blocks for the same command (cmd_dotscript.cpp,
    cmd_lmdb.cpp), and two section names may map to one store kind (USAGE and
    SYNTAX). The store keeps them as one run of lines per topic and kind, so the
    comparison has to join them the same way. Run 6c (2026-12-29) compared each
    block alone against the joined store text and failed DOTSCRIPT twice, though
    the store was right.
    """
    out: dict = {}
    for c in contracts:
        if not c.key:
            continue
        secs = out.setdefault(c.key, {})
        for sec, lines in c.sections.items():
            secs.setdefault(kind.get(sec, sec), []).extend(lines)
    return out


def st_verify(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """Every usage contract changed since --base is in the harvest with matching text.

    Compares the store's rows in LINEID order with whitespace removed, because the
    store splits long lines into PART_NO pieces mid-word. contract_inventory drift
    is run too and is the authority.
    """
    run([ctx.py, "tools/fullstack_docs/contract_inventory.py", "drift", "--source-root", ".",
         "--store", "dottalkpp/data/help", "--limit", "500"], ctx.wt, log, d / "drift.txt")
    clean = "CONTRACT DRIFT: CLEAN" in (d / "drift.txt").read_text(encoding="utf-8", errors="replace")
    ci = _contracts_module(ctx)
    lines_csv = ctx.harvest / "HELP_HELP_LINE.csv"
    if not lines_csv.exists():
        return "FAIL", {"why": "no harvest; run the harvest stage first"}
    by: dict = defaultdict(list)
    with open(lines_csv, encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f):
            if r["SOURCE"] == "USAGE_CONTRACT" and r["ROLE"] == "TEXT":
                by[(r["TOPICKEY"], r["KIND"])].append((int(r["LINEID"]), r["TEXT"]))
    kind = {"USAGE": "USAGE", "SYNTAX": "USAGE", "EXAMPLES": "EXAMPLE", "NOTES": "NOTE",
            "RELATED": "RELATED", "ALIASES": "ALIAS", "SUMMARY": "SUMMARY",
            "WARNINGS": "WARNING", "DETAILS": "DETAIL"}
    squash = lambda s: re.sub(r"\s+", "", s)  # noqa: E731
    changed = _git(ctx, "diff", "--name-only", "--diff-filter=AM", ctx.base, "HEAD").splitlines()
    rows, bad, keys = [], [], set()
    for p in sorted(x for x in changed if re.match(r"src/cli/cmd_.*\.cpp$", x)):
        old = _joined_sections(ci.contracts_in_text(p, _git(ctx, "show", f"{ctx.base}:{p}")), kind)
        new = _joined_sections(
            ci.contracts_in_text(p, (ctx.wt / p).read_text(encoding="utf-8", errors="replace")), kind)
        for key, secs in new.items():
            if old.get(key) == secs:
                continue
            keys.add(key)
            for k, src_lines in secs.items():
                har = "".join(t for _, t in sorted(by.get((key, k), [])))
                ok = squash("".join(src_lines)) == squash(har)
                rows.append((key, k, p, "yes" if ok else "no"))
                if not ok:
                    bad.append(f"{key} [{k}]")
    with open(d / "verify.tsv", "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f, delimiter="\t")
        w.writerow(["topic", "kind", "source", "text_matches"])
        w.writerows(rows)
    log.append(f"  {len(keys)} changed contracts, {len(rows)} sections, {len(bad)} mismatched; drift clean={clean}")
    log.extend(f"  MISMATCH {b}" for b in bad)
    return ("PASS" if clean and not bad else "FAIL"), {
        "changed_contracts": sorted(keys), "sections": len(rows), "mismatched": bad,
        "drift_clean": clean}


SET_PATH_RE = re.compile(
    r"^\s*SET\s+PATH\s+(DBF|INDEXES|LMDB)\s+([A-Za-z0-9_./\\-]+)\s*(?:&&.*)?$", re.I | re.M)

FIXTURE_SLOT_RE = re.compile(r"^(dbf|indexes|lmdb)/(sandbox|pinocchio)$", re.I)

DEFAULT_SPECS = ["CNXENGINE", "CNXSEEKTREE", "CNX_SEEK", "CNX_SKIPORDER", "CNX_TREEWALK",
                 "CNX_RAMLOAD", "CDXSEEK", "INDEX_CONTRACT", "IDXALGO_BPTREE", "IDXORACLE",
                 "INDEXBENCH", "DTSCHEMA_READ", "DTSCHEMA_WRITE", "DTSCHEMA_ENGINE"]


def ensure_fixture_dirs(ctx: Ctx, log: list[str]) -> list[str]:
    """Create the shared fixture slots the spec scripts SET PATH into (dbf|indexes|lmdb/sandbox|pinocchio).

    OI-089: a fresh clone lacks the gitignored sandbox slots, SET PATH only warns, and a
    spec that then cannot create its index fails or passes depending on which spec ran
    first. Creating empty folders under the data root is safe and makes the run order-free.
    """
    data = ctx.wt / "dottalkpp" / "data"
    made = []
    for f in sorted((data / "scripts").rglob("*.dts")):
        for m in SET_PATH_RE.finditer(f.read_text(encoding="utf-8", errors="replace")):
            rel = m.group(2).replace("\\", "/").strip("/")
            # Only the shared fixture slots (OI-089). Other SET PATH targets are made by
            # their own scripts, or their absence is what the spec tests; creating them
            # would change what a spec measures (curated-suite LMDB trap).
            if not FIXTURE_SLOT_RE.match(rel):
                continue
            p = (data / rel).resolve()
            if data.resolve() not in p.parents and p != data.resolve():
                continue
            if not p.exists():
                p.mkdir(parents=True, exist_ok=True)
                made.append(rel)
    log.append(f"  fixture folders created: {len(made)}" + (f" ({', '.join(sorted(set(made)))})" if made else ""))
    return made


def st_specs(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    made = ensure_fixture_dirs(ctx, log)
    results = {}
    for s in ctx.specs:
        out = d / f"{s}.txt"
        pwsh(f"./datarun.ps1 -CommandLines 'REGRESSION RUN {s}'", ctx, log, out)
        txt = out.read_text(encoding="utf-8", errors="replace")
        hits = re.findall(rf"^\s*{re.escape(s)}: (PASS|FAIL|UNMEASURED)", txt, re.M)
        results[s] = hits[-1] if hits else "NO VERDICT"
        log.append(f"  {s}: {results[s]}")
    bad = [s for s, v in results.items() if v != "PASS"]
    return ("PASS" if not bad else "FAIL"), {"specs": results, "not_pass": bad,
                                             "fixture_dirs_created": made}


SITE_PAGES_TOOL = "tools/fullstack_docs/site_generated_pages.py"


def st_glossary(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """The glossary pass (PASS.GLOSSARY.CHECK), between the manual and the website.

    Two checks:
      1. glossary_audit.py in report mode (exit 0 OK / 3 REVIEW pass; 4 FAIL stops).
      2. With --site-root: the site worktree's generated Vocabulary Index
         (content/docs/dev/coined-vocabulary-index.mdx) is compared with this engine
         tree and rewritten when it has drifted, then checked again. Added 2026-12-13
         as a check only, after run 2 found an index from an older glossary; since
         2026-12-28 the run rewrites it instead of stopping to ask for the command.
    Without --site-root the second check is skipped and recorded as not run.
    """
    rc = run([ctx.py, "tools/passes/glossary_audit.py", "--root", "."], ctx.wt, log,
             d / "glossary_audit.txt")
    rcj = run([ctx.py, "tools/passes/glossary_audit.py", "--root", ".", "--json"], ctx.wt, log,
              d / "glossary_audit.json")
    head = (d / "glossary_audit.txt").read_text(encoding="utf-8", errors="replace").splitlines()
    first = next((h for h in head if h.startswith("glossary-audit:")), "")
    log.append("  " + first)
    audit_ok = rc in (0, 3)
    site_check = "not run (no --site-root)"
    rc_s = None
    if ctx.site_root:
        page = Path(ctx.site_root) / "content" / "docs" / "dev" / "coined-vocabulary-index.mdx"
        rc_s = run([ctx.py, "tools/fullstack_docs/glossary_sync.py", "check", "--source-root", ".",
                    "--page", str(page)], ctx.wt, log, d / "glossary_site_check.txt")
        if rc_s != 0:
            run([ctx.py, SITE_PAGES_TOOL, "write", "--site-root", str(ctx.site_root),
                 "--only", "vocabulary-index"], ctx.wt, log, d / "glossary_site_write.txt")
            rc_s = run([ctx.py, "tools/fullstack_docs/glossary_sync.py", "check", "--source-root",
                        ".", "--page", str(page)], ctx.wt, log, d / "glossary_site_check.txt")
            log.append("  site index rewritten: commit it in the site worktree")
        txt = (d / "glossary_site_check.txt").read_text(encoding="utf-8", errors="replace")
        site_check = next((h.strip() for h in txt.splitlines() if "glossary-index:" in h),
                          f"exit {rc_s}")
        log.append("  site index: " + site_check)
    else:
        log.append("  site index: " + site_check)
    ok = audit_ok and (rc_s in (None, 0))
    return ("PASS" if ok else "FAIL"), {"audit_exit": rc, "json_exit": rcj, "summary": first,
                                        "site_index_exit": rc_s, "site_index": site_check}


def _pdf_pages(pdf: Path) -> int:
    return len(re.findall(rb"/Type\s*/Page[^s]", pdf.read_bytes()))


def _sha256(p: Path) -> str:
    import hashlib
    return hashlib.sha256(p.read_bytes()).hexdigest().upper()


COMMAND_FIGURE = "docs/manuals/assets/diagrams/command_reference_harvest_v1.svg"
COMMAND_FIGURE_SITE = "public/images/dottalk/command_reference_harvest_v1.svg"


def _refresh_command_figure(ctx: Ctx, figure: Path, log: list[str], out: Path) -> dict:
    """Check one copy of the command-reference figure against source; redraw it when off."""
    tool = "tools/fullstack_docs/command_catalog_sync.py"
    rc = run([ctx.py, tool, "diagram-check", "--source-root", ".", "--diagram", str(figure)],
             ctx.wt, log, out)
    redrawn = False
    if rc != 0:
        run([ctx.py, tool, "diagram-emit", "--source-root", ".", "--diagram-out", str(figure),
             "--diagram-provenance-out", str(figure) + ".provenance.json",
             "--diagram-public-path", COMMAND_FIGURE_SITE],
            ctx.wt, log, out.with_name(out.stem + "_emit.txt"))
        rc = run([ctx.py, tool, "diagram-check", "--source-root", ".", "--diagram", str(figure)],
                 ctx.wt, log, out.with_name(out.stem + "_after.txt"))
        redrawn = True
        log.append(f"  figure redrawn from source counts: {figure} (tracked: commit it)")
    return {"redrawn": redrawn, "check_exit": rc}


def st_build(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """Assemble and render the full developer manual, internal and --public, OUTSIDE the repo.

    Committed tools only: assemble_manual.py, render_manual_formats.ps1 (pandoc HTML,
    figure print check, Chromium PDF), check_manual_drift.py. Output goes to
    --build-out/<internal|public>_<sha> so nothing lands in a tree. With --site-manifest
    the public build is compared with the site's current downloads (report only; nothing
    is copied into the site).
    """
    head = _git(ctx, "rev-parse", "--short", "HEAD").strip()
    root = Path(ctx.build_out) if ctx.build_out else ctx.wt.parent / "_fullstack_run_out"
    if _inside(root, ctx.wt):
        log.append(f"  refused: build output {root} is inside the worktree")
        return "FAIL", {"refused": "build-out inside worktree"}
    # The manual's Figure DEV-05.1 draws two counts calculated from source (owner
    # 2026-12-28: "it's calculatable"; it read 239 while the registry held 261).
    # Redraw it BEFORE assembling, so the manual never carries a typed number.
    # It is a tracked file: commit it with the run's other tracked changes.
    figure = _refresh_command_figure(ctx, ctx.wt / COMMAND_FIGURE, log, root / "command_figure.txt")
    builds, ok = {}, figure["check_exit"] == 0
    for kind in ("internal", "public"):
        out = root / f"{kind}_{head}"
        out.mkdir(parents=True, exist_ok=True)
        cmd = [ctx.py, "tools/manualgen/assemble_manual.py", "--out-dir", str(out)]
        if kind == "public":
            cmd.append("--public")
        rc_a = run(cmd, ctx.wt, log, out / "assemble.log")
        rc_r = run(["pwsh", "-NoProfile", "-File", "tools/manualgen/render_manual_formats.ps1",
                    "-AssembledDir", str(out)], ctx.wt, log, out / "render.log")
        b = {"dir": str(out), "assemble_exit": rc_a, "render_exit": rc_r}
        if rc_a == 0 and rc_r == 0:
            rep = json.loads((out / "assembly_report_v1.json").read_text(encoding="utf-8"))
            fig = json.loads((out / "figure_check_v1.json").read_text(encoding="utf-8"))
            b["counts"] = rep.get("counts", {})
            b["total_lines"] = rep.get("total_lines")
            b["figure_check_failed"] = fig.get("failed")
            b["pdf_pages"] = _pdf_pages(out / "developer_manual_v1.pdf")
            b["artifacts"] = {n: {"bytes": (out / n).stat().st_size, "sha256": _sha256(out / n)}
                              for n in ("developer_manual_assembled_v1.md",
                                        "developer_manual_v1.html", "developer_manual_v1.pdf")}
            log.append(f"  {kind}: parts {b['counts'].get('parts')}, command pages "
                       f"{b['counts'].get('command_pages_bound')}, figures "
                       f"{b['counts'].get('figures_placed')}, PDF pages {b['pdf_pages']}")
        else:
            ok = False
        builds[kind] = b
    internal_md = root / f"internal_{head}" / "developer_manual_assembled_v1.md"
    rc_d = run([ctx.py, "tools/manualgen/check_manual_drift.py", "--manual", str(internal_md),
                "--report", str(root / f"internal_{head}" / "drift_report.json")],
               ctx.wt, log, root / f"internal_{head}" / "drift.log")
    ok = ok and rc_d == 0
    detail = {"builds": builds, "drift_exit": rc_d, "command_figure": figure}
    if ctx.site_manifest and ok:
        sm = Path(ctx.site_manifest)
        cur = json.loads(sm.read_text(encoding="utf-8"))
        pub = builds["public"]
        new_md = (root / f"public_{head}" / "developer_manual_assembled_v1.md").read_text(encoding="utf-8")
        old_md = (sm.parent / "developer-manual-latest.md").read_text(encoding="utf-8")
        part = re.compile(r"<!-- MAN:BEGIN id=([^\s]+)")
        po, pn = part.findall(old_md), part.findall(new_md)
        old_pdf = sm.parent / "developer-manual-latest.pdf"
        detail["vs_site"] = {
            "site_source_commit": cur.get("source_commit"),
            "counts_delta": {k: [cur.get("counts", {}).get(k), v]
                             for k, v in pub["counts"].items()
                             if cur.get("counts", {}).get(k) != v},
            "parts_added": [p for p in pn if p not in po],
            "parts_removed": [p for p in po if p not in pn],
            "pdf_pages": [_pdf_pages(old_pdf) if old_pdf.exists() else None, pub["pdf_pages"]],
            "lines": [cur.get("total_lines"), pub["total_lines"]],
        }
        log.append("  vs site: " + json.dumps(detail["vs_site"]))
    return ("PASS" if ok else "FAIL"), detail


# The reviewer demo card (DEMO_CARD.md, project Library), parts A, B and E as one script,
# with the line each step must print. A count that may only grow is checked as >=.
DEMO_SCRIPT = [
    "DOTSCRIPT systems/cascade_erp/scripts/cascade_erp.dts",
    "SELECT CASCADE_Customers",
    "LIST ALL",
    "SQLSEL o.SO_Number, c.Customer_Name, o.Status, o.Total_Amount FROM CASCADE_Sales_Orders o "
    "JOIN CASCADE_Customers c ON o.Customer_ID = c.Customer_ID ORDER BY o.SO_Number",
    "SET PATH DBF tmp/reviewer/dbf",
    "SET PATH INDEXES tmp/reviewer/indexes",
    "SET PATH LMDB tmp/reviewer/lmdb",
    "CREATE X64 DEMO_NUMR (AMT N(6,2))",
    "APPEND",
    "REPLACE AMT WITH 12.5",
    "DISPLAY",
    "REPLACE AMT WITH 123456.78",
    "DISPLAY",
    "HELP BBS",
    "USER WHOAMI",
    "USER LIST",
    "BBS READ board.worklog THREAD 41",
    "QUIT",
]
DEMO_EXPECT = [
    ("A1 cascade script", r"7 areas open", None),
    # LIST names the order it walked when one is attached; since the structural
    # index stays current with no order set (Cascade, 2026-12-16) the table opens
    # with CUSTOMER_I attached and LIST says "6 cdx(lmdb) indexed record(s) (tag=
    # CUSTOMER_I) listed." The count is the fact; the wording is not (run 3).
    ("A2 customers", r"^6 (?:\S+ indexed )?record\(s\)(?: \(tag=\w+\))? listed\.", None),
    ("A3 join access path", r"INNER JOIN access path -- (.*)$", None),
    ("A3 first row", r"^SO-260001 \| Alpha Robotics \| CONFIRMED \| 2040\.0$", None),
    ("A3 last row", r"^SO-260006 \| Field Service Internal \| CLOSED \| 256\.5$", None),
    ("B1 display", r"AMT = 12\.50", None),
    ("B2 overflow refused", r"REPLACE: invalid numeric for field\.", None),
    ("E1 whoami", r"acting as member\.public\s+\[HUMAN\]\s+role=STUDENT", None),
    ("E2 members", r"Members \((\d+)\):", 12),
    ("E3 thread", r"BOARD board\.worklog\s+showing 1 of (\d+) threads\s+posts=2", None),
    ("E3 thread 41", r"\[thread 41\] HANDOFF AIF-171 -> member\.ai\.codex\.local", None),
    ("E3 post 77", r"#77 \(thr 41\) member\.ai\.claude\.cowork", None),
    ("E3 post 84", r"#84 \(thr 41\) member\.ai\.codex\.local: ACK", None),
]
DEMO_AREAS = ["Items", "Vendors", "Customers", "Sales_Orders", "Purchase_Orders",
              "Work_Orders", "GL_Journal"]


def st_demo(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """Dry-run the reviewer demo card on a COPY of the data, with the worktree's staged exe.

    The engine takes its data root from the nearest data/ above the EXE, so the copy is laid
    out as <demo-out>/bin + <demo-out>/data. Copied from --demo-source: the Cascade bundle
    (only the seven areas' LMDB envs), help, identity, BBS, messaging. The shared data is never
    opened for writing. Part C (ODBC) runs read only through sqlcmd when it is present. Never
    runs USER TOKEN or a login.
    """
    if not ctx.demo_source:
        log.append("  --demo-source not given (the data root the card ran on)")
        return "NOT_RECORDED", {"todo": "pass --demo-source <data root>"}
    import shutil
    src = Path(ctx.demo_source)
    root = Path(ctx.demo_out) if ctx.demo_out else ctx.wt.parent / "_fullstack_run_out" / "demo"
    if _inside(root, ctx.wt) or _inside(root, src):
        return "FAIL", {"refused": "demo-out inside the worktree or the source data"}
    if root.exists():
        shutil.rmtree(root)
    data = root / "data"
    ce = "systems/cascade_erp"
    shutil.copytree(src / ce, data / ce, ignore=shutil.ignore_patterns("lmdb"))
    for t in DEMO_AREAS:
        env = src / ce / "lmdb" / f"CASCADE_{t}.cdx.d"
        if env.exists():
            shutil.copytree(env, data / ce / "lmdb" / env.name)
    for sub in ("help", "metadata/identity", "metadata/bbs", "messaging", "locale", "meta"):
        if (src / sub).exists():
            shutil.copytree(src / sub, data / sub, ignore=shutil.ignore_patterns("_pre_*"))
    shutil.copytree(ctx.wt / "dottalkpp" / "bin", root / "bin")
    script = root / "demo_card.dts"
    script.write_text("\n".join(DEMO_SCRIPT) + "\n", encoding="ascii")
    rc = run([str(root / "bin" / "dottalkpp.exe"), "--script", str(script)], data, log,
             d / "demo_out.txt")
    out = (d / "demo_out.txt").read_text(encoding="utf-8", errors="replace")
    steps, bad = {}, []
    for name, pat, floor in DEMO_EXPECT:
        m = re.search(pat, out, re.M)
        got = m.group(0).strip() if m else None
        val = m.group(1) if (m and m.groups()) else None
        ok = m is not None and (floor is None or int(val) >= floor)
        steps[name] = {"ok": ok, "actual": got, "value": val}
        log.append(f"  {name}: {'ok' if ok else 'DIFF'}  {got}")
        if not ok:
            bad.append(name)
    sqlcmd = shutil.which("sqlcmd")
    if sqlcmd:
        q = ("SET NOCOUNT ON; SELECT SUM(j.Debit), SUM(j.Credit) FROM OPENQUERY(CASCADE_X64, "
             "'SELECT Debit, Credit FROM CASCADE_GL_Journal') j; SELECT COUNT(*) FROM "
             "OPENQUERY(CASCADE_X64, 'SELECT * FROM CASCADE_v_Trial_Balance') t;")
        run([sqlcmd, "-S", ".", "-E", "-C", "-l", "15", "-W", "-h", "-1", "-s", "|", "-Q", q],
            ctx.wt, log, d / "odbc_out.txt")
        o = (d / "odbc_out.txt").read_text(encoding="utf-8", errors="replace").split()
        c_ok = len(o) >= 2 and o[0] == "14794.750000|14794.750000" and o[1] == "12"
        steps["C1 trial balance"] = {"ok": c_ok, "actual": " ".join(o[:2])}
        log.append(f"  C1 trial balance: {'ok' if c_ok else 'DIFF'}  {' '.join(o[:2])}")
        if not c_ok:
            bad.append("C1 trial balance")
    else:
        steps["C1 trial balance"] = {"ok": None, "actual": "sqlcmd not found; not run"}
    return ("PASS" if rc == 0 and not bad else "FAIL"), {"exe_exit": rc, "steps": steps,
                                                         "diffs": bad, "demo_out": str(root)}


def st_site(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """Website traceability and build, on a site WORKTREE (never the shared site checkout).

    Recorded 2026-12-13 PT (run 2). --site-root names a separate git worktree of
    x64base-site. Steps: the card/menu trace check (report mode: UNMATCHED is listed, not
    failed), the ecoschema page regenerated into the site worktree and its stamp
    re-derived (scripts/derive-eco-authority.mjs; added 2026-12-14 so every pass
    refreshes /eco/ -- the page is the site's only copy and check:freshness fails on a
    stale one), the section-matrix re-derive against this engine tree, and `npm run build`.
    The served developer manual IS staged here (owner 2026-12-28: "updated with each
    fullstack"; it had sat at a six-day-old build while the tree moved on): the build
    stage's public build for this HEAD is copied into the site worktree's
    public/downloads/current by stage_assembled_manual_to_site.py, before the site
    build, and the stage fails when that build is missing. /AI/ (stage_public.py) is
    still staged by hand; publishing is never part of this stage. The stage does
    run `stage_public.py --check` as an ADVISORY (owner 2026-12-16 PT, DQ-0043): the
    /AI/ snapshot is refreshed by hand from time to time, and the run's log and record
    name it BEHIND or OVERDUE (older than review_every_days) without failing the stage.
    """
    if not ctx.site_root:
        log.append("  --site-root not given (a worktree of x64base-site)")
        return "NOT_RECORDED", {"todo": "pass --site-root <site worktree>"}
    site = Path(ctx.site_root)
    head = _git(ctx, "rev-parse", "--short", "HEAD").strip()
    build_root = Path(ctx.build_out) if ctx.build_out else ctx.wt.parent / "_fullstack_run_out"
    public_build = build_root / f"public_{head}"
    if (public_build / "assembly_report_v1.json").is_file():
        rc_sm = run([ctx.py, "tools/fullstack_docs/stage_assembled_manual_to_site.py",
                     "--site-root", str(site), "--assembled-dir", str(public_build)],
                    ctx.wt, log, d / "stage_manual.txt")
    else:
        rc_sm = 1
        log.append(f"  no public manual build for {head} at {public_build}: run the build stage "
                   "first (same --build-out)")
    rc_t = run([ctx.py, "tools/fullstack_docs/website_trace_check.py", "--site-root", str(site),
                "--json", str(d / "website_trace.json")], ctx.wt, log, d / "website_trace.txt")
    trace = json.loads((d / "website_trace.json").read_text(encoding="utf-8")) if rc_t == 0 else {}
    unmatched = [f"{r['source']} {r['href']}" for r in trace.get("rows", [])
                 if r["status"] == "UNMATCHED"]
    rc_e = run([ctx.py, "tools/fullstack_docs/ecoschema_map.py",
                "--out", str(site / "public" / "eco" / "index.html")],
               ctx.wt, log, d / "ecoschema_map.txt")
    # EVERY site authority is re-derived against this engine tree (run 3). Run 2
    # re-derived eco and the section matrix only; on 2026-12-17 the spec registry
    # (149 -> 182), the SQLSEL conformance counts (34 -> 37) and the test-schema
    # catalog (10 -> 19 schemas) were all behind, and check:freshness was green
    # because each page agreed with its own stale artifact.
    # The home cards are exported from this tree first, so derive-home-cards carries
    # a current copy (run 3: the cards come from the manual, not from page.tsx).
    rc_hc = run([ctx.py, "tools/fullstack_docs/home_cards.py", "export"], ctx.wt, log,
                d / "home_cards_export.txt")
    derives = sorted(p.name for p in (site / "scripts").glob("derive-*-authority.mjs"))
    derive_exits: dict[str, int] = {}
    for name in derives:
        stem = name[len("derive-"):-len("-authority.mjs")].replace("-", "_")
        derive_exits[name] = run(["node", f"scripts/{name}", "--engine", str(ctx.wt)],
                                 site, log, d / f"derive_{stem}.txt")
    rc_ea = derive_exits.get("derive-eco-authority.mjs", 1)
    rc_m = 0 if derives and all(v == 0 for v in derive_exits.values()) else 1
    rc_ai = run([ctx.py, "tools/reports/stage_public.py", "--root", str(ctx.wt),
                 "--site", str(site / "public" / "AI"), "--check"],
                ctx.wt, log, d / "staged_reports_check.txt")
    if rc_ai != 0:
        log.append("  ADVISORY /AI/ snapshot is behind or overdue: see staged_reports_check.txt; "
                   "refresh by hand (stage_public.py --write), owner review in dev")
    # DRIFT GATE (run 3, 2026-12-17). check:freshness inside `npm run build` only
    # compares a page with the authority JSON BESIDE it in the site tree, so a page and
    # an authority that are both behind the engine pass it together (measured 12-17:
    # freshness green while /eco/ was 8 lanes behind). These three compare the site
    # with THIS engine tree and fail the stage on a fact that differs.
    rc_ec = run([ctx.py, "tools/fullstack_docs/ecoschema_map.py", "--check",
                 str(site / "public" / "eco" / "index.html")],
                ctx.wt, log, d / "eco_page_check.txt")
    rc_eac = run(["node", "scripts/derive-eco-authority.mjs", "--engine", str(ctx.wt), "--check"],
                 site, log, d / "derive_eco_check.txt")
    rc_sa = run([ctx.py, "tools/staging/check_site_artifacts.py"], ctx.wt, log,
                d / "site_artifacts_check.txt", env={"X64BASE_SITE_TREE": str(site)})
    if rc_sa == 1:
        log.append("  ADVISORY site artifacts: provenance stamp behind, facts hold "
                   "(see site_artifacts_check.txt)")
    drift_ok = rc_ec == 0 and rc_eac == 0 and rc_sa in (0, 1)
    if not drift_ok:
        log.append("  DRIFT: the site disagrees with this engine tree; re-derive the "
                   "named artifact (node scripts/derive-<x>-authority.mjs --engine <wt>)")
    npm = "npm.cmd" if os.name == "nt" else "npm"
    rc_b = run([npm, "run", "build"], site, log, d / "site_build.txt")
    for u in unmatched:
        log.append(f"  UNMATCHED {u}")
    ok = (rc_t == 0 and rc_e == 0 and rc_ea == 0 and rc_m == 0 and rc_b == 0
          and drift_ok and rc_hc == 0 and rc_sm == 0)
    return ("PASS" if ok else "FAIL"), {"stage_manual_exit": rc_sm, "trace_exit": rc_t, "trace_counts": trace.get("counts"),
                                        "unmatched": unmatched, "eco_exit": rc_e,
                                        "eco_derive_exit": rc_ea, "derive_exit": rc_m,
                                        "derive_exits": derive_exits,
                                        "eco_page_check_exit": rc_ec,
                                        "eco_authority_check_exit": rc_eac,
                                        "site_artifacts_check_exit": rc_sa,
                                        "staged_reports_advisory_exit": rc_ai,
                                        "home_cards_export_exit": rc_hc,
                                        "build_exit": rc_b}


def st_milestones(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """Did every piece of merged work reach the site? (run 3 finish, DQ-0065)

    Owner, 2026-12-17: the run passed every stage while the home page showed none
    of the week's work -- "how does that kind of thing not get detected". The
    News check existed but was advisory and watched release tags only. This stage
    reads the merged PRs since --base (git's merge log, marked against the PR
    queue ledger SYSQDONE), joins them to DEV_QUEUE items by their Item: line,
    titrates each item and fails while an item is uncovered or a hand-kept page
    its topic touched is unreviewed. drafts.json holds pre-anchored News drafts
    for draft_news_milestones.py --approve.
    """
    if not ctx.site_root:
        log.append("  --site-root not given (a worktree of x64base-site)")
        return "NOT_RECORDED", {"todo": "pass --site-root <site worktree>"}
    rc = run([ctx.py, "tools/fullstack_docs/milestones.py", "--root", str(ctx.wt),
              "--base", ctx.base, "--site-root", str(ctx.site_root), "--out", str(d)],
             ctx.wt, log, d / "milestones.txt")
    return ("PASS" if rc == 0 else "FAIL"), {"milestones_exit": rc,
                                             "report": str(d / "milestones.tsv"),
                                             "pages": str(d / "pending_pages.tsv"),
                                             "drafts": str(d / "drafts.json")}


def st_mdo(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    rc = run([ctx.py, "tools/manualgen/assemble_manual.py", "--out-dir", str(d / "assembled")],
             ctx.wt, log, d / "assemble.txt")
    return ("PASS" if rc == 0 else "FAIL"), {"assemble_exit": rc,
                                             "note": "dry run only; inventory/validate need --harvest-workspace"}


_FRESH_LINE_RE = re.compile(r"^\s*(PASS|FAIL|skip)\s+metacollect\b(.*)$", re.M)


def metacollect_verdict(freshness_out: str) -> tuple[str, str]:
    """Read program_freshness_check.py's metacollect line: (PASS|FAIL|skip|UNRUN, text)."""
    m = _FRESH_LINE_RE.search(freshness_out)
    return (m.group(1), m.group(0).strip()) if m else ("UNRUN", "")


def st_metacollect(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """Phase 5's program, built in the run's own build dir and newer than its sources.

    DOTTALK_BUILD_METACOLLECT defaults OFF, so a fresh configure drops the target
    and docpush_preflight 6b fails "NOT BUILT" (run 4 measured exactly that in a
    clean worktree). The stage turns the option on when the cache lacks it,
    builds the target, and passes only on program_freshness_check's PASS line.
    """
    if not cmake_cache_has(ctx, "DOTTALK_BUILD_METACOLLECT", "ON"):
        if cmake_configure(ctx, d, log, ["-DDOTTALK_BUILD_METACOLLECT=ON"]) != 0:
            return "FAIL", {"why": "cmake configure with DOTTALK_BUILD_METACOLLECT=ON"}
    if cmake_build(ctx, d, log, "metacollect") != 0:
        return "FAIL", {"why": "metacollect build"}
    run([ctx.py, "tools/coordination/program_freshness_check.py", "--root", "."], ctx.wt, log,
        d / "program_freshness.txt")
    verdict, line = metacollect_verdict(
        (d / "program_freshness.txt").read_text(encoding="utf-8", errors="replace"))
    log.append(f"  freshness: {line or 'no metacollect line'}")
    return ("PASS" if verdict == "PASS" else "FAIL"), {"freshness": verdict, "line": line}


_E5_RE = re.compile(r"^E5 (PASS|FAIL)\b.*?(\d+)/(\d+) tables match", re.M)
CANONICAL_HARVEST_REL = "docs/manuals/developer/manualgen/harvested"


def e5_verdict(text: str) -> tuple[bool, str]:
    """(current, line) from check_help_meta_harvest_freshness output: current = all tables match."""
    m = _E5_RE.search(text)
    if not m:
        line = next((x for x in text.splitlines() if x.startswith("E5 ")), "")
        return False, line or "no E5 line"
    ok = m.group(1) == "PASS" and m.group(2) == m.group(3)
    return ok, m.group(0)


def _e5(ctx: Ctx, d: Path, log: list[str], name: str) -> tuple[bool, str]:
    canon = ctx.wt / CANONICAL_HARVEST_REL
    if not canon.is_dir():
        return False, f"canonical workspace missing ({CANONICAL_HARVEST_REL})"
    run([ctx.py, "tools/fullstack_docs/check_help_meta_harvest_freshness.py", "--repo-root", ".",
         "--workspace", str(canon)], ctx.wt, log, d / name)
    return e5_verdict((d / name).read_text(encoding="utf-8", errors="replace"))


def _utc_now() -> str:
    return _dt.datetime.now(_dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def st_promote(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """Promote the run's harvest to the CANONICAL workspace: PASS at E5 N/N.

    Exporting alone promotes nothing (docpush_preflight step 7). The chain is
    export -> build_help_meta_harvest_promotion_plan.py -> apply_help_meta_harvest_promotion.py.
    The apply is gated on an owner-written, hash-bound authorization envelope
    (--promote-authorization); without one the stage writes the plan and stops
    AWAITING_OWNER, naming the plan the envelope must bind.
    """
    if not (ctx.wt / CANONICAL_HARVEST_REL).is_dir():
        # The canonical harvest's CSVs are gitignored (.gitignore manualgen/**/*.csv),
        # so a fresh worktree has none and a promotion there would change nothing
        # anyone keeps (run 4). Promote in the development checkout once the
        # rebuilt help store has landed there.
        log.append(f"  {CANONICAL_HARVEST_REL} is absent (gitignored); promote in the "
                   "development checkout after the help store lands")
        return "FAIL", {"why": "no canonical harvest in this tree (gitignored)"}
    ok, line = _e5(ctx, d, log, "e5_before.txt")
    log.append(f"  before: {line}")
    if ok:
        return "PASS", {"e5_before": line, "note": "canonical harvest already current; nothing promoted"}
    # The candidate comes from the ENGINE's own EXPORT (dogfood), the exporter that
    # writes the v1 manifest the canonical carries. export_help_meta_harvest.py
    # writes a v0 manifest, and the planner refuses v1-over-v0 as a rename
    # (run 4: CANONICAL_MISSING:HELP_META_EXPORT_MANIFEST_v0.csv, PACKAGE_INCOMPLETE).
    rc_x = pwsh("& ./dottalkpp/data/scripts/metadata/HELP_META_HARVEST_EXPORT_v1.ps1", ctx, log,
                d / "export_v1.txt")
    m = re.search(r"^Manifest: (.+)[\\/]HELP_META_EXPORT_MANIFEST_v1\.csv\s*$",
                  (d / "export_v1.txt").read_text(encoding="utf-8", errors="replace"), re.M)
    if rc_x != 0 or not m:
        return "FAIL", {"why": "HELP_META_HARVEST_EXPORT_v1.ps1", "export_exit": rc_x, "e5_before": line}
    cand = Path(m.group(1).strip())
    plan_dir = d / "plan"
    plan_run = f"FSRUN-{ctx.run_id}"
    rc_p = run([ctx.py, "tools/fullstack_docs/build_help_meta_harvest_promotion_plan.py",
                "--repo-root", ".", "--candidate", str(cand),
                "--canonical", str(ctx.wt / CANONICAL_HARVEST_REL), "--output-dir", str(plan_dir),
                "--run-id", plan_run, "--observed-at-utc", _utc_now()], ctx.wt, log, d / "plan.txt")
    plan = plan_dir / "help_meta_harvest_promotion_plan.json"
    if rc_p != 0 or not plan.exists():
        return "FAIL", {"why": "promotion plan", "plan_exit": rc_p, "e5_before": line}
    if not ctx.promote_authorization:
        log.append(f"  plan written: {plan}; the apply needs the owner's authorization envelope "
                   f"(run_id {plan_run}); re-run with --promote-authorization <envelope>")
        return AWAITING_OWNER, {"e5_before": line, "plan": str(plan), "plan_run_id": plan_run,
                                "todo": "owner writes the authorization envelope for this plan"}
    rc_a = run([ctx.py, "tools/fullstack_docs/apply_help_meta_harvest_promotion.py", "apply",
                "--repo-root", ".", "--plan", str(plan),
                "--authorization-envelope", ctx.promote_authorization,
                "--execution-dir", str(d / "execution"), "--record-out", str(d / "apply_record.json"),
                "--confirm", plan_run, "--observed-at-utc", _utc_now()], ctx.wt, log, d / "apply.txt")
    ok2, line2 = _e5(ctx, d, log, "e5_after.txt")
    log.append(f"  after: {line2}")
    return ("PASS" if rc_a == 0 and ok2 else "FAIL"), {
        "e5_before": line, "e5_after": line2, "apply_exit": rc_a, "plan": str(plan)}


# (check verb, emit verb, page under content/docs/dottalk). The command and
# function catalogs are derived pages: emit rewrites them from source and check
# is the drift test (run 4: 249/255 commands and 80/85 functions were behind).
CATALOG_PAGES = [("check", "emit", "command-catalog.mdx"),
                 ("fn-check", "fn-emit", "function-catalog.mdx")]


def st_catalogs(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """Sync the site worktree's derived pages to this engine tree, then re-check.

    The two catalogs and their figure first, then every other page and data file an
    engine-tree generator owns (site_generated_pages.py: the regression list, the
    capability file, the Vocabulary Index, the STEM pages, the xBase family page).
    """
    if not ctx.site_root:
        log.append("  --site-root not given (a worktree of x64base-site)")
        return "NOT_RECORDED", {"todo": "pass --site-root <site worktree>"}
    pages = Path(ctx.site_root) / "content" / "docs" / "dottalk"
    tool = "tools/fullstack_docs/command_catalog_sync.py"
    res, ok = {}, True
    for chk, emit, page in CATALOG_PAGES:
        p = pages / page
        stem = page.split(".")[0]
        rc = run([ctx.py, tool, chk, "--source-root", ".", "--catalog", str(p)], ctx.wt, log,
                 d / f"{stem}_check_before.txt")
        synced = False
        if rc != 0:
            run([ctx.py, tool, emit, "--source-root", ".", "--out", str(p)], ctx.wt, log,
                d / f"{stem}_emit.txt")
            rc = run([ctx.py, tool, chk, "--source-root", ".", "--catalog", str(p)], ctx.wt, log,
                     d / f"{stem}_check_after.txt")
            synced = True
        res[page] = {"synced": synced, "check_exit": rc}
        ok = ok and rc == 0
    # The command catalog page shows the same figure as the manual; its counts
    # travel with the page (2026-12-28: the page said 256 beside a figure drawn 239).
    fig = _refresh_command_figure(ctx, Path(ctx.site_root) / COMMAND_FIGURE_SITE, log,
                                  d / "command_figure_check.txt")
    ok = ok and fig["check_exit"] == 0
    if fig["redrawn"]:
        # The site records a checksum for every copy of an engine figure
        # (diagrams/image-sources.json); its own sync re-records it, or the site
        # build's image-source check fails on the redrawn file. Its exit is logged,
        # not gated: it also reports Mermaid sources that differ, which the site
        # build judges in the site stage.
        fig["site_sync_exit"] = run(["node", "scripts/check-image-sources.mjs", "--sync"],
                                    Path(ctx.site_root), log, d / "site_image_sync.txt",
                                    env={"X64BASE_CCODE_ROOT": str(ctx.wt)})
    rc_g = run([ctx.py, SITE_PAGES_TOOL, "write", "--site-root", str(ctx.site_root)],
               ctx.wt, log, d / "generated_pages.txt")
    gen = d / "generated_pages.txt"
    gen_out = gen.read_text(encoding="utf-8", errors="replace") if gen.is_file() else ""
    gen_state = {i: st for st, i in re.findall(r"^(CURRENT|REWRITTEN|FAILED)\s+(\S+)", gen_out, re.M)}
    log.extend(f"  {st} {i}" for i, st in gen_state.items() if st != "CURRENT")
    ok = ok and rc_g == 0
    if (fig["redrawn"] or any(v["synced"] for v in res.values())
            or "REWRITTEN" in gen_state.values()):
        log.append("  site pages rewritten: commit them in the site worktree")
    return ("PASS" if ok else "FAIL"), {"pages": res, "command_figure": fig, "generated": gen_state}


DDICT_POINTER = "labtalk/registries/current_ddict_feed.json"


def st_ddict(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """Rebuild the native DDICT feed (DDICT recipe book section 12) and move the pointer.

    PASS when docpush_preflight.check_ddict_feed reads READY. A new candidate
    workspace is written under docs/maintenance/reviews (reuse is refused by the
    tool); the pointer is rewritten to it. Both are tracked files: commit them.
    """
    if cmake_build(ctx, d, log, "ddict_export") != 0:
        return "FAIL", {"why": "ddict_export build"}
    exe = ctx.wt / "build" / "src" / "Release" / "ddict_export.exe"
    out = ctx.wt / "docs" / "maintenance" / "reviews" / f"ddict-feed-{ctx.run_id}"
    tool = "tools/datadict/catalog/ddict_feed.py"
    rc_b = run([ctx.py, tool, "build", "--repo-root", ".", "--executable", str(exe),
                "--catalog", "dottalkpp/data/datadict", "--out", str(out)], ctx.wt, log,
               d / "ddict_build.txt")
    if rc_b not in (0, 2):
        return "FAIL", {"why": "ddict_feed build", "build_exit": rc_b}
    rc_c = run([ctx.py, tool, "check", "--repo-root", ".", "--out", str(out)], ctx.wt, log,
               d / "ddict_check.txt")
    try:
        res = json.loads((d / "ddict_check.txt").read_text(encoding="utf-8"))
    except ValueError:
        return "FAIL", {"why": "ddict_feed check printed no JSON", "check_exit": rc_c}
    pointer = {"schema": "dottalk.ddict.current.v1", "observed_at_utc": _utc_now(),
               "manifest_sha256": res.get("manifest_sha256"),
               "workspace": out.relative_to(ctx.wt).as_posix(),
               "status": res.get("status"), "acceptance": "CANDIDATE"}
    (ctx.wt / DDICT_POINTER).write_text(json.dumps(pointer, indent=2) + "\n", encoding="utf-8",
                                        newline="\n")
    sys.path.insert(0, str(ctx.wt / "tools" / "fullstack_docs"))
    import docpush_preflight as dp  # noqa: E402
    final = dp.check_ddict_feed(ctx.wt)
    log.append(f"  feed {pointer['workspace']}: {final.get('status')}")
    return ("PASS" if final.get("status") == "READY" else "FAIL"), {
        "build_exit": rc_b, "check_exit": rc_c, "workspace": pointer["workspace"],
        "status": final.get("status"), "diagnostics": res.get("diagnostics"),
        "next": f"commit {pointer['workspace']} and {DDICT_POINTER}"}


def matrix_failures(text: str) -> list[str]:
    """The labels website_matrix_check.py names in its final FAIL line ([] on PASS)."""
    m = re.search(r"^website-matrix-check: FAIL -- (.+)$", text, re.M)
    return [x.strip() for x in m.group(1).split(",")] if m else []


def st_matrix(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
    """Last stage: the site's fail-closed publication gate, against this engine tree.

    Also writes stale_sections.txt, the matrix sections whose declared sources this
    run's range touched. That report existed and nothing ran it (AIF-214); it is a
    reading list for a person, so its exit never decides the stage.
    """
    if not ctx.site_root:
        log.append("  --site-root not given (a worktree of x64base-site)")
        return "NOT_RECORDED", {"todo": "pass --site-root <site worktree>"}
    if stage_runtime(ctx, d, log) != 0 or not (ctx.wt / "dottalkpp" / "bin" / "dottalkpp.exe").is_file():
        return "FAIL", {"why": "could not stage the runtime into dottalkpp/bin (build it first)"}
    rc = run([ctx.py, "tools/fullstack_docs/website_matrix_check.py", "--root", ".",
              "--site-root", str(ctx.site_root)], ctx.wt, log, d / "matrix.txt")
    run([ctx.py, "tools/fullstack_docs/build_website_section_matrix.py", "--stale-report",
         "--range", f"{ctx.base}..HEAD", "--engine-root", ".", "--site-root", str(ctx.site_root)],
        ctx.wt, log, d / "stale_sections.txt")
    fails = matrix_failures((d / "matrix.txt").read_text(encoding="utf-8", errors="replace"))
    log.extend(f"  FAIL {f}" for f in fails)
    return ("PASS" if rc == 0 and not fails else "FAIL"), {"exit": rc, "failed": fails}


def not_recorded(what: str):
    def _st(ctx: Ctx, d: Path, log: list[str]) -> tuple[str, dict]:
        log.append(f"  no repeatable command recorded yet for: {what}")
        return "NOT_RECORDED", {"todo": what}
    return _st


HANDLERS = {
    "audit": st_audit,
    "helpstore": st_helpstore,
    "metacollect": st_metacollect,
    "marks": st_marks,
    "harvest": st_harvest,
    "promote": st_promote,
    "verify": st_verify,
    "specs": st_specs,
    "mdo": st_mdo,
    "build": st_build,
    "glossary": st_glossary,
    "catalogs": st_catalogs,
    "ddict": st_ddict,
    "site": st_site,
    "milestones": st_milestones,
    "demo": st_demo,
    "matrix": st_matrix,
}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--worktree", required=True)
    ap.add_argument("--base", required=True, help="sha the run is measured from")
    ap.add_argument("--branch", default="", help="branch Assert-GitReady should expect")
    ap.add_argument("--stages", default=",".join(STAGES))
    ap.add_argument("--run-id", default=_dt.datetime.now().strftime("%Y%m%d-%H%M%S"))
    ap.add_argument("--python", default="")
    ap.add_argument("--specs", default="", help="comma list for the specs stage (default: the index and DTSCHEMA set)")
    ap.add_argument("--build-out", default="", help="build stage output root, outside any repo "
                    "(default: <worktree parent>/_fullstack_run_out)")
    ap.add_argument("--site-manifest", default="", help="the site's DEVELOPER_MANUAL_LATEST.json "
                    "to compare the public build with (report only)")
    ap.add_argument("--demo-source", default="", help="data root the demo card runs on; "
                    "copied, never written")
    ap.add_argument("--demo-out", default="", help="demo copy root, outside any repo "
                    "(default: <worktree parent>/_fullstack_run_out/demo)")
    ap.add_argument("--site-root", default="", help="site stage: a git worktree of x64base-site, "
                    "never the shared checkout")
    ap.add_argument("--promote-authorization", default="", help="promote stage: the owner's "
                    "hash-bound authorization envelope for the plan this run wrote")
    ap.add_argument("--wait-builds-seconds", type=int, default=600, help="before each cmake, "
                    "wait this long while another build runs on the host (default 600)")
    ap.add_argument("--vcpkg-installed", default="", help="configure: reuse this vcpkg_installed "
                    "folder (e.g. the main tree's build/vcpkg_installed) instead of reinstalling")
    a = ap.parse_args()
    ctx = Ctx(a)
    wanted = [s.strip() for s in a.stages.split(",") if s.strip()]
    unknown = [s for s in wanted if s not in HANDLERS]
    if unknown:
        ap.error(f"unknown stage(s): {unknown}; known: {STAGES}")
    head = _git(ctx, "rev-parse", "--short", "HEAD").strip()
    book = recipe_book_version(ctx.wt)
    print(f"recipe book {book}; run {ctx.run_id} at {head}")
    summary = []
    for s in [x for x in STAGES if x in wanted]:
        d = ctx.out / s
        d.mkdir(parents=True, exist_ok=True)
        log: list[str] = []
        started = _dt.datetime.now().isoformat(timespec="seconds")
        try:
            status, detail = HANDLERS[s](ctx, d, log)
        except Exception as e:  # noqa: BLE001
            status, detail = "FAIL", {"exception": repr(e)}
        res = {"stage": s, "status": status, "worktree": str(ctx.wt), "head": head,
               "base": ctx.base, "run_id": ctx.run_id, "recipe_book_version": book,
               "started": started,
               "finished": _dt.datetime.now().isoformat(timespec="seconds"),
               "platform": sys.platform, "detail": detail}
        (d / "result.json").write_text(json.dumps(res, indent=2), encoding="utf-8")
        (d / "report.md").write_text(
            f"# Stage {s}: {status}\n\nWorktree `{ctx.wt}` at {head}, base {ctx.base}, "
            f"run {ctx.run_id}, recipe book {book}, platform {sys.platform}.\n\n```\n" + "\n".join(log) + "\n```\n",
            encoding="utf-8")
        summary.append((s, status))
        print(f"{s:10s} {status}")
        if status != "PASS":
            print(f"stopped at {s}; see {d / 'report.md'}")
            return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
