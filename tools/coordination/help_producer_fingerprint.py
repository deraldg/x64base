#!/usr/bin/env python3
"""Content fingerprint of what the HELP store is built FROM, recorded beside the store.

WHY. help_build_order_check.py asks the clock: "store newer than exe". That rule
is sound and over-conservative. A relink that changes no source (another lane's
build, a check script) makes the exe newer than the store, and the rule then
says the store is stale when nothing it is made from has changed. Recorded as
the gold extension in docs/maintenance/AIF132_AI_PORTAL_FEED_HARDENING_LANE_V1.md
("Executable matrix freshness gate") and in DOCFLUSH-20260825-001's Phase 8
entry preflight: "the efficient target is a content-addressed HELP-producer
fingerprint". Run 4 (2026-12-19) hit it: the owner's check relinked
dottalkpp.exe two minutes after a correct store was built.

WHAT IS HASHED. Exactly the files the store's producer reads, and nothing else:

  - CMDHELP BUILD . src include bindings mines every C/C++ source and header
    under those roots (src/help/helpdata_source_miner.cpp: has_source_extension,
    is_skipped_dir, is_skipped_source_file). The same selection is replicated
    here and the test pins it.
  - CMDHELP BUILD LEGACY writes from the catalogs compiled into the exe
    (include/dotref.hpp, foxref.hpp, edref.hpp). They sit under include/, so
    they are in the walk already.
  - The generator itself (src/help/**, src/cli/cmdhelp.*, the bridge) is under
    src/, so a change to HOW the store is built changes the fingerprint too.

Only files git TRACKS count, inside a git work tree (tracked_files): the store is built
from a clean worktree, so a local untracked file cannot be one of its inputs.
Outside a work tree (a tarball, the tests' scratch trees) every file on disk counts.

Text is hashed as git stores it (CRLF read as LF), so a Windows checkout of the
same commit gives the same fingerprint. This is deliberately the SOUND version:
any edit to a mined file changes it, even an edit that changes no usage
contract. It never passes a store whose inputs moved; it only stops a relink
with no source change from reading as stale.

THE RECORD. `stamp` writes dottalkpp/data/help/HELP_PRODUCER_FINGERPRINT.json
right after a rebuild: the inputs fingerprint, the file count, and a hash of
the store files themselves. It refuses to stamp unless the clock rule holds at
that moment (store newer than exe, exe newer than every mined input), so a
stamp records a build that was correct when it was made. `check` recomputes
both hashes. A match means the store is the one built from these inputs,
whatever the exe's mtime now says.

  $py12 tools\\coordination\\help_producer_fingerprint.py stamp
  $py12 tools\\coordination\\help_producer_fingerprint.py check   (exit 0 match, 1 differ, 2 no record)
"""
import argparse
import datetime
import hashlib
import json
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve()
ROOT = HERE.parents[2]
HELP_REL = "dottalkpp/data/help"
RECORD_NAME = "HELP_PRODUCER_FINGERPRINT.json"
SCHEMA = "dottalk.help.producer_fingerprint.v1"
EXE_REL = "build/src/Release/dottalkpp.exe"

# The roots CMDHELP BUILD is run over (docpush recipe: CMDHELP BUILD . src include bindings).
MINED_ROOTS = ("src", "include", "bindings")
# helpdata_source_miner.cpp has_source_extension
SOURCE_EXT = {".CPP", ".HPP", ".H", ".CC", ".CXX", ".C"}
# helpdata_source_miner.cpp is_skipped_dir
SKIP_DIRS = {
    ".GIT", ".HG", ".SVN", ".VS", ".VSCODE",
    "BUILD", "BUILDS", "OUT", "BIN", "OBJ",
    "DEBUG", "RELEASE", "RELWITHDEBINFO", "MINSIZEREL",
    "X64", "X86", "X32",
    "CMAKEFILES", "CMAKEFILESTMP",
    "VCPKG_INSTALLED", "NODE_MODULES",
    "DOCS", "PATCHES", "TESTS", "FIXTURES",
    "MINER_FIXTURE", "HELPDATA_SMOKE_OUT", "BRIDGE_OUT",
    "GENERATED", "AUTOGEN", "TMP", "TEMP",
}
SKIP_FILES = {"CMAKECXXCOMPILERID.CPP", "CMAKECXXCOMPILERABI.CPP",
              "CMAKECXXCOMPILERID.C", "CMAKECXXCOMPILERABI.C"}
