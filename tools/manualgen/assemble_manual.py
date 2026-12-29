#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# @dottalk.file v1
# subsystem: manualgen
# layer: generator
# owns: assembles the developer manual from the assembly manifest
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/manualgen/assemble_manual.py [--out-dir <dir>] [--strict-ddict] [--public]
# invoked_by: tools/fullstack_docs/run_fullstack_docs.py, manual
"""
Manifest-driven manual assembler -- MANUAL-ASSEMBLY lane, M3.

Reads tools/manualgen/manual_assembly_manifest.yaml (the bill of materials) and
emits a single assembled developer manual plus an assembly report. Dispatches on
each part's `region_mode`:

    whole-file  generate + own the region (hand-edits forbidden)
    candidate   include the existing reviewed file (regeneration is gated elsewhere)
    authored    include the existing hand-authored file verbatim (no anchor)
    append      append a provenance/evidence snapshot
    bind        bind a SET of external files (command pages, diagrams)

Generated regions are delimited with MAN:BEGIN/MAN:END anchors so the M4 drift
gate can find exactly what the assembler owns. Acceptance stays human-gated: this
tool produces a candidate assembled artifact under generated/, never touching
published/.

Target runtime: Python 3.12 (repo standard); uses only stdlib + PyYAML.
"""

import os
import re
import sys
import json
import csv
import hashlib
import subprocess
from datetime import datetime, timezone
from pathlib import Path

import yaml

ASSEMBLER_VERSION = "manual-assembler/0.1.0 (MANUAL-ASSEMBLY M3)"

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))          # tools/manualgen -> repo root
MANIFEST = os.path.join(HERE, "manual_assembly_manifest.yaml")
PUB_ROOT = os.path.join(ROOT, "docs/manuals/developer/manualgen/published/developer_manual_publication_v1")
OUT_DIR = os.path.join(ROOT, "docs/manuals/developer/manualgen/generated/assembled")
OUT_MD = os.path.join(OUT_DIR, "developer_manual_assembled_v1.md")
OUT_REPORT = os.path.join(OUT_DIR, "assembly_report_v1.json")

# Parts whose content depends on the assembled heading tree -> rendered last.
DEFERRED = {"fm-toc", "bm-index"}


# --------------------------------------------------------------------------- #
# small helpers
# --------------------------------------------------------------------------- #
def rd(path):
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        return f.read()


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest().upper()


def path_label(path):
    """Return a repo-relative label, or an absolute label across Windows drives."""
    try:
        return os.path.relpath(path, ROOT).replace("\\", "/")
    except ValueError:
        return os.path.abspath(path).replace("\\", "/")


def slug(text):
    s = text.strip().lower()
    s = re.sub(r"[^a-z0-9\s-]", "", s)
    s = re.sub(r"\s+", "-", s).strip("-")
    return s or "section"


def heading_id(text):
    """The id pandoc's gfm reader gives a heading (gfm_auto_identifiers).

    Lowercase; keep only Unicode letters, digits, `_`, `-` and spaces; each
    space becomes `-` with NO collapsing, so "A & B" -> "a--b" and
    "x32 / x64" -> "x32--x64". No leading-digit strip (that rule belongs to
    pandoc's non-gfm auto_identifiers). TOC and index links must use this,
    not slug(), or they point at ids the render never emits.
    """
    s = re.sub(r"`([^`]*)`", r"\1", text.strip())          # inline code -> text
    s = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", s)          # [text](url) -> text
    s = re.sub(r"<[^>]+>", "", s)                            # inline HTML tags
    s = "".join(c for c in s.lower() if c.isalnum() or c in "_- ")
    return s.replace(" ", "-") or "section"


FRONT_MATTER = re.compile(r"\A﻿?---[ \t]*\r?\n.*?\r?\n---[ \t]*(?:\r?\n|\Z)", re.S)
FENCE = re.compile(r"^\s{0,3}(`{3,}|~{3,})")


def strip_front_matter(md):
    """Drop a leading YAML front-matter block (--- ... ---) from a bound page.

    Pandoc's gfm reader does not parse front matter, so an embedded block
    renders as a run-on paragraph or, when the closing --- follows text
    directly, as a setext heading. The page file keeps its metadata; only the
    assembled copy loses it. A fenced ```yaml page header is ordinary content
    (it renders as a code block) and is left alone.
    """
    return FRONT_MATTER.sub("", md, count=1)


def iter_fence_aware(md):
    """Yield (line, in_code) for each line; fenced code blocks are in_code."""
    fence = None
    for line in md.splitlines():
        m = FENCE.match(line)
        if fence is None and m:
            fence = m.group(1)
            yield line, True
            continue
        if fence is not None:
            if m and m.group(1)[0] == fence[0] and len(m.group(1)) >= len(fence) \
                    and not line.strip()[len(m.group(1)):].strip():
                fence = None
            yield line, True
            continue
        yield line, False


def demote(md, n):
    """Add n levels to every ATX heading (cap at 6) for clean hierarchy.

    Lines inside fenced code are left alone: a `# comment` in a PowerShell or
    shell sample is not a heading, and demoting it rewrote the sample.
    """
    if n <= 0:
        return md
    out = []
    for line, in_code in iter_fence_aware(md):
        if in_code:
            out.append(line)
            continue
        m = re.match(r"^(#{1,6})(\s+.*)$", line)
        if m:
            hashes = "#" * min(6, len(m.group(1)) + n)
            out.append(hashes + m.group(2))
        else:
            out.append(line)
    return "\n".join(out)


def anchor_begin(pid, gen, src):
    return "<!-- MAN:BEGIN id=%s gen=%s src=%s -->" % (pid, gen or "-", src)


def anchor_end(pid):
    return "<!-- MAN:END id=%s -->" % pid


def anchor_append(pid):
    now = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    return "<!-- MAN:APPEND id=%s at=%s -->" % (pid, now)


