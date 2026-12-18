# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: the pydottalk BLOB round trip (DQ-0084 B4): CLI writes, Python reads; Python writes, CLI reads
# project: project.x64base.runtime
# lane: AIF-070
# owner: member.derald
# status: candidate
# entry: python bindings/pydottalk/src/test_blob.py --cli <dottalkpp exe> --module-dir <dir with pydottalk>
# invoked_by: Check-BLOBB4-Windows.ps1, manual
"""pydottalk BLOB round trip (DQ-0084 phase B4, 2026-12-18 PT).

What it proves, each step printed as one PYBLOB line and graded at the end:
  R1  rows the CLI wrote (SQLSEL X'..') read back as bytes: get_blob, get_field,
      read_record and scan_records agree; NULL is None, the empty BLOB is b"".
  W1  set_blob stores 76,800 bytes (all 256 byte values), b"" and None, and the
      CLI's SHA256/LEN read exactly what Python wrote (hashlib computes the
      expected digests independently).
  W2  copy-on-write: rewriting a BLOB leaves another row's bytes untouched.
  F1  refusals: str into a BLOB, a non-BLOB field, NULL into a field not
      declared NULL, text through set/set_field, over set_blob_max; each
      leaves the stored bytes as they were.
  P1  after close and reopen Python reads its own bytes back.
The table is SANDBOX PYBLOB under dottalkpp/data/dbf/sandbox, erased at both
ends by the CLI. Exit 0 = every step PASS.
"""
import argparse
import hashlib
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
DATA = REPO / "dottalkpp" / "data"

results = []


def check(name, ok, detail=""):
    results.append((name, bool(ok)))
    print(f"PYBLOB {name}: {'PASS' if ok else 'FAIL'}{(' -- ' + detail) if detail else ''}")


def run_cli(cli, lines):
    with tempfile.NamedTemporaryFile("w", suffix=".dts", delete=False, encoding="ascii") as f:
        f.write("\n".join(lines) + "\n")
        path = f.name
    try:
        p = subprocess.run([cli, "--script", path], cwd=str(DATA), capture_output=True,
                           text=True, errors="replace", timeout=300)
        return p.stdout + p.stderr
    finally:
        os.unlink(path)


PRELUDE = ["SET ECHO OFF", "SET TALK OFF", "STOP_ON_ERROR OFF",
           "SET PATH DBF dbf/sandbox", "SET PATH INDEXES indexes/sandbox",
           "SET PATH LMDB lmdb/sandbox", "WORKSPACE CLOSE ALL"]


def cli_digests(cli):
    lines = PRELUDE + ["USE PYBLOB"]
    for n in range(1, 6):
        # One line per fact. The engine has no IIF, so the NULL test prints on the
        # line after its PYN marker.
        lines += [f"GOTO {n}",
                  f'? "PYN|{n}|"', "? ISNULL(PIC)",
                  f'? "PYL|{n}|" + LTRIM(STR(LEN(PIC)))',
                  f'? "PYS|{n}|" + SHA256(PIC)']
    lines += ["USE"]
    out = run_cli(cli, lines)
    facts = {}
    pending = None
    for ln in out.splitlines():
        ln = re.sub(r"^(\. )+", "", ln.strip())  # script prompts, not the .T. dot
        if pending is not None:
            facts[("PYN", pending)] = "NULL" if ln == ".T." else "SET"
            pending = None
            continue
        if ln[:4] in ("PYN|", "PYL|", "PYS|"):
            parts = ln.split("|")
            if ln[:3] == "PYN":
                pending = int(parts[1])
            else:
                facts[(ln[:3], int(parts[1]))] = parts[2]
    got = {}
    for n in range(1, 6):
        if facts.get(("PYN", n)) == "NULL":
            got[n] = ["NULL"]
        else:
            got[n] = [facts.get(("PYL", n)), facts.get(("PYS", n))]
    return got, out


