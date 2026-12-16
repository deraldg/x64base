#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tools
# layer: harness
# owns: the M5 vCard round-trip checks for tools/xfmt
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt.test_xfmt_vcard   (run from the clone root)
# invoked_by: manual; Windows check script
"""M5 vCard round trip, AIF-206 data formats lane (rulings V-a..V-h).

Every case runs in a fresh temp folder; nothing in the tree is touched.
The source fixtures are read from dottalkpp/data/vcard_rows/.

  XV_T1  vcard-in of vcard_rows.vcf (a 4.0, a 3.0 and a 2.1 card: groups,
         quoted and caret-encoded parameters, folding inside a UTF-8
         character, QUOTED-PRINTABLE in Windows-1252 and ISO-8859-1, base64
         and a data: URI): both tables published, 3 cards, 30 properties,
         verified by the independent reader
  XV_T2  the DDL sidecars: both load.json files carry the file's SHA-256,
         SEED type VCARD / VCARDPROP
  XV_T3  vcard-out 4.0, then vcard-in of that file: same cards (FN, N parts)
  XV_T4  vcard-out 3.0, then vcard-in of that file: same cards
  XV_T5  a 3.0 card with no FN is refused; neither table is published
  XV_T6  an FN longer than CARD.FN (80): neither table is published. With
         PR 310 the engine refuses the load (line, column, field FN); on an
         engine before it, the stored value is cut short and the checker
         refuses. Either way the message names field FN.
  XV_T7  a second vcard-in onto the same names is refused without
         --overwrite and succeeds with it
  XV_T8  vcard-out of the CARD table (not a property table) is refused and
         writes no file
  XV_T9  the checker sees a changed VALUE (a tampered read-back row)
  XV_T10 vcard_export_edge.vcf (long lines folded beside UTF-8, no N):
         vcard-in, then vcard-out 4.0 verified (lines of 75 octets or less)

Prints one XV_ line per case and a final verdict; exit 0 only when all pass.
SKIPPED (exit 0) when no engine is found.
"""
from __future__ import annotations

import copy
import hashlib
import json
import sys
import tempfile
from pathlib import Path

from . import engine
from .csvfmt import ConvertError
from .jsonfmt import _oracle_records
from .vcardfmt import _verify_in, read_vcards, vcard_in, vcard_out

FIXTURES = engine.DATA_ROOT / "vcard_rows"


class Run:
    def __init__(self) -> None:
        self.results: list[tuple[str, bool, str]] = []

    def check(self, name: str, ok: bool, detail: str = "") -> None:
        self.results.append((name, ok, detail))
        print(f"{name}: {'PASS' if ok else 'FAIL'}" + (f" -- {detail}" if detail else ""))


def names(cards: list[dict]) -> list[tuple]:
    out = []
    for c in cards:
        fn = next((p["value"] for p in c["props"] if p["name"] == "FN"), "")
        n = next((p["value"] for p in c["props"] if p["name"] == "N"), "")
        out.append((fn, n))
    return out


