#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tools
# layer: harness
# owns: the M1 CSV round-trip fixture and checks for tools/xfmt
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt.test_xfmt_csv   (run from the clone root)
# invoked_by: manual; Windows check script
"""M1 CSV round trip, AIF-206 data formats lane.

Every case runs in a fresh temp folder; nothing in the tree is touched.
The fixture covers the roadmap list: long names (over 10, 128, 192 and 256
bytes), UTF-8, quotes, embedded commas, LF and CRLF files, line breaks in
memos, blank and unreadable memos, payloads around and above 64 KiB, and
publish-after-verify (a refused run publishes nothing).

  XF_T1  quoted fixture: csv-in, then csv-out --original-names gives back the
         source under the CSV equivalence rule (README.md)
  XF_T2  CRLF file, long names (11/128/192/256 bytes), UTF-8, blank memo,
         memos of 65,536 and 200,000 bytes: round trip equal
  XF_T3  the DDL sidecars beside the table: <T>.ddl.json keeps every original
         header in order as source_name; <T>.load.json has the source's
         SHA-256, byte count and 4 rows written
  XF_T4  "007" in a column the engine types N is REFUSED; no table published,
         staging kept
  XF_T5  the same file with --schema (ZIP as C) keeps "007"
  XF_T6  a second csv-in of the same table name without --overwrite is refused
  XF_T7  csv-out of a table whose memo object cannot be read is REFUSED and
         writes no file
  XF_T8  a 257-byte header is refused before anything is created
  XF_T9  a --schema whose source_name does not match the source header is
         refused before anything is created (the schema is the contract)

Prints one XF_ line per case and a final verdict; exit 0 only when all pass.
SKIPPED (exit 0) when no engine is found.
"""
from __future__ import annotations

import csv
import hashlib
import json
import shutil
import sys
import tempfile
from pathlib import Path

from . import engine
from .csvfmt import ConvertError, csv_in, csv_out

QUOTED_FIXTURE = engine.DATA_ROOT / "importsql_csv_quoted.csv"


def rows(path: Path) -> list[list[str]]:
    with path.open("r", encoding="utf-8-sig", newline="") as f:
        return [r for r in csv.reader(f) if r]


def canonical(path: Path) -> list[list[str]]:
    return [[c.replace("\r\n", "\n") for c in r] for r in rows(path)]


def write_csv(path: Path, table: list[list[str]], crlf: bool = False) -> None:
    with path.open("w", encoding="utf-8", newline="") as f:
        csv.writer(f, lineterminator="\r\n" if crlf else "\n").writerows(table)


class Run:
    def __init__(self) -> None:
        self.results: list[tuple[str, bool, str]] = []

    def check(self, name: str, ok: bool, detail: str = "") -> None:
        self.results.append((name, ok, detail))
        print(f"{name}: {'PASS' if ok else 'FAIL'}{' -- ' + detail if detail else ''}")


