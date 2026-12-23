# @dottalk.file v1
# subsystem: tests
# layer: fixture
# owns: TUPBAD.dbf, a small table with values its field types do not allow
# project: project.x64base.runtime
# lane: self-describing-objects
# owner: member.derald
# status: supported
"""Write TUPBAD.dbf beside this file. The engine refuses to store such values,
so TUPVALIDATE's regression spec needs a table made byte by byte."""
import struct
from pathlib import Path

FIELDS = [("ID", "C", 4, 0), ("QTY", "N", 6, 2), ("BORN", "D", 8, 0), ("OK", "L", 1, 0)]
ROWS = [  # values, then the delete flag
    ("A1  ", "  1.50", "20200304", "T", " "),
    ("A2  ", " 12X.5", "20200304", "F", " "),   # not a number
    ("A3  ", "  2.00", "20201399", "T", " "),   # month 13
    ("A4  ", "      ", "        ", "Q", " "),   # blanks are fine; Q is not a logical
    ("A5  ", " 9Z.99", "20200304", "T", "*"),   # bad, but deleted: skipped
]

record = 1 + sum(f[2] for f in FIELDS)
header = 32 + 32 * len(FIELDS) + 1
out = struct.pack("<BBBBIHH20x", 3, 126, 12, 23, len(ROWS), header, record)
for name, kind, length, decimals in FIELDS:
    out += name.encode().ljust(11, b"\0") + kind.encode() + b"\0" * 4 + bytes([length, decimals]) + b"\0" * 14
out += b"\r"
for *values, flag in ROWS:
    out += (flag + "".join(values)).encode()
Path(__file__).with_name("TUPBAD.dbf").write_bytes(out + b"\x1a")