# The store files hashed into the record: every table and memo directly in the
# help folder (the V32 copies in subfolders are not what the checks read).
STORE_EXT = {".DBF", ".DBT"}


def skipped_file(name: str) -> bool:
    n = name.upper()
    return n in SKIP_FILES or "_AUTOGEN" in n or n.startswith("MOC_") or n.startswith("QRC_")


def tracked_files(root: pathlib.Path):
    """The mined roots' files git tracks, as posix paths; None outside a git work tree.

    The store is built from a clean worktree of a commit, so only TRACKED files
    can be inputs to the committed store. Counting whatever sits on disk let a
    working clone's local files (another lane's untracked source, a scratch
    .cpp) turn a correct store into DIFFER (run 4, 2026-12-19).
    """
    try:
        r = subprocess.run(["git", "-C", str(root), "ls-files", "-z", "--", *MINED_ROOTS],
                           capture_output=True, timeout=60)
    except (OSError, subprocess.SubprocessError):
        return None
    if r.returncode != 0:
        return None
    return {p for p in r.stdout.decode("utf-8", "replace").split("\0") if p}


def mined_files(root: pathlib.Path, tracked="auto") -> list[pathlib.Path]:
    """The files CMDHELP BUILD . src include bindings reads, in a stable order.

    Inside a git work tree only tracked files count (see tracked_files); pass
    tracked=None to take every file on disk, as the miner itself does.
    """
    if tracked == "auto":
        tracked = tracked_files(root)
    out = []
    for top in MINED_ROOTS:
        base = root / top
        if not base.is_dir():
            continue
        stack = [base]
        while stack:
            d = stack.pop()
            for p in d.iterdir():
                if p.is_dir():
                    if p.name.upper() not in SKIP_DIRS and not p.is_symlink():
                        stack.append(p)
                elif p.suffix.upper() in SOURCE_EXT and not skipped_file(p.name):
                    if tracked is None or p.relative_to(root).as_posix() in tracked:
                        out.append(p)
    return sorted(out, key=lambda p: p.relative_to(root).as_posix())


def text_bytes(path: pathlib.Path) -> bytes:
    data = path.read_bytes()
    return data if b"\0" in data else data.replace(b"\r\n", b"\n")


def inputs_fingerprint(root: pathlib.Path) -> tuple[str, int]:
    h = hashlib.sha256()
    files = mined_files(root)
    for p in files:
        rel = p.relative_to(root).as_posix().encode("utf-8")
        body = text_bytes(p)
        h.update(rel + b"\0" + str(len(body)).encode() + b"\0" + body)
    return h.hexdigest(), len(files)


def store_files(help_dir: pathlib.Path) -> list[pathlib.Path]:
    return sorted((p for p in help_dir.iterdir()
                   if p.is_file() and p.suffix.upper() in STORE_EXT),
                  key=lambda p: p.name.upper())


def store_fingerprint(help_dir: pathlib.Path) -> str:
    h = hashlib.sha256()
    for p in store_files(help_dir):
        body = p.read_bytes()
        h.update(p.name.upper().encode() + b"\0" + str(len(body)).encode() + b"\0" + body)
    return h.hexdigest()


def build_folder_mentions(root: pathlib.Path, help_dir: pathlib.Path) -> dict:
    """Store files that spell out the folder the store was built in, with counts.

    The store records source locations as the roots were passed. An absolute
    root leaks the build folder into tracked data and makes the store differ
    from one folder to the next (2026-12-17 to 12-19, three rebuilds)."""
    spellings = {root.as_posix().lower().encode(), str(root).lower().encode()}
    found = {}
    for p in store_files(help_dir):
        low = p.read_bytes().lower()
        n = sum(low.count(s) for s in spellings)
        if n:
            found[p.name] = n
    return found


def newest_mtime(paths) -> float:
    return max((p.stat().st_mtime for p in paths), default=0.0)


def record_path(help_dir: pathlib.Path) -> pathlib.Path:
    return help_dir / RECORD_NAME


def read_record(help_dir: pathlib.Path):
    p = record_path(help_dir)
    if not p.is_file():
        return None
    rec = json.loads(p.read_text(encoding="utf-8"))
    if rec.get("schema") != SCHEMA:
        raise ValueError("unexpected fingerprint schema: %r" % rec.get("schema"))
    return rec


