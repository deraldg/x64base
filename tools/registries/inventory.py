#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: registries
# layer: tool
# owns: labtalk/INVENTORY.md -- the one catalog of what the project has made: versions, apps, tools, manuals, protocols, teaching
# project: project.labtalk.campus
# lane: registries
# owner: member.derald
# status: candidate
# entry: python tools/registries/inventory.py --help
# invoked_by: manual, labtalk/registries/tests/test_inventory.py
"""inventory.py -- one catalog of what we have made.

Most of it is already kept somewhere: lessons.d, labs.yaml, campus_buildings.yaml,
test_schemas.yaml, HOUSE_Apps, docs/cases, portal.yaml (launchers), projects.yaml, the
build matrix, the script headers, the manuals and the contract registry. Those are read,
never copied. Only what they cannot hold is typed, in labtalk/registries/inventory.yaml.
Where one of those lists is itself behind, the page says so; this tool does not fix it.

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
import json
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "selfdoc"))
import durable_scripts  # noqa: E402

REG = ROOT / "labtalk" / "registries"
PAGE = ROOT / "labtalk" / "INVENTORY.md"
SYSTEMS = "dottalkpp/data/systems"
CONTRACTS = "docs/contracts/CONTRACT_REGISTRY_V1.md"
BUILDS = "dottalkpp/data/scripts/metadata/SYSBUILDMX_IMPORT_v1.csv"
BUILDS_DOC = "docs/maintenance/X64BASE_BUILD_MATRIX_V1.md"
PLACES = {"claude_page": "Pages on claude.ai",
          "claude_skill": "Skills saved in the Claude account",
          "project_files": "Files in the claude.ai project",
          "grimwood": "On Grimwood"}
COPIES = {"only": "**Not in GitHub**", "copy": "In the repository:", "build": "Made from",
          "backed_up": "Also on GitHub:", "picture": "Pictures of"}


def load(name: str) -> dict:
    return yaml.safe_load((REG / name).read_text(encoding="utf-8"))


def tracked() -> set[str]:
    out = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z"], check=True,
                         capture_output=True).stdout.decode("utf-8")
    return set(filter(None, out.split("\0")))


def text(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def rows_of(rel: str) -> list[dict]:
    with (ROOT / rel).open(encoding="utf-8-sig", newline="") as fh:
        return list(csv.DictReader(fh))


def house_apps() -> list[dict]:
    return rows_of("dottalkpp/data/apps/HOUSE_Apps.csv")


def launchers(section: str) -> list[dict]:
    """The rows of one launcher section of portal.yaml, each with the command that starts it."""
    items = next(s for s in load("portal.yaml")["sections"] if s["id"] == section)["items"]
    out = []
    for item in items:
        script = (item.get("path") or item["script"]).removeprefix("../")
        start = "./" + script if script.endswith(".sh") else ".\\" + script.replace("/", "\\")
        out.append({"label": item["label"], "script": script, "args": item.get("arguments", []),
                    "start": " ".join([start, *item.get("arguments", [])])})
    return out


def header(rel: str) -> dict[str, str]:
    """The fields of a script's @dottalk.file header; a field may run on over indented lines."""
    fields: dict[str, str] = {}
    lines = iter(text(rel).splitlines()[:60])
    if not any(line.startswith("# @dottalk.file") for line in lines):
        return fields
    key = ""
    for line in lines:
        if found := re.match(r"# ([a-z_]+):\s*(.*)$", line):
            key = found.group(1)
            fields[key] = found.group(2).strip()
        elif key and re.match(r"#\s{3,}\S", line):
            fields[key] += " " + line[1:].strip()
        else:
            break
    return fields


def heading(rel: str) -> str:
    return re.search(r"^# (.+)$", text(rel), re.M).group(1).strip()


def status(rel: str) -> str:
    found = re.search(r"^status:\s*([A-Za-z_-]+)", text(rel), re.M | re.I)
    return found.group(1).replace("_", " ").replace("-", " ").lower() if found else "not stated"


def contracts(files: set[str]) -> tuple[list[tuple[str, str, str]], list[str]]:
    """(name, evidence, file) for each registered contract, and the contracts nobody registered."""
    registry = text(CONTRACTS)
    section = registry.split("## Active Contracts", 1)[1].split("\n## ", 1)[0]
    rows = []
    for line in section.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) != 5 or cells[0] == "Contract" or cells[0].startswith("---"):
            continue
        source = next((p for p in re.findall(r"`([^`]+)`", cells[4]) if p in files), "")
        rows.append((cells[0], cells[2].replace("**", ""), source))
    # The CONTRACT_* files run the registry itself; they are not contracts.
    loose = sorted(f for f in files if re.fullmatch(r"docs/contracts/(?!CONTRACT_|README)[^/]+\.md", f)
                   and f not in registry)
    return rows, loose


