#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: selfdoc
# layer: registry
# owns: the one definition of which files the source-contract scanners read, and the banner reader for every comment leader
# project: project.x64base.runtime
# lane: AIF-181
# owner: member.derald
# status: candidate
# entry: imported, never run (python tools/selfdoc/contract_surface.py prints the definition)
# invoked_by: tools/fullstack_docs/source_census.py, tools/selfdoc/audit_contracts.py, tools/fullstack_docs/stack_audit_v1.py, tools/fullstack_docs/entity_stages.py, tools/comments/reharvest_source_comment_catalog.py
"""The tracked contract surface: which files the contract scanners read.

WHY ONE MODULE (AIF-181, 2026-12-05)
  Five scanners each carried their own copy of the source roots and
  extensions, and two comments said "keep identical to" the others. They had
  already drifted once (2026-07-26: the census read {src, include} by git while
  the harvester walked {src, include, bindings}, and stack_audit reported
  eleven phantom rows that were nothing but the two tools answering different
  questions). A rule written in a comment is not enforced; an import is.

WHAT THIS SLICE CHANGES: NOTHING MEASURABLE
  Every constant below reproduces what its consumer used before, measured
  2026-12-05 on the Windows host. The one place the old copies differed in
  their extension sets (.cc/.cxx/.hxx/.c/.inl/.ipp) is empty: there are zero
  tracked files with those extensions under src, include, bindings or gui, so
  one shared extension set changes no count.

KNOWN DIVERGENCE, KEPT ON PURPOSE UNTIL SLICE 3
  audit_contracts.py (and through it the weekly co-change audit) reads gui/;
  the census, the stack audit, entity stages and the COMMENTS harvester do not.
  gui/ holds 86 tracked code files and 34 carry a banner, so unifying is a
  visible coverage change and gets its own measured before/after.

TWO SURFACES, DELIBERATELY SEPARATE
  CPP_SOURCE_* is the HARVESTED C++ source set: the COMMENTS catalog, the
  census and the help pipeline are built from it. Scripts must never leak into
  it, or the comment catalog would start harvesting PowerShell.
  SCRIPT_SURFACE_* is the CONTRACT-BANNER surface for scripts and build files.
  Slice 3 (2026-12-06) consumes it, report-only: audit_contracts.py --scripts,
  source_census.py --emit-sysscript and the weekly audit's Scripts section.
  None of them changes an exit code.

THE BANNER GRAMMAR FOR NON-C++ FILES
  docs/maintenance/lanes/full_stack_documentation/SOURCE_CONTRACT_VOCABULARY_CONTRACT_V1.md,
  section "The @dottalk.file v1 banner in scripts and build files".
"""

from __future__ import annotations

import re

# --- The harvested C++ source set -------------------------------------------

# Settled 2026-07-26 (member.derald): git ls-files over these roots.
CPP_SOURCE_ROOTS = ("src", "include", "bindings")

# audit_contracts.py has read gui/ as well since 2026-08-22. See KNOWN
# DIVERGENCE above; do not "fix" this by editing one side.
CPP_AUDIT_ROOTS = ("src", "include", "gui", "bindings")

CPP_SOURCE_EXTS = (".cpp", ".hpp", ".h", ".cc", ".cxx", ".hxx", ".c", ".inl", ".ipp")


def is_cpp_source(rel: str, roots=CPP_SOURCE_ROOTS) -> bool:
    """True when a repository-relative path is in the C++ source set."""
    rel = rel.replace("\\", "/")
    return rel.split("/", 1)[0] in roots and rel.lower().endswith(CPP_SOURCE_EXTS)


# --- The script and build-file surface (consumed from slice 3, report-only) ---

SCRIPT_SURFACE_EXTS = (
    ".py", ".ps1", ".psm1", ".psd1", ".sh", ".cmd", ".bat", ".cs", ".mjs", ".def",
)
SCRIPT_SURFACE_NAMES = ("CMakeLists.txt",)

# Declared out of scope rather than bannered. Each entry names why.
SCRIPT_SURFACE_EXCLUDED_PREFIXES = (
    "tmp/",                            # scratch, never product
    "tools/messaging/",                # 863 one-shot savepoint appenders, historical
    "tools/locale/",                   # 85 locale phase scripts, every one named *phase*
                                       # (AIF-181 plan, ruled out of scope 2026-12-05)
    "tools/odbc_inspect/reports/",     # dated evidence, not source
    "docs/messaging/",                 # frozen run records with no producer (3a8c0febe)
    "labtalk/proofs/runs/",            # dated proof-run evidence, not source
    "build/",                          # build trees; NOT a bare "build", which
    "build-",                          # would also exclude build.ps1 at the root
    "vcpkg_installed/",
    ".venv",
)


def is_script_surface(rel: str) -> bool:
    """True when a repository-relative path is on the script contract surface."""
    rel = rel.replace("\\", "/")
    if rel.startswith(SCRIPT_SURFACE_EXCLUDED_PREFIXES):
        return False
    base = rel.rsplit("/", 1)[-1]
    return base in SCRIPT_SURFACE_NAMES or base.lower().endswith(SCRIPT_SURFACE_EXTS)


# --- Reading a banner under any comment leader -------------------------------

