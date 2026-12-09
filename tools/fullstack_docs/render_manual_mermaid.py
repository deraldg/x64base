#!/usr/bin/env python3
"""render_manual_mermaid.py -- bring the manual's Mermaid renders up to date.

The manual shows a Mermaid diagram as an SVG render kept in
docs/manuals/assets/diagrams/rendered/ (check_diagram_matrix.MANUAL_RENDER_DIR).
There is one renderer, the pinned Mermaid CLI in the website tree
(x64base-site, diagrams/manifest.json "renderer"), so the manual and the site
draw a diagram the same way and nobody needs a second install.

For every promoted mermaid row of the attachment matrix that the manual shows:

  site asset named  -> copy the site's render and its .provenance.json sidecar.
                       The site renders it (npm run generate:diagrams); this
                       never re-renders a site diagram, so the two stay
                       byte-identical.
  no site asset     -> render the ccode source here with the site's CLI and
                       config, and write a sidecar of the same shape.

Then run check_diagram_matrix.py, which fails a render whose sidecar does not
match the current ccode source.

    python tools/fullstack_docs/render_manual_mermaid.py --site D:\\dev\\x64base-site
    python tools/fullstack_docs/render_manual_mermaid.py --site ... --check   # report only
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("check_diagram_matrix",
                                               HERE / "check_diagram_matrix.py")
cdm = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(cdm)


def sha(p: Path) -> str:
    return hashlib.sha256(p.read_bytes()).hexdigest()


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    ap.add_argument("--engine", default=".")
    ap.add_argument("--site", required=True)
    ap.add_argument("--check", action="store_true", help="report, change nothing")
    a = ap.parse_args(argv)
    root, site = Path(a.engine).resolve(), Path(a.site).resolve()
    manifest = json.loads((site / "diagrams" / "manifest.json").read_text(encoding="utf-8"))
    renderer = manifest["renderer"]
    cli = site / "node_modules" / "@mermaid-js" / "mermaid-cli" / "src" / "cli.js"
    out_dir = root / cdm.MANUAL_RENDER_DIR
    changed = 0
    for r in cdm.read_rows(root):
        if r["review_status"].strip() != "promoted" or r["source_kind"].strip() != "mermaid":
            continue
        if not cdm.manual_targets(r):
            continue
        dest = root / cdm.manual_asset(r)
        src = root / cdm.split_list(r["source_asset_path"])[0]
        assets = cdm.split_list(r["site_asset_path"])
        if assets:
            s_svg = site / assets[0]
            s_side = s_svg.with_name(s_svg.name + ".provenance.json")
            same = (dest.exists() and dest.read_bytes() == s_svg.read_bytes()
                    and dest.with_name(dest.name + ".provenance.json").exists())
            if same:
                continue
            print("copy   %s <- site %s" % (dest.relative_to(root).as_posix(), assets[0]))
            if not a.check:
                out_dir.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(s_svg, dest)
                shutil.copyfile(s_side, dest.with_name(dest.name + ".provenance.json"))
            changed += 1
            continue
        side = dest.with_name(dest.name + ".provenance.json")
        if dest.exists() and side.exists():
            prov = json.loads(side.read_text(encoding="utf-8"))
            if prov.get("source_sha256") in cdm.sha_variants(src):
                continue
        print("render %s <- %s" % (dest.relative_to(root).as_posix(),
                                   src.relative_to(root).as_posix()))
        changed += 1
        if a.check:
            continue
        out_dir.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory() as tmp:
            tmp_out = Path(tmp) / dest.name
            subprocess.run(["node", str(cli), "--input", str(src), "--output", str(tmp_out),
                            "--configFile", str(site / renderer["config"]),
                            "--backgroundColor", "transparent"], check=True, cwd=str(site))
            shutil.copyfile(tmp_out, dest)
        side.write_text(json.dumps({
            "schema_version": 1,
            "diagram_id": r["diagram_id"],
            "path": dest.relative_to(root).as_posix(),
            "derived_from": [src.relative_to(root).as_posix()],
            "upstream_authority": "ccode:" + src.relative_to(root).as_posix(),
            "generator": "%s@%s" % (renderer["package"], renderer["version"]),
            "generator_config": "x64base-site:" + renderer["config"],
            "source_sha256": sha(src),
            "output_sha256": sha(dest),
            "truth_status": "source-derived",
            "review_status": "reviewed",
        }, indent=2) + "\n", encoding="utf-8")
    print("manual renders: %d %s" % (changed, "out of date" if a.check else "updated"))
    return 1 if (a.check and changed) else 0


if __name__ == "__main__":
    sys.exit(main())