def main() -> int:
    try:
        engine.engine_exe()
    except engine.EngineError as exc:
        print(f"XFMT CSV: SKIPPED -- {exc}")
        return 0
    run = Run()
    root = Path(tempfile.mkdtemp(prefix="xfmt-test-"))
    dest = root / "dest"
    print(f"work folder: {root}")

    # T1 quoted fixture
    try:
        csv_in(QUOTED_FIXTURE, "XQUOTED", dest)
        out = root / "out" / "xquoted.csv"
        csv_out(dest / "XQUOTED.dbf", out, original_names=True)
        run.check("XF_T1_quoted_round_trip", canonical(out) == canonical(QUOTED_FIXTURE))
    except Exception as exc:  # noqa: BLE001 -- report and continue
        run.check("XF_T1_quoted_round_trip", False, str(exc)[:300])

    # T2 CRLF, long names, UTF-8, blank memo, large memos
    names = ["Short Name", "N" * 128, "Q" * 192, "W" * 256, "Body Text"]
    big1, big2 = ("x" * 65535) + "\n", ("0123456789" * 20000)
    table = [names,
             ["caf\u00e9", "\u65e5\u672c", "a, b", "q \"x\"", "line 1\r\nline 2"],
             ["", "", "", "", ""],
             ["big1", "z", "z", "z", big1],
             ["big2", "z", "z", "z", big2]]
    src2 = root / "longnames.csv"
    write_csv(src2, table, crlf=True)
    try:
        csv_in(src2, "XLONG", dest)
        out2 = root / "out" / "xlong.csv"
        csv_out(dest / "XLONG.dbf", out2, original_names=True)
        got, want = canonical(out2), canonical(src2)
        same = got == want
        detail = "" if same else f"first difference in row {next(i for i, (a, b) in enumerate(zip(got, want)) if a != b)}"
        run.check("XF_T2_crlf_longnames_utf8_bigmemo", same and len(got[4][4]) == 200000, detail)
    except Exception as exc:  # noqa: BLE001
        run.check("XF_T2_crlf_longnames_utf8_bigmemo", False, str(exc)[:300])

    # T3 DDL sidecars (source_name in ddl.json, source identity in load.json)
    try:
        ddl = json.loads((dest / "XLONG.ddl.json").read_text(encoding="utf-8"))
        load = json.loads((dest / "XLONG.load.json").read_text(encoding="utf-8"))
        raw = src2.read_bytes()
        ok = ([f.get("source_name") for f in ddl["fields"]] == names and
              load["source"].get("sha256") == hashlib.sha256(raw).hexdigest() and
              load["source"].get("bytes") == len(raw) and
              load["result"].get("rows_written") == 4 and
              (dest / "XLONG.schema.copy.json").is_file())
        run.check("XF_T3_ddl_sidecars", ok)
    except Exception as exc:  # noqa: BLE001
        run.check("XF_T3_ddl_sidecars", False, str(exc)[:300])

    # T4 narrowing refused, nothing published
    src4 = root / "zip.csv"
    write_csv(src4, [["ZIP", "CITY"], ["007", "Bond"], ["12345", "Elm"]])
    try:
        csv_in(src4, "XZIP", dest)
        run.check("XF_T4_narrowing_refused", False, "csv-in accepted 007 -> 7")
    except ConvertError as exc:
        published = (dest / "XZIP.dbf").exists()
        kept = "staging kept at" in str(exc)
        run.check("XF_T4_narrowing_refused", (not published) and kept and "'007'" in str(exc))

    # T5 --schema keeps 007
    sch = root / "zip.schema.json"
    sch.write_text(json.dumps({
        "version": "1.0", "name": "XZIP", "encoding": "UTF-8", "date_policy": "ISO",
        "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF",
        "fields": [{"name": "ZIP", "type": "C", "length": 10},
                   {"name": "CITY", "type": "C", "length": 20}]}), encoding="utf-8")
    try:
        csv_in(src4, "XZIP", dest, schema=sch)
        out5 = root / "out" / "xzip.csv"
        csv_out(dest / "XZIP.dbf", out5)
        run.check("XF_T5_schema_keeps_text", rows(out5)[1][0] == "007")
    except Exception as exc:  # noqa: BLE001
        run.check("XF_T5_schema_keeps_text", False, str(exc)[:300])

    # T6 no overwrite
    try:
        csv_in(src4, "XZIP", dest, schema=sch)
        run.check("XF_T6_no_silent_overwrite", False, "second csv-in replaced XZIP")
    except ConvertError as exc:
        run.check("XF_T6_no_silent_overwrite", "already exists" in str(exc))

    # T7 unreadable memo refuses csv-out
    try:
        src7 = root / "memo7.csv"
        write_csv(src7, [["ID", "NOTE"], ["1", "line\nbreak"]])
        csv_in(src7, "XBAD", dest)
        bad_out = root / "out" / "xbad.csv"
        # Replace XBAD's .dtx with an empty store (DDL CREATE, then USE makes
        # the .dtx), so row 1 points at a memo object the store does not have.
        fresh = root / "fresh"
        fresh.mkdir()
        engine.run([f"DDL CREATE DBF X64 {engine.engine_path(fresh / 'XFRESH.dbf')} FROM "
                    f"{engine.engine_path(_note_schema(root))}",
                    f"USE {engine.engine_path(fresh / 'XFRESH.dbf')}"], root, "t7fresh")
        fresh_dtx = next(p for p in fresh.iterdir() if p.suffix.lower() == ".dtx")
        bad_dtx = next(p for p in dest.iterdir() if p.name.lower() == "xbad.dtx")
        shutil.copy2(fresh_dtx, bad_dtx)
        try:
            csv_out(dest / "XBAD.dbf", bad_out)
            run.check("XF_T7_unreadable_memo_refused", False, "csv-out wrote a file")
        except ConvertError as exc:
            run.check("XF_T7_unreadable_memo_refused",
                      (not bad_out.exists()) and "refused" in str(exc), str(exc).splitlines()[0][:200])
    except Exception as exc:  # noqa: BLE001
        run.check("XF_T7_unreadable_memo_refused", False, str(exc)[:300])

    # T8 257-byte header refused before anything is created
    src8 = root / "toolong.csv"
    write_csv(src8, [["A" * 257, "B"], ["1", "2"]])
    try:
        csv_in(src8, "XTOOLONG", dest)
        run.check("XF_T8_overlong_name_refused", False, "accepted a 257-byte name")
    except ConvertError as exc:
        run.check("XF_T8_overlong_name_refused",
                  not (dest / "XTOOLONG.dbf").exists(), str(exc).splitlines()[0][:120])

    # T9 --schema source_name must match the header
    bad = root / "zip_badname.schema.json"
    bad.write_text(json.dumps({
        "version": "1.0", "name": "XZIPB", "encoding": "UTF-8", "date_policy": "ISO",
        "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF",
        "fields": [{"name": "ZIP", "type": "C", "length": 10, "source_name": "Postcode"},
                   {"name": "CITY", "type": "C", "length": 20}]}), encoding="utf-8")
    try:
        csv_in(src4, "XZIPB", dest, schema=bad)
        run.check("XF_T9_schema_source_name_mismatch", False, "accepted a wrong source_name")
    except ConvertError as exc:
        run.check("XF_T9_schema_source_name_mismatch",
                  not (dest / "XZIPB.dbf").exists() and "'Postcode'" in str(exc),
                  str(exc).splitlines()[0][:120])

    passed = sum(1 for _, ok, _ in run.results if ok)
    total = len(run.results)
    verdict = "PASS" if passed == total else "FAIL"
    print(f"XFMT CSV: {verdict} -- {passed}/{total} cases (work folder kept: {root})")
    return 0 if verdict == "PASS" else 1


def _note_schema(root: Path) -> Path:
    p = root / "note.schema.json"
    p.write_text(json.dumps({
        "version": "1.0", "name": "XFRESH", "encoding": "UTF-8", "date_policy": "ISO",
        "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF",
        "fields": [{"name": "ID", "type": "N", "length": 4, "decimals": 0},
                   {"name": "NOTE", "type": "M"}]}), encoding="utf-8")
    return p


if __name__ == "__main__":
    sys.exit(main())