def expect(b):
    return ["NULL"] if b is None else [str(len(b)), hashlib.sha256(b).hexdigest()]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cli", required=True, help="dottalkpp executable")
    ap.add_argument("--module-dir", required=True, help="directory holding the pydottalk module")
    args = ap.parse_args()
    sys.path.insert(0, args.module_dir)
    if hasattr(os, "add_dll_directory"):  # Windows: the module's DLLs (lmdb, sodium)
        for d in (args.module_dir, str(Path(args.cli).resolve().parent)):
            if os.path.isdir(d):
                os.add_dll_directory(d)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import pydottalk  # noqa: E402
    from table import Table  # noqa: E402

    print("PYBLOB module:", pydottalk.version())
    setup = run_cli(args.cli, PRELUDE + [
        "ERASE PYBLOB CONFIRM",
        "SELECT 1",
        "CREATE X64 PYBLOB (ID N(4,0), PIC W NULL, PIC2 W, NOTE C(10))",
        "SQLSEL INSERT INTO PYBLOB (ID, PIC, PIC2, NOTE) VALUES (1, X'00FF0D0A1A', X'AA', 'one')",
        "SQLSEL INSERT INTO PYBLOB (ID, PIC, PIC2, NOTE) VALUES (2, NULL, X'BB', 'two')",
        "SQLSEL INSERT INTO PYBLOB (ID, PIC, PIC2, NOTE) VALUES (3, X'', X'CC', 'three')",
        "SQLSEL INSERT INTO PYBLOB (ID, PIC, PIC2, NOTE) VALUES (4, X'01', X'DD', 'four')",
        "SQLSEL INSERT INTO PYBLOB (ID, PIC, PIC2, NOTE) VALUES (5, X'02', X'EE', 'five')",
        "USE"])
    dbf = DATA / "dbf" / "sandbox" / "PYBLOB.dbf"
    if not dbf.exists():
        print(setup)
        check("SETUP", False, "the CLI did not create PYBLOB")
        return 1

    a = pydottalk.xbase.DbArea()
    a.open(str(dbf))
    # R1 -- what the CLI wrote reads back as bytes.
    want = {1: b"\x00\xff\r\n\x1a", 2: None, 3: b"", 4: b"\x01", 5: b"\x02"}
    ok = True
    for n, b in want.items():
        a.goto_rec(n)
        a.read_current()
        rec = a.read_record()
        g = a.get_blob("PIC")
        ok = ok and g == b and rec["PIC"] == b and a.get_field("PIC") == b
        ok = ok and (g is None or isinstance(g, bytes))
    rows = a.scan_records()
    ok = ok and [r["PIC"] for r in rows] == [want[n] for n in range(1, 6)]
    ok = ok and rows[0]["PIC2"] == b"\xaa" and rows[0]["NOTE"].strip() == "one"
    check("R1", ok, "CLI rows read as bytes / None / b''")

    # W1 -- Python writes; the CLI reads.
    big = bytes(range(256)) * 300  # 76,800 bytes
    a.goto_rec(4); a.read_current(); a.set_blob("PIC", big)
    a.goto_rec(5); a.read_current(); a.set_blob("PIC", None)
    a.goto_rec(2); a.read_current(); a.set_blob("PIC", bytearray(b"from python"))
    a.goto_rec(3); a.read_current(); a.set_blob("PIC", b"")
    after = {1: want[1], 2: b"from python", 3: b"", 4: big, 5: None}
    a.close()
    got, out = cli_digests(args.cli)
    ok = all(got.get(n) == expect(b) for n, b in after.items())
    check("W1", ok, "CLI SHA256/LEN of the bytes Python wrote" + ("" if ok else f": got {got}"))

    # W2 -- copy-on-write: rewrite row 4 again, row 1 keeps its bytes.
    a = pydottalk.xbase.DbArea()
    a.open(str(dbf))
    a.goto_rec(4); a.read_current(); a.set_blob("PIC", b"second")
    a.goto_rec(1); a.read_current()
    check("W2", a.get_blob("PIC") == want[1], "another row's BLOB untouched by a rewrite")
    after[4] = b"second"

    # F1 -- refusals leave the stored value as it was.
    refusals = 0
    a.goto_rec(1); a.read_current()
    for label, fn, exc in [
        ("str", lambda: a.set_blob("PIC", "text"), TypeError),
        ("non-BLOB field", lambda: a.set_blob("NOTE", b"x"), RuntimeError),
        ("NULL into PIC2", lambda: a.set_blob("PIC2", None), RuntimeError),
        ("set_field text", lambda: a.set_field("PIC", "123"), TypeError),
        ("set text", lambda: a.set(2, "123"), TypeError),
        ("unknown field", lambda: a.set_blob("NOPE", b"x"), KeyError),
    ]:
        try:
            fn()
            print(f"PYBLOB F1 {label}: not refused")
        except exc as e:
            refusals += 1
            print(f"PYBLOB F1 {label}: refused: {e}")
    pydottalk.set_blob_max(4)
    try:
        a.set_blob("PIC", b"12345")
        print("PYBLOB F1 over set_blob_max: not refused")
    except RuntimeError as e:
        refusals += 1
        print(f"PYBLOB F1 over set_blob_max: refused: {e}")
    pydottalk.set_blob_max(None)
    try:
        pydottalk.set_blob_max(0)
    except ValueError:
        refusals += 1
    a.read_current()
    ok = refusals == 8 and a.get_blob("PIC") == want[1] and a.get_blob("PIC2") == b"\xaa"
    ok = ok and pydottalk.blob_max() == 1073741824
    check("F1", ok, f"{refusals} of 8 refusals, row 1 unchanged")
    a.close()

    # P1 -- reopen and read Python's own bytes; the CLI agrees.
    t = Table(str(dbf))
    t.open()
    t._a.goto_rec(4)
    t._a.read_current()
    p_ok = t.blob("PIC") == b"second"
    t._a.goto_rec(2); t._a.read_current()
    p_ok = p_ok and t.blob("PIC") == b"from python" and t.get("PIC") == b"from python"
    t._a.goto_rec(3); t._a.read_current()
    t.set_blob("PIC", b"\x00wrapper\x00")
    after[3] = b"\x00wrapper\x00"
    t.close()
    got, out = cli_digests(args.cli)
    p_ok = p_ok and all(got.get(n) == expect(b) for n, b in after.items())
    check("P1", p_ok, "reopen + Table wrapper + CLI agrees" + ("" if p_ok else f": got {got}"))

    run_cli(args.cli, PRELUDE + ["ERASE PYBLOB CONFIRM"])
    check("CLEAN", not dbf.exists(), "PYBLOB erased")
    fails = [n for n, ok in results if not ok]
    print("PYBLOB RESULT:", "PASS" if not fails else "FAIL " + ",".join(fails))
    return 0 if not fails else 1


if __name__ == "__main__":
    sys.exit(main())
