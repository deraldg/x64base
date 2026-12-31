#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the bytes TURBOPACK leaves behind: every kept record's delete flag, and the end-of-file mark
# project: project.x64base.runtime
# lane: AIF-177
# owner: member.derald
# status: candidate
# entry: python src/tests/test_turbopack_eof_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_turbopack_eof_test
"""TURBOPACK keeps the right records and ends the file with one end-of-file mark (0x1A).

Until 2026-12-30 the mark was written just after the header, over the first kept record's delete flag, and the file
ended in a zero byte. LIST looked right, so this test reads the bytes. Found and fixed by Codex.
Exit 0: every case held. Exit 1: at least one did not. Everything is written to a temporary folder.
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

# table name, records before, records that must be left
CASES = [
    ("NONELEFT", b"*GONE*ALSO", b""),
    ("ONELEFT", b" KEEP*GONE", b" KEEP"),
    ("LASTLEFT", b"*GONE KEEP", b" KEEP"),
    ("BOTHLEFT", b" KEEP ALSO", b" KEEP ALSO"),
]


def table(records):
    """A dBASE III table with one field, NAME C(4)."""
    header = bytearray(65)
    struct.pack_into("<4BIHH", header, 0, 3, 124, 1, 1, len(records) // 5, 65, 5)
    header[32:36] = b"NAME"
    header[43] = ord("C")
    header[48] = 4
    header[64] = 0x0D
    return bytes(header) + records + b"\x1a"


def main(engine):
    engine = Path(engine).resolve()
    failed = 0
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        data = root / "data"
        for sub in ("dbf", "indexes", "lmdb", "workspaces", "scripts", "tmp"):
            (data / sub).mkdir(parents=True)
        # A copy of the program beside its own data folder never finds the developer's data.
        libraries = [f for pattern in ("*.dll", "*.so", "*.so.*", "*.dylib") for f in engine.parent.glob(pattern)]
        for file in (engine, *libraries):
            shutil.copy2(file, root / file.name)
        lines = []
        for name, before, _ in CASES:
            (data / "dbf" / f"{name}.dbf").write_bytes(table(before))
            lines += [f"USE {name} NOINDEX", "TURBOPACK", "CLOSE"]
        script = root / "check.dts"
        script.write_text("\n".join(lines) + "\n", encoding="ascii")
        env = dict(os.environ, DOTTALKPP_DATA=str(data), DOTTALK_DATA=str(data), X64BASE_BBS_STATE=str(root / "bbs"))
        run = subprocess.run([root / engine.name, "--script", script], cwd=data, env=env, stdin=subprocess.DEVNULL,
                             capture_output=True, encoding="utf-8", errors="replace", timeout=120)
        for name, before, after in CASES:
            raw = (data / "dbf" / f"{name}.dbf").read_bytes()
            count = struct.unpack_from("<I", raw, 4)[0]
            good = raw[65:] == after + b"\x1a" and count == len(after) // 5 and raw[8:65] == table(before)[8:65]
            print(f"{'ok  ' if good else 'FAIL'} {name}: count {count}, bytes {raw[65:]!r}, wanted {after + bytes([0x1A])!r}")
            failed += not good
        if failed:
            print(run.stdout, run.stderr)
    print(f"{len(CASES) - failed} of {len(CASES)} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(sys.argv[1]))
