#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: staging
# layer: gate
# owns: the change-set gate run from the pre-commit hook, and the hook installer
# project: project.x64base.runtime
# lane: AIF-050
# owner: member.derald
# status: candidate
# entry: python tools/staging/prepush_gate.py
# invoked_by: hook
"""
prepush_gate.py -- mechanical enforcement of the AI_PORTAL Pre-Push Gate.

IT RUNS AT COMMIT TIME, NOT PUSH TIME, AND THE NAME DOES NOT SAY SO.
Recorded 2026-08-24. `.git/hooks/pre-commit` invokes this guard (right after
repository_role_guard.py); `.git/hooks/pre-push` does NOT. So every message this
prints appears during `git commit`, and a change set is refused before it is
ever a commit -- which is the better place to stop it, and is why the wiring is
correct even though the name is misleading.

The name is historical: the AI_PORTAL rule it enforces is called the Pre-Push
Gate, and the gate moved earlier than its rule's name did. NOT RENAMED, because
the name is cited by that rule and by run records; corrected here instead, which
is the only place a reader of this file will look. `.git/hooks/` is not tracked,
so the wiring cannot be documented from inside the repository except here.


Single source of truth for the exclusion list is AI_PORTAL.md (the
"Outside-AI Delivery Rule", line ~300):

    "Do not include binaries, build directories, generated runtime data,
     unrelated formatting, cleanup, or branch operations."

This guard inspects a change set (staged index by default, or a commit range)
and classifies each path into three lanes:

  HARD BLOCK  -- things that must never be committed to source:
                build trees, CMake byproducts, compiled binaries, IDE project
                files. Presence => exit 2 (the gate fails).

  WARN/ACK    -- versioned data & runtime fixtures (DBF/DBT/FPT/CNX/CDX/INX,
                LMDB, generated help/metadata catalogs) and suspiciously large
                change sets. These CAN be legitimate (a deliberate fixture
                promotion the task named), so they do not hard-fail; they
                require an explicit acknowledgement flag. Without it => exit 3.

  OK          -- source, headers, docs, scripts, configs, manifests.

Exit codes:  0 clean - 2 hard-blocked - 3 warn-needs-ack - 4 usage/git error.

Usage:
  python tools/staging/prepush_gate.py                 # check staged index
  python tools/staging/prepush_gate.py --range @{u}..HEAD   # check a push range
  python tools/staging/prepush_gate.py --allow-data    # ack intentional fixtures
  python tools/staging/prepush_gate.py --allow-mass     # ack a large change set
  python tools/staging/prepush_gate.py --strict-aif     # AIF ledger/intake recon is hard
  python tools/staging/prepush_gate.py --skip-aif       # skip the AIF-number collision gate
  python tools/staging/prepush_gate.py --install-hook   # install managed commit + push hooks

The gate is advisory-by-design for the WARN lane: it never silently drops a
file, it reports and asks a human (or an agent) to name the mutation. It also
runs the AIF-number collision gate (tools/coordination/aif_collision_gate.py),
which HARD-blocks a duplicate lane number at the commit chokepoint.
"""
from __future__ import annotations

import argparse
import fnmatch
import os
import re
import subprocess
import sys

# --- Threshold for the "mass change" heuristic ---------------------------------
MASS_CHANGE_THRESHOLD = 60

# --- Threshold for listing the staged set by name (stowaway visibility) --------
STAGED_LIST_THRESHOLD = 15

# --- The file that rides in every commit by design -----------------------------
# tier0-refresh regenerates this at the end of every gate run, so it is dirty
# again the moment a commit finishes. That is deliberate. The side effect is
# that THE STAGED SET IS NEVER EMPTY, so git's own "nothing to commit" refusal
# -- the thing that normally catches a re-run -- can never fire here.
TIER0_STATE_PATH = "labtalk/ai_portal/TIER0_STATE.md"


def is_tier0_only(paths, range_spec, allow):
    """True when the staged set is EXACTLY the state file and nothing else.

    Kept pure and separate from main() so it can be exercised without shelling
    out to every portal gate -- the same reason repository_role_guard exposes
    validate_worktree. STAGED INDEX ONLY: a --range check reads history that
    may already contain such commits, and blocking a push on a mistake already
    made is a permanently red gate, which is a switched-off gate.
    """
    if range_spec is not None or allow:
        return False
    return (len(paths) == 1
            and paths[0].replace("\\", "/") == TIER0_STATE_PATH)


def tier0_only_message():
    """The block text, as lines.

    THE FIRST INSTRUCTION IS TO READ THE LOG, NOT TO UNDO ANYTHING. On the
    occasion that produced this guard, the reflex was to remove the duplicate
    commit, and the reset reached for --hard in a shared worktree: 38 files of
    a concurrent session's uncommitted work, gone, unrecoverable because
    unstaged changes never enter the object database. The papercut cost
    nothing; the reflex cost everything. So this message never names a
    destructive verb.
    """
    return [
        "BLOCKED -- the only staged file is TIER0_STATE.md, which rides in "
        "every commit by design.",
        "This is what an accidental re-run of an already-successful commit "
        "looks like: the real change went in a moment ago, `git add` found "
        "nothing left, and the commit went ahead anyway on the regenerated "
        "state file alone -- carrying the previous message and none of its "
        "content.",
        "Check `git log --oneline -3` FIRST. If the message you are about to "
        "use is already there, the work IS committed and there is nothing to "
        "do; a duplicate that already exists is a cosmetic problem and not "
        "worth a history rewrite in a shared worktree.",
        "If a refresh-only commit really is what you want, re-run with "
        "--allow-tier0-only (or set X64BASE_ALLOW_TIER0_ONLY=1).",
    ]

# --- HARD BLOCK patterns (never belong in a source commit) ---------------------
# Directory-segment matches (any path containing the segment) and glob suffixes.
HARD_BLOCK_DIR_SEGMENTS = (
    "/CMakeFiles/",
    "/build-msvc/",
    "/_tvision_local/",
)
HARD_BLOCK_PATH_PREFIXES = (
    "build/",
    "out/",
    "dist/",
    "bin/",
    "obj/",
)
HARD_BLOCK_PATH_PREFIX_GLOBS = (
    "build-*/",
    "build_*/",
    "cmake-build-*/",
)
HARD_BLOCK_SUFFIXES = (
    ".exe", ".dll", ".lib", ".pdb", ".obj", ".ilk", ".exp", ".pch",
    ".sln", ".vcxproj", ".vcxproj.filters", ".vcxproj.user",
    ".recipe", ".tlog", ".lastbuildstate",
    # LMDB environments (data.mdb / lock.mdb). DERIVED index backend, measured at
    # 53 GB in dottalkpp/data/lmdb on 2026-07-14; it must NEVER reach C:\x64base or
    # GitHub -- publish the CDX and regenerate LMDB locally. The .gitignore ignores
    # /data/lmdb/ and DATA_DIR_SEGMENTS only WARNS on that path, so a stray .mdb
    # written elsewhere would slip the gate. A hard suffix block makes "never .mdb"
    # enforced by mechanism regardless of location (the gate is the memory).
    ".mdb",
)
HARD_BLOCK_BASENAMES = (
    "CMakeCache.txt",
    "cmake_install.cmake",
    "CTestTestfile.cmake",
    "build.ninja",
)

# --- WARN lane: versioned data & generated runtime data ------------------------
DATA_SUFFIXES = (".dbf", ".dbt", ".fpt", ".cnx", ".cdx", ".inx", ".mdx")
# NOT here, deliberately, by owner ruling 2026-08-19: the FoxPro designer
# extensions -- .scx/.sct, .mnx/.mnt, .vcx/.vct, .frx/.frt -- are VALID
# x64base extensions. AIF-120 R10 measured that they are DBF tables, and an
# earlier version of this line added them here on that basis. That conflated
# two different things: this list exists to flag RUNTIME DATA CHURN staged by
# accident (regenerated indexes, help tables), and a form or menu is an
# AUTHORED ARTIFACT this project produces. Being DBF-shaped is a fact about
# the container, not about the role. They stay source.
DATA_DIR_SEGMENTS = (
    "/data/dbf/",
    "/data/indexes/",
    "/data/lmdb/",
    "/data/help/",
    "/data/metadata/",
    "/data/manuals/",
)

# --- AIF-number collision gate (AIF-050 coordination enforcement) --------------
# The commit is the one chokepoint every parallel session funnels through, so the
# duplicate-AIF check runs here regardless of whether any session ran the
# coordinator. A duplicate is a HARD block (it can never be a legitimate commit).
AIF_COLLISION_GATE = "tools/coordination/aif_collision_gate.py"
SETPATH_CASE_GATE = "tools/staging/setpath_case_gate.py"   # AIF-145 S-7
REPOSITORY_ROLE_GUARD = "tools/staging/repository_role_guard.py"

# --- AI report-audit gate (portal report-hygiene enforcement) ------------------
# When a push touches the AI-portal report surface (closeouts, received external
# intake packages, or the report registries/contracts), the ai_report_audit
# invariant must hold tree-wide: every enforced closeout carries a valid
# provenance envelope and no report id is duplicated. This is the "hallmark" that
# keeps the audit green -- a HARD block on any hard finding (intake findings are
# advisory and never block).
REPORT_AUDIT_GATE = "labtalk/ai_portal/audit_trail.py"
REPORT_SURFACE_PREFIXES = (
    "docs/maintenance/SESSION_CLOSEOUT_",
    "docs/maintenance/external_ai_intake/",
    "labtalk/ai_portal/",
    "labtalk/registries/ai_report_audit.yaml",
    "labtalk/registries/ai_report_index.yaml",
    "labtalk/registries/projects.yaml",
)

