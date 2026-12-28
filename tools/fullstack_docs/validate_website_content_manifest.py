#!/usr/bin/env python3
"""Validate that the website content manifest classifies every MDX page once."""

from __future__ import annotations

import argparse
import re
import subprocess
from collections import Counter
from pathlib import Path

import yaml


CLASSES = {
    "generated",
    "derived",
    "maintained",
    "maintained_current",
    "reported",
    "static",
}

REQUIRED_PUBLICATION_GATES = {
    "content_inventory",
    "fullstack_publication_entry",
    "command_diagram",
    "function_catalog",
    "error_codes",
    "locales",
    "generated_pages",
    "section_inventory",
}


def page_path(value: object) -> str:
    if isinstance(value, str):
        return value
    if isinstance(value, dict) and isinstance(value.get("path"), str):
        return value["path"]
    raise ValueError(f"invalid page declaration: {value!r}")


def validate(manifest: Path, content_root: Path) -> list[str]:
    data = yaml.safe_load(manifest.read_text(encoding="utf-8")) or {}
    classes = data.get("classes")
    findings: list[str] = []
    if not isinstance(classes, dict):
        return ["manifest classes must be a mapping"]
    unknown_classes = sorted(set(classes) - CLASSES)
    missing_classes = sorted(CLASSES - set(classes))
    if unknown_classes:
        findings.append("unknown classes: " + ", ".join(unknown_classes))
    if missing_classes:
        findings.append("missing classes: " + ", ".join(missing_classes))

    declared: list[tuple[str, str]] = []
    for class_name, spec in classes.items():
        if not isinstance(spec, dict) or not isinstance(spec.get("pages"), list):
            findings.append(f"{class_name} pages must be a list")
            continue
        for value in spec["pages"]:
            try:
                declared.append((class_name, page_path(value)))
            except ValueError as exc:
                findings.append(str(exc))

    counts = Counter(path for _class_name, path in declared)
    duplicates = sorted(path for path, count in counts.items() if count != 1)
    if duplicates:
        findings.append("duplicate declarations: " + ", ".join(duplicates))

    # PRIVATE pages exist on the maintainer's disk and must NOT be published
    # (owner ruling 2026-12-04, OI-040). They are named here, in the tracked
    # manifest, rather than only in a per-clone exclude file, and they are
    # removed from the inventory before classification -- so a private page
    # can never also be declared in a class.
    private = data.get("private") or []
    if not isinstance(private, list):
        findings.append("private must be a list")
        private = []
    private_set = set()
    for value in private:
        try:
            private_set.add(page_path(value))
        except ValueError as exc:
            findings.append(str(exc))
    leaked = sorted(private_set & set(counts))
    if leaked:
        findings.append("private pages declared in a class: " + ", ".join(leaked))

    actual = {
        path.relative_to(content_root).as_posix()[:-4]
        for path in content_root.rglob("*.mdx")
    } - private_set
    declared_set = set(counts) - private_set
    missing = sorted(actual - declared_set)
    phantom = sorted(declared_set - actual)
    if missing:
        findings.append("pages missing from manifest: " + ", ".join(missing))
        note = unmerged_note(unmerged_declarations(manifest, missing), len(missing))
        if note:
            findings.append(note)
    if phantom:
        findings.append("manifest pages missing on disk: " + ", ".join(phantom))

    findings += validate_app_routes(data, content_root.parent, private_set, set(counts))

    measured = Counter(class_name for class_name, _path in declared)
    totals = data.get("totals") or {}
    for class_name in sorted(CLASSES):
        if totals.get(class_name) != measured[class_name]:
            findings.append(
                f"total {class_name}: declared {totals.get(class_name)!r} "
                f"!= measured {measured[class_name]}"
            )
    if totals.get("total") != len(declared):
        findings.append(
            f"total: declared {totals.get('total')!r} != measured {len(declared)}"
        )

    publication = data.get("publication_check")
    if not isinstance(publication, dict):
        findings.append("publication_check must be a mapping")
        return findings
    gates = publication.get("required_gates")
    if not isinstance(gates, list):
        findings.append("publication_check required_gates must be a list")
        return findings
    gate_ids: list[str] = []
    for gate in gates:
        if not isinstance(gate, dict) or not isinstance(gate.get("id"), str):
            findings.append(f"invalid publication gate: {gate!r}")
            continue
        gate_ids.append(gate["id"])
        if gate.get("mode") != "hard":
            findings.append(f"publication gate {gate['id']} must be hard")
    gate_counts = Counter(gate_ids)
    duplicate_gates = sorted(gate for gate, count in gate_counts.items() if count != 1)
    if duplicate_gates:
        findings.append("duplicate publication gates: " + ", ".join(duplicate_gates))
    missing_gates = sorted(REQUIRED_PUBLICATION_GATES - set(gate_ids))
    unknown_gates = sorted(set(gate_ids) - REQUIRED_PUBLICATION_GATES)
    if missing_gates:
        findings.append("missing publication gates: " + ", ".join(missing_gates))
    if unknown_gates:
        findings.append("unknown publication gates: " + ", ".join(unknown_gates))
    return findings