def anchor_bind(pid, set_path, n):
    return "<!-- MAN:BIND id=%s set=%s count=%d -->" % (pid, set_path, n)


def src_label(sor):
    if isinstance(sor, list):
        return ",".join(str(x) for x in sor)
    return str(sor)


def load_json(rel):
    try:
        return json.load(open(os.path.join(ROOT, rel), "r", encoding="utf-8"))
    except Exception:
        return {}


def git_commit():
    try:
        out = subprocess.check_output(
            ["git", "-C", ROOT, "rev-parse", "--short", "HEAD"],
            stderr=subprocess.DEVNULL,
        )
        return out.decode().strip()
    except Exception:
        return "unknown"


def git_commit_full():
    """Full HEAD sha, or None. Repository links are pinned to it."""
    try:
        out = subprocess.check_output(
            ["git", "-C", ROOT, "rev-parse", "HEAD"],
            stderr=subprocess.DEVNULL,
        )
        sha = out.decode().strip()
        return sha if re.fullmatch(r"[0-9a-f]{40}", sha) else None
    except Exception:
        return None


def git_tracked_files():
    """Repository-relative POSIX paths of every tracked file (empty on failure)."""
    try:
        out = subprocess.check_output(
            ["git", "-C", ROOT, "ls-files", "-z"],
            stderr=subprocess.DEVNULL,
        )
    except Exception:
        return frozenset()
    return frozenset(x for x in out.decode("utf-8").split("\0") if x)


# --------------------------------------------------------------------------- #
# generators (assembler:*) -- each returns a markdown region body
# --------------------------------------------------------------------------- #
def gen_frontmatter_title(ctx):
    acc = ctx["accepted"]
    mp = ctx["machine"]
    title = acc.get("first_heading", "DotTalk++ / x64base Developer Manual")
    sha = (acc.get("artifact_sha256") or "")[:12]
    machine = mp.get("machine_type", "unattested machine")
    cpu = (mp.get("cpu") or {}).get("name") if isinstance(mp.get("cpu"), dict) else None
    lines = [
        "# %s" % title,
        "",
        "> **Assembled artifact** — produced by the manifest-driven assembler from the",
        "> declared bill of materials. This is a candidate build; acceptance is gated.",
        "",
        "| | |",
        "| --- | --- |",
        "| Manual id | `%s` |" % ctx["manifest"]["manual_id"],
        "| Repository HEAD (context only) | `%s` |" % ctx["commit"],
        "| Accepted reader baseline | `%s` (accepted %s) |"
        % (sha or "n/a", acc.get("accepted_utc", "n/a")),
        # Two counts, labelled apart: the accepted baseline's figure is frozen at
        # its acceptance, while this build binds whatever pages the tree holds.
        # One unlabelled row showed the baseline's 183 on a 191-page build and
        # was read as this build's count (2026-12-09).
        "| Command-reference pages (this build) | %d |" % len(command_page_names()),
        "| Command-reference pages (accepted baseline) | %s |"
        % acc.get("command_reference_pages", "n/a"),
        "| Build date (UTC) | %s |" % ctx["build_utc"],
        "| Machine (maintainer-attested) | %s%s |"
        % (machine, (" / %s" % cpu) if cpu else ""),
    ]
    return "\n".join(lines)


def gen_frontmatter_provenance(ctx):
    acc = ctx["accepted"]
    mp = ctx["machine"]
    lines = [
        "## Provenance & attestation",
        "",
        "This manual is assembled from source, HELP/metadata, SelfDoc reports, and",
        "reviewed manualgen sections. Proof labels travel with each part.",
        "",
        "- Accepted reader baseline: `%s`, %s lines, %s headings (%s)."
        % (
            (acc.get("artifact_sha256") or "")[:12] or "n/a",
            acc.get("artifact_lines", "n/a"),
            acc.get("artifact_heading_count", "n/a"),
            acc.get("accepted_utc", "n/a"),
        ),
        "- Command reference: %s pages (%s reader-linked + %s supplemental + %s post-baseline repair)."
        % (
            acc.get("command_reference_pages", "n/a"),
            acc.get("reader_linked_command_reference_pages", "n/a"),
            acc.get("supplemental_standalone_command_reference_pages", "n/a"),
            acc.get("postbaseline_repair_command_reference_pages", "n/a"),
        ),
        "- MDO lane: `%s`." % acc.get("mdo", "n/a"),
        "- Machine attestation: %s (%s). %s"
        % (
            mp.get("historical_run_binding", "n/a"),
            mp.get("machine_type", "n/a"),
            mp.get("honesty_note", ""),
        ),
    ]
    return "\n".join(lines)


def gen_toc(ctx):
    lines = ["## Table of Contents", ""]
    seen = set()
    for level, text, sslug, pid in ctx["headings"]:
        if level < 2 or level > 3:
            continue
        if text.strip().lower() in ("table of contents", "figures"):
            continue  # every chapter with diagrams has a Figures section
        key = (sslug, level)
        if key in seen:
            continue
        seen.add(key)
        indent = "  " * (level - 2)
        lines.append("%s- [%s](#%s)" % (indent, text, sslug))
    if len(lines) == 2:
        lines.append("_(no headings collected)_")
    return "\n".join(lines)