# --- Portal feed registry (AIF-132, advisory observation cycle) ---------------
# The typed feed seam is intentionally advisory until its known-bad tests and a
# real observation cycle establish acceptable noise. Do not turn a finding into
# a hard block here; promotion is an owner ruling recorded by the feed contract.
PORTAL_FEED_GATE = "labtalk/ai_portal/validate_portal_feeds.py"
PORTAL_ASSERTION_GATE = "labtalk/ai_portal/validate_portal_assertions.py"
PORTAL_FEED_STATUS_GATE = "labtalk/ai_portal/build_portal_feed_status.py"
PORTAL_FEED_SURFACE_PREFIXES = (
    "docs/contracts/DOTTALK_PORTAL_FEED_CONTRACT_V1.md",
    "docs/maintenance/AIF132_AI_PORTAL_FEED_HARDENING_LANE_V1.md",
    "docs/maintenance/SESSION_CLOSEOUT_AI_PORTAL_FEED_HARDENING_2026-08-26.md",
    "docs/maintenance/SESSION_CLOSEOUT_AI_PORTAL_STRUCTURED_ASSERTIONS_2026-08-26.md",
    "labtalk/ai_portal/build_portal_feed_status.py",
    "labtalk/ai_portal/validate_portal_assertions.py",
    "labtalk/ai_portal/validate_portal_feeds.py",
    "labtalk/ai_portal/tests/test_build_portal_feed_status.py",
    "labtalk/ai_portal/tests/test_validate_portal_assertions.py",
    "labtalk/ai_portal/tests/test_validate_portal_feeds.py",
    "labtalk/registries/current_fullstack_doc_push.yaml",
    "labtalk/registries/portal_assertions.yaml",
    "labtalk/registries/portal_feeds.yaml",
    "labtalk/reports/portal/portal_feed_status_latest.json",
    "labtalk/reports/portal/portal_feed_status_latest.md",
)

# --- Normalization guards (refcheck / normcheck) -- catalog-drift enforcement ----
# The command/function surface is described in several places (registry, SYSCMD,
# SYSFUNC, the *ref help catalogs, command_catalog) authored by different hands at
# different times. These guards fail when those descriptions disagree, so the drift
# a multi-session flush accumulates ("herding cats") cannot quietly re-open. Run
# ADVISORY by default (report, never block an in-flight commit); promote to a hard
# block per-lane via each guard's own LANE_SEVERITY, or wholesale with --strict-norm.
# Only run when the change set actually touches the surface (doc-only commits skip).
NORMALIZATION_GUARDS = (
    ("refcheck", "tools/fullstack_docs/refcheck_v1.py", ("--root", "{root}")),
    ("normcheck", "tools/fullstack_docs/normcheck_v1.py", ("{root}",)),
    # edrefcheck guards the EDUCATIONAL catalog, whose failure mode differs from
    # refcheck's: refcheck asks "does this command exist", edrefcheck asks "does
    # this teaching material hold together as a course" -- a script_ref naming a
    # file that is not there, a prereq naming a topic that is not there, a title
    # over the C80 that HELP_TOPIC.TITLE would silently truncate. Added under
    # AIF-118; `include/` is already in NORM_RELEVANT_PREFIXES, so a change to
    # include/edref.hpp triggers it without widening the trigger set.
    ("edrefcheck", "tools/fullstack_docs/edrefcheck_v1.py", ("--root", "{root}")),
)
NORM_RELEVANT_PREFIXES = (
    "include/", "src/cli/", "src/ext/", "src/help/",
    "dottalkpp/data/metadata/", "tools/fullstack_docs/",
)

# --- Embedded-BOM guard --------------------------------------------------------
# A UTF-8 BOM (EF BB BF) after byte 0 breaks MSVC (C3872/C2014/C2143). This is the
# AIF-062 backfill regression: a banner prepended above a BOM stranded it mid-file.
# HARD-block any staged C/C++ source whose blob carries an embedded BOM.
UTF8_BOM = b"\xef\xbb\xbf"
BOM_CHECK_SUFFIXES = (
    ".h", ".hpp", ".hh", ".hxx", ".ipp", ".inl",
    ".c", ".cc", ".cpp", ".cxx",
)


def run_git(args: list[str]) -> str:
    try:
        out = subprocess.run(
            ["git"] + args,
            check=True, capture_output=True, text=True,
        )
        return out.stdout
    except FileNotFoundError:
        print("prepush-gate: git not found on PATH", file=sys.stderr)
        sys.exit(4)
    except subprocess.CalledProcessError as e:
        print(f"prepush-gate: git {' '.join(args)} failed:\n{e.stderr}", file=sys.stderr)
        sys.exit(4)


def changed_paths(range_spec: str | None) -> list[str]:
    if range_spec:
        # What the head adds since it left the base, as a pull request shows it.
        # A plain A..B diff also lists every path the BASE gained meanwhile:
        # 2026-12-22, a 10-file HELP rebuild was refused as a mass change
        # because development moved on by 61 paths during its build.
        if "..." not in range_spec:
            range_spec = range_spec.replace("..", "...", 1)
        raw = run_git(["diff", "--name-only", "--diff-filter=ACMR", range_spec])
    else:
        raw = run_git(["diff", "--cached", "--name-only", "--diff-filter=ACMR"])
    return [p.strip().strip('"') for p in raw.splitlines() if p.strip()]


def norm(path: str) -> str:
    return "/" + path.replace("\\", "/").lstrip("/")


def is_hard_block(path: str) -> bool:
    p = norm(path)
    base = p.rsplit("/", 1)[-1]
    rel = p.lstrip("/")
    if any(seg in p for seg in HARD_BLOCK_DIR_SEGMENTS):
        return True
    if any(rel.startswith(pre) for pre in HARD_BLOCK_PATH_PREFIXES):
        return True
    if any(fnmatch.fnmatch(rel, g + "*") for g in HARD_BLOCK_PATH_PREFIX_GLOBS):
        return True
    if base in HARD_BLOCK_BASENAMES:
        return True
    low = base.lower()
    if any(low.endswith(sfx) for sfx in HARD_BLOCK_SUFFIXES):
        return True
    return False


def is_data_fixture(path: str) -> bool:
    p = norm(path).lower()
    if any(p.endswith(sfx) for sfx in DATA_SUFFIXES):
        return True
    if any(seg in p for seg in DATA_DIR_SEGMENTS):
        return True
    return False


def _staged_blob(path: str, range_spec: str | None) -> bytes | None:
    """Return the bytes git will commit for `path` (staged index, or range tip)."""
    rev = range_spec.split("..")[-1] if range_spec else ""
    spec = f"{rev}:{path}" if rev else f":{path}"
    try:
        out = subprocess.run(["git", "show", spec], capture_output=True)
    except FileNotFoundError:
        return None
    return out.stdout if out.returncode == 0 else None


# TPC KIT GUARD -- HARD (TPC-E-derived scoping, ruling E4a, owner 2026-12-12).
#
# EGen (TPC's TPC-E kit, C++) is licensed under the TPC EULA. The owner ruled
# that the kit, its input files and everything generated from it stay outside
# every repository and off the site; only our own code (DDL schema files,
# loader, query texts, driver) lives in dottalkpp/data/systems/tpce_derived.
# The bundle refuses a data folder inside a git work tree (E4b); this is the
# second fence, at the commit chokepoint:
#   1. a path whose folder is named like the kit's input/output folders, or a
#      file named like a kit program/source (EGen*), anywhere in the tree;
#   2. a path under the TPC-E-derived bundle outside its own code folders;
#   3. a staged text blob that carries the EULA redistribution legend or the
#      kit's source-header phrase. The phrases are assembled at run time so
#      this file never carries them itself.
TPCE_BUNDLE_PREFIX = "dottalkpp/data/systems/tpce_derived/"
TPCE_BUNDLE_ALLOWED = ("schemas/", "scripts/")
TPC_KIT_DIR_NAMES = ("flat_in", "flat_out")
TPC_KIT_MARKERS = (
    " ".join(["THE", "TPC", "SOFTWARE", "IS", "AVAILABLE", "WITHOUT", "CHARGE", "FROM", "TPC"]),
    " ".join(["a", "benchmark", "specification", "maintained", "by", "the", "TPC"]),
)
TPC_KIT_SCAN_LIMIT = 8 * 1024 * 1024


