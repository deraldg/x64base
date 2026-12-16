#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tools
# layer: harness
# owns: the M4 GeoJSON / GeoJSONSeq round-trip fixture and checks for tools/xfmt
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt.test_xfmt_geojson   (run from the clone root)
# invoked_by: manual; Windows check script
"""M4 GeoJSON round trip, AIF-206 data formats lane (rulings G-a..G-g).

Every case runs in a fresh temp folder; nothing in the tree is touched.

  XG_T1  a FeatureCollection (Point, 3D LineString, Polygon with a hole,
         MultiPolygon, GeometryCollection, null geometry; string ids;
         UTF-8, a null property, a missing property, a bbox):
         geojson-in, then geojson-out --original-names gives back the same features under
         the GeoJSON equivalence rule (README.md)
  XG_T2  the same features as GeoJSONSeq (RS-prefixed lines) with numeric
         ids: geojson-in / geojson-out GEOJSONSEQ
  XG_T3  the DDL sidecars: load.json has the source SHA-256 and SEED
         GEOJSON; GEOMETRY's source_name is "geometry" and it is nullable
  XG_T4  numbers kept as written: 1e2 and 1.50 come back as stored text
  XG_T5  a nested property is refused, nothing published
  XG_T6  a crs other than WGS84 (EPSG:3857) is refused, nothing published
  XG_T7  an open polygon ring is refused, nothing published
  XG_T8  geojson-out of a table whose geometry text is not a geometry is
         refused and writes no file (the engine's own G1 checks)
  XG_T9  a property "id" beside a feature id is refused, never merged

Prints one XG_ line per case and a final verdict; exit 0 only when all pass.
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
from .geojsonfmt import _oracle_features, geojson_in, geojson_out


def canon(feats: list[dict]) -> list[dict]:
    """Features as the rule compares them: bbox and crs dropped (not stored,
    ruling G-f/G-d), a null or missing properties member is {}, an empty
    or missing text property equals "" (left out), member order ignored."""
    out = []
    for f in feats:
        props = {k: v for k, v in (f.get("properties") or {}).items() if v != ""}
        c = {"properties": props, "geometry": f.get("geometry")}
        if "id" in f:
            c["id"] = f["id"]
        out.append(c)
    return out


class Run:
    def __init__(self) -> None:
        self.results: list[tuple[str, bool, str]] = []

    def check(self, name: str, ok: bool, detail: str = "") -> None:
        self.results.append((name, ok, detail))
        print(f"{name}: {'PASS' if ok else 'FAIL'}" + (f" -- {detail}" if detail else ""))


FEATURES = [
    {"type": "Feature", "id": "sf",
     "properties": {"Name": "San Francisco", "Pop": 815201, "Note": "caf\u00e9, fog"},
     "geometry": {"type": "Point", "coordinates": [-122.4194, 37.7749]}},
    {"type": "Feature", "id": "route",
     "properties": {"Name": "Route 1", "Pop": None, "Note": "line"},
     "geometry": {"type": "LineString", "coordinates": [[-122.5, 37.7], [-122.4, 37.8, 12.5]]}},
    {"type": "Feature", "id": "park",
     "properties": {"Name": "Park", "Note": "hole"},
     "geometry": {"type": "Polygon", "coordinates": [
         [[0, 0], [10, 0], [10, 10], [0, 10], [0, 0]],
         [[2, 2], [2, 4], [4, 4], [4, 2], [2, 2]]]}},
    {"type": "Feature", "id": "isles",
     "properties": {"Name": "Isles", "Pop": 12, "Note": "multi"},
     "geometry": {"type": "MultiPolygon", "coordinates": [
         [[[0, 0], [1, 0], [1, 1], [0, 0]]], [[[5, 5], [6, 5], [6, 6], [5, 5]]]]}},
    {"type": "Feature", "id": "mix",
     "properties": {"Name": "Mix", "Pop": 3, "Note": "gc"},
     "geometry": {"type": "GeometryCollection", "geometries": [
         {"type": "Point", "coordinates": [1, 2]},
         {"type": "LineString", "coordinates": [[1, 2], [3, 4]]}]}},
    {"type": "Feature", "id": "none",
     "properties": {"Name": "Nowhere", "Pop": 0, "Note": "null geometry"},
     "geometry": None},
]


def dumps(v) -> str:
    return json.dumps(v, ensure_ascii=False, separators=(",", ":"))


def main() -> int:
    try:
        engine.engine_exe()
    except engine.EngineError as exc:
        print(f"XFMT GEOJSON: SKIPPED -- {exc}")
        return 0
    root = Path(tempfile.mkdtemp(prefix="xfmt-geojson-test-"))
    dest = root / "dest"
    out_dir = root / "out"
    out_dir.mkdir(parents=True)
    run = Run()
    print(f"work folder: {root}")

    # T1 FeatureCollection round trip
    src1 = root / "places.geojson"
    src1.write_text(dumps({"type": "FeatureCollection", "bbox": [-123, 0, 10, 38],
                           "features": FEATURES}) + "\n", encoding="utf-8", newline="\n")
    try:
        geojson_in(src1, "XGF", dest)
        o1 = out_dir / "xgf.geojson"
        geojson_out(dest / "XGF.dbf", o1, geometry="GEOMETRY", id_field="ID", original_names=True)
        got = canon(_oracle_features(o1, "GEOJSON"))
        want = canon(_oracle_features(src1, "GEOJSON"))
        run.check("XG_T1_featurecollection_round_trip", got == want,
                  "" if got == want else f"got {got[:2]} want {want[:2]}")
    except Exception as exc:  # noqa: BLE001
        run.check("XG_T1_featurecollection_round_trip", False, str(exc)[:300])

    # T2 GeoJSONSeq with numeric ids
    src2 = root / "places.geojsons"
    seq = []
    for i, f in enumerate(FEATURES, start=1):
        g = dict(f)
        g["id"] = i
        seq.append(g)
    src2.write_text("".join("\x1e" + dumps(f) + "\n" for f in seq), encoding="utf-8", newline="\n")
    try:
        geojson_in(src2, "XGS", dest)
        o2 = out_dir / "xgs.geojsons"
        geojson_out(dest / "XGS.dbf", o2, id_field="ID", original_names=True)
        got = canon(_oracle_features(o2, "GEOJSONSEQ"))
        want = canon(_oracle_features(src2, "GEOJSONSEQ"))
        rs_ok = all(ln.startswith("\x1e") for ln in o2.read_text(encoding="utf-8").split("\n") if ln)
        run.check("XG_T2_geojsonseq_round_trip", got == want and rs_ok,
                  "" if got == want else f"got {got[:1]} want {want[:1]}")
    except Exception as exc:  # noqa: BLE001
        run.check("XG_T2_geojsonseq_round_trip", False, str(exc)[:300])

    # T3 sidecars
    try:
        loadj = json.loads((dest / "XGF.load.json").read_text(encoding="utf-8"))
        schema = json.loads((dest / "XGF.schema.copy.json").read_text(encoding="utf-8"))
        geom = next(f for f in schema["fields"] if f["name"] == "GEOMETRY")
        ok = (loadj["source"]["type"] == "GEOJSON" and
              loadj["source"]["sha256"] == hashlib.sha256(src1.read_bytes()).hexdigest() and
              geom.get("source_name") == "geometry" and geom.get("nullable") is True and
              geom.get("type") == "M")
        run.check("XG_T3_ddl_sidecars", ok, "" if ok else f"{loadj.get('source')} {geom}")
    except Exception as exc:  # noqa: BLE001
        run.check("XG_T3_ddl_sidecars", False, str(exc)[:300])

    # T4 numbers kept as written
    src4 = root / "lexeme.geojsons"
    src4.write_text('\x1e{"type":"Feature","properties":{"Name":"x"},'
                    '"geometry":{"type":"MultiPoint","coordinates":[[1e2,1.50],[0,-0.5]]}}\n',
                    encoding="utf-8", newline="\n")
    try:
        geojson_in(src4, "XGL", dest)
        o4 = out_dir / "xgl.geojsons"
        geojson_out(dest / "XGL.dbf", o4)
        text = o4.read_text(encoding="utf-8")
        ok = '"coordinates":[[1e2,1.50],[0,-0.5]]' in text
        same = _oracle_features(o4, "GEOJSONSEQ")[0]["geometry"]["coordinates"][0] == \
            [Decimal("100"), Decimal("1.5")]
        run.check("XG_T4_numbers_as_written", ok and same, "" if ok else text[:200])
    except Exception as exc:  # noqa: BLE001
        run.check("XG_T4_numbers_as_written", False, str(exc)[:300])

    def refused(name: str, src_text: str, table: str, needle: str) -> None:
        src = root / f"{table.lower()}.geojson"
        src.write_text(src_text, encoding="utf-8")
        try:
            geojson_in(src, table, dest)
            run.check(name, False, "accepted")
        except ConvertError as exc:
            run.check(name, not (dest / f"{table}.dbf").exists() and needle in str(exc),
                      str(exc).splitlines()[0][:200])

    refused("XG_T5_nested_property_refused",
            '{"type":"FeatureCollection","features":[{"type":"Feature",'
            '"properties":{"Name":"x","Tags":{"a":1}},"geometry":null}]}',
            "XGN", "ruling G-c")
    refused("XG_T6_other_crs_refused",
            '{"type":"FeatureCollection","crs":{"type":"name","properties":'
            '{"name":"urn:ogc:def:crs:EPSG::3857"}},"features":[{"type":"Feature",'
            '"properties":{"Name":"x"},"geometry":{"type":"Point","coordinates":[1,2]}}]}',
            "XGC", "ruling G-d")
    refused("XG_T7_open_ring_refused",
            '{"type":"FeatureCollection","features":[{"type":"Feature","properties":{"Name":"x"},'
            '"geometry":{"type":"Polygon","coordinates":[[[0,0],[1,0],[1,1],[0,1]]]}}]}',
            "XGR", "ruling G-e")

    # T9 a property that would share the GEOMETRY slot is refused
    refused("XG_T9_property_collision_refused",
            '{"type":"FeatureCollection","features":[{"type":"Feature","id":"a",'
            '"properties":{"Name":"x","id":"b"},"geometry":null}]}',
            "XGK", "maps to the field")

    # T8 geojson-out refuses a geometry text that is not a geometry
    try:
        t = engine.run([f"USE {engine.engine_path(dest / 'XGL.dbf')}",
                        "REPLACE GEOMETRY WITH '{\"type\":\"Feature\"}'"], root, "spoil")
        o8 = out_dir / "xgl_bad.geojson"
        try:
            geojson_out(dest / "XGL.dbf", o8)
            run.check("XG_T8_bad_geometry_refused", False, "exported")
        except ConvertError as exc:
            run.check("XG_T8_bad_geometry_refused",
                      not o8.exists() and "not a GeoJSON geometry type" in str(exc),
                      str(exc).splitlines()[0][:200])
    except Exception as exc:  # noqa: BLE001
        run.check("XG_T8_bad_geometry_refused", False, str(exc)[:300])

    passed = sum(1 for _, ok, _ in run.results if ok)
    total = len(run.results)
    verdict = "PASS" if passed == total else "FAIL"
    print(f"XFMT GEOJSON: {verdict} -- {passed}/{total} cases (work folder kept: {root})")
    return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
