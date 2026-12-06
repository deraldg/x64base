#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: staging
# layer: gate
# owns: the rule that AI is optional and orthogonal: no AI call on a build, run or gate path
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/staging/check_ai_orthogonality.py
# invoked_by: gate
"""check_ai_orthogonality.py -- gate: AI is optional and orthogonal.

THE RULE (owner, 2026-12-03; doctrine in docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md,
section "The four layers"). The tree has four layers: the x64base engine, the
DotTalk++ command surface and test bed, LabTalk tooling and process, and xAIbase,
the AI context layer. xAIbase is plain text and scripts in git. Human-only
development must keep working if every AI tool disappears tomorrow. Two
directions make that true, and this gate checks both:

  FORWARD  -- product code and the build do not depend on xAIbase. No CMake
              file, product source, packaging script or build entry script may
              reference an xAIbase path in CODE. Comments and docstrings are
              stripped first: citing a ruling in a comment is documentation,
              not a dependency.
  REVERSE  -- human workflows do not need an AI tool. The build scripts, the
              lane allocator, the pre-push gate and its role guard, and every
              CMake file may not invoke an AI CLI, call a hosted AI endpoint,
              or read an AI provider API key.
  STRUCTURE -- src/AIPortal/ (the AI session collection point) sits inside the
              product source tree and holds .cpp drafts with native names. Only
              one CMake line keeps them out of the dottalkpp glob. While any
              compilable file lives there, that exclusion must exist.

WHAT IS xAIbase HERE. AI-only material: the agent front doors (CLAUDE.md,
AGENTS.md, AI_README.md, AI_PORTAL.md), .claude/, labtalk/ai_portal/,
docs/ai-friendly/, docs/agents/, tools/ai_plugins/, tools/memory/,
src/AIPortal/, the AI-portal registries (labtalk/registries/ai_*, portal_*,
agent_assignment_*, aif136_*), and the Copilot agent files under .github/.
Lane claims (coordination/aif), run and proof records, and tools/coordination
are LabTalk process, NOT xAIbase: people use them too (AIFgen.ps1 defaults to
member.derald). The AI_ROOTS table below is the single authority for the line;
the doc points here rather than repeating it.

OPTIONAL AI FEATURES ARE ALLOWED. BBS CHAT talks to a local Ollama and reports
an error when it is not running. That is an optional product feature, not a
dependency, and product source is deliberately outside the REVERSE scan.

WHAT IS READ. The git INDEX by default -- the bytes about to be committed, the
same population the pre-push gate inspects. --worktree reads the working tree
instead, for an audit of uncommitted state.

KNOWN EXCEPTIONS. tools/staging/ai_orthogonality_allowlist.txt holds the forward
references that existed when this gate was written, each with a reason. A line
there is "known and accepted", keyed by (file, xAIbase root), so a NEW root
named from an allowlisted file still blocks. An allowlist line that no longer
matches anything is reported as FIXED (advisory) so the list cannot only grow.

Usage (PowerShell 7, from D:\\code\\ccode):

    $py12 = "D:\\code\\ccode\\.venv312\\Scripts\\python.exe"
    & $py12 tools\\staging\\check_ai_orthogonality.py            # gate mode
    & $py12 tools\\staging\\check_ai_orthogonality.py --list     # every hit, allowlisted too
    & $py12 tools\\staging\\check_ai_orthogonality.py --worktree # audit the working tree

Exit codes: 0 clean, 1 repo root not found or git failed, 2 violations
(blocking), 3 advisory only (stale allowlist lines).
"""

from __future__ import annotations

import argparse
import io
import re
import subprocess
import sys
import tokenize
from pathlib import Path

# ---------------------------------------------------------------------------
# The line between xAIbase and everything else. (key, pattern). Patterns are
# case-insensitive and accept either path separator (a doubled backslash too), because the MAINT AI
# backlog spells docs/AI-Friendly and Windows scripts spell backslashes.
# ---------------------------------------------------------------------------
SEP = r"(?:/|\\{1,2})"  # C/C++ literals double the backslash
AI_ROOTS: list[tuple[str, str]] = [
    ("front-door", r"(?<![\w/\\.-])(?:CLAUDE|AGENTS|AI_README|AI_PORTAL)\.md\b"),
    (".claude/", r"(?<![\w.-])\.claude" + SEP),
    ("labtalk/ai_portal/", r"labtalk" + SEP + r"ai_portal\b"),
    ("labtalk/registries/<ai>", r"labtalk" + SEP + r"registries" + SEP
     + r"(?:ai_|portal_|agent_assignment|aif136_)"),
    ("docs/ai-friendly/", r"docs" + SEP + r"ai[-_]friendly\b"),
    ("docs/agents/", r"docs" + SEP + r"agents\b"),
    ("tools/ai_plugins/", r"tools" + SEP + r"ai_plugins\b"),
    ("tools/memory/", r"tools" + SEP + r"memory" + SEP),
    ("src/AIPortal/", r"src" + SEP + r"AIPortal\b"),
    (".github/copilot", r"copilot-(?:instructions|setup-steps)"),
]
AI_ROOT_RE = [(k, re.compile(p, re.IGNORECASE)) for k, p in AI_ROOTS]

