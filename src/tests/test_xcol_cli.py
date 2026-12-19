# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of BUILDCOL on torn, damaged and multi-block column copies, and writes from other processes (columnar C1b, C1c)
# project: project.x64base.runtime
# lane: columnar_storage
# owner: member.derald
# status: candidate
# entry: python src/tests/test_xcol_cli.py --cli <dottalkpp exe>
# invoked_by: Check-C1B-Windows.ps1, manual
"""BUILDCOL / .xcol through the real CLI (2026-12-19 PT, columnar lane C1b).

The CLI creates SANDBOX XCT20K (20,000 rows through IMPORTSQL, so the copy
has three 8,192-row blocks, with blank numbers and dates), builds the column
copy with VERIFY, then this script damages the file by hand the ways a crash
or a bad disk can:

  TORN      the file cut short          -> STATUS says unusable (torn)
  NOFOOTER  the last bytes overwritten  -> unusable
  HEADER    one header byte flipped     -> unusable (header checksum)
  BODY      one value byte flipped      -> STATUS reads the header only, so
                                           VERIFY ONLY must catch it
  JUNK      not an .xcol file at all    -> unusable
  REBUILD   BUILDCOL over a damaged copy -> fresh again, VERIFY PASS
  CROSS-W   another CLI process opens the table and writes one value
            -> STATUS in a third process: stale (write generation N -> N+1)
  CROSS-R   another process only reads (LIST, COUNT FOR, SQLSEL SELECT)
            -> still fresh

and checks the engine never calls a damaged copy fresh. XCT20K is erased at
both ends.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

DATA = Path(__file__).resolve().parents[2] / "dottalkpp" / "data"
SANDBOX = DATA / "dbf" / "sandbox"
ROWS = 20000


def run(cli, lines):
    with tempfile.NamedTemporaryFile("w", suffix=".dts", delete=False, encoding="ascii") as f:
        f.write("\n".join(["SET ECHO OFF", "SET TALK OFF", "STOP_ON_ERROR OFF",
                           "SET PATH DBF dbf/sandbox"] + lines) + "\n")
        path = f.name
    try:
        p = subprocess.run([cli, "--script", path], cwd=str(DATA), capture_output=True,
                           text=True, errors="replace", timeout=600)
        return [re.sub(r"^(\. )+", "", ln.strip()) for ln in (p.stdout + p.stderr).splitlines()]
    finally:
        os.unlink(path)


def grab(out, prefix):
    return [ln for ln in out if ln.startswith(prefix)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cli", required=True)
    cli = str(Path(ap.parse_args().cli).resolve())
    results = []

    def check(name, ok, detail=""):
        results.append(bool(ok))
        print(f"XCOLCLI {name}: {'PASS' if ok else 'FAIL'}{(' -- ' + detail) if detail else ''}")

    SANDBOX.mkdir(parents=True, exist_ok=True)
    psv = SANDBOX / "xct20k.psv"
    with open(psv, "w", encoding="ascii", newline="\n") as f:
        f.write("A|B|C|D\n")
        for i in range(ROWS):
            c = "" if i % 97 == 0 else f"{(i % 10000) / 100:.2f}"
            d = "" if i % 89 == 0 else f"{1992 + i % 30:04d}-{1 + i % 12:02d}-{1 + i % 28:02d}"
            f.write(f"{i}|K{(i * 7919) % 1000000:09d}|{c}|{d}\n")

    xcol = SANDBOX / "XCT20K.xcol"
    try:
        out = run(cli, ["ERASE TABLE XCT20K CONFIRM",
                        "CREATE X64 XCT20K (A N(10,0), B C(12), C N(12,2), D D)",
                        "IMPORTSQL FILE dbf/sandbox/xct20k.psv TO XCT20K",
                        "BUILDCOL VERIFY", "BUILDCOL STATUS", "USE"])
        b = grab(out, "BUILDCOL: ")
        v = grab(out, "BUILDCOL VERIFY")
        s = grab(out, "XCOL ")
        check("BUILD", b and b[0].startswith(f"BUILDCOL: {ROWS} rows, 4 columns, 3 blocks"), b[0] if b else "no BUILDCOL line")
        check("VERIFY", v and v[0] == f"BUILDCOL VERIFY: PASS, {ROWS} rows, {ROWS * 4} values match the table",
              v[0] if v else "no VERIFY line")
        check("FRESH", s and ": fresh," in s[0], s[0] if s else "no XCOL line")
        good = xcol.read_bytes() if xcol.exists() else b""
        check("FILE", len(good) > 128 + 24 and good[:4] == b"XCOL", f"{len(good)} bytes")
        if not good:
            return 1

        def status_after(name, data, want):
            xcol.write_bytes(data)
            o = run(cli, ["USE XCT20K", "BUILDCOL STATUS", "BUILDCOL VERIFY ONLY", "USE"])
            st = grab(o, "XCOL ")
            vf = grab(o, "BUILDCOL VERIFY")
            line = st[0] if st else ""
            ok = (want in line) and ": fresh," not in line and vf and vf[0].startswith("BUILDCOL VERIFY: FAIL")
            check(name, ok, line + " | " + (vf[0] if vf else "no VERIFY line"))

        status_after("TORN", good[: len(good) // 2], "unusable (")
        nf = bytearray(good)
        nf[-24:-16] = b"XXXXXXXX"
        status_after("NOFOOTER", bytes(nf), "unusable (no footer")
        hd = bytearray(good)
        hd[16] ^= 0x01            # write-generation stamp byte
        status_after("HEADER", bytes(hd), "unusable (header checksum")
        status_after("JUNK", b"not a column copy" * 20, "unusable (")

        bd = bytearray(good)
        bd[128 + ROWS // 3] ^= 0x40   # inside the first block's data
        xcol.write_bytes(bytes(bd))
        o = run(cli, ["USE XCT20K", "BUILDCOL STATUS", "BUILDCOL VERIFY ONLY", "USE"])
        vf = grab(o, "BUILDCOL VERIFY")
        check("BODY", vf and vf[0].startswith("BUILDCOL VERIFY: FAIL"), vf[0] if vf else "no VERIFY line")

        o = run(cli, ["USE XCT20K", "BUILDCOL VERIFY", "BUILDCOL STATUS", "USE"])
        vf = grab(o, "BUILDCOL VERIFY")
        st = grab(o, "XCOL ")
        check("REBUILD", vf and vf[0].startswith("BUILDCOL VERIFY: PASS") and st and ": fresh," in st[0],
              (vf[0] if vf else "") + " | " + (st[0] if st else ""))
        # A write and a read from OTHER processes (columnar C1c).
        run(cli, ["USE XCT20K", "BUILDCOL", "USE"])
        run(cli, ["USE XCT20K", "GO 5", "REPLACE C WITH 1.25", "USE"])
        o = run(cli, ["USE XCT20K", "BUILDCOL STATUS", "USE"])
        st = grab(o, "XCOL ")
        m = re.search(r"stale \(write generation (\d+) -> (\d+)\)", st[0] if st else "")
        check("CROSS-W", m and int(m.group(2)) == int(m.group(1)) + 1, st[0] if st else "no XCOL line")
        run(cli, ["USE XCT20K", "BUILDCOL", "USE"])
        run(cli, ["USE XCT20K", "LIST NEXT 3", "COUNT FOR C > 50", "SQLSEL SELECT COUNT(*) AS N FROM XCT20K", "USE"])
        o = run(cli, ["USE XCT20K", "BUILDCOL STATUS", "BUILDCOL VERIFY ONLY", "USE"])
        st = grab(o, "XCOL ")
        vf = grab(o, "BUILDCOL VERIFY")
        check("CROSS-R", st and ": fresh," in st[0] and vf and vf[0].startswith("BUILDCOL VERIFY: PASS"),
              (st[0] if st else "") + " | " + (vf[0] if vf else ""))
        check("NOTMP", not (SANDBOX / "XCT20K.xcol.tmp").exists(), "no .tmp file left")
    finally:
        run(cli, ["ERASE TABLE XCT20K CONFIRM"])
        try:
            psv.unlink()
        except FileNotFoundError:
            pass
        check("CLEAN", not xcol.exists() and not (SANDBOX / "XCT20K.dbf").exists(), "XCT20K erased")

    passed = sum(results)
    print(f"XCOLCLI: {passed}/{len(results)} PASS")
    return 0 if passed == len(results) else 1


if __name__ == "__main__":
    sys.exit(main())