def _git(cwd: Path, *args: str) -> str | None:
    try:
        r = subprocess.run(["git", "-C", str(cwd), *args], capture_output=True, text=True,
                           encoding="utf-8", errors="replace", timeout=60, check=False)
    except (OSError, subprocess.SubprocessError):
        return None
    return r.stdout if r.returncode == 0 else None


def unmerged_declarations(manifest: Path, pages: list[str], limit: int = 5) -> dict[str, list[str]]:
    """Branches not merged into HEAD whose copy of the manifest declares a missing page.

    Full-stack run 5 (2026-12-19): the site merged twelve STEM pages while their
    manifest rows sat on an unpushed engine branch (claude/stem-topic), and this
    check said only "pages missing from manifest", which reads like a defect.
    Naming the branch turns it into an ordering fact with one fix: land it. One
    pickaxe search over every ref's history of the manifest, then the refs that
    contain those commits and are not merged into HEAD. Outside git (or on any git
    error) it returns {} and the finding stays as it was.
    """
    if not pages:
        return {}
    top = _git(manifest.parent, "rev-parse", "--show-toplevel")
    if not top:
        return {}
    top_dir = Path(top.strip())
    try:
        rel = manifest.resolve().relative_to(top_dir.resolve()).as_posix()
    except ValueError:
        return {}
    # POSIX ERE (git -G), not Python re: re.escape writes "\-", undefined in ERE.
    pattern = "|".join(re.sub(r"([.\[\](){}*+?|^$\\])", r"\\\1", p) for p in pages)
    commits = _git(top_dir, "log", "--all", "--format=%H", "-G", pattern, "--", rel)
    if not commits:
        return {}
    refs: list[str] = []
    for sha in commits.split()[:limit]:
        out = _git(top_dir, "for-each-ref", "--contains", sha, "--no-merged", "HEAD",
                   "--format=%(refname:short)", "refs/heads", "refs/remotes") or ""
        refs += [r for r in out.split() if r not in refs]
    found: dict[str, list[str]] = {}
    for ref in refs[:4 * limit]:
        text = _git(top_dir, "show", f"{ref}:{rel}") or ""
        try:
            declared = {page_path(v) for spec in ((yaml.safe_load(text) or {}).get("classes") or {}).values()
                        if isinstance(spec, dict) for v in (spec.get("pages") or [])}
        except (yaml.YAMLError, ValueError, AttributeError):
            continue
        hit = [p for p in pages if p in declared]
        if hit:
            found[ref] = hit
    return found


MAINLINES = ("development", "origin/development")


