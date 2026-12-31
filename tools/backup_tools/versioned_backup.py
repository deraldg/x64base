#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: backup
# layer: tool
# owns: the hourly, nightly and weekly versioned copies, made with restic
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/backup_tools/versioned_backup.py setup | add | hourly | nightly | offline | list | restore | check
# invoked_by: the "x64base Versioned Backup" tasks (register_versioned_tasks.ps1); the owner
"""versioned_backup.py -- hourly copies that keep only what changed, in several places.

    setup                 once: asks for the password twice, makes the store and its copies
    add FOLDER            one more folder to copy
    add --files-only FOLDER
                          only the files directly in it, not the folders below
    hourly                copy what changed into the store; when the thumb drive is plugged in
                          and its copy is due, copy to it as well
    nightly               copy the store to the other drives, drop old copies, check a part
    offline [--first]     copy the store to the thumb drive now (--first: a new, empty drive)
    list                  the copies there are
    restore PATH --to NEW-FOLDER [--at ID]
                          a file (a table comes with its memo and indexes) or a folder
    check                 read a part of every store and compare it with its checksums

The work is done by restic (https://restic.net, BSD 2-Clause), a free, open source backup
program. A store is encrypted. WITHOUT THE PASSWORD NOBODY CAN READ IT, THE OWNER
INCLUDED, so the password is kept in a password manager and on paper too.

WHAT IS COPIED is whole folders, minus versioned_excludes.txt, so a new kind of file is in
the backup from its first hour. The folders are listed in versioned.json, on this machine
only (%LOCALAPPDATA%\\x64base\\backup), because this file is public and that list is not.

HOW LONG: 24 hourly, 14 daily, 8 weekly and 12 monthly copies.

WHEN MANY FILES VANISH from a watched folder between two copies, the owner is emailed and
nothing is dropped that night. On 2026-12-27 a cleaner emptied dottalkpp\\data unseen.

Exit codes: 0 done, 1 something failed (the owner is emailed, at most once in 20 hours
for the same trouble), 2 not set up or a wrong request.
"""
from __future__ import annotations

import argparse
import ctypes
import datetime as dt
import fnmatch
import getpass
import json
import os
import shutil
import socket
import subprocess
import sys
import tarfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path[:0] = [str(HERE), str(REPO / "tools" / "passes"), str(REPO / "tools" / "reports")]
import backup_heartbeat  # noqa: E402
import live_links  # noqa: E402
import project_files  # noqa: E402
import report_notify  # noqa: E402
import restore_backup  # noqa: E402

CRED = "x64base-backup-password"
EXCLUDES = HERE / "versioned_excludes.txt"
KEEP = ["--keep-hourly", "24", "--keep-daily", "14", "--keep-weekly", "8", "--keep-monthly", "12"]
OFFLINE_DAYS = 6
VANISHED = 1000
PROJECT_DAYS = 10                # the project sends its files once a week
LOW_SPACE = 15e9                 # bytes; a nightly run takes about 4 GB, and is written before an old one goes
MIN_PASSWORD = 14


class BackupError(Exception):
    pass


def home() -> Path:
    base = os.environ.get("LOCALAPPDATA") or os.path.expanduser("~/.local/share")
    return Path(os.environ.get("X64BASE_BACKUP_HOME") or Path(base) / "x64base" / "backup")


def default_config() -> dict:
    """The project's own folders. Personal ones are added with `add`, on this machine."""
    drop = Path(os.environ.get("LOCALAPPDATA", "")) / "Dropbox" / "info.json"
    copies = [r"E:\backup\versioned"]
    if drop.is_file():
        box = json.loads(drop.read_text(encoding="utf-8")).get("personal", {}).get("path")
        if box:
            copies.append(str(Path(box) / "x64base-backups" / f"{socket.gethostname()}-versioned"))
    src = [r"D:\code\ccode", r"D:\code\ccode_codex", r"D:\code\_bbsd_logs", r"D:\dev\x64base-site",
           r"D:\dev\dottalkpp-lean", r"C:\x64base", r"C:\ProgramData\x64base",
           str(Path(os.environ.get("LOCALAPPDATA", "")) / "x64base")]
    return {"store": r"D:\backups\versioned", "copies": copies, "offline": r"F:\x64base-versioned",
            "folders": [s for s in src if Path(s).is_dir()],
            "watched": [r"D:\code\ccode\dottalkpp\data"], "watched_not": [r"D:\code\ccode\dottalkpp\data\tmp"]}


