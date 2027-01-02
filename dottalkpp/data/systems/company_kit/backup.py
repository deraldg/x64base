# @dottalk.file v1
# subsystem: company_kit
# layer: tool
# owns: a backup of an app's data copy with its member list, in one file, and putting one back
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: systems/cascade_erp/v2/work/work.py; systems/cascade_erp/v2/work/backup.py; gui/uidef/cascade_backup_test.py
"""An app's tables and its member list (members.py) belong together: a protected table answers only to the list it was protected with. So they are saved in one file, and put back from one.

  ONE FILE     <app>-<day>-<time>.zip, with every file's SHA-256 in BACKUP.json. In it: the tables with their memos, the captions, the member list, the papers.
               Not in it: indexes (the launcher makes them again), logs, and what a step leaves while it runs.
  ONE MOMENT   no step of the app runs meanwhile (OneAtATime). Another program is noticed: nothing is saved while a table is locked or a journal is open, and after the copy
               every file is read again. If one is not what was copied, the copy is made again.
  BEFORE IT COUNTS  the file is read back and compared, and each protected table is matched with the member list. A backup that could not be used is refused when it is made.
  PUTTING BACK it is unpacked and checked beside the data, and only then takes its place. What was there is moved aside as data.old-<time>, never deleted.

The file holds all that the tables hold, and the hashes of the passwords. Keep it where only those may look who may see all of it.
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import re
import shutil
import struct
import sys
import time
import zipfile
from pathlib import Path, PurePosixPath

from .app_desk import OneAtATime
from .steps import Refused

LIST, CONTENTS, FORMAT = "members/metadata/identity", "BACKUP.json", 1
PROTECTED, MEMBER_LIST = 0x80, 2 ** 64 - 1                  # include/xbase_64.hpp, include/xbase/table_protect.hpp
LEFT_OUT = ("logs", "work", "members.new")                  # folders of the data copy
INDEXES = (".cdx.d", ".kix")
WAIT, TRIES = 10.0, 3                                       # seconds for another program to finish, and copies
NAMES = re.compile(r"[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)+")     # of permissions: the row's number stands right before one


def size(n):
    return f"{n / 1e6:,.1f} MB"


# ------------------------------------------------------------------ what belongs in it
def found(data):
    """{name: path} of every file to save. Refuses while another program is writing."""
    out, busy = {}, []

    def stop(error):
        raise Refused(f"{error.filename} cannot be read: {error.strerror}")

    for folder, folders, files in os.walk(data, onerror=stop):
        at = Path(folder)
        folders[:] = sorted(d for d in folders if not d.casefold().endswith(INDEXES) and not (at == data and d in LEFT_OUT))
        for name in [*folders, *files]:
            if (at / name).is_symlink() or getattr(os.path, "isjunction", lambda _p: False)(at / name):
                raise Refused(f"{at / name} is a link to somewhere else. A backup holds the files themselves, so replace it with them first")
        for name in sorted(files):
            low = name.casefold()
            if re.search(r"\.lock(\.|$)", low) or re.search(r"\.tbj[^.]*$", low):
                if ".lock.r" not in low:                    # somebody who only reads is no trouble
                    busy.append(at / name)
                continue
            out[(at / name).relative_to(data).as_posix()] = at / name
    return out, busy


def quiet(data, wait):
    until = time.monotonic() + wait
    while True:
        files, busy = found(data)
        if not busy:
            return files
        if time.monotonic() > until:
            raise Refused(f"Another program is changing {busy[0].name.partition('.')[0]}, or was cut off while it did ({busy[0].name} is there). Let it finish. If nothing is running, open that table once in dottalkpp, which puts it right")
        time.sleep(0.25)


def digest(source, to=None):
    sha = hashlib.sha256()
    while part := source.read(1 << 20):
        sha.update(part)
        if to:
            to.write(part)
    return sha.hexdigest()


def digest_of(path):
    with open(path, "rb") as f:
        return digest(f)


# ------------------------------------------------------------------ do the tables and the list belong together
def mark(path):
    """(the permission's number for changing, for reading) of a protected table, else None."""
    with open(path, "rb") as f:
        head = f.read(96)
    if len(head) < 96 or head[0] != 0x64 or not struct.unpack_from("<I", head, 64)[0] & PROTECTED:
        return None
    return struct.unpack_from("<QQ", head, 80)


def number_of(listed, permission):
    """As src/identity/table_protection.cpp makes it."""
    n = int(hashlib.sha256(f"x64base table {listed} {permission}".encode()).hexdigest()[:16], 16)
    return 1 if n in (0, MEMBER_LIST) else n


def strangers(data):
    """The protected tables that this data's member list cannot open, and how many are protected."""
    data = Path(data)
    members = data / LIST
    marks = {p.stem: m for p in sorted((data / "dbf").glob("*.dbf")) if (m := mark(p))}
    if not marks:
        return [], 0
    try:
        listed, kind = mark(members / "SYSUSER.dbf") or (0, 0)
        if any(mark(p) != (listed, kind) for p in members.glob("SYS*.dbf")):
            kind = 0                                        # tables of two lists
        rights = (members / "SYSPERM.dbf").read_bytes().decode("latin-1")
    except FileNotFoundError:
        return list(marks), len(marks)
    known = {number_of(listed, p) for p in NAMES.findall(rights)} | {0} if kind == MEMBER_LIST else set()
    return [t for t, pair in marks.items() if not set(pair) <= known], len(marks)


def must_match(data, what):
    lost, protected = strangers(data)
    if lost:
        raise Refused(f"{what}: {len(lost)} protected table{'s do' if len(lost) > 1 else ' does'} not belong to its member list ({', '.join(lost[:4])}{' and more' if len(lost) > 4 else ''}), so nobody could change {'them' if len(lost) > 1 else 'it'}. Put back an older backup")
    return protected


# ------------------------------------------------------------------ making one
def take(data, folder, app, wait=WAIT):
    """Saves the data copy and its member list. Whoever calls it holds OneAtATime. Returns (the file, its contents)."""
    data, folder = Path(data).resolve(), Path(folder).resolve()
    if not (data / "dbf").is_dir():
        raise Refused(f"There are no tables in {data}")
    if folder == data or data in folder.parents:
        raise Refused("Keep a backup outside the folder that it is a backup of")
    try:
        folder.mkdir(mode=0o700, exist_ok=True)             # not its parents: a disk that is not there is not made up
    except OSError as no:
        raise Refused(f"The folder {folder} cannot be used: {no.strerror}") from None
    for _ in range(TRIES):
        now = dt.datetime.now()
        path = folder / f"{app}-{now:%Y-%m-%d-%H%M%S}.zip"
        if path.exists():
            time.sleep(1.1)
            continue
        part = path.with_suffix(".part")
        try:
            contents = copy(data, part, app, now, wait)
            if contents is None:
                continue
            os.replace(part, path)
            return path, contents
        except OSError as no:
            raise Refused(f"The backup could not be written to {folder}: {no.strerror or no}") from None
        finally:
            part.unlink(missing_ok=True)
    raise Refused("Another program keeps changing the tables, so no copy of one moment could be made. Try again when it is done")


def copy(data, part, app, now, wait):
    """One try. None when something changed meanwhile."""
    files = quiet(data, wait)
    protected = must_match(data, "A backup of this would be no use")
    with open(os.open(part, os.O_RDWR | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o600), "w+b") as raw:
        sums, total = {}, 0
        with zipfile.ZipFile(raw, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            try:
                for name, path in files.items():
                    with open(path, "rb") as source, z.open(zipfile.ZipInfo(name, now.timetuple()[:6]), "w", force_zip64=True) as to:
                        sums[name] = digest(source, to)
                    total += path.stat().st_size
            except FileNotFoundError:
                return None
            contents = dict(format=FORMAT, app=app, made=f"{now:%Y-%m-%d %H:%M:%S}", bytes=total, protected=protected, members=(data / LIST / "SYSUSER.dbf").is_file(),
                            tables=sum(n.startswith("dbf/") and n.casefold().endswith(".dbf") for n in files), stamp=stamp_in(data), files=sums)
            z.writestr(zipfile.ZipInfo(CONTENTS, now.timetuple()[:6]), json.dumps(contents, indent=1))
        raw.flush()
        os.fsync(raw.fileno())
    again, busy = found(data)
    if busy or list(again) != list(files):
        return None
    try:
        if any(digest_of(p) != sums[n] for n, p in again.items()):
            return None
    except FileNotFoundError:
        return None
    look(part)
    return contents


# ------------------------------------------------------------------ looking at one, and putting it back
def look(path, into=None):
    """Reads all of a backup and compares it with its contents; into: an empty folder to unpack it in. Returns the contents."""
    try:
        with zipfile.ZipFile(path) as z:
            names = z.namelist()
            contents = json.loads(z.read(CONTENTS)) if CONTENTS in names else None
            if not isinstance(contents, dict) or contents.get("format") != FORMAT or not isinstance(contents.get("files"), dict):
                raise Refused(f"{Path(path).name} is not a backup that this version knows")
            if sorted(names) != sorted([CONTENTS, *contents["files"]]):
                raise Refused(f"{Path(path).name} is damaged: it does not hold the files that it says it does")
            for name, right in contents["files"].items():
                pure = PurePosixPath(name)
                if pure.is_absolute() or ".." in pure.parts or "\\" in name or ":" in name:
                    raise Refused(f"{Path(path).name} has a file with a name that leads out of its folder: {name}")
                with z.open(name) as source:
                    if into is None:
                        said = digest(source)
                    else:
                        (into / name).parent.mkdir(parents=True, exist_ok=True)
                        with open(into / name, "xb") as to:
                            digest(source, to)
                        said = digest_of(into / name)
                if said != right:
                    raise Refused(f"{Path(path).name} is damaged: {name} is not what was saved")
            return contents
    except FileNotFoundError:
        raise Refused(f"There is no file {path}") from None
    except (zipfile.BadZipFile, EOFError, ValueError, KeyError) as no:
        raise Refused(f"{Path(path).name} is damaged, or is not a backup ({no})") from None


def stamp_in(data):
    try:
        return (Path(data) / "tables.stamp").read_text(encoding="utf-8-sig").strip()
    except FileNotFoundError:
        return ""


def stamps(app_folder):
    """What the launchers would write in tables.stamp for this version of the app: start_house_app.sh or Start-HouseApp.ps1."""
    files = [p for p in (Path(app_folder) / "tables").glob("*") if p.is_file()]
    out = set()
    for order in (lambda p: p.name, lambda p: p.name.casefold(), lambda p: re.sub(r"[^a-z0-9]", "", p.name.casefold())):
        put = sorted(files, key=order)
        out |= {hashlib.sha256(b"".join(p.read_bytes() for p in put)).hexdigest()} if os.name != "nt" else {" ".join(digest_of(p).upper() for p in put)}
    return out


def put_back(path, data, app, anyway=False, wait=WAIT):
    """Returns (the contents, where the data that was there is now, or None)."""
    data = Path(data).resolve()
    new = data.with_name(data.name + ".new")
    if new.exists():
        raise Refused(f"{new} is there, from a backup that was not put back to the end. Look at it, move it away, and try again")
    try:
        new.mkdir(mode=0o700)
        contents = look(path, new)
        if contents.get("app") != app:
            raise Refused(f"This is a backup of the app {contents.get('app')}, not of {app}")
        must_match(new, "This backup is no use")
        if contents.get("stamp") and not anyway and contents["stamp"] not in {stamp_in(data), *stamps(data.parent)}:
            raise Refused("This backup has the tables of another version of the app, or was made on another kind of computer. The app's launcher would move them aside at the next start and make new, empty ones. Get the version of x64base from that day first, or say --anyway")
        old = None
        if data.exists():
            (data / "work").mkdir(exist_ok=True)
            with OneAtATime(data / "work"):
                quiet(data, wait)
            while (old := data.with_name(f"{data.name}.old-{dt.datetime.now():%Y%m%d-%H%M%S}")).exists():
                time.sleep(0.2)
            try:
                data.rename(old)
            except OSError as no:
                raise Refused(f"The tables there now could not be moved aside ({no.strerror}). Close the app, and every program that has them open") from None
        try:
            new.rename(data)
        except OSError as no:
            if old:
                old.rename(data)
            raise Refused(f"The backup could not take its place ({no.strerror}). Everything is as it was") from None
        return contents, old
    finally:
        if new.exists():
            shutil.rmtree(new, ignore_errors=True)


# ------------------------------------------------------------------ for a person
def in_words(contents):
    return f"{contents['tables']} tables, {contents['protected']} of them protected, {'with' if contents['members'] else 'without'} the member list. {size(contents['bytes'])}, from {contents['made']}"


def main(app, data, folder) -> int:
    p = argparse.ArgumentParser(description=f"Backs up the app {app}: its tables and its member list together, in one file.")
    p.add_argument("--data", type=Path, default=Path(data), help=argparse.SUPPRESS)
    does = p.add_subparsers(dest="what", required=True)
    does.add_parser("make", help="make a backup").add_argument("folder", nargs="?", type=Path, help=f"where to (otherwise {folder})")
    does.add_parser("check", help="read a whole backup and say whether it is good").add_argument("file", type=Path)
    back = does.add_parser("restore", help="put a backup back. Close the app first")
    back.add_argument("file", type=Path)
    back.add_argument("--anyway", action="store_true", help="also when it is from another version of the app")
    a = p.parse_args()
    try:
        if a.what == "make":
            if not a.data.is_dir():
                raise Refused(f"There is no data at {a.data}")
            (a.data / "work").mkdir(exist_ok=True)
            with OneAtATime(a.data / "work"):
                path, contents = take(a.data, a.folder or folder, app)
            print(f"Saved in {path}\n{in_words(contents)}")
        elif a.what == "check":
            print(f"This backup is good.\n{in_words(look(a.file))}")
        else:
            contents, old = put_back(a.file, a.data, app, a.anyway)
            print(f"Put back in {a.data}\n{in_words(contents)}" + (f"\nWhat was there is in {old}" if old else "") + "\nPasswords and roles are those of that day too. Start the app with its launcher, which makes the indexes")
    except Refused as no:
        print(f"Not done: {no}", file=sys.stderr)
        return 1
    return 0