def _parse_function_docs(src):
    """Positional parse of FunctionDoc{...} aggregate initialisers."""
    funcs = []
    i = 0
    while True:
        j = src.find("FunctionDoc{", i)
        if j < 0:
            break
        # brace-match the block
        depth = 0
        k = src.find("{", j)
        start = k
        while k < len(src):
            c = src[k]
            if c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    break
            k += 1
        block = src[start + 1 : k]
        i = k + 1
        # name = first string literal
        mname = re.search(r'"((?:[^"\\]|\\.)*)"', block)
        if not mname:
            continue
        name = mname.group(1)
        cat = None
        mc = re.search(r"FunctionCategory::(\w+)", block)
        if mc:
            cat = mc.group(1)
        # arity line: `N, N,`
        marity = re.search(r"^\s*(\d+)\s*,\s*(-?\d+)\s*,\s*$", block, re.M)
        arity = "%s..%s" % (marity.group(1), marity.group(2)) if marity else ""
        # summary = first string after the arity line (fallback: 2nd string)
        summary = ""
        if marity:
            tail = block[marity.end():]
            ms = re.search(r'"((?:[^"\\]|\\.)*)"', tail)
            if ms:
                summary = ms.group(1)
        if not summary:
            strs = re.findall(r'"((?:[^"\\]|\\.)*)"', block)
            summary = strs[1] if len(strs) > 1 else ""
        funcs.append((name, cat or "", arity, summary))
    return funcs


def table_cell(text):
    """Escape text for a pipe-table cell.

    A `<length>` placeholder in a catalog summary is read by pandoc as a raw
    HTML tag and vanishes from the render (STUFF lost both of its arguments
    that way); escape the angle brackets as entities.
    """
    return text.replace("|", "\\|").replace("<", "&lt;").replace(">", "&gt;")


def gen_function_reference(ctx):
    path = os.path.join(ROOT, "src/cli/expr/function_catalog.cpp")
    lines = ["## Function Reference", ""]
    if not os.path.exists(path):
        return "\n".join(lines + ["_source not found: src/cli/expr/function_catalog.cpp_"])
    funcs = _parse_function_docs(rd(path))
    ctx["function_names"] = [f[0] for f in funcs]
    lines.append(
        "%d core functions harvested from `function_catalog.cpp` "
        "(`FunctionDoc` table). Student/extension functions self-register from "
        "`src/ext/fn` and are not enumerated here." % len(funcs)
    )
    lines += ["", "| Function | Category | Args | Summary |", "| --- | --- | --- | --- |"]
    for name, cat, arity, summary in sorted(funcs):
        summary = table_cell(summary)
        lines.append("| `%s` | %s | %s | %s |" % (name, cat, arity, summary))
    return "\n".join(lines)


def gen_message_catalog(ctx):
    path = os.path.join(ROOT, "src/cli/xbase_error_codes.cpp")
    lines = ["## Error / Message Catalog", ""]
    facilities = []
    severities = []
    if os.path.exists(path):
        src = rd(path)
        mfac = re.search(r"enum class facility[^{]*\{([^}]*)\}", src, re.S)
        if mfac:
            for m in re.finditer(r"(\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)", mfac.group(1)):
                facilities.append((m.group(1), m.group(2)))
        msev = re.search(r"enum class severity[^{]*\{([^}]*)\}", src, re.S)
        if msev:
            for m in re.finditer(r"(\w+)\s*=\s*(\d+)", msev.group(1)):
                severities.append((m.group(1), m.group(2)))
    lines.append(
        "Canonical error codes use an HRESULT-style 32-bit packing "
        "(severity · facility · code) defined in `src/cli/xbase_error_codes.cpp`."
    )
    if severities:
        lines += ["", "**Severities:** " + ", ".join("`%s`=%s" % s for s in severities) + "."]
    if facilities:
        lines += ["", "**Facilities (subsystems):**", "", "| Facility | Value |", "| --- | --- |"]
        for n, v in facilities:
            lines.append("| `%s` | %s |" % (n, v))
    lines += [
        "",
        "<!-- MAN:BEGIN id=spine-error-catalog-messages gen=assembler:message-catalog src=message_catalog.cpp -->",
        "> **Review candidate.** The full code→message enumeration is sourced from",
        "> `src/cli/message_catalog.cpp`, `src/cli/help_errors.cpp`, and",
        "> `src/help/helpdata_messages.cpp`; harvesting the complete message table is a",
        "> later refinement of `assembler:message-catalog`. The severity/facility",
        "> taxonomy above is source-derived and final.",
        "<!-- MAN:END id=spine-error-catalog-messages -->",
    ]
    return "\n".join(lines)


