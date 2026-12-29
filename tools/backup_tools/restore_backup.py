#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: backup
# layer: tool
# owns: getting files back out of the nightly backups, and PASS.BACKUP.RESTORE, the monthly proof that it works
# project: project.x64base.runtime
# lane: AIF-190
# owner: member.derald
# status: candidate
# entry: python tools/backup_tools/restore_backup.py list | get | all | test
# invoked_by: the owner; tools/passes/run_passes.py (PASS.BACKUP.RESTORE)
"""restore_backup.py -- get files back from a nightly backup.

    list                                          the backups, newest first, and whether each is whole
    get dottalkpp/data/metadata/bbs/SYSPOST.dbf --to D:/restored
                                                  one file, with its memo and index files
    get dottalkpp/data/metadata/bbs --to D:/restored
                                                  one folder
    all --to D:/restored                          everything: the repositories, the files that are
                                                  not in git, the runtime data, the app state
    test                                          the monthly test (below)

Options: --stamp 20261225-210004 picks a backup (default: the newest whole one);
--root E:/backup/grimwood reads another copy.

IT NEVER WRITES OVER LIVE FILES. --to must be a new or empty folder outside every live
folder (live_links.live_roots). Copy what you need from there by hand.

Every archive is compared with the SHA-256 in MANIFEST.json before it is opened, and each
extracted file with the CRC in its zip.

THE TEST restores the newest whole backup into a folder of its own, then:
  - compares the commit of each restored repository with the one in the manifest;
  - opens tables from the restored data with our own engine, which reads every record, and
    compares the count with the one in the table's header;
  - removes the folder it made and tells the outside watcher.
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import zipfile
from pathlib import Path, PurePosixPath

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path[:0] = [str(HERE), str(REPO / "tools" / "passes")]
import backup_heartbeat  # noqa: E402
import live_links  # noqa: E402

PASS_ID = "PASS.BACKUP.RESTORE"
ROOT = Path(r"D:\backups\grimwood")
TEST_DIR = Path(r"D:\backups\restore_test")
DATA = PurePosixPath("dottalkpp/data")
STAMP = re.compile(r"^\d{8}-\d{6}$")
MUST_HAVE = {"data.zip", "git-ccode.bundle"}           # the same rule as backup_runs.psm1
ALWAYS_READ = ("metadata/bbs/SYSPOST.dbf", "metadata/bbs/SYSTHREAD.dbf", "metadata/identity/SYSUSER.dbf")
SAMPLE = 25
STALE_DAYS = 3


class RestoreError(Exception):
    pass


# ------------------------------------------------------------------ backups
def manifest(run: Path) -> dict:
    return json.loads((run / "MANIFEST.json").read_text(encoding="utf-8-sig"))


def is_whole(run: Path) -> bool:
    try:
        arts = {a["name"]: int(a["bytes"]) for a in manifest(run)["artifacts"]}
        return MUST_HAVE <= set(arts) and all((run / n).stat().st_size == b for n, b in arts.items())
    except (OSError, ValueError, KeyError, TypeError):
        return False


def runs(root: Path) -> list[Path]:
    if not root.is_dir():
        raise RestoreError(f"no backups folder: {root}")
    return sorted((p for p in root.iterdir() if p.is_dir() and STAMP.match(p.name)), reverse=True)


def pick(root: Path, stamp: str | None) -> Path:
    for r in runs(root):
        if (r.name == stamp) if stamp else is_whole(r):
            if not is_whole(r):
                raise RestoreError(f"{r} is not a whole backup")
            return r
    raise RestoreError(f"no backup {stamp} in {root}" if stamp else f"no whole backup in {root}")


def verified(run: Path, name: str) -> Path:
    """The archive, after comparing it with its recorded SHA-256."""
    want = next((a["sha256"] for a in manifest(run)["artifacts"] if a["name"] == name), None)
    if want is None:
        raise RestoreError(f"{run.name} holds no {name}")
    with open(run / name, "rb") as f:
        got = hashlib.file_digest(f, "sha256").hexdigest()
    if got.lower() != want.lower():
        raise RestoreError(f"{run / name} is damaged: its SHA-256 is not the recorded one. Try --root with another copy")
    return run / name


# ------------------------------------------------------------------ files
def long(p) -> str:
    """Windows opens paths past 260 characters only in this spelling."""
    s = os.path.abspath(p)
    return "\\\\?\\" + s if os.name == "nt" and not s.startswith("\\\\") else s


def safe_target(to: Path, live: list[Path] | None = None) -> Path:
    """An empty folder outside everything live. Links are followed before comparing."""
    real = Path(os.path.realpath(to))
    for root in live_links.live_roots(REPO) if live is None else live:
        r, t = live_links.key(os.path.realpath(root)), live_links.key(real)
        if live_links.within(t, r) and not live_links.within(t, live_links.key(TEST_DIR)):
            raise RestoreError(f"{to} is inside {root}, which is live. Choose a new folder somewhere else")
        if live_links.within(r, t):
            raise RestoreError(f"{to} holds the live folder {root}. Choose a new folder")
    if real.exists() and (not real.is_dir() or any(real.iterdir())):
        raise RestoreError(f"{to} is not empty. Choose a new folder, so nothing is written over")
    real.mkdir(parents=True, exist_ok=True)
    return real


def extract(z: zipfile.ZipFile, names: list[str], to: Path) -> int:
    n = 0
    for name in names:
        rel = PurePosixPath(name.replace("\\", "/"))
        if rel.is_absolute() or ".." in rel.parts or ":" in name:
            raise RestoreError(f"unsafe name in the archive: {name}")
        out = long(to.joinpath(*rel.parts))
        if name.endswith(("/", "\\")):
            os.makedirs(out, exist_ok=True)
            continue
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with z.open(name) as src, open(out, "wb") as dst:      # reading to the end checks the CRC
            shutil.copyfileobj(src, dst, 1 << 20)
        when = dt.datetime(*z.getinfo(name).date_time).timestamp()
        os.utime(out, (when, when))
        n += 1
    return n


def wanted(names: list[str], rel: PurePosixPath) -> list[str]:
    """The file with the files beside it that share its name (memo, indexes), or the folder."""
    key = str(rel).lower()
    by = {n: n.replace("\\", "/").lower() for n in names}
    if key in by.values():
        stem = str(rel.with_suffix("")).lower() + "."
        same = [n for n, k in by.items() if k.startswith(stem) and "/" not in k[len(stem):]]
        return same if rel.suffix.lower() == ".dbf" else [n for n, k in by.items() if k == key]
    return [n for n, k in by.items() if key == "." or k.startswith(key + "/")]


def get(run: Path, what: str, to: Path) -> int:
    raw = what.replace("\\", "/")
    base = REPO.as_posix()
    if raw.lower().startswith(base.lower() + "/"):
        raw = raw[len(base) + 1:]
    rel = PurePosixPath(raw.strip("/"))
    if ":" in raw or ".." in rel.parts:
        raise RestoreError(f"give the path as it is inside the clone, for example {DATA}/metadata/bbs, not {what}")
    deep = len(DATA.parts)      # not live_links.within: that compares paths of this machine, and these always have "/"
    if tuple(p.lower() for p in rel.parts[:deep]) == DATA.parts:
        archive, inner, prefix = "data.zip", PurePosixPath(*rel.parts[deep:]), DATA
    else:
        archive, inner, prefix = "essential.zip", rel, PurePosixPath(".")
    with zipfile.ZipFile(verified(run, archive)) as z:
        names = wanted(z.namelist(), inner)
        if not names:
            raise RestoreError(f"{what} is not in {archive} of {run.name}")
        return extract(z, names, to / prefix)


def git(*args: str) -> str:
    r = subprocess.run(["git", *args], capture_output=True, text=True, encoding="utf-8", errors="replace")
    if r.returncode:
        raise RestoreError(f"git {' '.join(args[:4])} exited {r.returncode}: {r.stderr.strip()[-300:]}")
    return r.stdout.strip()


def restore_repo(run: Path, name: str, to: Path) -> str:
    """Clone a bundle with every ref it holds and check out the recorded commit. -> that commit."""
    bundle = verified(run, f"git-{name}.bundle")
    head = next((r["head"] for r in manifest(run).get("repos") or [] if r["worktree"] == name), None)
    git("init", "-q", str(to))
    # refs/backup/*: heads, tags, unsaved-work snapshots and stashes under one roof, so
    # nothing in the restored clone looks like a branch somebody is working on.
    git("-C", str(to), "fetch", "-q", str(bundle), "+refs/*:refs/backup/*")
    if head:
        git("-C", str(to), "-c", "core.longpaths=true", "checkout", "-q", "--detach", head)
    return head or ""


def bundles(run: Path) -> list[str]:
    return [a["name"][4:-7] for a in manifest(run)["artifacts"]
            if a["name"].startswith("git-") and a["name"].endswith(".bundle")]


def restore_all(run: Path, to: Path, say=print) -> None:
    have = {a["name"] for a in manifest(run)["artifacts"]}
    for name in bundles(run):
        say(f"repository {name}: {restore_repo(run, name, to / name)[:9]}")
    for archive, place in (("essential.zip", "ccode"), ("data.zip", f"ccode/{DATA}"),
                           ("appstate.zip", "appstate"), ("github.zip", "github")):
        if archive in have:
            with zipfile.ZipFile(verified(run, archive)) as z:
                say(f"{archive}: {extract(z, z.namelist(), to / place)} files")


# ------------------------------------------------------------------ the monthly test
def header_count(dbf: Path) -> int | None:
    """Records by the header, or None when it is not a table this test can count."""
    with open(long(dbf), "rb") as f:
        h = f.read(12)
    return int.from_bytes(h[4:8], "little") if len(h) == 12 and h[0] in (0x03, 0x30, 0x31, 0x64, 0x83, 0xF5) else None


def find_engine() -> Path:
    exe = REPO / "dottalkpp" / "bin" / ("dottalkpp.exe" if os.name == "nt" else "dottalkpp")
    return Path(os.environ.get("X64BASE_ENGINE") or exe)


def engine_counts(tables: list[Path], exe: Path, work: Path) -> dict[Path, int]:
    """Count each table's records with the engine, which has to read them all."""
    lines = ["SET TALK OFF", "SET DELETED OFF"]
    for i, t in enumerate(tables):
        lines += ["WORKSPACE CLOSE", "SELECT 0", f"SETPATH DBF {t.parent.resolve().as_posix()}",
                  f'? "TABLE {i} BEGIN"', f"USE {t.stem}", "COUNT", f'? "TABLE {i} END"']
    script = work / "restore_test.dts"
    script.write_text("\n".join(lines + ["WORKSPACE CLOSE", "QUIT", ""]), encoding="ascii", newline="\r\n")
    r = subprocess.run([str(exe), "--script", str(script.resolve())], cwd=work, capture_output=True, timeout=1800)
    text = (r.stdout + r.stderr).decode("utf-8", "replace")
    (work / "restore_test.log").write_text(text, encoding="utf-8")
    if r.returncode:
        raise RestoreError(f"the engine exited {r.returncode}: {text.strip()[-200:]}")
    out = {}
    for i, t in enumerate(tables):
        m = re.search(rf"TABLE {i} BEGIN(.*?)TABLE {i} END", text, re.S)
        n = re.findall(r"\b\d+\b", m.group(1)) if m else []
        if n and "Open failed" not in m.group(1):      # COUNT answers 0 when nothing is open
            out[t] = int(n[-1])
    return out


