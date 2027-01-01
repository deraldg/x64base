#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: backup
# layer: tool
# owns: bringing the Claude project's own files and notes to the owner's machine, locked on the way
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/backup_tools/project_files.py setup --to FOLDER | send --files DIR [--notes DIR] | fetch
# invoked_by: a weekly run in the project (send), versioned_backup.py nightly (fetch), the owner (setup)
"""project_files.py -- a copy of the project's cloud files on the machine that is backed up.

The machine cannot reach those files and the project cannot reach the machine, so they
travel over the `project-files` branch of the private backup repository, encrypted.

    setup --to FOLDER   once, on the machine: makes the key and puts its public half on the branch
    send --files DIR [--notes DIR]
                        in the project: packs what is new since the last time, locks it, pushes it
    fetch               on the machine: unlocks the packs that are new and adds them to FOLDER

THE KEY never leaves the machine. What is sent can be locked by anyone and opened only there
(openssl cms, AES-256-GCM). It is not in any backup either: when it is lost, run `setup`
again. What was fetched is in the ordinary backups by then.

NOTHING IS DELETED in FOLDER when it goes in the project. The branch shows no file names:
seen.txt holds one hash for each file sent, so that only new and changed ones go again.
LEFT OUT: *.tar.gz and *.partNN (release packages, made again by a build) and secrets by name.

Exit codes: 0 done, 1 failed, 2 not set up.
"""
from __future__ import annotations

import argparse
import datetime as dt
import fnmatch
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

URL = "https://github.com/deraldg/x64base-backup.git"
BRANCH = "project-files"
PART = 45_000_000                # GitHub refuses a file over 100 MB
NEVER = ("*.tar.gz", "*.part[0-9]*", "*.token", ".env", "secret.json", "smtp_cred.xml", "*.pem", "*.pfx")
CERT, SEEN = "public_key.pem", "seen.txt"


class PackError(Exception):
    pass


def home() -> Path:
    base = os.environ.get("LOCALAPPDATA") or os.path.expanduser("~/.local/share")
    return Path(os.environ.get("X64BASE_BACKUP_HOME") or Path(base) / "x64base" / "backup")


def run(args: list, ok=(0,), stdin: bytes | None = None, env: dict | None = None) -> bytes:
    r = subprocess.run([str(a) for a in args], input=stdin, capture_output=True, timeout=1800, env=env)
    if r.returncode not in ok:
        raise PackError(f"{Path(str(args[0])).name} {args[1]} exited {r.returncode}: "
                        f"{r.stderr.decode('utf-8', 'replace').strip()[-400:]}")
    return r.stdout


def openssl() -> str:
    """Git for Windows brings one that is not on PATH."""
    git = shutil.which("git")
    near = [p / d / "bin" / "openssl.exe" for p in Path(git).resolve().parents for d in ("usr", "mingw64")] if git else []
    exe = shutil.which("openssl") or next((str(p) for p in near if p.is_file()), None)
    if not exe:
        raise PackError("openssl was not found (it comes with Git for Windows)")
    return exe


class Branch:
    """The branch, without its large files: they are read one at a time when asked for."""

    def __init__(self, scratch: str, url: str):
        self.git_dir = Path(scratch, "git")
        self.git_dir.mkdir()
        self.git("init", "-q", "--bare")
        self.git("remote", "add", "origin", url)
        self.git("config", "remote.origin.promisor", "true")
        self.git("config", "remote.origin.partialclonefilter", "blob:none")
        self.exists = bool(self.git("ls-remote", "origin", f"refs/heads/{BRANCH}"))
        if self.exists:
            self.git("fetch", "-q", "--depth=1", "--filter=blob:none", "origin", f"refs/heads/{BRANCH}:refs/heads/{BRANCH}")
            self.git("read-tree", BRANCH)

    def git(self, *args, stdin: bytes | None = None) -> bytes:
        return run(["git", "-C", self.git_dir, "-c", "user.name=x64base backup", "-c",
                    "user.email=backup@localhost", "-c", "gc.auto=0", *args], stdin=stdin)

    def names(self) -> list[str]:
        return self.git("ls-tree", "-r", "--name-only", BRANCH).decode().split("\n")[:-1] if self.exists else []

    def read(self, name: str) -> bytes:
        return self.git("cat-file", "blob", f"{BRANCH}:{name}")

    def push(self, files: dict[str, bytes], message: str) -> None:
        """One commit on top. Never forced: a push by somebody else in between makes this one fail."""
        for name, data in files.items():
            blob = self.git("hash-object", "-w", "--stdin", stdin=data).decode().strip()
            self.git("update-index", "--add", "--cacheinfo", f"100644,{blob},{name}")
        tree = self.git("write-tree", "--missing-ok").decode().strip()
        parent = ["-p", BRANCH] if self.exists else []
        commit = self.git("commit-tree", tree, *parent, "-m", message).decode().strip()
        self.git("push", "-q", "origin", f"{commit}:refs/heads/{BRANCH}")
        self.git("update-ref", f"refs/heads/{BRANCH}", commit)
        self.exists = True