def gen_diagrams(ctx):
    rel = ctx["manifest"]["provenance"]["diagram_matrix"]
    path = os.path.join(ROOT, rel)
    lines = ["## Diagrams", ""]
    if not os.path.exists(path):
        return "\n".join(lines + ["_diagram matrix not found: %s_" % rel])
    rows = []
    with open(path, newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            if (row.get("review_status") or "").strip().lower() == "promoted":
                rows.append(row)
    ctx["diagram_count"] = len(rows)
    lines.append(
        "%d promoted diagrams bound from the attachment matrix (`%s`), each placed "
        "at its manual target and carrying its proof level." % (len(rows), rel)
    )
    lines += ["", "| Diagram | Source asset | Manual target | Proof |", "| --- | --- | --- | --- |"]
    for r in rows:
        lines.append(
            "| `%s` | `%s` | %s | %s |"
            % (
                r.get("diagram_id", ""),
                r.get("source_asset_path", ""),
                (r.get("manual_targets", "") or "").replace("|", "\\|"),
                r.get("proof_level", ""),
            )
        )
    return "\n".join(lines)


def _glossary_text(v):
    """One glossary value as safe GFM prose: a <placeholder> would be raw HTML to pandoc."""
    return " ".join((v or "").split()).replace("<", "&lt;").replace(">", "&gt;")


def gen_glossary(ctx):
    """MAN-BM-GLOSSARY, built from the two maintained vocabulary sources.

    The same reader as the website's Vocabulary Index (tools/fullstack_docs/glossary_sync.py
    load), so the manual and the site list the same terms; test_glossary_backmatter.py
    holds them to that. Coined house terms come first, with their homes; then the
    product terms, with the per-audience notes. Built 2026-12-13 on owner card ("Build
    it, move the 7 terms in"): this replaced a stub of eight hand-written definitions,
    now rows of glossary_master_v0.csv, and forty command names awaiting definitions,
    which the Command Reference already covers.
    """
    sys.path.insert(0, os.path.join(ROOT, "tools", "fullstack_docs"))
    try:
        import glossary_sync
    finally:
        sys.path.pop(0)
    data = glossary_sync.load(Path(ROOT))
    coined, product = glossary_sync.term_names(data)
    ctx["glossary_terms"] = coined + product
    t = _glossary_text
    lines = ["## Glossary", ""]
    lines.append(
        "> Generated from `%s` (coined house terms) and `%s` (product terms) by the "
        "same reader that builds the website's Vocabulary Index, so the two list the "
        "same %d terms. The DotTalk++ `GLOSSARY` *command* is a different thing, "
        "documented in the Command Reference." % (glossary_sync.GLOSSARY,
                                                  glossary_sync.TERMS_CSV, len(coined) + len(product)))
    lines += ["", "### Coined house terms", ""]
    lines.append("Terms this project minted for its own practice. Each names its home, "
                 "where the definition lives.")
    cur = None
    for section, term, gloss, home in data["coined"]:
        if section != cur:
            cur = section
            lines += ["", "**%s**" % t(section), ""]
        g = t(gloss)
        entry = "- **%s** -- %s%s" % (t(term), g, "" if g.endswith((".", "?", "!")) else ".")
        if home:
            entry += " *Home:* %s" % t(home)
        lines.append(entry)
    lines += ["", "### Product terms", ""]
    lines.append("What a word means for a reader, with notes for students, users and "
                 "developers.")
    lines.append("")
    for r in data["terms"]:
        lines.append("- **%s** -- %s" % (t(r.get("canonical_term")), t(r.get("short_definition"))))
        for label, key in (("Student", "student_note"), ("User", "user_note"),
                           ("Developer", "developer_note")):
            if (r.get(key) or "").strip():
                lines.append("    - *%s:* %s" % (label, t(r.get(key))))
    return "\n".join(lines)


def gen_index(ctx):
    lines = ["## Index", ""]
    entries = {}  # term -> slug
    for level, text, sslug, pid in ctx["headings"]:
        if 2 <= level <= 3 and text.strip().lower() not in ("index", "table of contents",
                                                             "figures"):
            entries.setdefault(text.strip(), sslug)
    for n in ctx.get("command_names", []):
        entries.setdefault(n.upper() + " (command)", "cmd-" + slug(n))
    for n in ctx.get("function_names", []):
        entries.setdefault(n.upper() + " (function)", "function-reference")
    if not entries:
        return "\n".join(lines + ["_(no index terms)_"])
    by_letter = {}
    for term, sslug in entries.items():
        letter = term[0].upper()
        if not letter.isalpha():
            letter = "#"
        by_letter.setdefault(letter, []).append((term, sslug))
    for letter in sorted(by_letter):
        lines.append("")
        lines.append("**%s**" % letter)
        lines.append("")
        for term, sslug in sorted(by_letter[letter], key=lambda x: x[0].lower()):
            lines.append("- [%s](#%s)" % (term, sslug))
    return "\n".join(lines)


def gen_colophon(ctx):
    acc = ctx["accepted"]
    mp = ctx["machine"]
    lines = [
        "## Colophon — build provenance",
        "",
        "This manual assembled itself. The record below is emitted by the assembler",
        "so the self-documentation claim is auditable end to end.",
        "",
        "| | |",
        "| --- | --- |",
        "| Assembler | `%s` |" % ASSEMBLER_VERSION,
        "| Manifest | `tools/manualgen/manual_assembly_manifest.yaml` (%s) |"
        % ctx["manifest"]["schema"],
        "| Parts assembled | %d (of %d declared) |"
        % (ctx["stats"]["parts_emitted"], ctx["stats"]["parts_total"]),
        "| Greenfield parts generated | %d |" % ctx["stats"]["greenfield_emitted"],
        "| Repository HEAD (context only) | `%s` |" % ctx["commit"],
        "| Python (build) | %s (target 3.12) |"
        % ".".join(str(x) for x in sys.version_info[:3]),
        "| Build timestamp (UTC) | %s |" % ctx["build_utc"],
        "| Machine | %s — %s |"
        % (mp.get("machine_type", "n/a"), mp.get("historical_run_binding", "n/a")),
        "| Accepted reader baseline | `%s` |" % ((acc.get("artifact_sha256") or "")[:12] or "n/a"),
    ]
    return "\n".join(lines)


def gen_ddict(ctx):
    # The assembled manual is a candidate. A committed feed is verified by its
    # own manifest artifact hashes and internal consistency, which hold on any
    # clone; --strict-ddict adds the content check of the catalog inputs and
    # producers (FULLY_VERIFIED). Never silently reuse a feed that fails either.
    sys.path.insert(0, ROOT)
    from tools.datadict.catalog.ddict_feed import contained, verify_committed
    pointer = json.loads(Path(ROOT, "labtalk/registries/current_ddict_feed.json").read_text(encoding="utf-8"))
    directory = contained(Path(ROOT), pointer["workspace"])
    result = verify_committed(directory, Path(ROOT), strict=ctx.get("strict_ddict", False))
    ctx["ddict_source_state"] = result["source_state"]
    if result["manifest_sha256"] != pointer["manifest_sha256"]:
        raise ValueError("DDICT feed pointer hash mismatch")
    return demote((directory / "dictionary.md").read_text(encoding="utf-8"), 1)


GENERATORS = {
    "assembler:ddict": gen_ddict,
    "assembler:frontmatter:fm-title": gen_frontmatter_title,
    "assembler:frontmatter:fm-provenance": gen_frontmatter_provenance,
    "assembler:toc": gen_toc,
    "assembler:function-reference": gen_function_reference,
    "assembler:message-catalog": gen_message_catalog,
    "assembler:diagrams": gen_diagrams,
    "assembler:glossary": gen_glossary,
    "assembler:index": gen_index,
    "assembler:colophon": gen_colophon,
}


# --------------------------------------------------------------------------- #
# part rendering
# --------------------------------------------------------------------------- #
def resolve_existing(part):
    """Map a part's declared output to a concrete published file, if any."""
    source_file = part.get("source_file")
    if source_file:
        path = Path(ROOT, source_file).resolve()
        if not path.is_relative_to(Path(ROOT).resolve()) or not path.is_file():
            raise ValueError("Missing or escaping maintained manual source: " + source_file)
        return str(path)
    out = part.get("output")
    if not out or "*" in out:
        return None
    p = os.path.join(PUB_ROOT, out)
    return p if os.path.exists(p) else None


GITHUB_REPO = "https://github.com/deraldg/x64base"
LINK = re.compile(r"\]\(([^)\n]+)\)")
ABSOLUTE = re.compile(r"^[A-Za-z][A-Za-z0-9+.-]*:")


def repo_link(target, source_file, commit, tracked, root=None):
    """Return a GitHub URL pinned to commit for a relative link into the tree.

    The assembled manual is downloaded and read away from the repository, so a
    relative link into the tree (a chapter, a .cpp, a directory) is dead there.
    A target that resolves to a TRACKED file becomes .../blob/<commit>/<path>;
    one that resolves to a directory holding tracked files becomes
    .../tree/<commit>/<path>. Anything else -- an anchor, an absolute URL, a
    path that escapes the tree or names nothing tracked -- returns None.
    """
    if not commit or target.startswith(("#", "/")) or ABSOLUTE.match(target):
        return None
    path, marker, fragment = target.partition("#")
    if not path:
        return None
    root = Path(root or ROOT).resolve()
    resolved = (Path(source_file).parent / path).resolve()
    if not resolved.is_relative_to(root):
        return None
    rel = resolved.relative_to(root).as_posix()
    if rel in ("", "."):
        return None
    suffix = (marker + fragment) if marker else ""
    if rel in tracked:
        return "%s/blob/%s/%s%s" % (GITHUB_REPO, commit, rel, suffix)
    prefix = rel + "/"
    if any(t.startswith(prefix) for t in tracked):
        return "%s/tree/%s/%s%s" % (GITHUB_REPO, commit, rel, suffix)
    return None


def rebase_source_links(text, source_file, output_dir, commit=None, tracked=frozenset(), root=None):
    """Keep chapter links valid when the chapter is assembled elsewhere.

    With a commit, a link into the repository becomes a pinned GitHub URL (see
    repo_link), because the manual is read as a download, away from the tree.
    A link that resolves to nothing tracked keeps the older behaviour: rebased
    relative to output_dir, or left as written when output_dir is None.
    In-manual #anchors and absolute URLs are untouched, and so is everything
    inside fenced code.
    """
    def replace(match):
        target = match.group(1)
        url = repo_link(target, source_file, commit, tracked, root)
        if url:
            return "](" + url + ")"
        if target.startswith(("#", "/")) or ABSOLUTE.match(target) or not output_dir:
            return match.group(0)
        path, marker, fragment = target.partition("#")
        resolved = (Path(source_file).parent / path).resolve()
        relative = os.path.relpath(resolved, output_dir).replace("\\", "/")
        return "](" + relative + (marker + fragment if marker else "") + ")"

    out = [line if in_code else LINK.sub(replace, line) for line, in_code in iter_fence_aware(text)]
    return "\n".join(out) + ("\n" if text.endswith("\n") else "")


# --------------------------------------------------------------------------- #
# public render: redact machine paths and the retired host
# --------------------------------------------------------------------------- #
# WHY HERE AND NOT IN THE STAGING SCRIPT. The HTML and PDF are rendered from
# the assembled markdown, so a redaction applied after the render would have
# to edit a PDF. Doing it at assembly time means every format the site ships
# is built from the same redacted text, and the sources -- including proof
# console excerpts, which are byte-true records of a real run -- stay as they
# are. A default build (no --public) is unchanged.
#
# The rules follow the site's public-content guard (x64base-site,
# scripts/check-public-content.mjs): no workstation paths, no private profile
# paths, no retired support host.
PUBLIC_RULES = (
    ("repo-root", re.compile(r"\b[A-Za-z]:[\\/]code[\\/]ccode(?![A-Za-z0-9_.-])", re.I),
     lambda m: "<repo>"),
    # the folder that holds the clone and the scripts kept beside it
    ("code-root", re.compile(r"\b[A-Za-z]:[\\/]code(?=[\\/])", re.I),
     lambda m: "<code-root>"),
    ("card-clone", re.compile(r"\b[A-Za-z]:([\\/])ccode(?![A-Za-z0-9_.-])", re.I),
     lambda m: "<card>" + m.group(1) + "ccode"),
    # the clean staging mirror that main is promoted from
    ("staging-root", re.compile(r"\b[A-Za-z]:[\\/]x64base(?![A-Za-z0-9_.-])", re.I),
     lambda m: "<staging>"),
    ("dev-root", re.compile(r"\b[A-Za-z]:([\\/])dev(?=[\\/])", re.I),
     lambda m: "<dev>"),
    ("user-profile", re.compile(r"\b[A-Za-z]:[\\/]Users[\\/][^\\/\s`'\"<>)]+", re.I),
     lambda m: "<USERPROFILE>"),
    # the per-machine install folder spelled as a literal drive path, as in a
    # SQL Server provider string that cannot expand %ProgramData%. Not a leak,
    # but the site guard refuses every drive-letter path, so the public copy
    # shows the folder as a placeholder (the prose already says %ProgramData%).
    ("program-data", re.compile(r"\b[A-Za-z]:[\\/]ProgramData(?![A-Za-z0-9_.-])", re.I),
     lambda m: "<ProgramData>"),
    # the standard install folder, as in `C:\Program Files\PowerShell\7\pwsh.exe`
    # (64-bit PowerShell is required by the ODBC harness). Same reason as
    # program-data: the site guard refuses every drive-letter path.
    ("program-files", re.compile(r"\b[A-Za-z]:[\\/]Program Files(?: \(x86\))?(?![A-Za-z0-9_.-])", re.I),
     lambda m: "<ProgramFiles(x86)>" if "(x86)" in m.group(0) else "<ProgramFiles>"),
    # a bare drive root, as in `cd E:\; git clone ...`
    ("drive-root", re.compile(r"\b[A-Za-z]:([\\/])(?=[;\s`'\"]|$)"),
     lambda m: "<drive>" + m.group(1)),
    ("retired-host", re.compile(r"\b(?:www\.)?derald\.com\b", re.I),
     lambda m: "retired-domain.invalid"),
)
MAN_BEGIN_SRC = re.compile(r"<!-- MAN:(?:BEGIN|APPEND) id=(\S+)(?: [^>]*?src=(\S+))?")


def _in_inline_code(line, pos):
    return line.count("`", 0, pos) % 2 == 1


def redact_public_line(line, in_code):
    """Apply PUBLIC_RULES to one line. Returns (new_line, [rule names])."""
    hits = []
    for name, pattern, make in PUBLIC_RULES:
        def sub(m, name=name, make=make):
            text = make(m)
            hits.append(name)
            # A placeholder outside code would be read as an HTML tag and
            # vanish from the render; escape it there.
            if "<" in text and not (in_code or _in_inline_code(line, m.start())):
                text = text.replace("<", "&lt;").replace(">", "&gt;")
            return text
        line = pattern.sub(sub, line)
    # A raw <br> inside a Markdown table cell (generated capability matrices
    # use it to stack lines) is refused by the site's public-content guard,
    # which allows no HTML-like token in a table row. The public copy joins
    # the stacked lines with "; " instead; inline code is left alone.
    if not in_code and re.match(r"\s*\|", line) and re.search(r"<br\s*/?>", line, re.I):
        parts = re.split(r"(`[^`]*`)", line)
        joined = [p if p.startswith("`") else re.sub(r"\s*<br\s*/?>\s*", "; ", p, flags=re.I)
                  for p in parts]
        new = "".join(joined)
        if new != line:
            hits.append("table-br")
            line = new
    return line, hits


def redact_public(doc):
    """Redact a whole assembled document for public download.

    Returns (doc, replacements); each replacement records the MAN region and
    source file it came from, the output line number, and before -> after.
    """
    out, replacements = [], []
    region, src = None, None
    for n, (line, in_code) in enumerate(iter_fence_aware(doc), start=1):
        m = MAN_BEGIN_SRC.search(line)
        if m:
            region, src = m.group(1), m.group(2)
            out.append(line)
            continue
        new, hits = redact_public_line(line, in_code)
        if hits:
            replacements.append({
                "region": region, "source": src, "line": n,
                "rules": sorted(set(hits)), "before": line, "after": new,
            })
        out.append(new)
    return "\n".join(out) + ("\n" if doc.endswith("\n") else ""), replacements


def link_args(ctx):
    return {"commit": ctx.get("commit_full"), "tracked": ctx.get("tracked", frozenset())}


def command_page_files():
    """Sorted command-page file names the command reference binds."""
    cmd_dir = os.path.join(PUB_ROOT, "command_reference_v1", "commands")
    return sorted(
        [f for f in os.listdir(cmd_dir) if f.endswith(".md")]
    ) if os.path.isdir(cmd_dir) else []


def command_page_names():
    return [os.path.splitext(f)[0] for f in command_page_files()]


def bind_command_reference(part, ctx):
    cmd_dir = os.path.join(PUB_ROOT, "command_reference_v1", "commands")
    files = command_page_files()
    names = [os.path.splitext(f)[0] for f in files]
    ctx["command_names"] = names
    body = [
        "## Command Reference",
        "",
        anchor_bind(part["id"], "command_reference_v1/commands", len(files)),
        "",
        "%d command pages bound from the reference set." % len(files),
        "",
    ]
    for f in files:
        name = os.path.splitext(f)[0]
        page = rd(os.path.join(cmd_dir, f))
        # strip the page's own leading H1, re-title as H3, demote the rest
        page = re.sub(r"\A\s*#\s+.*\n", "", page)
        page = rebase_source_links(page, os.path.join(cmd_dir, f), None, **link_args(ctx))
        body.append('<a id="cmd-%s"></a>' % slug(name))
        body.append("### %s" % name.upper())
        body.append("")
        body.append(demote(page, 3).strip())
        body.append("")
    return "\n".join(body)


def _load_diagram_matrix_module():
    """tools/fullstack_docs/check_diagram_matrix.py owns the matrix rules
    (which rows the manual shows, where, and which image). The assembler
    imports it rather than restating them, so the gate and the build cannot
    disagree about what a figure is."""
    import importlib.util
    path = os.path.join(ROOT, "tools", "fullstack_docs", "check_diagram_matrix.py")
    spec = importlib.util.spec_from_file_location("check_diagram_matrix", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def figures_block(pid, ctx):
    """Figures for one manual part: every promoted matrix row naming it.

    Owner direction 2026-12-09: website diagrams are co-anchored to the
    manual, static or dynamic. The image path is relative to the assembled
    Markdown, which render_manual_formats.ps1 passes to pandoc as its
    resource path, so the HTML (and the PDF printed from it) embeds them.
    """
    if "figures" not in ctx:
        mod = _load_diagram_matrix_module()
        ctx["figures"] = mod.figures_by_target(Path(ROOT))
        ctx["figure_asset"] = mod.manual_asset
        ctx["figure_problems"] = lambda row: mod.placement_problems(Path(ROOT), row)
        ctx["figures_placed"] = 0
        ctx["figures_refused"] = []
    rows = []
    for r in ctx["figures"].get(pid, []):
        # MDO figure rule 4: a missing or stale image is refused, not printed.
        problems = ctx["figure_problems"](r)
        if problems:
            ctx["figures_refused"].extend(problems)
            continue
        rows.append(r)
    if not rows:
        return ""
    label = pid.upper() if re.fullmatch(r"dev-\d+", pid) else pid
    out = ["", "### Figures", ""]
    for i, r in enumerate(rows, start=1):
        asset = ctx["figure_asset"](r)
        try:
            rel = os.path.relpath(os.path.join(ROOT, asset), ctx.get("output_dir", ROOT))
        except ValueError:  # output on another drive: no relative path exists
            rel = os.path.join(ROOT, asset)
        title = r["title"].strip()
        out.append("![%s](%s)" % (title, rel.replace(os.sep, "/")))
        out.append("")
        out.append("*Figure %s.%d -- %s.* Source: `%s` (%s). Proof: %s. Matrix row `%s`."
                   % (label, i, title,
                      r["source_asset_path"].split(";")[0].strip(),
                      r["source_kind"].strip(), r["proof_level"].strip(),
                      r["diagram_id"].strip()))
        out.append("")
        ctx["figures_placed"] += 1
    return "\n".join(out).rstrip()


def render_part(part, ctx):
    md = _render_part_body(part, ctx)
    figs = figures_block(part["id"], ctx)
    if not figs:
        return md
    end = anchor_end(part["id"])
    at = md.rfind(end)
    if at < 0:
        return md + "\n" + figs
    return md[:at].rstrip("\n") + "\n" + figs + "\n" + md[at:]


def _render_part_body(part, ctx):
    pid = part["id"]
    mode = part["region_mode"]
    gen = (part.get("binding") or {}).get("generator")
    title = part.get("title", pid)
    src = src_label(part.get("source_of_record", "-"))

    # authored: include the existing hand-authored file verbatim, no anchor
    if mode == "authored":
        f = resolve_existing(part)
        if f:
            body = strip_front_matter(rd(f)).strip()
            # Every file-backed part gets its links rebased, not only the ones
            # bound by source_file: a relative link is relative to the FILE,
            # wherever the manifest found it.
            body = rebase_source_links(
                body, f,
                ctx.get("output_dir", ROOT) if part.get("source_file") else None,
                **link_args(ctx))
            body = demote(body, 1)
        elif part.get("status") == "greenfield":
            body = "## %s\n\n_To be authored._" % title
        else:
            body = "## %s\n\n_authored part not found_" % title
        # bracketed for drift tooling, but marked authored: the assembler never
        # rewrites the inside of this region (review-only).
        return "%s\n%s\n%s" % (anchor_begin(pid, "authored", src), body, anchor_end(pid))

    # bind: command reference (set) or diagrams (generated listing)
    if mode == "bind":
        if pid == "spine-command-reference":
            body = bind_command_reference(part, ctx)
            return "%s\n%s\n%s" % (anchor_begin(pid, gen, src), body, anchor_end(pid))
        if pid == "diagrams-from-matrix":
            body = gen_diagrams(ctx)
            return "%s\n%s\n%s" % (anchor_begin(pid, gen, src), body, anchor_end(pid))

    # generator-backed regions (whole-file / candidate greenfield / append greenfield)
    key = gen
    if gen == "assembler:frontmatter":
        key = "assembler:frontmatter:" + pid
    if key in GENERATORS:
        body = GENERATORS[key](ctx)
        head = anchor_append(pid) if mode == "append" else anchor_begin(pid, gen, src)
        return "%s\n%s\n%s" % (head, body, anchor_end(pid))

    # candidate / append backed by an existing reviewed file (manualgen output)
    f = resolve_existing(part)
    if f:
        head = anchor_append(pid) if mode == "append" else anchor_begin(pid, gen, src)
        body = rebase_source_links(strip_front_matter(rd(f)).strip(), f, None, **link_args(ctx))
        return "%s\n%s\n%s" % (head, demote(body, 1), anchor_end(pid))

    # last resort: a labelled placeholder region (keeps the manual well-formed)
    head = anchor_begin(pid, gen, src)
    return "%s\n## %s\n\n_part pending generator (%s)_\n%s" % (head, title, gen, anchor_end(pid))


def collect_headings(pid, md, headings, used_ids):
    """Collect ATX headings outside fenced code, with the id pandoc will emit.

    used_ids carries pandoc's document-wide duplicate rule: a repeated id gets
    -1, -2, ... in document order.
    """
    for line, in_code in iter_fence_aware(md):
        if in_code:
            continue
        m = re.match(r"^(#{1,6})\s+(.*?)(?:\s+#+)?\s*$", line)
        if m:
            level = len(m.group(1))
            text = m.group(2).strip()
            base = heading_id(text)
            hid, n = base, 0
            while hid in used_ids:
                n += 1
                hid = "%s-%d" % (base, n)
            used_ids.add(hid)
            headings.append((level, text, hid, pid))


# --------------------------------------------------------------------------- #
# main
# --------------------------------------------------------------------------- #
def main(out_dir=None, strict_ddict=False, public=False):
    if sys.version_info[:2] != (3, 12):
        raise SystemExit(
            "manual assembler requires Python 3.12; observed %d.%d"
            % sys.version_info[:2]
        )
    out_dir = out_dir or OUT_DIR
    out_md = os.path.join(out_dir, "developer_manual_assembled_v1.md")
    out_report = os.path.join(out_dir, "assembly_report_v1.json")
    out_redactions = os.path.join(out_dir, "public_redactions_v1.json")

    manifest = yaml.safe_load(rd(MANIFEST))
    parts = sorted(manifest["parts"], key=lambda p: p["order"])
    by_id = {p["id"]: p for p in parts}

    ctx = {
        "output_dir": out_dir,
        "strict_ddict": strict_ddict,
        "manifest": manifest,
        "accepted": load_json(manifest["provenance"]["accepted_artifact"]),
        "machine": load_json(manifest["provenance"]["machine_profile"]),
        "commit": git_commit(),
        "commit_full": git_commit_full(),
        "tracked": git_tracked_files(),
        "build_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "headings": [],
        "command_names": [],
        "function_names": [],
        "stats": {
            "parts_total": len(parts),
            "parts_emitted": len(parts),
            "greenfield_emitted": sum(
                1
                for p in parts
                if p.get("status") == "greenfield" and p["region_mode"] != "authored"
            ),
        },
    }

    rendered = {}
    headings = []
    # The deferred TOC renders at its manifest position (before every body
    # part) and claims its heading id first; seed it so duplicates number the
    # way pandoc numbers them.
    used_ids = {"table-of-contents"}

    # pass 1 -- everything except heading-dependent parts
    for p in parts:
        if p["id"] in DEFERRED:
            continue
        md = render_part(p, ctx)
        rendered[p["id"]] = md
        collect_headings(p["id"], md, headings, used_ids)

    ctx["headings"] = headings

    # pass 2 -- TOC + index (need the assembled heading tree)
    for pid in DEFERRED:
        p = by_id[pid]
        md = render_part(p, ctx)
        rendered[pid] = md

    # emit in manifest order
    doc = "\n\n".join(rendered[p["id"]] for p in parts).rstrip() + "\n"

    os.makedirs(out_dir, exist_ok=True)
    replacements = None
    if public:
        doc, replacements = redact_public(doc)
        with open(out_redactions, "w", encoding="utf-8") as f:
            json.dump({
                "schema": "dottalk.manual.public_redactions.v1",
                "commit": ctx["commit"],
                "rules": [name for name, _, _ in PUBLIC_RULES],
                "count": len(replacements),
                "replacements": replacements,
            }, f, indent=2)
    elif os.path.exists(out_redactions):
        # a stale list beside a non-public build would claim a redaction that
        # this build did not make
        os.remove(out_redactions)
    with open(out_md, "w", encoding="utf-8") as f:
        f.write(doc)

    # report
    greenfield_emitted = ctx["stats"]["greenfield_emitted"]

    part_report = []
    for p in parts:
        md = rendered[p["id"]]
        part_report.append(
            {
                "id": p["id"],
                "kind": p["kind"],
                "class": p["class"],
                "region_mode": p["region_mode"],
                "generator": (p.get("binding") or {}).get("generator"),
                "status": p.get("status"),
                "lines": md.count("\n") + 1,
                "sha256": hashlib.sha256(md.encode("utf-8")).hexdigest()[:16],
            }
        )

    begin_n = doc.count("MAN:BEGIN") + doc.count("MAN:APPEND")
    end_n = doc.count("MAN:END")
    bind_n = doc.count("MAN:BIND")
    report = {
        "schema": "dottalk.manual.assembly_report.v1",
        "assembler": ASSEMBLER_VERSION,
        "manifest": "tools/manualgen/manual_assembly_manifest.yaml",
        "build_utc": ctx["build_utc"],
        "commit": ctx["commit"],
        "python": ".".join(str(x) for x in sys.version_info[:3]),
        "output_md": path_label(out_md),
        "output_md_sha256": sha256_file(out_md),
        "total_lines": doc.count("\n") + 1,
        "anchor_balance": {
            "open": begin_n,
            "close": end_n,
            "bind": bind_n,
            "balanced": begin_n == end_n,
        },
        "ddict_source_state": ctx.get("ddict_source_state", "not-bound"),
        "public": bool(public),
        "public_redactions": len(replacements) if replacements is not None else None,
        "counts": {
            "parts": len(parts),
            "greenfield_generated": greenfield_emitted,
            "command_pages_bound": len(ctx.get("command_names", [])),
            "functions_harvested": len(ctx.get("function_names", [])),
            "diagrams_bound": ctx.get("diagram_count", 0),
            "figures_placed": ctx.get("figures_placed", 0),
            "figures_refused": len(ctx.get("figures_refused", [])),
            "headings": len(headings),
        },
        "parts": part_report,
        "figures_refused": ctx.get("figures_refused", []),
    }
    with open(out_report, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)

    print("assembled:", path_label(out_md))
    print("report   :", path_label(out_report))
    print("lines    :", report["total_lines"])
    print("anchors  :", report["anchor_balance"])
    print("counts   :", json.dumps(report["counts"]))
    for why in ctx.get("figures_refused", []):
        print("FIGURE REFUSED (MDO figure rule 4):", why, file=sys.stderr)
    if begin_n != end_n:
        print("WARNING: unbalanced MAN anchors", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    import argparse

    ap = argparse.ArgumentParser(description="Assemble the developer manual from the manifest.")
    ap.add_argument("--out-dir", default=None, help="output directory (default: generated/assembled)")
    ap.add_argument("--strict-ddict", action="store_true",
                    help="also require the DDICT feed's catalog inputs and producers to match by "
                         "content (FULLY_VERIFIED); default verifies the committed feed by its "
                         "artifact hashes")
    ap.add_argument("--public", action="store_true",
                    help="build for public download: redact workstation paths and the retired "
                         "host (see PUBLIC_RULES) and write public_redactions_v1.json beside "
                         "the output; sources are not changed")
    args = ap.parse_args()
    sys.exit(main(args.out_dir, args.strict_ddict, args.public))
