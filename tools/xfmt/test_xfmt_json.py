#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tools
# layer: harness
# owns: the M2 JSON / NDJSON round-trip fixture and checks for tools/xfmt
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt.test_xfmt_json   (run from the clone root)
# invoked_by: manual; Windows check script
"""M2 JSON / NDJSON round trip, AIF-206 data formats lane.

Every case runs in a fresh temp folder; nothing in the tree is touched.

  XJ_T1  NDJSON with long keys, spaces in keys, UTF-8, escapes, a line break
         in a memo, decimals (12.50), booleans, ISO dates, null and missing
         keys: json-in, then json-out --original-names gives back the same
         records (JSON equivalence rule, README.md)
  XJ_T2  the same records as one JSON array: json-in / json-out JSON
  XJ_T3  the DDL sidecars: source_name = the source keys, load.json has the
         source SHA-256 and SEED NDJSON; a key that is ever null is nullable
  XJ_T4  a 70,000-byte memo round-trips
  XJ_T5  an unknown key against --schema is refused, nothing published
  XJ_T6  a nested object is refused, nothing published
  XJ_T7  json-out without --original-names writes the x64 field names

Prints one XJ_ line per case and a final verdict; exit 0 only when all pass.
SKIPPED (exit 0) when no engine is found.
"""
from __future__ import annotations

import hashlib
import json
import sys
import tempfile
from decimal import Decimal
from pathlib import Path

from . import engine
from .csvfmt import ConvertError
from .jsonfmt import json_in, json_out


def load(path: Path, fmt: str) -> list[dict]:
    text = path.read_text(encoding="utf-8")
    p = lambda s: json.loads(s, parse_float=Decimal, parse_int=Decimal)  # noqa: E731
    return [p(ln) for ln in text.splitlines() if ln.strip()] if fmt == "NDJSON" else p(text)


def canon(recs: list[dict]) -> list[dict]:
    """Records as the rule compares them: keys as given, a missing text key
    equals "", trailing spaces of text dropped (C fields)."""
    out = []
    for r in recs:
        c = {}
        for k, v in r.items():
            if isinstance(v, str):
                v = v.rstrip(" ") if "\n" not in v else v
                if v == "":
                    continue
            c[k] = v
        out.append(c)
    return out


class Run:
    def __init__(self) -> None:
        self.results: list[tuple[str, bool, str]] = []

    def check(self, name: str, ok: bool, detail: str = "") -> None:
        self.results.append((name, ok, detail))
        print(f"{name}: {'PASS' if ok else 'FAIL'}" + (f" -- {detail}" if detail else ""))


