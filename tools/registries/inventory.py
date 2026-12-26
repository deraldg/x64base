#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: registries
# layer: tool
# owns: labtalk/INVENTORY.md -- the one list of what the project has made besides the engine
# project: project.labtalk.campus
# lane: registries
# owner: member.derald
# status: candidate
# entry: python tools/registries/inventory.py --help
# invoked_by: manual, labtalk/registries/tests/test_inventory.py
"""inventory.py -- one list of what we have made, besides the engine.

Most of the list is already kept: lessons.d, labs.yaml, campus_buildings.yaml,
test_schemas.yaml, HOUSE_Apps and docs/cases. Those are read, never copied. Only
what they cannot hold is typed, in labtalk/registries/inventory.yaml.

MODES
  write   write labtalk/INVENTORY.md
          Not in a pull request about something else: two of those would change
          the same lines and conflict. Change inventory.yaml there, and rebuild
          the page in a pull request of its own once the others have merged.
  check   exit 1 if something was made and not listed, if a listed thing is gone,
          or if the page is not what `write` would make. With --project-files DIR
          it also compares the claude.ai project's shared folder with the list.

What `check` cannot see: claude.ai pages, skills and folders on Grimwood. Those carry the
date somebody last looked.
"""
from __future__ import annotations

import argparse
import csv
import subprocess
import sys
from collections import Counter
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[2]
REG = ROOT / "labtalk" / "registries"
PAGE = ROOT / "labtalk" / "INVENTORY.md"
SYSTEMS = "dottalkpp/data/systems"
PLACES = {"claude_page": "Pages on claude.ai",
          "claude_skill": "Skills saved in the Claude account",
          "project_files": "Files in the claude.ai project",
          "grimwood": "On Grimwood"}
COPIES = {"only": "**Not in GitHub**", "copy": "In the repository:", "build": "Made from",
          "backed_up": "Also on GitHub:"}


def load(name: str) -> dict:
    return yaml.safe_load((REG / name).read_text(encoding="utf-8"))


def tracked() -> set[str]:
    out = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z"], check=True,
                         capture_output=True).stdout.decode("utf-8")
    return set(filter(None, out.split("\0")))


def house_apps() -> list[dict]:
    path = ROOT / "dottalkpp" / "data" / "apps" / "HOUSE_Apps.csv"
    with path.open(encoding="utf-8-sig", newline="") as fh:
        return list(csv.DictReader(fh))


def places(row: dict) -> list[str]:
    where = row["where"]
    return where if isinstance(where, list) else [where]


def system_folder(text: str) -> str | None:
    """The folder under dottalkpp/data/systems that a path or sentence names."""
    if "systems/" not in text:
        return None
    return text.split("systems/", 1)[1].split("/")[0].split()[0].strip("();,")


def problems(inv: dict, files: set[str], project_files: Path | None = None) -> list[str]:
    out: list[str] = []
    rows = inv["systems"] + inv["outside"]
    for rid, n in Counter(r["id"] for r in rows).items():
        if n > 1:
            out.append(f"{rid}: the id is used {n} times")

    def exists(rel: str) -> bool:
        return rel in files or any(f.startswith(rel.rstrip("/") + "/") for f in files)

    # Every sample company or app folder is listed somewhere. Test fixtures are not products.
    listed = {system_folder(s["lives"]) for s in load("test_schemas.yaml")["schemas"] if s.get("lives")}
    listed |= {system_folder(a["Folder"]) for a in house_apps()}
    # The house copy's folder holds only a built, untracked database; datasets.yaml owns it.
    listed |= {system_folder(d["built_root"]) for d in load("datasets.yaml")["datasets"] if d.get("built_root")}
    for row in inv["systems"]:
        folder = system_folder(row["path"])
        if not exists(row["path"]):
            out.append(f"{row['id']}: {row['path']} is not in the repository")
        elif folder in listed:
            out.append(f"{row['id']}: {folder} now has a row in another registry; remove this one")
        listed.add(folder)
    folders = {f.split("/")[3] for f in files if f.startswith(SYSTEMS + "/") and f.count("/") > 3}
    for folder in sorted(folders - listed):
        if not folder.endswith("_fixture"):
            out.append(f"{SYSTEMS}/{folder}: made, but in no list")

    for row in inv["outside"]:
        rid, source = row["id"], row.get("source")
        if row["place"] not in PLACES or row["copy"] not in COPIES:
            out.append(f"{rid}: unknown place or copy")
            continue
        if (row["copy"] == "only") == bool(source):
            out.append(f"{rid}: `only` has no source, and everything else names one")
        elif row["copy"] in ("copy", "build"):
            if row.get("pending") and exists(source):
                out.append(f"{rid}: {source} has arrived; remove `pending`")
            elif not row.get("pending") and not exists(source):
                out.append(f"{rid}: its source {source} is not in the repository")

    if project_files is not None:
        here = {p.relative_to(project_files).as_posix() for p in project_files.rglob("*") if p.is_file()}
        # What people upload to the chat lands in uploads/; it is not something we made.
        here = {f for f in here if not f.startswith("uploads/")}
        claimed: set[str] = set()
        for row in inv["outside"]:
            if row["place"] != "project_files":
                continue
            for where in places(row):
                hit = {f for f in here if f == where or (where.endswith("/") and f.startswith(where))}
                if not hit:
                    out.append(f"{row['id']}: {where} is gone from the project's files")
                claimed |= hit
        out += [f"project file {f}: made, but in no list" for f in sorted(here - claimed)]
    return out


