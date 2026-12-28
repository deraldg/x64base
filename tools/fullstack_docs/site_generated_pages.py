#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: tool
# owns: the list of website pages and data files that an engine-tree generator writes, and running each one
# project: project.x64base.runtime
# lane: site_streamline
# owner: member.derald
# status: supported
"""site_generated_pages.py -- run every site generator that nothing else runs.

WHY THIS EXISTS (AIF-214, 2026-12-28). Each generator below already existed, and
no script called it. So its page aged in silence: the regression page listed 100
specs and the capability file counted 96 while the registry held 262, and the
Vocabulary Index was three terms behind. The full-stack run even produced the
right regression list, into its own log folder. Owner, the same day, of a figure
with the same fault: "it's calculatable".

  check   change nothing; exit 1 and name each output that is behind
  write   check each one, rewrite the ones that are behind, check again

  python tools/fullstack_docs/site_generated_pages.py check --site-root <site>
  python tools/fullstack_docs/site_generated_pages.py write --site-root <site> [--only id,id]

The full-stack run calls `write` in its glossary and catalogs stages, and
website_matrix_check.py calls `check` as the hard gate generated_pages. To add a
generator, add a row to GENERATORS. It needs a check form that changes nothing
and ignores a commit stamp, or every commit would read as drift.

Not here, because the run already has them: the command and function catalogs
(command_catalog_sync.py) and the authorities (site scripts/derive-*-authority.mjs).
"""
from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path
from typing import Callable, NamedTuple

ROOT = Path(__file__).resolve().parents[2]


class Generator(NamedTuple):
    id: str
    tool: str
    outputs: tuple[str, ...]                 # site paths, for the report and the tests
    check: Callable[[Path], list[str]]       # site root -> arguments after the tool
    write: Callable[[Path], list[str]]


REGRESSION_PAGE = "content/docs/engine/regression-and-proof-testing.mdx"
CAPABILITIES = "scripts/engine-capabilities-v1.json"
VOCABULARY = "content/docs/dev/coined-vocabulary-index.mdx"

GENERATORS = [
    Generator("regression-list", "tools/reports/regression_index.py", (REGRESSION_PAGE,),
              lambda s: ["--root", ".", "--check-mdx", str(s / REGRESSION_PAGE)],
              lambda s: ["--root", ".", "--write-mdx", str(s / REGRESSION_PAGE)]),
    Generator("capabilities", "tools/reports/engine_capabilities.py", (CAPABILITIES,),
              lambda s: ["--root", ".", "--check", str(s / CAPABILITIES)],
              lambda s: ["--root", ".", "--out", str(s / CAPABILITIES)]),
    Generator("vocabulary-index", "tools/fullstack_docs/glossary_sync.py", (VOCABULARY,),
              lambda s: ["check", "--source-root", ".", "--page", str(s / VOCABULARY)],
              lambda s: ["emit", "--source-root", ".", "--out", str(s / VOCABULARY)]),
    Generator("stem-pages", "tools/fullstack_docs/derive_stem_pages.py",
              ("content/docs/labtalk/stem.mdx", "content/docs/labtalk/stem/*.mdx"),
              lambda s: ["--site-root", str(s), "--check"],
              lambda s: ["--site-root", str(s)]),
    Generator("xbase-family", "tools/xbase_family/build_xbase_family.py",
              ("content/docs/engine/xbase-family.mdx", "diagrams/sources/xbase_family_v1.mmd"),
              lambda s: ["--check", "--site", str(s)],
              lambda s: ["--site", str(s)]),
]


def _run(root: Path, tool: str, args: list[str]) -> tuple[int, str]:
    p = subprocess.run([sys.executable, tool, *args], cwd=root, capture_output=True,
                       text=True, encoding="utf-8", errors="replace", check=False)
    return p.returncode, ((p.stdout or "") + (p.stderr or "")).strip()


def refresh(root: Path, site: Path, generators: list[Generator], write: bool,
            runner: Callable[[Path, str, list[str]], tuple[int, str]] = _run) -> dict[str, str]:
    """{generator id: CURRENT | BEHIND | REWRITTEN | FAILED}, printing one line for each."""
    result: dict[str, str] = {}
    for g in generators:
        rc, out = runner(root, g.tool, g.check(site))
        state = "CURRENT" if rc == 0 else "BEHIND"
        if rc != 0 and write:
            _, wrote = runner(root, g.tool, g.write(site))
            rc, out = runner(root, g.tool, g.check(site))
            state = "REWRITTEN" if rc == 0 else "FAILED"
            if rc != 0:
                out = wrote + "\n" + out
        result[g.id] = state
        print(f"{state:9} {g.id:17} {', '.join(g.outputs)}")
        if state in ("BEHIND", "FAILED"):
            for line in out.splitlines()[-4:]:
                print(f"            {line.strip()}")
    return result


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=("check", "write"))
    ap.add_argument("--site-root", required=True, type=Path, help="a checkout of the website source")
    ap.add_argument("--root", type=Path, default=ROOT, help="engine tree (default: this one)")
    ap.add_argument("--only", default="", help="comma list of generator ids")
    a = ap.parse_args(argv)
    known = {g.id for g in GENERATORS}
    only = {x.strip() for x in a.only.split(",") if x.strip()}
    if only - known:
        ap.error(f"unknown generator(s): {sorted(only - known)}; known: {sorted(known)}")
    site = a.site_root.resolve()
    if not (site / "content").is_dir():
        ap.error(f"{site}: not a website checkout (no content folder)")
    chosen = [g for g in GENERATORS if not only or g.id in only]
    res = refresh(a.root.resolve(), site, chosen, a.mode == "write")
    bad = [k for k, v in res.items() if v in ("BEHIND", "FAILED")]
    if "BEHIND" in res.values():
        print(f"  refresh: site_generated_pages.py write --site-root {site}; "
              "then commit the pages in the site tree")
    print("site-generated-pages: " + (f"FAIL -- {', '.join(bad)}" if bad else
          f"PASS ({len(res)} generators, {sum(v == 'REWRITTEN' for v in res.values())} rewritten)"))
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