# Invoking an AI tool, calling a hosted model, or reading a provider key.
# A bare product name is NOT matched ("claude" appears in member keys and
# paths); an invocation needs a verb or a flag after the executable.
AI_TOOL_RE = re.compile(
    r"(?<![\w.-])(?:claude|codex|ollama|aider|gemini|copilot)(?:\.exe)?\s+"
    r"(?:-|exec\b|run\b|chat\b|serve\b|pull\b|ask\b)"
    r"|api\.anthropic\.com|api\.openai\.com|generativelanguage\.googleapis\.com"
    r"|api\.x\.ai|api\.mistral\.ai|127\.0\.0\.1:11434|localhost:11434"
    r"|\b(?:ANTHROPIC|OPENAI|XAI|GEMINI|GOOGLE_AI|MISTRAL)_API_KEY\b",
    re.IGNORECASE,
)

ALLOWLIST = "tools/staging/ai_orthogonality_allowlist.txt"

CPP_EXT = (".c", ".cc", ".cpp", ".cxx", ".h", ".hpp", ".hh", ".hxx", ".ipp", ".inl")
HASH_EXT = (".cmake", ".ps1", ".psm1", ".sh", ".bash")
PRODUCT_DIRS = ("src/", "include/", "bindings/", "gui/")
PRODUCT_EXT = CPP_EXT + HASH_EXT + (".py",)
EXCLUDED_DIRS = ("src/AIPortal/",)  # xAIbase itself; the STRUCTURE check covers it

# Build entry points (product side, FORWARD) and human workflows (REVERSE).
# Missing or untracked names are skipped: a clone may not carry all of them.
BUILD_ENTRY = (
    "build.ps1", "rebuild.ps1", "rebuild_ccode.ps1", "build_pydottalk.ps1",
    "wsl_build_dottalkpp.sh", "wslbuild.sh",
)
HUMAN_WORKFLOWS = BUILD_ENTRY + (
    "AIFgen.ps1", "run_tests.ps1", "run_all_tests.ps1", "Test-All.ps1",
    "tools/staging/prepush_gate.py", "tools/staging/repository_role_guard.py",
    "tools/coordination/session_coordinator.py",
)

AIPORTAL_DIR = "src/AIPortal/"
AIPORTAL_EXCLUSION = '"${CMAKE_CURRENT_SOURCE_DIR}/AIPortal"'
SRC_CMAKE = "src/CMakeLists.txt"


def is_cmake(path: str) -> bool:
    return path.endswith("CMakeLists.txt") or path.endswith(".cmake") \
        or path == "CMakePresets.json"


def product_paths(tracked: list[str]) -> list[str]:
    """Files whose CODE must not reference xAIbase."""
    out = set()
    for p in tracked:
        if p.startswith(EXCLUDED_DIRS):
            continue
        if is_cmake(p):
            out.add(p)
        elif p.startswith(PRODUCT_DIRS) and p.endswith(PRODUCT_EXT):
            out.add(p)
        elif p.startswith("tools/packaging/"):
            out.add(p)
        elif p in BUILD_ENTRY:
            out.add(p)
    return sorted(out)


def workflow_paths(tracked: list[str]) -> list[str]:
    """Files that must run with no AI tool present."""
    have = set(tracked)
    out = {p for p in HUMAN_WORKFLOWS if p in have}
    out.update(p for p in tracked if is_cmake(p) and not p.startswith(EXCLUDED_DIRS))
    return sorted(out)


# ---------------------------------------------------------------------------
# Comment stripping. Each stripper returns text with the SAME line count, so a
# reported line number is the line in the file.
# ---------------------------------------------------------------------------
def strip_c_comments(text: str) -> str:
    out: list[str] = []
    i, n = 0, len(text)
    while i < n:
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
            continue
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            end = n if j < 0 else j + 2
            out.append("\n" * text.count("\n", i, end))
            i = end
            continue
        c = text[i]
        if c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                if text[j] == "\\":
                    j += 1
                j += 1
            out.append(text[i:j + 1])
            i = j + 1
            continue
        out.append(c)
        i += 1
    return "".join(out)


def _strip_hash_line(line: str) -> str:
    quote = ""
    for k, ch in enumerate(line):
        if quote:
            if ch == quote:
                quote = ""
        elif ch in "\"'":
            quote = ch
        elif ch == "#" and (k == 0 or line[k - 1].isspace()):
            return line[:k]
    return line


