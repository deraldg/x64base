#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: backup
# layer: tool
# owns: one BBS thread per merged PR and published release, from the shipped index, never posted twice
# project: project.x64base.runtime
# lane: AIF-190
# owner: member.derald
# status: candidate
# entry: python tools/backup_tools/shipped_bbs_index.py --shipped <shipped.json> [--post]
# invoked_by: tools/backup_tools/grimwood_backup.ps1
"""shipped_bbs_index.py -- put what shipped on the house BBS.

Reads the shipped index written by github_export.py and opens one thread per
merged PR and per published release on a board (default board.notice):

    SUBJECT  SHIPPED x64base PR 16: <title>
    BODY     Merged 2026-12-10 into development by deraldg. AIF-082.
             Gates: PASS 3, ADVISORY 2. <url> Full text in the nightly github.zip.

A post body is capped at 240 bytes by the store, so the BBS holds the index and
the backup's github.zip holds the full PR text, comments and release files.

Already-posted items are found by reading SYSTHREAD subjects directly (the
"SHIPPED <repo> PR <n>" / "SHIPPED <repo> REL <tag>" prefix is the key), so a
re-run never posts twice. Without --post it only lists what it would post.
With --post it writes the lines to a temporary script, runs it through
./datarun.ps1 (the CLI writes the store directly, so the daemon need not be
up), deletes the script (it holds the login token), then re-reads SYSTHREAD
and fails unless every item is now present.

Exit 0 = nothing pending (or dry run), 1 = a post did not land, 2 = bad input.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unicodedata
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_STORE = REPO_ROOT / "dottalkpp" / "data" / "metadata" / "bbs"
SUBJECT_MAX = 150
BODY_MAX = 240
KEY_RE = re.compile(r"^SHIPPED (\S+) (PR \d+|REL \S+?)(?::|$)")


def read_dbf_column(path: Path, column: str) -> list[str]:
    """Values of one character column of a dBASE table, live rows only.

    The BBS store is the x64 flavour (signature 0x64): its header carries
    extra 32-byte blocks before the field descriptors, so a column's start is
    taken from the descriptor's displacement (bytes 12-15), which x64 and
    FoxPro both fill in. A classic table leaves it 0; then widths are summed.
    """
    data = path.read_bytes()
    n_rec = struct.unpack("<I", data[4:8])[0]
    hdr_len = struct.unpack("<H", data[8:10])[0]
    rec_len = struct.unpack("<H", data[10:12])[0]
    offset, pos, found = 1, 32, None
    while pos < hdr_len and data[pos] != 0x0D:
        name = data[pos:pos + 11].split(b"\0")[0].decode("ascii", "replace")
        displacement = struct.unpack("<I", data[pos + 12:pos + 16])[0]
        width = data[pos + 16]
        if name.upper() == column.upper():
            found = (displacement or offset, width)
        offset += width
        pos += 32
    if found is None:
        raise ValueError(f"{path.name} has no column {column}")
    start, width = found
    values = []
    for i in range(n_rec):
        rec = data[hdr_len + i * rec_len: hdr_len + (i + 1) * rec_len]
        if not rec or rec[:1] == b"*":
            continue
        values.append(rec[start:start + width].decode("latin-1").rstrip())
    return values


def ascii_clean(text: str) -> str:
    """Text the CLI line parser keeps intact: ASCII, no '#', no '&&', no ';', no BODY marker."""
    text = unicodedata.normalize("NFKD", text or "").encode("ascii", "ignore").decode("ascii")
    text = text.replace("&&", "and").replace("#", "").replace(";", ",")
    text = re.sub(r"\bbody\b", "text", text, flags=re.IGNORECASE)
    return " ".join(text.split())


def item_key(item: dict[str, Any]) -> str:
    repo = item["repo"].split("/")[-1]
    tag = f"PR {item['id']}" if item["kind"] == "pr" else f"REL {ascii_clean(item['id'])}"
    return f"SHIPPED {repo} {tag}"


def item_line(item: dict[str, Any], board: str) -> str:
    key = item_key(item)
    subject = ascii_clean(f"{key}: {item['title']}")[:SUBJECT_MAX].rstrip()
    date = (item.get("date") or "")[:10]
    aif = (" " + " ".join(item["aif"][:3]) + ".") if item.get("aif") else ""
    if item["kind"] == "pr":
        gates = item.get("gates") or {}
        gate_txt = (" Gates: " + ", ".join(f"{k} {v}" for k, v in sorted(gates.items())) + ".") if gates else " No gate table."
        body = (f"Merged {date} into {item.get('base') or '?'} by {item.get('merged_by') or '?'}.{aif}{gate_txt} "
                f"{item['url']} Full text in the nightly github.zip.")
    else:
        kind = "pre-release" if item.get("prerelease") else "release"
        mb = (item.get("bytes") or 0) / 1048576
        body = (f"Published {date}, {kind}, {item.get('assets', 0)} files {mb:.1f} MB.{aif} "
                f"{item['url']} Files kept in the nightly github.zip.")
    body = ascii_clean(body)
    if len(body.encode("ascii")) > BODY_MAX:
        body = body[:BODY_MAX].rstrip()
    return f"BBS POST {board} SUBJECT {subject} BODY {body}"


def posted_keys(store: Path) -> set[str]:
    keys = set()
    for subject in read_dbf_column(store / "SYSTHREAD.dbf", "SUBJECT"):
        m = KEY_RE.match(subject)
        if m:
            keys.add(f"SHIPPED {m.group(1)} {m.group(2)}")
    return keys


def find_pwsh() -> str:
    for cand in (r"C:\Program Files\PowerShell\7\pwsh.exe", shutil.which("pwsh") or ""):
        if cand and Path(cand).exists():
            return cand
    raise FileNotFoundError("pwsh not found")


def run_posts(lines: list[str], member: str, token_file: Path) -> int:
    token = token_file.read_text(encoding="utf-8").strip()
    fd, tmp = tempfile.mkstemp(prefix="shipped_bbs_", suffix=".txt")
    try:
        with os.fdopen(fd, "w", encoding="ascii", newline="\n") as fh:
            fh.write(f"USER LOGIN {member} {token}\n")
            for line in lines:
                fh.write(line + "\n")
        datarun = REPO_ROOT / "datarun.ps1"
        cmd = [find_pwsh(), "-NoProfile", "-Command",
               f"& '{datarun}' -CommandLines (Get-Content -LiteralPath '{tmp}')"]
        proc = subprocess.run(cmd, cwd=REPO_ROOT, capture_output=True, text=True, errors="replace")
        out = (proc.stdout or "") + (proc.stderr or "")
        # Only the CLI's result lines (". BBS: posted 137 ..."); never the token.
        for line in out.splitlines():
            if line.startswith(". ") and token not in line:
                print("  " + line)
        return proc.returncode
    finally:
        Path(tmp).unlink(missing_ok=True)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--shipped", required=True, type=Path, help="shipped.json from github_export.py")
    ap.add_argument("--board", default="board.notice")
    ap.add_argument("--member", default="member.ai.claude.cowork")
    ap.add_argument("--token-file", type=Path, help="default: %%LOCALAPPDATA%%\\x64base\\bbs\\tokens\\<member>.token")
    ap.add_argument("--store", type=Path, default=DEFAULT_STORE, help="BBS store folder holding SYSTHREAD.dbf")
    ap.add_argument("--max", type=int, default=60, help="post at most this many in one run")
    ap.add_argument("--post", action="store_true", help="post; without it, list what would be posted")
    args = ap.parse_args(argv)

    try:
        index = json.loads(args.shipped.read_text(encoding="utf-8"))
        done = posted_keys(args.store)
    except (OSError, ValueError) as exc:
        print(f"shipped-bbs: cannot read input: {exc}")
        return 2
    # Oldest first, so the board reads in shipping order.
    pending = [i for i in reversed(index.get("items", [])) if item_key(i) not in done]
    print(f"shipped-bbs: {len(index.get('items', []))} shipped items, {len(done)} already on the BBS, {len(pending)} pending")
    batch = pending[: args.max]
    lines = [item_line(i, args.board) for i in batch]
    if not args.post:
        for line in lines:
            print("  " + line)
        return 0
    if not batch:
        return 0
    token_file = args.token_file or Path(os.environ.get("LOCALAPPDATA", "")) / "x64base" / "bbs" / "tokens" / f"{args.member}.token"
    if not token_file.exists():
        print(f"shipped-bbs: no token file for {args.member}")
        return 2
    rc = run_posts(lines, args.member, token_file)
    after = posted_keys(args.store)
    missing = [item_key(i) for i in batch if item_key(i) not in after]
    print(f"shipped-bbs: datarun exit {rc}; posted {len(batch) - len(missing)} of {len(batch)}")
    for key in missing:
        print(f"  NOT ON THE BBS: {key}")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
