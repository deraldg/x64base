#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bindings
# layer: harness
# owns: the strict memo read (get_memo_text_strict) on scratch copies
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python bindings/pydottalk_memo_strict_sandbox.py
# invoked_by: manual
"""AIF-206 ruling F-j: get_memo_text_strict tells blank, text and unreadable apart.

get_memo_text answers "" when a memo object cannot be read, so a converter
cannot tell a blank memo from a lost one. get_memo_text_strict returns the text
("" for a blank or never-written memo) and raises RuntimeError for anything it
cannot read as text.

Every table is a COPY in a fresh temp folder: opening an x64 table through the
binding can create or touch its .dtx sidecar (measured 2026-12-15: opening the
tracked dbf/memo/MEMO_MAINT.dbf rewrote MEMO_MAINT.dtx), so the tracked
fixtures are only ever read by shutil.copy2.

Arms:
  S1 readable text: MEMO_SIZE_X64 (.dbf + .dtx) -> strict == get_memo_text, non-empty.
  S2 blank memos: dbf/x64/TEACHERS (.dbf + .dtx), rows whose memo was never
     written -> strict == "" and no exception.
  S3 the lost memo: MEMO_SIZE_X64.dbf copied WITHOUT its .dtx -> get_memo_text
     says "" (the silent loss) and strict raises "could not be read".
  S4 not x64: MEMO_VFP (.dbf + .fpt + .dtx) -> strict raises "x64 memo fields only".
"""
from __future__ import annotations

import shutil
import sys
import tempfile
from pathlib import Path

from pydottalk_nonmemo_common import open_area, safe_close

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "dottalkpp" / "data"


def copy_set(src_dbf: Path, dst_dir: Path, sidecars: tuple[str, ...]) -> Path:
    dst = dst_dir / src_dbf.name
    shutil.copy2(src_dbf, dst)
    for ext in sidecars:
        side = src_dbf.with_suffix(ext)
        if side.exists():
            shutil.copy2(side, dst.with_suffix(ext))
    return dst


def check(results: list[tuple[str, bool, str]], name: str, ok: bool, detail: str) -> None:
    results.append((name, ok, detail))
    print(f"{name}: {'PASS' if ok else 'FAIL'} -- {detail}")


def main() -> int:
    results: list[tuple[str, bool, str]] = []
    with tempfile.TemporaryDirectory(prefix="pydt_memo_strict_") as tmp:
        tmpdir = Path(tmp)

        # S1 readable text
        d1 = tmpdir / "s1"; d1.mkdir()
        t1 = copy_set(DATA / "dbf" / "memo" / "MEMO_SIZE_X64.dbf", d1, (".dtx",))
        a = open_area(t1)
        try:
            a.goto_rec(1); a.read_current()
            loose = a.get_memo_text("NOTES") or ""
            strict = a.get_memo_text_strict("NOTES")
            check(results, "S1_readable_text", strict == loose and len(strict) > 0,
                  f"{len(strict)} bytes, equal to get_memo_text")
        finally:
            safe_close(a)

        # S2 blank memos
        d2 = tmpdir / "s2"; d2.mkdir()
        t2 = copy_set(DATA / "dbf" / "x64" / "TEACHERS.dbf", d2, (".dtx",))
        a = open_area(t2)
        try:
            blanks = 0
            for r in range(1, int(a.rec_count()) + 1):
                a.goto_rec(r); a.read_current()
                if a.get_memo_text_strict("NOTES") == "":
                    blanks += 1
            check(results, "S2_blank_is_empty_text", blanks == int(a.rec_count()),
                  f"{blanks} of {int(a.rec_count())} rows read as empty text, no exception")
        finally:
            safe_close(a)

        # S3 the lost memo
        d3 = tmpdir / "s3"; d3.mkdir()
        t3 = copy_set(DATA / "dbf" / "memo" / "MEMO_SIZE_X64.dbf", d3, ())
        a = open_area(t3)
        try:
            a.goto_rec(1); a.read_current()
            loose = a.get_memo_text("NOTES")
            try:
                a.get_memo_text_strict("NOTES")
                raised = ""
            except RuntimeError as e:
                raised = str(e)
            check(results, "S3_loose_read_hides_loss", (loose or "") == "",
                  f"get_memo_text answered {loose!r}")
            check(results, "S3_strict_read_refuses", "could not be read" in raised,
                  f"get_memo_text_strict raised {raised!r}")
        finally:
            safe_close(a)

        # S4 not x64
        d4 = tmpdir / "s4"; d4.mkdir()
        t4 = copy_set(DATA / "dbf" / "memo" / "MEMO_VFP.dbf", d4, (".fpt", ".dtx"))
        a = open_area(t4)
        try:
            a.goto_rec(1); a.read_current()
            try:
                a.get_memo_text_strict("NOTES")
                raised = ""
            except RuntimeError as e:
                raised = str(e)
            check(results, "S4_non_x64_refused", "x64 memo fields only" in raised,
                  f"raised {raised!r}")
        finally:
            safe_close(a)

    failed = [n for n, ok, _ in results if not ok]
    print(f"PYDOTTALK MEMO STRICT: {'PASS' if not failed else 'FAIL'} -- "
          f"{len(results) - len(failed)}/{len(results)} arms")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
