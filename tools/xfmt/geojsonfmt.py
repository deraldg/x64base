# @dottalk.file v1
# subsystem: tools
# layer: tool
# owns: GeoJSON / GeoJSONSeq in and out for x64 tables through engine commands, with publish-after-verify
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt geojson-in | geojson-out
# invoked_by: manual; tools/xfmt/test_xfmt_geojson.py
"""GeoJSON / GeoJSONSeq <-> x64 table, milestone M4 of the data formats lane (AIF-206).

THE ENGINE DOES THE WORK (owner card "Approve all, start G1", rulings
G-a..G-g, 2026-12-16 PT). The same shape as jsonfmt, with the engine's
GeoJSON commands (steps G1 and G2):

    profile + schema   IMPORTSQL SCHEMA <src> FORMAT GEOJSON|GEOJSONSEQ  (or --schema)
    create + load      DDL CREATE DBF X64 <stage>/<T>.dbf FROM <schema.json>
                           SEED GEOJSON|GEOJSONSEQ <src> EMIT SIDECARS
    read back          EXPORT TO <file> NDJSON   (block reads, memo text)
    write out          EXPORT TO <file> GEOJSON|GEOJSONSEQ GEOMETRY <f> [ID <f>]

One feature is one row: its properties by key, its "id" in ID, its geometry
as GeoJSON text in memo GEOMETRY. The engine refuses what the rulings refuse
(nested properties, a crs other than WGS84, open rings, bad positions, extra
members); Python adds only the schema's source_name and nullable flags,
staging and publish-after-verify (F-i), and the oracle: Python's json module
(numbers as Decimal) under the GeoJSON equivalence rule (README.md).
"""
from __future__ import annotations

import json
import re
import shutil
from decimal import Decimal
from pathlib import Path

from . import engine
from .csvfmt import (FIELD_NAME_MAX, MISMATCH_LIMIT, ConvertError, Result,
                     _check_table_name, _drop_staging, _existing, _fields_from_schema_doc,
                     _generated_schema, _new_staging, _parse_schema_report, _sha256, _stamp,
                     _write_schema)
from .engine import EngineError
from .jsonfmt import _MISSING, _norm, _oracle_records, _same

GEOMETRY_TYPES = ("Point", "MultiPoint", "LineString", "MultiLineString",
                  "Polygon", "MultiPolygon", "GeometryCollection")


def _fmt(path: Path, given: str | None) -> str:
    if given:
        return given.upper()
    return "GEOJSONSEQ" if path.suffix.lower() in (".geojsons", ".geojsonl", ".geojsonseq") else "GEOJSON"


class _Num(Decimal):
    """A JSON number compared by value (a Decimal) that keeps its source text,
    so a feature rewritten for --original-names keeps 1e2 and 1.50 as written."""
    text = ""

    def __new__(cls, s: str):
        n = super().__new__(cls, s)
        n.text = s
        return n


def _load(text: str):
    return json.loads(text, parse_float=_Num, parse_int=_Num)


def _dump(v) -> str:
    """Compact JSON with every number written as it was read."""
    if isinstance(v, _Num):
        return v.text
    if isinstance(v, Decimal):
        return str(v)
    if isinstance(v, dict):
        return "{" + ",".join(json.dumps(k, ensure_ascii=False) + ":" + _dump(x) for k, x in v.items()) + "}"
    if isinstance(v, list):
        return "[" + ",".join(_dump(x) for x in v) + "]"
    return json.dumps(v, ensure_ascii=False)


def _oracle_features(path: Path, fmt: str) -> list[dict]:
    """Parse with Python's json module (the independent check). GeoJSONSeq:
    one Feature per line, a leading RS (0x1E) dropped (RFC 8142)."""
    text = path.read_text(encoding="utf-8-sig")
    if fmt == "GEOJSONSEQ":
        feats = [_load(ln.lstrip("\x1e")) for ln in text.split("\n") if ln.strip("\x1e \t\r")]  # not splitlines(): it splits at RS too
    else:
        doc = _load(text)
        if isinstance(doc, dict) and doc.get("type") == "FeatureCollection":
            feats = doc.get("features")
        elif isinstance(doc, dict) and doc.get("type") == "Feature":
            feats = [doc]
        else:
            raise ConvertError("GEOJSON expects a FeatureCollection or one Feature")
    if not isinstance(feats, list):
        raise ConvertError("the features member is not an array")
    for f in feats:
        if not isinstance(f, dict) or f.get("type") != "Feature":
            raise ConvertError("every record must be a GeoJSON Feature")
    return feats


