#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of a COMMIT that fails after its rows are written and is given again, and of the numbers new rows get
# project: project.x64base.runtime
# lane: engine_integrity
# owner: member.derald
# status: candidate
# entry: python src/tests/test_commit_again_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_commit_again_test
"""A COMMIT that failed at the index and is given again adds no row twice, and no two new rows share a number.

The index cannot be saved because a folder stands where its lock file goes during the first COMMIT. By then the rows are
in the table. Until 2026-12-31 the second COMMIT appended them again. The table is read back in a new program.

    python3 src/tests/test_commit_again_cli.py <dottalkpp program>

--rows-only leaves the index cases out, for a build without indexes. -v prints what the program said in a failed case.
Exit 0: every case held. Everything is written to a temporary folder.
"""
import re
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_two_program_writes_cli import Program  # noqa: E402


def new(*marks):
    return [line for m in marks for line in ("APPEND BLANK", f'REPLACE MARK WITH "{m}"')]


def folder(home, name):
    for sub in ("dbf", "indexes", "lmdb"):
        (Path(home) / name / sub).mkdir(parents=True)
    return Path(home) / name


def rows(engine, home):
    """(ID, MARK) of every row, deleted ones too, as a new program reads them."""
    p = Program(engine, home, table=None)
    said = p.say("SET DELETED OFF", "USE T NOINDEX", *(x for r in range(1, 9) for x in (
        f"GO {r}", f'? "ROW{r}=" + LTRIM(STR(RECNO())) + "," + LTRIM(STR(ID)) + "," + TRIM(MARK) + "."')),
        '? "COUNT=" + LTRIM(STR(RECCOUNT()))')
    p.quit()
    count = int(re.search(r"COUNT=(\d+)", said)[1])
    found = {int(n): (int(i), m) for n, i, m in re.findall(r"^\W*ROW\d=(\d+),(\d+),(\w*)\.", said, re.M)}
    return [found.get(r) for r in range(1, count + 1)]


def main():
    engine = str(Path(next(a for a in sys.argv[1:] if not a.startswith("-"))).resolve())
    results = []

    def check(name, got, want, said):
        results.append(got == want)
        print(("ok   " if got == want else "LOST ") + name + ("" if got == want else f"\n     want {want}\n     got  {got}"))
        if got != want and "-v" in sys.argv:
            print(said)

    make = ["CREATE X64 T (ID N(6), MARK C(8))", "USE T", "SET UNIQUE FIELD ID PRIMARY", *new("SEED")]
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home:
        here = folder(home, "deleted")
        p = Program(engine, here, table=None)
        said = p.say(*make, "TABLE ON", *new("A"), "DELETE", *new("B", "C"), "COMMIT")
        p.quit()
        check("a new row deleted before COMMIT keeps its number for itself", rows(engine, here),
              [(1, "SEED"), (2, "A"), (3, "B"), (4, "C")], said)

        for what, on in (("", "TABLE ON"), (", with the journal", "TABLE BUFFER ON PERSISTENT")):
            if "--rows-only" in sys.argv:
                break
            here = folder(home, "again" + on[-3:])
            p = Program(engine, here, table=None)
            said = p.say(*make, "CNX CREATE T", "CNX ADDTAG MARK", "REBUILD", "SET CNX", "SET ORDER TO TAG MARK",
                         "SET INDEXTXN ON", on, *new("A", "B"))
            block = Path(str(next(here.rglob("*.cnx"))) + ".lock")
            block.mkdir()
            said += p.say("COMMIT")
            block.rmdir()
            failed = "failed during index finalization" in said
            said += p.say(*new("LATER"), "COMMIT")
            seek = p.say('SEEK "A"', 'SEEK "B"', 'SEEK "LATER"')
            p.quit()
            check("COMMIT given again" + what, (failed, rows(engine, here), re.findall(r"Found at (\d+)", seek)),
                  (True, [(1, "SEED"), (2, "A"), (3, "B"), (4, "LATER")], ["2", "3", "4"]), said + seek)
    print(f"{sum(results)} of {len(results)} cases held")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