def load(name: str) -> dict:
    try:
        return json.loads((home() / name).read_text(encoding="utf-8"))
    except FileNotFoundError:
        return {}


def save(name: str, value: dict) -> None:
    home().mkdir(parents=True, exist_ok=True)
    part = home() / (name + ".part")
    part.write_text(json.dumps(value, indent=1), encoding="utf-8")
    os.replace(part, home() / name)


def config() -> dict:
    c = load("versioned.json")
    if not c:
        raise BackupError("not set up on this machine: run `setup` first")
    return c


# ------------------------------------------------------------------ password
def password() -> str:
    pw = os.environ.get("X64BASE_BACKUP_PASSWORD")
    if not pw:
        cred = report_notify.read_windows_credential(CRED)
        pw = cred[1] if cred else None
    if not pw:
        raise BackupError(f"no backup password (Credential Manager entry {CRED})")
    return pw


def store_password(pw: str) -> None:
    from ctypes import wintypes

    class CREDENTIAL(ctypes.Structure):
        _fields_ = [("Flags", wintypes.DWORD), ("Type", wintypes.DWORD), ("TargetName", wintypes.LPWSTR),
                    ("Comment", wintypes.LPWSTR), ("LastWritten", wintypes.FILETIME),
                    ("CredentialBlobSize", wintypes.DWORD), ("CredentialBlob", ctypes.c_char_p),
                    ("Persist", wintypes.DWORD), ("AttributeCount", wintypes.DWORD),
                    ("Attributes", ctypes.c_void_p), ("TargetAlias", wintypes.LPWSTR),
                    ("UserName", wintypes.LPWSTR)]

    blob = pw.encode("utf-16-le")
    c = CREDENTIAL(Type=1, TargetName=CRED, CredentialBlobSize=len(blob), CredentialBlob=blob,
                   Persist=2, UserName="restic")           # 1 = generic, 2 = this machine
    if not ctypes.WinDLL("advapi32", use_last_error=True).CredWriteW(ctypes.byref(c), 0):
        raise BackupError(f"Credential Manager refused the password (error {ctypes.get_last_error()})")


def ask_password() -> None:
    if os.environ.get("X64BASE_BACKUP_PASSWORD") or report_notify.read_windows_credential(CRED):
        return
    print("Choose the backup password. Put it in your password manager, and on paper, BEFORE you type it here.\n"
          "Without it the backups cannot be read by anyone, you included. Nothing shows while you type.")
    pw = getpass.getpass("Backup password: ")
    if len(pw) < MIN_PASSWORD:
        raise BackupError(f"use at least {MIN_PASSWORD} characters; nothing was set up")
    if pw != getpass.getpass("The same again: "):
        raise BackupError("the two were not the same; nothing was set up")
    store_password(pw)


# ------------------------------------------------------------------ restic
def restic(store: str, *args: str, ok=(0,), source: str | None = None) -> subprocess.CompletedProcess:
    exe = shutil.which("restic")
    if not exe:
        raise BackupError("restic is not installed (Windows: winget install restic.restic)")
    env = {**os.environ, "RESTIC_PASSWORD": password()}
    if source:
        env["RESTIC_FROM_PASSWORD"] = env["RESTIC_PASSWORD"]
        args = (args[0], "--from-repo", source, *args[1:])
    r = subprocess.run([exe, "-r", store, "--retry-lock", "10m", *args], env=env, capture_output=True,
                       text=True, encoding="utf-8", errors="replace")
    if r.returncode not in ok:
        raise BackupError(f"restic {args[0]} on {store} exited {r.returncode}: {(r.stderr or r.stdout).strip()[-600:]}")
    return r


def exists(store: str) -> bool:
    return (Path(store) / "config").is_file()


def snapshots(store: str) -> list[dict]:
    return json.loads(restic(store, "snapshots", "--json").stdout or "[]") or []


def when(snap: dict) -> dt.datetime:
    text = snap["time"].replace("Z", "+00:00")
    if "." in text:                                       # restic writes nanoseconds
        whole, rest = text.split(".", 1)
        digits = len(rest) - len(rest.lstrip("0123456789"))
        text = whole + rest[digits:]
    return dt.datetime.fromisoformat(text)


