# @dottalk.file v1
# subsystem: dbase2
# layer: tool
# owns: the handmade dBASE II test tables in dottalkpp/data/dbf/dbase2
# project: project.x64base.runtime
# lane: AIF-212
# owner: member.derald
# status: supported
"""Write small dBASE II (version 0x02) tables for the regression spec DBASE2_READ.

Made here byte by byte, not by dBASE II, and the student rows are made up. The
layout was checked against a real dBASE II file (dbase_02.dbf in infused/dbf,
MIT, Keith Morrison), which is not copied into this tree.

  D2STUD   5 rows: a colon field name, a deleted row, blanks, negative numbers,
           and leftover bytes after the last row, as CP/M's disk blocks leave
  D2MAX    32 fields, the most dBASE II allowed: no list terminator before 520
  D2BADLEN the record length does not match the fields
  D2SHORT  the header counts more rows than the file holds
  D2BADTYP a field type dBASE II did not have

Usage: python tools/dbase2/make_dbase2_fixture.py <folder>
"""
import struct
import sys
from pathlib import Path

STUD = [("STU:NMBR", "N", 4, 0), ("NAME", "C", 12, 0), ("GPA", "N", 5, 2),
        ("ACTIVE", "L", 1, 0), ("BALANCE", "N", 8, 2)]
ROWS = [(" ", "   1", "Ada Finch", " 3.75", "T", "  120.50"),
        (" ", "   2", "Ben Ortiz", " 2.10", "F", "  -15.25"),
        ("*", "   3", "Cy Dropped", " 1.00", "F", "    0.00"),
        (" ", "   4", "Dee Lark", " 3.90", "T", "        "),
        (" ", "   5", "Eli Moss", "     ", " ", "  999.99")]


def table(fields, rows, count=None, reclen=None, tail=b""):
    width = 1 + sum(f[2] for f in fields)
    head = struct.pack("<BHBBBH", 2, len(rows) if count is None else count,
                       12, 23, 84, width if reclen is None else reclen)
    address = 0x7000
    for name, typ, length, dec in fields:
        head += struct.pack("<11scBHB", name.encode(), typ.encode(), length, address, dec)
        address += length
    if len(fields) < 32:
        head += b"\r"
    head = head.ljust(520, b"\0") + (b"\r" if len(fields) == 32 else b"\0")
    body = b"".join((row[0] + "".join(v.ljust(f[2]) for f, v in zip(fields, row[1:]))).encode()
                    for row in rows)
    return head + body + b"\x1a" + tail


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    stale = b"    9OLD LEFTOVER 4.00T    1.00"
    many = [("F%02d" % n, "C", 2, 0) for n in range(1, 33)]
    out = {
        "D2STUD": table(STUD, ROWS, tail=stale),
        "D2MAX": table(many, [(" ",) + tuple("%02d" % n for n in range(1, 33))]),
        "D2BADLEN": table(STUD, ROWS, reclen=40),
        "D2SHORT": table(STUD, ROWS, count=500),
        "D2BADTYP": table([("ID", "N", 2, 0), ("BORN", "D", 8, 0)], [(" ", " 1", "19840101")]),
    }
    for stem, data in out.items():
        (folder / (stem + ".dbf")).write_bytes(data)


if __name__ == "__main__":
    main()