# ------------------------------------------------------------------ in the project
def choose(root: Path, seen: set[str]) -> tuple[list[Path], set[str]]:
    new, marks = [], set()
    for folder, _, names in os.walk(root):
        for name in names:
            p = Path(folder, name)
            if p.is_symlink() or any(fnmatch.fnmatchcase(name.lower(), x) for x in NEVER):
                continue
            st = p.stat()
            mark = hashlib.sha256(f"{p.relative_to(root).as_posix()}|{st.st_size}|{int(st.st_mtime)}".encode()).hexdigest()
            marks.add(mark)
            if mark not in seen:
                new.append(p)
    return sorted(new), marks


def send(files: Path, notes: Path | None, url: str = URL) -> str:
    if not files.is_dir() or not any(files.iterdir()):
        raise PackError(f"{files} is missing or empty; nothing was sent")
    with tempfile.TemporaryDirectory(prefix="x64pack-") as t:
        b = Branch(t, url)
        have = b.names()
        if CERT not in have:
            raise PackError("no public key on the branch: run `setup` on the machine first")
        Path(t, CERT).write_bytes(b.read(CERT))
        seen = set(b.read(SEEN).decode().split()) if SEEN in have else set()
        new, marks = choose(files, seen)
        said = sorted(p for p in notes.rglob("*") if p.is_file()) if notes else []
        if not new and not said:
            b.push({"last_sent.txt": f"{dt.datetime.now(dt.timezone.utc):%Y-%m-%dT%H:%M:%SZ}\n".encode()}, "nothing new")
            return "nothing new"
        plain, locked = Path(t, "plain"), Path(t, "locked")
        with tarfile.open(plain, "w:gz", compresslevel=6) as tar:
            for kind, root, some in (("files", files, new), ("notes", notes, said)):
                for p in some:
                    tar.add(p, f"{kind}/{p.relative_to(root).as_posix()}", recursive=False)
        run([openssl(), "cms", "-encrypt", "-binary", "-stream", "-aes-256-gcm", "-outform", "DER", "-in", plain,
             "-out", locked, "-recip", Path(t, CERT), "-keyopt", "rsa_padding_mode:oaep"])
        plain.unlink()
        now = dt.datetime.now(dt.timezone.utc)
        name, n, digest = f"{now:%Y%m%dT%H%M%SZ}", 0, hashlib.sha256()
        with open(locked, "rb") as f:
            while part := f.read(PART):
                digest.update(part)
                b.push({f"{name}/part.{n:03}": part}, f"{name} part {n}")
                n += 1
        b.push({f"{name}/pack.json": json.dumps({"parts": n, "sha256": digest.hexdigest()}).encode(),
                SEEN: ("\n".join(sorted(seen | marks)) + "\n").encode(),
                "last_sent.txt": f"{now:%Y-%m-%dT%H:%M:%SZ}\n".encode()}, f"{name} complete")
        return f"{len(new)} files and {len(said)} notes sent as {name}, {locked.stat().st_size / 1e6:.1f} MB in {n} parts"


# ------------------------------------------------------------------ on the machine
def load() -> dict:
    p = home() / "project_files.json"
    return json.loads(p.read_text(encoding="utf-8")) if p.is_file() else {}


def save(value: dict) -> None:
    part = home() / "project_files.json.part"
    part.write_text(json.dumps(value, indent=1), encoding="utf-8")
    os.replace(part, home() / "project_files.json")