BANNER_FIELDS = (
    "subsystem", "layer", "owns", "project", "lane", "owner", "status",
    "entry", "invoked_by",
)

# The marker must OPEN the comment, not merely appear in prose (the trap
# tools/staging/check_untracked_contracts.py records). Leaders: // # ; <#
# /* * REM ::  -- C/C++/C#, Python/PowerShell/shell/CMake, .def, PowerShell
# block comments, C block comments, and cmd.exe.
_LEADER = r"(?://+|#+|;+|<#|/\*+|\*+|REM\b|::)"
BANNER_LINE = re.compile(r"^\s*" + _LEADER + r"?\s*@dottalk\.file\s+v1\b", re.IGNORECASE)
_FIELD_LINE = re.compile(
    r"^\s*" + _LEADER + r"?\s*(" + "|".join(BANNER_FIELDS) + r")\s*:\s*(.*?)\s*$",
    re.IGNORECASE,
)
# A wrapped value: the leader, then two or more spaces, then text. Measured
# 2026-12-06: six banners wrap `owns:` this way, and a reader that stopped at the
# first non-field line reported their owner and status as empty.
_CONT_LINE = re.compile(r"^\s*" + _LEADER + r"\s{2,}(\S.*?)\s*$", re.IGNORECASE)
HEAD_LINES = 40


def banner_fields(text: str):
    """The declared fields of the first banner, or None when there is none.

    Reads only the head of the file. Fields are taken from the lines after
    the marker line and stop at the first line that is neither a field nor
    an indented continuation of the field above it.
    """
    lines = text.splitlines()[:HEAD_LINES]
    start = next((i for i, ln in enumerate(lines) if BANNER_LINE.match(ln)), None)
    if start is None:
        return None
    out = {}
    last = None
    for ln in lines[start + 1:]:
        m = _FIELD_LINE.match(ln)
        if m:
            last = m.group(1).lower()
            out[last] = m.group(2)
            continue
        c = _CONT_LINE.match(ln) if last else None
        if not c:
            break
        out[last] = (out[last] + " " + c.group(1)).strip()
    return out


def has_banner(text: str) -> bool:
    return banner_fields(text) is not None


# --- Script coverage (slice 3: report-only consumers) ------------------------

# The documented layer list for scripts (vocabulary contract, AIF-181). A value
# outside it is ADVISORY, never a failure: the tree already uses ~25 values.
SCRIPT_LAYERS = ("gate", "hook", "launcher", "harness", "generator", "tool",
                 "test", "registry", "build")
SCRIPT_REQUIRED_FIELDS = ("owner", "status")

# Folders reported one level deeper, so tools/ and labtalk/ are not one row.
_GROUP_DEEP = ("tools", "labtalk", "bindings", "gui", "docs")


def script_group(rel: str) -> str:
    """The reporting group of a script: tools/reports, bindings/odbc, (root)."""
    parts = rel.replace("\\", "/").split("/")
    if len(parts) == 1:
        return "(root)"
    if parts[0] in _GROUP_DEEP and len(parts) > 2:
        return parts[0] + "/" + parts[1]
    return parts[0]


def script_files(root) -> list:
    """Tracked files on the script surface, by git (never a disk walk)."""
    import subprocess
    out = subprocess.run(["git", "-C", str(root), "ls-files", "-z"],
                         capture_output=True, check=True).stdout
    rels = (r.decode("utf-8", "surrogateescape") for r in out.split(b"\0") if r)
    return sorted(r for r in rels if is_script_surface(r))


def script_record(rel: str, text: str) -> dict:
    """One script's banner state. Pure: the caller reads the text."""
    fields = banner_fields(text)
    rec = {"path": rel, "group": script_group(rel), "has_banner": fields is not None,
           "fields": fields or {}, "empty_required": [], "layer_unlisted": False}
    if fields is not None:
        rec["empty_required"] = [k for k in SCRIPT_REQUIRED_FIELDS if not fields.get(k)]
        layer = (fields.get("layer") or "").strip().lower()
        rec["layer_unlisted"] = bool(layer) and layer not in SCRIPT_LAYERS
    return rec


def read_head(path, limit: int = 8192) -> str:
    """The head of a file as text; banners live in the first HEAD_LINES lines."""
    with open(path, "rb") as f:
        raw = f.read(limit)
    return raw.decode("utf-8-sig", errors="replace")


def script_records(root) -> list:
    """script_record for every tracked script under root."""
    import os
    recs = []
    for rel in script_files(root):
        full = os.path.join(str(root), rel)
        try:
            text = read_head(full)
        except OSError:
            continue               # tracked but missing on disk: not ours to judge
        recs.append(script_record(rel, text))
    return recs


if __name__ == "__main__":
    print("CPP_SOURCE_ROOTS  ", CPP_SOURCE_ROOTS)
    print("CPP_AUDIT_ROOTS   ", CPP_AUDIT_ROOTS)
    print("CPP_SOURCE_EXTS   ", CPP_SOURCE_EXTS)
    print("SCRIPT_SURFACE_EXTS", SCRIPT_SURFACE_EXTS)
    print("SCRIPT_SURFACE_NAMES", SCRIPT_SURFACE_NAMES)
    print("SCRIPT_SURFACE_EXCLUDED_PREFIXES", SCRIPT_SURFACE_EXCLUDED_PREFIXES)
