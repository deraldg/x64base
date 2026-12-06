#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bindings
# layer: tool
# owns: read-only DTX memo-object census and comparison
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: python tools/odbc_inspect/dtx_objects.py list sample.dtx
# invoked_by: manual
# owns: WM-10 (AIF-177) memo-object census for x64 DTX sidecars, read-only.
"""List or compare the objects in an x64 memo sidecar (.dtx), without the engine.

    dtx_objects.py list <file.dtx>
    dtx_objects.py compare <before.dtx> <after.dtx>

Layout from include/memo/dtx_format.hpp (DTX1): a 4096-byte header, then
objects of a 56-byte header ("OBJ1", state, kind, id, payload bytes, logical
bytes, crc, reserved, previous_version_of, reserved) and the payload, each
padded to 16 bytes.

`compare` is the copy-on-write check Derald asked for in WM-10: every object
in BEFORE must still be in AFTER at the same offset, with the same id, kind,
size, previous-version link and payload bytes. The only change it allows to an
old object is its state word (Live -> Tombstone), reported by id. Anything
else is a FAIL and the exit code is 1. New objects past BEFORE's end are
listed. Header changes are listed, never failed: the header is the store's
one in-place record (counters and append position).
"""
import hashlib
import struct
import sys

HDR = struct.Struct('<4sHHIII QQQ QQ QQQ II')      # first 92 bytes of DtxHeader
OBJ = struct.Struct('<4sHH QQQ II QQ')              # DtxObjectHeader, 56 bytes
assert OBJ.size == 56
STATE = {1: 'live', 2: 'tomb'}
KIND = {1: 'text', 2: 'binary'}


def align16(n):
    return (n + 15) // 16 * 16


def read(path):
    data = open(path, 'rb').read()
    if len(data) < 4096:
        raise SystemExit(f'{path}: shorter than the 4096-byte header ({len(data)} bytes)')
    h = HDR.unpack_from(data, 0)
    if h[0] != b'DTX1':
        raise SystemExit(f'{path}: not a DTX1 sidecar (magic {h[0]!r})')
    header = dict(flags=h[5], next_id=h[6], live=h[7], dead=h[8],
                  first=h[9], append=h[10])
    objs, off, tail = [], header['first'], None
    while off + 56 <= len(data):
        t = OBJ.unpack_from(data, off)
        if t[0] != b'OBJ1':
            tail = f'non-object bytes at {off} ({len(data) - off} bytes to EOF)'
            break
        size = t[4]
        span = align16(56 + size)
        if off + span > len(data):
            tail = f'object id {t[3]} at {off} claims {span} bytes, only {len(data) - off} to EOF (torn)'
            break
        payload = data[off + 56: off + 56 + size]
        objs.append(dict(off=off, state=t[1], kind=t[2], id=t[3], size=size,
                         prev=t[8], sha=hashlib.sha256(payload).hexdigest()[:16],
                         raw=data[off: off + span]))
        off += span
    if tail is None and off < len(data):
        tail = f'{len(data) - off} trailing bytes after the last object'
    return header, objs, tail, len(data)


def cmd_list(path):
    header, objs, tail, size = read(path)
    print(f'{path}: {size} bytes; header next_id={header["next_id"]} live={header["live"]} '
          f'dead={header["dead"]} append={header["append"]} flags=0x{header["flags"]:x}')
    for o in objs:
        print(f'  id {o["id"]:>4}  off {o["off"]:>8}  {STATE.get(o["state"], o["state"]):<4} '
              f'{KIND.get(o["kind"], o["kind"]):<6} {o["size"]:>8} B  prev {o["prev"]:>4}  sha {o["sha"]}')
    if tail:
        print(f'  TAIL: {tail}')
    if header['append'] != (objs[-1]['off'] + len(objs[-1]['raw']) if objs else header['first']):
        print('  NOTE: header append offset is not the end of the last object')
    return 0


def cmd_compare(before, after):
    hb, ob, _, _ = read(before)
    ha, oa, tail, _ = read(after)
    at = {o['off']: o for o in oa}
    bad, tombed = [], []
    for o in ob:
        n = at.get(o['off'])
        if n is None:
            bad.append(f'id {o["id"]} at {o["off"]}: gone')
            continue
        if (n['id'], n['kind'], n['size'], n['prev'], n['sha']) != (o['id'], o['kind'], o['size'], o['prev'], o['sha']):
            bad.append(f'id {o["id"]} at {o["off"]}: rewritten (id {n["id"]}, size {n["size"]}, prev {n["prev"]}, sha {n["sha"]})')
            continue
        old, new = bytearray(o['raw']), bytearray(n['raw'])
        old[4:6] = new[4:6] = b'\0\0'                 # the state word may change
        if old != new:
            bad.append(f'id {o["id"]} at {o["off"]}: header bytes other than state changed')
        elif n['state'] != o['state']:
            tombed.append(f'{o["id"]} ({STATE.get(o["state"])} -> {STATE.get(n["state"])})')
    end = max((o['off'] + len(o['raw']) for o in ob), default=hb['first'])
    added = [o for o in oa if o['off'] >= end]
    print(f'objects before {len(ob)}, after {len(oa)}, kept intact {len(ob) - len(bad)}, new {len(added)}')
    for o in added:
        print(f'  new id {o["id"]} at {o["off"]}: {KIND.get(o["kind"])} {o["size"]} B, prev {o["prev"]}, {STATE.get(o["state"])}')
    if tombed:
        print('  state changed: ' + ', '.join(tombed))
    for k in ('next_id', 'live', 'dead', 'append', 'flags'):
        if hb[k] != ha[k]:
            print(f'  header {k}: {hb[k]} -> {ha[k]}')
    if tail:
        print(f'  TAIL after: {tail}')
    for b in bad:
        print(f'  FAIL {b}')
    print('COPY-ON-WRITE: ' + ('FAIL' if bad else 'PASS'))
    return 1 if bad else 0


if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) == 2 and a[0] == 'list':
        sys.exit(cmd_list(a[1]))
    if len(a) == 3 and a[0] == 'compare':
        sys.exit(cmd_compare(a[1], a[2]))
    print(__doc__)
    sys.exit(2)
