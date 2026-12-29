#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of a unique key whose index file was lost while its stamp stayed
# project: project.x64base.runtime
# lane: composite-keys
# owner: member.derald
# status: candidate
# entry: python src/tests/test_lost_key_index_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_lost_key_index_test
"""A unique key still refuses a repeated value after its index file is lost.

On 2026-12-27 a cleaning tool deleted data.mdb and left stamp.txt beside it.
The engine trusted the stamp, read an empty index, and let repeated keys in.

    python3 src/tests/test_lost_key_index_cli.py <dottalkpp program>

Exit 0: every case held. The tables live in a temporary folder.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

DATA = Path(__file__).resolve().parents[2] / "dottalkpp" / "data"
SCHEMA = "systems/long_tom_creamery/app/tables/ACCOUNTS.schema.json"
KEY = "UK_ACCOUNTS"


def run(engine, home, *lines):
    dbf = home / "dbf"
    script = home / "step.dts"
    paths = [f"SET PATH DBF {dbf}", f"SET PATH INDEXES {dbf}", f"SET PATH LMDB {home}", f"SET PATH TMP {dbf}"]
    script.write_text("\n".join([*paths, *lines]) + "\n", encoding="utf-8")
    done = subprocess.run([engine, "--script", str(script)], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True,
                          text=True, encoding="utf-8", errors="replace", timeout=120)
    return done.stdout + done.stderr


def feed(path, *accounts):
    path.write_text("ACCOUNT|NAME|KIND\n" + "".join(f"{a}|Account {a}|OWN\n" for a in accounts), encoding="utf-8")
    return f"IMPORTSQL FILE {path} TO ACCOUNTS DELIM PIPE NULL AS \\N"


def table(engine, home):
    """A table of five accounts with a whole key index. Returns the index's folder."""
    (home / "dbf").mkdir(parents=True)
    (home / "schemas").mkdir()
    out = run(engine, home, f"DDL CREATE DBF X64 ACCOUNTS.dbf FROM {SCHEMA} EMIT SIDECARS WITH RULES", "USE ACCOUNTS NOINDEX",
              feed(home / "five.psv", 110000, 121000, 140000, 141000, 142000), "VALIDATE UNIQUE")
    folder = home / "ACCOUNTS.kix" / KEY
    if "unique across 5 record(s)" not in out or not (folder / "data.mdb").is_file():
        raise SystemExit("STOP: the table was not made\n" + out[-1500:])
    return folder


def delete(folder):
    (folder / "data.mdb").unlink()


def empty(folder):
    (folder / "data.mdb").write_bytes(b"")


def old_stamp(folder):
    """The stamp as it was before it named the number of entries."""
    stamp = folder / "stamp.txt"
    stamp.write_text(stamp.read_text(encoding="utf-8").splitlines()[0] + "\n", encoding="utf-8")


def old_stamp_and_delete(folder):
    old_stamp(folder)
    delete(folder)


def fewer(folder):
    """The index holds fewer entries than the stamp says."""
    stamp = folder / "stamp.txt"
    stamp.write_text(re.sub(r"entries=\d+", "entries=9", stamp.read_text(encoding="utf-8")), encoding="utf-8")


LOSSES = [("nothing lost", lambda folder: None), ("data.mdb deleted", delete), ("data.mdb empty", empty),
          ("a stamp from before", old_stamp), ("a stamp from before, data.mdb deleted", old_stamp_and_delete),
          ("another number of entries", fewer)]


def steps(home):
    return [
        ("VALIDATE UNIQUE reads all rows", ["VALIDATE UNIQUE"], "unique across 5 record(s)", 5),
        ("IMPORTSQL refuses", [feed(home / "again.psv", 121000)], "already held by record 2", 5),
        ("REPLACE refuses", ["GO 1", 'REPLACE ACCOUNT WITH "121000"'], "already held by record 2", 5),
        ("a new key goes in", [feed(home / "new.psv", 150000)], "Rows imported: 1", 6),
    ]


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    engine, good, total = str(Path(sys.argv[1]).resolve()), 0, 0
    for loss, lose in LOSSES:
        for number in range(4):
            with tempfile.TemporaryDirectory() as folder:
                home = Path(folder)
                name, lines, want, count = steps(home)[number]
                index = table(engine, home)
                lose(index)
                out = run(engine, home, "USE ACCOUNTS NOINDEX", *lines, "COUNT")
                ok = want in out and re.search(rf"^\. {count}$", out, re.M) is not None
                total, good = total + 1, good + ok
                print(("PASS  " if ok else "FAIL  ") + f"{loss}: {name}", flush=True)
                if not ok:
                    print(out[-800:])
    print(f"{good} of {total} cases held")
    return 0 if good == total else 1


if __name__ == "__main__":
    sys.exit(main())
