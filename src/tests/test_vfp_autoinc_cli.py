#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: the CLI end-to-end of an AUTOINC field: VFP header bytes, the classic spare bytes, two programs, copies, refusals, a table Visual FoxPro made
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python src/tests/test_vfp_autoinc_cli.py <dottalkpp program>
# invoked_by: ctest dottalkpp_vfp_autoinc_test
"""A VFP table keeps the mark, the next number and the step of an AUTOINC field in its own header.

Each case types its lines and then reads the file's bytes, so what counts is what another program would find.
The byte layout was measured on tables Visual FoxPro 9 wrote (2026-12-30).

    python3 src/tests/test_vfp_autoinc_cli.py <dottalkpp program>

-v prints what the program said in a failed case. Exit 0: every case held. Everything is written to a temporary folder.
"""
import base64
import re
import struct
import sys
import tempfile
import zlib
from pathlib import Path

from test_two_program_writes_cli import Program

# Written by Visual FoxPro 9: CREATE TABLE a2 FREE (ID I AUTOINC NEXTVALUE 5 STEP 2, NAME V(10) NULL), then one INSERT.
FROM_FOXPRO = zlib.decompress(base64.b64decode(
    "eNozkuKRY2RgYOhgFGDAAMwMDJ4ucJ4nSB0LAw87kGKCCfo5+rpCmWGsQIILIQUG8X6lOTluOYnpxQwG/EA+IwMrijwvwygAAQVQsOTnpSqAATOjFABCFAoK"))
MAKE = "CREATE VFP T (ID AUTOINC, NAME C(10))"


def table(folder, name="T"):
    """The version byte, {field: (flags, next, step)} and the ID of every record, straight from the file."""
    path = next(p for p in (Path(folder) / "dbf").iterdir() if p.name.upper() == name + ".DBF")
    d = path.read_bytes()
    count, start, size = struct.unpack_from("<IHH", d, 4)
    fields, where, at = {}, {}, 32
    while d[at] != 0x0D:
        n = d[at:at + 11].split(b"\0")[0].decode().upper()
        fields[n] = (d[at + 18], struct.unpack_from("<i", d, at + 19)[0], d[at + 23])
        where[n] = struct.unpack_from("<I", d, at + 12)[0]
        at += 32
    ids = []
    for r in range(count):
        raw = d[start + r * size + where["ID"]:][:4]
        ids.append(None if raw in (b"    ", b"\0\0\0\0") else struct.unpack("<i", raw)[0])
    return d[0], fields, ids


CASES = []


def case(f):
    CASES.append(f)
    return f


def expect(name, got, want):
    return [] if got == want else [f"{name} is {got}, not {want}"]


@case
def the_mark_is_what_foxpro_writes(p, folder):
    p.say(MAKE, "APPEND", "APPEND", "CLOSE")
    v, f, ids = table(folder)
    return expect("version", v, 0x31) + expect("ID", f["ID"], (0x0C, 3, 1)) + expect("NAME", f["NAME"], (0, 0, 0)) + expect("ids", ids, [1, 2])


@case
def off_puts_the_header_back(p, folder):
    p.say(MAKE, "APPEND", "SET AUTOINC FIELD ID OFF", "APPEND", "CLOSE")
    v, f, ids = table(folder)
    return expect("version", v, 0x30) + expect("ID", f["ID"], (0, 0, 0)) + expect("ids", ids, [1, None])


@case
def a_table_from_foxpro_goes_on(p, folder):
    (Path(folder) / "dbf" / "T.dbf").write_bytes(FROM_FOXPRO)
    said = p.say("USE T", "SET AUTOINC", "APPEND", 'REPLACE NAME WITH "two"', "CLOSE")
    v, f, ids = table(folder)
    return (expect("version", v, 0x32) + expect("ID", f["ID"], (0x0C, 9, 2)) + expect("ids", ids, [5, 7])
            + ([] if "next 7, step 2" in said else ["SET AUTOINC did not report next 7, step 2"]))