def builds() -> tuple[list[list[str]], list[str]]:
    """What the build matrix says of each edition, and the presets it does not name."""
    matrix = rows_of(BUILDS)
    out = []
    for product in ("LEAN", "PROFESSIONAL", "EDUCATIONAL", "DEVELOPMENT"):
        def named(*states: str) -> str:
            return ", ".join(dict.fromkeys(r["PRESET"] for r in matrix if r["PRODUCT"] == product
                                           and r["STATE"] in states and r["PRESET"] != "(none)")) or "none"
        out.append([product.capitalize(), named("running", "configured"), named("unrun", "dead")])
    known = {word for r in matrix for word in re.split(r"[ ;()+]+", r["PRESET"])}
    presets = json.loads(text("CMakePresets.json"))["configurePresets"]
    return out, [p["name"] for p in presets if not p.get("hidden") and p["name"] not in known]


def places(row: dict) -> list[str]:
    where = row["where"]
    return where if isinstance(where, list) else [where]


def system_folder(where: str) -> str | None:
    """The folder under dottalkpp/data/systems that a path or sentence names."""
    if "systems/" not in where:
        return None
    return where.split("systems/", 1)[1].split("/")[0].split()[0].strip("();,")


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

    registry = text(CONTRACTS)
    for gap in inv["gaps"]:
        if gap["doc"] not in files:
            out.append(f"gap {gap['name']}: {gap['doc']} is not in the repository")
        elif gap["doc"] in registry:
            out.append(f"gap {gap['name']}: {CONTRACTS} lists it now; remove the gap")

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


def cell(value: object) -> str:
    return " ".join(str(value).split()).replace("|", "\\|")


def table(head: list[str], rows: list[list[object]]) -> list[str]:
    return ["| " + " | ".join(head) + " |", "|" + " --- |" * len(head),
            *("| " + " | ".join(cell(c) for c in r) + " |" for r in rows), ""]


def link(label: str, rel: str) -> str:
    """A link from labtalk/INVENTORY.md to a path relative to the repository root."""
    target = rel[len("labtalk/"):] if rel.startswith("labtalk/") else "../" + rel
    return f"[{label}]({target.replace(' ', '%20')})"


OTHER_LISTS = [
    ("Where to look for anything, by question", "labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md"),
    ("Every line of work, with its design papers", "docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md"),
    ("What to work on next", "coordination/DEV_QUEUE.csv"),
    ("Diagrams, and which copy is the master", "docs/manuals/assets/diagrams/diagram_attachment_matrix_v1.csv"),
    ("Tables the project keeps about itself", "labtalk/registries/dogfood_tables.csv"),
    ("Website pages and sections", "docs/maintenance/lanes/full_stack_documentation/WEBSITE_SECTION_MATRIX_V1.md"),
    ("House words", "labtalk/ai_portal/AI_GLOSSARY_V1.md"),
    ("AI skills and helpers", "labtalk/registries/apps.yaml"),
]


def versions() -> list[str]:
    out = ["## Versions of DotTalk++", "", "### Ways to run it", "",
           "From " + link("portal.yaml", "labtalk/registries/portal.yaml") + ". The apps above are left out.", ""]
    ways = [r for r in launchers("portal.launchers")
            if r["script"] != "house_app.run.ps1" and r["start"] != ".\\cascade_app.run.ps1"]
    # The server section also has status, stop and restart rows; one row a server is enough here.
    idle = {"status", "-status", "stop", "restart"}
    servers = [r for r in launchers("portal.launchers.servers") if not idle & {a.lower() for a in r["args"]}]
    out += table(["What starts", "Start"], [[r["label"], f"`{r['start']}`"] for r in ways])
    out += ["### Servers", ""]
    out += table(["Server", "Start"], [[r["label"].split(" - start")[0], f"`{r['start']}`"] for r in servers])
    rows, missing = builds()
    day = re.search(r"^Measured: (\S+)", text(BUILDS_DOC), re.M).group(1)
    out += ["### Editions", "",
            "From the " + link("build matrix", BUILDS) + f", which was measured by hand on {day} "
            + "(" + link("how to read it", BUILDS_DOC) + "). What each edition carries: "
            + link("config/package", "config/package") + ".", ""]
    out += table(["Edition", "Builds in use", "Defined, but nothing runs them"], rows)
    if missing:
        out += ["**Behind:** the matrix does not name these build presets: "
                + ", ".join(f"`{m}`" for m in missing) + ".", ""]
    return out


