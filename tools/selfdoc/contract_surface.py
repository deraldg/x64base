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
  It is declared here and consumed from slice 3 on; nothing reads it yet.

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


# --- The script and build-file surface (declared; consumed from slice 3) ---

SCRIPT_SURFACE_EXTS = (
    ".py", ".ps1", ".psm1", ".psd1", ".sh", ".cmd", ".bat", ".cs", ".mjs", ".def",
)
SCRIPT_SURFACE_NAMES = ("CMakeLists.txt",)

# Declared out of scope rather than bannered. Each entry names why.
SCRIPT_SURFACE_EXCLUDED_PREFIXES = (
    "tmp/",                            # scratch, never product
    "tools/messaging/",                # 863 one-shot savepoint appenders, historical
    "tools/odbc_inspect/reports/",     # dated evidence, not source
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
HEAD_LINES = 40


def banner_fields(text: str):
    """The declared fields of the first banner, or None when there is none.

    Reads only the head of the file. Fields are taken from the lines after
    the marker line and stop at the first line that is not a field.
    """
    lines = text.splitlines()[:HEAD_LINES]
    start = next((i for i, ln in enumerate(lines) if BANNER_LINE.match(ln)), None)
    if start is None:
        return None
    out = {}
    for ln in lines[start + 1:]:
        m = _FIELD_LINE.match(ln)
        if not m:
            break
        out[m.group(1).lower()] = m.group(2)
    return out


def has_banner(text: str) -> bool:
    return banner_fields(text) is not None


if __name__ == "__main__":
    print("CPP_SOURCE_ROOTS  ", CPP_SOURCE_ROOTS)
    print("CPP_AUDIT_ROOTS   ", CPP_AUDIT_ROOTS)
    print("CPP_SOURCE_EXTS   ", CPP_SOURCE_EXTS)
    print("SCRIPT_SURFACE_EXTS", SCRIPT_SURFACE_EXTS)
    print("SCRIPT_SURFACE_NAMES", SCRIPT_SURFACE_NAMES)
    print("SCRIPT_SURFACE_EXCLUDED_PREFIXES", SCRIPT_SURFACE_EXCLUDED_PREFIXES)