def _record(feat: dict, n: int = 0) -> dict:
    """A feature as the engine's flat record: properties, then id, then GEOMETRY.
    A property whose key normalizes to GEOMETRY, or to ID when the feature has
    an id, would share a slot with them; it is refused here, as the engine
    refuses it, never merged (ruling G-f; Copilot review on PR 303)."""
    props = feat.get("properties") or {}
    for k in props:
        if _norm(k) == "GEOMETRY" or ("id" in feat and _norm(k) == "ID"):
            raise ConvertError(f"feature {n}: property {k!r} maps to the field the feature's "
                               f"{'id' if _norm(k) == 'ID' else 'geometry'} uses; rename it. "
                               "Nothing was published.")
    rec = dict(props)
    if "id" in feat:
        rec["id"] = feat["id"]
    rec["GEOMETRY"] = feat.get("geometry")
    return rec


# --------------------------------------------- the GeoJSON equivalence rule

def _same_geometry(src, out_text) -> bool:
    """Rule G1: the stored text parses to the same geometry object, numbers
    compared by value (1e2 == 100), member order ignored; null is null."""
    if src is None or out_text is None or out_text is _MISSING:
        return src is None and (out_text is None or out_text is _MISSING)
    try:
        return _load(out_text) == src
    except (ValueError, TypeError):
        return False


def _verify(src_feats: list[dict], out_recs: list[dict], fields) -> list[str]:
    problems: list[str] = []
    if len(src_feats) != len(out_recs):
        return [f"feature count: source {len(src_feats)}, table {len(out_recs)}"]
    by_norm = {_norm(f.source_name or f.name): f for f in fields}
    for r, (feat, o) in enumerate(zip(src_feats, out_recs), start=1):
        s = _record(feat, r)
        for key in s:
            if _norm(key) not in by_norm:
                problems.append(f"feature {r}: source key {key!r} has no field")
        for f in fields:
            sv = next((v for k, v in s.items() if _norm(k) == _norm(f.source_name or f.name)), _MISSING)
            ov = o.get(f.name, _MISSING)
            if _norm(f.source_name or f.name) == "GEOMETRY":
                ok = _same_geometry(None if sv is _MISSING else sv, ov)
            else:
                ok = _same(f.type, sv, ov)
            if not ok:
                problems.append(f"feature {r}, field {f.name} ({f.type}): source {str(sv)[:60]!r} "
                                f"read back {str(ov)[:60]!r}")
        if len(problems) >= MISMATCH_LIMIT:
            problems.append("(stopped after the first mismatches)")
            break
    return problems


# ------------------------------------------------------------ GeoJSON in