def main() -> int:
    try:
        engine.engine_exe()
    except engine.EngineError as exc:
        print(f"XFMT JSON: SKIPPED -- {exc}")
        return 0
    root = Path(tempfile.mkdtemp(prefix="xfmt-json-test-"))
    dest = root / "dest"
    out_dir = root / "out"
    out_dir.mkdir(parents=True)
    run = Run()
    print(f"work folder: {root}")

    long_key = "Long Key " + "K" * 120
    recs = [
        {"Customer ID": 1, "Customer Name": "Smith, Jane", "Notes": "line one\nline two",
         "Amt": Decimal("12.50"), "Ok": True, "Born": "2001-02-03", long_key: "a"},
        {"Customer ID": 2, "Customer Name": "caf\u00e9 \"q\" \u65e5\u672c", "Notes": "tab\there",
         "Amt": None, "Ok": False, long_key: "b"},
        {"Customer ID": 3, "Notes": "", long_key: "c"},
    ]

    def dumps(r: dict) -> str:
        return "{" + ",".join(json.dumps(k, ensure_ascii=False) + ":" +
                              (str(v) if isinstance(v, Decimal) else json.dumps(v, ensure_ascii=False))
                              for k, v in r.items()) + "}"

    src1 = root / "rows.ndjson"
    src1.write_text("\n".join(dumps(r) for r in recs) + "\n", encoding="utf-8", newline="\n")

    # T1 NDJSON round trip with the source keys
    try:
        json_in(src1, "XJN", dest)
        o1 = out_dir / "xjn.ndjson"
        json_out(dest / "XJN.dbf", o1, original_names=True)
        got, want = canon(load(o1, "NDJSON")), canon(load(src1, "NDJSON"))
        run.check("XJ_T1_ndjson_round_trip", got == want,
                  "" if got == want else f"got {got[:1]} want {want[:1]}")
    except Exception as exc:  # noqa: BLE001
        run.check("XJ_T1_ndjson_round_trip", False, str(exc)[:300])

    # T2 JSON array round trip
    src2 = root / "rows.json"
    src2.write_text("[\n" + ",\n".join(dumps(r) for r in recs) + "\n]\n", encoding="utf-8", newline="\n")
    try:
        json_in(src2, "XJA", dest)
        o2 = out_dir / "xja.json"
        json_out(dest / "XJA.dbf", o2, original_names=True)
        got, want = canon(load(o2, "JSON")), canon(load(src2, "JSON"))
        run.check("XJ_T2_json_round_trip", got == want)
    except Exception as exc:  # noqa: BLE001
        run.check("XJ_T2_json_round_trip", False, str(exc)[:300])

    # T3 sidecars
    try:
        ddl = json.loads((dest / "XJN.ddl.json").read_text(encoding="utf-8"))
        loadj = json.loads((dest / "XJN.load.json").read_text(encoding="utf-8"))
        schema = json.loads((dest / "XJN.schema.copy.json").read_text(encoding="utf-8"))
        amt = next(f for f in schema["fields"] if f["source_name"] == "Amt")
        ok = ([f.get("source_name") for f in ddl["fields"]] == list(recs[0].keys()) and
              loadj["source"]["type"] == "NDJSON" and
              loadj["source"]["sha256"] == hashlib.sha256(src1.read_bytes()).hexdigest() and
              amt.get("nullable") is True)
        run.check("XJ_T3_ddl_sidecars", ok)
    except Exception as exc:  # noqa: BLE001
        run.check("XJ_T3_ddl_sidecars", False, str(exc)[:300])

    # T4 a 70,000-byte memo
    src4 = root / "big.ndjson"
    big = ("0123456789" * 7000)
    src4.write_text(json.dumps({"ID": 1, "Body": big + "\nend"}) + "\n", encoding="utf-8")
    try:
        json_in(src4, "XJB", dest)
        o4 = out_dir / "xjb.ndjson"
        json_out(dest / "XJB.dbf", o4)
        run.check("XJ_T4_big_memo", load(o4, "NDJSON")[0]["BODY"] == big + "\nend")
    except Exception as exc:  # noqa: BLE001
        run.check("XJ_T4_big_memo", False, str(exc)[:300])

    # T5 unknown key against --schema
    sch = root / "id.schema.json"
    sch.write_text(json.dumps({
        "version": "1.0", "name": "XJU", "encoding": "UTF-8", "date_policy": "ISO",
        "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF",
        "fields": [{"name": "ID", "type": "N", "length": 4, "decimals": 0}]}), encoding="utf-8")
    src5 = root / "unknown.ndjson"
    src5.write_text('{"ID": 1, "Extra": "x"}\n', encoding="utf-8")
    try:
        json_in(src5, "XJU", dest, schema=sch)
        run.check("XJ_T5_unknown_key_refused", False, "accepted an unknown key")
    except ConvertError as exc:
        run.check("XJ_T5_unknown_key_refused",
                  not (dest / "XJU.dbf").exists() and "matches no field" in str(exc),
                  str(exc).splitlines()[0][:160])

    # T6 nested object
    src6 = root / "nested.ndjson"
    src6.write_text('{"ID": 1, "Obj": {"a": 1}}\n', encoding="utf-8")
    try:
        json_in(src6, "XJX", dest)
        run.check("XJ_T6_nested_refused", False, "accepted a nested object")
    except ConvertError as exc:
        run.check("XJ_T6_nested_refused", not (dest / "XJX.dbf").exists(),
                  str(exc).splitlines()[0][:160])

    # T7 field names without --original-names
    try:
        o7 = out_dir / "xjn_fields.ndjson"
        json_out(dest / "XJN.dbf", o7)
        first = load(o7, "NDJSON")[0]
        run.check("XJ_T7_field_names", "CUSTOMER_NAME" in first and "Customer Name" not in first)
    except Exception as exc:  # noqa: BLE001
        run.check("XJ_T7_field_names", False, str(exc)[:300])

    passed = sum(1 for _, ok, _ in run.results if ok)
    total = len(run.results)
    verdict = "PASS" if passed == total else "FAIL"
    print(f"XFMT JSON: {verdict} -- {passed}/{total} cases (work folder kept: {root})")
    return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