def tpc_kit_reason(path: str, blob: bytes | None) -> str | None:
    """Why `path` (with its staged bytes) may not be committed, or None."""
    rel = norm(path).lstrip("/")
    segs = rel.lower().split("/")
    if any(s in TPC_KIT_DIR_NAMES for s in segs[:-1]):
        return "sits in a folder named like the TPC kit's input/output folders"
    base = segs[-1]
    if base.startswith("egen") and not base.endswith((".md", ".txt")):
        return "is named like a TPC kit (EGen) program or source file"
    if rel.startswith(TPCE_BUNDLE_PREFIX):
        rest = rel[len(TPCE_BUNDLE_PREFIX):]
        if "/" in rest and not rest.startswith(TPCE_BUNDLE_ALLOWED):
            return "is under the TPC-E-derived bundle but outside schemas/ and scripts/ (data stays outside the repo)"
        if rest.startswith("scripts/") and not rest.lower().endswith((".py", ".ps1")):
            return "is not a .py or .ps1 file in the TPC-E-derived scripts folder"
        if rest.startswith("schemas/") and not rest.lower().endswith(".schema.json"):
            return "is not a DDL schema file in the TPC-E-derived schemas folder"
    if blob is not None and len(blob) <= TPC_KIT_SCAN_LIMIT:
        text = blob.decode("utf-8", "ignore").upper()
        for m in TPC_KIT_MARKERS:
            if m.upper() in text:
                return "carries TPC kit / EULA text"
    return None


def tpc_kit_offenders(paths: list[str], range_spec: str | None) -> list[tuple[str, str]]:
    bad = []
    for p in paths:
        reason = tpc_kit_reason(p, _staged_blob(p, range_spec))
        if reason:
            bad.append((p, reason))
    return bad


def embedded_bom_offenders(paths: list[str], range_spec: str | None) -> list[str]:
    """C/C++ source paths whose committed blob carries a BOM after byte 0."""
    bad = []
    for p in paths:
        if not p.lower().endswith(BOM_CHECK_SUFFIXES):
            continue
        blob = _staged_blob(p, range_spec)
        if blob is not None and blob.find(UTF8_BOM) > 0:
            bad.append(p)
    return bad


# NEW COMMAND CONTRACT WITH NO WORKED EXAMPLE -- ADVISORY (owner "go" 2026-12-16 PT).
# The daily Command Contract Inventory showed "no worked example" climbing from 10
# to 36 in two weeks: a report a week later is too late to be acted on, so the
# gap is named at the commit that creates it. Only a contract (command) that is
# NEW in this change set counts -- an existing gap is the backlog the daily page
# counts tree-wide, and a gate that repeats the backlog stops being read.
# The parse is tools/fullstack_docs/contract_inventory.py, the same one the
# inventory and the engine miner port use.
def new_contracts_without_example(paths: list[str], range_spec: str | None) -> list[tuple[str, str]]:
    src_exts = (".cpp", ".hpp", ".h", ".cc", ".cxx")
    cands = [p for p in paths if norm(p).endswith(src_exts)]
    if not cands:
        return []
    try:
        root = run_git(["rev-parse", "--show-toplevel"]).strip()
        sys.path.insert(0, os.path.join(root, "tools", "fullstack_docs"))
        import contract_inventory as ci  # noqa: PLC0415
    except Exception:  # noqa: BLE001 -- advisory; never sink the gate
        return []
    old_rev = range_spec.split("..")[0] if range_spec and ".." in range_spec else "HEAD"
    out = []
    for p in cands:
        new = _staged_blob(p, range_spec)
        if not new or b"@dottalk.usage v1" not in new:
            continue
        try:
            old = subprocess.run(["git", "show", f"{old_rev}:{p}"], capture_output=True)
            old_text = old.stdout.decode("utf-8", "replace") if old.returncode == 0 else ""
            old_cmds = {c.command for c in ci.contracts_in_text(p, old_text) if c.command}
            for c in ci.contracts_in_text(p, new.decode("utf-8", "replace")):
                if not c.command or c.command in old_cmds:
                    continue
                if not (c.sections.get("EXAMPLES") or c.sections.get("EXAMPLE")):
                    out.append((p, c.command))
        except Exception:  # noqa: BLE001
            continue
    return out


def run_aif_collision_gate(strict: bool) -> int:
    """Run the AIF-number collision gate at the repo root and return its exit code
    (0 clean, 1 duplicate / strict-unreconciled). A missing gate script is treated
    as non-fatal so this stays robust if the coordination toolkit is absent; its
    own report is inherited to stdout/stderr in place."""
    root = run_git(["rev-parse", "--show-toplevel"]).strip()
    gate = os.path.join(root, *AIF_COLLISION_GATE.split("/"))
    if not os.path.isfile(gate):
        print(f"prepush-gate: AIF collision gate not found (skipped): {AIF_COLLISION_GATE}",
              file=sys.stderr)
        return 0
    cmd = [sys.executable, gate, "--root", root]
    if strict:
        cmd.append("--strict")
    return subprocess.run(cmd).returncode


def run_report_audit_gate() -> int:
    """Run the AI report-audit at the repo root and return its exit code (0 green,
    1 hard closeout findings). A missing script is non-fatal (returns 0) so the
    gate stays robust if the portal toolkit is absent; the audit's own report is
    inherited to stdout in place."""
    root = run_git(["rev-parse", "--show-toplevel"]).strip()
    gate = os.path.join(root, *REPORT_AUDIT_GATE.split("/"))
    if not os.path.isfile(gate):
        print(f"prepush-gate: report-audit gate not found (skipped): {REPORT_AUDIT_GATE}",
              file=sys.stderr)
        return 0
    return subprocess.run([sys.executable, gate, "--repo-root", root]).returncode


def run_normalization_guards() -> int:
    """Run refcheck + normcheck. Their reports print (so drift is never forgotten);
    returns 1 if any reported a fail-lane, 0 otherwise. A missing guard is skipped
    (non-fatal), so this stays robust if the fullstack-docs toolkit is absent."""
    root = run_git(["rev-parse", "--show-toplevel"]).strip()
    worst = 0
    for name, rel, extra in NORMALIZATION_GUARDS:
        script = os.path.join(root, *rel.split("/"))
        if not os.path.isfile(script):
            print(f"prepush-gate: normalization guard not found (skipped): {rel}",
                  file=sys.stderr)
            continue
        cmd = [sys.executable, script] + [a.format(root=root) for a in extra]
        if subprocess.run(cmd, cwd=root).returncode != 0:
            worst = 1
    return worst


def run_repository_role_guard() -> int:
    """Validate the current path and branch before inspecting a change set."""
    root = run_git(["rev-parse", "--show-toplevel"]).strip()
    guard = os.path.join(root, *REPOSITORY_ROLE_GUARD.split("/"))
    if not os.path.isfile(guard):
        print(
            f"prepush-gate: repository role guard missing: {REPOSITORY_ROLE_GUARD}",
            file=sys.stderr,
        )
        return 2
    return subprocess.run([sys.executable, guard, "--root", root]).returncode


# --- Per-clone git state (OI-039) ----------------------------------------------
# Settings no commit can carry, yet each decides what this clone shows or checks.
MANAGED_HOOKS = ("pre-commit", "pre-push")


def clone_state_lines(settings: dict[str, str], exclude_rules: list[str],
                      hooks: list[str]) -> list[str]:
    """The report, kept pure so it can be tested without a repository."""
    lines = [f"  {key:26s}: {value or '(not set)'}" for key, value in settings.items()]
    rules = f"{len(exclude_rules)} rule(s)"
    if exclude_rules:
        rules += ": " + ", ".join(exclude_rules[:5])
        if len(exclude_rules) > 5:
            rules += ", ..."
    lines.append(f"  {'info/exclude':26s}: {rules}")
    lines.append(f"  {'hooks installed':26s}: {', '.join(hooks) or 'none'}")
    missing = [h for h in MANAGED_HOOKS if h not in hooks]
    if missing:
        lines.append(f"  {'hooks missing':26s}: {', '.join(missing)} "
                     "(this gate does not run by itself; --install-hook adds them)")
    return lines


def print_clone_state() -> None:
    """Print this clone's private git state. It changes and blocks nothing."""
    def ask(*args: str) -> str:
        r = subprocess.run(["git", *args], capture_output=True, text=True)
        return r.stdout.strip() if r.returncode == 0 else ""

    settings = {key: ask("config", "--get", key)
                for key in ("status.showUntrackedFiles", "core.excludesFile", "core.hooksPath")}
    try:
        with open(ask("rev-parse", "--git-path", "info/exclude"),
                  encoding="utf-8", errors="replace") as f:
            rules = [ln.strip() for ln in f if ln.strip() and not ln.startswith("#")]
    except OSError:
        rules = []
    try:
        hooks = sorted(h for h in os.listdir(ask("rev-parse", "--git-path", "hooks"))
                       if not h.endswith(".sample"))
    except OSError:
        hooks = []
    print("prepush-gate: git settings private to this clone (information only)")
    for line in clone_state_lines(settings, rules, hooks):
        print(line)


def install_hook() -> int:
    root = run_git(["rev-parse", "--show-toplevel"]).strip()
    guard = os.path.join(root, *REPOSITORY_ROLE_GUARD.split("/"))
    return subprocess.run(
        [sys.executable, guard, "--root", root, "--install-hooks"]
    ).returncode


class PortalCheckExecutionError(RuntimeError):
    """A configured portal checker existed but did not complete its contract."""

    def __init__(self, rel: str, detail: str):
        self.rel = rel
        self.detail = detail
        super().__init__(f"{rel}: {detail}")


