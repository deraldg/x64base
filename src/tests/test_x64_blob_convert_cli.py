# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of FIELDMGR MODIFY <field> TYPE W (DQ-0084 B5)
# project: project.x64base.runtime
# lane: AIF-070
# owner: member.derald
# status: candidate
# entry: python src/tests/test_x64_blob_convert_cli.py --cli <dottalkpp exe>
# invoked_by: Check-BLOBB5-Windows.ps1, manual
"""FIELDMGR MODIFY ... TYPE W through the real CLI (2026-12-18 PT).

No writer makes a binary-flagged x64 memo, so the fixture is made from a BLOB
table: the CLI creates SANDBOX B5E2E with PIC W (SQLSEL X'..', NULL, X''), then
this script turns PIC back into the old shape by hand (type byte 'M', binary
bit 0x04 set, table BLOB flag 0x20 cleared). The CLI must then refuse a text
memo and a numeric field, convert PIC, print the check line, and read the same
bytes (SHA-256 from hashlib) after a reopen. B5E2E is erased at both ends.
"""
import argparse
import hashlib
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

DATA = Path(__file__).resolve().parents[2] / "dottalkpp" / "data"
LARGE_HEADER = 32 + 64      # VfpHeader + LargeHeaderExtension
FLAGS_AT = 32 + 32          # LargeHeaderExtension.table_flags


def run(cli, lines):
    with tempfile.NamedTemporaryFile("w", suffix=".dts", delete=False, encoding="ascii") as f:
        f.write("\n".join(["SET ECHO OFF", "SET TALK OFF", "STOP_ON_ERROR OFF",
                           "SET PATH DBF dbf/sandbox", "WORKSPACE CLOSE ALL"] + lines) + "\n")
        path = f.name
    try:
        p = subprocess.run([cli, "--script", path], cwd=str(DATA), capture_output=True,
                           text=True, errors="replace", timeout=300)
        return [re.sub(r"^(\. )+", "", ln.strip()) for ln in (p.stdout + p.stderr).splitlines()]
    finally:
        os.unlink(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cli", required=True)
    cli = str(Path(ap.parse_args().cli).resolve())
    results = []

    def check(name, ok, detail=""):
        results.append(ok)
        print(f"B5CLI {name}: {'PASS' if ok else 'FAIL'}{(' -- ' + detail) if detail else ''}")

    run(cli, ["ERASE B5E2E CONFIRM",
              "CREATE X64 B5E2E (ID N(4,0), PIC W NULL, NOTE M)",
              "SQLSEL INSERT INTO B5E2E (ID, PIC, NOTE) VALUES (1, X'00FF0D0A1A', 'n1')",
              "SQLSEL INSERT INTO B5E2E (ID, PIC, NOTE) VALUES (2, NULL, 'n2')",
              "SQLSEL INSERT INTO B5E2E (ID, PIC, NOTE) VALUES (3, X'', 'n3')",
              "USE"])
    dbf = DATA / "dbf" / "sandbox" / "B5E2E.dbf"
    b = bytearray(dbf.read_bytes())
    d = LARGE_HEADER + 32  # PIC is field 2
    ok = b[d + 11] == ord("W")
    b[d + 11] = ord("M")
    b[d + 18] |= 0x04
    flags = struct.unpack_from("<I", b, FLAGS_AT)[0]
    struct.pack_into("<I", b, FLAGS_AT, flags & ~0x20)
    dbf.write_bytes(bytes(b))
    check("FIXTURE", ok and (flags & 0x20), "PIC W made into a binary-flagged M")

    out = run(cli, ["USE B5E2E",
                    "FIELDMGR MODIFY NOTE TYPE W",
                    "FIELDMGR MODIFY ID TYPE W",
                    "FIELDMGR MODIFY PIC TYPE W",
                    "USE", "USE B5E2E",
                    "GOTO 1", '? "B5S|" + SHA256(PIC)',
                    "GOTO 2", '? "B5N|"', "? ISNULL(PIC)",
                    "GOTO 3", '? "B5L|" + LTRIM(STR(LEN(PIC)))',
                    "USE", "ERASE B5E2E CONFIRM"])
    text = "\n".join(out)
    check("R1", "NOTE is a text memo" in text and "nothing was changed" in text, "a text memo is refused")
    check("R2", "ID is N(4)" in text, "a numeric field is refused")
    want_line = "FIELDMGR MODIFY: BLOB PIC: 2 value(s), 5 byte(s), 1 NULL, sha256 "
    check("C1", want_line in text and "PIC is now a BLOB (W)" in text, "converted, check line printed")
    sha = hashlib.sha256(bytes.fromhex("00FF0D0A1A")).hexdigest()
    nul = False
    for i, ln in enumerate(out):
        if ln == "B5N|" and i + 1 < len(out):
            nul = out[i + 1] == ".T."
    check("C2", f"B5S|{sha}" in out and nul and "B5L|0" in out,
          "after reopen: same bytes, NULL kept, empty kept")
    check("CLEAN", not dbf.exists(), "B5E2E erased")
    allok = all(results)
    print("B5CLI RESULT:", "PASS" if allok else "FAIL")
    if not allok:
        print("\n".join(out))
    return 0 if allok else 1


if __name__ == "__main__":
    sys.exit(main())