def inside(p: str) -> str:
    """The path as restic writes it: D:\\code -> /D/code."""
    s = str(p).replace("\\", "/")
    return f"/{s[0].upper()}{s[2:]}" if len(s) > 1 and s[1] == ":" else s


# ------------------------------------------------------------------ steps
def log(text: str) -> None:
    line = f"{dt.datetime.now():%Y-%m-%d %H:%M:%S} {text}"
    print(line)
    home().mkdir(parents=True, exist_ok=True)
    with open(home() / f"versioned_{dt.date.today():%Y-%m}.log", "a", encoding="utf-8") as f:
        f.write(line + "\n")


def alert(subject: str, body: str) -> None:
    log(f"ALERT {subject}: {body}")
    said = load("alerts.json")
    if time.time() - said.get(subject, 0) < 20 * 3600:
        return
    status = report_notify.send_email(REPO, f"[x64base alert] {subject}", body)
    log(status)
    if status.startswith("email: sent"):
        said[subject] = time.time()
        save("alerts.json", said)


def beat(kind: str, at: dt.datetime) -> None:
    try:
        backup_heartbeat.send(kind, at)
    except (OSError, subprocess.SubprocessError) as e:
        log(f"the outside watcher was not told ({kind}): {e}")


def frozen_view() -> list[str]:
    """Windows can hold the disk still while files are read, for an administrator only."""
    return ["--use-fs-snapshot"] if os.name == "nt" and ctypes.windll.shell32.IsUserAnAdmin() else []


def vanished(store: str, old: str, new: str, c: dict) -> int:
    """Files gone from the watched folders. Test runs clear their own files from tmp, so that is not one."""
    yes, no = (tuple(inside(w).lower().rstrip("/") + "/" for w in c.get(k, [])) for k in ("watched", "watched_not"))
    n = 0
    for line in restic(store, "diff", "--json", old, new).stdout.splitlines():
        d = json.loads(line)
        if d.get("message_type") == "change" and d.get("modifier") == "-" and not d["path"].endswith("/"):
            low = d["path"].lower()
            n += low.startswith(yes) and not low.startswith(no)
    return n


def low_space(c: dict) -> None:
    """Nothing else on the machine watches this, and a full drive stops both kinds of backup."""
    free = {Path(s).anchor: shutil.disk_usage(s).free for s in [c["store"], *c["copies"]] if Path(s).is_dir()}
    low = [f"{drive} has {n / 1e9:.1f} GB free" for drive, n in free.items() if n < LOW_SPACE]
    if low:
        alert("A drive that holds backups is nearly full", "; ".join(low) + ". Make room before the 9 PM backup.")


def loose_files(folder: str) -> list[str]:
    """restic copies a file it is given by name even when the exclude list names it, so the list is applied here."""
    if not Path(folder).is_dir():
        return []
    lines = (x.strip().lower() for x in EXCLUDES.read_text(encoding="utf-8").splitlines())
    never = [x for x in lines if x and not x.startswith("#") and "/" not in x]
    return [str(p) for p in sorted(Path(folder).iterdir())
            if p.is_file() and not any(fnmatch.fnmatchcase(p.name.lower(), x) for x in never)]


def hourly(c: dict) -> None:
    low_space(c)
    store, missing = c["store"], [f for f in c["folders"] if not Path(f).is_dir()]
    missing += [f for f in c.get("loose", []) if not Path(f).is_dir()]
    if missing:
        alert("A backed-up folder is missing", "Not found: " + ", ".join(missing))
    folders = [f for f in c["folders"] if f not in missing]
    folders += [p for f in c.get("loose", []) for p in loose_files(f)]
    if not folders:
        raise BackupError("none of the folders to copy is there")
    restic(store, "unlock")                               # only locks whose process is gone
    before = snapshots(store)
    # Grouped by machine alone: one more loose file must not make restic read everything again.
    r = restic(store, "backup", "--json", "--group-by", "host", "--exclude-caches", "--iexclude-file", str(EXCLUDES),
               *(x for p in [store, *c["copies"], c["offline"]] for x in ("--iexclude", p)),
               *frozen_view(), *folders, ok=(0, 3))       # 3 = saved, but some files could not be read
    lines = [json.loads(x) for x in r.stdout.splitlines() if x.startswith("{")]
    s = next(x for x in reversed(lines) if x.get("message_type") == "summary")
    log(f"saved {s['snapshot_id'][:8]}: {s['total_files_processed']} files, "
        f"{s['files_new']} new, {s['files_changed']} changed, {s['data_added'] / 1e6:.1f} MB added, "
        f"{s['total_duration']:.0f} s")
    if r.returncode == 3:
        unread = [x for x in r.stderr.splitlines() if x.strip()]
        log(f"{len(unread)} message(s) about files that could not be read, first: {unread[0] if unread else '?'}")
    if before:
        gone = vanished(store, max(before, key=when)["id"], s["snapshot_id"], c)
        if gone >= VANISHED:
            save("hold.json", {"gone": gone, "snapshot": s["snapshot_id"]})
            alert("Many files vanished from the live data",
                  f"{gone} files that were in the copy before are not in the one of {dt.datetime.now():%I:%M %p}. "
                  f"The earlier copies still have them, and no old copy is dropped until you say so: "
                  f"python tools/backup_tools/versioned_backup.py release")
    if exists(c["offline"]) and offline_due(c["offline"]):
        offline(c)