def geojson_in(source: Path, table: str, dest: Path, schema: Path | None = None,
               fmt: str | None = None, overwrite: bool = False,
               keep_staging: bool = False) -> Result:
    source, dest = Path(source).resolve(), Path(dest).resolve()
    fmt = _fmt(source, fmt)
    if fmt not in ("GEOJSON", "GEOJSONSEQ"):
        raise ConvertError(f"format must be GEOJSON or GEOJSONSEQ, not {fmt}")
    _check_table_name(table)
    if not source.is_file():
        raise ConvertError(f"source not found: {source}")
    dest.mkdir(parents=True, exist_ok=True)
    clash = _existing(dest, table)
    if clash and not overwrite:
        raise ConvertError(f"{table} already exists in {dest} ({', '.join(p.name for p in clash)}); "
                           "pass --overwrite to replace it")

    staging = _new_staging(dest / ".xfmt_staging", f"{table}_{_stamp()}_")
    staged_src = staging / ("source.geojsons" if fmt == "GEOJSONSEQ" else "source.geojson")
    shutil.copy2(source, staged_src)
    src_hash = _sha256(staged_src)
    src_feats = _oracle_features(staged_src, fmt)
    if not src_feats:
        raise ConvertError("the source has no features")
    keys: list[str] = []
    nullable: set[str] = set()
    for n, feat in enumerate(src_feats, start=1):
        for k, v in _record(feat, n).items():
            if k not in keys:
                keys.append(k)
            if v is None:
                nullable.add(_norm(k))

    # 1. schema: the engine's profile (columns in the engine's record order:
    #    properties, id, GEOMETRY, first seen), or the caller's. Each field
    #    gets source_name = its key ("geometry" for GEOMETRY); a key that is
    #    ever null, and a null geometry, make the field nullable.
    def source_key(k: str) -> str:
        return "geometry" if k == "GEOMETRY" else k

    if schema is None:
        t = engine.run([f"IMPORTSQL SCHEMA {engine.engine_path(staged_src)} FORMAT {fmt}"],
                       staging, "schema")
        fields = _parse_schema_report(t.text)
        if len(fields) != len(keys):
            raise ConvertError(f"the schema has {len(fields)} fields and the source {len(keys)} keys")
        for f, k in zip(fields, keys):
            f.source_name = source_key(k)
        doc = _generated_schema(table, fields)
        for entry, k in zip(doc["fields"], keys):
            if _norm(k) in nullable:
                entry["nullable"] = True
    else:
        doc = json.loads(Path(schema).read_text(encoding="utf-8"))
        by_norm = {_norm(source_key(k)): source_key(k) for k in keys}
        by_norm.setdefault("GEOMETRY", "geometry")
        for entry in doc.get("fields", []):
            given = entry.get("source_name")
            key = by_norm.get(_norm(given)) if given else by_norm.get(_norm(entry["name"]))
            if given is not None and key != given:
                raise ConvertError(f"schema field {entry.get('name')} has source_name {given!r}, "
                                   "which is not a key of the source")
            if key is not None:
                entry["source_name"] = key
        fields = _fields_from_schema_doc(doc)
    for f in fields:
        if len(f.name.encode("utf-8")) > FIELD_NAME_MAX:
            raise ConvertError(f"field name over {FIELD_NAME_MAX} bytes: {f.name[:40]}...")
    schema_path = staging / f"{table}.schema.json"
    _write_schema(schema_path, doc)

    # 2. create + load (DDL SEED), read back (EXPORT NDJSON).
    seed_src = source if " " not in str(source) else staged_src
    dbf = staging / f"{table}.dbf"
    readback = staging / "readback.ndjson"
    t = engine.run([
        f"DDL CREATE DBF X64 {engine.engine_path(dbf)} FROM {engine.engine_path(schema_path)} "
        f"SEED {fmt} {engine.engine_path(seed_src)} EMIT SIDECARS",
        f"USE {engine.engine_path(dbf)}",
        f"EXPORT TO {engine.engine_path(readback)} NDJSON",
    ], staging, "load")
    try:
        t.require("DDL CREATE DBF: OK", f"DDL CREATE ... SEED {fmt}")
        t.require("Rows imported:", f"DDL SEED {fmt} (IMPORTSQL FILE)")
        t.require("Exported ", "EXPORT ... NDJSON")
    except EngineError as exc:
        raise ConvertError(f"{exc}\nNothing was published; staging kept at {staging}")
    m = re.search(r"source_sha256 = ([0-9a-f]{64})", t.text)
    if not m or m.group(1) != src_hash:
        raise ConvertError(f"the engine recorded source SHA-256 {m.group(1) if m else 'none'}, "
                           f"the file checked here is {src_hash}\nNothing was published; "
                           f"staging kept at {staging}")

    # 3. verify with the oracle (F-i).
    problems = _verify(src_feats, _oracle_records(readback, "NDJSON"), fields)
    if problems:
        raise ConvertError("the staged table does not match the source:\n  "
                           + "\n  ".join(problems)
                           + f"\nNothing was published; staging kept at {staging}")

    # 4. publish.
    if clash:
        replaced = staging / "replaced"
        replaced.mkdir()
        for p in clash:
            shutil.move(str(p), str(replaced / p.name))
    for p in [p for p in staging.iterdir()
              if p.is_file() and p.name.lower().startswith(table.lower() + ".")
              and p.name.lower() != f"{table.lower()}.schema.json"]:
        shutil.move(str(p), str(dest / p.name))
    result = Result(table, dest / f"{table}.dbf", len(src_feats), fields, src_hash, staging)
    if not keep_staging:
        _drop_staging(staging)
    return result


# ----------------------------------------------------------- GeoJSON out