@case
def a_table_with_rows_starts_above_them(p, folder):
    p.say("CREATE VFP T (ID I, NAME C(10))", "APPEND", "REPLACE ID WITH 40", "APPEND", "REPLACE ID WITH 7", "GO 1", "DELETE",
          "SET AUTOINC FIELD ID", "APPEND", "CLOSE")
    _, f, ids = table(folder)
    return expect("ID", f["ID"], (0x0C, 42, 1)) + expect("ids", ids, [40, 7, 41])


@case
def two_programs_never_draw_the_same_number(p, folder):
    p.say(MAKE)
    q = Program(ENGINE, folder, table=None)
    q.say("USE T")
    for _ in range(3):
        p.say("APPEND")
        q.say("APPEND 2")
        p.say("TABLE ON", "APPEND", 'REPLACE NAME WITH "x"', "COMMIT", "TABLE OFF")
    q.quit()
    p.say("CLOSE")
    _, f, ids = table(folder)
    # A COMMIT that finds its record number taken draws again, so a number may be skipped. None is used twice.
    return expect("rows", len(ids), 12) + expect("ids", ids, sorted(set(ids))) + expect("ID", f["ID"], (0x0C, ids[-1] + 1, 1))


@case
def the_number_cannot_be_written(p, folder):
    said = p.say(MAKE, "APPEND", "REPLACE ID WITH 9", "REPLACE ALL ID WITH 9", "CALCWRITE ID = 9", "MULTIREP ID WITH 9",
                 "SQLSEL UPDATE T SET ID = 9 WHERE ID = 1", "SQLSEL INSERT INTO T (ID, NAME) VALUES (9, 'x')",
                 "TABLE ON", "REPLACE ID WITH 9", "COMMIT", "TABLE OFF", "CLOSE")
    _, f, ids = table(folder)
    return expect("ids", ids, [1]) + expect("ID", f["ID"], (0x0C, 2, 1)) + ([] if "AUTOINC" in said else ["no refusal was printed"])


@case
def import_onto_it_is_refused(p, folder):
    (Path(folder) / "dbf" / "in.csv").write_text("ID,NAME\n9,x\n")
    (Path(folder) / "dbf" / "ok.csv").write_text("NAME\nx\ny\n")
    here = Path(folder).as_posix() + "/dbf"
    said = p.say(MAKE, "APPEND", f"IMPORTSQL FILE {here}/in.csv TO T DELIM COMMA", f"IMPORTSQL FILE {here}/ok.csv TO T DELIM COMMA",
                 f"IMPORT {here}/in.csv", f"IMPORT {here}/ok.csv", "CLOSE")
    _, f, ids = table(folder)
    return expect("ids", ids, [1, 2, 3, 4, 5]) + expect("ID", f["ID"], (0x0C, 6, 1)) + expect("refusals", said.count("is an AUTOINC field"), 2)


@case
def import_numbers_an_x64_key(p, folder):
    (Path(folder) / "dbf" / "keys.csv").write_text("ID,NAME\n77,x\n5,y\n")
    (Path(folder) / "dbf" / "ok.csv").write_text("NAME\nx\ny\n")
    here = Path(folder).as_posix() + "/dbf"
    said = p.say("CREATE X64 T (ID N(6), NAME C(10))", "SET UNIQUE FIELD ID PRIMARY", "APPEND", f"IMPORT {here}/ok.csv", f"IMPORT {here}/keys.csv",
                 "APPEND", f"IMPORT {here}/ok.csv", "SCAN", '? "NO" + STR(ID,6) + "-" + TRIM(NAME) + "."', "ENDSCAN", "CLOSE")
    return expect("rows", re.findall(r"NO *(\d*-\w*)\.", said), ["1-", "2-x", "3-y", "77-x", "5-y", "78-", "79-x", "80-y"])