def offline_due(store: str) -> bool:
    have = snapshots(store)
    return not have or dt.datetime.now(dt.timezone.utc) - max(map(when, have)) > dt.timedelta(days=OFFLINE_DAYS)


def drop_old(store: str) -> None:
    if load("hold.json"):
        log(f"nothing dropped from {store}: many files vanished, and nobody has said `release` yet")
        return
    # Grouped by machine alone: adding a folder must not start a second history.
    restic(store, "forget", "--group-by", "host", *KEEP, "--prune")


def copy_to(c: dict, store: str, first: bool = False) -> dt.datetime:
    """-> the time of the newest snapshot now in `store`."""
    if not exists(store):
        if not first:
            raise BackupError(f"no store at {store}: the drive is not there, or it was never set up")
        if Path(store).exists() and any(Path(store).iterdir()):
            raise BackupError(f"{store} is not empty and is not a store; nothing was written")
        Path(store).mkdir(parents=True, exist_ok=True)
        restic(store, "init", "--copy-chunker-params", source=c["store"])
    restic(store, "unlock")
    restic(store, "copy", source=c["store"])
    return max(map(when, snapshots(store)))


def offline(c: dict, first: bool = False) -> None:
    newest = copy_to(c, c["offline"], first)
    drop_old(c["offline"])
    restic(c["offline"], "check", "--read-data-subset=5%")
    beat("offline_utc", newest)
    log(f"the unplugged copy at {c['offline']} is up to date; the drive can be ejected")
    if not first:
        alert("The thumb drive copy is done", "The weekly copy is finished and checked. Eject the drive and unplug it.")


def from_the_project() -> None:
    """The Claude project's own files, for the next hourly copy. Trouble here never stops the backup."""
    if not project_files.load():
        return
    try:
        n, last = project_files.fetch()
    except (project_files.PackError, OSError, ValueError, tarfile.TarError, subprocess.SubprocessError) as e:
        alert("The project's files could not be fetched", str(e))
        return
    log(f"project files: {n} new packs")
    if last and dt.datetime.now(dt.timezone.utc) - last > dt.timedelta(days=PROJECT_DAYS):
        alert("The project has stopped sending its files", f"The last time was {last.astimezone():%b %d}. It should be weekly.")


def nightly(c: dict) -> None:
    from_the_project()
    have = snapshots(c["store"])
    if not have:
        raise BackupError("the store is empty: the hourly copy has never run")
    newest = max(map(when, have))
    trouble = []
    if dt.datetime.now(dt.timezone.utc) - newest > dt.timedelta(hours=6):
        trouble.append(f"the hourly copies stopped at {newest.astimezone():%b %d %I:%M %p}")
    drop_old(c["store"])
    good = 0
    for store in c["copies"]:
        try:
            copy_to(c, store)
            drop_old(store)
            good += 1
            log(f"copied to {store}")
        except BackupError as e:
            trouble.append(str(e))
    part = dt.date.today().toordinal() % 30 + 1           # the whole store is read once in 30 nights
    for store in [c["store"], *c["copies"]]:
        if exists(store):
            try:
                restic(store, "check", f"--read-data-subset={part}/30")
            except BackupError as e:
                trouble.append(str(e))
    if trouble:
        raise BackupError("; ".join(trouble))
    beat("versioned_utc", newest)
    log(f"nightly copy done: {good} of {len(c['copies'])} places")