def geojson_out(dbf: Path, out: Path, geometry: str = "GEOMETRY", id_field: str | None = None,
                fmt: str | None = None, original_names: bool = False,
                keep_staging: bool = False) -> int:
    """EXPORT ... GEOJSON|GEOJSONSEQ into staging, then check it against the
    table's own EXPORT NDJSON with Python's json module before it is moved
    to `out`: one Feature per row, each geometry one of the seven types and
    equal by value to the stored text, the id and the properties equal to
    the row's other fields. --original-names puts the source property keys
    back from <T>.ddl.json source_name (numbers stay as written)."""
    dbf, out = Path(dbf).resolve(), Path(out).resolve()
    fmt = _fmt(out, fmt)
    if fmt not in ("GEOJSON", "GEOJSONSEQ"):
        raise ConvertError(f"format must be GEOJSON or GEOJSONSEQ, not {fmt}")
    if not dbf.is_file():
        raise ConvertError(f"table not found: {dbf}")
    out.parent.mkdir(parents=True, exist_ok=True)
    staging = _new_staging(out.parent / ".xfmt_staging", f"out_{dbf.stem}_{_stamp()}_")
    tmp = staging / ("export.geojsons" if fmt == "GEOJSONSEQ" else "export.geojson")
    rows_file = staging / "rows.ndjson"
    cmd = f"EXPORT TO {engine.engine_path(tmp)} {fmt} GEOMETRY {geometry}"
    if id_field:
        cmd += f" ID {id_field}"
    t = engine.run([f"USE {engine.engine_path(dbf)}", cmd,
                    f"EXPORT TO {engine.engine_path(rows_file)} NDJSON"], staging, "export")
    counts = re.findall(r"Exported (\d+) records", t.text)
    if len(counts) != 2 or not tmp.is_file():
        refusal = next((ln for ln in t.text.splitlines() if "EXPORT:" in ln or "refused" in ln),
                       t.tail(5))
        raise ConvertError(f"EXPORT ... {fmt} refused: {refusal.strip()}\n"
                           f"Nothing was written to {out}; staging kept at {staging}")
    rows = int(counts[0])

    feats = _oracle_features(tmp, fmt)
    recs = _oracle_records(rows_file, "NDJSON")
    problems: list[str] = []
    if len(feats) != rows or len(recs) != rows:
        problems.append(f"{len(feats)} feature(s) and {len(recs)} row(s), EXPORT said {rows}")
    gkey = next((k for r in recs for k in r if k.upper() == geometry.upper()), geometry.upper())
    ikey = next((k for r in recs for k in r if id_field and k.upper() == id_field.upper()),
                id_field.upper() if id_field else None)
    for i, (feat, rec) in enumerate(zip(feats, recs), start=1):
        g = feat.get("geometry", _MISSING)
        if g is _MISSING:
            problems.append(f"feature {i}: no geometry member")
        elif g is not None and (not isinstance(g, dict) or g.get("type") not in GEOMETRY_TYPES):
            problems.append(f"feature {i}: the geometry is not a GeoJSON geometry object")
        elif not _same_geometry(g, rec.get(gkey) if rec.get(gkey, "") != "" else None):
            problems.append(f"feature {i}: the geometry differs from the stored text")
        props = {k: v for k, v in rec.items() if k not in (gkey, ikey)}
        if (feat.get("properties") or {}) != props:
            problems.append(f"feature {i}: properties differ from the row")
        if ikey is not None:
            want = rec.get(ikey, _MISSING)
            if want == "":
                want = _MISSING
            if feat.get("id", _MISSING) != want:
                problems.append(f"feature {i}: id {feat.get('id', '(none)')!r}, row {want!r}")
        if len(problems) >= MISMATCH_LIMIT:
            break
    if problems:
        raise ConvertError("the export does not match the table:\n  " + "\n  ".join(problems)
                           + f"\nNothing was written to {out}; staging kept at {staging}")

    if original_names:
        side = next((p for p in dbf.parent.iterdir()
                     if p.name.lower() == f"{dbf.stem.lower()}.ddl.json"), None)
        doc = json.loads(side.read_text(encoding="utf-8")) if side else {}
        rename = {f["name"]: f.get("source_name") for f in doc.get("fields", [])}
        if not rename or not all(rename.values()):
            raise ConvertError(f"no {dbf.stem}.ddl.json with a source_name for every field "
                               f"beside {dbf}; export without --original-names. "
                               f"Staging kept at {staging}")
        lines = []
        for feat in feats:
            g = {"type": "Feature"}
            if "id" in feat:
                g["id"] = feat["id"]
            g["properties"] = {rename.get(k, k): v for k, v in (feat.get("properties") or {}).items()}
            g["geometry"] = feat.get("geometry")
            lines.append(_dump(g))
        text = "".join("\x1e" + ln + "\n" for ln in lines) if fmt == "GEOJSONSEQ" else \
            ('{"type":"FeatureCollection","features":[\n' + ",\n".join(lines)
             + ("\n" if lines else "") + "]}\n")
        tmp.write_text(text, encoding="utf-8", newline="\n")

    shutil.move(str(tmp), str(out))
    if not keep_staging:
        _drop_staging(staging)
    return rows