def compare(root: pathlib.Path, help_dir: pathlib.Path) -> tuple[str, str]:
    """('MATCH'|'DIFFER'|'NONE', detail)."""
    try:
        rec = read_record(help_dir)
    except (ValueError, OSError) as e:
        return "DIFFER", "fingerprint record unreadable: %s" % e
    if rec is None:
        return "NONE", "no %s beside the store" % RECORD_NAME
    inputs, count = inputs_fingerprint(root)
    store = store_fingerprint(help_dir)
    if store != rec.get("store_sha256"):
        return "DIFFER", "the store changed after it was stamped (%s)" % rec.get("stamped_at_utc")
    if inputs != rec.get("inputs_sha256"):
        return "DIFFER", ("the producer inputs changed since the store was built "
                          "(%d mined files now, %s then)" % (count, rec.get("inputs_files")))
    return "MATCH", ("inputs %s.. over %d mined files and the store both match the "
                     "record of %s" % (inputs[:12], count, rec.get("stamped_at_utc")))


def stamp(root: pathlib.Path, help_dir: pathlib.Path, exe: pathlib.Path, now=None) -> dict:
    """Record the fingerprint of a store that is correct by the clock right now."""
    if not exe.is_file():
        raise ValueError("no exe at %s: stamp records a build, and there is none" % exe)
    files = mined_files(root)
    stores = [p for p in store_files(help_dir) if p.name.upper() in
              ("HELP_LINE.DBF", "HELP_TOPIC.DBF", "COMMANDS.DBF", "CMD_ARGS.DBF")]
    if len(stores) < 4:
        raise ValueError("the store is incomplete in %s" % help_dir)
    exe_t = exe.stat().st_mtime
    if newest_mtime(files) > exe_t:
        late = max(files, key=lambda p: p.stat().st_mtime)
        raise ValueError("refusing to stamp: %s is newer than the exe, so the store may "
                         "have been built from older code" % late.relative_to(root).as_posix())
    if min(p.stat().st_mtime for p in stores) < exe_t:
        raise ValueError("refusing to stamp: the store predates the exe; rebuild it first "
                         "(CMDHELP BUILD LEGACY, then CMDHELP BUILD . src include bindings)")
    leaked = build_folder_mentions(root, help_dir)
    if leaked:
        raise ValueError("refusing to stamp: the store names its build folder %s (%s); rebuild "
                         "with roots relative to dottalkpp/data, as ../../src ../../include "
                         "../../bindings" % (root.as_posix(), ", ".join(
                             "%s x%d" % kv for kv in sorted(leaked.items()))))
    inputs, count = inputs_fingerprint(root)
    rec = {
        "schema": SCHEMA,
        "stamped_at_utc": (now or datetime.datetime.now(datetime.timezone.utc)).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "mined_roots": list(MINED_ROOTS),
        "inputs_files": count,
        "inputs_sha256": inputs,
        "store_sha256": store_fingerprint(help_dir),
        "rule": "tracked files only (git ls-files); text hashed as git stores it; mined-file selection mirrors "
                "src/help/helpdata_source_miner.cpp",
    }
    record_path(help_dir).write_text(json.dumps(rec, indent=2) + "\n", encoding="utf-8", newline="\n")
    return rec


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=["stamp", "check"])
    ap.add_argument("--root", default=str(ROOT))
    ap.add_argument("--store", default=None, help="help store folder (default %s)" % HELP_REL)
    ap.add_argument("--exe", default=EXE_REL)
    a = ap.parse_args(argv)
    root = pathlib.Path(a.root).resolve()
    help_dir = pathlib.Path(a.store) if a.store else root / HELP_REL
    if not help_dir.is_absolute():
        help_dir = root / help_dir
    exe = pathlib.Path(a.exe)
    if not exe.is_absolute():
        exe = root / exe
    if a.mode == "stamp":
        try:
            rec = stamp(root, help_dir, exe)
        except ValueError as e:
            print("help-producer-fingerprint: REFUSED -- %s" % e)
            return 1
        print("help-producer-fingerprint: STAMPED -- inputs %s over %d files, store %s"
              % (rec["inputs_sha256"][:12], rec["inputs_files"], rec["store_sha256"][:12]))
        return 0
    verdict, detail = compare(root, help_dir)
    print("help-producer-fingerprint: %s -- %s" % (verdict, detail))
    return {"MATCH": 0, "DIFFER": 1, "NONE": 2}[verdict]


if __name__ == "__main__":
    sys.exit(main())
