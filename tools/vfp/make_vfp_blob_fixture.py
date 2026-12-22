# @dottalk.file v1
# subsystem: vfp
# layer: tool
# owns: the handmade Visual FoxPro Blob test tables VFPBLOB and VFPBLOBX (.dbf + .fpt)
# project: project.x64base.runtime
# lane: AIF-070
# owner: member.derald
# status: supported
"""Write two small Visual FoxPro tables with a Blob (W) field (DQ-0242).

x64base reads FoxPro Blob fields but does not write .fpt files, so the
regression spec VFP_BLOB_READ needs tables made by something else. The layout
follows files Visual FoxPro wrote (version 0x32, a nullable W(4), block size 64,
a Blob in a type 1 block). The contents are made up here; nothing is copied.

  VFPBLOB   1 bytes that start like a JPEG, with zeros inside   2 plain text
            3 NULL                                              4 empty
  VFPBLOBX  1 good   2 a pointer past the end of the .fpt   3 a type 2 block

Usage: python tools/vfp/make_vfp_blob_fixture.py <folder>
"""
import struct
import sys
from pathlib import Path

JPEG = b"\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01"
BLOCK = 64


def field(name, typ, offset, length, flags):
    return struct.pack("<11scIBBB13x", name.encode(), typ.encode(), offset, length, 0, flags)


def table(folder, stem, rows, blocks):
    fields = (field("ID", "N", 1, 4, 0) + field("PIC", "W", 5, 4, 0x06)
              + field("_NullFlags", "0", 9, 1, 0x05))
    header = 32 + len(fields) + 1 + 263
    out = struct.pack("<B3BIHH16xBBH", 0x32, 26, 12, 22, len(rows), header, 10, 0x02, 0x03, 0)
    out += fields + b"\r" + bytes(263)
    for ident, pointer, null in rows:
        out += b" " + b"%4d" % ident + struct.pack("<I", pointer) + bytes([1 if null else 0])
    (folder / (stem + ".dbf")).write_bytes(out + b"\x1a")

    memo = bytearray(512)
    memo[6:8] = struct.pack(">H", BLOCK)
    for number, kind, payload in blocks:
        at = number * BLOCK
        body = struct.pack(">II", kind, len(payload)) + payload
        memo.extend(bytes(at + -(-len(body) // BLOCK) * BLOCK - len(memo)))
        memo[at:at + len(body)] = body
    memo[0:4] = struct.pack(">I", len(memo) // BLOCK)
    (folder / (stem + ".fpt")).write_bytes(memo)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    folder = Path(sys.argv[1])
    table(folder, "VFPBLOB", [(1, 8, False), (2, 9, False), (3, 0, True), (4, 0, False)],
          [(8, 1, JPEG), (9, 1, b"hello")])
    table(folder, "VFPBLOBX", [(1, 8, False), (2, 4096, False), (3, 9, False)],
          [(8, 1, b"hello"), (9, 2, b"object")])


if __name__ == "__main__":
    main()