def unmerged_note(found: dict[str, list[str]], missing: int) -> str:
    """One finding that says WHY the pages are missing, or "" when no branch declares them."""
    if not found:
        return ""
    covered = len({p for pages in found.values() for p in pages})
    main = [r for r in found if r in MAINLINES]
    if main:
        return (f"{covered} of the {missing} missing page(s) are declared on {main[0]}, which "
                "this clone has not merged: sync it (tools/git/Sync-Development.ps1) and re-run")
    return (f"{covered} of the {missing} missing page(s) are declared only on unmerged "
            f"branch(es) {', '.join(found)}: the site landed ahead of the engine; land that "
            "branch (by PR) first")


LOCAL_ONLY_DIRS = ("reports", "retro", "lab", "portal")


def app_routes_on_disk(site_root: Path) -> set[str]:
    """Static app/**/page.tsx routes: pages written as code, not as MDX.

    Same rule as build_website_section_matrix.app_route_of: [dynamic] segments
    render content pages and are skipped, (group) segments are not in the URL,
    app/page.tsx is "/", and the site's local-only directories are skipped.
    """
    app = site_root / "app"
    out: set[str] = set()
    if not app.is_dir():
        return out
    for page in app.rglob("page.tsx"):
        parts = page.parent.relative_to(app).parts
        if any(s.startswith("[") for s in parts):
            continue
        parts = tuple(s for s in parts if not (s.startswith("(") and s.endswith(")")))
        route = "/".join(parts) if parts else "/"
        if route.split("/")[0] in LOCAL_ONLY_DIRS:
            continue
        out.add(route)
    return out


def validate_app_routes(data: dict, site_root: Path, private: set, mdx_declared: set) -> list[str]:
    """Every static app page.tsx declared exactly once under `app_routes:` (2026-12-10).

    Before this, the inventory walked content/**/*.mdx only, so the home page,
    /news, /products, /downloads and seventeen more had no classification and
    no row; /news went three months stale with nothing to say so.
    """
    findings: list[str] = []
    raw = data.get("app_routes")
    if raw is None:
        raw = []
    if not isinstance(raw, list):
        return ["app_routes must be a list"]
    declared: list[str] = []
    for value in raw:
        if not isinstance(value, dict) or not isinstance(value.get("path"), str):
            findings.append(f"invalid app_routes entry: {value!r}")
            continue
        if value.get("class") not in CLASSES:
            findings.append(f"app_routes {value['path']}: unknown class {value.get('class')!r}")
        declared.append(value["path"])
    counts = Counter(declared)
    dupes = sorted(r for r, n in counts.items() if n != 1)
    if dupes:
        findings.append("duplicate app_routes declarations: " + ", ".join(dupes))
    both = sorted(set(counts) & mdx_declared)
    if both:
        findings.append("routes declared both as content pages and app_routes: " + ", ".join(both))
    actual = app_routes_on_disk(site_root) - private
    missing = sorted(actual - set(counts))
    phantom = sorted(set(counts) - actual)
    if missing:
        findings.append("app routes missing from manifest app_routes: " + ", ".join(missing))
    if phantom:
        findings.append("manifest app_routes missing on disk: " + ", ".join(phantom))
    total = (data.get("totals") or {}).get("app_routes")
    if actual or total is not None:
        if total != len(declared):
            findings.append(f"total app_routes: declared {total!r} != measured {len(declared)}")
    return findings


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--content-root", type=Path, required=True)
    args = parser.parse_args()
    findings = validate(args.manifest.resolve(), args.content_root.resolve())
    if findings:
        print("website-content-manifest: FAIL")
        for finding in findings:
            print(f"  - {finding}")
        return 2
    data = yaml.safe_load(args.manifest.read_text(encoding="utf-8"))
    print(
        "website-content-manifest: PASS -- "
        f"{data['totals']['total']} content pages and "
        f"{len(data.get('app_routes') or [])} app routes classified exactly once"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