@case
def the_older_insert_numbers_its_row(p, folder):
    wrong = []
    for make in ([MAKE], ["CREATE X64 T2 (ID N(6), NAME C(10))", "SET UNIQUE FIELD ID PRIMARY"]):
        said = p.say(*make, "APPEND", 'INSERT NAME="a"', 'INSERT (NAME) VALUES ("b"), ("c")', "TABLE ON", 'INSERT NAME="d"', "COMMIT", "TABLE OFF",
                     "SCAN", '? "NO" + STR(ID,6) + "-" + TRIM(NAME) + "."', "ENDSCAN")
        wrong += expect(make[0], re.findall(r"NO *(\d*-\w*)\.", said), ["1-", "2-a", "3-b", "4-c", "5-d"])
    return wrong


@case
def copies_keep_the_counter(p, folder):
    said = p.say(MAKE, "APPEND 3", "SET AUTOINC FIELD ID NEXT 10 STEP 5", "COPY TO CV AS VFP", "COPY TO CX AS X64", "SORT TO SV ON ID",
                 "FIELDMGR APPEND EXTRA C(5)", "CLOSE")
    wrong = expect("X64 copy version", table(folder, "CX")[0], 0x64)
    for name in ("T", "CV", "SV"):
        v, f, ids = table(folder, name)
        wrong += expect(name, (v, f["ID"], ids), (0x31, (0x0C, 10, 5), [1, 2, 3]))
    return wrong + ([] if "AUTOINC ID not carried" in said else ["COPY AS X64 did not say the mark was left behind"])


@case
def ddl_numbers_above_its_seed(p, folder):
    here = Path(folder).as_posix() + "/dbf"
    (Path(here) / "s.json").write_text('{"version":"1.0","name":"T","fields":[{"name":"ID","type":"AUTOINC"},{"name":"NAME","type":"C","length":10}]}')
    (Path(here) / "s.csv").write_text("ID,NAME\n4,a\n9,b\n")
    said = p.say(f"DDL CREATE DBF VFP {here}/T.dbf FROM {here}/s.json SEED CSV {here}/s.csv", f"DDL CREATE DBF X64 {here}/N.dbf FROM {here}/s.json",
                 "USE T", "APPEND", "CLOSE")
    _, f, ids = table(folder)
    return (expect("ids", ids, [4, 9, 10]) + expect("ID", f["ID"], (0x0C, 11, 1))
            + ([] if "primary_key" in said and not (Path(here) / "N.dbf").exists() else ["X64 was not refused"]))


def rows(p, name):
    said = p.say(f"USE {name}", "SCAN", '? "NO" + STR(ID,6) + "-" + TRIM(NAME) + "."', "ENDSCAN", "CLOSE")
    return re.findall(r"NO *(\d*-\w*)\.", said)


@case
def a_classic_table_keeps_it_in_spare_header_bytes(p, folder):
    """Bytes 24 to 30 of the field's descriptor: mark, step, next, check. The rest of the descriptor stays empty."""
    (Path(folder) / "dbf" / "two").mkdir()
    p.say("CREATE FOX26 T (ID AUTOINC, NAME C(10))", "APPEND 3", "CLOSE", "CREATE FOX26 two/T (ID AUTOINC, NAME C(10))", "SET AUTOINC FIELD ID NEXT 50", "APPEND",
          "CLOSE", "USE T", "APPEND", "CLOSE")
    d = (next(q for q in (Path(folder) / "dbf").iterdir() if q.name.upper() == "T.DBF")).read_bytes()
    return (expect("T", rows(p, "T"), ["1-", "2-", "3-", "4-"]) + expect("two/T", rows(p, Path(folder).as_posix() + "/dbf/two/T.dbf"), ["50-"])
            + expect("field", (chr(d[32 + 11]), d[32 + 16], d[32 + 18:32 + 24], d[32 + 31]), ("N", 10, bytes(6), 0))
            + expect("counter", (d[32 + 24], d[32 + 25], int.from_bytes(d[32 + 26:32 + 30], "little")), (0x0C, 1, 5)))


@case
def stray_bytes_are_no_classic_counter(p, folder):
    """An old program may leave anything in the spare bytes; without the check byte it is not a counter."""
    p.say("CREATE FOX26 T (ID N(8,0), NAME C(10))", "APPEND", "CLOSE")
    f = next(q for q in (Path(folder) / "dbf").iterdir() if q.name.upper() == "T.DBF")
    d = bytearray(f.read_bytes())
    d[32 + 24:32 + 31] = bytes([0x0C, 1, 9, 0, 0, 0, 0])
    f.write_bytes(d)
    return expect("said", "AUTOINC: (none)" in p.say("USE T", "SET AUTOINC", "CLOSE"), True)