def sample_tables(data: Path, stamp: str) -> list[Path]:
    """The BBS and login tables, plus some others: a different set each run, the same set for one run."""
    must = [data / t for t in ALWAYS_READ]
    rest = [p for p in data.rglob("*.dbf") if p not in must and re.fullmatch(r"[A-Za-z][A-Za-z0-9_]*", p.stem)
            and p.as_posix().isascii() and " " not in p.as_posix() and header_count(p) is not None]
    rest.sort(key=lambda p: hashlib.sha256(f"{stamp}{p.relative_to(data)}".encode("utf-8", "replace")).digest())
    return must + rest[:SAMPLE]


def remove_tree(p: Path) -> None:
    """Only ever a folder this test made. Links are not followed (shutil.rmtree does not)."""
    def writable(func, path, _exc):         # git marks its object files read-only
        os.chmod(path, stat.S_IWRITE)
        func(path)
    shutil.rmtree(long(p), onexc=writable)


def check(root: Path = ROOT, work: Path = TEST_DIR, exe: Path | None = None, now: dt.datetime | None = None,
          beat=backup_heartbeat.send, live: list[Path] | None = None):
    """-> verdict, metric, summary, findings (the shape run_passes.py wants)."""
    now, exe = now or dt.datetime.now(), exe or find_engine()
    finds, tables = [], 0

    def find(key: str, text: str, severity: str = "FAIL") -> None:
        finds.append({"key": f"{PASS_ID}:{key}", "severity": severity, "text": text})

    if not exe.is_file():
        raise RestoreError(f"engine not found: {exe}")
    run = pick(root, None)
    age = (now - dt.datetime.strptime(run.name, "%Y%m%d-%H%M%S")).days
    if age > STALE_DAYS:
        find("stale", f"the newest whole backup is {age} days old ({run.name})")
    need = sum(int(a["bytes"]) for a in manifest(run)["artifacts"]) * 5
    work.mkdir(parents=True, exist_ok=True)
    if shutil.disk_usage(work).free < need:
        raise RestoreError(f"{work} needs {need / 1e9:.0f} GB free for the test")
    out = safe_target(work / now.strftime("%Y%m%d-%H%M%S"), live)
    try:
        heads = {r["worktree"]: r["head"] for r in manifest(run).get("repos") or []}
        restore_all(run, out, say=lambda *_: None)
        for name in bundles(run):
            if name in heads and git("-C", str(out / name), "rev-parse", "HEAD") != heads[name]:
                find(f"repo-{name}", f"restored {name} is not at the recorded commit")
        data = out / "ccode" / Path(*DATA.parts)
        chosen = sample_tables(data, run.name)
        for t in [t for t in chosen if not t.is_file()]:
            find(f"missing-{t.stem}", f"{t.relative_to(data).as_posix()} is not in the backup")
        chosen = [t for t in chosen if t.is_file()]
        got = engine_counts(chosen, exe, out)
        for t in chosen:
            tables += got.get(t) == header_count(t)
            if got.get(t) != header_count(t):
                find(f"table-{t.stem}", f"{t.relative_to(data).as_posix()}: the engine counted {got.get(t)} "
                                        f"records, the header says {header_count(t)}")
    finally:
        remove_tree(out)
    if not finds:
        try:
            beat("restore_test_utc")
        except (OSError, subprocess.SubprocessError) as e:
            find("heartbeat", f"the outside watcher was not told: {e}", "REVIEW")
    summary = (f"restored {run.name} in full: {len(bundles(run))} repositories, "
               f"{tables} of {len(chosen)} tables read by the engine with the right count")
    worst = "FAIL" if any(f["severity"] == "FAIL" for f in finds) else "REVIEW" if finds else "OK"
    return worst, float(tables), summary, finds