def arrival(pending: int | str) -> str:
    return f"pull request {pending}" if isinstance(pending, int) else f"branch {pending}"


def cell(text: object) -> str:
    return " ".join(str(text).split()).replace("|", "\\|")


def table(head: list[str], rows: list[list[object]]) -> list[str]:
    return ["| " + " | ".join(head) + " |", "|" + " --- |" * len(head),
            *("| " + " | ".join(cell(c) for c in r) + " |" for r in rows), ""]


def link(text: str, rel: str) -> str:
    """A link from labtalk/INVENTORY.md to a path relative to the repository root."""
    target = rel[len("labtalk/"):] if rel.startswith("labtalk/") else "../" + rel
    return f"[{text}]({target.replace(' ', '%20')})"


def render(inv: dict, files: set[str]) -> str:
    out = ["<!-- GENERATED by tools/registries/inventory.py. Do not edit; see \"Keeping it right\". -->", "",
           "# What we have built, besides the engine", "",
           "Everything stays where it is. This page says what there is and where to find it.", ""]

    at_risk = [r for r in inv["outside"] if r["copy"] == "only"]
    out += ["## Not in GitHub", "",
            "GitHub holds no copy of these. The backups on Grimwood were not looked at.", ""]
    for place, title in PLACES.items():
        names = [cell(r["name"]) for r in at_risk if r["place"] == place]
        if names:
            out.append(f"- **{title}:** " + "; ".join(names))
    out.append("")

    out += ["## Apps you can start", ""]
    out += table(["App", "What it is", "Start"],
                 [[a["Title"], a["About"], f"`.\\house_app.run.ps1 {a['App_ID']}`"] for a in house_apps()])

    measured = {s["id"]: s.get("measured") or {} for s in load("test_schemas_v1.json")["schemas"]}
    out += ["## Sample companies and databases", ""]
    rows = [[link(r["name"], r["path"]), r["what"], "", r["state"]] for r in inv["systems"]]
    for s in load("test_schemas.yaml")["schemas"]:
        if s.get("category") != "sample" and system_folder(s.get("lives", "")) is None:
            continue
        if s.get("copy_of") or s["id"].startswith("fixture."):
            continue
        m = measured.get(s["id"], {})
        size = f"{m['tables']} table{'s' * (m['tables'] != 1)}, {m['rows']:,} rows" if m.get("tables") and m.get("rows") else ""
        rows.append([s["name"], s["purpose"], size, s["category"]])
    out += table(["Name", "What it is for", "Size", "State or kind"], rows)

    lessons = load("lessons.yaml")["lessons"]
    proofs = load("proofs.yaml")["proofs"]
    states = Counter(x["status"] for x in lessons)
    out += ["## Lessons", "", f"{len(lessons)} lessons: "
            + ", ".join(f"{n} {s.replace('_', ' ')}" for s, n in states.most_common()) + ".", ""]
    rows = []
    for x in sorted(lessons, key=lambda x: (x["lane"], x["title"])):
        rel = "labtalk/" + x["path"]
        rows.append([link(x["title"], rel) if rel in files else x["title"], x["lane"],
                     x["status"].replace("_", " "), len(x.get("proofs") or [])])
    out += table(["Lesson", "For", "State", "Proofs"], rows)

    out += ["## Labs", ""]
    out += table(["Lab", "State"], [[x["title"], x["status"].replace("_", " ")] for x in load("labs.yaml")["labs"]])

    cases = [f for f in files if f.startswith("docs/cases/CASE_") and "FRAMEWORK" not in f]
    out += ["## Other teaching material", "",
            f"- {len(load('campus_buildings.yaml')['campus_buildings'])} campus buildings: "
            + link("campus_buildings.yaml", "labtalk/registries/campus_buildings.yaml"),
            f"- {len(proofs)} proofs, for the engine as well as the lessons: "
            + link("proofs.d", "labtalk/registries/proofs.d"),
            f"- {len(cases)} case studies: " + link("docs/cases", "docs/cases"),
            "- Science and maths needs, field by field: " + link("stem", "labtalk/stem"),
            "- Moodle connection and learning tool: " + link("lms", "labtalk/lms") + ", " + link("lti", "labtalk/lti"),
            "- Theses, maxims and inspirations: " + link("philosophy", "labtalk/philosophy"),
            "- Side projects and their owners: " + link("projects.yaml", "labtalk/registries/projects.yaml"), ""]

    out += ["## Kept outside this repository", ""]
    for place, title in PLACES.items():
        rows = []
        for r in inv["outside"]:
            if r["place"] != place:
                continue
            name = f"[{r['name']}]({r['where']})" if place == "claude_page" else r["name"]
            where = "" if place == "claude_page" else ", ".join(f"`{w}`" for w in places(r))
            origin = COPIES[r["copy"]]
            if r["copy"] != "only":
                src = r["source"]
                origin += " " + (src if r["copy"] == "backed_up" else f"`{src}`")
                if r.get("pending"):
                    origin += f" (arrives with {arrival(r['pending'])})"
            rows.append([name, r["what"], r["state"], *([where] if where else []), origin, r["checked"]])
        head = ["Name", "What it is", "State", *([] if place == "claude_page" else ["Where"]), "Other copy", "Looked at"]
        out += [f"### {title}", "", *table(head, rows)]
    out += ["The claude.ai pages open only for their owner.", "",
            "## Keeping it right", "",
            "A new lesson, lab, sample database or app goes in its own registry, as before, and appears here when the page",
            "is rebuilt. Anything kept outside the repository goes in "
            + link("inventory.yaml", "labtalk/registries/inventory.yaml") + ". Then:", "",
            "    python tools/registries/inventory.py write",
            "    python tools/registries/inventory.py check", "",
            "Rebuild the page in a pull request of its own, after the others have merged. Two pull requests that both rebuild",
            "it conflict.", "",
            "The check reports a sample company, app or project file that is in no list. It cannot see claude.ai pages, skills or",
            "folders on Grimwood, so those carry the date somebody last looked. Test fixtures are left out."]
    return "\n".join(out) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("mode", choices=["write", "check"])
    ap.add_argument("--project-files", type=Path, metavar="DIR",
                    help="the claude.ai project's shared folder, to compare with the list")
    args = ap.parse_args()
    inv, files = load("inventory.yaml"), tracked()
    if args.project_files and not args.project_files.is_dir():
        ap.error(f"{args.project_files} is not a folder")
    found = problems(inv, files, args.project_files)
    page = render(inv, files)
    if args.mode == "write":
        PAGE.write_text(page, encoding="utf-8", newline="\n")
        print(f"wrote {PAGE.relative_to(ROOT).as_posix()}")
    elif not PAGE.is_file() or PAGE.read_text(encoding="utf-8") != page:
        found.append("labtalk/INVENTORY.md is out of date; run the write mode")
    for line in found:
        print(f"  {line}")
    print(f"{len(found)} to fix" if found else "nothing missing")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