def main() -> int:
    try:
        engine.engine_exe()
    except engine.EngineError as exc:
        print(f"XFMT VCARD: SKIPPED -- {exc}")
        return 0
    root = Path(tempfile.mkdtemp(prefix="xfmt-vcard-test-"))
    dest = root / "dest"
    out_dir = root / "out"
    out_dir.mkdir(parents=True)
    run = Run()
    print(f"work folder: {root}")
    src = FIXTURES / "vcard_rows.vcf"
    src_cards = read_vcards(src)

    # T1
    try:
        r = vcard_in(src, "ADDR", dest)
        ok = (r.rows == 3 and (dest / "ADDR.dbf").is_file() and (dest / "ADDRPROP.dbf").is_file()
              and "30 propert" in r.notes[0])
        run.check("XV_T1_vcard_in_three_versions", ok, f"{r.rows} cards; {r.notes[0]}")
    except Exception as exc:  # noqa: BLE001
        run.check("XV_T1_vcard_in_three_versions", False, str(exc)[:300])

    # T2
    try:
        sha = hashlib.sha256(src.read_bytes()).hexdigest()
        c = json.loads((dest / "ADDR.load.json").read_text(encoding="utf-8"))
        p = json.loads((dest / "ADDRPROP.load.json").read_text(encoding="utf-8"))
        ok = (c["source"]["sha256"] == sha == p["source"]["sha256"]
              and c["source"]["type"] == "VCARD" and p["source"]["type"] == "VCARDPROP")
        run.check("XV_T2_sidecars", ok, f"{c['source']['type']}/{p['source']['type']} sha {sha[:12]}")
    except Exception as exc:  # noqa: BLE001
        run.check("XV_T2_sidecars", False, str(exc)[:300])

    # T3 / T4
    for case, version in (("XV_T3_round_trip_4_0", "4.0"), ("XV_T4_round_trip_3_0", "3.0")):
        try:
            out = out_dir / f"addr_{version}.vcf"
            n = vcard_out(dest / "ADDRPROP.dbf", out, version)
            tag = "R" + version.replace(".", "")
            r2 = vcard_in(out, tag, dest)
            back = read_vcards(out)
            ok = (n == 3 and r2.rows == 3 and names(back) == names(src_cards)
                  and all(c["version"] == version for c in back))
            run.check(case, ok, f"{n} cards written, {r2.rows} read back into {tag}")
        except Exception as exc:  # noqa: BLE001
            run.check(case, False, str(exc)[:300])

    def refused(case: str, source: Path, table: str, needle: str) -> None:
        d = root / f"dest_{table}"
        try:
            vcard_in(source, table, d)
            run.check(case, False, "published")
        except ConvertError as exc:
            left = [p.name for p in d.iterdir() if p.is_file()] if d.exists() else []
            run.check(case, needle in str(exc) and not left,
                      str(exc).splitlines()[0][:200] + (f" LEFT {left}" if left else ""))

    # T5
    refused("XV_T5_no_fn_refused", FIXTURES / "vcard_bad_nofn.vcf", "NOFN", "has no FN")

    # T6
    long_src = root / "long_fn.vcf"
    long_src.write_bytes(("BEGIN:VCARD\r\nVERSION:4.0\r\nFN:" + "x" * 90 + "\r\nEND:VCARD\r\n")
                         .encode("ascii"))
    refused("XV_T6_long_fn_not_published", long_src, "LONG", "field FN")

    # T7
    try:
        try:
            vcard_in(src, "ADDR", dest)
            first = False
        except ConvertError as exc:
            first = "--overwrite" in str(exc)
        r3 = vcard_in(src, "ADDR", dest, overwrite=True)
        run.check("XV_T7_clash_needs_overwrite", first and r3.rows == 3,
                  "refused without --overwrite, replaced with it")
    except Exception as exc:  # noqa: BLE001
        run.check("XV_T7_clash_needs_overwrite", False, str(exc)[:300])

    # T8
    o8 = out_dir / "cards.vcf"
    try:
        vcard_out(dest / "ADDR.dbf", o8)
        run.check("XV_T8_not_a_property_table", False, "exported")
    except ConvertError as exc:
        run.check("XV_T8_not_a_property_table", not o8.exists() and "refused" in str(exc),
                  str(exc).splitlines()[0][:200])

    # T9: export the published tables' rows, change one VALUE, and verify
    try:
        t = engine.run([f"USE {engine.engine_path(dest / 'ADDR.dbf')}",
                        f"EXPORT TO {engine.engine_path(root / 'c.ndjson')} NDJSON",
                        "CLOSE ALL",
                        f"USE {engine.engine_path(dest / 'ADDRPROP.dbf')}",
                        f"EXPORT TO {engine.engine_path(root / 'p.ndjson')} NDJSON"], root, "t9")
        crows = _oracle_records(root / "c.ndjson", "NDJSON")
        prows = _oracle_records(root / "p.ndjson", "NDJSON")
        clean = _verify_in(src_cards, crows, prows)
        bad = copy.deepcopy(prows)
        bad[3]["VALUE"] = bad[3]["VALUE"] + "!"
        found = _verify_in(src_cards, crows, bad)
        run.check("XV_T9_checker_sees_change", not clean and any("VALUE" in f for f in found),
                  found[0][:200] if found else "nothing found")
    except Exception as exc:  # noqa: BLE001
        run.check("XV_T9_checker_sees_change", False, str(exc)[:300])

    # T10
    try:
        edge = FIXTURES / "vcard_export_edge.vcf"
        vcard_in(edge, "EDGE", dest)
        o10 = out_dir / "edge.vcf"
        n = vcard_out(dest / "EDGEPROP.dbf", o10, "4.0")
        longest = max(len(ln) for ln in o10.read_bytes().split(b"\r\n"))
        run.check("XV_T10_folding_edge", n == 1 and longest <= 75,
                  f"{n} card, longest line {longest} octets")
    except Exception as exc:  # noqa: BLE001
        run.check("XV_T10_folding_edge", False, str(exc)[:300])

    passed = sum(1 for _, ok, _ in run.results if ok)
    total = len(run.results)
    verdict = "PASS" if passed == total else "FAIL"
    print(f"XFMT VCARD: {verdict} -- {passed}/{total} cases (work folder kept: {root})")
    return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