def _run_portal_check(
    rel: str,
    extra: list[str],
    expected: tuple[int, ...] = (0,),
) -> int:
    """Run an AIF-082 portal check. A MISSING check is never fatal.

    Deliberate: these checks are newer than the gate and a clone or an older
    worktree may not carry them yet. A gate that hard-fails because an optional
    sub-check is absent would wedge exactly the people it exists to protect --
    which is the failure `check_mandatory_tracked.py` was written to detect, and
    it would be poor form to introduce it here.
    """
    root = run_git(["rev-parse", "--show-toplevel"]).strip()
    script = os.path.join(root, *rel.split("/"))
    if not os.path.exists(script):
        print(f"  (skipped: {rel} not present)")
        return 0
    try:
        rc = subprocess.run([sys.executable, script] + extra, cwd=root).returncode
    except (OSError, subprocess.SubprocessError) as exc:
        raise PortalCheckExecutionError(rel, f"could not run: {exc}") from exc
    if rc not in expected:
        raise PortalCheckExecutionError(
            rel,
            f"unexpected exit {rc}; expected one of {expected}",
        )
    return rc


def main() -> int:
    ap = argparse.ArgumentParser(description="AI_PORTAL Pre-Push Gate enforcement.")
    ap.add_argument("--range", dest="range_spec", default=None,
                    help="commit range to check (e.g. @{u}..HEAD); default = staged index")
    ap.add_argument("--allow-data", action="store_true",
                    help="acknowledge intentional data/fixture changes (the task named the mutation)")
    ap.add_argument("--allow-mass", action="store_true",
                    help="acknowledge a large change set")
    ap.add_argument("--allow-tier0-only", action="store_true",
                    help="acknowledge a commit whose only staged file is "
                         "TIER0_STATE.md (normally an accidental re-run)")
    ap.add_argument("--install-hook", action="store_true",
                    help="install this gate as a git pre-commit hook and exit")
    ap.add_argument("--strict-aif", action="store_true",
                    help="promote the AIF ledger/intake reconciliation to a hard failure")
    ap.add_argument("--skip-aif", action="store_true",
                    help="skip the AIF-number collision gate")
    ap.add_argument("--skip-report-audit", action="store_true",
                    help="skip the AI report-audit (portal report-hygiene) gate")
    ap.add_argument("--skip-norm", action="store_true",
                    help="skip the normalization (refcheck/normcheck) catalog-drift guards")
    ap.add_argument("--skip-portal", action="store_true",
                    help="skip the AIF-082 portal gates (house style, mandatory-tracked, "
                         "stale index.lock, Session Log row)")
    ap.add_argument("--strict-norm", action="store_true",
                    help="promote normalization catalog drift to a hard failure (exit 2)")
    args = ap.parse_args()

    # The two acknowledgement flags are also readable from the environment, following the
    # X64BASE_ALLOW_STAGING_BRANCH precedent in repository_role_guard.py.
    #
    # Why this is needed: the pre-commit hook invokes this gate with NO arguments, so when
    # the gate refuses and says "re-run with --allow-mass", there is no way to comply from
    # a normal `git commit`. The only route left was --no-verify, which discards every
    # other check in the gate -- the mass-change warning would end up disabling the
    # hard-block, house-style, and mandatory-tracked checks along with itself. That is a
    # strictly worse outcome than the thing being acknowledged.
    #
    # An env var keeps the acknowledgement NARROW (one flag), SCOPED (one command
    # invocation), and LOUD (announced below). It is not a bypass: hard-blocks still fail.
    #
    #   Windows : set X64BASE_ALLOW_MASS=1  &&  git commit ...
    #   POSIX   : X64BASE_ALLOW_MASS=1 git commit ...
    if os.environ.get("X64BASE_ALLOW_MASS") == "1":
        args.allow_mass = True
    if os.environ.get("X64BASE_ALLOW_DATA") == "1":
        args.allow_data = True
    if os.environ.get("X64BASE_ALLOW_TIER0_ONLY") == "1":
        args.allow_tier0_only = True
    for name, on in (("X64BASE_ALLOW_MASS", args.allow_mass),
                     ("X64BASE_ALLOW_DATA", args.allow_data),
                     ("X64BASE_ALLOW_TIER0_ONLY", args.allow_tier0_only)):
        if on and os.environ.get(name) == "1":
            print(f"prepush-gate: {name}=1 -- acknowledgement accepted from the "
                  f"environment. Every other check still runs.")

    if args.install_hook:
        return install_hook()

    if run_repository_role_guard() != 0:
        print(
            "prepush-gate: BLOCKED -- repository path/branch role check failed.",
            file=sys.stderr,
        )
        return 2

    print_clone_state()

    paths = changed_paths(args.range_spec)
    scope = args.range_spec or "staged index"
    if not paths:
        print(f"prepush-gate: no changes in {scope} -- clean.")
        return 0

    hard = [p for p in paths if is_hard_block(p)]
    data = [p for p in paths if p not in hard and is_data_fixture(p)]
    ok = [p for p in paths if p not in hard and p not in data]

    print(f"prepush-gate: inspecting {len(paths)} path(s) in {scope}")
    print(f"  source/docs/config : {len(ok)}")
    print(f"  data/fixtures      : {len(data)}")
    print(f"  hard-block         : {len(hard)}")

    # STAGED-SET VISIBILITY -- advisory by name, small sets only. Counts alone
    # let a pre-staged stowaway ride: a file staged by another session (or a
    # hook) is invisible in "N path(s)" until the commit's own stat output, when
    # it is already in history. Measured 2026-08-10: cf5caa7bb shipped a third
    # file its author never staged. Listing every path for sets under the
    # threshold makes the stowaway visible at the moment it can still be
    # unstaged; large sets already trip the mass-change WARN above.
    if len(paths) <= STAGED_LIST_THRESHOLD:
        for p in sorted(paths):
            print(f"    = {p}")

    # TIER0-ONLY COMMIT -- hard, staged index only (AIF-078, 2026-08-29).
    #
    # TIER0_STATE.md rides in every commit BY DESIGN, so the staged set is
    # never empty and git's "nothing to commit" refusal -- the safety net that
    # normally catches a re-run of an already-successful commit -- can never
    # fire in this repository. Every accidental re-run therefore SUCCEEDS,
    # producing a real commit that carries the previous one's message and none
    # of its content.
    #
    # MEASURED, THREE TIMES IN ONE SESSION (2026-08-28/29). The third produced
    # a70145a63, a duplicate of 272a00a54's message with 204 lines of the work
    # missing, sitting one commit ABOVE the real one -- so `git log` shows the
    # empty one first. Undoing that duplicate is what cost a concurrent session
    # 38 files of uncommitted work. The guard is cheap; it sits upstream of an
    # expensive reflex.
    #
    # THERE IS NO CASE where committing ONLY the regenerated state file is the
    # intent: it is derived, it is refreshed automatically, and it rides in the
    # next real commit anyway. A deliberate refresh-only commit stays reachable
    # through the acknowledgement -- narrow, scoped and loud like the other two.
    if is_tier0_only(paths, args.range_spec, args.allow_tier0_only):
        print("", file=sys.stderr)
        for line in tier0_only_message():
            print(f"  {line}", file=sys.stderr)
        print("\nprepush-gate: FAIL (exit 2).", file=sys.stderr)
        return 2

    exit_code = 0

    if hard:
        print("\n  BLOCKED -- these never belong in a source commit "
              "(build trees / binaries / IDE project files):", file=sys.stderr)
        for p in sorted(hard)[:40]:
            print(f"    X {p}", file=sys.stderr)
        if len(hard) > 40:
            print(f"    ... and {len(hard) - 40} more", file=sys.stderr)
        print("  Unstage them (git restore --staged <path>) or add to .gitignore.",
              file=sys.stderr)
        exit_code = 2

    if data and not args.allow_data:
        print("\n  WARN -- data/runtime fixtures staged. These are report-only unless "
              "the task named the mutation.", file=sys.stderr)
        for p in sorted(data)[:40]:
            print(f"    ? {p}", file=sys.stderr)
        if len(data) > 40:
            print(f"    ... and {len(data) - 40} more", file=sys.stderr)
        print("  If intentional, re-run with --allow-data (or restore them).",
              file=sys.stderr)
        if exit_code == 0:
            exit_code = 3

    if len(paths) > MASS_CHANGE_THRESHOLD and not args.allow_mass:
        print(f"\n  WARN -- {len(paths)} paths staged (> {MASS_CHANGE_THRESHOLD}). "
              "Large sets often mean an accidental mass add or an un-sliced batch.",
              file=sys.stderr)
        print("  Confirm the scope, then re-run with --allow-mass if intentional.",
              file=sys.stderr)
        if exit_code == 0:
            exit_code = 3

    bom = embedded_bom_offenders(paths, args.range_spec)
    if bom:
        print("\n  BLOCKED -- staged source file(s) carry an embedded UTF-8 BOM "
              "(EF BB BF after byte 0), which breaks MSVC (C3872/C2014):", file=sys.stderr)
        for p in sorted(bom)[:40]:
            print(f"    x {p}", file=sys.stderr)
        if len(bom) > 40:
            print(f"    ... and {len(bom) - 40} more", file=sys.stderr)
        print("  Re-save as UTF-8 without BOM (strip the stray bytes) before committing.",
              file=sys.stderr)
        exit_code = 2  # hard block

    tpc = tpc_kit_offenders(paths, args.range_spec)
    if tpc:
        print("\n  BLOCKED -- TPC kit material (EGen, its files or anything generated from it) "
              "never enters the repository (TPC-E-derived ruling E4a):", file=sys.stderr)
        for p, why in sorted(tpc)[:40]:
            print(f"    x {p} -- {why}", file=sys.stderr)
        print("  Keep the kit and the run folders outside every git work tree (D:\\tpc\\...).",
              file=sys.stderr)
        exit_code = 2  # hard block

    if not args.skip_aif:
        print()  # spacer before the sub-gate's own report
        if run_aif_collision_gate(args.strict_aif) != 0:
            print("\n  BLOCKED -- AIF-number collision: a duplicate lane number is present "
                  "in the intake queue. Renumber one via "
                  "tools/coordination/session_coordinator.py claim-aif.", file=sys.stderr)
            exit_code = 2  # hard block dominates any WARN already set

    # AIF-145 S-7 (owner 2026-12-09): a SET PATH whose case differs from the
    # folder on disk works on Windows and opens a missing folder on Linux/WSL.
    staged_scripts = [p for p in paths if p.lower().endswith(('.dts', '.dot'))]
    if staged_scripts:
        print("\n=== SET PATH case (AIF-145 S-7) ===")
        if _run_portal_check(SETPATH_CASE_GATE, staged_scripts, (0, 1)) != 0:
            print("\n  BLOCKED -- a staged script spells a SET PATH folder in a case that "
                  "differs from the disk. Respell it: python tools/staging/setpath_case_gate.py "
                  "--apply FILE", file=sys.stderr)
            exit_code = 2  # hard block

    touches_report_surface = any(
        p.replace("\\", "/").startswith(REPORT_SURFACE_PREFIXES) for p in paths)
    if not args.skip_report_audit and touches_report_surface:
        print("\n=== AI report-audit (portal report hygiene) ===")
        if run_report_audit_gate() != 0:
            print("\n  BLOCKED -- AI report-audit found hard findings (a closeout is missing "
                  "its ai_report_audit envelope, or a report id is duplicated). Fix the "
                  "envelope(s) or renumber the id; intake-package findings are advisory and "
                  "never block.", file=sys.stderr)
            exit_code = 2  # hard block

    touches_portal_feed_surface = any(
        p.replace("\\", "/").startswith(PORTAL_FEED_SURFACE_PREFIXES) for p in paths)
    if touches_portal_feed_surface:
        print("\n=== Portal feed contract (AIF-132, advisory) ===")
        feed_rc = _run_portal_check(PORTAL_FEED_GATE, [], (0, 1, 2, 3))
        assertion_rc = _run_portal_check(
            PORTAL_ASSERTION_GATE, [], (0, 1, 2, 3))
        status_rc = _run_portal_check(
            PORTAL_FEED_STATUS_GATE, ["--check"], (0, 1, 2, 3))
        if any(rc != 0 for rc in (feed_rc, assertion_rc, status_rc)):
            print("\n  ADVISORY -- Portal feed validation reported drift or could not "
                  "evaluate the registries/status projection. NOT blocking during the AIF-132 "
                  "observation cycle; review the findings above before hardening.")

    touches_surface = any(
        p.replace("\\", "/").startswith(NORM_RELEVANT_PREFIXES) for p in paths)
    if not args.skip_norm and touches_surface:
        print("\n=== normalization guards (refcheck / normcheck) ===")
        if run_normalization_guards() != 0:
            if args.strict_norm:
                print("\n  BLOCKED -- normalization guard found catalog drift "
                      "(--strict-norm).", file=sys.stderr)
                exit_code = 2
            else:
                print("\n  ADVISORY -- catalog drift present (see above); NOT blocking. "
                      "Re-derive the lagging catalog (SYSCMD/SYSFUNC), or promote to a "
                      "hard block with --strict-norm / a lane's LANE_SEVERITY.")

    # ---- AIF-082 portal gates ------------------------------------------------
    # Four checks, each closing a rule that previously had no mechanism. 6.7
    # measured what that absence costs: obligations with gates held at 83-94
    # percent compliance, the one without held at 33. Severities differ on
    # purpose and each is argued, not assumed.
    if not args.skip_portal:
        print("\n=== AIF-082 portal gates ===")

        # 1. INDEX LOCK -- DELIBERATELY NOT CHECKED HERE. R138, amended the
        # same day it was made.
        #
        # This gate runs from .git/hooks/pre-commit, which means it executes
        # INSIDE a commit that git has already begun. `.git/index.lock` is
        # therefore ALWAYS present while this code runs, it is git's own, and
        # its size is the pending index for the very commit being gated --
        # measured at 668857 bytes for a one-file change and 668961 with a
        # second file staged.
        #
        # WHICH MAKES THE CHECK LOGICALLY DEAD IN THIS CONTEXT, not merely
        # noisy. The condition it exists to catch -- a STALE lock left by a
        # killed git -- cannot reach here: git refuses the commit with "Unable
        # to create .git/index.lock: File exists" before any hook runs. So the
        # check could only ever see the one lock that is guaranteed to be
        # innocent. A switch that moves nothing is not an open.
        #
        # It cost three false BLOCKs on 2026-09-01 before anyone read the hook
        # file, and the summary it printed -- "a stale index.lock is present.
        # Remove it" -- was instructing the maintainer to delete git's live
        # commit lock mid-commit.
        #
        # THE CHECK ITSELF IS GOOD AND IS KEPT. It is correct wherever no
        # commit is in flight, which is everywhere except here:
        #
        #     python tools\\staging\\check_sandbox_git_guard.py --lock-only
        #
        # Run it when a commit has ALREADY failed on a lock, or at session
        # start. tools/staging/test_git_guard_lock.py holds its four states.

        # 2. HOUSE STYLE -- hard, ADDED LINES ONLY. The 6,951-character backlog
        # never blocks anyone; new violations become impossible. Falsification
        # tested both directions 2026-07-31 before being wired in here.
        rc = _run_portal_check(
            "tools/staging/check_house_style.py", [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- non-ASCII in added documentation lines. "
                  "CLAUDE.md requires ASCII: use `--` and `->`. Only lines this "
                  "change introduces are checked.", file=sys.stderr)
            exit_code = 2

        # LINKS TO LIVE DATA -- hard, ADDED LINES ONLY. A cleaner followed a link a
        # test had left in %TEMP% and deleted 23,780 live files (2026-12-27).
        rc = _run_portal_check(
            "tools/staging/check_scratch_links.py",
            ["--range", args.range_spec] if args.range_spec else [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- a script would make a link (lines above). "
                  "CLAUDE.md, \"Never link to live data\".", file=sys.stderr)
            exit_code = 2

        # 2b. VERSION COHERENCE -- hard. The product version is declared by
        # `project(DotTalkpp VERSION x)` and was ALSO hand-typed in five other
        # places, one of which had already drifted ("0.6-dev" against the
        # authority's "0.6"). Nothing compared them, which is why bumping the
        # version kept being forgotten -- the forgetting was designed in.
        # AIF-120 collapsed the copies instead of policing them, so this gate
        # enforces "there are no copies" rather than "the copies agree".
        # Falsification tested 2026-08-21: a reintroduced literal and a
        # plausible C++ fallback each go red; the missing-authority arm is
        # written but was NOT observed firing.
        rc = _run_portal_check(
            "tools/staging/check_version_coherence.py", [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- the version is declared in more than one "
                  "place. Bump project(DotTalkpp VERSION x) in CMakeLists.txt "
                  "and let every other reader derive from it.", file=sys.stderr)
            exit_code = 2

        # 3. MANDATORY SET TRACKED -- hard. Found 16 portal-declared files
        # untracked, including the repository-role contract every document
        # defers to and the role guard this very gate invokes.
        rc = _run_portal_check(
            "labtalk/ai_portal/check_mandatory_tracked.py", [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- a file the portal declares mandatory is not "
                  "tracked, so a clone cannot read it. Commit it, or stop "
                  "declaring it mandatory.", file=sys.stderr)
            exit_code = 2

        # 4. SESSION LOG ROW -- WARN, never block. A commit that adds a closeout
        # is usually the right commit; refusing it would punish the sessions
        # doing the most work. Visibility at the moment of omission is the goal.
        rc = _run_portal_check(
            "tools/coordination/check_session_log_row.py", [], (0, 3))
        if rc == 3:
            print("\n  ADVISORY -- a closeout is landing with no Session Log row "
                  "in the dashboard (AIF-006). NOT blocking. Add the row, or say "
                  "in the closeout why none is owed.")

        # 5. SELF-DECLARED BYTE BUDGETS -- ADVISORY for one cycle, then hard
        # (AIF-090 R4). The Tier 1 seed declares a ceiling about itself -- the
        # NUMBER lives in that header and nowhere else, so it is not repeated
        # here; it was raised from 8,192 on 2026-09-04 and a copy in this
        # comment would already be wrong. AI_PORTAL.md cites that ceiling as
        # the project's exemplar of a
        # BOUNDED metric. Measured 2026-08-06 by a cold probe: the seed was
        # 8,990 B, over by 798, and nothing had noticed -- because the ceiling
        # was enforced by whoever happened to be watching. This is that rule
        # becoming a gate, which is the seed's own fourth bullet: a rule that
        # gains a hard-failing gate may then demote out of the entry path.
        #
        # FLIPPED TO HARD 2026-08-07 after 12 clean commits (AIF-090 R4). The
        # ceiling was the project's cited exemplar of a bounded metric and had
        # still drifted 798 B unnoticed, because it was enforced by whoever
        # happened to be watching. Now it is enforced by this.
        # 6. CITED PATHS -- ADVISORY, and scoped to this change set. A document
        # that cites a repo path it does not ship is the house's WIDOW, and
        # section 10 of the working rules says to sweep for them. That sweep had
        # no mechanism, and AIF-120 R42 measured the cost: a ruling shipped
        # asserting a fix that was not in tracked code, because `git add` on a
        # gitignored path is a SILENT no-op. The commit was clean and every gate
        # above passed -- correctly, since an ignored path never reaches the
        # staged index they inspect. Nine committed tools were unimportable on a
        # fresh clone for the same reason.
        #
        # Advisory, not blocking: a widow is usually someone forgetting to stage
        # one file, and refusing the commit that carries the rest of their work
        # is the wrong trade. Scoped to changed documents for the reason 5b
        # gives -- a check that reports the whole tree's backlog every commit
        # stops being read by the third day.
        rc = _run_portal_check(
            "tools/staging/check_cited_paths.py", [], (0, 3))
        if rc == 3:
            print("\n  ADVISORY -- a document in this change set cites a repo path "
                  "that is not tracked (see above). NOT blocking. Stage the file, "
                  "or stop citing it. An IGNORED path can never be staged at all.")

        # 6-bis. NEW COMMAND CONTRACT WITH NO WORKED EXAMPLE -- ADVISORY.
        no_ex = new_contracts_without_example(paths, args.range_spec)
        if no_ex:
            print("\n=== New command contracts with no worked example (advisory) ===")
            for p, cmd in no_ex:
                print(f"  {cmd}  ({p})")
            print("\n  ADVISORY -- add an `examples:` section to each new @dottalk.usage "
                  "block (a line a reader can type). NOT blocking. The daily Command "
                  "Contract Inventory counts the backlog tree-wide.")

        # 5c-bis. HEADER REACHABILITY -- ADVISORY, and the inverse of every other
        # check in this block. The rest ask whether a POINTER has a TARGET:
        # cited-paths finds a document citing a path it does not ship,
        # mandatory-tracked finds a declared file that is not tracked, 5d finds
        # a link with no page. This one finds a file that ships, is tracked,
        # declares `status: supported`, and that NO TRANSLATION UNIT CAN SEE.
        # It is not a widow. It is the thing no pointer reaches.
        #
        # Measured 2026-09-06: 61 of 348 headers under include/ are unreachable
        # from every .cpp in src/ and tests/ following #include TRANSITIVELY,
        # and 58 of them say `supported`. The lone `reserved` is
        # include/devref.hpp -- whose value the normalization guards already
        # print as "empty by declaration" every commit, so the vocabulary has a
        # right answer and 58 files are not using it.
        #
        # ADVISORY, NEVER HARD, for three reasons and each is a real one. The
        # backlog is 61, and a gate that fails every commit until someone
        # triages 61 files gets switched off rather than obeyed. Writing a
        # header in one commit and its .cpp in the next is legitimate practice,
        # and a hard gate teaches people to bundle unrelated work. And what
        # `status: supported` actually asserts is not written down anywhere this
        # session could find -- blocking on an unread contract is guessing.
        #
        # UNREACHABLE IS NOT WRONG, which is why it reports rather than judges:
        # include/snx/snx.hpp is in the set and its own purpose block opens
        # "Future custom compound index family", a specification written ahead
        # of its implementation. Some of the other 57 will be the same.
        #
        # It is baselined so it says what MOVED instead of repeating a count
        # nobody reads by the third day -- the same lesson 5c records. NEW means
        # a header arrived that no build can see, or the last include of one was
        # removed. FIXED means a baseline line is stale.
        #
        # Cost: it reads ~950 files, and only when the change set touches a
        # header or a source. That is under half what the R-number gate already
        # walks every commit (137 citations over 2054 files), which is the
        # measured precedent this is priced against.
        #
        # Five arms falsification-tested on a synthetic tree 2026-09-06 before
        # being wired in here: out-of-scope, no-baseline backlog, matching
        # baseline PASS, a NEW orphan, and a FIXED one. The fixture also proves
        # the transitive half -- a header reached ONLY through another header
        # counts as reachable. A first cut without that counted 78 and would
        # have named seventeen working files.
        rc = _run_portal_check(
            "tools/staging/check_header_reachability.py", [], (0, 1))
        if rc == 1:
            print("\n  ADVISORY -- the unreachable-header set moved (see above). "
                  "NOT blocking. Update the baseline when the move is intended, "
                  "or give the header a `status:` that says what it is.")

        # 5c-bis. FIELD-WRITE CALLERS -- advisory, baselined (AIF-156).
        #
        # ARMS PROVE ROUTES; A GATE PROVES THERE ARE NO OTHER ROUTES. PKPOLICY
        # proves three write paths refuse a write to a declared PRIMARY key and
        # CANNOT prove they are the only paths, because no runtime marker can
        # enumerate a call site. This walks src/ outside the engine for direct
        # calls to DbArea::replaceFieldStored / replaceFieldNull / set and
        # compares against a frozen baseline.
        #
        # FROZEN AT 28 SITES IN 19 FILES, and that number replaces an earlier
        # "roughly 86 across 21 files" which was a crude grep counting comments,
        # registry summaries and name-keyed wrapper calls. The checker took four
        # cuts and three of them UNDER-reported while looking clean -- a char
        # literal holding a quote blanked a whole file, a first-argument shape
        # test missed `a.set(i + 1, v)`, and stripping strings destroyed the one
        # piece of evidence that tells a field write from a wrapper. Its header
        # records each, because a gate that under-reports is worse than none.
        rc = _run_portal_check(
            "tools/staging/check_field_write_callers.py", [], (0, 1))
        if rc == 1:
            print("\n  ADVISORY -- the direct field-write set moved (see above). "
                  "NOT blocking. Route the new call through the funnel, or exempt "
                  "the file BY ROUTE with a reason.")

        # 5c-ter. APPEND CALLERS -- the same instrument for the RECORD COUNT.
        # OI-045, wired 2026-09-19 on the owner's go.
        #
        # ++_rec_count64 occurs exactly ONCE in this tree (src/xbase/dbf_file.cpp,
        # inside DbArea::appendBlank), so the grow primitive is already singular.
        # It takes no lock and records no allocation, and 37 sites in 17 files
        # reach it directly. Frozen there.
        #
        # UNTIL THIS LINE EXISTED THE BASELINE WAS A SNAPSHOT, NOT A RATCHET.
        # The gate was built and green on 2026-09-19 and ran nowhere, so a 38th
        # grower could have landed the next morning in silence -- the exact
        # condition it was built to prevent, which is worth naming because a
        # tool nobody runs reads as coverage.
        #
        # ITS OWN FIRST FINDING WAS ABOUT ITSELF. Keyed like the field-write
        # gate -- file, function, call text -- it reported 26 sites and called
        # it clean: identity_dbf_store.cpp calls `a.appendBlank(); RowW w{a,
        # err};` ten times in one function with byte-identical text, and all ten
        # collapsed to one key. The model survives its own key only because
        # field writes carry a field name and a value; appendBlank takes no
        # arguments. The key now carries an occurrence ordinal.
        rc = _run_portal_check(
            "tools/staging/check_append_callers.py", [], (0, 1))
        if rc == 1:
            print("\n  ADVISORY -- the append-caller set moved (see above). "
                  "NOT blocking. A new table grower belongs behind the append "
                  "gatekeeper (OI-043), or the FILE belongs in EXEMPT_FILES with "
                  "a reason -- never the line in the baseline.")

        # 5c-quinquies. MESSAGES -- the same ratchet for user-facing text.
        # Wired 2026-12-09 (PT) on the owner's go ("dogfood it into our
        # fullstack process"). The messaging lane went quiet on 2026-06-25 and
        # nothing guarded it: by 2026-12-09 the catalog store was 326 messages
        # behind the compiled registry and most new commands hard-coded their
        # text. Two ratchets, one baseline (message_literals_baseline.txt):
        # hard-coded output literals per file, and the message-store drift
        # count. ADVISORY for the same reason as the two above.
        rc = _run_portal_check(
            "tools/staging/check_message_literals.py", [], (0, 1))
        if rc == 1:
            print("\n  ADVISORY -- user-facing text moved away from the message "
                  "catalog (see above). NOT blocking. Route new output through "
                  "MessageId (src/help/helpdata_messages.*), or, for a store "
                  "drift, run MSGMGR SYNC once it exists.")

        # 5c-quater. THE x64 MEMO SLOT PREDICATE -- HARD, and hard on purpose.
        # R149 / AIF-172, wired 2026-10-20 on the owner's go.
        #
        # The two gates above are RATCHETS against a baseline: a new caller is
        # an advisory because a new caller may be legitimate. This one is not a
        # ratchet and has no baseline, because the expected set is exactly ONE
        # path. A second definition of "is this field an x64 object-id memo
        # slot" is never the right answer: the predicate decides what a field
        # READ returns, whether a consumer may treat that string as an object
        # id, and whether a field WRITE lays down eight raw bytes or text, so a
        # disagreement across those layers is silent data corruption.
        #
        # MEASURED BEFORE IT WAS WIRED: ten copies in two signatures, every body
        # identical. FOUR OF THEM THE HAND CENSUS MISSED -- the sweep looked for
        # the function NAME and two copies in cmd_pack.cpp spelled the predicate
        # inline with a bare 8. That is the argument for a shape-matcher over a
        # grep, and it is why this is wired rather than written down.
        #
        # Its own first run reported two false positives, both large switches
        # over field types (validateFieldDef, pack_field). `case 'M':` is a
        # DISPATCH, not a type test; the gate now says so and carries both
        # shapes in its selftest.
        rc = _run_portal_check(
            "tools/staging/check_memo_slot_predicate.py", [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- the x64 memo slot predicate has more than one "
                  "definition (R149). Call xbase::x64_memo_slot_kind() instead; "
                  "it answers None / ObjectId8 / RefToken16 / UnknownWidth, and "
                  "the wrappers is_x64_memo_field() and "
                  "is_undecodable_x64_memo_field() sit beside it.", file=sys.stderr)
            exit_code = 2

        # 5c-quinquies. REGISTER ROW DATES -- HARD, and the cheapest gate here.
        # R152: the host's clock is the authority for anything written into this tree.
        #
        # A row dated in the FUTURE is wrong without argument: nothing has
        # happened tomorrow. Measured 2026-10-21 over all 139 dated rows ever
        # added to the two registers, FOUR are stamped one day later than the
        # commit that introduced them -- OI-048 and R151 (caught), OI-039 and
        # R134/OI-024 (shipped in August and September, uncorrected).
        #
        # EVERY DISCREPANCY IS EXACTLY +1 DAY, which is a signature and not
        # noise: a steward environment reporting UTC writing into a tree that
        # keeps local time, during the evening hours the work happens in.
        #
        # AND THE DATA WAS ALREADY HERE. check_open_items.py has printed
        # "as of <date>" on every run for two months -- the host's own date, in
        # hand, never compared against what the rows claim. This gate is that
        # one comparison. The cheapest instrument in this file, and the four
        # rows above are what it cost to not have written it.
        rc = _run_portal_check(
            "tools/staging/check_row_dates.py", [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- a register row is dated ahead of this host's"
                  " clock. Take the date from THIS tree:"
                  " git log -1 --date=short. The host's clock is the authority"
                  " for anything written into it (R152).", file=sys.stderr)
            exit_code = 2

        # 5c-bis. SOAK EVIDENCE -- HARD, and only ever in scope when a spec's
        # in_default_suite flag flips false -> true. Promotion doctrine wants two
        # green runs on a build nobody changed anything on; until 2026-09-08
        # NOTHING CHECKED IT, and on that day it came within one edit of being
        # silently unmet -- two green runs were taken either side of a one-line
        # string change and only a deliberately taken third run made the soak
        # real. This compares the engine's own startup banners, which carry the
        # commit hash, the dirty flag and the build timestamp, so two rows that
        # differ were not the same build of the same tree whatever anyone
        # believes about the change between them. IT CANNOT PROVE A RUN
        # HAPPENED -- captures live in gitignored tmp/ -- and the check says so
        # itself rather than letting a green be read as more than it is.
        rc = _run_portal_check(
            "tools/staging/check_soak_evidence.py", [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- a spec entered the default suite without "
                  "naming two PASS runs on ONE build in "
                  "coordination/SOAK_EVIDENCE.md. Promotion makes REGRESSION CURATED SUITE "
                  "claim something on every run; the soak is what makes that "
                  "claim survive a build nobody looked at.", file=sys.stderr)
            exit_code = 2

        # 5c-ter. PUBLISHED SITE ARTIFACTS -- hard when a FACT moved, advisory
        # when only the commit stamp is behind, and LOUD when it cannot run.
        #
        # x64base.com publishes authority artifacts derived from THIS tree, and
        # the site's freshness contracts hold its pages to them. That half is
        # mechanical. The other half was VOLUNTARY until 2026-09-09, because the
        # site's checker resolves every authority against the SITE root and can
        # prove nothing about this tree -- which is how a false AUTOINCREMENT
        # claim survived two days, and how five pages came to call a SHIPPED
        # feature "still planned". Both were changes made HERE.
        #
        # THE SPLIT IS THE POINT. Comparing whole artifacts would flag drift on
        # every engine commit, because an artifact records the commit it was
        # derived at; a gate that fires on every push is one somebody turns off.
        # So facts are compared and provenance is not: FACTS DIFFER blocks,
        # a stale stamp is advisory.
        #
        # NOT CONFIGURED does not block -- a clone with no site checkout is a
        # normal state -- but it prints every run, because a silent skip and a
        # real pass look identical. CONFIGURED AND BROKEN does block: missing is
        # counted separately from wrong, the same discipline PKDURABLE's
        # validator applies to its markers.
        rc = _run_portal_check(
            "tools/staging/check_site_artifacts.py", [], (0, 1, 2))
        if rc == 2:
            print("\n  BLOCKED -- a published site artifact disagrees with this "
                  "tree, or the site tree it was told to check is unusable. The "
                  "site's own gates CANNOT see this; only this one can.",
                  file=sys.stderr)
            exit_code = 2
        elif rc == 1:
            print("\n  ADVISORY -- the site's artifacts are TRUE but were derived "
                  "at an older commit of this tree. NOT blocking; re-derive when "
                  "convenient so the stamp the public pages print matches.")

        # 5d. MANUAL LINK INTEGRITY -- hard. Every page the accepted command
        # reference links to must exist AND BE TRACKED.
        #
        # Measured 2026-09-02 from the commit output of `5c1a39f7f`: the accepted
        # command reference had NEVER been tracked. All 165 pages landed as
        # `create mode`. The reader was in the repository; the 164 pages it links
        # to were not, so nothing looked wrong from either end.
        #
        # Every Gate 4 apply since 2026-07-18 therefore wrote into files git
        # could not see, which means NO APPLY COULD BE REVIEWED AS A DIFF -- and
        # that review is this lane's only real defence. Four Gate 4 plans were
        # built that day and three were discarded on exactly that review; all
        # three reported PASS_PLAN_ONLY findings=0.
        #
        # Hard rather than advisory, unlike 5c: a link that resolves only on the
        # author's disk is broken for every other reader, and unlike a widowed
        # citation it cannot be a staging oversight -- the file is either in the
        # repository or it is not. Both arms falsification-tested against a
        # fixture before being wired in here (missing, untracked-but-linked, and
        # stray each report distinctly).
        rc = _run_portal_check(
            "tools/staging/check_manual_link_integrity.py", [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- the accepted manual links to a page that is "
                  "missing or untracked. A link to an untracked page resolves on "
                  "one machine and nowhere else; the accepted manual is a "
                  "deliverable and belongs in the repository.", file=sys.stderr)
            exit_code = 2

        # DEV QUEUE LINT -- HARD, only when coordination/DEV_QUEUE.csv is in the
        # change set. Measured 2026-12-18: PASS.DEVQUEUE failed the 07:15 run on
        # 14 lint errors that eight PRs had landed (KIND bug/perf, SITE_IMPACT
        # 'none', a NOTE whose commas spilled past the last column) because
        # nothing ran `dev_queue.py lint` before a commit. The pass found them a
        # day later; this finds them at the commit that makes them.
        if any(p.replace("\\", "/") == "coordination/DEV_QUEUE.csv" for p in paths):
            rc = _run_portal_check("tools/git/dev_queue.py", ["lint"], (0, 1))
            if rc == 1:
                print("\n  BLOCKED -- coordination/DEV_QUEUE.csv fails its lint (lines "
                      "above). Fix the rows; the queue, PASS.DEVQUEUE and the site "
                      "all read this file.", file=sys.stderr)
                exit_code = 2

        rc = _run_portal_check(
            "tools/staging/check_seed_budget.py", [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- a document is over the byte budget it declares "
                  "about itself. Adding requires REMOVING or DEMOTING, and "
                  "demoting means moving, not restating.", file=sys.stderr)
            exit_code = 2

        # 5a-ter. PROGRESS AUTHORITY AGE -- ADVISORY, and deliberately so.
        #
        # documentation-progress-v1.json is the authority for ELEVEN of the
        # site's sixteen freshness contracts, and every one of them compares a
        # PAGE to it, never it to the engine. check_site_artifacts.py reports
        # exactly this drift -- for the two authorities whose generators are
        # `.mjs` in the SITE tree, which is what its glob finds. This one's
        # generator is Python in THIS tree, so it is never asked, and the most
        # load-bearing authority is watched only by preflight step 9, which runs
        # during a flush: the one time somebody is already looking.
        #
        # Measured 2026-11-15: the authority read as_of 2026-09-25 while a newer
        # run had closed, and four measurable fields had drifted. Fifty-one days.
        #
        # ADVISORY because a stale authority is a thing to re-derive, not a
        # reason to refuse a commit -- and a gate that blocked on it would teach
        # people to stop closing runs, losing the signal AND the record. It needs
        # the site tree, so it reports NOT MEASURED rather than passing when it
        # cannot see one: an absence reported as a pass is this lane's oldest
        # defect.
        rc = _run_portal_check(
            "tools/staging/check_progress_authority_age.py", [], (0, 3))
        if rc == 3:
            print("\n  ADVISORY -- the website's progress authority predates a "
                  "closed run. NOT blocking. Re-derive it per the Phase 8 order "
                  "in the lane field notes; do not re-derive blind.",
                  file=sys.stderr)

        # 5a-bis. THE FULLSTACK TEST SUITE -- hard, and it took two months to
        # get here on purpose.
        #
        # Measured 2026-09-25: tools/fullstack_docs/tests held 26 files and 104
        # tests, was invoked by NOTHING, and SEVEN had been erroring since
        # 2026-09-13 -- in the harvest-promotion code that same run used to
        # promote the canonical harvest. The promotion was sound, verified by its
        # own ledgers and by E5 reaching 14/14. The point is that the suite
        # contributed nothing to that confidence and could not have:
        #
        #     COVERAGE IS WHAT A GATE RUNS. A test file no gate invokes measures
        #     only that somebody once cared.
        #
        # The ordering was stated when the finding was filed and is why this
        # wiring is dated 2026-11-14 and not 2026-09-25: FIX THE RED FIRST, THEN
        # WIRE IT, because wiring in a red suite gets the wiring reverted by the
        # first person it blocks. Measured 2026-11-14: 172 tests, 0 failures.
        #
        # Hard rather than advisory because the suite is green and a green suite
        # going red is exactly the signal a gate is for. The override follows
        # X64BASE_ALLOW_MASS's precedent -- narrow, scoped to one invocation,
        # announced on stdout -- so nobody reaches for --no-verify and takes the
        # hard-block, house-style and mandatory-tracked checks down with it.
        rc = _run_portal_check(
            "tools/fullstack_docs/run_fullstack_tests.py", [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- the fullstack_docs test suite is present and "
                  "red. Detail is above on stderr. Fix the tests; if one commit "
                  "must land first, acknowledge once with "
                  "X64BASE_ALLOW_TESTFAIL=1 and fix them in the same run.",
                  file=sys.stderr)
            exit_code = 2

        # 5b. OPEN ITEMS -- ADVISORY, and deliberately never anything else.
        # coordination/OPEN_ITEMS.md is the rung below a lane: work too small
        # for an AIF claim and too real to lose in chat. Every row is deferred
        # BY CHOICE, so blocking on one would teach the operator to delete the
        # row instead of doing the work -- losing the item AND reporting clean,
        # which is worse than never having written it down.
        #
        # It speaks only when a row's own NEXT LOOK date has passed. A count
        # that prints every commit stops being read by the third day; a date
        # makes the reminder periodic, and the row is silent until the day you
        # yourself asked to hear about it.
        rc = _run_portal_check(
            "tools/coordination/check_open_items.py", [], (0, 3))
        if rc == 3:
            print("\n  ADVISORY -- open item(s) past their NEXT LOOK date "
                  "(coordination/OPEN_ITEMS.md). NOT blocking. Do it, or move "
                  "the date -- moving it is legitimate, leaving it stale is not.")

        # 6. NEW INTAKE ROWS CITE A CLAIMED AIF -- ADVISORY for one cycle, then
        # hard (AIF-092). The anti-collision loop had an allocator with no teeth
        # and a detector that only fires AFTER two lanes have collided: nothing
        # forced a lane through `claim-aif`, so a number chosen by eye satisfied
        # the duplicate check right up until someone else chose the same one.
        # Measured 2026-08-07: 25 claim files against 89 intake rows.
        #
        # ADDED ROWS ONLY, for the same reason `check_house_style.py` checks
        # added lines: 65 rows predate coordination, and a gate that fails on
        # those would be switched off within a day.
        # FLIPPED TO HARD 2026-08-07. The advisory cycle was short (2 commits)
        # but it surfaced the defect that mattered: a MODIFIED legacy row shows
        # in the diff as an added line, so trusting the marker would have
        # blocked routine maintenance on any of the 65 pre-coordination rows.
        # The check now compares against the pre-image and fires only on a
        # number NEW to the queue. Verified both directions before arming.
        # 6a. R-NUMBER COLLISIONS -- hard on a real collision, advisory on the
        # backlog. Added 2026-08-24 after a NEAR-MISS, not after a failure: a
        # ruling was about to be stamped R7 on the assumption that each AIF lane
        # carried its own R1..Rn series. It does not -- the R-space is one flat
        # global sequence and R7 has been taken since 2026-08-06 (the owner
        # ruling on AIF-090). Nothing detected it. The number was checked only
        # because someone happened to grep before typing.
        #
        # The AIF pair took two goes to get teeth (an optional allocator, then
        # a detector that only fired after a collision, then check_aif_claimed
        # closing it from the front). The R pair is built with both halves from
        # the start because that lesson is already paid for.
        #
        # THE BACKLOG IS ADVISORY AND WILL STAY THAT WAY. Roughly a hundred
        # numbers are cited with no register row and predate the register by
        # years. Blocking on those would be red every commit, and a permanently
        # red gate is a switched-off gate.
        rc = _run_portal_check(
            "tools/coordination/r_collision_gate.py", [], (0, 2, 3))
        if rc == 2:
            print("\n  BLOCKED -- R-number collision: either a duplicate row in "
                  "the register, or a newly declared number the tree already "
                  "cites. Run tools/coordination/next_r.py and take max+1; "
                  "grep is not an allocator.", file=sys.stderr)
            exit_code = 2
        elif rc == 3:
            print("\n  ADVISORY -- R-numbers cited with no register row. NOT "
                  "blocking. Back-fill what they meant when you next touch one; "
                  "they are reserved either way.")

        rc = _run_portal_check(
            "tools/coordination/check_aif_claimed.py", [], (0, 2))
        if rc == 2:
            print("\n  BLOCKED -- a new intake row names an AIF number with no "
                  "claim file. Claim it atomically; grep is not an allocator. "
                  "Editing an existing row is not affected.", file=sys.stderr)
            exit_code = 2

        # 6b. AI ORTHOGONALITY -- hard (owner ruling 2026-12-03). AI is optional
        # and orthogonal: xAIbase (the AI context layer) is plain text and
        # scripts in git, and human-only development must keep working if every
        # AI tool disappears. The checker enforces both directions: product
        # code, CMake and the build entry scripts carry no xAIbase path in CODE
        # (comments are stripped), and the human workflows -- build, AIFgen,
        # this gate -- never invoke an AI tool, endpoint or provider key. It
        # also holds the one CMake line that keeps src/AIPortal's .cpp drafts
        # out of dottalkpp. Measured clean when wired: 0 new forward, 0
        # reverse; the 18 MAINT AI display lines are allowlisted with a reason
        # in tools/staging/ai_orthogonality_allowlist.txt. Falsified on the
        # real index before arming: an empty allowlist, a removed exclusion and
        # a planted AI-tool call in build.ps1 each went red. Exit 3 is a stale
        # allowlist line (FIXED), advisory.
        rc = _run_portal_check(
            "tools/staging/check_ai_orthogonality.py", [], (0, 2, 3))
        if rc == 2:
            print("\n  BLOCKED -- AI must stay optional and orthogonal. Product "
                  "code or the build now references the AI layer, or a human "
                  "workflow needs an AI tool. Detail is above. Doctrine: "
                  "docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md, 'The four layers'.",
                  file=sys.stderr)
            exit_code = 2
        elif rc == 3:
            print("\n  ADVISORY -- an ai-orthogonality allowlist line matches "
                  "nothing any more. NOT blocking. Delete it so the list "
                  "keeps describing the tree.")

        # 7. PUBLICATION RECEIPT IS FRESH -- hard, but ONLY when the receipt is
        # itself being committed (AIF-092 O-3).
        #
        # WHY NOT EVERY COMMIT. MANIFEST.txt reports 828 allow-listed files, and
        # that figure moves whenever any one of them is added or removed. A gate
        # comparing it on every commit would be red most days, and a permanently
        # red gate is switched off -- the same trap that made the seed-budget
        # ceiling drift and that this session hit twice more (the receipt's own
        # provenance line, and the legacy-intake-row false positive).
        #
        # The receipt is a PROMOTION-time artifact. Between promotions it is
        # EXPECTED to trail the tree; that lag is information, not drift. So the
        # only question worth blocking on is the narrow one: if you are
        # committing the receipt, is it freshly derived rather than stale or
        # hand-edited? Regenerating at promotion time is a separate step (O-4).
        if any(p.replace("\\", "/") == "MANIFEST.txt" for p in paths):
            rc = _run_portal_check(
                "tools/staging/generate_public_manifest.py",
                ["--check"],
                (0, 2),
            )
            if rc == 2:
                print("\n  BLOCKED -- MANIFEST.txt is staged but does not match "
                      "the tree it describes. It is GENERATED: run "
                      "`python tools/staging/generate_public_manifest.py --write`, "
                      "do not hand-edit it.", file=sys.stderr)
                exit_code = 2

    if exit_code == 0:
        print("\nprepush-gate: PASS -- change set is source/docs/config only "
              "(or acknowledged), no embedded BOM, no AIF-number collision.")
    else:
        print(f"\nprepush-gate: FAIL (exit {exit_code}).", file=sys.stderr)
    return exit_code


def cli() -> int:
    """CLI boundary: a checker crash is a gate failure, never a traceback PASS."""
    try:
        return main()
    except PortalCheckExecutionError as exc:
        print(
            "\n  BLOCKED -- a configured portal check did not complete: "
            f"{exc.rel}\n  {exc.detail}",
            file=sys.stderr,
        )
        print("\nprepush-gate: FAIL (exit 2).", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(cli())