def strip_hash_comments(text: str, path: str = "") -> str:
    """# comments for PowerShell, shell and CMake, plus their block forms."""
    low = path.lower()
    if low.endswith((".ps1", ".psm1")):
        text = re.sub(r"<#.*?#>", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    if is_cmake(path) and not path.endswith(".json"):
        text = re.sub(r"#\[(=*)\[.*?\]\1\]", lambda m: "\n" * m.group(0).count("\n"),
                      text, flags=re.S)
    if path.endswith(".json"):
        return text
    return "\n".join(_strip_hash_line(l) for l in text.split("\n"))


def strip_python_comments(text: str) -> str:
    """Drop # comments and docstrings; keep every other string literal."""
    lines = text.split("\n")
    try:
        toks = list(tokenize.generate_tokens(io.StringIO(text).readline))
    except (tokenize.TokenError, IndentationError, SyntaxError):
        return strip_hash_comments(text)
    blank: list[tuple[tuple[int, int], tuple[int, int]]] = []
    prev = tokenize.NEWLINE
    for tok in toks:
        if tok.type == tokenize.COMMENT:
            blank.append((tok.start, tok.end))
        elif tok.type == tokenize.STRING and prev in (
                tokenize.NEWLINE, tokenize.NL, tokenize.INDENT, tokenize.DEDENT,
                tokenize.ENCODING):
            blank.append((tok.start, tok.end))
        if tok.type not in (tokenize.COMMENT, tokenize.NL):
            prev = tok.type
    for (sr, sc), (er, ec) in reversed(blank):
        if sr == er:
            ln = lines[sr - 1]
            lines[sr - 1] = ln[:sc] + " " * (ec - sc) + ln[ec:]
        else:
            lines[sr - 1] = lines[sr - 1][:sc]
            for r in range(sr, er - 1):
                lines[r] = ""
            lines[er - 1] = " " * ec + lines[er - 1][ec:]
    return "\n".join(lines)


def code_only(path: str, text: str) -> str:
    if path.endswith(CPP_EXT):
        return strip_c_comments(text)
    if path.endswith(".py"):
        return strip_python_comments(text)
    return strip_hash_comments(text, path)


# ---------------------------------------------------------------------------
# Scanning. Pure functions over {path: text}, so tests need no git.
# ---------------------------------------------------------------------------
def forward_hits(files: dict[str, str], paths: list[str]) -> list[tuple[str, int, str, str]]:
    hits = []
    for p in paths:
        text = files.get(p)
        if text is None:
            continue
        for no, line in enumerate(code_only(p, text).split("\n"), 1):
            for key, rx in AI_ROOT_RE:
                if rx.search(line):
                    hits.append((p, no, key, line.strip()))
    return hits


def reverse_hits(files: dict[str, str], paths: list[str]) -> list[tuple[str, int, str]]:
    hits = []
    for p in paths:
        text = files.get(p)
        if text is None:
            continue
        for no, line in enumerate(code_only(p, text).split("\n"), 1):
            if AI_TOOL_RE.search(line):
                hits.append((p, no, line.strip()))
    return hits


def structure_problem(files: dict[str, str], tracked: list[str]) -> str | None:
    compilable = [p for p in tracked
                  if p.startswith(AIPORTAL_DIR) and p.endswith((".c", ".cc", ".cpp", ".cxx"))]
    if not compilable:
        return None
    cm = files.get(SRC_CMAKE)
    if cm is not None and AIPORTAL_EXCLUSION in strip_hash_comments(cm, SRC_CMAKE):
        return None
    return (f"{len(compilable)} compilable file(s) under {AIPORTAL_DIR} (first: "
            f"{compilable[0]}) and {SRC_CMAKE} no longer excludes "
            f"{AIPORTAL_EXCLUSION}; the AI drafts would compile into dottalkpp")


def parse_allowlist(text: str) -> set[tuple[str, str]]:
    allowed = set()
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = [x.strip() for x in line.split("::")]
        if len(parts) >= 2 and parts[0] and parts[1]:
            allowed.add((parts[0], parts[1]))
    return allowed


def evaluate(files: dict[str, str], tracked: list[str], allow: set[tuple[str, str]],
             out=sys.stdout, err=sys.stderr, list_all: bool = False) -> int:
    fwd = forward_hits(files, product_paths(tracked))
    rev = reverse_hits(files, workflow_paths(tracked))
    struct = structure_problem(files, tracked)

    blocking = [h for h in fwd if (h[0], h[2]) not in allow]
    used = {(h[0], h[2]) for h in fwd}
    stale = sorted(allow - used)

    if list_all:
        for p, no, key, line in fwd:
            tag = "allowlisted" if (p, key) in allow else "VIOLATION"
            print(f"  forward {tag}: {p}:{no} [{key}] {line[:120]}", file=out)

    for p, no, key, line in blocking:
        print(f"  FORWARD: {p}:{no} references xAIbase [{key}] in code: {line[:120]}",
              file=err)
    for p, no, line in rev:
        print(f"  REVERSE: {p}:{no} needs an AI tool, endpoint or key: {line[:120]}",
              file=err)
    if struct:
        print(f"  STRUCTURE: {struct}", file=err)
    for p, key in stale:
        print(f"  FIXED (advisory): allowlist line '{p} :: {key}' matches nothing; "
              f"remove it from {ALLOWLIST}", file=out)

    n_allowed = len(fwd) - len(blocking)
    summary = (f"ai-orthogonality: {len(product_paths(tracked))} product file(s), "
               f"{len(workflow_paths(tracked))} workflow file(s); "
               f"forward {len(blocking)} new / {n_allowed} allowlisted, "
               f"reverse {len(rev)}, structure {'FAIL' if struct else 'ok'}")
    if blocking or rev or struct:
        print(summary, file=out)
        print("ai-orthogonality: FAIL -- AI must stay optional and orthogonal "
              "(docs/ai-friendly/AI_ROLES_TAXONOMY_V1.md)", file=err)
        return 2
    print(summary, file=out)
    if stale:
        print("ai-orthogonality: PASS with advisory (stale allowlist lines)", file=out)
        return 3
    print("ai-orthogonality: PASS", file=out)
    return 0


# ---------------------------------------------------------------------------
# Git boundary.
# ---------------------------------------------------------------------------
def _git(root: Path, args: list[str], data: bytes | None = None) -> bytes:
    return subprocess.run(["git", "-C", str(root)] + args, input=data,
                          capture_output=True, check=True).stdout


def load_index(root: Path, wanted: set[str]) -> tuple[list[str], dict[str, str]]:
    """Tracked paths, and the INDEX blob text for the paths we will read."""
    staged = _git(root, ["ls-files", "-s", "-z"]).split(b"\0")
    tracked: list[str] = []
    shas: dict[str, str] = {}
    for rec in staged:
        if not rec:
            continue
        meta, _, path_b = rec.partition(b"\t")
        path = path_b.decode("utf-8", "replace")
        tracked.append(path)
        parts = meta.split()
        if len(parts) >= 3 and parts[2] == b"0":
            shas[path] = parts[1].decode()
    return tracked, _read_blobs(root, {p: shas[p] for p in wanted if p in shas})


def _read_blobs(root: Path, by_path: dict[str, str]) -> dict[str, str]:
    if not by_path:
        return {}
    order = list(by_path.items())
    raw = _git(root, ["cat-file", "--batch"],
               ("\n".join(sha for _, sha in order) + "\n").encode())
    out: dict[str, str] = {}
    pos = 0
    for path, _sha in order:
        nl = raw.index(b"\n", pos)
        header = raw[pos:nl].split()
        pos = nl + 1
        if len(header) < 3 or header[1] != b"blob":
            continue
        size = int(header[2])
        out[path] = raw[pos:pos + size].decode("utf-8", "replace")
        pos += size + 1
    return out


def load_worktree(root: Path, wanted: set[str]) -> tuple[list[str], dict[str, str]]:
    tracked = [p for p in _git(root, ["ls-files", "-z"]).decode("utf-8", "replace").split("\0") if p]
    files = {}
    for p in wanted:
        f = root / p
        if f.is_file():
            files[p] = f.read_text(encoding="utf-8", errors="replace")
    return tracked, files


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="AI-orthogonality gate (xAIbase layer).")
    ap.add_argument("--root", default=None, help="repo root (default: git toplevel)")
    ap.add_argument("--worktree", action="store_true",
                    help="read the working tree instead of the git index")
    ap.add_argument("--list", action="store_true",
                    help="print every forward hit, allowlisted ones included")
    args = ap.parse_args(argv)

    try:
        root = Path(args.root) if args.root else Path(
            subprocess.run(["git", "rev-parse", "--show-toplevel"], capture_output=True,
                           text=True, check=True).stdout.strip())
        loader = load_worktree if args.worktree else load_index
        tracked, _ = loader(root, set())
        wanted = set(product_paths(tracked)) | set(workflow_paths(tracked)) | {SRC_CMAKE, ALLOWLIST}
        tracked, files = loader(root, wanted)
    except (OSError, subprocess.CalledProcessError, ValueError) as exc:
        print(f"ai-orthogonality: cannot read the repository: {exc}", file=sys.stderr)
        return 1

    allow_text = files.get(ALLOWLIST)
    if allow_text is None:
        f = root / ALLOWLIST
        allow_text = f.read_text(encoding="utf-8", errors="replace") if f.is_file() else ""
    return evaluate(files, tracked, parse_allowlist(allow_text), list_all=args.list)


if __name__ == "__main__":
    sys.exit(main())