@case
def two_programs_share_a_classic_counter(p, folder):
    p.say("CREATE FOX26 T (ID N(8,0), NAME C(10))")
    q = Program(ENGINE, folder, table=None)
    q.say("USE T")
    said = p.say("SET AUTOINC FIELD ID")   # q opened the table before it was declared
    for _ in range(3):
        p.say("APPEND")
        q.say("APPEND 2")
        p.say("TABLE ON", "APPEND", 'REPLACE NAME WITH "x"', "APPEND", 'REPLACE NAME WITH "y"', "COMMIT", "TABLE OFF")
    q.quit()
    p.say("CLOSE")
    ids = [int(r.split("-")[0]) for r in rows(p, "T")]
    return expect("rows", len(ids), 15) + expect("ids", ids, sorted(set(ids))) + ([] if "next 1" in said else [said])


@case
def classic_field_edits_and_copies_keep_it(p, folder):
    said = p.say("CREATE MSDOS T (ID AUTOINC, NAME C(10))", "SET AUTOINC FIELD ID STEP 3", "APPEND 2", "FIELDMGR APPEND EXTRA C(4)", "CLOSE", "USE T", "APPEND",
                 "COPY TO B", "COPY TO F AS FOX26", "COPY TO V AS VFP", "SORT TO S ON ID", "CLOSE", "USE B", "APPEND", "CLOSE", "USE F", "APPEND", "CLOSE",
                 "USE S", "APPEND", "CLOSE", "ERASE B CONFIRM", "CREATE MSDOS B (ID N(6), NAME C(10))", "APPEND", "SET AUTOINC", "CLOSE")
    want = ["1-", "4-", "7-", "10-"]
    return (expect("B again", re.findall(r"AUTOINC: \(none\)", said), ["AUTOINC: (none)"]) + expect("F", rows(p, "F"), want) + expect("S", rows(p, "S"), want)
            + ([] if "AUTOINC ID not carried" in said else ["the VFP copy did not say it lost the counter"]))


@case
def a_number_that_does_not_fit_is_refused(p, folder):
    """Until 2026-12-30 the number 10 went into an N(1) field as 1, a second time, also in an x64 primary key."""
    wrong = []
    for make in (["CREATE X64 {0} (ID N(1,0), NAME C(10))", "SET UNIQUE FIELD ID PRIMARY"], ["CREATE FOX26 {0} (ID N(1,0), NAME C(10))", "SET AUTOINC FIELD ID"]):
        name = make[0][7:10] + "T"
        said = p.say(*(m.format(name) for m in make), "APPEND 8", "APPEND 2", "APPEND", "APPEND", 'INSERT (NAME) VALUES ("i")', "TABLE ON", "APPEND", "COMMIT",
                     "ROLLBACK", "TABLE OFF", "CLOSE")
        wrong += expect(name, rows(p, name), [f"{n}-" for n in range(1, 10)]) + expect(name + " refusals", said.count("22003:"), 4)
    return wrong


@case
def what_cannot_carry_it_is_refused(p, folder):
    said = p.say("CREATE VFP T (ID I NULL, N N(6), I2 I, NAME C(5))", "SET AUTOINC FIELD ID", "SET AUTOINC FIELD N", "SET AUTOINC FIELD NAME",
                 "SET AUTOINC FIELD NOPE", "SET AUTOINC FIELD I2 STEP 0", "SET AUTOINC FIELD I2 NEXT x", "CREATE X64 X (ID AUTOINC)",
                 "CREATE VFP D (A AUTOINC, B AUTOINC)", "USE T", "SET AUTOINC FIELD I2", "SET AUTOINC FIELD ID", "CLOSE")
    v, f, _ = table(folder)
    made = sorted(q.stem.upper() for q in (Path(folder) / "dbf").glob("*.dbf"))
    return (expect("tables", made, ["T"]) + expect("version", v, 0x31) + expect("I2", f["I2"], (0x0C, 1, 1)) + expect("N", f["N"], (0, 0, 0))
            + expect("refusals", len(re.findall("refused --", said)), 7))