def setup(first_config=default_config) -> None:
    ask_password()
    password()
    c = load("versioned.json") or first_config()
    if not exists(c["store"]):
        Path(c["store"]).mkdir(parents=True, exist_ok=True)
        restic(c["store"], "init")
    for store in c["copies"]:
        if not exists(store):
            Path(store).mkdir(parents=True, exist_ok=True)
            restic(store, "init", "--copy-chunker-params", source=c["store"])
    save("versioned.json", c)
    print("Set up. These folders are copied:\n  " + "\n  ".join(c["folders"]))


def add(c: dict, folder: Path, files_only: bool = False) -> None:
    folder = folder.resolve()
    if not folder.is_dir():
        raise BackupError(f"not a folder: {folder}")
    if any(live_links.within(live_links.key(folder), live_links.key(f)) for f in c["folders"]):
        print("Already copied.")
        return
    if files_only:
        if str(folder) in c.get("loose", []):
            print("Already copied.")
            return
        c.setdefault("loose", []).append(str(folder))
        save("versioned.json", c)
        print(f"The files directly in {folder} are copied from now on, the folders in it are not.")
        return
    c["folders"].append(str(folder))
    save("versioned.json", c)
    print(f"{len(c['folders'])} folders are copied from now on.")


def restore(c: dict, what: Path, to: Path, at: str, store: str | None) -> None:
    live = live_links.live_roots(REPO) + [Path(f) for f in c["folders"]]
    to = restore_backup.safe_target(to, live)
    p = inside(os.path.abspath(what))
    parent, name = p.rsplit("/", 1)
    safe = "".join("\\" + ch if ch in "*?[\\" and os.name != "nt" else ch for ch in name)
    include = ["--iinclude", "/" + safe]
    if name.lower().endswith(".dbf"):
        include += ["--iinclude", "/" + safe[:-4] + ".*"]
    r = restic(store or c["store"], "restore", f"{at}:{parent}", "--target", str(to), "--verify", "--json", *include)
    s = next((d for d in map(json.loads, r.stdout.splitlines()) if d.get("message_type") == "summary"), {})
    n = sum(1 for f in to.rglob("*") if f.is_file())
    if not n:
        raise BackupError(f"{what} is not in that copy")
    print(f"{n} files, {s.get('total_bytes', 0) / 1e6:.1f} MB, in {to}")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Versioned backups with restic. Never writes over live files.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("setup", "hourly", "nightly", "check", "release", "list"):
        sub.add_parser(name)
    p = sub.add_parser("add")
    p.add_argument("folder", type=Path)
    p.add_argument("--files-only", action="store_true", help="the files directly in it, not the folders below")
    sub.add_parser("offline").add_argument("--first", action="store_true", help="a new, empty drive")
    p = sub.add_parser("restore")
    p.add_argument("what", type=Path, help="the file or folder, as its full path")
    p.add_argument("--to", type=Path, required=True, help="a new folder")
    p.add_argument("--at", default="latest", help="a copy's ID from `list` (default: the newest)")
    p.add_argument("--store", help="read another store, for example the thumb drive's")
    a = ap.parse_args(argv)
    try:
        if a.cmd == "setup":
            setup()
            return 0
        c = config()
    except BackupError as e:
        print(f"backup: {e}")
        return 2
    try:
        if a.cmd == "hourly":
            hourly(c)
        elif a.cmd == "nightly":
            nightly(c)
        elif a.cmd == "offline":
            offline(c, a.first)
        elif a.cmd == "add":
            add(c, a.folder, a.files_only)
        elif a.cmd == "release":
            (home() / "hold.json").unlink(missing_ok=True)
            print("Old copies are dropped again from tonight.")
        elif a.cmd == "restore":
            restore(c, a.what, a.to, a.at, a.store)
        elif a.cmd == "check":
            for s in [c["store"], *filter(exists, [*c["copies"], c["offline"]])]:
                restic(s, "check", "--read-data-subset=5%")
                print(f"good: {s}")
        else:
            for s in sorted(snapshots(c["store"]), key=when):
                print(f"{s['short_id']}  {when(s).astimezone():%Y-%m-%d %I:%M %p}  {len(s['paths'])} folders and loose files")
    except (BackupError, restore_backup.RestoreError, OSError, ValueError) as e:
        if a.cmd in ("hourly", "nightly"):
            alert(f"The {a.cmd} backup copy failed", str(e))
        else:
            print(f"backup: STOPPED -- {e}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