def only_owner(path: Path) -> None:
    """On Windows a file is open to whoever may read its folder. There that includes other programs' accounts."""
    if os.name != "nt":
        return                                            # made with mode 600
    system32 = Path(os.environ["SystemRoot"], "System32")      # PATH can hold another whoami
    me = run([system32 / "whoami.exe", "/user", "/fo", "csv", "/nh"]).decode("utf-8", "replace").strip().rsplit(",", 1)[1].strip('"')
    system, admins = "S-1-5-18", "S-1-5-32-544"
    run([system32 / "icacls.exe", path, "/inheritance:r", "/grant:r", *(f"*{sid}:(F)" for sid in (me, system, admins))])


def setup(to: Path, url: str = URL) -> None:
    key = home() / "project_files_key.pem"
    home().mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="x64pack-") as t:
        cert = Path(t, CERT)
        if not key.is_file():
            part = Path(str(key) + ".part")
            part.touch(mode=0o600)
            # Its own small settings file: the one openssl looks for is not always installed on Windows.
            conf = Path(t, "conf")
            conf.write_text("[req]\ndistinguished_name=dn\nprompt=no\n[dn]\nCN=x64base project files\n")
            run([openssl(), "req", "-x509", "-newkey", "rsa:3072", "-nodes", "-days", "36500", "-config", conf,
                 "-keyout", part, "-out", cert])
            part.write_bytes(part.read_bytes() + cert.read_bytes())
            os.replace(part, key)
        only_owner(key)
        text = key.read_bytes()
        Branch(t, url).push({CERT: text[text.index(b"-----BEGIN CERTIFICATE"):]}, "public key")
    to.mkdir(parents=True, exist_ok=True)
    save({"done": [], **load(), "to": str(to.resolve())})


def fetch(url: str = URL) -> tuple[int, dt.datetime | None]:
    """-> how many packs were added, and when the project last sent something."""
    c = load()
    if not c:
        raise PackError("not set up on this machine: run `setup` first")
    with tempfile.TemporaryDirectory(prefix="x64pack-", ignore_cleanup_errors=True) as t:
        b = Branch(t, url)
        have = b.names()
        packs = [n.split("/")[0] for n in sorted(have) if n.endswith("/pack.json") and n.split("/")[0] not in c["done"]]
        for name in packs:
            about = json.loads(b.read(f"{name}/pack.json"))
            locked, plain, digest = Path(t, "locked"), Path(t, "plain"), hashlib.sha256()
            with open(locked, "wb") as f:
                for i in range(about["parts"]):
                    part = b.read(f"{name}/part.{i:03}")
                    digest.update(part)
                    f.write(part)
            if digest.hexdigest() != about["sha256"]:
                raise PackError(f"{name} is damaged: its checksum is not the one that was sent")
            run([openssl(), "cms", "-decrypt", "-binary", "-inform", "DER", "-in", locked, "-out", plain,
                 "-inkey", home() / "project_files_key.pem"])
            with tarfile.open(plain, "r:gz") as tar:
                tar.extractall(c["to"], filter="data")
            c["done"].append(name)
            save(c)
        last = None
        if "last_sent.txt" in have:
            last = dt.datetime.fromisoformat(b.read("last_sent.txt").decode().strip().replace("Z", "+00:00"))
        return len(packs), last


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="The project's cloud files, encrypted, to the machine that is backed up.")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("setup")
    p.add_argument("--to", type=Path, required=True, help="the folder that will hold them")
    p = sub.add_parser("send")
    p.add_argument("--files", type=Path, required=True)
    p.add_argument("--notes", type=Path)
    sub.add_parser("fetch")
    ap.add_argument("--url", default=URL)
    a = ap.parse_args(argv)
    try:
        if a.cmd == "setup":
            setup(a.to, a.url)
            print(f"Set up. The project's files will be added to {a.to}")
        elif a.cmd == "send":
            print(send(a.files, a.notes, a.url))
        else:
            n, last = fetch(a.url)
            print(f"{n} new packs; the project last sent something {last.astimezone():%Y-%m-%d %I:%M %p}" if last
                  else "nothing has been sent yet")
    except (PackError, OSError, ValueError, subprocess.TimeoutExpired, tarfile.TarError) as e:
        print(f"project files: STOPPED -- {e}")
        return 2 if "setup" in str(e) else 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