# ------------------------------------------------------------------ command line
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Get files back from a nightly backup. Never writes over live files.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("list", "get", "all", "test"):
        p = sub.add_parser(name)
        p.add_argument("--root", type=Path, default=ROOT)
        if name == "get":
            p.add_argument("what", help="a file or folder, as its path inside the clone")
        if name in ("get", "all"):
            p.add_argument("--stamp")
            p.add_argument("--to", type=Path, required=True, help="a new folder")
        if name == "test":
            p.add_argument("--work", type=Path, default=TEST_DIR)
    a = ap.parse_args(argv)
    try:
        if a.cmd == "list":
            for r in runs(a.root):
                print(f"{r.name}  {'whole' if is_whole(r) else 'NOT WHOLE'}")
        elif a.cmd == "test":
            verdict, _, summary, finds = check(a.root, a.work)
            print(f"restore test: {verdict} -- {summary}")
            for f in finds:
                print(f"  [{f['severity']}] {f['text']}")
            return {"OK": 0, "REVIEW": 3}.get(verdict, 4)
        else:
            run = pick(a.root, a.stamp)
            to = safe_target(a.to)
            print(f"from the backup of {run.name}, into {to}")
            if a.cmd == "get":
                print(f"{get(run, a.what, to)} files")
            else:
                restore_all(run, to)
    except (RestoreError, OSError, ValueError, zipfile.BadZipFile, subprocess.SubprocessError) as e:
        print(f"restore: STOPPED -- {e}")
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