@case
def rows_of_another_program_in_any_order(p, folder):
    """5 and then 2 made the third new row 5 again until 2026-12-30. Added before the open, and while the table is open."""
    wrong = []
    for name, make in (("F", "CREATE FOX26 F (ID N(8,0), NAME C(4))"), ("V", "CREATE VFP V (ID I, NAME C(4))")):
        p.say(make, "SET AUTOINC FIELD ID", "APPEND 3", "CLOSE")
        path = next(q for q in (Path(folder) / "dbf").iterdir() if q.name.upper() == name + ".DBF")

        def add(*numbers):
            d = bytearray(path.read_bytes())
            n, head, size = struct.unpack("<IHH", d[4:12])
            for v in numbers:
                d[head + n * size:] = b" " + (struct.pack("<i", v) if name == "V" else str(v).rjust(8).encode()) + b"fox " + b"\x1a"
                n += 1
            d[4:8] = struct.pack("<I", n)
            path.write_bytes(d)
        add(5, 2)
        p.say(f"USE {name}", "APPEND 3")
        add(20, 1)
        p.say("APPEND", "TABLE ON", "APPEND 2", "COMMIT", "TABLE OFF", 'INSERT (NAME) VALUES ("i")', "CLOSE")
        wrong += expect(name, [r.split("-")[0] for r in rows(p, name)], "1 2 3 5 2 6 7 8 20 1 21 22 23 24".split())
    return wrong


@case
def a_counter_that_cannot_be_written_refuses_the_row(p, folder):
    """Another program holds the counter's bytes. Windows only: elsewhere such a lock is advice and stops nobody."""
    if sys.platform != "win32":
        return []
    import msvcrt
    wrong = []
    for name, make, at, size in (("F", ["CREATE FOX26 F (ID AUTOINC, NAME C(4))"], 56, 7), ("V", ["CREATE VFP V (ID AUTOINC, NAME C(4))"], 50, 6),
                                 ("X", ["CREATE X64 X (ID N(8,0), NAME C(4))", "SET UNIQUE FIELD ID PRIMARY"], 56, 8)):
        p.say(*make, "APPEND 2")
        path = next(q for q in (Path(folder) / "dbf").iterdir() if q.name.upper() == name + ".DBF")
        with open(path, "r+b") as f:
            f.seek(at)
            msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, size)
            said = p.say("APPEND", "APPEND 2", 'INSERT (NAME) VALUES ("i")', "TABLE ON", "APPEND", "COMMIT")
            f.seek(at)
            msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, size)
        p.say("ROLLBACK", "TABLE OFF", "APPEND", "CLOSE")
        wrong += expect(name, rows(p, name), ["1-", "2-", "3-"]) + expect(name + " refusals", said.count("could not be written"), 4)
    return wrong


def main():
    global ENGINE
    ENGINE = str(Path(sys.argv[1]).resolve())
    failed = 0
    for f in CASES:
        with tempfile.TemporaryDirectory() as folder:
            for sub in ("dbf", "indexes", "lmdb"):
                (Path(folder) / sub).mkdir()
            p = Program(ENGINE, folder, table=None)
            said, plain = [], p.say
            p.say = lambda *a: said.append(plain(*a)) or said[-1]
            try:
                wrong = f(p, folder)
            except (RuntimeError, KeyError, StopIteration) as e:
                wrong = [f"{type(e).__name__}: {e}"]
            p.quit()
        failed += bool(wrong)
        print(f"{'FAIL' if wrong else 'ok  '} {f.__name__.replace('_', ' ')}{': ' if wrong else ''}{'; '.join(wrong)}")
        if wrong and "-v" in sys.argv:
            print("".join(said))
    print(f"{len(CASES) - failed} of {len(CASES)} cases held")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
