#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: backup
# layer: tool
# owns: telling the watcher outside this machine that a backup step finished (heartbeat.json)
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/backup_tools/backup_heartbeat.py whole_run_utc [--url URL] [--at ISO-UTC]
# invoked_by: tools/backup_tools/grimwood_backup.ps1, tools/backup_tools/restore_backup.py
"""backup_heartbeat.py -- say "this step finished at this time" outside this machine.

A machine that is off, asleep or broken cannot report that its backup did not run. So
each step that finishes writes its time to heartbeat.json on the `heartbeat` branch of
the private backup repository, and a daily check there emails the owner when a time gets
too old (watch.py in that repository, with the limits).

The file holds the names of steps and their times, nothing else. The branch always has
one commit. It lies outside refs/backup/*, so the nightly push does not prune it.

Exit codes: 0 sent, 1 not sent. A backup never fails because this did.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import subprocess
import sys
import tempfile

URL = "https://github.com/deraldg/x64base-backup.git"
REF = "refs/heads/heartbeat"
KINDS = ("whole_run_utc", "versioned_utc", "offline_utc", "restore_test_utc")


def git(repo: str, *args: str, stdin: str | None = None) -> str:
    r = subprocess.run(["git", "-C", repo, "-c", "user.name=x64base backup", "-c", "user.email=backup@localhost",
                        *args], input=None if stdin is None else stdin.encode(), capture_output=True, timeout=120)
    if r.returncode:
        raise OSError(f"git {args[0]} exited {r.returncode}: {r.stderr.decode('utf-8', 'replace').strip()[:300]}")
    return r.stdout.decode("utf-8", "replace").strip()


def send(kind: str, at: dt.datetime | None = None, url: str = URL, tries: int = 3) -> None:
    """Raises OSError when it could not be sent."""
    if kind not in KINDS:
        raise ValueError(f"unknown step {kind!r}")
    stamp = (at or dt.datetime.now(dt.timezone.utc)).astimezone(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    with tempfile.TemporaryDirectory(prefix="x64beat-") as repo:
        git(repo, "init", "-q", "--bare")
        for left in range(tries - 1, -1, -1):
            old, beat = "", {}
            if git(repo, "ls-remote", url, REF):
                git(repo, "fetch", "-q", "--depth=1", url, REF)
                old = git(repo, "rev-parse", "FETCH_HEAD")
                beat = json.loads(git(repo, "show", "FETCH_HEAD:heartbeat.json"))
            beat[kind] = stamp
            blob = git(repo, "hash-object", "-w", "--stdin", stdin=json.dumps(beat, indent=1, sort_keys=True) + "\n")
            tree = git(repo, "mktree", stdin=f"100644 blob {blob}\theartbeat.json\n")
            commit = git(repo, "commit-tree", tree, "-m", "heartbeat")
            try:        # refused when another step wrote in between; then read it again
                git(repo, "push", "-q", f"--force-with-lease={REF}:{old}", url, f"{commit}:{REF}")
                return
            except OSError:
                if not left:
                    raise


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Tell the outside watcher that a backup step finished.")
    ap.add_argument("kind", choices=KINDS)
    ap.add_argument("--url", default=URL)
    ap.add_argument("--at", help="UTC time, ISO 8601 (default: now)")
    a = ap.parse_args(argv)
    at = dt.datetime.fromisoformat(a.at.replace("Z", "+00:00")) if a.at else None
    try:
        send(a.kind, at, a.url)
    except (OSError, ValueError, subprocess.TimeoutExpired) as e:
        print(f"heartbeat: NOT SENT -- {e}")
        return 1
    print(f"heartbeat: {a.kind} sent")
    return 0


if __name__ == "__main__":
    sys.exit(main())