def tools(files: set[str]) -> list[str]:
    shown = {r["script"] for name in ("portal.launchers", "portal.launchers.servers") for r in launchers(name)}
    main = [(f, header(f)) for f in sorted(files) if "/" not in f and f.endswith((".ps1", ".sh", ".py"))]
    rows = [[f"`{f}`", h["owns"], h.get("status", "")] for f, h in main
            if h.get("owns") and h.get("status") != "retired" and f not in shown]
    out = ["## Tools", "", "### Main scripts", "",
           "What each one's own header says. Retired scripts, and those already shown above, are left out.", ""]
    out += table(["Script", "What it does", "State"], rows)
    lasting = [r for r in durable_scripts.measure(ROOT)["rows"] if r["durable"]]
    total, known = Counter(), Counter()
    for r in lasting:
        parts = r["path"].split("/")
        if parts[0] == "tools":
            group = "/".join(parts[:2]) if len(parts) > 2 else "tools"
        else:
            group = "main folder" if len(parts) == 1 else "everywhere else"
        total[group] += 1
        known[group] += r["has_banner"]
    out += ["### All scripts that last", "",
            "A script lasts when a check, a scheduled task, a rule book or several other files name it",
            "(" + link("the rule", "tools/selfdoc/durable_scripts.py") + "). Its header says what it does and who runs it.",
            f"**Behind:** {len(lasting) - sum(known.values())} of {len(lasting)} have no header yet.", ""]
    last = {"main folder": 1, "everywhere else": 2}
    out += table(["Folder", "Scripts", "With a header"],
                 [[g if g in last else f"`{g}`", total[g], known[g]]
                  for g in sorted(total, key=lambda g: (last.get(g, 0), g))])
    return out


def manuals(files: set[str]) -> list[str]:
    def chapters(folder: str) -> list[str]:
        return sorted(f for f in files if re.fullmatch(re.escape(folder) + r"/(?!README)[^/]+\.md", f))
    user, dev = chapters("docs/manuals/user"), chapters("docs/manuals/developer/dev")
    out = ["## Manuals", "",
           "- Student manual: " + link("cover page", "docs/manuals/student/README.md")
           + ("" if chapters("docs/manuals/student") else ", no chapters yet"),
           "- Command reference: " + link("command_reference", "docs/manuals/command_reference"), "",
           f"### User manual, {len(user)} chapters", ""]
    out += table(["Chapter", "State"], [[link(heading(f), f), status(f)] for f in user])
    out += [f"### Developer manual, {len(dev)} chapters", "",
            "A \"stub external authority\" chapter is short and points to the document that rules.", ""]
    return out + table(["Chapter", "State"], [[link(heading(f), f), status(f)] for f in dev])


def protocols(inv: dict, files: set[str]) -> list[str]:
    rows, loose = contracts(files)
    out = ["## Protocols and rules", "", "From the " + link("contract registry", CONTRACTS) + ".", ""]
    out += table(["Contract", "Evidence"], [[link(n, src) if src else n, ev] for n, ev, src in rows])
    behind = [(heading(f), f) for f in loose] + [(g["name"], g["doc"]) for g in inv["gaps"]]
    if behind:
        out += ["**Behind:** these exist too, and the registry does not list them:", "",
                *(f"- {link(cell(name), rel)}" for name, rel in behind), ""]
    seeds = load("ai_portal.yaml")["context_seeds"]
    return out + [f"AI helpers also start from {len(seeds)} seeds, listed in "
                  + link("ai_portal.yaml", "labtalk/registries/ai_portal.yaml") + ".", ""]


def render(inv: dict, files: set[str]) -> str:
    out = ["<!-- GENERATED by tools/registries/inventory.py. Do not edit; see \"Keeping it right\". -->", "",
           "# What we have built, and where it is", "",
           "Everything stays where it is. This page is the one catalog: it says what there is and where to find it.",
           "It reads the lists that already exist, and says so where one of them is behind.", ""]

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

    out += versions() + tools(files) + manuals(files) + protocols(inv, files)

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
            ""]
    out += ["## Projects", "", "From " + link("projects.yaml", "labtalk/registries/projects.yaml") + ".", ""]
    out += table(["Project", "State"],
                 [[p["name"], p["status"].replace("_", " ")] for p in load("projects.yaml")["projects"]])
    out += ["## Lists of other things", "",
            *(f"- {what}: " + link(rel.rsplit("/", 1)[1], rel) for what, rel in OTHER_LISTS), ""]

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
                origin += " " + (src if r["copy"] in ("backed_up", "picture") else f"`{src}`")
                if r.get("pending"):
                    origin += f" (arrives with {arrival(r['pending'])})"
            rows.append([name, r["what"], r["state"], *([where] if where else []), origin, r["checked"]])
        head = ["Name", "What it is", "State", *([] if place == "claude_page" else ["Where"]), "Other copy", "Looked at"]
        out += [f"### {title}", "", *table(head, rows)]
    out += ["The claude.ai pages open only for their owner.", "",
            "## Keeping it right", "",
            "A new lesson, tool, manual page, protocol or app goes in its own list, as before, and appears here when the page",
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
