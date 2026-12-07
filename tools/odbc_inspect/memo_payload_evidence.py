#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: MW-0 fixture memo payload bytes and strict UTF-8 evidence
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: python tools/odbc_inspect/memo_payload_evidence.py fixture.dtx
# invoked_by: tools/odbc_inspect/OdbcProbeRunner.ps1
"""Read only. Preserve exact bytes; terminal rendering is not an encoding oracle."""
import json
import sys
from dtx_objects import read


def evidence(path):
    header, objects, tail, size = read(path)
    rows = []
    for obj in objects:
        payload = obj["raw"][56:56 + obj["size"]]
        try:
            decoded = payload.decode("utf-8", errors="strict")
            valid = True
        except UnicodeDecodeError:
            decoded, valid = None, False
        rows.append(dict(id=obj["id"], previous=obj["prev"], size=obj["size"],
                         payload_hex=payload.hex(), utf8_valid=valid, text=decoded))
    return dict(bytes=size, objects=rows, tail=tail)


if __name__ == "__main__":
    print(json.dumps(evidence(sys.argv[1]), ensure_ascii=True))
