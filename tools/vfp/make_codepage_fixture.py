# @dottalk.file v1
# subsystem: vfp
# layer: tool
# owns: the handmade code page test tables in dottalkpp/data/dbf/codepage
# project: project.x64base.runtime
# lane: AIF-206
# owner: member.derald
# status: supported
"""Write six small DBF tables whose text is in different code pages (DQ-0243).

x64base never writes these header bytes itself, so the regression spec
CODE_PAGE needs tables made by something else. The words are made up here.

  CP1252   header 0x03, Windows-1252 text
  CP850    header 0x02, DOS 850 text
  CP1250   header 0xC8, Windows-1250 text
  CPWRONG  header 0x03 (Windows-1252) over DOS 850 text: needs the override
  CPUTF8   header 0x03 over UTF-8 text, as our own x64 tables have it; the last
           row is cut in the middle of a character by the field width
  CPNONE   header 0x00, Windows-1252 text

Usage: python tools/vfp/make_codepage_fixture.py <folder>
"""
import struct
import sys
from pathlib import Path

WEST = ["For\u00eat", "Cr\u00e8me br\u00fbl\u00e9e", "M\u00fcnchen", "plain"]
EAST = ["\u0141\u00f3d\u017a", "P\u0159\u00edbram", "Gy\u0151r", "plain"]
WIDTH = 12


def field(name, typ, length):
    return struct.pack("<11sc4xBB14x", name.encode(), typ.encode(), length, 0)


def table(folder, stem, header_byte, values):
    fields = field("ID", "N", 2) + field("NAME", "C", WIDTH) + field("TAIL", "C", 3)
    header = 32 + len(fields) + 1
    out = struct.pack("<B3BIHH16xBBH", 0x03, 126, 12, 22, len(values), header,
                      1 + 2 + WIDTH + 3, 0, header_byte, 0)
    out += fields + b"\r"
    for n, value in enumerate(values, 1):
        out += b" " + b"%2d" % n + value[:WIDTH].ljust(WIDTH) + b"end"
    (folder / (stem + ".dbf")).write_bytes(out + b"\x1a")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    table(folder, "CP1252", 0x03, [s.encode("cp1252") for s in WEST])
    table(folder, "CP850", 0x02, [s.encode("cp850") for s in WEST])
    table(folder, "CP1250", 0xC8, [s.encode("cp1250") for s in EAST])
    table(folder, "CPWRONG", 0x03, [s.encode("cp850") for s in WEST])
    table(folder, "CPUTF8", 0x03, [s.encode("utf-8") for s in ["For\u00eat", "M\u00fcnchen", "\u00e9t\u00e9 abcde\u00e9"]])
    table(folder, "CPNONE", 0x00, [s.encode("cp1252") for s in WEST])


if __name__ == "__main__":
    main()
